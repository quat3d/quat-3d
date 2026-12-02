//! Unpacking downloaded asset packs (#293). Archives are untrusted: every
//! entry name is validated (no absolute paths, `..`, symlinks or hidden
//! files), compressed size, unpacked size and entry count are capped, and
//! only asset file types are kept; nothing is written outside the staging
//! directory.

use std::io::{Cursor, Read};
use std::path::{Path, PathBuf};

use thiserror::Error;

use super::paths::safe_pack_relative;

/// File types an import may land: models, textures, environment maps,
/// audio, and licence / readme text from the pack.
pub const ALLOWED_EXTENSIONS: &[&str] = &[
    // Models: glTF, and FBX, converted to GLB on import (#338); OBJ and the
    // rest are reported, not imported.
    "gltf", "glb", "bin", "fbx", // Textures and environment maps.
    "png", "jpg", "jpeg", "ktx2", "hdr", "exr",
    // Texture formats FBX packs reference; the conversion stores them as PNG.
    "tga", "bmp", "psd", // Audio.
    "ogg", "wav", // The pack's own licence and readme.
    "txt", "md",
];

/// Model formats the engine cannot load; their presence is reported.
pub const OTHER_MODEL_EXTENSIONS: &[&str] = &["obj", "dae", "blend", "3ds", "stl", "usdz"];

/// Limits on one archive.
#[derive(Debug, Clone, Copy)]
pub struct Limits {
    /// Total of the entries' unpacked sizes.
    pub max_unpacked_bytes: u64,
    /// Entries in the archive (all of them, kept or not).
    pub max_entries: usize,
}

impl Default for Limits {
    fn default() -> Self {
        Self {
            max_unpacked_bytes: 2 * 1024 * 1024 * 1024,
            max_entries: 20_000,
        }
    }
}

