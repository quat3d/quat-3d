#pragma once

// OceanSimPass — the FFT ocean on the GPU (ROADMAP R16.1).
//
// Compute passes in the render graph turn the sea state into three cascades
// of surface textures (2D arrays, one layer per cascade, full mip chains):
//
//   ocean_spectrum   h0(k) per bin (ocean_spectrum.slang), only when the sea
//                    state changes;
//   ocean_evolve     h(k, t) and its derived spectra, packed two per complex
//                    number (ocean_evolve.slang);
//   ocean_fft_rows / ocean_fft_columns
//                    the 2D inverse FFT, one shared-memory Stockham transform
//                    per line (ocean_fft.slang);
//   ocean_assemble   displacement, derivatives and persistent foam
//                    (ocean_assemble.slang);
//   ocean_mips       linear-blit mip chains of all three.
//
// lib/ocean_common.slang mirrors the CPU reference in engine/water operation
// for operation; GpuOcean* tests compare the textures with it. Texel (i, j)
// of cascade c lies at world (x, z) = (i, j) * patch_m[c] / N and the
// textures repeat (sample with REPEAT at uv = xz / patch_m + 0.5 / N).
//
// One instance for the renderer: the foam texture carries over between
// frames. Descriptor buffers rotate through k_ocean_descriptor_slots, so
// add_to_graph may be called again once the graph that used a slot that many
// calls ago has executed (frames in flight + 1). Resources replaced on a
// resolution change are released k_ocean_descriptor_slots calls later.

#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/deferred_release_queue.hpp"
#include "engine/core/error.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/water/ocean_reference.hpp"

namespace engine::rhi {
class Device;
class GpuAllocator;
class PipelineCache;
} // namespace engine::rhi

namespace engine::renderer {

namespace detail {
struct ComputeKernel;
}

inline constexpr VkFormat ocean_texture_format = VK_FORMAT_R16G16B16A16_SFLOAT;
inline constexpr std::uint32_t k_ocean_descriptor_slots = 3;

// Mirrors lib/ocean_common.slang OceanSpectrumGpu (push constants).
struct OceanSpectrumGpu {
    glm::vec4  wind{0.0F};     // xy heading, z speed m/s, w amplitude scale
    glm::vec4  jonswap{0.0F};  // x peak omega, y alpha, z gamma, w depth m
    glm::vec4  spread{0.0F};   // x swell, y Hasselmann exponent above the peak
    glm::vec4  patch{0.0F};    // xyz patch sizes m, w frequency quantum
    glm::vec4  band_max{0.0F}; // xyz upper wavenumber of each band
    glm::uvec4 info{0U};       // x N, y seed, z cascades
};
static_assert(sizeof(OceanSpectrumGpu) == 96, "must match lib/ocean_common.slang");

struct OceanEvolveGpu {
    glm::vec4  patch{0.0F}; // xyz patch sizes m, w time fraction tau
    glm::uvec4 info{0U};    // x N, y cascades
    glm::vec4  unused{0.0F};
};
static_assert(sizeof(OceanEvolveGpu) == 48, "must match lib/ocean_common.slang");

struct OceanFftGpu {
    std::uint32_t resolution = 0;
    std::uint32_t log2_n = 0;
    std::uint32_t vertical = 0;
    std::uint32_t cascades = 0;
};
static_assert(sizeof(OceanFftGpu) == 16, "must match lib/ocean_common.slang");

struct OceanAssembleGpu {
    glm::vec4  foam{0.0F}; // x lambda, y decay factor, z foam Jacobian threshold, w reset
    glm::uvec4 info{0U};   // x N, y cascades
};
static_assert(sizeof(OceanAssembleGpu) == 32, "must match lib/ocean_common.slang");

// The spectrum kernel's constants for `surface` (scalars of the sea state
// computed here, per-bin work on the GPU).
[[nodiscard]] OceanSpectrumGpu pack_ocean_spectrum(const water::OceanSurfaceParams& surface);

// The Jacobian below which crests foam, for the Ocean component's `foam`
// coverage multiplier (0: no foam).
[[nodiscard]] float ocean_foam_threshold(float foam);

struct OceanSimInputs {
    water::OceanSurfaceParams surface;
    double time_s = 0.0;       // the wave clock
    float  dt = 0.0F;          // seconds since the last call (foam decay)
    float  foam = 1.0F;        // coverage multiplier
    float  foam_decay_s = 2.5F;
};

struct OceanSimOutput {
    rhi::ResourceHandle displacement; // 2D arrays: layer per cascade, full mips
    rhi::ResourceHandle derivatives;
    rhi::ResourceHandle turbulence;
    VkImageView displacement_view = VK_NULL_HANDLE; // sampled 2D-array views (all mips)
    VkImageView derivatives_view = VK_NULL_HANDLE;
    VkImageView turbulence_view = VK_NULL_HANDLE;
    std::uint32_t resolution = 0;
    std::uint32_t mip_levels = 0;
    glm::vec3 patch_m{0.0F};
    [[nodiscard]] bool valid() const { return displacement.valid(); }
};

class OceanSimPass {
public:
    [[nodiscard]] static std::expected<OceanSimPass, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir);

    OceanSimPass();
    OceanSimPass(OceanSimPass&&) noexcept;
    OceanSimPass& operator=(OceanSimPass&&) noexcept;
    OceanSimPass(const OceanSimPass&) = delete;
    OceanSimPass& operator=(const OceanSimPass&) = delete;
    ~OceanSimPass();

    [[nodiscard]] bool valid() const { return device_ != nullptr; }

    // Declares this frame's ocean passes; the textures are left in
    // SHADER_READ_ONLY_OPTIMAL for vertex, fragment and compute readers.
    [[nodiscard]] std::expected<OceanSimOutput, core::Error>
    add_to_graph(rhi::RenderGraph& graph, const OceanSimInputs& inputs);

    // The images behind the last output (tests read them back).
    [[nodiscard]] VkImage displacement_image() const;
    [[nodiscard]] VkImage derivatives_image() const;
    [[nodiscard]] VkImage turbulence_image() const;

private:
    struct Resources;
    struct Slot;
    [[nodiscard]] std::expected<void, core::Error> ensure_resources(std::uint32_t resolution);

    const rhi::Device* device_ = nullptr;    // non-owning
    rhi::GpuAllocator* allocator_ = nullptr; // non-owning
    std::unique_ptr<rhi::DescriptorBufferFunctions> db_fns_;
    std::unique_ptr<detail::ComputeKernel> spectrum_;
    std::unique_ptr<detail::ComputeKernel> evolve_;
    std::unique_ptr<detail::ComputeKernel> fft_;
    std::unique_ptr<detail::ComputeKernel> assemble_;
    std::shared_ptr<Resources> resources_;
    std::array<std::unique_ptr<Slot>, k_ocean_descriptor_slots> slots_;
    std::uint32_t slot_index_ = 0;
    std::uint64_t calls_ = 0;
    core::DeferredReleaseQueue retired_{k_ocean_descriptor_slots};
    std::optional<water::OceanSurfaceParams> spectrum_of_; // what h0 holds
};

} // namespace engine::renderer
