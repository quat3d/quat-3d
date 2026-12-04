//! Inputs of the decal tools (`decal_place`, `decal_edit`, `decal_remove`,
//! `decal_query`; docs/remote-control.md "Decals"). The engine range-checks
//! every value and names the field in its errors.

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

use super::{Color, EntityRef};

/// Every field a decal can carry, in a struct with `head` fields first
/// (`decal_place` and `decal_edit` take the same set; serde cannot flatten
/// a struct and still refuse unknown fields).
macro_rules! decal_params {
    ($(#[$meta:meta])* $name:ident { $($head:tt)* }) => {
        $(#[$meta])*
        #[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
        #[serde(deny_unknown_fields)]
        pub struct $name {
            $($head)*
            /// The surface's normal there: the decal projects onto the surface along
            /// -normal (default [0, 1, 0], a floor).
            #[serde(default, skip_serializing_if = "Option::is_none")]
            pub normal: Option<[f64; 3]>,
            /// [width, height] in metres, 0.01..1000, or one number for a square.
            #[serde(default, skip_serializing_if = "Option::is_none")]
            pub size: Option<DecalSize>,
            /// How far the box reaches either side of the surface, metres (default 0.5).
            #[serde(default, skip_serializing_if = "Option::is_none")]
            pub depth: Option<f64>,
            /// Turn about the normal, degrees, -360..360.
            #[serde(default, skip_serializing_if = "Option::is_none")]
            pub rotation_deg: Option<f64>,
            /// Albedo texture (project-relative .png / .jpg / .ktx2); its alpha shapes the decal.
            #[serde(default, skip_serializing_if = "Option::is_none")]
            pub albedo: Option<String>,
            /// Tangent-space normal map (project-relative .png / .jpg / .ktx2).
            #[serde(default, skip_serializing_if = "Option::is_none")]
            pub normal_map: Option<String>,
            /// Packed occlusion / roughness / metallic texture (glTF layout: G roughness, B metallic).
            #[serde(default, skip_serializing_if = "Option::is_none")]
            pub orm: Option<String>,
            /// Tint multiplied with the albedo: "#rrggbb" or linear [r, g, b].
            #[serde(default, skip_serializing_if = "Option::is_none")]
            pub color: Option<Color>,
            /// 0..1 (default 1).
            #[serde(default, skip_serializing_if = "Option::is_none")]
            pub opacity: Option<f64>,
            /// 0..1; multiplies the orm texture's G (default 1).
            #[serde(default, skip_serializing_if = "Option::is_none")]
            pub roughness: Option<f64>,
            /// 0..1; multiplies the orm texture's B (default 0).
            #[serde(default, skip_serializing_if = "Option::is_none")]
            pub metallic: Option<f64>,
            /// 0..4, scales the normal map's bumps (default 1).
            #[serde(default, skip_serializing_if = "Option::is_none")]
            pub normal_strength: Option<f64>,
            /// Emitted luminance of the `emissive` channel, cd/m² linear [r, g, b]
            /// 0..1e6 (default [0, 0, 0]); it adds to the surface's own emission.
            #[serde(default, skip_serializing_if = "Option::is_none")]
            pub emissive_nits: Option<[f64; 3]>,
            /// `GBuffer` channels written (default albedo, normal, roughness).
            #[serde(default, skip_serializing_if = "Option::is_none")]
            pub channels: Option<Vec<DecalChannel>>,
            /// [start, end] degrees 0..90: full opacity on surfaces tilted less than
            /// start from the normal, none past end (default [60, 80]).
            #[serde(default, skip_serializing_if = "Option::is_none")]
            pub angle_fade: Option<[f64; 2]>,
            /// 0..1: fraction of the depth over which it fades toward the box faces (default 0.1).
            #[serde(default, skip_serializing_if = "Option::is_none")]
            pub edge_fade: Option<f64>,
            /// Higher draws on top (default 0; equal orders draw in entity order).
            #[serde(default, skip_serializing_if = "Option::is_none")]
            pub sort_order: Option<i32>,
            /// Not drawn beyond this camera distance, metres; 0 = always (default 0).
            #[serde(default, skip_serializing_if = "Option::is_none")]
            pub fade_distance: Option<f64>,
            /// Metres over which it fades out before `fade_distance` (default 5).
            #[serde(default, skip_serializing_if = "Option::is_none")]
            pub fade_length: Option<f64>,
        }
    };
}

/// A decal's size: [width, height] metres, or one number for a square.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(untagged)]
pub enum DecalSize {
    /// Width and height.
    Rect([f64; 2]),
    /// Square.
    Square(f64),
}

/// A `GBuffer` channel a decal writes.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(rename_all = "lowercase")]
pub enum DecalChannel {
    /// Base colour.
    Albedo,
    /// Surface normal (needs a normal map).
    Normal,
    /// Roughness.
    Roughness,
    /// Metalness.
    Metallic,
    /// Emitted light (`emissive_nits`; a glowing sign, lava crack, lit window).
    Emissive,
}

decal_params! {
    DecalPlaceParams {
        /// Centre of the decal on the surface, world [x, y, z] (e.g. a `render_pick` hit).
        pub position: [f64; 3],
        /// Entity name (default "decal").
        #[serde(default, skip_serializing_if = "Option::is_none")]
        pub name: Option<String>,
    }
}

decal_params! {
    DecalEditParams {
        /// The decal: integer id (preferred) or exact unique name.
        pub entity: EntityRef,
        /// New centre, world [x, y, z].
        #[serde(default, skip_serializing_if = "Option::is_none")]
        pub position: Option<[f64; 3]>,
    }
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct DecalRemoveParams {
    /// The decal: integer id (preferred) or exact unique name.
    pub entity: EntityRef,
    /// Keep the entity (remove only its decal); default false: an entity left
    /// with nothing but its transform and name is destroyed.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub keep_entity: Option<bool>,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct DecalQueryParams {
    /// One decal by id or exact name (alone).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub entity: Option<EntityRef>,
    /// Decals whose box contains this world point.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub at: Option<[f64; 3]>,
    /// Decals within `radius` of this world point.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub near: Option<[f64; 3]>,
    /// Metres, with `near` (default 10).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub radius: Option<f64>,
    /// At most this many, 1..4096 (default 256).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub limit: Option<u32>,
}

#[cfg(test)]
mod tests {
    use serde_json::json;

    use super::*;

    #[test]
    fn place_params_carry_the_emissive_channel_and_luminance() {
        let p: DecalPlaceParams = serde_json::from_value(json!({
            "position": [0, 0, 0], "channels": ["albedo", "emissive"],
            "emissive_nits": [400, 200, 0]
        }))
        .expect("valid");
        assert_eq!(p.emissive_nits, Some([400.0, 200.0, 0.0]));
        let back = serde_json::to_value(&p).expect("serialises");
        assert_eq!(back["channels"], json!(["albedo", "emissive"]));
        assert_eq!(back["emissive_nits"], json!([400.0, 200.0, 0.0]));
    }

    #[test]
    fn place_params_round_trip_and_refuse_unknown_fields() {
        let p: DecalPlaceParams = serde_json::from_value(json!({
            "position": [1, 0, 2], "size": 2, "channels": ["albedo", "metallic"],
            "color": "#ff8800", "angle_fade": [30, 70], "normal_map": "assets/n.png"
        }))
        .expect("valid");
        assert_eq!(p.size, Some(DecalSize::Square(2.0)));
        let back = serde_json::to_value(&p).expect("serialises");
        assert_eq!(back["channels"], json!(["albedo", "metallic"]));
        assert!(serde_json::from_value::<DecalPlaceParams>(json!({"position": [0, 0, 0], "glow": 1}))
            .is_err());
        assert!(serde_json::from_value::<DecalEditParams>(json!({"opacity": 0.5})).is_err());
    }
}