/// Why an archive was refused.
#[derive(Debug, Error)]
pub enum ArchiveError {
    #[error("not a readable zip archive: {0}")]
    Corrupt(String),
    #[error("the archive has {count} entries, over the limit of {limit}")]
    TooManyEntries { count: usize, limit: usize },
    #[error("the archive unpacks to more than {limit} bytes")]
    TooLarge { limit: u64 },
    #[error("refusing archive entry `{name}`: {reason}")]
    UnsafeEntry { name: String, reason: &'static str },
    #[error("{path}: {source}")]
    Io {
        path: String,
        source: std::io::Error,
    },
}

/// What unpacking kept and skipped.
#[derive(Debug, Clone, Default)]
pub struct Unpacked {
    /// Files written, relative to the destination.
    pub files: Vec<PathBuf>,
    /// Bytes written.
    pub bytes: u64,
    /// Entries skipped because of their type (names, at most 50).
    pub skipped: Vec<String>,
    /// Model files in formats the engine cannot load (FBX, OBJ, ...).
    pub other_models: Vec<String>,
}

/// The lowercase extension of `path`.
#[must_use]
pub fn extension(path: &Path) -> Option<String> {
    path.extension()
        .and_then(|e| e.to_str())
        .map(str::to_ascii_lowercase)
}

/// Whether a file of this name may be imported.
#[must_use]
pub fn allowed(path: &Path) -> bool {
    extension(path).is_some_and(|e| ALLOWED_EXTENSIONS.contains(&e.as_str()))
}

/// Unpacks the zip archive `data` into `dest`, keeping only allowed file
/// types. Entry names are made safe with [`safe_pack_relative`] after dropping
/// macOS resource forks (`__MACOSX/`), which are skipped. Directory entries
/// are implied by their files.
///
/// # Errors
/// [`ArchiveError`] for a corrupt archive, an unsafe entry (absolute, `..`,
/// symlink, encrypted), or a cap exceeded; files already written stay in
/// `dest` (the caller's staging directory, which it discards).
pub fn unpack_zip(data: &[u8], dest: &Path, limits: Limits) -> Result<Unpacked, ArchiveError> {
    let mut zip = zip::ZipArchive::new(Cursor::new(data))
        .map_err(|e| ArchiveError::Corrupt(e.to_string()))?;
    if zip.len() > limits.max_entries {
        return Err(ArchiveError::TooManyEntries {
            count: zip.len(),
            limit: limits.max_entries,
        });
    }
    let mut out = Unpacked::default();
    let mut budget = limits.max_unpacked_bytes;
    for i in 0..zip.len() {
        let mut entry = zip
            .by_index(i)
            .map_err(|e| ArchiveError::Corrupt(e.to_string()))?;
        let name = entry
            .name()
            .map_err(|e| ArchiveError::Corrupt(e.to_string()))?
            .into_owned();
        let unsafe_entry = |reason| ArchiveError::UnsafeEntry {
            name: name.clone(),
            reason,
        };
        if entry.is_symlink() {
            return Err(unsafe_entry("symbolic links are not allowed"));
        }
        if entry.encrypted() {
            return Err(unsafe_entry("encrypted entries are not supported"));
        }
        if entry.is_dir() {
            continue;
        }
        if name.starts_with("__MACOSX/")
            || name.rsplit('/').next().is_some_and(|f| f.starts_with('.'))
        {
            continue;
        }
        let Some(rel) = safe_pack_relative(&name) else {
            return Err(unsafe_entry("not a safe relative path"));
        };
        let ext = extension(&rel).unwrap_or_default();
        if OTHER_MODEL_EXTENSIONS.contains(&ext.as_str()) {
            out.other_models.push(name.clone());
        }
        if !allowed(&rel) {
            if out.skipped.len() < 50 {
                out.skipped.push(name.clone());
            }
            continue;
        }
        // The declared size is a hint; the read below enforces the budget.
        if entry.size() > budget {
            return Err(ArchiveError::TooLarge {
                limit: limits.max_unpacked_bytes,
            });
        }
        let path = dest.join(&rel);
        let io = |source| ArchiveError::Io {
            path: path.display().to_string(),
            source,
        };
        if path.exists() {
            return Err(unsafe_entry("duplicate entry"));
        }
        if let Some(parent) = path.parent() {
            std::fs::create_dir_all(parent).map_err(io)?;
        }
        // Streamed to the file: at most `budget + 1` bytes are read, and
        // memory stays at the copy buffer however large the entry is.
        let mut file = std::fs::File::create(&path).map_err(io)?;
        let len = std::io::copy(&mut (&mut entry).take(budget + 1), &mut file)
            .map_err(|e| ArchiveError::Corrupt(format!("{name}: {e}")))?;
        if len > budget {
            return Err(ArchiveError::TooLarge {
                limit: limits.max_unpacked_bytes,
            });
        }
        budget -= len;
        out.bytes += len;
        out.files.push(rel);
    }
    Ok(out)
}

#[cfg(test)]
pub(super) mod tests {
    use std::io::Write;

    use zip::write::SimpleFileOptions;

    use super::*;

    /// A zip of `(name, body)` entries, stored uncompressed.
    pub(crate) fn zip_of(entries: &[(&str, &[u8])]) -> Vec<u8> {
        let mut w = zip::ZipWriter::new(Cursor::new(Vec::new()));
        let opts = SimpleFileOptions::default().compression_method(zip::CompressionMethod::Stored);
        for (name, body) in entries {
            if name.ends_with('/') {
                w.add_directory(*name, opts).unwrap();
            } else {
                w.start_file(*name, opts).unwrap();
                w.write_all(body).unwrap();
            }
        }
        w.finish().unwrap().into_inner()
    }

    fn unpack(data: &[u8], limits: Limits) -> (tempfile::TempDir, Result<Unpacked, ArchiveError>) {
        let dir = tempfile::tempdir().unwrap();
        let r = unpack_zip(data, dir.path(), limits);
        (dir, r)
    }

