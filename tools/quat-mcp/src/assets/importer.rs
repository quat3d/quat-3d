//! The `asset_import` tool's logic (#293), generic over [`Http`] so it runs
//! against the offline fake in tests: `preview` resolves a request into a
//! plan (nothing written) and keeps it under an id; `import` runs a kept
//! plan once. Plans expire after [`PLAN_TTL`]; the confirmation question
//! reads them through [`Importer::planned`].

use std::collections::HashMap;
use std::collections::hash_map::RandomState;
use std::hash::BuildHasher;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

use serde::Serialize;

use super::archive::Limits;
use super::fbx::{self, FbxConverter};
use super::http::Http;
use super::import::{self, ImportError, ImportOptions, ImportReport, Origin, Plan, Resolved};
use super::sources::{self, Ctx, Keys, Request};

/// How long a previewed plan can be imported.
pub const PLAN_TTL: Duration = Duration::from_secs(15 * 60);
/// Plans kept at once (oldest dropped first).
const MAX_PLANS: usize = 32;

/// Where and how imports run.
#[derive(Debug, Clone)]
pub struct ImportConfig {
    /// The project (holds `assets/`).
    pub project_root: PathBuf,
    /// Cap on one import's downloads.
    pub max_bytes: u64,
    /// Caps on unpacking.
    pub limits: Limits,
    /// Directories local files may come from.
    pub local_roots: Vec<PathBuf>,
    pub keys: Keys,
    /// Converts FBX files (#338): `quat-cook`, when found.
    pub fbx: Option<Arc<dyn FbxConverter>>,
}

/// A `preview` request.
#[derive(Debug, Clone, Default)]
pub struct PreviewArgs {
    pub request: Request,
    /// Project-relative destination under `assets/`.
    pub dest: Option<String>,
    pub overwrite: bool,
}

/// What `preview` returns: the plan, its id, and whether the destination
/// is already taken.
#[derive(Debug, Clone, Serialize)]
pub struct Preview {
    /// Pass it as `plan` to import.
    pub plan: String,
    #[serde(flatten)]
    pub details: Plan,
    /// The destination exists (an earlier import).
    pub exists: bool,
    pub overwrite: bool,
    /// Seconds the plan stays valid.
    pub expires_in: u64,
}

struct Kept {
    resolved: Resolved,
    dest: PathBuf,
    overwrite: bool,
    details: Plan,
    issued: Instant,
}

pub struct Importer<H> {
    http: H,
    config: ImportConfig,
    plans: Mutex<HashMap<String, Kept>>,
    counter: AtomicU64,
    seed: RandomState,
}

impl<H: Http> Importer<H> {
    /// `config.local_roots` that exist are canonicalized; the others are
    /// dropped.
    #[must_use]
    pub fn new(http: H, mut config: ImportConfig) -> Self {
        config.local_roots = config
            .local_roots
            .iter()
            .filter_map(|r| std::fs::canonicalize(r).ok())
            .collect();
        Self {
            http,
            config,
            plans: Mutex::new(HashMap::new()),
            counter: AtomicU64::new(0),
            seed: RandomState::new(),
        }
    }

    #[must_use]
    pub fn http(&self) -> &H {
        &self.http
    }

    #[must_use]
    pub fn keys(&self) -> &Keys {
        &self.config.keys
    }

    /// The caps an import runs under: download bytes, and unpacked bytes
    /// (archives; the real unpacked size is only known after downloading).
    #[must_use]
    pub fn caps(&self) -> (u64, u64) {
        (self.config.max_bytes, self.config.limits.max_unpacked_bytes)
    }

