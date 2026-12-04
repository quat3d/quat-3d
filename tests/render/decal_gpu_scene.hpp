#pragma once

// The decal GPU tests' scene (tests/render/decal_*_test.cpp): a flat floor
// at y = 0 drawn by the real MeshPass under a straight-down view, then
// DecalPass (or the app's DecalRuntime) on its GBuffer, read back per target.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <expected>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/packing.hpp>
#include <vulkan/vulkan.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/decal.hpp"
#include "engine/renderer/decal_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace quat::test::decal_scene {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace asset = engine::asset;
using engine::core::Error;
using quat::test::HostImage;

inline constexpr VkExtent2D k_extent{64, 64};
inline constexpr float k_half = 8.0F; // the view spans x, z in [-8, 8]: 0.25 m per pixel
inline constexpr float k_floor_albedo = 0.3F;
inline constexpr float k_floor_roughness = 0.9F;

// Straight down over x, z in [-half, half] (clip.x = x / half, clip.y =
// z / half, depth = 0.5 + y / 100).
[[nodiscard]] inline glm::mat4 top_down() {
    glm::mat4 m(0.0F);
    m[0] = {1.0F / k_half, 0.0F, 0.0F, 0.0F};
    m[1] = {0.0F, 0.0F, 0.01F, 0.0F};
    m[2] = {0.0F, 1.0F / k_half, 0.0F, 0.0F};
    m[3] = {0.0F, 0.0F, 0.5F, 1.0F};
    return m;
}

// World x, z of pixel (x, y)'s centre on the floor.
[[nodiscard]] inline glm::vec2 floor_xz(std::uint32_t x, std::uint32_t y) {
    const glm::vec2 ndc =
        (glm::vec2(static_cast<float>(x), static_cast<float>(y)) + 0.5F) / 64.0F * 2.0F - 1.0F;
    return ndc * k_half;
}

// The pixel whose centre lies nearest world (x, z).
[[nodiscard]] inline glm::uvec2 pixel_at(float x, float z) {
    const glm::vec2 p = (glm::vec2(x, z) / k_half * 0.5F + 0.5F) * 64.0F;
    return {static_cast<std::uint32_t>(p.x), static_cast<std::uint32_t>(p.y)};
}

[[nodiscard]] inline glm::mat4 box(glm::vec3 centre, glm::vec3 size) {
    return glm::scale(glm::translate(glm::mat4(1.0F), centre), size);
}

struct Frame {
    HostImage albedo;
    HostImage material;
    HostImage normal; // RG16F octahedral
    HostImage shading;  // RGBA8 shading-model target: a = model | no-decals bit (R24.3)
    HostImage emissive; // RGBA16F: rgb emitted radiance, a diffuse transmission

    [[nodiscard]] glm::vec4 emission(std::uint32_t x, std::uint32_t y) const {
        std::uint16_t h[4];
        std::memcpy(h, emissive.at(x, y), sizeof(h));
        return {glm::unpackHalf1x16(h[0]), glm::unpackHalf1x16(h[1]), glm::unpackHalf1x16(h[2]),
                glm::unpackHalf1x16(h[3])};
    }

    [[nodiscard]] glm::vec2 oct(std::uint32_t x, std::uint32_t y) const {
        std::uint16_t h[2];
        std::memcpy(h, normal.at(x, y), sizeof(h));
        return {glm::unpackHalf1x16(h[0]), glm::unpackHalf1x16(h[1])};
    }
    [[nodiscard]] glm::vec3 n(std::uint32_t x, std::uint32_t y) const {
        const glm::vec2 e = oct(x, y);
        glm::vec3 v(e.x, e.y, 1.0F - std::abs(e.x) - std::abs(e.y));
        const float t = std::max(-v.z, 0.0F);
        v.x += v.x >= 0.0F ? -t : t;
        v.y += v.y >= 0.0F ? -t : t;
        return glm::normalize(v);
    }
};

class Renderer {
public:
    // A floor at y = 0 covering the view, with shading normal `normal`.
    // `floor_flags` are extra asset::MaterialTextureFlags of the floor's material
    // (e.g. material_no_decals), `floor_emissive` its emitted radiance.
    static std::expected<Renderer, Error> create(quat::test::GpuContext& g,
                                                 glm::vec3 normal = {0.0F, 1.0F, 0.0F},
                                                 std::uint32_t floor_flags = 0,
                                                 glm::vec3 floor_emissive = {0.0F, 0.0F, 0.0F}) {
        Renderer out(g);
        constexpr float h = k_half + 2.0F;
        std::vector<asset::Vertex> verts;
        const glm::vec3 n = glm::normalize(normal);
        for (const glm::vec3 c : {glm::vec3(-h, 0, h), glm::vec3(h, 0, h), glm::vec3(h, 0, -h),
                                  glm::vec3(-h, 0, -h)}) {
            asset::Vertex v{};
            v.position = c;
            v.normal = n;
            v.tangent = {glm::normalize(glm::vec3(1, 0, 0) - n * n.x), 1.0F};
            verts.push_back(v);
        }
        const std::vector<std::uint32_t> idx{0, 1, 2, 0, 2, 3};
        auto mesh = quat::test::upload_mesh(g, verts, idx);
        if (!mesh) return std::unexpected(mesh.error());
        out.mesh_ = std::move(*mesh);
        asset::PbrMaterialParams p;
        p.base_color_factor = {glm::vec3(k_floor_albedo), 1.0F};
        p.metallic_factor = 0.0F;
        p.roughness_factor = k_floor_roughness;
        p.flags |= asset::material_double_sided | floor_flags;
        p.emissive_factor = {floor_emissive, 0.0F};
        auto mat = asset::upload_material(p, asset::MaterialTextures{}, g.allocator, g.transfer);
        if (!mat) return std::unexpected(mat.error());
        out.material_ = std::move(*mat);
        auto mesh_pass = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
        if (!mesh_pass) return std::unexpected(mesh_pass.error());
        out.mesh_pass_ = std::move(*mesh_pass);
        auto decals = r::DecalPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
        if (!decals) return std::unexpected(decals.error());
        out.decal_pass_ = std::move(*decals);
        return out;
    }

