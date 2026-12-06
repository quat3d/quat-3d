#include "engine/renderer/probe_volume.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "compute_kernel.hpp"
#include "engine/core/deferred_release_queue.hpp"
#include "engine/core/profile.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "tracked_image.hpp"

namespace engine::renderer {

RadianceTracer::~RadianceTracer() = default;

namespace {

using detail::ComputeKernel;
using detail::groups_of;

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{"probe volume: " + std::move(what)});
}

constexpr VkImageLayout k_ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
constexpr VkImageLayout k_general = VK_IMAGE_LAYOUT_GENERAL;

enum RelocateSlot : std::uint8_t { l_volume, l_rays, l_data, l_boxes };
constexpr std::array<rhi::BindingRequest, 4> k_relocate{{
    {"g_volume", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_rays", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_probe_data", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
    {"g_boxes", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};
// g_boxes: a count, then (min, max) per GiLitBox, as float4s.
constexpr VkDeviceSize k_boxes_bytes = (1 + 2 * gi_max_lit_boxes) * sizeof(glm::vec4);
// gi_probe_blend's two entry points: each writes one atlas (b_atlas).
enum BlendSlot : std::uint8_t { b_volume, b_rays, b_data, b_atlas };
constexpr std::array<rhi::BindingRequest, 4> k_blend_irradiance{{
    {"g_volume", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_rays", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_probe_data", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_irradiance", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
}};
constexpr std::array<rhi::BindingRequest, 4> k_blend_visibility{{
    {"g_volume", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_rays", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_probe_data", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_visibility", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
}};
// blend_ambient: each probe's mean radiance (R15.2, the media's L0).
// g_probe_data: this frame's states, which mark a probe whose history starts.
enum AmbientSlot : std::uint8_t { m_volume, m_rays, m_data, m_ambient };
constexpr std::array<rhi::BindingRequest, 4> k_blend_ambient{{
    {"g_volume", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_rays", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_probe_data", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_ambient", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
}};

struct FrameSlot {
    rhi::GpuBuffer        constants;
    VkDeviceAddress       address = 0;
    rhi::GpuBuffer        boxes; // GiLitBox list for gi_probe_relocate
    rhi::DescriptorBuffer relocate, blend_irradiance, blend_visibility, blend_ambient;
};

[[nodiscard]] VkExtent3D extent_of(glm::ivec2 e) {
    return {static_cast<std::uint32_t>(e.x), static_cast<std::uint32_t>(e.y), 1};
}

} // namespace

struct ProbeVolume::Impl {
    const rhi::Device*             device = nullptr;
    rhi::GpuAllocator*             allocator = nullptr;
    rhi::DescriptorBufferFunctions fns{};
    ComputeKernel                  relocate, blend_irradiance, blend_visibility, blend_ambient;
    std::vector<FrameSlot>         slots;

    detail::TrackedImage irradiance, visibility, probe_data, ambient;
    // Atlases replaced by a grid-size change live on until the frames that
    // may still read them have retired (#442): no vkDeviceWaitIdle stall.
    struct Atlases {
        detail::TrackedImage irradiance, visibility, probe_data, ambient;
    };
    core::DeferredReleaseQueue retired{2};
    std::uint64_t              updates = 0; // the queue's frame number: one per update()
    glm::ivec3           counts{0}; // the atlases' probe counts
    int                  levels = 0;

    ProbeCascade cascade{};
    bool         placed = false;
    bool         history = false; // the atlases hold the previous frame's cache
    ProbeCascade previous{};      // the cascade the history was traced from

    [[nodiscard]] std::expected<void, core::Error> ensure(const glm::ivec3& c, int l);
};

ProbeVolume::ProbeVolume() = default;
ProbeVolume::~ProbeVolume() = default;
ProbeVolume::ProbeVolume(ProbeVolume&&) noexcept = default;
ProbeVolume& ProbeVolume::operator=(ProbeVolume&&) noexcept = default;

std::expected<ProbeVolume, core::Error>
ProbeVolume::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                    rhi::PipelineCache& cache, const std::string& cooked_shader_dir,
                    std::uint32_t frames_in_flight) {
    ProbeVolume out;
    out.impl_ = std::make_unique<Impl>();
    Impl& s = *out.impl_;
    s.device = &device;
    s.allocator = &allocator;
    s.fns = rhi::DescriptorBufferFunctions::load(device.handle());
    s.retired.set_frames_in_flight(std::max(frames_in_flight, 1U));
    if (!s.fns.valid()) return fail("descriptor buffer functions unavailable");
    const auto build = [&](ComputeKernel& k, const char* shader,
                           std::span<const rhi::BindingRequest> req,
                           const char* entry) -> std::expected<void, core::Error> {
        auto built = detail::build_compute_kernel(device, s.fns, cache, cooked_shader_dir, shader,
                                                  req, 0, "probe volume", entry);
        if (!built) return std::unexpected(built.error());
        k = std::move(*built);
        return {};
    };
    if (auto r = build(s.relocate, "gi_probe_relocate", k_relocate, "compute_main"); !r) {
        return std::unexpected(r.error());
    }
    if (auto r = build(s.blend_irradiance, "gi_probe_blend", k_blend_irradiance, "blend_irradiance"); !r) {
        return std::unexpected(r.error());
    }
    if (auto r = build(s.blend_visibility, "gi_probe_blend", k_blend_visibility, "blend_visibility"); !r) {
        return std::unexpected(r.error());
    }
    if (auto r = build(s.blend_ambient, "gi_probe_blend", k_blend_ambient, "blend_ambient"); !r) {
        return std::unexpected(r.error());
    }
    for (std::uint32_t i = 0; i < std::max(frames_in_flight, 1U); ++i) {
        FrameSlot slot;
        auto constants = allocator.create_buffer(
            sizeof(GpuProbeVolume),
            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VMA_MEMORY_USAGE_AUTO,
            VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                VMA_ALLOCATION_CREATE_MAPPED_BIT);
        if (!constants) return std::unexpected(constants.error());
        slot.constants = std::move(*constants);
        slot.address = rhi::buffer_device_address(device.handle(), slot.constants);
        auto boxes = allocator.create_buffer(
            k_boxes_bytes,
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VMA_MEMORY_USAGE_AUTO,
            VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                VMA_ALLOCATION_CREATE_MAPPED_BIT);
        if (!boxes) return std::unexpected(boxes.error());
        slot.boxes = std::move(*boxes);
        std::memset(slot.boxes.mapped(), 0, k_boxes_bytes);
        s.slots.push_back(std::move(slot));
    }
    // Descriptors keep a pointer to their layout: create them once the
    // kernels sit at their final address (inside the heap-allocated Impl).
    for (FrameSlot& slot : s.slots) {
        auto l = detail::make_descriptor(device, allocator, s.fns, s.relocate);
        auto bi = detail::make_descriptor(device, allocator, s.fns, s.blend_irradiance);
        auto bv = detail::make_descriptor(device, allocator, s.fns, s.blend_visibility);
        auto ba = detail::make_descriptor(device, allocator, s.fns, s.blend_ambient);
        if (!l || !bi || !bv || !ba) return fail("descriptor creation failed");
        slot.relocate = std::move(*l);
        slot.blend_irradiance = std::move(*bi);
        slot.blend_visibility = std::move(*bv);
        slot.blend_ambient = std::move(*ba);
        slot.relocate.write_uniform_buffer(s.relocate.slots[l_volume], slot.address,
                                           sizeof(GpuProbeVolume));
        slot.relocate.write_storage_buffer(s.relocate.slots[l_boxes],
                                           rhi::buffer_device_address(device.handle(), slot.boxes),
                                           k_boxes_bytes);
        slot.blend_irradiance.write_uniform_buffer(s.blend_irradiance.slots[b_volume],
                                                   slot.address, sizeof(GpuProbeVolume));
        slot.blend_visibility.write_uniform_buffer(s.blend_visibility.slots[b_volume],
                                                   slot.address, sizeof(GpuProbeVolume));
        slot.blend_ambient.write_uniform_buffer(s.blend_ambient.slots[m_volume], slot.address,
                                                sizeof(GpuProbeVolume));
    }
    return out;
}

std::expected<void, core::Error> ProbeVolume::Impl::ensure(const glm::ivec3& c, int l) {
    if (c == counts && l == levels && irradiance.valid()) return {};
    const VkDevice vk = device->handle();
    auto irr = detail::TrackedImage::create(
        vk, *allocator, gi_irradiance_format,
        extent_of(probe_atlas_extent(c, k_irradiance_texels, l)));
    if (!irr) return std::unexpected(irr.error());
    auto vis = detail::TrackedImage::create(
        vk, *allocator, gi_visibility_format,
        extent_of(probe_atlas_extent(c, k_visibility_texels, l)));
    if (!vis) return std::unexpected(vis.error());
    auto data = detail::TrackedImage::create(vk, *allocator, gi_probe_data_format,
                                             extent_of(glm::ivec2(c.x * c.y, c.z * l)));
    if (!data) return std::unexpected(data.error());
    auto amb = detail::TrackedImage::create(vk, *allocator, gi_ambient_format,
                                            extent_of(glm::ivec2(c.x * c.y, c.z * l)));
    if (!amb) return std::unexpected(amb.error());
    // Frames in flight may still read the old atlases: the new ones are built
    // alongside, and the old ones are destroyed once those frames have retired.
    // The new cache starts from black: the old probes sit on another lattice
    // (another spacing), so there is nothing to seed from without a resample.
    if (irradiance.valid()) {
        auto old = std::make_shared<Atlases>(Atlases{std::move(irradiance), std::move(visibility),
                                                     std::move(probe_data), std::move(ambient)});
        retired.push(updates, [old]() mutable { old.reset(); });
    }
    irradiance = std::move(*irr);
    visibility = std::move(*vis);
    probe_data = std::move(*data);
    ambient = std::move(*amb);
    counts = c;
    levels = l;
    history = false;
    return {};
}

const ProbeCascade& ProbeVolume::place(const GiSettings& settings, const glm::vec3& camera) {
    Impl& s = *impl_;
    s.cascade = probe_cascade_around(settings, camera, s.placed ? &s.cascade : nullptr);
    s.placed = true;
    return s.cascade;
}

const ProbeCascade& ProbeVolume::cascade() const { return impl_->cascade; }

namespace {
const rhi::GpuImage* image_of(const detail::TrackedImage& t) {
    return t.valid() ? &t.image : nullptr;
}
} // namespace

const rhi::GpuImage* ProbeVolume::irradiance_atlas() const {
    return impl_ ? image_of(impl_->irradiance) : nullptr;
}
const rhi::GpuImage* ProbeVolume::visibility_atlas() const {
    return impl_ ? image_of(impl_->visibility) : nullptr;
}
const rhi::GpuImage* ProbeVolume::probe_data_atlas() const {
    return impl_ ? image_of(impl_->probe_data) : nullptr;
}
const rhi::GpuImage* ProbeVolume::ambient_atlas() const {
    return impl_ ? image_of(impl_->ambient) : nullptr;
}

std::expected<RadianceCacheView, core::Error>
ProbeVolume::update(rhi::RenderGraph& graph, std::uint32_t slot_index, const GiSettings& settings,
                    RadianceTracer& tracer, const GiLighting& lighting, std::uint32_t frame,
                    bool reset, std::span<const GiLitBox> lit_boxes) {
    if (!impl_) return fail("not created");
    Impl& s = *impl_;
    QUAT_ZONE_N("gi_probe_volume");
    const GiSettings st = settings.sanitized();
    if (!st.enabled) {
        s.history = false;
        return RadianceCacheView{};
    }
    if (slot_index >= s.slots.size()) return fail("frame slot out of range");
    if (!s.placed) return fail("update() before place()");
    const ProbeCascade& cascade = s.cascade;
    ++s.updates;
    s.retired.collect(s.updates);
    if (auto r = s.ensure(cascade.finest().counts, cascade.count); !r) {
        return std::unexpected(r.error());
    }
    const bool restart = !s.history || reset;
    FrameSlot& slot = s.slots[slot_index];
    const GpuProbeVolume c = make_gpu_probe_volume(cascade, s.previous, restart, st, frame,
                                                   tracer.hit_distance_error());
    std::memcpy(slot.constants.mapped(), &c, sizeof(c));
    if (auto f = slot.constants.flush(0, sizeof(c)); !f) return std::unexpected(f.error());
    {
        const std::size_t n = std::min(lit_boxes.size(), gi_max_lit_boxes);
        auto* out = static_cast<glm::vec4*>(slot.boxes.mapped());
        out[0] = glm::vec4(static_cast<float>(n), 0.0F, 0.0F, 0.0F);
        for (std::size_t i = 0; i < n; ++i) {
            out[1 + 2 * i] = glm::vec4(lit_boxes[i].min, 0.0F);
            out[2 + 2 * i] = glm::vec4(lit_boxes[i].max, 0.0F);
        }
        if (auto f = slot.boxes.flush(0, (1 + 2 * n) * sizeof(glm::vec4)); !f) {
            return std::unexpected(f.error());
        }
    }

    const auto probes = static_cast<std::uint32_t>(cascade.probe_count());
    const std::uint32_t columns = gi_fixed_rays + static_cast<std::uint32_t>(st.rays_per_probe);
    const std::uint32_t ray_rows = (probes + gi_ray_probes_per_row - 1) / gi_ray_probes_per_row;
    const rhi::ResourceHandle irr = s.irradiance.import(graph, "gi_irradiance", false);
    const rhi::ResourceHandle vis = s.visibility.import(graph, "gi_visibility", false);
    const rhi::ResourceHandle data = s.probe_data.import(graph, "gi_probe_data", false);
    const rhi::ResourceHandle amb = s.ambient.import(graph, "gi_ambient", false);
    // TRANSFER_DST only for a tracer that fills the rays by copy (tests
    // upload known ray results to check the cache's passes against their CPU
    // references; RadianceTracer::fills_rays_by_copy).
    VkImageUsageFlags ray_usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    if (tracer.fills_rays_by_copy()) ray_usage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    const rhi::ResourceHandle rays = graph.create_transient_image(
        "gi_rays", gi_ray_format, {columns * gi_ray_probes_per_row, ray_rows}, ray_usage);

    ProbeTraceFrame job;
    job.slot = slot_index;
    job.rays = rays;
    job.irradiance = irr;
    job.visibility = vis;
    job.probe_data = data;
    job.volume_constants = slot.address;
    job.cascade = cascade;
    job.ray_columns = columns;
    job.lighting = &lighting;
    if (auto t = tracer.trace(graph, job); !t) return std::unexpected(t.error());

    Impl* impl = &s;
    FrameSlot* fs = &slot;
    graph.add_pass("gi_probe_relocate", rhi::PassType::compute)
        .reads(rays, rhi::ResourceUsage::sampled_compute)
        .writes(data, rhi::ResourceUsage::storage_read_write)
        .execute([impl, fs, rays, data, probes](rhi::PassContext& ctx) {
            const auto& k = impl->relocate.slots;
            rhi::DescriptorBuffer& d = fs->relocate;
            d.write_sampled_image(k[l_rays], ctx.resolve(rays).view, k_ro);
            d.write_storage_image(k[l_data], ctx.resolve(data).view, k_general);
            impl->relocate.dispatch(ctx.cmd(), d, nullptr, groups_of(probes, 64), 1, 1);
        });
    const glm::ivec3 counts = cascade.finest().counts;
    const auto tiles_x = static_cast<std::uint32_t>(counts.x * counts.y);
    const auto tiles_y = static_cast<std::uint32_t>(counts.z * cascade.count);
    const auto blend = [&](const char* name, ComputeKernel Impl::*kernel,
                           rhi::DescriptorBuffer FrameSlot::*set, rhi::ResourceHandle target) {
        graph.add_pass(name, rhi::PassType::compute)
            .reads(rays, rhi::ResourceUsage::sampled_compute)
            .reads(data, rhi::ResourceUsage::sampled_compute)
            .writes(target, rhi::ResourceUsage::storage_read_write)
            .execute([impl, fs, kernel, set, rays, data, target, tiles_x,
                      tiles_y](rhi::PassContext& ctx) {
                const ComputeKernel& kk = impl->*kernel;
                const auto& k = kk.slots;
                rhi::DescriptorBuffer& d = fs->*set;
                d.write_sampled_image(k[b_rays], ctx.resolve(rays).view, k_ro);
                d.write_sampled_image(k[b_data], ctx.resolve(data).view, k_ro);
                d.write_storage_image(k[b_atlas], ctx.resolve(target).view, k_general);
                kk.dispatch(ctx.cmd(), d, nullptr, tiles_x, tiles_y, 1);
            });
    };
    blend("gi_probe_blend_irradiance", &Impl::blend_irradiance, &FrameSlot::blend_irradiance, irr);
    blend("gi_probe_blend_visibility", &Impl::blend_visibility, &FrameSlot::blend_visibility, vis);
    graph.add_pass("gi_probe_blend_ambient", rhi::PassType::compute)
        .reads(rays, rhi::ResourceUsage::sampled_compute)
        .reads(data, rhi::ResourceUsage::sampled_compute)
        .writes(amb, rhi::ResourceUsage::storage_read_write)
        .execute([impl, fs, rays, data, amb, probes](rhi::PassContext& ctx) {
            const auto& k = impl->blend_ambient.slots;
            rhi::DescriptorBuffer& d = fs->blend_ambient;
            d.write_sampled_image(k[m_rays], ctx.resolve(rays).view, k_ro);
            d.write_sampled_image(k[m_data], ctx.resolve(data).view, k_ro);
            d.write_storage_image(k[m_ambient], ctx.resolve(amb).view, k_general);
            impl->blend_ambient.dispatch(ctx.cmd(), d, nullptr, groups_of(probes, 64), 1, 1);
        });

    s.history = true;
    s.previous = cascade;
    RadianceCacheView view;
    view.irradiance = irr;
    view.visibility = vis;
    view.probe_data = data;
    view.ambient = amb;
    view.constants = slot.address;
    view.intensity = st.intensity;
    return view;
}

} // namespace engine::renderer