    /// Resolves `args` and keeps the plan.
    ///
    /// # Errors
    /// The source's errors (licence refusals included) and an unsafe `dest`.
    pub async fn preview(&self, args: &PreviewArgs) -> Result<Preview, ImportError> {
        let mut request = args.request.clone();
        if let Some(path) = &request.path {
            request.path = Some(self.local_file(path).await?);
        }
        let ctx = Ctx {
            http: &self.http,
            keys: &self.config.keys,
        };
        let resolved = sources::resolve(&ctx, &request).await?;
        let dest = import::destination(args.dest.as_deref(), &resolved)?;
        let mut details = import::plan(&resolved, &dest);
        // A local file is read now to list its FBX models (#338); downloads
        // are only examined at import.
        for item in &resolved.items {
            if let Origin::File(path) = &item.origin
                && let Some(p) = fbx::preview(path, self.config.fbx.as_ref()).await?
            {
                details.fbx = Some(p);
            }
        }
        let target = self.config.project_root.join(&dest);
        // Refused before anyone is asked; `run` checks again.
        match import::check_target(&target, &dest, args.overwrite) {
            Ok(()) | Err(ImportError::Exists { .. }) => {}
            Err(e) => return Err(e),
        }
        let exists = target.exists();
        let id = self.issue();
        let preview = Preview {
            plan: id.clone(),
            details: details.clone(),
            exists,
            overwrite: args.overwrite,
            expires_in: PLAN_TTL.as_secs(),
        };
        self.with_plans(|plans| {
            plans.insert(
                id,
                Kept {
                    resolved,
                    dest,
                    overwrite: args.overwrite,
                    details,
                    issued: Instant::now(),
                },
            );
        });
        Ok(preview)
    }

    /// The plan `id`, if it is still valid (for the confirmation question).
    #[must_use]
    pub fn planned(&self, id: &str) -> Option<(Plan, bool)> {
        self.with_plans(|plans| plans.get(id).map(|k| (k.details.clone(), k.overwrite)))
    }

    /// Runs the plan `id` (once).
    ///
    /// # Errors
    /// An unknown or expired plan; the import's errors.
    pub async fn import(&self, id: &str) -> Result<ImportReport, ImportError> {
        let kept = self.with_plans(|plans| plans.remove(id)).ok_or_else(|| {
            ImportError::Source(format!(
                "plan `{id}` is unknown, expired (plans last {} minutes) or already used; \
                 call asset_import with `preview: true` again",
                PLAN_TTL.as_secs() / 60
            ))
        })?;
        let mut resolved = kept.resolved;
        let ctx = Ctx {
            http: &self.http,
            keys: &self.config.keys,
        };
        sources::refresh(&ctx, &mut resolved).await?;
        let opts = ImportOptions {
            max_bytes: self.config.max_bytes,
            limits: self.config.limits,
            overwrite: kept.overwrite,
            local_roots: self.config.local_roots.clone(),
            fbx: self.config.fbx.clone(),
        };
        import::run(
            &self.http,
            &self.config.project_root,
            &resolved,
            &kept.dest,
            &opts,
        )
        .await
    }

    /// The canonical form of a local `path` (relative to the project root
    /// when relative), refused unless it lies under an import root. `run`
    /// checks again when it reads the file.
    async fn local_file(&self, path: &Path) -> Result<PathBuf, ImportError> {
        let joined = if path.is_absolute() {
            path.to_owned()
        } else {
            self.config.project_root.join(path)
        };
        let canonical =
            tokio::fs::canonicalize(&joined)
                .await
                .map_err(|source| ImportError::Io {
                    path: path.display().to_string(),
                    source,
                })?;
        if !self
            .config
            .local_roots
            .iter()
            .any(|r| canonical.starts_with(r))
        {
            return Err(ImportError::LocalNotAllowed(path.display().to_string()));
        }
        Ok(canonical)
    }

    fn issue(&self) -> String {
        let n = self.counter.fetch_add(1, Ordering::Relaxed);
        let nanos = std::time::SystemTime::now()
            .duration_since(std::time::UNIX_EPOCH)
            .map_or(0, |d| d.as_nanos());
        format!("{:016x}", self.seed.hash_one((n, nanos)))
    }

