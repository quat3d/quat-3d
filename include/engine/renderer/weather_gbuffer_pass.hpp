#pragma once

// WeatherGBufferPass — the wet surface written into the GBuffer (ROADMAP
// R14.1; issues #202, #255).
//
// A compute pass after every GBuffer writer (meshes, terrain, grass and its
// ground cover) and before GTAO, the screen-space reflections and the
// lighting (weather_gbuffer.slang). Lagarde's wet surfaces darken and gloss
// porous ground; where rain water stands the GBuffer becomes still water
// (roughness, metal-free material, flat rain-rippled normal), so SSR traces
// the puddle's mirror lobe and every later pass shades one surface. On the
// terrain tiles nearest the camera the water collects in the ground's
// hollows and drainage lines (lib/standing_water.slang), judged on the
// tiles' geometric normal as the grass generator judges its blades.
//
// It also returns the share of standing water per pixel (R8), which the
// lighting pass reads (LightingTuning::standing_water) for water's
// reflectance and its own specular occlusion.

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/lighting_pass.hpp" // PrecipitationLighting
#include "engine/renderer/mesh_pass.hpp"     // GBufferTargets
#include "engine/renderer/terrain_height_source.hpp"
#include "engine/renderer/weather_surfaces.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/managed_pipeline.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::rhi {
class Device;
class PipelineCache;
} // namespace engine::rhi

namespace engine::renderer {

// Format of the standing-water share the pass writes (0 dry .. 1 open water).
inline constexpr VkFormat standing_water_format = VK_FORMAT_R8_UNORM;

// At most this many terrain tiles shape the puddles (the nearest ones).
inline constexpr std::size_t k_weather_terrain_tiles = 4;

// How far the bound tiles' shape reaches (review N2). Tiles come nearest
// first (TerrainPass::height_tiles); the pass binds the first `max_tiles`.
// Within `reach_m` of `centre` (horizontally) every terrain point lies on a
// bound tile: it is `radius_m` when all candidates are bound, else the
// distance to the nearest one left out. The pass fades the terrain's shape
// into the noise field over the last tenth of it, so the switch is a soft
// circle, never a straight tile edge.
struct PuddleTerrainReach {
    std::size_t count = 0;
    float       reach_m = 0.0F;
};
[[nodiscard]] PuddleTerrainReach
puddle_terrain_reach(std::span<const TerrainHeightTile> nearest_first, glm::vec2 centre,
                     float radius_m, std::size_t max_tiles = k_weather_terrain_tiles);

struct WeatherGBufferInputs {
    WeatherSurfaces weather{};              // wetness; the puddle level follows from it
    PrecipitationLighting precipitation{};  // rain-occlusion map, ripples (R13.2)
    // The terrain tiles nearest the camera, nearest first; the first
    // `terrain_reach.count` are bound (at most k_weather_terrain_tiles).
    std::span<const TerrainHeightTile> terrain{};
    PuddleTerrainReach terrain_reach{};
    glm::mat4  inv_view_proj{1.0F}; // clip -> world, as the GBuffer was drawn (jittered)
    glm::vec3  camera_pos{0.0F};
    VkExtent2D extent{};
};

class WeatherGBufferPass {
public:
    [[nodiscard]] static std::expected<WeatherGBufferPass, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir);

    WeatherGBufferPass() = default;
    WeatherGBufferPass(WeatherGBufferPass&&) noexcept = default;
    WeatherGBufferPass& operator=(WeatherGBufferPass&&) noexcept = default;
    WeatherGBufferPass(const WeatherGBufferPass&) = delete;
    WeatherGBufferPass& operator=(const WeatherGBufferPass&) = delete;

    // False for a default-constructed pass (creation failed: no wet ground).
    [[nodiscard]] bool valid() const { return device_ != nullptr; }

    // Declares the pass when the weather wets surfaces (wetness > 0): rewrites
    // `gbuffer`'s albedo and material in place, writes the wet normal to a
    // new target and points `gbuffer.normal` at it (RG16F has no portable
    // read-write storage access), and returns the standing-water target. Dry
    // weather declares nothing and returns an invalid handle (the GBuffer
    // stays as drawn). The descriptor buffer and constants live until the
    // next call.
    [[nodiscard]] std::expected<rhi::ResourceHandle, core::Error>
    add_to_graph(rhi::RenderGraph& graph, GBufferTargets& gbuffer,
                 const WeatherGBufferInputs& in);

private:
    static constexpr std::size_t k_slot_count = 17;

    const rhi::Device* device_ = nullptr;   // non-owning
    rhi::GpuAllocator* allocator_ = nullptr; // non-owning
    rhi::DescriptorBufferFunctions db_fns_{};
    rhi::DescriptorSetLayout layout_;
    rhi::ManagedPipeline pipeline_;
    std::array<std::uint32_t, k_slot_count> slots_{};
    rhi::Sampler   terrain_sampler_; // linear, clamp (as the grass samples the tiles)
    rhi::GpuImage  fallback_;        // 1x1 R32F zero: unbound tiles and no rain map
    rhi::ImageView fallback_view_;
    rhi::GpuBuffer constants_;
    rhi::DescriptorBuffer frame_descriptor_;
};

} // namespace engine::renderer
