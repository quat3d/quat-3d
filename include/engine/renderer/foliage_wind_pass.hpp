#pragma once

// FoliageWindPass — the wind at each bending instance's root (ROADMAP R14.2).
//
// A pass that draws an InstancedDrawList whose draws bend in the wind
// (InstancedDraw::wind, foliage_wind.hpp) asks this helper, after uploading
// the list's instances, for the per-instance wind its vertex shaders read: it
// uploads the bending draws' FoliageWindDraw records and an instance -> draw
// index array, and declares a compute pass (foliage_wind_sample.slang) that
// evaluates the R13.1 wind field at every bending instance's root, this frame
// and last, into one InstanceWind per instance. The vertex shaders get the
// two device addresses in their push constants and, per draw, the index of
// its record (FoliageWindBinding::draw_index; foliage_wind_none for draws
// that do not bend). Nothing is declared when no draw bends or the frame has
// no wind.
//
// One instance per pass per frame slot (it owns per-frame buffers that the
// next call rewrites, so the graph must have executed — the slot's fence
// waited — before reuse). Descriptor-free: everything is read and written
// through buffer device addresses.

#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/foliage_wind.hpp"
#include "engine/renderer/instance_buffer.hpp"
#include "engine/renderer/wind_field_pass.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/managed_pipeline.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::rhi {
class Device;
class PipelineCache;
} // namespace engine::rhi

namespace engine::weather {
struct WindFieldParams;
}

namespace engine::renderer {

// The draw index a pass pushes for a draw that does not bend (mirrors
// FOLIAGE_WIND_NONE in lib/foliage_wind.slang).
inline constexpr std::uint32_t foliage_wind_none = 0xFFFFFFFFU;

// The most bending instances one pass evaluates per frame (its budget: two
// field samples each). Draws past it, whole, stay still that frame, with a
// warning; a pass's list is already culled to what it draws.
inline constexpr std::uint32_t foliage_wind_max_instances = 65536;

// One frame's wind for the compute pass, mirrors FoliageWindFrame in
// foliage_wind_sample.slang (240 bytes).
struct FoliageWindFrame {
    WindFieldGpu current{};
    WindFieldGpu previous{};
    glm::vec4    time{0.0F}; // x this frame's wrapped wind time (s), y last frame's
};
static_assert(sizeof(FoliageWindFrame) == 240, "must match foliage_wind_sample.slang");

// What the frame hands every pass that bends foliage. `enabled` false (no
// weather, or the foliage.wind setting off): nothing bends.
struct FoliageWindInput {
    FoliageWindFrame frame{};
    bool             enabled = false;
};

// The frame's wind input from this and last frame's field and wind clock
// times (seconds, unwrapped; wrapped here to k_foliage_wind_period_s with
// last frame's time kept continuous across the wrap).
[[nodiscard]] FoliageWindInput make_foliage_wind_input(const weather::WindFieldParams& current,
                                                       const weather::WindFieldParams& previous,
                                                       double time_s, double prev_time_s);

// Mirrors PushConstants in foliage_wind_sample.slang (56 bytes).
struct FoliageWindPush {
    VkDeviceAddress frame = 0;
    VkDeviceAddress instances = 0;
    VkDeviceAddress motion = 0;
    VkDeviceAddress work = 0;
    VkDeviceAddress draws = 0;
    VkDeviceAddress out = 0;
    std::uint32_t   count = 0;
    std::uint32_t   has_motion = 0;
};
static_assert(sizeof(FoliageWindPush) == 56, "must match foliage_wind_sample.slang");

// What a pass's vertex shaders read for one frame.
struct FoliageWindBinding {
    VkDeviceAddress            wind = 0;  // InstanceWind per instance of the list
    VkDeviceAddress            draws = 0; // FoliageWindDraw records
    std::vector<std::uint32_t> draw_index; // per list draw: its record, or foliage_wind_none
    rhi::ResourceHandle        buffer;    // `wind` in the graph (read it in the vertex stage)

    [[nodiscard]] bool active() const { return wind != 0; }
    [[nodiscard]] std::uint32_t index(std::size_t draw) const {
        return draw < draw_index.size() ? draw_index[draw] : foliage_wind_none;
    }
};

// One work item of the compute pass (mirrors WindWork in
// foliage_wind_sample.slang): an instance and its draw's record.
struct FoliageWindWork {
    std::uint32_t instance = 0;
    std::uint32_t draw = 0;
    bool operator==(const FoliageWindWork&) const = default;
};

// The CPU half of add_to_graph, for tests: each bending draw's record (equal
// records shared, in draw order), the compact work list (every instance of
// a bending draw, at most `max_instances`: a draw that would pass it stays
// still), and per list draw its record or foliage_wind_none.
struct FoliageWindLayout {
    std::vector<FoliageWindDraw> draws;
    std::vector<FoliageWindWork> work;
    std::vector<std::uint32_t>   draw_index;
    std::uint32_t                skipped = 0; // instances of draws over the budget
};
[[nodiscard]] FoliageWindLayout
foliage_wind_layout(const InstancedDrawList& list,
                    std::uint32_t max_instances = foliage_wind_max_instances);

// A single drawn mesh (a MeshRenderer entity) whose material is foliage
// bends in the wind about its own origin, with its material's settings and
// `tuning`; sets `item.wind` and grows `item.bounds` by the reach. Deformed
// items (skinned / morphed vertices) move by their own animation and are
// left still.
void apply_foliage_wind(DrawItem& item, const FoliageWindTuning& tuning);

class FoliageWindPass {
public:
    [[nodiscard]] static std::expected<FoliageWindPass, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir);

    FoliageWindPass() = default;
    FoliageWindPass(FoliageWindPass&&) noexcept = default;
    FoliageWindPass& operator=(FoliageWindPass&&) noexcept = default;
    FoliageWindPass(const FoliageWindPass&) = delete;
    FoliageWindPass& operator=(const FoliageWindPass&) = delete;

    [[nodiscard]] bool valid() const { return pipeline_.handle() != VK_NULL_HANDLE; }
    // The InstanceWind records of the last add_to_graph (tests copy them out).
    [[nodiscard]] const rhi::GpuBuffer& output_buffer() const { return output_; }

    // Declares `name`'s compute pass for `list`, whose InstanceData sit at
    // `instances` and InstanceMotion (0: none) at `motion`. Returns an
    // inactive binding when nothing bends.
    [[nodiscard]] std::expected<FoliageWindBinding, core::Error>
    add_to_graph(rhi::RenderGraph& graph, const char* name, const InstancedDrawList& list,
                 VkDeviceAddress instances, VkDeviceAddress motion,
                 const FoliageWindInput& input);

private:
    const rhi::Device* device_ = nullptr;    // non-owning
    rhi::GpuAllocator* allocator_ = nullptr; // non-owning
    rhi::ManagedPipeline pipeline_;
    InstanceBuffer       inputs_;  // frame record, draw records, instance -> draw indices
    rhi::GpuBuffer       output_;  // InstanceWind per instance (device-local)
    VkDeviceAddress      output_address_ = 0;
    VkDeviceSize         output_capacity_ = 0;
    bool                 warned_budget_ = false;
};

} // namespace engine::renderer
