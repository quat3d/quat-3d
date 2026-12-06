// R15.2: the media lookup of lib/gi_lookup.slang (probe_ambient, what the
// froxel fog and the particles read) run on the GPU through
// gi_media_probe.slang: against its CPU mirror (probe_ambient.hpp) on a
// cache that is not uniform — a linear field, a buried probe, probes walled
// in by near hits, inactive probes, a scrolled volume whose slots are not
// its local coordinates — and on a real voxel-traced room, whose roof must
// keep the sky above it out of the medium under it (#486 review).

#include <algorithm>
#include <utility>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <cstring>
#include <expected>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/packing.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/probe_ambient.hpp"
#include "engine/renderer/probe_grid.hpp"
#include "engine/renderer/probe_volume.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/gi_fixtures.hpp"
#include "render/gi_synthetic_cache.hpp"
#include "renderer/compute_kernel.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/volume_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace rd = engine::renderer::detail;
using engine::core::Error;
using quat::test::gi::UploadTracer;

struct ProbePush {
    std::uint32_t count = 0;
    std::uint32_t pad[3] = {};
};

// The cache's images as the CPU mirror reads them.
struct CacheImages {
    std::vector<glm::vec4> ambient;
    std::vector<glm::vec4> data;
    std::vector<glm::vec2> moments;
    int                    width = 0; // per-probe images
    glm::ivec2             atlas{0};  // the moment atlas

    [[nodiscard]] r::ProbeMediaImages media() const {
        return {{ambient, width}, {data, width}, {moments, atlas.x, atlas.y}};
    }
};

std::expected<CacheImages, Error> read_cache(quat::test::GpuContext& g, const r::ProbeVolume& p) {
    CacheImages out;
    auto ambient = quat::test::read_rgba16f_volume(g, p.ambient_atlas()->handle(),
                                                   p.ambient_atlas()->extent());
    if (!ambient) return std::unexpected(ambient.error());
    auto data = quat::test::read_rgba16f_volume(g, p.probe_data_atlas()->handle(),
                                                p.probe_data_atlas()->extent());
    if (!data) return std::unexpected(data.error());
    const VkExtent3D vis = p.visibility_atlas()->extent();
    auto bytes = quat::test::read_image_bytes(g, p.visibility_atlas()->handle(), vis, 4);
    if (!bytes) return std::unexpected(bytes.error());
    out.moments.resize(bytes->size() / 4);
    for (std::size_t i = 0; i < out.moments.size(); ++i) {
        std::uint16_t h[2];
        std::memcpy(h, bytes->data() + i * 4, 4);
        out.moments[i] = {glm::unpackHalf1x16(h[0]), glm::unpackHalf1x16(h[1])};
    }
    out.ambient = std::move(*ambient);
    out.data = std::move(*data);
    out.width = static_cast<int>(p.ambient_atlas()->extent().width);
    out.atlas = {static_cast<int>(vis.width), static_cast<int>(vis.height)};
    return out;
}

