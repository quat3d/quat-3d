//! Per-tool policy: one row per tool holding everything the protocol says
//! about a tool besides its description and input schema — the title, the
//! behaviour hints (read-only / destructive / idempotent / open-world), the
//! icon group, whether results can be large, its output contract, the
//! resource it links to, and whether a call needs the user's confirmation.
//! Each tool group declares its rows next to its tools (`POLICIES` in
//! `<area>_tools.rs`, collected by `tool_groups!`), so adding a tool touches
//! no central list (S9). [`apply`] writes them onto the router's tool
//! definitions; the rule tests below keep them complete and coherent.
//!
//! Every hint is set explicitly: the MCP defaults for an absent hint are the
//! pessimistic ones (`destructiveHint: true`, `openWorldHint: true`), so a
//! tool that only said `idempotentHint` was shown as a destructive
//! open-world tool.

use std::collections::BTreeMap;
use std::sync::{Arc, LazyLock};

use rmcp::handler::server::router::tool::ToolRouter;
use rmcp::model::{JsonObject, MetaObject, ToolAnnotations};
use serde_json::{Value, json};

use super::icons::{self, Group};
use super::{QuatServer, outputs};

/// `_meta` key Claude clients read on a tool definition: the largest result,
/// in characters, they keep inline instead of truncating or spilling to a
/// file.
pub const MAX_RESULT_SIZE_KEY: &str = "anthropic/maxResultSizeChars";
/// The limit given to tools whose results grow with the scene (lists, logs,
/// sources, schemas, profiles).
pub const LARGE_RESULT_CHARS: u64 = 400_000;
/// Name of the argument that confirms a destructive call when the client
/// cannot ask the user (no elicitation support).
pub const CONFIRM_ARG: &str = "confirm";

/// What a tool does to engine or project state.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Effect {
    /// Reads only (`readOnlyHint: true`).
    Read,
    /// Changes state additively or reversibly.
    Write,
    /// May delete or overwrite (`destructiveHint: true`).
    Destructive,
}

/// How large a tool's results can get.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Results {
    /// Bounded and small.
    Small,
    /// Grow with the scene and can exceed a client's default inline size.
    Large,
}

/// The protocol-level facts about one tool.
#[derive(Debug, Clone, Copy)]
pub struct Policy {
    pub name: &'static str,
    pub title: &'static str,
    pub group: Group,
    pub effect: Effect,
    pub idempotent: bool,
    /// Reaches outside the local engine and project (the web).
    pub open_world: bool,
    /// How large results can get.
    pub results: Results,
    /// Asks the user before running (elicitation, or `confirm: true`):
    /// the question, a `MiniJinja` template over the call's arguments
    /// (`content/confirm/<tool>.md`).
    pub confirm: Option<&'static str>,
    /// Ask only when this argument is given (`asset_import` asks when it
    /// runs a `plan`; its previews change nothing).
    pub confirm_when: Option<&'static str>,
    /// Typed result: the `outputSchema` and the check of each reply.
    pub output: Option<outputs::Contract>,
    /// The resource a successful result links to.
    pub link: Option<Link>,
}

/// The kind of resource a tool's result links to (`resources::links`).
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Link {
    /// `quat://entity/<id>` from the reply's `id`.
    Entity,
    /// `quat://script/<path>` from the reply's `path`.
    Script,
    /// `quat://shader/<name>` from the reply's `name`.
    Shader,
}

const fn row(
    name: &'static str,
    title: &'static str,
    group: Group,
    effect: Effect,
    idempotent: bool,
) -> Policy {
    Policy {
        name,
        title,
        group,
        effect,
        idempotent,
        open_world: false,
        results: Results::Small,
        confirm: None,
        confirm_when: None,
        output: None,
        link: None,
    }
}

/// A read-only tool: never destructive, always idempotent.
#[must_use]
pub const fn read(name: &'static str, title: &'static str, group: Group) -> Policy {
    row(name, title, group, Effect::Read, true)
}

/// A tool that changes state without deleting or overwriting anything.
#[must_use]
pub const fn write(name: &'static str, title: &'static str, group: Group, idem: bool) -> Policy {
    row(name, title, group, Effect::Write, idem)
}

/// A tool that may delete or overwrite.
#[must_use]
pub const fn destroy(name: &'static str, title: &'static str, group: Group, idem: bool) -> Policy {
    row(name, title, group, Effect::Destructive, idem)
}