    #[test]
    fn keeps_asset_files_and_skips_the_rest() {
        let data = zip_of(&[
            ("Pack/", b""),
            ("Pack/Models/glTF/tree.gltf", b"{}"),
            ("Pack/Models/glTF/tree.bin", b"bin"),
            ("Pack/Models/FBX/tree.fbx", b"fbx"),
            ("Pack/Models/OBJ/tree.obj", b"obj"),
            ("Pack/Textures/bark.png", b"png"),
            ("Pack/License.txt", b"CC0"),
            ("Pack/preview.exe", b"MZ"),
            ("__MACOSX/Pack/._tree.gltf", b"junk"),
            ("Pack/.DS_Store", b"junk"),
        ]);
        let (dir, r) = unpack(&data, Limits::default());
        let u = r.unwrap();
        assert_eq!(u.files.len(), 5);
        assert!(dir.path().join("Pack/Models/glTF/tree.gltf").is_file());
        // FBX lands (it is converted on import, #338); OBJ does not.
        assert!(dir.path().join("Pack/Models/FBX/tree.fbx").is_file());
        assert!(!dir.path().join("Pack/preview.exe").exists());
        assert!(!dir.path().join("__MACOSX").exists());
        assert_eq!(u.other_models, vec!["Pack/Models/OBJ/tree.obj"]);
        assert!(u.skipped.contains(&"Pack/preview.exe".to_owned()));
        assert_eq!(u.bytes, 2 + 3 + 3 + 3 + 3);
    }

    #[test]
    fn zip_slip_is_refused() {
        for name in [
            "../evil.png",
            "Pack/../../evil.png",
            "/etc/evil.png",
            "C:/evil.png",
            "Pack\\..\\evil.png",
        ] {
            let data = zip_of(&[(name, b"x")]);
            let (dir, r) = unpack(&data, Limits::default());
            assert!(
                matches!(r, Err(ArchiveError::UnsafeEntry { .. })),
                "{name}: {r:?}"
            );
            assert_eq!(std::fs::read_dir(dir.path()).unwrap().count(), 0, "{name}");
        }
    }

    #[test]
    fn symlinks_are_refused() {
        let mut w = zip::ZipWriter::new(Cursor::new(Vec::new()));
        w.add_symlink("link.png", "/etc/passwd", SimpleFileOptions::default())
            .unwrap();
        let data = w.finish().unwrap().into_inner();
        let (_dir, r) = unpack(&data, Limits::default());
        assert!(matches!(r, Err(ArchiveError::UnsafeEntry { .. })), "{r:?}");
    }

    #[test]
    fn caps_are_enforced() {
        let big = vec![0u8; 4096];
        let data = zip_of(&[("a.png", &big), ("b.png", &big)]);
        let (_dir, r) = unpack(
            &data,
            Limits {
                max_unpacked_bytes: 6000,
                max_entries: 100,
            },
        );
        assert!(matches!(r, Err(ArchiveError::TooLarge { .. })), "{r:?}");

        let names: Vec<String> = (0..20).map(|i| format!("f{i}.png")).collect();
        let entries: Vec<(&str, &[u8])> = names.iter().map(|n| (n.as_str(), &b"x"[..])).collect();
        let (_dir, r) = unpack(
            &zip_of(&entries),
            Limits {
                max_unpacked_bytes: 1 << 20,
                max_entries: 10,
            },
        );
        assert!(
            matches!(
                r,
                Err(ArchiveError::TooManyEntries {
                    count: 20,
                    limit: 10
                })
            ),
            "{r:?}"
        );
    }

    #[test]
    fn a_compressed_bomb_stops_at_the_budget() {
        let mut w = zip::ZipWriter::new(Cursor::new(Vec::new()));
        let opts =
            SimpleFileOptions::default().compression_method(zip::CompressionMethod::Deflated);
        w.start_file("bomb.png", opts).unwrap();
        w.write_all(&vec![0u8; 1 << 20]).unwrap();
        let data = w.finish().unwrap().into_inner();
        assert!(data.len() < 64 * 1024);
        let (_dir, r) = unpack(
            &data,
            Limits {
                max_unpacked_bytes: 100_000,
                max_entries: 10,
            },
        );
        assert!(matches!(r, Err(ArchiveError::TooLarge { .. })), "{r:?}");
    }

    #[test]
    fn garbage_is_corrupt() {
        let (_dir, r) = unpack(b"not a zip", Limits::default());
        assert!(matches!(r, Err(ArchiveError::Corrupt(_))));
    }
}
