//! Typed inputs of the world-building tools added for ROADMAP A9: camera clip
//! planes, terrain status, placement, explicit-camera screenshots and the
//! Poly Haven asset tools.

use schemars::JsonSchema;
use serde::{Deserialize, Serialize, Serializer};

use super::EntityRef;

/// A clip plane: a distance in metres, or "auto" for the plane the engine
/// derives from the scene (drawables and terrain).
#[derive(Debug, Clone, Copy, PartialEq, Deserialize, JsonSchema)]
#[serde(untagged)]
pub enum ClipPlane {
    /// Distance from the camera in metres.
    Metres(f64),
    /// Return to the plane derived from the scene.
    Auto(AutoKeyword),
}

/// The keyword "auto".
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(rename_all = "lowercase")]
pub enum AutoKeyword {
    /// Derived from the scene.
    Auto,
}

impl Serialize for ClipPlane {
    /// The engine reads `null` as "derived from the scene".
    fn serialize<S: Serializer>(&self, s: S) -> Result<S::Ok, S::Error> {
        match self {
            Self::Metres(m) => s.serialize_f64(*m),
            Self::Auto(_) => s.serialize_none(),
        }
    }
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct PlaceOnGroundParams {
    /// The entity to place (id or unique name); its children move with it.
    pub entity: EntityRef,
    /// Move it to this world [x, z] (metres) first.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub at: Option<[f64; 2]>,
    /// Tilt its up axis to the surface normal (default false).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub align_to_normal: Option<bool>,
    /// Largest tilt in degrees when aligning (0..90, default 30).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub max_tilt_deg: Option<f64>,
    /// Metres added along world up after resting it (negative sinks it).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub offset: Option<f64>,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct ShotCamera {
    /// Camera position [x, y, z] in metres.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub position: Option<[f64; 3]>,
    /// World point [x, y, z] to aim at (instead of yaw/pitch).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub look_at: Option<[f64; 3]>,
    /// Heading in degrees: 0 looks along +X, 90 along +Z.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub yaw_deg: Option<f64>,
    /// Elevation in degrees: positive looks up (-89..89).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub pitch_deg: Option<f64>,
    /// Entity (id or unique name) to fit in view, like `camera_frame`
    /// (instead of position / `look_at`).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub frame: Option<EntityRef>,
    /// Vertical field of view in degrees.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub fov_deg: Option<f64>,
    /// Near clip plane in metres, or "auto".
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub near: Option<ClipPlane>,
    /// Far clip plane in metres, or "auto".
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub far: Option<ClipPlane>,
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AssetSearchParams {
    /// Words to look for in model ids, names, tags and categories (all must
    /// match; case-insensitive), e.g. "pine tree" or "rock moss". Empty lists
    /// the most downloaded models.
    pub query: String,
    /// Only this Poly Haven category, e.g. "nature", "rocks", "furniture".
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub category: Option<String>,
    /// Most results to return (1..25, default 10).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub limit: Option<u32>,
    /// Where to search: "polyhaven" (default), "ambientcg", "sketchfab",
    /// "polypizza". Results from the others are imported with
    /// `asset_import`.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub source: Option<super::SearchSource>,
}

/// Texture resolution of a downloaded model.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
pub enum Resolution {
    /// 1024 px textures (default; enough for most props).
    #[default]
    #[serde(rename = "1k")]
    R1k,
    /// 2048 px textures.
    #[serde(rename = "2k")]
    R2k,
    /// 4096 px textures (large downloads).
    #[serde(rename = "4k")]
    R4k,
}

impl Resolution {
    #[must_use]
    pub fn as_str(self) -> &'static str {
        match self {
            Self::R1k => "1k",
            Self::R2k => "2k",
            Self::R4k => "4k",
        }
    }
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AssetFetchParams {
    /// Poly Haven model id from `asset_search`, e.g. "`fir_sapling`".
    pub id: String,
    /// Texture resolution: "1k" (default), "2k" or "4k".
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub resolution: Option<Resolution>,
    /// Download again even if the model is already in the project.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub overwrite: Option<bool>,
    /// Cook it with quat-cook into a GLB when the cooker is installed
    /// (default true; skipped silently otherwise).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub cook: Option<bool>,
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn clip_planes_map_auto_to_null() {
        let near: ClipPlane = serde_json::from_value(json!(0.5)).unwrap();
        assert_eq!(serde_json::to_value(near).unwrap(), json!(0.5));
        let auto: ClipPlane = serde_json::from_value(json!("auto")).unwrap();
        assert_eq!(serde_json::to_value(auto).unwrap(), json!(null));
        assert!(serde_json::from_value::<ClipPlane>(json!("far")).is_err());
    }
}

/// An asset kind `asset_list` filters by.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(rename_all = "snake_case")]
pub enum AssetKind {
    /// Every kind (the default).
    Any,
    /// glTF / GLB files (for `asset_spawn_model`).
    Model,
    /// glTF files that carry animations (clips for `animator`).
    Animation,
    /// Images for material maps: .png, .jpg, .ktx2, .exr.
    Texture,
    /// Radiance .hdr environments (`environment_set` HDRI).
    Hdri,
    /// Sound files for `audio_source.clip`: .wav, .ogg, .mp3, .flac.
    Audio,
    /// Scene files for `scene_load`.
    Scene,
    /// Other JSON: input maps, behaviour trees, settings.
    Data,
    /// Material shaders (.slang).
    Shader,
    /// Lua gameplay scripts.
    Script,
    /// Colour-grading LUTs (.cube).
    Lut,
    /// Fonts (.ttf, .otf).
    Font,
    /// Text and Markdown.
    Text,
    /// RTS maps (.rtsmap) for `sim_world.map`.
    Map,
    /// Prefabs and prefab variants (`*.prefab.json`).
    Prefab,
    /// Anything else.
    Other,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AssetListParams {
    /// Only this kind (default any).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub kind: Option<AssetKind>,
    /// Project-relative folder to search, e.g. "assets/audio" ("." for the
    /// whole project). Default: the asset folders (assets, sample-assets,
    /// scenes).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub under: Option<String>,
    /// Glob on the path: without a '/', it matches file names ("*.wav");
    /// with one, project-relative paths ("assets/*/*.png"). `*` and `?` stay
    /// within a folder, `**` crosses folders (`**/` also matches none).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub glob: Option<String>,
    /// Most entries to return (1..10000, default 1000).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub limit: Option<u32>,
}