impl Policy {
    #[must_use]
    pub const fn large(mut self) -> Self {
        self.results = Results::Large;
        self
    }

    #[must_use]
    pub const fn open_world(mut self) -> Self {
        self.open_world = true;
        self
    }

    /// Ask the user `question` (a template over the arguments) first.
    #[must_use]
    pub const fn confirm(mut self, question: &'static str) -> Self {
        self.confirm = Some(question);
        self
    }

    /// Confirm only calls that pass the argument `arg` (not null).
    #[must_use]
    pub const fn confirm_when(mut self, arg: &'static str) -> Self {
        self.confirm_when = Some(arg);
        self
    }

    #[must_use]
    pub const fn output(mut self, contract: outputs::Contract) -> Self {
        self.output = Some(contract);
        self
    }

    #[must_use]
    pub const fn link(mut self, link: Link) -> Self {
        self.link = Some(link);
        self
    }

    /// The annotations this policy puts on the tool definition.
    #[must_use]
    pub fn annotations(&self) -> ToolAnnotations {
        ToolAnnotations::with_title(self.title)
            .read_only(self.effect == Effect::Read)
            .destructive(self.effect == Effect::Destructive)
            .idempotent(self.idempotent)
            .open_world(self.open_world)
    }
}

static BY_NAME: LazyLock<BTreeMap<&'static str, &'static Policy>> =
    LazyLock::new(|| QuatServer::policy_rows().map(|p| (p.name, p)).collect());

/// The policy of tool `name`.
#[must_use]
pub fn get(name: &str) -> Option<&'static Policy> {
    BY_NAME.get(name).copied()
}

/// Write the policies onto `router`'s tool definitions: annotations, icons,
/// the result-size hint, output schemas, and the `confirm` argument of the
/// tools that ask first.
pub fn apply<S>(router: &mut ToolRouter<S>) {
    for route in router.map.values_mut() {
        let tool = &mut route.attr;
        let Some(policy) = get(&tool.name) else {
            // `every_tool_has_exactly_one_policy` makes this unreachable.
            tracing::error!("tool {} has no policy row", tool.name);
            continue;
        };
        tool.title = Some(policy.title.to_owned());
        tool.annotations = Some(policy.annotations());
        tool.icons = Some(icons::icons(policy.group).to_vec());
        if policy.results == Results::Large {
            let mut meta = tool.meta.take().unwrap_or_default();
            meta.insert(MAX_RESULT_SIZE_KEY.to_owned(), json!(LARGE_RESULT_CHARS));
            tool.meta = Some(meta);
        }
        if let Some(contract) = &policy.output {
            tool.output_schema = Some(contract.schema());
        }
        if policy.confirm.is_some() {
            tool.input_schema = with_confirm_arg(&tool.input_schema);
        }
    }
}

/// `schema` plus an optional boolean `confirm` property.
fn with_confirm_arg(schema: &Arc<JsonObject>) -> Arc<JsonObject> {
    let mut schema = schema.as_ref().clone();
    let properties = schema
        .entry("properties")
        .or_insert_with(|| Value::Object(JsonObject::new()));
    if let Value::Object(properties) = properties {
        properties.insert(
            CONFIRM_ARG.to_owned(),
            json!({
                "type": "boolean",
                "description": "Only when the client cannot ask the user (no elicitation): \
                                true after the user agreed to this destructive call.",
            }),
        );
    }
    Arc::new(schema)
}

/// The `_meta` a tool definition carries, for tests.
#[must_use]
pub fn result_size_hint(meta: Option<&MetaObject>) -> Option<u64> {
    meta?.get(MAX_RESULT_SIZE_KEY)?.as_u64()
}

#[cfg(test)]
mod tests {
    use std::collections::BTreeSet;

    use super::*;

    #[test]
    fn every_tool_has_exactly_one_policy() {
        let tools: BTreeSet<String> = QuatServer::tools()
            .list_all()
            .into_iter()
            .map(|t| t.name.to_string())
            .collect();
        let rows: BTreeSet<String> = QuatServer::policy_rows()
            .map(|p| p.name.to_owned())
            .collect();
        assert_eq!(
            rows.len(),
            QuatServer::policy_rows().count(),
            "duplicate policy rows"
        );
        assert_eq!(tools, rows, "tools vs policy rows");
    }

