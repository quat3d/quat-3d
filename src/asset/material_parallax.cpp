// Parallax occlusion material data — see
// include/engine/asset/material_parallax.hpp.

#include "engine/asset/material_parallax.hpp"

#include <cstdint>
#include <string>

#include <nlohmann/json.hpp>

#include "engine/asset/material_asset.hpp"
#include "engine/core/json_fields.hpp"

namespace engine::asset {

std::expected<std::optional<ParallaxExtras>, core::Error>
read_parallax_extras(std::string_view extras_json, std::size_t texture_count) {
    if (extras_json.empty()) return std::nullopt;
    const nlohmann::json extras = nlohmann::json::parse(extras_json, nullptr, false);
    if (extras.is_discarded() || !extras.is_object()) {
        return std::unexpected(core::Error{"material extras: not a JSON object"});
    }
    const auto block = extras.find(k_parallax_extras_key);
    if (block == extras.end()) return std::nullopt;
    const std::string context = "extras." + std::string(k_parallax_extras_key);
    if (!block->is_object()) return std::unexpected(core::Error{context + ": expected an object"});

    ParallaxExtras out;
    core::JsonFields f(*block, context);
    f.known({"height_texture"});
    if (const nlohmann::json* tex = f.raw("height_texture"); tex == nullptr) {
        f.fail("height_texture", "missing: expected {\"index\": <texture>}");
    } else {
        core::JsonFields t(*tex, context + ".height_texture");
        std::int64_t index = -1;
        if (!t.has("index")) t.fail("index", "missing: expected a texture index");
        const std::int64_t last =
            texture_count == 0 ? -1 : static_cast<std::int64_t>(texture_count - 1);
        if (texture_count == 0 && t.has("index")) {
            t.fail("index", "the glTF has no textures");
        } else {
            t.integer("index", index, std::int64_t{0}, last);
        }
        // glTF textureInfo fields this reader accepts: a second UV set is
        // not supported (relief marches TEXCOORD_0).
        std::int64_t tex_coord = 0;
        t.integer("texCoord", tex_coord, std::int64_t{0}, std::int64_t{0});
        if (auto ok = t.finish(); !ok) return std::unexpected(ok.error());
        out.height_texture = static_cast<std::size_t>(index);
    }
    if (!f.has("scale")) f.fail("scale", "missing: expected a number in [0, 0.25]");
    f.number("scale", out.scale, 0.0F, k_max_height_scale);
    f.number("reference", out.reference, 0.0F, 1.0F);
    if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
    return out;
}

bool material_asks_for_relief(const MaterialAsset& material) {
    return material.shader.empty() && material_has_relief(material.params);
}

bool material_draws_relief(const MaterialAsset& material) {
    const AssetHandle<TextureAsset>& height = material.textures.height;
    return material_asks_for_relief(material) && height.valid() && height.is_loaded() &&
           height->valid();
}

void apply_parallax(const ParallaxExtras& extras, bool has_texture, PbrMaterialParams& params) {
    params.parallax.x = extras.scale;
    params.parallax.y = extras.reference;
    if (has_texture) {
        params.flags |= material_has_height;
    } else {
        params.flags &= ~static_cast<std::uint32_t>(material_has_height);
    }
}

} // namespace engine::asset
