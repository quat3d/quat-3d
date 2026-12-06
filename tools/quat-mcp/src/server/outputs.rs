//! Structured output for the stable tools: typed result shapes (their
//! schemas are the tools' `outputSchema`) and the check that turns an engine
//! reply into `structuredContent`. Shapes follow `docs/remote-control.md`;
//! fields the engine may add later are allowed, so only a removed or
//! retyped field breaks the contract (and `reply_matches` reports it).

use std::sync::Arc;

use rmcp::handler::server::tool::schema_for_type;
use rmcp::model::JsonObject;
use schemars::JsonSchema;
use serde::Deserialize;
use serde::de::DeserializeOwned;
use serde_json::Value;

/// `engine_info`.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct EngineInfo {
    /// Always "quat-3d".
    pub engine: String,
    /// Frames rendered since start.
    pub frame: u64,
    /// Live entities.
    pub entities: u64,
    /// In play mode.
    pub playing: bool,
    /// Simulation paused (`debug_pause`).
    #[serde(default)]
    pub paused: Option<bool>,
    /// Running with the editor.
    pub editor: bool,
}

/// One entity in a `scene_list` page.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct EntitySummary {
    /// Entity id.
    pub id: u64,
    /// Entity name (unique names can be used instead of ids).
    pub name: String,
    /// Parent id, or null at the root.
    pub parent: Option<u64>,
    /// Component names.
    pub components: Vec<String>,
    /// World position [x, y, z] in metres.
    pub world_position: [f64; 3],
    /// World-space bounds of the subtree `{min, max}`, or null.
    pub world_bounds: Option<Value>,
}

/// `scene_list`.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct SceneList {
    /// Entities matching the filter (before `limit` / `offset`).
    pub total: u64,
    /// This page.
    pub entities: Vec<EntitySummary>,
}

/// `scene_create`.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct Created {
    /// The new entity's id.
    pub id: u64,
    /// Its name.
    pub name: String,
}

/// `scene_duplicate`.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct Duplicated {
    /// The copy's id (the root of the copied tree).
    pub id: u64,
    /// The copy's name.
    pub name: String,
    /// Every entity created, the root first, then its descendants
    /// breadth-first.
    pub ids: Vec<u64>,
}

/// `scene_destroy` and `scene_clear`.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct Destroyed {
    /// Entities removed, children included.
    pub destroyed: u64,
}

/// `scene_save` and `scene_load`.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct SceneFile {
    /// Project-relative path of the scene file.
    pub path: String,
    /// `scene_load`: asset references refused (outside the project) and
    /// loaded around, each naming the entity and the field.
    #[serde(default)]
    pub warnings: Option<Vec<String>>,
}

/// `world_ground_height`.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct GroundHeights {
    /// Height per point, null where no terrain tile is loaded.
    pub heights: Vec<Option<f64>>,
    /// Tiles are still generating; retry for the nulls.
    pub generating: bool,
}

/// `net_status`: the networked session (`QUAT_HOST` / `QUAT_JOIN`).
#[derive(Debug, Deserialize, JsonSchema)]
pub struct NetStatus {
    /// `offline`, `host` or `client`.
    pub role: String,
    /// The player character the session drives, if any.
    pub character: Option<u64>,
    /// Host: peers connected, handshaking or authenticated.
    #[serde(default)]
    pub peers: Option<u64>,
    /// Host: peers that presented the join token.
    #[serde(default)]
    pub authenticated: Option<u64>,
    /// Host: the client controlling the player character (null: the host).
    #[serde(default)]
    pub player_owner: Option<u64>,
    /// Client: connected, hello sent, inputs flowing.
    #[serde(default)]
    pub in_session: Option<bool>,
    /// Client: why the last connection ended (0: it has not).
    #[serde(default)]
    pub end_reason: Option<i64>,
    /// Client: `end_reason` in words.
    #[serde(default)]
    pub end_reason_name: Option<String>,
    /// Client: host poses held for replicated entities.
    #[serde(default)]
    pub replicated_targets: Option<u64>,
}

