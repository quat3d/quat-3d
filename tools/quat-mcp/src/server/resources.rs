//! Resources: the fixed ones (scene summary, scripting reference, skill
//! files), the templates that address engine objects (`quat://entity/…`,
//! `quat://script/…`, `quat://shader/…`), completions for the template
//! arguments, and the resource links tools return for what they create.

use percent_encoding::{AsciiSet, NON_ALPHANUMERIC, percent_decode_str, utf8_percent_encode};
use rmcp::ErrorData;
use rmcp::model::{
    CompleteRequestParams, CompleteResult, CompletionInfo, ContentBlock, ReadResourceResult,
    Reference, Resource, ResourceContents, ResourceTemplate,
};
use serde::de::DeserializeOwned;
use serde_json::{Value, json};

use super::outputs;
use super::policy::Link;
use super::{QuatServer, SCENE_SUMMARY_URI, SCRIPTING_REFERENCE_URI};
use crate::client::EngineError;
use crate::content;
use crate::skills;

/// Template of one entity, read as `scene.get` JSON.
pub const ENTITY_TEMPLATE: &str = "quat://entity/{entity}";
/// Template of one Lua script's source.
pub const SCRIPT_TEMPLATE: &str = "quat://script/{+path}";
/// Template of one material shader's source.
pub const SHADER_TEMPLATE: &str = "quat://shader/{name}";

pub const ENTITY_PREFIX: &str = "quat://entity/";
pub const SCRIPT_PREFIX: &str = "quat://script/";
pub const SHADER_PREFIX: &str = "quat://shader/";

/// Characters escaped in a URI path segment (script paths keep their `/`).
const SEGMENT: &AsciiSet = &NON_ALPHANUMERIC
    .remove(b'-')
    .remove(b'_')
    .remove(b'.')
    .remove(b'~');
const PATH: &AsciiSet = &SEGMENT.remove(b'/');

/// The fixed resources (skill files are added by the server when served).
#[must_use]
pub fn fixed() -> Vec<Resource> {
    vec![
        Resource::new(SCENE_SUMMARY_URI, "scene_summary")
            .with_title("Current scene summary")
            .with_description(include_str!("../../content/resources/scene_summary.md").trim())
            .with_mime_type("application/json"),
        Resource::new(SCRIPTING_REFERENCE_URI, "scripting_reference")
            .with_title("Lua scripting reference")
            .with_description(include_str!("../../content/resources/scripting_reference.md").trim())
            .with_mime_type("text/markdown"),
    ]
}

/// The resource templates.
#[must_use]
pub fn templates() -> Vec<ResourceTemplate> {
    vec![
        ResourceTemplate::new(ENTITY_TEMPLATE, "entity")
            .with_title("Entity")
            .with_description(include_str!("../../content/resources/entity.md").trim())
            .with_mime_type("application/json"),
        ResourceTemplate::new(SCRIPT_TEMPLATE, "script")
            .with_title("Lua script")
            .with_description(include_str!("../../content/resources/script.md").trim())
            .with_mime_type("text/x-lua"),
        ResourceTemplate::new(SHADER_TEMPLATE, "shader")
            .with_title("Material shader")
            .with_description(include_str!("../../content/resources/shader.md").trim())
            .with_mime_type("text/x-slang"),
    ]
}

/// `quat://entity/<id>`.
#[must_use]
pub fn entity_uri(id: u64) -> String {
    format!("{ENTITY_PREFIX}{id}")
}

/// `quat://entity/<name>`.
#[must_use]
pub fn entity_name_uri(name: &str) -> String {
    format!("{ENTITY_PREFIX}{}", utf8_percent_encode(name, SEGMENT))
}

/// `uri` in the encoding this server produces (decoded, then re-encoded),
/// so subscriptions match however a client escaped it. Other URIs, and
/// ones that do not decode, are returned unchanged.
#[must_use]
pub fn normalize_uri(uri: &str) -> String {
    let decoded = |rest: &str| decode(rest).ok().filter(|d| !d.is_empty());
    if let Some(name) = uri.strip_prefix(ENTITY_PREFIX).and_then(decoded) {
        return name
            .parse::<u64>()
            .map_or_else(|_| entity_name_uri(&name), entity_uri);
    }
    if let Some(path) = uri.strip_prefix(SCRIPT_PREFIX).and_then(decoded) {
        return script_uri(&path);
    }
    if let Some(name) = uri.strip_prefix(SHADER_PREFIX).and_then(decoded) {
        return shader_uri(&name);
    }
    uri.to_owned()
}

