#pragma once

// A radiance cache filled with known light (R15.2 tests): UploadTracer is a
// RadianceTracer that writes ray results from a function of the probe's
// position instead of tracing, so the cache's passes (gi_probe_blend.slang)
// and every pass that reads the cache (lib/gi_lookup.slang) can be checked
// against exact expected values. A probe volume whose every ray returns
// radiance A from far away holds irradiance A and mean radiance A at every
// probe after its first (restart) frame.

#include <cstdint>
#include <cstring>
#include <expected>
#include <functional>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/renderer/probe_grid.hpp"
#include "engine/renderer/probe_volume.hpp"
#include "engine/renderer/radiance_cache.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/render_graph.hpp"
#include "support/gpu_context.hpp"

namespace quat::test::gi {

// PROBE_MISS_DISTANCE / PROBE_UNTRACED in lib/probe_volume.slang.
inline constexpr float k_miss = 1.0e27F;
inline constexpr float k_untraced = -1.0e30F;

class UploadTracer final : public engine::renderer::RadianceTracer {
public:
    // Ray `ray` of the probe at world position `probe` (unrelocated) of
    // cascade `level`: rgb radiance, a hit distance.
    using RayFn = std::function<glm::vec4(const glm::vec3& probe, int level, std::uint32_t ray)>;

    UploadTracer(GpuContext& g, RayFn ray) : g_(&g), ray_(std::move(ray)) {}

    void set_rays(RayFn ray) { ray_ = std::move(ray); }

    // The rays are uploaded by a transfer pass (gi_rays_upload).
    [[nodiscard]] bool fills_rays_by_copy() const override { return true; }

    [[nodiscard]] std::expected<void, engine::core::Error>
    trace(engine::rhi::RenderGraph& graph, const engine::renderer::ProbeTraceFrame& f) override {
        namespace r = engine::renderer;
        namespace rhi = engine::rhi;
        const glm::ivec3 counts = f.cascade.finest().counts;
        const int per_level = f.cascade.probes_per_level();
        const auto probes = static_cast<std::uint32_t>(f.cascade.probe_count());
        width_ = f.ray_columns * r::gi_ray_probes_per_row;
        height_ = (probes + r::gi_ray_probes_per_row - 1) / r::gi_ray_probes_per_row;
        columns_ = f.ray_columns;
        rays_.assign(static_cast<std::size_t>(width_) * height_, glm::vec4(0.0F));
        for (std::uint32_t i = 0; i < probes; ++i) {
            const int level = static_cast<int>(i) / per_level;
            const int rem = static_cast<int>(i) % per_level;
            const glm::ivec3 slot(rem % counts.x, (rem / counts.x) % counts.y,
                                  rem / (counts.x * counts.y));
            const glm::vec3 p = probe_of_slot(f.cascade, level, slot);
            for (std::uint32_t ray = 0; ray < columns_; ++ray) rays_[texel(i, ray)] = ray_(p, level, ray);
        }
        const VkDeviceSize bytes = rays_.size() * sizeof(glm::vec4);
        auto buf = g_->allocator.create_buffer(
            bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_AUTO,
            VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                VMA_ALLOCATION_CREATE_MAPPED_BIT);
        if (!buf) return std::unexpected(buf.error());
        std::memcpy(buf->mapped(), rays_.data(), bytes);
        if (auto fl = buf->flush(0, bytes); !fl) return std::unexpected(fl.error());
        staging_ = std::move(*buf);
        const VkBuffer src = staging_.handle();
        const rhi::ResourceHandle dst = f.rays;
        const VkExtent3D extent{width_, height_, 1};
        (void)graph.add_pass("gi_rays_upload", rhi::PassType::transfer)
            .writes(dst, rhi::ResourceUsage::transfer_dst)
            .execute([src, dst, extent](rhi::PassContext& ctx) {
                VkBufferImageCopy region{};
                region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
                region.imageExtent = extent;
                vkCmdCopyBufferToImage(ctx.cmd(), src, ctx.resolve(dst).image,
                                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
            });
        return {};
    }

    // The world position of the probe stored at `slot` of `level`.
    [[nodiscard]] static glm::vec3 probe_of_slot(const engine::renderer::ProbeCascade& cascade,
                                                 int level, const glm::ivec3& slot) {
        const engine::renderer::ProbeGrid& grid = cascade.levels[static_cast<std::size_t>(level)];
        const glm::ivec3 n = grid.counts;
        const glm::ivec3 d = slot - grid.base;
        const glm::ivec3 local(((d.x % n.x) + n.x) % n.x, ((d.y % n.y) + n.y) % n.y,
                               ((d.z % n.z) + n.z) % n.z);
        return engine::renderer::probe_position(grid, local);
    }

    // The rays of probe `index` (probe_linear_index order) last uploaded.
    [[nodiscard]] std::vector<glm::vec4> rays_of(std::uint32_t index) const {
        std::vector<glm::vec4> out;
        for (std::uint32_t ray = 0; ray < columns_; ++ray) out.push_back(rays_[texel(index, ray)]);
        return out;
    }

private:
    [[nodiscard]] std::size_t texel(std::uint32_t index, std::uint32_t ray) const {
        const std::uint32_t per_row = engine::renderer::gi_ray_probes_per_row;
        return static_cast<std::size_t>(index / per_row) * width_ + ray + columns_ * (index % per_row);
    }

    GpuContext*              g_;
    RayFn                    ray_;
    std::vector<glm::vec4>   rays_;
    std::uint32_t            width_ = 0;
    std::uint32_t            height_ = 0;
    std::uint32_t            columns_ = 0;
    engine::rhi::GpuBuffer   staging_;
};

// Settings for a cache the tests fill by upload: one level of 12 x 6 x 12
// probes 2 m apart (22 x 10 x 22 m around its centre, fully covered one
// spacing inside its faces; `spacing_m` scales it), every probe updated each
// frame, and neither relocation nor classification (their rays are made up).
[[nodiscard]] inline engine::renderer::GiSettings synthetic_gi(float intensity = 1.0F,
                                                               float spacing_m = 2.0F) {
    engine::renderer::GiSettings s;
    s.enabled = true;
    s.probes_xz = 12;
    s.probes_y = 6;
    s.probe_spacing_m = spacing_m;
    s.rays_per_probe = 32;
    s.cascades = 1;
    s.update_period = 1;
    s.hysteresis = 0.9F;
    s.relocation = false;
    s.classification = false;
    s.intensity = intensity;
    return s;
}

// Every ray of every probe returns `a` from far away: after the first frame
// the cache's irradiance and mean radiance are `a` everywhere it covers.
[[nodiscard]] inline UploadTracer::RayFn constant_light(const glm::vec3& a) {
    return [a](const glm::vec3&, int, std::uint32_t) { return glm::vec4(a, k_miss); };
}

// Places `probes` around `centre` and declares one update filled by `tracer`
// into `graph` (frame `frame`; the first update restarts every probe).
[[nodiscard]] inline std::expected<engine::renderer::RadianceCacheView, engine::core::Error>
add_synthetic_cache(engine::rhi::RenderGraph& graph, engine::renderer::ProbeVolume& probes,
                    UploadTracer& tracer, const engine::renderer::GiSettings& s,
                    const glm::vec3& centre, std::uint32_t frame = 0) {
    (void)probes.place(s, centre);
    return probes.update(graph, 0, s, tracer, engine::renderer::GiLighting{}, frame);
}

} // namespace quat::test::gi