/// `terrain_status.far_field`: the coarse levels drawn out to the horizon.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct FarFieldStatus {
    /// Levels generated and drawn.
    pub levels_loaded: u64,
    /// Levels configured (`far_levels`).
    pub levels_wanted: u64,
    /// Distance drawn this frame, metres: the geometric horizon, capped by
    /// `view_distance` and the far field's coverage.
    pub horizon: f64,
}

/// `terrain_status`.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct TerrainStatus {
    /// The scene has terrain; the other fields come only when true.
    pub present: bool,
    /// Terrain entity id.
    #[serde(default)]
    pub entity: Option<u64>,
    /// Tiles stream around the camera.
    #[serde(default)]
    pub streaming: Option<bool>,
    /// Tiles are still generating.
    #[serde(default)]
    pub generating: Option<bool>,
    /// Loaded tiles.
    #[serde(default)]
    pub tiles_loaded: Option<u64>,
    /// Tiles wanted around the anchor.
    #[serde(default)]
    pub tiles_wanted: Option<u64>,
    /// Streaming anchor [x, z].
    #[serde(default)]
    pub anchor: Option<Value>,
    /// Tile edge in metres.
    #[serde(default)]
    pub tile_size: Option<f64>,
    /// Loaded bounds `{min, max}`, or null.
    #[serde(default)]
    pub bounds: Option<Value>,
    /// The far field (R27.2): streamed worlds only.
    #[serde(default)]
    pub far_field: Option<FarFieldStatus>,
    /// Terrain patches drawn for the camera (CDLOD).
    #[serde(default)]
    pub patches: Option<u64>,
    /// Terrain triangles drawn for the camera.
    #[serde(default)]
    pub triangles: Option<u64>,
}

/// `physics_get_gravity` and `physics_set_gravity`.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct Gravity {
    /// Gravity [x, y, z] in m/s².
    pub gravity: [f64; 3],
    /// Its length in m/s².
    pub magnitude: f64,
}

/// One script in `script_list`.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct ScriptEntry {
    /// Path under assets/scripts/.
    pub path: String,
    /// Size in bytes.
    pub bytes: u64,
    /// Entities whose `script` component uses it.
    pub entities: Value,
    /// Load / runtime status, with errors as `file:line`.
    #[serde(default)]
    pub status: Option<Value>,
}

/// `script_list`.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct ScriptList {
    /// Every script.
    pub scripts: Vec<ScriptEntry>,
    /// The script runtime is running (play mode).
    pub running: bool,
}

/// One material shader in `shader_list`.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct ShaderEntry {
    /// Shader name.
    pub name: String,
    /// Built-in (cannot be edited or deleted).
    pub builtin: bool,
    /// Source path.
    pub path: String,
    /// Compile state.
    pub state: String,
    /// Successful hot reloads.
    pub reloads: u64,
    /// Errors of the last compile.
    pub errors: Value,
}

/// `shader_list`.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct ShaderList {
    /// Every material shader.
    pub shaders: Vec<ShaderEntry>,
    /// The engine can compile shaders (slangc available).
    pub can_compile: bool,
}

/// `events_poll`.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct EventsPage {
    /// Events after `since`, oldest first: `{seq, kind, time_s, entity_a, entity_b, ...}`.
    pub events: Vec<Value>,
    /// Pass as `since` next time.
    pub cursor: u64,
    /// More events are waiting.
    pub more: bool,
    /// Events lost between `since` and `cursor`.
    pub dropped: u64,
    /// Oldest sequence number still readable.
    pub oldest_seq: u64,
    /// Newest sequence number.
    pub last_seq: u64,
    /// Ring size.
    pub capacity: u64,
    /// The feed read: "physics" or "scene".
    #[serde(default)]
    pub stream: Option<String>,
    /// The ring's run id; it changes when the engine restarts.
    #[serde(default)]
    pub run: Option<String>,
}