/// `quat://script/<path>`.
#[must_use]
pub fn script_uri(path: &str) -> String {
    format!("{SCRIPT_PREFIX}{}", utf8_percent_encode(path, PATH))
}

/// `quat://shader/<name>`.
#[must_use]
pub fn shader_uri(name: &str) -> String {
    format!("{SHADER_PREFIX}{}", utf8_percent_encode(name, SEGMENT))
}

/// The resource link of kind `link` for a tool's reply (what it created or
/// changed), if the reply names one.
#[must_use]
pub fn link(link: Link, reply: &Value) -> Option<ContentBlock> {
    let resource = match link {
        Link::Entity => reply
            .get("id")
            .and_then(Value::as_u64)
            .map(|id| entity_link(id, reply.get("name").and_then(Value::as_str))),
        Link::Script => reply
            .get("path")
            .and_then(Value::as_str)
            .map(|p| Resource::new(script_uri(p), p).with_mime_type("text/x-lua")),
        Link::Shader => reply
            .get("name")
            .and_then(Value::as_str)
            .map(|n| Resource::new(shader_uri(n), n).with_mime_type("text/x-slang")),
    };
    resource.map(ContentBlock::resource_link)
}

fn entity_link(id: u64, name: Option<&str>) -> Resource {
    Resource::new(entity_uri(id), name.unwrap_or("entity")).with_mime_type("application/json")
}

fn decode(segment: &str) -> Result<String, ErrorData> {
    percent_decode_str(segment)
        .decode_utf8()
        .map(std::borrow::Cow::into_owned)
        .map_err(|_| ErrorData::invalid_params("resource URI is not valid UTF-8", None))
}

/// An entity reference from a URI: a numeric id or a unique name.
fn entity_ref(segment: &str) -> Value {
    segment
        .parse::<u64>()
        .map_or_else(|_| json!(segment), |id| json!(id))
}

fn engine_error(uri: &str, e: &EngineError) -> ErrorData {
    match e.rpc_code() {
        Some(crate::client::code::NOT_FOUND) => {
            ErrorData::resource_not_found(format!("{uri}: {e}"), None)
        }
        Some(crate::client::code::INVALID_PARAMS) => {
            ErrorData::invalid_params(format!("{uri}: {e}"), None)
        }
        _ => ErrorData::internal_error(format!("{uri}: {e}"), None),
    }
}

impl QuatServer {
    /// Read `uri`: a fixed resource, a skill file or a template instance.
    pub(super) async fn read_uri(&self, uri: &str) -> Result<ReadResourceResult, ErrorData> {
        if uri == SCRIPTING_REFERENCE_URI {
            return Ok(ReadResourceResult::new(vec![
                ResourceContents::text(content::SCRIPTING_REFERENCE, uri)
                    .with_mime_type("text/markdown"),
            ]));
        }
        if uri == SCENE_SUMMARY_URI {
            let summary = self
                .scene_summary()
                .await
                .map_err(|e| ErrorData::internal_error(e.to_string(), None))?;
            let text =
                serde_json::to_string_pretty(&summary).unwrap_or_else(|_| summary.to_string());
            return Ok(ReadResourceResult::new(vec![
                ResourceContents::text(text, uri).with_mime_type("application/json"),
            ]));
        }
        if let Some(entity) = uri.strip_prefix(ENTITY_PREFIX).filter(|s| !s.is_empty()) {
            let entity = entity_ref(&decode(entity)?);
            let reply = self
                .engine
                .call("scene.get", Some(json!({ "entity": entity })))
                .await
                .map_err(|e| engine_error(uri, &e))?;
            return Ok(ReadResourceResult::new(vec![
                ResourceContents::text(reply.to_string(), uri).with_mime_type("application/json"),
            ]));
        }
        if let Some(path) = uri.strip_prefix(SCRIPT_PREFIX).filter(|s| !s.is_empty()) {
            let params = json!({ "path": decode(path)? });
            return self
                .read_source(uri, "script.get", params, "text/x-lua")
                .await;
        }
        if let Some(name) = uri.strip_prefix(SHADER_PREFIX).filter(|s| !s.is_empty()) {
            let params = json!({ "name": decode(name)? });
            return self
                .read_source(uri, "shader.get", params, "text/x-slang")
                .await;
        }
        let skills = if self.workflows.skills {
            format!(", {}", skills::catalog().uris())
        } else {
            String::new()
        };
        Err(ErrorData::resource_not_found(
            format!(
                "unknown resource `{uri}`; available: {SCENE_SUMMARY_URI}, \
                 {SCRIPTING_REFERENCE_URI}{skills}, and the templates {ENTITY_TEMPLATE}, \
                 {SCRIPT_TEMPLATE}, {SHADER_TEMPLATE}"
            ),
            None,
        ))
    }

