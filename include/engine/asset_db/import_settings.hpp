#pragma once

// Import settings: the `import` object of a `.meta`, by kind (docs/design/
// asset-db.md D6 and §4.4, ROADMAP E2.4).
//
// `import: {}` means defaults. Only keys that differ from the defaults are
// stored, so a default that changes in a later engine is picked up. Every kind
// owns a schema read through core::JsonFields: an unknown key is an error that
// names the known ones, a value out of range is an error naming the key. Kinds
// with no settings yet (lut, font, script, scene, data, text, shader, map, other,
// folders) must have an empty `import`. glTF files that carry animations only
// (kind `animation`) use the model schema.
//
//   texture  color_space  "srgb" | "linear" | "normal"     (srgb)
//            normal_layout "xy" | "rgb"                    (xy)
//            mips         bool                             (true)
//            max_size     4..16384                         (8192)
//            codec        "etc1s" | "uastc"                (etc1s)
//   model    scale        > 0                              (1)
//            up_axis      "y" | "z"                        (y)
//            simplify     (0, 1]                           (1)
//            lods         1..4                             (1)
//            lod_ratio    [r1, r2, r3], each in (0, 1]     ([0.5, 0.25, 0.125])
//            blend_to_mask  "off" | cutoff in [0, 1]       ("off")
//            colliders    "none" | "convex" | "mesh"       (none)
//   hdri     max_width    0 (no limit) or 64..32768        (0)
//            extract_sun  bool                             (true)
//   audio    stream       "auto" | "always" | "never"      (auto)
//            loop         bool                             (false)
//            gain_db      -60..24                          (0)

#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <variant>

#include <nlohmann/json.hpp>

#include "engine/asset_db/asset_meta.hpp"
#include "engine/core/error.hpp"

namespace engine::asset_db {

enum class TextureColorSpace : std::uint8_t { srgb, linear, normal };
enum class NormalLayout : std::uint8_t { xy, rgb };
enum class TextureCodec : std::uint8_t { etc1s, uastc };

struct TextureImport {
    TextureColorSpace color_space = TextureColorSpace::srgb;
    NormalLayout      normal_layout = NormalLayout::xy;
    bool              mips = true;
    std::int32_t      max_size = 8192;
    TextureCodec      codec = TextureCodec::etc1s;
    [[nodiscard]] bool operator==(const TextureImport&) const = default;
};

enum class UpAxis : std::uint8_t { y, z };
enum class ColliderMode : std::uint8_t { none, convex, mesh };

struct ModelImport {
    float                 scale = 1.0F;
    UpAxis                up_axis = UpAxis::y;
    float                 simplify = 1.0F;
    std::int32_t          lods = 1;
    std::array<float, 3>  lod_ratio{0.5F, 0.25F, 0.125F}; // triangle share of levels 1..3
    std::optional<float>  blend_to_mask;                  // alpha cutoff; unset = off
    ColliderMode          colliders = ColliderMode::none;
    [[nodiscard]] bool operator==(const ModelImport&) const = default;
};

enum class AudioStream : std::uint8_t { automatic, always, never };

struct HdriImport {
    std::int32_t max_width = 0; // 0 = keep the source width
    bool         extract_sun = true;
    [[nodiscard]] bool operator==(const HdriImport&) const = default;
};

struct AudioImport {
    AudioStream  stream = AudioStream::automatic;
    bool         loop = false;
    float        gain_db = 0.0F;
    [[nodiscard]] bool operator==(const AudioImport&) const = default;
};

[[nodiscard]] std::expected<TextureImport, core::Error> parse_texture_import(const nlohmann::json& import);
[[nodiscard]] std::expected<ModelImport, core::Error> parse_model_import(const nlohmann::json& import);
[[nodiscard]] std::expected<HdriImport, core::Error> parse_hdri_import(const nlohmann::json& import);
[[nodiscard]] std::expected<AudioImport, core::Error> parse_audio_import(const nlohmann::json& import);

// Every setting of one kind as JSON (defaults included), the form parse_*_import reads
// and canonical_import reduces to overrides.
[[nodiscard]] nlohmann::json import_to_json(const TextureImport& v);
[[nodiscard]] nlohmann::json import_to_json(const ModelImport& v);
[[nodiscard]] nlohmann::json import_to_json(const HdriImport& v);
[[nodiscard]] nlohmann::json import_to_json(const AudioImport& v);

// Checks `import` against the schema of `type`. Errors name the field and, for
// an unknown key, the known ones ("meta.import.lod: unknown field (known: ...)").
[[nodiscard]] std::expected<void, core::Error> validate_import(AssetType type, const nlohmann::json& import);

// The overrides only: `import` validated, then every key whose value equals the
// default dropped (keys sorted, as nlohmann::json keeps them). What a writer stores in the meta, so
// the same settings always serialise (and hash) the same.
[[nodiscard]] std::expected<nlohmann::json, core::Error> canonical_import(AssetType type, const nlohmann::json& import);

// The settings of a kind as {key: {default, allowed}} for tools and models, or
// null for a kind with none. `allowed` is a human-readable range or value list.
[[nodiscard]] nlohmann::json import_schema(AssetType type);

// Does `type` have a schema (any settings at all)?
[[nodiscard]] bool has_import_settings(AssetType type);

// Every setting of the kind, defaults filled in: {key: value}. Null for a kind
// with none. `import` must already be valid.
[[nodiscard]] nlohmann::json effective_import(AssetType type, const nlohmann::json& import);

} // namespace engine::asset_db