/// `project_build_status`.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct BuildStatus {
    /// Build job id.
    pub job: u64,
    /// running, succeeded, failed.
    pub state: String,
    /// 0..1.
    pub progress: f64,
    /// Current step number.
    pub step: u64,
    /// Number of steps.
    pub steps: u64,
    /// Current step.
    pub step_name: String,
    /// Package archive (project-relative), when done.
    #[serde(default)]
    pub package: Option<String>,
    /// Package folder (project-relative), when done.
    #[serde(default)]
    pub folder: Option<String>,
    /// Why it failed.
    #[serde(default)]
    pub error: Option<String>,
    /// Seconds since the build started.
    pub elapsed_s: f64,
    /// Log tail.
    pub log: Vec<String>,
}

/// `scatter_stroke`.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct ScatterStroke {
    /// The painted entity's id.
    pub entity: u64,
    /// Strokes in its brush now.
    pub strokes: u64,
    /// The stroke's seed (given or derived).
    pub seed: u32,
}

/// `scatter_undo`.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct ScatterUndo {
    /// The entity's id.
    pub entity: u64,
    /// Strokes removed.
    pub removed: u64,
    /// Strokes left.
    pub strokes: u64,
}

/// `scatter_info`.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct ScatterInfo {
    /// The entity's id.
    pub entity: u64,
    /// Placements in its instanced mesh.
    pub instances: u64,
    /// Generations so far.
    pub generation: u64,
    /// Placements from the scatter's area, curve or surface.
    pub from_scatter: u64,
    /// Placements after the brush strokes.
    pub after_brush: u64,
    /// Masks on the entity.
    pub masks: u64,
    /// Strokes in its brush.
    pub strokes: u64,
    /// The newest strokes, as the scene file stores them.
    #[serde(default)]
    pub recent_strokes: Option<Vec<Value>>,
    /// Why the scatter placed nothing it was asked to.
    #[serde(default)]
    pub warning: Option<String>,
}

/// One recipe's counts in [`BiomePreview`].
#[derive(Debug, Deserialize, JsonSchema)]
pub struct BiomeRecipeCount {
    /// Index into the biome's `recipes`.
    pub index: u32,
    /// The recipe's name.
    pub name: String,
    /// Whether the recipe is enabled (a disabled one places nothing).
    pub enabled: bool,
    /// Lattice cells whose candidate fell in the tiles / region.
    pub candidates: u64,
    /// Candidates placed.
    pub kept: u64,
    /// Kept by their own rules, cleared by a higher-priority recipe.
    pub suppressed: u64,
    /// Waiting for a competitor's tile to stream in.
    pub pending: u64,
    /// Kept per hectare of the area covered.
    pub per_hectare: f64,
}

/// One placement in [`BiomePreview`].
#[derive(Debug, Deserialize, JsonSchema)]
pub struct BiomeSample {
    /// Index of the recipe that placed it.
    pub recipe: u32,
    /// World position [x, y, z] (metres).
    pub position: [f64; 3],
    /// Rotation quaternion [x, y, z, w].
    pub rotation: [f64; 4],
    /// Uniform scale.
    pub scale: f64,
}

/// `biome_preview`.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct BiomePreview {
    /// The biome entity's id.
    pub entity: u64,
    /// The biome's seed.
    pub seed: u32,
    /// Resident terrain tiles evaluated.
    pub tiles: u64,
    /// Ground area covered (square metres).
    pub area_m2: f64,
    /// Placements kept, all recipes.
    pub kept: u64,
    /// Per-recipe counts.
    pub recipes: Vec<BiomeRecipeCount>,
    /// An even spread of the placements.
    pub samples: Vec<BiomeSample>,
    /// Why nothing could be placed.
    #[serde(default)]
    pub warning: Option<String>,
}