    async fn read_source(
        &self,
        uri: &str,
        method: &str,
        params: Value,
        mime: &str,
    ) -> Result<ReadResourceResult, ErrorData> {
        let reply = self
            .engine
            .call(method, Some(params))
            .await
            .map_err(|e| engine_error(uri, &e))?;
        let source = reply.get("source").and_then(Value::as_str).ok_or_else(|| {
            ErrorData::internal_error(format!("{uri}: {method} returned no `source`"), None)
        })?;
        Ok(ReadResourceResult::new(vec![
            ResourceContents::text(source, uri).with_mime_type(mime),
        ]))
    }

    /// The project's scripts and authored material shaders as resources.
    /// Listed only while quat-mcp is connected to the engine: listing never
    /// opens a connection (the engine may not be running yet). They change
    /// through `script_*` / `shader_*`, which sends `list_changed` to
    /// subscribers.
    pub(super) async fn file_resources(&self) -> Vec<Resource> {
        if !self.engine.is_connected().await {
            return Vec::new();
        }
        let mut out: Vec<Resource> = self
            .script_paths()
            .await
            .into_iter()
            .map(|p| Resource::new(script_uri(&p), p).with_mime_type("text/x-lua"))
            .collect();
        out.extend(
            self.shader_names(true)
                .await
                .into_iter()
                .map(|n| Resource::new(shader_uri(&n), n).with_mime_type("text/x-slang")),
        );
        out
    }

    /// `completion/complete` for the template arguments. Prompt arguments
    /// are free text and get no suggestions. Completion is best effort: when
    /// the engine is not reachable the list is empty.
    pub(super) async fn complete_argument(
        &self,
        request: &CompleteRequestParams,
    ) -> Result<CompleteResult, ErrorData> {
        let prefix = request.argument.value.as_str();
        let values = match (&request.r#ref, request.argument.name.as_str()) {
            (Reference::Resource(r), "entity") if r.uri == ENTITY_TEMPLATE => {
                // Only unique names resolve as `{entity}`.
                let names = self.entity_names(prefix).await;
                let mut seen = std::collections::BTreeMap::<String, usize>::new();
                for n in &names {
                    *seen.entry(n.clone()).or_default() += 1;
                }
                seen.into_iter()
                    .filter(|(_, count)| *count == 1)
                    .map(|(n, _)| n)
                    .collect()
            }
            (Reference::Resource(r), "path") if r.uri == SCRIPT_TEMPLATE => {
                self.script_paths().await
            }
            (Reference::Resource(r), "name") if r.uri == SHADER_TEMPLATE => {
                self.shader_names(false).await
            }
            (Reference::Resource(r), arg) => {
                return Err(ErrorData::invalid_params(
                    format!(
                        "no completion for argument `{arg}` of `{}`; templates: \
                         {ENTITY_TEMPLATE} (entity), {SCRIPT_TEMPLATE} (path), \
                         {SHADER_TEMPLATE} (name)",
                        r.uri
                    ),
                    None,
                ));
            }
            // Prompt arguments are free text.
            _ => Vec::new(),
        };
        let mut values: Vec<String> = values.into_iter().filter(|v| v.contains(prefix)).collect();
        values.sort();
        values.dedup();
        let total = values.len();
        values.truncate(CompletionInfo::MAX_VALUES);
        let has_more = total > values.len();
        let completion =
            CompletionInfo::with_pagination(values, u32::try_from(total).ok(), has_more)
                .map_err(|e| ErrorData::internal_error(e, None))?;
        Ok(CompleteResult::new(completion))
    }