    /// The annotation audit: every hint explicit, and coherent with the
    /// tool's name and with each other.
    #[test]
    fn annotations_follow_the_rules() {
        for tool in QuatServer::tools().list_all() {
            let name = tool.name.as_ref();
            let a = tool.annotations.as_ref().expect("annotations");
            let title = a.title.as_deref().expect("annotation title");
            assert_eq!(tool.title.as_deref(), Some(title), "{name}");
            let (Some(ro), Some(de), Some(id), Some(ow)) = (
                a.read_only_hint,
                a.destructive_hint,
                a.idempotent_hint,
                a.open_world_hint,
            ) else {
                panic!("{name}: every hint must be explicit, got {a:?}");
            };
            if ro {
                assert!(!de && id, "{name}: read-only tools are safe and idempotent");
            }
            let reads = ["_get", "_list", "_status", "_schema", "_template", "_check"];
            let reads_prefix = ["engine_info", "engine_methods", "scene_components"];
            if reads.iter().any(|s| name.ends_with(s)) || reads_prefix.contains(&name) {
                assert!(ro, "{name}: getters and lists are read-only");
            }
            let deletes = [
                "_delete",
                "_destroy",
                "_clear",
                "_remove_components",
                "_load",
            ];
            if deletes.iter().any(|s| name.ends_with(s)) || name.contains("_remove_") {
                assert!(de, "{name}: deleting tools are destructive");
            }
            assert_eq!(
                ow,
                matches!(name, "asset_search" | "asset_fetch" | "asset_import"),
                "{name}: only the asset tools reach outside the engine"
            );
        }
    }

    #[test]
    fn only_destructive_tools_ask_for_confirmation() {
        let confirm: BTreeSet<&str> = QuatServer::policy_rows()
            .filter(|p| p.confirm.is_some())
            .map(|p| p.name)
            .collect();
        for p in QuatServer::policy_rows().filter(|p| p.confirm.is_some()) {
            assert_eq!(p.effect, Effect::Destructive, "{}", p.name);
        }
        // Whole-scene and file deletions ask, and so do imports from the web
        // (the licence and size), rewriting game.json in canonical form, and
        // running code in the game (script_call, script_eval, #327); per-entity
        // edits do not.
        assert_eq!(
            confirm,
            BTreeSet::from([
                "asset_import",
                "project_set",
                "scene_clear",
                "scene_load",
                "script_call",
                "script_delete",
                "script_eval",
                "shader_delete"
            ])
        );
        for tool in QuatServer::tools().list_all() {
            let has_arg = tool
                .input_schema
                .get("properties")
                .and_then(|p| p.get(CONFIRM_ARG))
                .is_some();
            assert_eq!(
                has_arg,
                confirm.contains(tool.name.as_ref()),
                "{}",
                tool.name
            );
        }
    }

    #[test]
    fn every_confirmation_question_file_is_used() {
        let dir = concat!(env!("CARGO_MANIFEST_DIR"), "/content/confirm");
        for entry in std::fs::read_dir(dir).expect("content/confirm exists") {
            let path = entry.expect("entry").path();
            let stem = path.file_stem().and_then(|s| s.to_str()).expect("name");
            let text = std::fs::read_to_string(&path).expect("readable");
            let row = get(stem).unwrap_or_else(|| panic!("{stem}.md names no tool"));
            assert_eq!(
                row.confirm,
                Some(text.as_str()),
                "{stem}.md is not its question"
            );
        }
    }

    #[test]
    fn large_results_carry_the_size_hint() {
        for tool in QuatServer::tools().list_all() {
            let policy = get(&tool.name).expect("policy");
            let hint = result_size_hint(tool.meta.as_ref());
            assert_eq!(
                hint,
                (policy.results == Results::Large).then_some(LARGE_RESULT_CHARS),
                "{}",
                tool.name
            );
        }
    }

    #[test]
    fn every_tool_has_light_and_dark_icons() {
        for tool in QuatServer::tools().list_all() {
            let icons = tool.icons.as_ref().expect("icons");
            assert_eq!(icons.len(), 2, "{}", tool.name);
            for icon in icons {
                assert!(icon.src.starts_with("data:image/svg+xml;base64,"));
                assert_eq!(icon.mime_type.as_deref(), Some("image/svg+xml"));
                assert!(icon.theme.is_some());
            }
        }
    }
}