/// `biome_status`.
#[derive(Debug, Deserialize, JsonSchema)]
pub struct BiomeStatus {
    /// Whether a biome is being placed around the camera.
    pub active: bool,
    /// Resident (block, recipe) jobs.
    pub jobs: u64,
    /// Jobs whose instances are written.
    pub placed: u64,
    /// Jobs dropped by the instance or arena budget (the farthest, lowest priority).
    pub dropped: u64,
    /// Instances in the pool.
    pub instances: u64,
    /// Chunks taken.
    pub chunks: u64,
    /// The pool's size in chunks.
    pub budget_chunks: u64,
    /// Instances per chunk.
    pub chunk_instances: u64,
    /// Jobs counted this frame.
    pub counting: u64,
    /// Jobs written this frame.
    pub writing: u64,
    /// Draw records (placements times model parts) the arena has room for.
    pub arena_capacity: u64,
    /// The most the device allows: `biome.arena_instances` is clamped to it.
    pub arena_limit: u64,
    /// Why the arena could not be allocated (capacity 0 until a retry succeeds).
    #[serde(default)]
    pub arena_error: Option<String>,
    /// Draw records it holds.
    pub arena_used: u64,
    /// Placed jobs and parts waiting for free arena chunks.
    pub arena_waiting: u64,
    /// Enabled recipes whose model has no drawable parts.
    pub unresolved: u64,
    /// Bending records whose wind was evaluated this frame.
    pub wind_records: u64,
    /// Bending recipe parts left still because the per-frame wind budget was full.
    pub wind_dropped: u64,
}

/// A stable tool's output contract: its `outputSchema` and the check that
/// a reply honours it. Built with [`contract`] in the tool's policy row.
#[derive(Clone, Copy)]
pub struct Contract {
    schema: fn() -> Arc<JsonObject>,
    check: fn(&Value) -> Result<(), String>,
}

impl std::fmt::Debug for Contract {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("Contract").finish_non_exhaustive()
    }
}

impl Contract {
    /// The tool's `outputSchema`.
    #[must_use]
    pub fn schema(&self) -> Arc<JsonObject> {
        (self.schema)()
    }

    /// Check an engine reply against the contract.
    ///
    /// # Errors
    /// The reply lacks a field of the contract or has one of the wrong type.
    pub fn check(&self, reply: &Value) -> Result<(), String> {
        (self.check)(reply)
    }
}

/// The contract of result type `T`.
#[must_use]
pub const fn contract<T: JsonSchema + DeserializeOwned + 'static>() -> Contract {
    Contract {
        schema: schema_of::<T>,
        check: check::<T>,
    }
}

fn check<T: DeserializeOwned>(v: &Value) -> Result<(), String> {
    T::deserialize(v).map(|_| ()).map_err(|e| e.to_string())
}

fn schema_of<T: JsonSchema + 'static>() -> Arc<JsonObject> {
    // The deserialize contract: these types describe what the engine sends
    // (fields with `#[serde(default)]` are optional), not what they write.
    let mut schema = schema_for_type::<T>().as_ref().clone();
    schema.remove("title");
    schema.remove("description");
    Arc::new(schema)
}

#[cfg(test)]
mod tests {
    use serde_json::json;

    use super::*;

    #[test]
    fn schemas_are_objects() {
        for c in [
            contract::<EngineInfo>(),
            contract::<TerrainStatus>(),
            contract::<BuildStatus>(),
        ] {
            let schema = c.schema();
            assert_eq!(schema.get("type"), Some(&json!("object")));
            assert!(schema.get("properties").is_some());
        }
    }

    #[test]
    fn replies_are_checked_but_extra_fields_pass() {
        let info = contract::<EngineInfo>();
        let ok = json!({"engine":"quat-3d","frame":1,"entities":2,"playing":false,
                        "editor":true,"future_field":1});
        assert!(info.check(&ok).is_ok());
        let e = info
            .check(&json!({"engine":"quat-3d","frame":1}))
            .unwrap_err();
        assert!(e.contains("entities"), "{e}");
        assert!(
            contract::<TerrainStatus>()
                .check(&json!({"present": false}))
                .is_ok()
        );
    }
}