    // The GBuffer after the decals (in draw order; none: the floor as drawn).
    std::expected<Frame, Error> render(std::span<const r::DecalGpu> decals,
                                       std::span<const VkImageView> textures = {}) {
        return render_with([&](rhi::RenderGraph& graph,
                               r::GBufferTargets& gbuffer) -> std::expected<void, Error> {
            const r::DecalPassInputs in{.decals = decals,
                                        .textures = textures,
                                        .view_proj = top_down(),
                                        .inv_view_proj = glm::inverse(top_down()),
                                        .camera = {0.0F, 50.0F, 0.0F},
                                        .extent = k_extent};
            const rhi::ResourceHandle normal_before = gbuffer.normal;
            auto declared = decal_pass_.add_to_graph(graph, gbuffer, in);
            if (!declared) return std::unexpected(declared.error());
            if (*declared != !decals.empty()) return std::unexpected(Error{"unexpected declaration"});
            if (!*declared && gbuffer.normal.index != normal_before.index) {
                return std::unexpected(Error{"normal target moved without decals"});
            }
            return {};
        });
    }

    // All three GBuffer targets, one graph each, with `declare(graph,
    // gbuffer)` adding the decals after the floor.
    template <class Declare> std::expected<Frame, Error> render_with(Declare&& declare) {
        Frame f;
        for (const Target target :
             {Target::albedo, Target::material, Target::normal, Target::emissive,
              Target::shading}) {
            auto img = render_target(target, declare);
            if (!img) return std::unexpected(img.error());
            (target == Target::albedo     ? f.albedo
             : target == Target::material ? f.material
             : target == Target::normal   ? f.normal
             : target == Target::shading  ? f.shading
                                          : f.emissive) = std::move(*img);
        }
        return f;
    }

    enum class Target : std::uint8_t { albedo, material, normal, emissive, shading };
    // One GBuffer target from one graph.
    template <class Declare>
    std::expected<HostImage, Error> render_target(Target target, Declare&& declare) {
        rhi::TransientImagePool pool(g_->device, g_->allocator);
        rhi::RenderGraph graph(pool);
        auto gbuffer = floor_gbuffer(graph, top_down());
        if (!gbuffer) return std::unexpected(gbuffer.error());
        if (auto declared = declare(graph, *gbuffer); !declared) {
            return std::unexpected(declared.error());
        }
        const rhi::ResourceHandle handle = target == Target::albedo     ? gbuffer->albedo
                                           : target == Target::material ? gbuffer->material
                                           : target == Target::normal   ? gbuffer->normal
                                           : target == Target::shading  ? gbuffer->clearcoat
                                                                        : gbuffer->emissive;
        return quat::test::render_to_host(*g_, graph, handle, k_extent,
                                          target == Target::emissive ? 8U : 4U);
    }

    // Declares the floor's GBuffer, drawn with `view_proj`, in `graph`.
    std::expected<r::GBufferTargets, Error> floor_gbuffer(rhi::RenderGraph& graph,
                                                          const glm::mat4& view_proj) {
        const std::array<r::DrawItem, 1> items{{{&mesh_, &material_, glm::mat4(1.0F)}}};
        return mesh_pass_.add_to_graph(graph, k_extent, view_proj, items);
    }
    [[nodiscard]] r::DecalPass& decal_pass() { return decal_pass_; }

private:
    explicit Renderer(quat::test::GpuContext& g) : g_(&g) {}
    quat::test::GpuContext* g_;
    asset::MeshAsset     mesh_;
    asset::MaterialAsset material_;
    r::MeshPass          mesh_pass_;
    r::DecalPass         decal_pass_;
};

[[nodiscard]] inline bool same_pixel(const HostImage& a, const HostImage& b, std::uint32_t x,
                              std::uint32_t y) {
    return std::memcmp(a.at(x, y), b.at(x, y), a.bytes_per_pixel) == 0;
}

} // namespace quat::test::decal_scene