// probe_ambient at `points` on the GPU (gi_media_probe.slang), reading the
// cache's atlases as they are after its last update, with constants `c`;
// `debug`, 16 per point: what the finest level read per probe.
struct GpuMedia {
    std::vector<glm::vec4> out;
    std::vector<glm::vec4> debug;
};
std::expected<GpuMedia, Error> gpu_media(quat::test::GpuContext& g,
                                                       const r::ProbeVolume& probes,
                                                       const r::GpuProbeVolume& c,
                                                       std::span<const glm::vec3> points) {
    const VkDevice vk = g.device.handle();
    const rhi::DescriptorBufferFunctions fns = rhi::DescriptorBufferFunctions::load(vk);
    const std::array<rhi::BindingRequest, 8> bindings{{
        {"g_volume", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
        {"g_ambient", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
        {"g_visibility", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
        {"g_probe_data", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
        {"g_linear", VK_DESCRIPTOR_TYPE_SAMPLER},
        {"g_in", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {"g_out", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {"g_debug", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    }};
    auto kernel = rd::build_compute_kernel(g.device, fns, g.cache, g.shader_dir, "gi_media_probe",
                                           bindings, sizeof(ProbePush), "gi media probe");
    if (!kernel) return std::unexpected(kernel.error());
    auto set = rd::make_descriptor(g.device, g.allocator, fns, *kernel);
    if (!set) return std::unexpected(set.error());
    const auto host_buffer = [&](VkDeviceSize bytes, VkBufferUsageFlags usage) {
        return g.allocator.create_buffer(
            bytes, usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, VMA_MEMORY_USAGE_AUTO,
            VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    };
    auto constants = host_buffer(sizeof(c), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    if (!constants) return std::unexpected(constants.error());
    std::memcpy(constants->mapped(), &c, sizeof(c));
    if (auto f = constants->flush(); !f) return std::unexpected(f.error());
    std::vector<glm::vec4> in;
    for (const glm::vec3& p : points) in.emplace_back(p, 0.0F);
    const VkDeviceSize bytes = in.size() * sizeof(glm::vec4);
    auto in_buf = host_buffer(bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    if (!in_buf) return std::unexpected(in_buf.error());
    auto out_buf = host_buffer(bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    if (!out_buf) return std::unexpected(out_buf.error());
    auto debug_buf = host_buffer(16 * bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    if (!debug_buf) return std::unexpected(debug_buf.error());
    std::memcpy(in_buf->mapped(), in.data(), bytes);
    if (auto f = in_buf->flush(); !f) return std::unexpected(f.error());

    const auto view_of = [&](const rhi::GpuImage* img, VkFormat format) {
        return rhi::create_image_view(vk, img->handle(), format);
    };
    auto ambient = view_of(probes.ambient_atlas(), r::gi_ambient_format);
    if (!ambient) return std::unexpected(ambient.error());
    auto visibility = view_of(probes.visibility_atlas(), r::gi_visibility_format);
    if (!visibility) return std::unexpected(visibility.error());
    auto data = view_of(probes.probe_data_atlas(), r::gi_probe_data_format);
    if (!data) return std::unexpected(data.error());
    auto sampler = rhi::create_sampler(vk, rhi::SamplerAddress::clamp_to_edge);
    if (!sampler) return std::unexpected(sampler.error());

    constexpr VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    const auto& k = kernel->slots;
    set->write_uniform_buffer(k[0], rhi::buffer_device_address(vk, *constants), sizeof(c));
    set->write_sampled_image(k[1], ambient->handle(), ro);
    set->write_sampled_image(k[2], visibility->handle(), ro);
    set->write_sampled_image(k[3], data->handle(), ro);
    set->write_sampler(k[4], sampler->handle());
    set->write_storage_buffer(k[5], rhi::buffer_device_address(vk, *in_buf), bytes);
    set->write_storage_buffer(k[6], rhi::buffer_device_address(vk, *out_buf), bytes);
    set->write_storage_buffer(k[7], rhi::buffer_device_address(vk, *debug_buf), 16 * bytes);
    ProbePush push;
    push.count = static_cast<std::uint32_t>(in.size());
    auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
        kernel->dispatch(cmd, *set, &push, rd::groups_of(push.count, 64), 1, 1);
        VkMemoryBarrier2 to_host{};
        to_host.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        to_host.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        to_host.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        to_host.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        to_host.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &to_host;
        vkCmdPipelineBarrier2(cmd, &dep);
    });
    if (!done) return std::unexpected(done.error());
    if (auto inv = out_buf->invalidate_mapped(); !inv) return std::unexpected(inv.error());
    if (auto inv = debug_buf->invalidate_mapped(); !inv) return std::unexpected(inv.error());
    GpuMedia out;
    out.out.resize(in.size());
    std::memcpy(out.out.data(), out_buf->mapped(), bytes);
    out.debug.resize(16 * in.size());
    std::memcpy(out.debug.data(), debug_buf->mapped(), 16 * bytes);
    return out;
}

std::expected<void, Error> run_frame(quat::test::GpuContext& g, r::ProbeVolume& probes,
                                     UploadTracer& tracer, const r::GiSettings& s,
                                     const glm::vec3& centre, std::uint32_t frame) {
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    auto view = quat::test::gi::add_synthetic_cache(graph, probes, tracer, s, centre, frame);
    if (!view) return std::unexpected(view.error());
    if (auto c = graph.compile(); !c) return std::unexpected(c.error());
    return quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) { graph.execute(cmd); });
}

// What the CPU mirror reads for the finest level's eight probes around `p`
// (k = x + 2 y + 4 z of the cell corner).
struct ProbeRead {
    glm::ivec3 lattice{0};
    glm::vec4  data{0.0F};    // offset (spacings), state
    glm::vec4  ambient{0.0F}; // rgb, open share
    float      dist = 0.0F;
    glm::vec2  moments{0.0F};
    float      weight = 0.0F; // before the trilinear weight
};

std::array<ProbeRead, 8> probe_reads(const r::GpuProbeVolume& c, const CacheImages& images,
                                     const glm::vec3& p) {
    const r::GpuProbeLevel& lv = c.levels[0];
    const glm::ivec3 counts(c.counts);
    const glm::vec3 lo = glm::vec3(glm::ivec3(lv.base)) * lv.spacing.x;
    const glm::ivec3 base = glm::clamp(glm::ivec3(glm::floor((p - lo) / lv.spacing.x)),
                                       glm::ivec3(0), counts - 1);
    const int n = c.atlas.y;
    std::array<ProbeRead, 8> out{};
    for (int i = 0; i < 8; ++i) {
        const glm::ivec3 local = glm::clamp(base + glm::ivec3(i & 1, (i >> 1) & 1, (i >> 2) & 1),
                                            glm::ivec3(0), counts - 1);
        ProbeRead& pr = out[static_cast<std::size_t>(i)];
        pr.lattice = glm::ivec3(lv.base) + local;
        const glm::ivec3 slot = ((pr.lattice % counts) + counts) % counts;
        const glm::ivec2 tile = r::probe_tile(counts, slot, 0);
        pr.data = images.data[static_cast<std::size_t>(tile.y * images.width + tile.x)];
        pr.ambient = images.ambient[static_cast<std::size_t>(tile.y * images.width + tile.x)];
        const glm::vec3 probe = glm::vec3(pr.lattice) * lv.spacing.x + glm::vec3(pr.data) * lv.spacing.x;
        pr.dist = glm::length(p - probe);
        const glm::vec3 dir = pr.dist > 1e-4F ? (p - probe) / pr.dist : glm::vec3(0.0F, 1.0F, 0.0F);
        const glm::vec2 at = glm::vec2(tile * (n + 2)) + 1.0F +
                             (r::oct_encode(dir) * 0.5F + 0.5F) * static_cast<float>(n);
        pr.moments = r::sample_moments({images.moments, images.atlas.x, images.atlas.y},
                                       at / glm::vec2(images.atlas));
        pr.weight = r::probe_crush(
            std::max(1e-6F, std::max(0.05F, r::probe_chebyshev(c, 0, pr.dist, pr.moments))));
    }
    return out;
}

// Prints what the GPU read (`debug`, gi_media_probe.slang's layout) beside
// what the CPU mirror reads, probe by probe.
void print_probes(const std::array<ProbeRead, 8>& cpu, std::span<const glm::vec4> debug) {
    for (std::size_t i = 0; i < cpu.size(); ++i) {
        const ProbeRead& c = cpu[i];
        const glm::vec4 gw = debug[2 * i];
        const glm::vec4 gd = debug[2 * i + 1];
        std::printf("  probe %d %d %d  cpu w %.5f dist %.4f m (%.4f %.4f) off (%.3f %.3f %.3f) open %.2f state %.0f r %.3f\n"
                    "              gpu w %.5f dist %.4f m (%.4f %.4f) off (%.3f %.3f %.3f) open %.2f\n",
                    c.lattice.x, c.lattice.y, c.lattice.z, c.weight, c.dist, c.moments.x,
                    c.moments.y, c.data.x, c.data.y, c.data.z, c.ambient.a, c.data.w, c.ambient.r,
                    gw.x, gw.y, gw.z, gw.w, gd.x, gd.y, gd.z, gd.w);
    }
}

// The comparison is ill-conditioned where a point lies on a probe's
// visibility step. The synthetic tracer is exact (hit-distance error 0, so
// no variance floor): DDGI's Chebyshev weight then steps at dist = mean
// hit distance, smoothed only by the moments' fp16 rounding (variance up to
// about 2.4e-4 m^2 at these distances, sqrt 0.016 m: past 1.3 of that the
// cubed weight is below the 0.05 floor on both sides). And the two sides
// filter the moments differently (Vulkan guarantees 4 sub-texel bits; the
// CPU's weights are exact), which moves the mean by up to the spread of a
// probe's tile — one fp16 ulp on the NVIDIA L4, where its blend left 0.4998
// beside 0.5. So points within 0.05 m of an open probe's mean hit are not
// compared.
constexpr float k_step_margin_m = 0.05F;

[[nodiscard]] bool near_a_visibility_step(const std::array<ProbeRead, 8>& reads) {
    for (const ProbeRead& pr : reads) {
        if (pr.ambient.a > 0.0F && std::abs(pr.dist - pr.moments.x) < k_step_margin_m) return true;
    }
    return false;
}

// The shader and the CPU mirror read the same fp16 images and do the same
// fp32 arithmetic, bar the order the compiler picks (contraction into fused
// multiply-adds): about 40 operations per probe, each within an ulp, the
// Chebyshev term and the crush cubing their inputs' error. 2^-14 of the
// largest value covers that with room; a wrong slot, weight or visibility
// is off by tenths. The moments are constant across every probe's tile
// (each probe's rays share one hit distance, a power of two where it
// matters: the weighted means are exact), so the GPU's bilinear weight
// precision drops out.
float bound(float largest) { return std::ldexp(largest, -14) + std::ldexp(1.0F, -20); }

TEST(GpuGiMediaLookup, ShaderMatchesItsCpuMirrorOnANonUniformCache) {
    QUAT_REQUIRE_GPU(g);
    r::GiSettings s = quat::test::gi::synthetic_gi();
    s.probes_xz = 6;
    s.probes_y = 4;
    s.classification = true; // the buried probe switches off
    s.relocation = true;     // the walled probes move off their floor
    const auto field = [](const glm::vec3& p) {
        return glm::vec3(1.0F + 0.1F * p.x, 2.0F + 0.05F * p.y, 3.0F - 0.08F * p.z);
    };
    const auto lattice = [&s](const glm::vec3& p) {
        return glm::ivec3(glm::round(p / s.probe_spacing_m));
    };
    // In lattice coordinates: the plane x = 1 is walled in (every ray hits
    // 0.5 m out, a bright surface; the fixed rays relocation reads find a
    // floor 0.25 m below and open sky above, so the probes move up), one
    // probe is
    // buried (every ray a back face 10 m in: stored as -2, so its moments
    // do not reject it), the rest see the field from far away.
    const glm::ivec3 buried{0, 0, -1};
    UploadTracer tracer(*g, [&](const glm::vec3& p, int, std::uint32_t ray) {
        const glm::ivec3 l = lattice(p);
        if (l == buried) return glm::vec4(0.0F, 0.0F, 0.0F, -2.0F);
        if (l.x == 1) {
            const float up = ray < 32U ? r::spherical_fibonacci(ray, 32U).y : 0.0F;
            const float hit = up < -0.7F ? 0.25F : up > 0.7F ? quat::test::gi::k_miss : 0.5F;
            return glm::vec4(field(p) + 4.0F, hit);
        }
        return glm::vec4(field(p), quat::test::gi::k_miss);
    });
    auto probes = r::ProbeVolume::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(probes);
    // Scroll between frames so that slots are not local coordinates.
    const glm::vec3 c0{0.3F, 1.0F, -0.4F};
    const glm::vec3 c1 = c0 + glm::vec3(2.0F * 2.6F, 0.0F, -2.0F * 1.7F);
    ASSERT_OK(run_frame(*g, *probes, tracer, s, c0, 0));
    const r::ProbeCascade before = probes->cascade();
    for (std::uint32_t frame = 1; frame < 4; ++frame) ASSERT_OK(run_frame(*g, *probes, tracer, s, c1, frame));
    const r::ProbeCascade cascade = probes->cascade();
    ASSERT_NE(before.finest().base, cascade.finest().base);
    ASSERT_NE(cascade.finest().base % cascade.finest().counts, glm::ivec3(0))
        << "the slots must not be the local coordinates";
    const r::GpuProbeVolume c = r::make_gpu_probe_volume(cascade, cascade, false, s, 3);
    const glm::ivec3 buried_local = buried - cascade.finest().base;
    ASSERT_TRUE(glm::all(glm::greaterThanEqual(buried_local, glm::ivec3(0))) &&
                glm::all(glm::lessThan(buried_local, cascade.finest().counts)))
        << "the buried probe is in the volume";
    ASSERT_GE(1 - cascade.finest().base.x, 0) << "so is the walled plane";

    // Points over the volume and a spacing beyond it (coverage fading out),
    // denser around the buried probe and the walled plane.
    const r::ProbeGrid& grid = cascade.finest();
    const glm::vec3 lo = grid.min_corner() - 1.0F;
    const glm::vec3 hi = grid.min_corner() + grid.extent() + 1.0F;
    std::vector<glm::vec3> points;
    std::uint32_t state = 2026U;
    const auto unit = [&] {
        state = state * 1664525U + 1013904223U;
        return static_cast<float>(state >> 8U) * (1.0F / 16777216.0F);
    };
    for (int i = 0; i < 192; ++i) points.push_back(glm::mix(lo, hi, glm::vec3(unit(), unit(), unit())));
    for (const glm::ivec3 centre : {buried, glm::ivec3(1, 0, 0), glm::ivec3(1, 1, -1)}) {
        for (int i = 0; i < 32; ++i) {
            points.push_back(glm::vec3(centre) * s.probe_spacing_m +
                             (glm::vec3(unit(), unit(), unit()) - 0.5F) * 2.0F * s.probe_spacing_m);
        }
    }

    auto images = read_cache(*g, *probes);
    ASSERT_OK(images);
    // Points 0.4 m above every relocated probe: inside its 0.5 m hits from
    // where it stands, beyond them from its lattice point when it moved up
    // more than 0.1 m (the lookup must measure from the moved probe).
    float largest_move = 0.0F;
    for (int z = 0; z < grid.counts.z; ++z) {
        for (int y = 0; y < grid.counts.y; ++y) {
            for (int x = 0; x < grid.counts.x; ++x) {
                const glm::ivec3 local{x, y, z};
                const glm::ivec2 t = r::probe_tile(grid.counts, r::probe_storage(grid, local), 0);
                const glm::vec4 d = images->data[static_cast<std::size_t>(t.y * images->width + t.x)];
                if (glm::length(glm::vec3(d)) < 0.01F) continue;
                const glm::vec3 moved = r::probe_position(grid, local) + glm::vec3(d) * grid.spacing;
                points.push_back(moved + glm::vec3(0.05F, 0.4F, -0.03F));
                largest_move = std::max(largest_move, glm::length(glm::vec3(d)) * grid.spacing);
            }
        }
    }
    ASSERT_GT(largest_move, 0.1F) << "relocation moved the walled probes off their floor";
    auto gpu = gpu_media(*g, *probes, c, points);
    ASSERT_OK(gpu);
    SCOPED_TRACE("atlas " + std::to_string(images->atlas.x) + " x " + std::to_string(images->atlas.y) +
                 ", interior " + std::to_string(c.atlas.y));
    const r::ProbeMediaImages media = images->media();
    int compared = 0;
    int on_a_step = 0; // not compared: within k_step_margin_m of a visibility step
    int rejected = 0;  // points where a walled probe's visibility mattered
    for (std::size_t i = 0; i < points.size(); ++i) {
        const glm::vec4 cpu = r::probe_ambient(c, media, points[i]);
        const glm::vec4 got = gpu->out[i];
        const float largest = std::max({std::abs(cpu.r), std::abs(cpu.g), std::abs(cpu.b), 1.0F});
        const std::array<ProbeRead, 8> reads = probe_reads(c, *images, points[i]);
        if (near_a_visibility_step(reads)) {
            ++on_a_step;
            continue;
        }
        bool near = true;
        for (int ch = 0; ch < 4; ++ch) near = near && std::abs(got[ch] - cpu[ch]) <= bound(largest);
        if (!near) print_probes(reads, std::span(gpu->debug).subspan(16 * i, 16));
        for (int ch = 0; ch < 4; ++ch) {
            ASSERT_NEAR(got[ch], cpu[ch], bound(largest))
                << "channel " << ch << " at " << points[i].x << ", " << points[i].y << ", "
                << points[i].z;
        }
        ++compared;
        if (cpu.a > 0.5F && cpu.r < field(points[i]).r + 0.5F &&
            glm::abs(points[i].x - s.probe_spacing_m) < s.probe_spacing_m) {
            ++rejected;
        }
    }
    EXPECT_EQ(compared + on_a_step, static_cast<int>(points.size()));
    EXPECT_LT(on_a_step, static_cast<int>(points.size()) / 10)
        << "most points are compared: " << compared << " compared, " << on_a_step
        << " on a visibility step";
    // The test reaches the cases it is for.
    EXPECT_GT(rejected, 10) << "points beside the walled plane that its probes do not light";
    const glm::ivec2 t = r::probe_tile(grid.counts, r::probe_storage(grid, buried - grid.base), 0);
    const glm::vec4 b = images->ambient[static_cast<std::size_t>(t.y * images->width + t.x)];
    EXPECT_EQ(b.a, 0.0F) << "the buried probe has no open ray";
    const glm::vec4 st = images->data[static_cast<std::size_t>(t.y * images->width + t.x)];
    EXPECT_GT(st.a, 0.5F) << "classification switched the buried probe off";
}

// An inactive probe (here buried: classification switches it off) traces
// its fixed rays only, and surfaces skip it, but media read its distance
// moments: they follow those rays. The probe's rays move from 10 m back
// faces (stored -2) to 2.5 m ones (-0.5); its tile's moments follow
// within the hysteresis (the settings' least, 0.5: 14 frames leave 0.5^14
// of the old value). (Before the #486 review an inactive probe's moments
// kept their value from when it was last active.)
TEST(GpuGiMediaLookup, InactiveProbesMomentsFollowTheirFixedRays) {
    QUAT_REQUIRE_GPU(g);
    r::GiSettings s = quat::test::gi::synthetic_gi();
    s.probes_xz = 4;
    s.probes_y = 2;
    s.classification = true;
    s.hysteresis = 0.0F; // sanitised up to its least
    const glm::ivec3 buried{0, 0, 0};
    float back = -2.0F;
    UploadTracer tracer(*g, [&](const glm::vec3& p, int, std::uint32_t) {
        if (glm::ivec3(glm::round(p / s.probe_spacing_m)) == buried) {
            return glm::vec4(0.0F, 0.0F, 0.0F, back);
        }
        return glm::vec4(1.0F, 1.0F, 1.0F, quat::test::gi::k_miss);
    });
    auto probes = r::ProbeVolume::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(probes);
    const glm::vec3 centre{0.5F, 0.5F, 0.5F};
    const auto tile_moments = [&]() -> std::expected<std::vector<glm::vec2>, Error> {
        auto images = read_cache(*g, *probes);
        if (!images) return std::unexpected(images.error());
        const r::ProbeGrid& grid = probes->cascade().finest();
        const glm::ivec2 t = r::probe_tile(grid.counts, r::probe_storage(grid, buried - grid.base), 0);
        const glm::vec4 d = images->data[static_cast<std::size_t>(t.y * images->width + t.x)];
        if (d.a < 0.5F) return std::unexpected(Error{"the buried probe is active"});
        std::vector<glm::vec2> out;
        const glm::ivec2 extent = images->atlas;
        const int interior = static_cast<int>(extent.x / (grid.counts.x * grid.counts.y)) - 2;
        for (int j = 1; j <= interior; ++j) {
            for (int i = 1; i <= interior; ++i) {
                const glm::ivec2 at = t * (interior + 2) + glm::ivec2(i, j);
                out.push_back(images->moments[static_cast<std::size_t>(at.y * extent.x + at.x)]);
            }
        }
        return out;
    };
    for (std::uint32_t frame = 0; frame < 3; ++frame) {
        ASSERT_OK(run_frame(*g, *probes, tracer, s, centre, frame));
    }
    auto before = tile_moments();
    ASSERT_OK(before);
    for (const glm::vec2& m : *before) ASSERT_NEAR(m.x, 2.0F, 1e-3F);
    back = -0.5F;
    for (std::uint32_t frame = 3; frame < 17; ++frame) {
        ASSERT_OK(run_frame(*g, *probes, tracer, s, centre, frame));
    }
    auto after = tile_moments();
    ASSERT_OK(after);
    for (const glm::vec2& m : *after) {
        EXPECT_NEAR(m.x, 0.5F, 1e-3F);
        EXPECT_NEAR(m.y, 0.25F, 1e-3F);
    }
}

// A closed room under a sunlit roof 0.4 m thick: the probe plane above the
// roof sees sky and sun, the one inside the room nothing. A medium just
// under the roof, between the two planes, must stay dark: the probes above
// see the roof's top 0.6 m below them, nearer than the point, and their
// Chebyshev visibility rejects them. (Before the #486 review the lookup
// weighted them by trilinear weight alone: 35 to 45 % of the sky's light
// here.) What remains is not the tracer (gi_thin_slab_test: no ray passes the
// roof) but the moments' filtering (#504, from this test's dump): the point
// at y 2.9 sees one probe above the roof, 1.1 m up and 2 m to the side (62
// degrees from vertical, 2.33 m away), whose moments toward it read mean hit
// 2.16 m (mean^2 6.46, sigma 1.33 m) where the roof's top is 1.28 m along
// that direction. A distance lobe (cos^50, texels about 13 degrees apart)
// laid across a plane seen that obliquely averages hits from about 1.0 to
// 2.7 m, so the mean is pulled past the point (2.33 m), Chebyshev's bound
// reads about 0.985 (the measured weight is 0.955, cubed) and the probe,
// which sees the sky, takes nearly the whole weight of the upper pair: 5.8 %
// of the sky. The surfaces' lookup reads the same moments. Points 0.2 and
// 0.1 m lower (y 2.8, 2.7) read 0.2 %. Fix: hit distances clamp at one cell
// diagonal (gi_probe_blend.slang) and the Chebyshev variance is capped at
// 0.3 of the mean and its bound remapped by Lauritzen's light-bleeding
// reduction (probe_chebyshev). The 2 % bound is a margin over the arithmetic
// from the moments (about 0.8 % at y 2.9); the measured share of each point
// is recorded as the test property roof_medium_share_<i> (CI results, and the
// PR body); tests/renderer/probe_ambient_test.cpp
// guards the other side (a visible point keeps its probe).
TEST(GpuGiMediaLookup, AClosedRoomsMediumSeesNoSkyThroughTheRoof) {
    QUAT_REQUIRE_GPU(g);
    namespace gi = quat::test::gi;
    const quat::test::occlusion::Camera cam =
        quat::test::occlusion::look_at({0.0F, 2.0F, 0.0F}, {0.0F, 1.0F, -3.0F});
    auto scene = gi::make_scene(*g, gi::box_room(false), {glm::vec3(0.7F)}, cam);
    ASSERT_OK(scene);
    auto passes = gi::make_passes(*g);
    ASSERT_OK(passes);
    r::GiSettings s = gi::test_gi();
    s.cascades = 1;
    s.probe_spacing_m = 2.0F; // lattice planes y = 2 (in the room) and 4 (above the roof)
    r::DirectionalLightParams light;
    light.direction = {0.3F, 1.0F, 0.2F, 0.0F};
    light.color = {1.0F, 1.0F, 1.0F, 3.0F};
    light.ambient = {0.5F, 0.5F, 0.5F, 0.0F};
    ASSERT_OK(gi::render(*g, *passes, *scene, light, s, 12));
    const r::ProbeCascade& cascade = passes->probes.cascade();
    const r::GpuProbeVolume c = r::make_gpu_probe_volume(cascade, cascade, false, s, 11,
                                                         passes->tracer->hit_distance_error());
    // Under the roof (3.0 m) in the room's middle, and above the roof.
    const std::vector<glm::vec3> points{{0.3F, 2.8F, -0.2F}, {-0.6F, 2.9F, 0.5F},
                                        {0.4F, 2.7F, 0.9F},  {0.3F, 5.0F, -0.2F}};
    auto got = gpu_media(*g, passes->probes, c, points);
    ASSERT_OK(got);
    const float sky = gi::luminance(glm::vec3(got->out[3]));
    ASSERT_GT(sky, 0.3F) << "above the roof the medium sees the sky";
    for (std::size_t i = 0; i < 3; ++i) {
        const float under = gi::luminance(glm::vec3(got->out[i]));
        // What each of the finest level's eight probes read toward the point
        // (#504): the weight, the distance to it, the moments' mean and mean^2.
        // Kept for the failure message only.
        std::string dump = "medium under the roof at y " + std::to_string(points[i].y) + ": " +
                           std::to_string(under) + " (above: " + std::to_string(sky) + ")\n";
        for (std::size_t k = 0; k < 8; ++k) {
            const glm::vec4 w = got->debug[16 * i + 2 * k];
            const glm::vec4 d = got->debug[16 * i + 2 * k + 1];
            char line[160];
            std::snprintf(line, sizeof line,
                          "  k%zu w %.5f dist %.3f mean %.3f mean^2 %.3f  offset (%.2f %.2f %.2f) open %.2f\n",
                          k, w.x, w.y, w.z, w.w, d.x, d.y, d.z, d.w);
            dump += line;
        }
        RecordProperty("roof_medium_share_" + std::to_string(i), std::to_string(under / sky));
        EXPECT_LT(under, 0.02F * sky) << "point " << i << "\n" << dump;
    }
}

// Particles and froxel fog read the cache through the media lookup, which
// counts the inactive probes' ambient (an inactive probe keeps the sky's
// ambient and its moments, only its irradiance is not traced). In open air
// above a floor, where every probe above the first rows is inactive, the
// medium must read the sky's light, not black (#598). The same room, with its
// roof, is the closed-room test above; here there is nothing above the floor.
TEST(GpuGiMediaLookup, TheMediumInOpenAirAboveAFloorReadsTheSky) {
    QUAT_REQUIRE_GPU(g);
    namespace gi = quat::test::gi;
    const quat::test::occlusion::Camera cam =
        quat::test::occlusion::look_at({0.0F, 2.0F, 0.0F}, {0.0F, 1.0F, -3.0F});
    const std::vector<gi::Box> floor{{{-40.0F, -0.5F, -40.0F}, {40.0F, 0.0F, 40.0F}, 0}};
    auto scene = gi::make_scene(*g, floor, {glm::vec3(0.7F)}, cam);
    ASSERT_OK(scene);
    auto passes = gi::make_passes(*g);
    ASSERT_OK(passes);
    r::GiSettings s = gi::test_gi();
    s.cascades = 1;
    s.probe_spacing_m = 2.0F;
    r::DirectionalLightParams light;
    light.direction = {0.3F, 1.0F, 0.2F, 0.0F};
    light.color = {1.0F, 1.0F, 1.0F, 3.0F};
    light.ambient = {0.5F, 0.5F, 0.5F, 0.0F};
    ASSERT_OK(gi::render(*g, *passes, *scene, light, s, 12));
    const r::ProbeCascade& cascade = passes->probes.cascade();
    const r::GpuProbeVolume c = r::make_gpu_probe_volume(cascade, cascade, false, s, 11,
                                                         passes->tracer->hit_distance_error());
    // 4 to 5 m above the floor: beyond every probe the floor keeps active.
    const std::vector<glm::vec3> points{{0.3F, 4.6F, -0.2F}, {-0.6F, 5.0F, 0.5F}, {0.4F, 4.4F, 0.9F}};
    auto got = gpu_media(*g, passes->probes, c, points);
    ASSERT_OK(got);
    std::string dump;
    for (std::size_t i = 0; i < points.size(); ++i) {
        const glm::vec4 m = got->out[i];
        dump += "y " + std::to_string(points[i].y) + ": " + std::to_string(gi::luminance(glm::vec3(m))) +
                " (alpha " + std::to_string(m.a) + ")\n";
    }
    for (std::size_t i = 0; i < points.size(); ++i) {
        // The sky and the sun's ambient together read about 0.7 above the
        // closed-room test's roof; half of that rules out black.
        EXPECT_GT(gi::luminance(glm::vec3(got->out[i])), 0.3F) << "point " << i << "\n" << dump;
    }
}

// #670: probes without history wait for their phase. Light is a function of
// position, so a stale slot (the light of the probe that left) is told from
// a fresh one.
glm::vec3 position_light(const glm::vec3& p) { return {0.5F + 0.04F * p.x, 0.5F, 0.5F}; }

TEST(GpuGiMediaLookup, ProbesWithoutHistoryWaitForTheirPhaseAndTheLookupSkipsThem) {
    QUAT_REQUIRE_GPU(g);
    r::GiSettings s = quat::test::gi::synthetic_gi();
    s.update_period = 4; // hysteresis stays 0.9: a probe that blended its stale slot would show it
    UploadTracer tracer(*g, [](const glm::vec3& p, int, std::uint32_t) {
        return glm::vec4(position_light(p), quat::test::gi::k_miss);
    });
    auto probes = r::ProbeVolume::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(probes);
    constexpr int period = 4;
    const glm::vec3 c0{0.0F, 1.0F, 0.0F};

    // The restart frame: about 1 / period of the probes update, and a
    // probe that does takes the light outright (not blended from black); the
    // rest are marked unset (state 2).
    ASSERT_OK(run_frame(*g, *probes, tracer, s, c0, 0));
    {
        const r::ProbeGrid grid = probes->cascade().finest();
        auto images = read_cache(*g, *probes);
        ASSERT_OK(images);
        int written = 0;
        int unset = 0;
        for (int z = 0; z < grid.counts.z; ++z) {
            for (int y = 0; y < grid.counts.y; ++y) {
                for (int x = 0; x < grid.counts.x; ++x) {
                    const glm::ivec3 local{x, y, z};
                    const glm::ivec2 t = r::probe_tile(grid.counts, r::probe_storage(grid, local), 0);
                    const auto at = static_cast<std::size_t>(t.y * images->width + t.x);
                    const bool updates = r::probe_updates(grid.base + local, period, 0);
                    const glm::vec4 ambient = images->ambient[at];
                    const float state = images->data[at].a;
                    if (updates) {
                        ++written;
                        const glm::vec3 want = position_light(r::probe_position(grid, local));
                        for (int ch = 0; ch < 3; ++ch) {
                            EXPECT_NEAR(ambient[ch], want[ch], 0.01F) << x << "," << y << "," << z;
                        }
                        EXPECT_NE(state, 2.0F);
                    } else {
                        ++unset;
                        EXPECT_EQ(state, 2.0F) << x << "," << y << "," << z;
                        // Its atlas texels are whatever the image held: the state is the contract.
                    }
                }
            }
        }
        const int n = grid.probe_count();
        EXPECT_LE(written, (n + period - 1) / period + 1);
        EXPECT_GE(written, n / period - 1);
        EXPECT_EQ(written + unset, n);
    }
    for (std::uint32_t frame = 1; frame < static_cast<std::uint32_t>(period); ++frame) {
        ASSERT_OK(run_frame(*g, *probes, tracer, s, c0, frame));
    }
    const r::ProbeCascade before = probes->cascade();

    // Scroll a few columns in x: the probes that enter sit in the slots of the
    // ones that left, holding their light (stale: 24 m away along x).
    const glm::vec3 c1 = c0 + glm::vec3(3.1F * s.probe_spacing_m, 0.0F, 0.0F);
    ASSERT_OK(run_frame(*g, *probes, tracer, s, c1, period));
    const r::ProbeCascade cascade = probes->cascade();
    const r::ProbeGrid grid = cascade.finest();
    const glm::ivec3 moved = grid.base - before.finest().base;
    const int shift = moved.x; // columns that entered (the hysteresis decides 3 or 4)
    ASSERT_GE(shift, 3);
    ASSERT_EQ(moved, glm::ivec3(shift, 0, 0));
    auto images = read_cache(*g, *probes);
    ASSERT_OK(images);
    const auto tile_of = [&](const glm::ivec3& local) {
        const glm::ivec2 t = r::probe_tile(grid.counts, r::probe_storage(grid, local), 0);
        return static_cast<std::size_t>(t.y * images->width + t.x);
    };
    const auto entered = [&](const glm::ivec3& local) {
        return r::probe_scrolled_in(grid, before.finest().base, local);
    };
    for (int z = 0; z < grid.counts.z; ++z) {
        for (int y = 0; y < grid.counts.y; ++y) {
            for (int x = 0; x < grid.counts.x; ++x) {
                const glm::ivec3 local{x, y, z};
                if (!entered(local)) continue;
                const std::size_t at = tile_of(local);
                if (r::probe_updates(grid.base + local, period, period)) {
                    // Fresh: the light where it stands, not blended with its slot's history.
                    const glm::vec3 want = position_light(r::probe_position(grid, local));
                    EXPECT_NEAR(images->ambient[at].r, want.r, 0.01F) << x << "," << y << "," << z;
                    EXPECT_NE(images->data[at].a, 2.0F);
                } else {
                    EXPECT_EQ(images->data[at].a, 2.0F) << x << "," << y << "," << z;
                }
            }
        }
    }

    // The lookup inside cells that hold both an unset probe (its slot still
    // has the stale light, whose moments say it sees everything) and a valid
    // one reads the valid ones only: between their lights, not pulled toward
    // the stale one 0.96 lower.
    const r::GpuProbeVolume c = r::make_gpu_probe_volume(cascade, before, false, s, period);
    std::vector<glm::vec3> points;
    std::vector<std::pair<float, float>> allowed; // the lights of the valid corners: min, max
    for (int z = 2; z <= 8; ++z) {
        for (int y = 1; y <= 3; ++y) {
            for (int x = grid.counts.x - shift - 1; x <= grid.counts.x - shift; ++x) {
                float lo = 1e9F;
                float hi = -1e9F;
                bool any_unset = false;
                for (int k = 0; k < 8; ++k) {
                    const glm::ivec3 local{x + (k & 1), y + ((k >> 1) & 1), z + ((k >> 2) & 1)};
                    const bool unset = entered(local) && !r::probe_updates(grid.base + local, period, period);
                    any_unset = any_unset || unset;
                    if (unset) continue;
                    const float light = position_light(r::probe_position(grid, local)).r;
                    lo = std::min(lo, light);
                    hi = std::max(hi, light);
                }
                if (!any_unset || hi < lo) continue;
                points.push_back(r::probe_position(grid, {x, y, z}) + glm::vec3(0.5F * s.probe_spacing_m));
                allowed.push_back({lo, hi});
            }
        }
    }
    ASSERT_GE(points.size(), 8U) << "cells with an unset and a valid probe";
    auto got = gpu_media(*g, *probes, c, points);
    ASSERT_OK(got);
    for (std::size_t i = 0; i < points.size(); ++i) {
        EXPECT_GE(got->out[i].r, allowed[i].first - 0.02F) << "point " << i;
        EXPECT_LE(got->out[i].r, allowed[i].second + 0.02F) << "point " << i;
    }
}

} // namespace