    /// Runs `f` on the plans after dropping expired ones (and the oldest
    /// beyond [`MAX_PLANS`]).
    fn with_plans<T>(&self, f: impl FnOnce(&mut HashMap<String, Kept>) -> T) -> T {
        let mut plans = self
            .plans
            .lock()
            .unwrap_or_else(std::sync::PoisonError::into_inner);
        plans.retain(|_, k| k.issued.elapsed() < PLAN_TTL);
        while plans.len() >= MAX_PLANS {
            let Some(oldest) = plans
                .iter()
                .min_by_key(|(_, k)| k.issued)
                .map(|(id, _)| id.clone())
            else {
                break;
            };
            plans.remove(&oldest);
        }
        f(&mut plans)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::assets::fake::FakeHttp;
    use crate::assets::import::SourceKind;
    use crate::assets::import::tests::{pack_zip, project};

    fn importer(root: &Path, http: FakeHttp, local: Vec<PathBuf>) -> Importer<FakeHttp> {
        Importer::new(
            http,
            ImportConfig {
                project_root: root.to_owned(),
                max_bytes: 1 << 26,
                limits: Limits::default(),
                local_roots: local,
                keys: Keys::default(),
                fbx: None,
            },
        )
    }

    #[tokio::test]
    async fn preview_writes_nothing_and_import_runs_the_plan_once() {
        let project = project();
        let url = "https://cdn.example.com/packs/Forest%20Pack.zip";
        let imp = importer(
            project.path(),
            FakeHttp::default().with(url, pack_zip()),
            Vec::new(),
        );
        let args = PreviewArgs {
            request: Request {
                url: Some(url.to_owned()),
                license: Some("CC-BY-4.0".to_owned()),
                ..Request::default()
            },
            ..PreviewArgs::default()
        };
        let preview = imp.preview(&args).await.unwrap();
        assert_eq!(preview.details.license, "CC-BY-4.0");
        assert!(preview.details.attribution);
        assert_eq!(preview.details.dest, "assets/imported/url/forest-pack");
        assert!(!preview.exists);
        assert!(imp.http().requests().is_empty(), "preview downloaded");
        assert!(!project.path().join("assets/imported").exists());
        assert!(imp.planned(&preview.plan).is_some());

        let report = imp.import(&preview.plan).await.unwrap();
        assert_eq!(report.models.len(), 1);
        assert!(report.credits.is_some());
        // Single use.
        let err = imp.import(&preview.plan).await.unwrap_err();
        assert!(err.to_string().contains("preview: true"), "{err}");
        assert!(imp.planned(&preview.plan).is_none());
    }

    #[tokio::test]
    async fn local_kaykit_packs_import_from_allowed_roots() {
        let project = project();
        let downloads = tempfile::tempdir().unwrap();
        let zip = downloads.path().join("KayKit_Forest.zip");
        std::fs::write(&zip, pack_zip()).unwrap();
        let imp = importer(
            project.path(),
            FakeHttp::default(),
            vec![downloads.path().to_owned()],
        );
        let args = PreviewArgs {
            request: Request {
                path: Some(zip),
                source: Some(SourceKind::KayKit),
                ..Request::default()
            },
            dest: Some("assets/models/forest".to_owned()),
            overwrite: false,
        };
        let preview = imp.preview(&args).await.unwrap();
        assert_eq!(preview.details.source, "KayKit");
        assert_eq!(preview.details.license, "CC0-1.0");
        let report = imp.import(&preview.plan).await.unwrap();
        assert_eq!(report.dest, "assets/models/forest");
        assert!(
            project
                .path()
                .join("assets/models/forest/provenance.json")
                .is_file()
        );
    }

    #[tokio::test]
    async fn bad_destinations_fail_at_preview() {
        let project = project();
        let imp = importer(project.path(), FakeHttp::default(), Vec::new());
        let args = PreviewArgs {
            request: Request {
                url: Some("https://cdn.example.com/a.png".to_owned()),
                license: Some("CC0".to_owned()),
                ..Request::default()
            },
            dest: Some("../outside".to_owned()),
            overwrite: false,
        };
        assert!(matches!(
            imp.preview(&args).await,
            Err(ImportError::BadDestination { .. })
        ));
    }
}
