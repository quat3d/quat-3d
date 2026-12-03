#include "engine/renderer/cloud_noise_pass.hpp"

#include <array>
#include <utility>

#include "compute_kernel.hpp"
#include "engine/renderer/cloud_noise.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"

namespace engine::renderer {

namespace {

struct BakePush {
    std::uint32_t which = 0;    // volume / texture index
    std::uint32_t size = 0;     // a power of two (cloud_noise.hpp)
    float         inv_size = 0; // 1 / size, exact
    std::uint32_t pad0 = 0;
};

[[nodiscard]] constexpr BakePush bake_push(std::uint32_t which, std::uint32_t size) {
    return {which, size, 1.0F / static_cast<float>(size), 0};
}

// cloud_noise_mip.slang's push constants.
struct MipPush {
    std::uint32_t size = 0; // destination level edge
    std::uint32_t pad0 = 0;
    std::uint32_t pad1 = 0;
    std::uint32_t pad2 = 0;
};

constexpr std::array<rhi::BindingRequest, 1> k_volume_bindings{{
    {"g_volume", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
}};
constexpr std::array<rhi::BindingRequest, 1> k_texture_bindings{{
    {"g_texture", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
}};
constexpr std::array<rhi::BindingRequest, 2> k_mip_bindings{{
    {"g_src", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_dst", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
}};

constexpr VkImageUsageFlags k_usage =
    VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

// The bakes write the UNORM16 bits themselves (lib/cloud_noise.slang
// unorm16_bits) through an integer view of each texture: an image store's
// float -> UNORM conversion rounds as the implementation chooses (it need not
// be to nearest), so the CPU mirror could not predict it (#391). The detail
// mip chain reads and writes the integer views too (cloud_noise_mip.slang,
// #450); every reader samples the UNORM views.
//
// Nothing stores through a UNORM view, and RGBA16 UNORM storage is optional in
// Vulkan (shaderStorageImageExtendedFormats) where RGBA16 UINT storage is
// mandatory. So the images take EXTENDED_USAGE (STORAGE need only be
// supported by some view format) and the UNORM views are SAMPLED only (#471).
constexpr VkFormat k_store_format = VK_FORMAT_R16G16B16A16_UINT;
constexpr std::array<VkFormat, 2> k_view_formats{cloud_noise_format, k_store_format};
constexpr VkImageCreateFlags k_flags =
    VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT | VK_IMAGE_CREATE_EXTENDED_USAGE_BIT;
constexpr VkImageUsageFlags k_sampled_only = VK_IMAGE_USAGE_SAMPLED_BIT;

} // namespace

std::expected<CloudNoisePass, core::Error>
CloudNoisePass::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                       rhi::PipelineCache& cache, const std::string& cooked_shader_dir) {
    const rhi::DescriptorBufferFunctions fns = rhi::DescriptorBufferFunctions::load(device.handle());
    if (!fns.valid()) {
        return std::unexpected(core::Error{"cloud noise: descriptor buffer functions unavailable"});
    }
    // The bakes reproduce the CPU twin (cloud_noise.cpp, compiled without FP
    // contraction) to within the bound tests/renderer/cloud_noise_test.cpp
    // derives from Vulkan's precision table. That derivation needs + - *
    // correctly rounded on the device too, and Vulkan otherwise lets a driver
    // fuse a multiply into an add, so the bakes load without contraction
    // (#391, #450).
    auto volume_kernel = detail::build_compute_kernel(
        device, fns, cache, cooked_shader_dir, "cloud_noise_bake", k_volume_bindings,
        sizeof(BakePush), "cloud noise", "compute_main", true);
    if (!volume_kernel) return std::unexpected(volume_kernel.error());
    auto texture_kernel = detail::build_compute_kernel(
        device, fns, cache, cooked_shader_dir, "cloud_noise_bake_2d", k_texture_bindings,
        sizeof(BakePush), "cloud noise", "compute_main", true);
    if (!texture_kernel) return std::unexpected(texture_kernel.error());
    auto mip_kernel = detail::build_compute_kernel(device, fns, cache, cooked_shader_dir,
                                                   "cloud_noise_mip", k_mip_bindings,
                                                   sizeof(MipPush), "cloud noise mips");
    if (!mip_kernel) return std::unexpected(mip_kernel.error());

    CloudNoisePass out;
    using cloud_noise::k_base_size;
    using cloud_noise::k_curl_size;
    using cloud_noise::k_detail_size;
    using cloud_noise::k_weather_size;
    auto base = allocator.create_image_3d(cloud_noise_format,
                                          {k_base_size, k_base_size, k_base_size}, k_usage, 1,
                                          k_flags, k_view_formats);
    if (!base) return std::unexpected(base.error());
    using cloud_noise::k_detail_mips;
    auto detail = allocator.create_image_3d(cloud_noise_format,
                                            {k_detail_size, k_detail_size, k_detail_size},
                                            k_usage, k_detail_mips, k_flags, k_view_formats);
    if (!detail) return std::unexpected(detail.error());
    auto curl = allocator.create_image(cloud_noise_format, {k_curl_size, k_curl_size}, k_usage, 1,
                                       1, k_flags, k_view_formats);
    if (!curl) return std::unexpected(curl.error());
    auto weather = allocator.create_image(cloud_noise_format, {k_weather_size, k_weather_size},
                                          k_usage, 1, 1, k_flags, k_view_formats);
    if (!weather) return std::unexpected(weather.error());
    out.base_ = std::move(*base);
    out.detail_ = std::move(*detail);
    out.curl_ = std::move(*curl);
    out.weather_ = std::move(*weather);

    const VkDevice dev = device.handle();
    auto bv = rhi::create_image_view(dev, out.base_.handle(), cloud_noise_format,
                                     VK_IMAGE_ASPECT_COLOR_BIT, 1, VK_IMAGE_VIEW_TYPE_3D, 0, 0, 1,
                                     {}, k_sampled_only);
    if (!bv) return std::unexpected(bv.error());
    auto dv = rhi::create_image_view(dev, out.detail_.handle(), cloud_noise_format,
                                     VK_IMAGE_ASPECT_COLOR_BIT, k_detail_mips,
                                     VK_IMAGE_VIEW_TYPE_3D, 0, 0, 1, {}, k_sampled_only);
    if (!dv) return std::unexpected(dv.error());
    // One single-level integer view per detail mip: the bake writes level 0,
    // each downsample reads level i and writes level i + 1.
    std::array<rhi::ImageView, k_detail_mips> level_views;
    for (std::uint32_t i = 0; i < k_detail_mips; ++i) {
        auto v = rhi::create_image_view(dev, out.detail_.handle(), k_store_format,
                                        VK_IMAGE_ASPECT_COLOR_BIT, 1, VK_IMAGE_VIEW_TYPE_3D, i);
        if (!v) return std::unexpected(v.error());
        level_views[i] = std::move(*v);
    }
    auto cv = rhi::create_image_view(dev, out.curl_.handle(), cloud_noise_format,
                                     VK_IMAGE_ASPECT_COLOR_BIT, 1, VK_IMAGE_VIEW_TYPE_2D, 0, 0, 1,
                                     {}, k_sampled_only);
    if (!cv) return std::unexpected(cv.error());
    auto wv = rhi::create_image_view(dev, out.weather_.handle(), cloud_noise_format,
                                     VK_IMAGE_ASPECT_COLOR_BIT, 1, VK_IMAGE_VIEW_TYPE_2D, 0, 0, 1,
                                     {}, k_sampled_only);
    if (!wv) return std::unexpected(wv.error());
    // The bakes' integer views (k_store_format; the detail's is level_views[0]),
    // alive until the blocking bake below has run.
    auto base_store = rhi::create_image_view(dev, out.base_.handle(), k_store_format,
                                             VK_IMAGE_ASPECT_COLOR_BIT, 1, VK_IMAGE_VIEW_TYPE_3D);
    if (!base_store) return std::unexpected(base_store.error());
    auto curl_store = rhi::create_image_view(dev, out.curl_.handle(), k_store_format);
    if (!curl_store) return std::unexpected(curl_store.error());
    auto weather_store = rhi::create_image_view(dev, out.weather_.handle(), k_store_format);
    if (!weather_store) return std::unexpected(weather_store.error());
    out.base_view_ = std::move(*bv);
    out.detail_view_ = std::move(*dv);
    out.curl_view_ = std::move(*cv);
    out.weather_view_ = std::move(*wv);
    // maxLod must reach the detail's last level: a sampler left at one mip
    // clamps every footprint to level 0 or 1 (the others have a single level,
    // so their views clamp them anyway).
    auto sampler = rhi::create_sampler(dev, rhi::SamplerAddress::repeat, k_detail_mips);
    if (!sampler) return std::unexpected(sampler.error());
    out.sampler_ = std::move(*sampler);

    // One descriptor buffer per dispatch: all four are recorded into one
    // command buffer, so none may be rewritten while it is pending.
    struct Job {
        const detail::ComputeKernel* kernel;
        VkImage                      image;
        VkImageView                  view;
        BakePush                     push;
        std::array<std::uint32_t, 3> groups;
    };
    const std::array<Job, 4> jobs{{
        {&*volume_kernel, out.base_.handle(), base_store->handle(), bake_push(0, k_base_size),
         {detail::groups_of(k_base_size, 4), detail::groups_of(k_base_size, 4),
          detail::groups_of(k_base_size, 4)}},
        {&*volume_kernel, out.detail_.handle(), level_views[0].handle(),
         bake_push(1, k_detail_size),
         {detail::groups_of(k_detail_size, 4), detail::groups_of(k_detail_size, 4),
          detail::groups_of(k_detail_size, 4)}},
        {&*texture_kernel, out.curl_.handle(), curl_store->handle(), bake_push(0, k_curl_size),
         {detail::groups_of(k_curl_size), detail::groups_of(k_curl_size), 1}},
        {&*texture_kernel, out.weather_.handle(), weather_store->handle(),
         bake_push(1, k_weather_size),
         {detail::groups_of(k_weather_size), detail::groups_of(k_weather_size), 1}},
    }};
    std::array<rhi::DescriptorBuffer, 4> sets;
    for (std::size_t i = 0; i < jobs.size(); ++i) {
        auto db = detail::make_descriptor(device, allocator, fns, *jobs[i].kernel);
        if (!db) return std::unexpected(db.error());
        sets[i] = std::move(*db);
        sets[i].write_storage_image(jobs[i].kernel->slots[0], jobs[i].view,
                                    VK_IMAGE_LAYOUT_GENERAL);
    }
    // The detail mip chain: level i (GENERAL, read as a sampled image) to
    // level i + 1, one dispatch per level.
    std::array<rhi::DescriptorBuffer, k_detail_mips - 1> mip_sets;
    for (std::uint32_t i = 0; i + 1 < k_detail_mips; ++i) {
        auto db = detail::make_descriptor(device, allocator, fns, *mip_kernel);
        if (!db) return std::unexpected(db.error());
        mip_sets[i] = std::move(*db);
        mip_sets[i].write_sampled_image(mip_kernel->slots[0], level_views[i].handle(),
                                        VK_IMAGE_LAYOUT_GENERAL);
        mip_sets[i].write_storage_image(mip_kernel->slots[1], level_views[i + 1].handle(),
                                        VK_IMAGE_LAYOUT_GENERAL);
    }
    auto baked = detail::submit_blocking(device, "cloud noise bake", [&](VkCommandBuffer cmd) {
        for (std::size_t i = 0; i < jobs.size(); ++i) {
            const Job& j = jobs[i];
            const bool chain = j.image == out.detail_.handle();
            const std::uint32_t mips = chain ? k_detail_mips : 1U;
            detail::image_barrier(cmd, j.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                                  VK_PIPELINE_STAGE_2_NONE, 0,
                                  VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                                  VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, mips);
            j.kernel->dispatch(cmd, sets[i], &j.push, j.groups[0], j.groups[1], j.groups[2]);
            if (chain) {
                for (std::uint32_t m = 0; m + 1 < k_detail_mips; ++m) {
                    // Level m's writes before this dispatch reads them.
                    detail::image_barrier(cmd, j.image, VK_IMAGE_LAYOUT_GENERAL,
                                          VK_IMAGE_LAYOUT_GENERAL,
                                          VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                                          VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                                          VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                                          VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, 1, 1, m);
                    const std::uint32_t size = k_detail_size >> (m + 1);
                    const MipPush push{size, 0, 0, 0};
                    const std::uint32_t g = detail::groups_of(size, 4);
                    mip_kernel->dispatch(cmd, mip_sets[m], &push, g, g, g);
                }
            }
            detail::image_barrier(cmd, j.image, VK_IMAGE_LAYOUT_GENERAL,
                                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                  VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                                  VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT |
                                      VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                                  VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                                  VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, mips);
        }
    });
    if (!baked) return std::unexpected(baked.error());
    return out;
}

} // namespace engine::renderer
