// OceanSimPass — see include/engine/renderer/ocean_sim_pass.hpp.

#include "engine/renderer/ocean_sim_pass.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <numbers>
#include <utility>

#include "compute_kernel.hpp"
#include "engine/core/profile.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "engine/water/ocean_spectrum.hpp"

namespace engine::renderer {

namespace {

using water::k_ocean_cascades;
constexpr auto k_cascades = static_cast<std::uint32_t>(k_ocean_cascades);

constexpr std::array<rhi::BindingRequest, 1> k_spectrum_resources{{
    {"g_h0", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};
constexpr std::array<rhi::BindingRequest, 2> k_evolve_resources{{
    {"g_h0", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_spectrum", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};
constexpr std::array<rhi::BindingRequest, 1> k_fft_resources{{
    {"g_spectrum", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};
constexpr std::array<rhi::BindingRequest, 4> k_assemble_resources{{
    {"g_spectrum", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_displacement", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
    {"g_derivatives", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
    {"g_turbulence", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
}};

// What read the cascade images last frame (vertex, fragment, compute).
constexpr VkPipelineStageFlags2 k_readers = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{"ocean: " + std::move(what)});
}

// One cascade texture array: the image, its sampled view (all mips) and the
// storage view of mip 0 the assemble kernel writes.
struct CascadeImage {
    rhi::GpuImage     image;
    rhi::ImageView sampled;
    rhi::ImageView storage;
    VkImageLayout     layout = VK_IMAGE_LAYOUT_UNDEFINED;
};

std::expected<CascadeImage, core::Error> make_cascade_image(const rhi::Device& device,
                                                           rhi::GpuAllocator& allocator,
                                                           std::uint32_t n, std::uint32_t mips) {
    CascadeImage out;
    auto image = allocator.create_image(ocean_texture_format, {n, n},
                                        VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                            VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                            VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                                        mips, k_cascades);
    if (!image) return std::unexpected(image.error());
    out.image = std::move(*image);
    auto sampled = rhi::create_image_view(device.handle(), out.image.handle(), ocean_texture_format,
                                          VK_IMAGE_ASPECT_COLOR_BIT, mips,
                                          VK_IMAGE_VIEW_TYPE_2D_ARRAY, 0, 0, k_cascades);
    if (!sampled) return std::unexpected(sampled.error());
    out.sampled = std::move(*sampled);
    auto storage = rhi::create_image_view(device.handle(), out.image.handle(), ocean_texture_format,
                                          VK_IMAGE_ASPECT_COLOR_BIT, 1,
                                          VK_IMAGE_VIEW_TYPE_2D_ARRAY, 0, 0, k_cascades);
    if (!storage) return std::unexpected(storage.error());
    out.storage = std::move(*storage);
    return out;
}

std::expected<rhi::GpuBuffer, core::Error> make_storage(rhi::GpuAllocator& allocator,
                                                       VkDeviceSize bytes) {
    return allocator.create_buffer(bytes,
                                   VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                       VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                       VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                   VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE);
}

// Blits mip m-1 -> m of every layer, for a graph pass that holds `image` in
// TRANSFER_DST, and returns the sources to TRANSFER_DST (the layout the graph
// tracks for the whole chain).
void blit_mips(VkCommandBuffer cmd, VkImage image, std::uint32_t n, std::uint32_t mips) {
    auto size = static_cast<std::int32_t>(n);
    for (std::uint32_t m = 1; m < mips; ++m) {
        detail::image_barrier(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                              VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                              VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                              VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
                              1, k_cascades, m - 1);
        const std::int32_t half = std::max(size / 2, 1);
        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m - 1, 0, k_cascades};
        blit.srcOffsets[1] = {size, size, 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, 0, k_cascades};
        blit.dstOffsets[1] = {half, half, 1};
        vkCmdBlitImage(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
        size = half;
    }
    if (mips > 1) {
        detail::image_barrier(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                              VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                              VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
                              VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                              mips - 1, k_cascades, 0);
    }
}

} // namespace

struct OceanSimPass::Resources {
    std::uint32_t   resolution = 0;
    std::uint32_t   mips = 0;
    rhi::GpuBuffer  h0;       // [cascade][N][N] float4
    rhi::GpuBuffer  spectrum; // [cascade][2][N][N] float4
    VkDeviceAddress h0_address = 0;
    VkDeviceAddress spectrum_address = 0;
    CascadeImage    displacement;
    CascadeImage    derivatives;
    CascadeImage    turbulence;
    bool            fresh = true; // nothing written yet (foam starts clear)
};

struct OceanSimPass::Slot {
    rhi::DescriptorBuffer spectrum;
    rhi::DescriptorBuffer evolve;
    rhi::DescriptorBuffer fft;
    rhi::DescriptorBuffer assemble;
};

OceanSpectrumGpu pack_ocean_spectrum(const water::OceanSurfaceParams& surface) {
    const water::OceanSpectrumParams& s = surface.spectrum;
    OceanSpectrumGpu out;
    const float wl = glm::length(s.wind_direction);
    const glm::vec2 dir = wl > 1e-6F ? s.wind_direction / wl : glm::vec2(1.0F, 0.0F);
    const float wp = water::jonswap_peak_omega(s.wind_speed, s.fetch_m);
    out.wind = glm::vec4(dir, s.wind_speed, s.amplitude_scale);
    out.jonswap = glm::vec4(wp, water::jonswap_alpha(s.wind_speed, s.fetch_m), s.peak_enhancement,
                            s.depth_m);
    // Hasselmann's exponent above the peak (engine::water::directional_spread).
    const float mu = -2.33F - 1.45F * (std::max(s.wind_speed, 0.1F) * wp / water::k_gravity - 1.17F);
    out.spread = glm::vec4(s.swell, mu, 0.0F, 0.0F);
    const auto& l = surface.layout.patch_m;
    out.patch = glm::vec4(l[0], l[1], l[2],
                          static_cast<float>(2.0 * std::numbers::pi / water::k_ocean_repeat_s));
    out.band_max = glm::vec4(water::cascade_band(surface.layout, 0).k_max,
                             water::cascade_band(surface.layout, 1).k_max,
                             water::cascade_band(surface.layout, 2).k_max, 0.0F);
    out.info = glm::uvec4(surface.layout.resolution, s.seed, k_cascades, 0U);
    return out;
}

float ocean_foam_threshold(float foam) {
    // Per-cascade Jacobians rarely fold on their own (the sum of the cascades
    // does): coverage 1 starts foam where a cascade compresses the surface to
    // 60 % of its area and is full at 35 %.
    return foam <= 0.0F ? -1.0e9F : std::min(0.3F + 0.3F * foam, 1.2F);
}

OceanSimPass::OceanSimPass() = default;
OceanSimPass::OceanSimPass(OceanSimPass&&) noexcept = default;
OceanSimPass& OceanSimPass::operator=(OceanSimPass&&) noexcept = default;
OceanSimPass::~OceanSimPass() = default;

std::expected<OceanSimPass, core::Error>
OceanSimPass::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                     rhi::PipelineCache& cache, const std::string& cooked_shader_dir) {
    OceanSimPass out;
    out.device_ = &device;
    out.allocator_ = &allocator;
    out.db_fns_ = std::make_unique<rhi::DescriptorBufferFunctions>(
        rhi::DescriptorBufferFunctions::load(device.handle()));
    const auto build = [&](const char* shader, std::span<const rhi::BindingRequest> requests,
                           std::uint32_t push, std::unique_ptr<detail::ComputeKernel>& into)
        -> std::expected<void, core::Error> {
        auto k = detail::build_compute_kernel(device, *out.db_fns_, cache, cooked_shader_dir,
                                              shader, requests, push, shader);
        if (!k) return std::unexpected(k.error());
        into = std::make_unique<detail::ComputeKernel>(std::move(*k));
        return {};
    };
    if (auto r = build("ocean_spectrum", k_spectrum_resources, sizeof(OceanSpectrumGpu), out.spectrum_); !r) {
        return std::unexpected(r.error());
    }
    if (auto r = build("ocean_evolve", k_evolve_resources, sizeof(OceanEvolveGpu), out.evolve_); !r) {
        return std::unexpected(r.error());
    }
    if (auto r = build("ocean_fft", k_fft_resources, sizeof(OceanFftGpu), out.fft_); !r) {
        return std::unexpected(r.error());
    }
    if (auto r = build("ocean_assemble", k_assemble_resources, sizeof(OceanAssembleGpu), out.assemble_); !r) {
        return std::unexpected(r.error());
    }
    for (auto& slot : out.slots_) {
        slot = std::make_unique<Slot>();
        const auto make = [&](const detail::ComputeKernel& k, rhi::DescriptorBuffer& into)
            -> std::expected<void, core::Error> {
            auto d = detail::make_descriptor(device, allocator, *out.db_fns_, k);
            if (!d) return std::unexpected(d.error());
            into = std::move(*d);
            return {};
        };
        if (auto r = make(*out.spectrum_, slot->spectrum); !r) return std::unexpected(r.error());
        if (auto r = make(*out.evolve_, slot->evolve); !r) return std::unexpected(r.error());
        if (auto r = make(*out.fft_, slot->fft); !r) return std::unexpected(r.error());
        if (auto r = make(*out.assemble_, slot->assemble); !r) return std::unexpected(r.error());
    }
    return out;
}

std::expected<void, core::Error> OceanSimPass::ensure_resources(std::uint32_t n) {
    if (resources_ && resources_->resolution == n) return {};
    auto res = std::make_shared<Resources>();
    res->resolution = n;
    res->mips = static_cast<std::uint32_t>(std::bit_width(n));
    const VkDeviceSize plane = VkDeviceSize{n} * n * sizeof(glm::vec4);
    auto h0 = make_storage(*allocator_, plane * k_cascades);
    if (!h0) return std::unexpected(h0.error());
    res->h0 = std::move(*h0);
    auto spectrum = make_storage(*allocator_, plane * k_cascades * 2);
    if (!spectrum) return std::unexpected(spectrum.error());
    res->spectrum = std::move(*spectrum);
    res->h0_address = rhi::buffer_device_address(device_->handle(), res->h0);
    res->spectrum_address = rhi::buffer_device_address(device_->handle(), res->spectrum);
    for (CascadeImage* img : {&res->displacement, &res->derivatives, &res->turbulence}) {
        auto made = make_cascade_image(*device_, *allocator_, n, res->mips);
        if (!made) return std::unexpected(made.error());
        *img = std::move(*made);
    }
    if (resources_) {
        // Graphs recorded with the old resources may still be in flight.
        retired_.push(calls_, [old = std::move(resources_)]() mutable { old.reset(); });
    }
    resources_ = std::move(res);
    spectrum_of_.reset();
    return {};
}

std::expected<OceanSimOutput, core::Error> OceanSimPass::add_to_graph(rhi::RenderGraph& graph,
                                                                       const OceanSimInputs& in) {
    if (!valid()) return fail("pass not created");
    const water::OceanCascadeLayout& layout = in.surface.layout;
    if (!water::valid_layout(layout)) return fail("invalid cascade layout");
    ++calls_;
    retired_.collect(calls_);
    if (auto r = ensure_resources(layout.resolution); !r) return std::unexpected(r.error());
    Resources& res = *resources_;
    Slot& slot = *slots_[slot_index_];
    slot_index_ = (slot_index_ + 1) % k_ocean_descriptor_slots;
    const std::uint32_t n = res.resolution;

    // Persistent buffers: what last frame's passes did must finish first.
    constexpr VkPipelineStageFlags2 k_compute = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    constexpr VkAccessFlags2 k_rw = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    const rhi::ResourceHandle h0 = graph.import_buffer("ocean_h0", res.h0.handle(), res.h0.size(), k_compute, k_rw);
    const rhi::ResourceHandle spectrum =
        graph.import_buffer("ocean_spectrum", res.spectrum.handle(), res.spectrum.size(), k_compute, k_rw);
    // Images: last frame left them for its shaders to sample.
    const auto import = [&](const char* name, CascadeImage& img) {
        const rhi::ResourceHandle h =
            graph.import_image(name, img.image.handle(), img.sampled.handle(), ocean_texture_format,
                               {n, n}, img.layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                               img.layout == VK_IMAGE_LAYOUT_UNDEFINED ? VK_PIPELINE_STAGE_2_NONE : k_readers,
                               0);
        img.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        return h;
    };
    const rhi::ResourceHandle displacement = import("ocean_displacement", res.displacement);
    const rhi::ResourceHandle derivatives = import("ocean_derivatives", res.derivatives);
    const rhi::ResourceHandle turbulence = import("ocean_turbulence", res.turbulence);

    const bool rebuild = !spectrum_of_ || !water::same_surface(*spectrum_of_, in.surface);
    if (rebuild) {
        const OceanSpectrumGpu push = pack_ocean_spectrum(in.surface);
        slot.spectrum.write_storage_buffer(spectrum_->slots[0], res.h0_address, res.h0.size());
        (void)graph.add_pass("ocean_spectrum", rhi::PassType::compute)
            .writes(h0, rhi::ResourceUsage::buffer_write_compute)
            .execute([this, push, set = &slot.spectrum, n](rhi::PassContext& ctx) {
                spectrum_->dispatch(ctx.cmd(), *set, &push, detail::groups_of(n), detail::groups_of(n),
                                    k_cascades);
            });
        spectrum_of_ = in.surface;
    }

    OceanEvolveGpu evolve;
    evolve.patch = glm::vec4(layout.patch_m[0], layout.patch_m[1], layout.patch_m[2],
                             water::ocean_time_fraction(in.time_s));
    evolve.info = glm::uvec4(n, k_cascades, 0U, 0U);
    slot.evolve.write_storage_buffer(evolve_->slots[0], res.h0_address, res.h0.size());
    slot.evolve.write_storage_buffer(evolve_->slots[1], res.spectrum_address, res.spectrum.size());
    (void)graph.add_pass("ocean_evolve", rhi::PassType::compute)
        .reads(h0, rhi::ResourceUsage::buffer_read_compute)
        .writes(spectrum, rhi::ResourceUsage::buffer_write_compute)
        .execute([this, evolve, set = &slot.evolve, n](rhi::PassContext& ctx) {
            evolve_->dispatch(ctx.cmd(), *set, &evolve, detail::groups_of(n), detail::groups_of(n),
                              k_cascades);
        });

    slot.fft.write_storage_buffer(fft_->slots[0], res.spectrum_address, res.spectrum.size());
    for (std::uint32_t vertical = 0; vertical < 2; ++vertical) {
        OceanFftGpu fft;
        fft.resolution = n;
        fft.log2_n = static_cast<std::uint32_t>(std::countr_zero(n));
        fft.vertical = vertical;
        fft.cascades = k_cascades;
        (void)graph.add_pass(vertical != 0 ? "ocean_fft_columns" : "ocean_fft_rows", rhi::PassType::compute)
            .writes(spectrum, rhi::ResourceUsage::buffer_write_compute)
            .execute([this, fft, set = &slot.fft, n](rhi::PassContext& ctx) {
                // One workgroup per line, per packed pair, per cascade.
                fft_->dispatch(ctx.cmd(), *set, &fft, n, 2, k_cascades);
            });
    }

    OceanAssembleGpu assemble;
    const float decay = in.foam_decay_s > 0.0F ? std::exp(-std::max(in.dt, 0.0F) / in.foam_decay_s) : 0.0F;
    assemble.foam = glm::vec4(in.surface.choppiness, decay, ocean_foam_threshold(in.foam),
                              res.fresh ? 1.0F : 0.0F);
    assemble.info = glm::uvec4(n, k_cascades, 0U, 0U);
    res.fresh = false;
    rhi::DescriptorBuffer& aset = slot.assemble;
    aset.write_storage_buffer(assemble_->slots[0], res.spectrum_address, res.spectrum.size());
    aset.write_storage_image(assemble_->slots[1], res.displacement.storage.handle(), VK_IMAGE_LAYOUT_GENERAL);
    aset.write_storage_image(assemble_->slots[2], res.derivatives.storage.handle(), VK_IMAGE_LAYOUT_GENERAL);
    aset.write_storage_image(assemble_->slots[3], res.turbulence.storage.handle(), VK_IMAGE_LAYOUT_GENERAL);
    (void)graph.add_pass("ocean_assemble", rhi::PassType::compute)
        .reads(spectrum, rhi::ResourceUsage::buffer_read_compute)
        .writes(displacement, rhi::ResourceUsage::storage_write)
        .writes(derivatives, rhi::ResourceUsage::storage_write)
        .writes(turbulence, rhi::ResourceUsage::storage_read_write)
        .execute([this, assemble, set = &aset, n](rhi::PassContext& ctx) {
            assemble_->dispatch(ctx.cmd(), *set, &assemble, detail::groups_of(n), detail::groups_of(n),
                                k_cascades);
        });

    const std::array<VkImage, 3> images{res.displacement.image.handle(), res.derivatives.image.handle(),
                                        res.turbulence.image.handle()};
    (void)graph.add_pass("ocean_mips", rhi::PassType::transfer)
        .writes(displacement, rhi::ResourceUsage::transfer_dst)
        .writes(derivatives, rhi::ResourceUsage::transfer_dst)
        .writes(turbulence, rhi::ResourceUsage::transfer_dst)
        .execute([images, n, mips = res.mips](rhi::PassContext& ctx) {
            for (const VkImage img : images) blit_mips(ctx.cmd(), img, n, mips);
        });

    OceanSimOutput out;
    out.displacement = displacement;
    out.derivatives = derivatives;
    out.turbulence = turbulence;
    out.displacement_view = res.displacement.sampled.handle();
    out.derivatives_view = res.derivatives.sampled.handle();
    out.turbulence_view = res.turbulence.sampled.handle();
    out.resolution = n;
    out.mip_levels = res.mips;
    out.patch_m = glm::vec3(layout.patch_m[0], layout.patch_m[1], layout.patch_m[2]);
    return out;
}

VkImage OceanSimPass::displacement_image() const {
    return resources_ ? resources_->displacement.image.handle() : VK_NULL_HANDLE;
}
VkImage OceanSimPass::derivatives_image() const {
    return resources_ ? resources_->derivatives.image.handle() : VK_NULL_HANDLE;
}
VkImage OceanSimPass::turbulence_image() const {
    return resources_ ? resources_->turbulence.image.handle() : VK_NULL_HANDLE;
}

} // namespace engine::renderer