    /// `method`'s reply as the typed result `T`, if the engine answers with one.
    async fn fetch<T: DeserializeOwned>(&self, method: &str, params: Value) -> Option<T> {
        let reply = self.engine.call(method, Some(params)).await.ok()?;
        serde_json::from_value(reply).ok()
    }

    /// Names of up to 200 entities whose name contains `fragment`.
    async fn entity_names(&self, fragment: &str) -> Vec<String> {
        let params = json!({"name_contains": fragment, "limit": 200});
        self.fetch::<outputs::SceneList>("scene.list", params)
            .await
            .map(|l| {
                l.entities
                    .into_iter()
                    .map(|e| e.name)
                    .filter(|n| !n.is_empty())
                    .collect()
            })
            .unwrap_or_default()
    }

    /// Every script's path.
    async fn script_paths(&self) -> Vec<String> {
        self.fetch::<outputs::ScriptList>("script.list", json!({}))
            .await
            .map(|l| l.scripts.into_iter().map(|s| s.path).collect())
            .unwrap_or_default()
    }

    /// Every material shader's name (only the authored ones when
    /// `authored_only`).
    async fn shader_names(&self, authored_only: bool) -> Vec<String> {
        self.fetch::<outputs::ShaderList>("shader.list", json!({}))
            .await
            .map(|l| {
                l.shaders
                    .into_iter()
                    .filter(|s| !(authored_only && s.builtin))
                    .map(|s| s.name)
                    .collect()
            })
            .unwrap_or_default()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn uris_round_trip() {
        assert_eq!(entity_uri(7), "quat://entity/7");
        assert_eq!(
            script_uri("ai/patrol guard.lua"),
            "quat://script/ai/patrol%20guard.lua"
        );
        assert_eq!(
            decode("ai/patrol%20guard.lua").unwrap(),
            "ai/patrol guard.lua"
        );
        assert_eq!(shader_uri("lava"), "quat://shader/lava");
        assert_eq!(entity_ref("12"), json!(12));
        assert_eq!(entity_ref("Tower"), json!("Tower"));
    }

    #[test]
    fn uris_normalize_to_one_spelling() {
        assert_eq!(
            normalize_uri("quat://entity/My Tower"),
            "quat://entity/My%20Tower"
        );
        assert_eq!(
            normalize_uri("quat://entity/My%20Tower"),
            "quat://entity/My%20Tower"
        );
        assert_eq!(normalize_uri("quat://entity/My%2a"), "quat://entity/My%2A");
        assert_eq!(normalize_uri("quat://entity/7"), "quat://entity/7");
        assert_eq!(
            normalize_uri("quat://script/ai/a b.lua"),
            "quat://script/ai/a%20b.lua"
        );
        assert_eq!(
            normalize_uri("quat://scene/summary"),
            "quat://scene/summary"
        );
    }

    #[test]
    fn links_point_at_what_was_made() {
        let l = link(Link::Entity, &json!({"id": 3, "name": "Box"})).expect("link");
        let r = l.as_resource_link().expect("resource link");
        assert_eq!(r.uri, "quat://entity/3");
        assert_eq!(r.name, "Box");
        assert!(link(Link::Entity, &json!({"error": 1})).is_none());
        let l = link(Link::Script, &json!({"path": "coin.lua"})).expect("link");
        assert_eq!(l.as_resource_link().unwrap().uri, "quat://script/coin.lua");
    }

    #[test]
    fn templates_have_descriptions() {
        for t in templates() {
            assert!(
                t.description.as_deref().is_some_and(|d| d.len() > 30),
                "{}",
                t.name
            );
        }
    }
}
