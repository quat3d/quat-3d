// Project terrain texture-set cook (see engine/cook/terrain_set.hpp).

#include "engine/cook/terrain_set.hpp"

#include "engine/terrain/texture_set.hpp"

namespace engine::cook {

std::expected<TerrainLayerCookStats, core::Error>
cook_terrain_set(const std::filesystem::path& folder, std::string_view label,
                 const TerrainSetCookOptions& options) {
    auto found = terrain::find_texture_set_sources(folder, label);
    if (!found) return std::unexpected(found.error());
    TerrainLayerSources src;
    src.albedo = found->albedo;
    src.normal = found->normal;
    src.normal_opengl = found->normal_opengl;
    src.arm = found->arm;
    src.roughness = found->roughness;
    src.occlusion = found->occlusion;
    src.height = found->height;
    TerrainLayerCookOptions o;
    o.size = found->size;
    o.albedo.luminance = found->albedo_luminance;
    o.albedo.max_saturation = found->max_saturation;
    o.textures.threads = options.threads;
    auto stats = cook_terrain_layer(src, options.out_dir.empty() ? folder : options.out_dir, o);
    if (!stats) {
        return std::unexpected(core::Error{"terrain set '" + std::string(label) + "': " +
                                           stats.error().message});
    }
    return stats;
}

} // namespace engine::cook
