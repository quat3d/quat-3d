// Clustered decals on forward-shaded surfaces (R24.2): a blended and a glass
// table top under a decal box, drawn by the real TransparentPass with the
// decals DecalPass binned into the LightCullPass's clusters.
//
// The textured cases hold the shader to its CPU reference (apply_forward_decal,
// decal_clusters.hpp): the shaded pixel of a surface a decal paints is
// compared with the pixel of a plain surface whose material (and shading
// normal) are what the reference computed. The decal's textures are constant,
// so every pixel inside its box has the same reference surface; a shader that
// drifts from the reference shades a different surface and the pixels differ.
// Each case also shows that the pixel is sensitive to the channel it checks.

#include <array>
#include <cmath>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "decal_gpu_scene.hpp"
#include "engine/asset/material_asset.hpp"
#include "engine/renderer/decal_clusters.hpp"
#include "engine/renderer/light_cull_pass.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/transparent_pass.hpp"
#include "support/expect_ok.hpp"

namespace {

using namespace quat::test::decal_scene;

const glm::vec3 k_eye(0.0F, 6.0F, 6.0F);
constexpr float k_top = 1.0F; // the table top's height

[[nodiscard]] glm::mat4 view() {
    return glm::lookAt(k_eye, glm::vec3(0.0F), glm::vec3(0.0F, 1.0F, 0.0F));
}
[[nodiscard]] glm::mat4 projection() {
    glm::mat4 p = glm::perspective(glm::radians(60.0F), 1.0F, 0.1F, 60.0F);
    p[1][1] *= -1.0F;
    return p;
}

// The pixel world point `p` lands on.
[[nodiscard]] glm::uvec2 pixel_of(glm::vec3 p) {
    const glm::vec4 c = projection() * view() * glm::vec4(p, 1.0F);
    const glm::vec2 uv = (glm::vec2(c) / c.w * 0.5F + 0.5F) * glm::vec2(64.0F);
    return {static_cast<std::uint32_t>(uv.x), static_cast<std::uint32_t>(uv.y)};
}

// A decal projecting straight down onto the table top around (x, z).
[[nodiscard]] r::DecalGpu decal_at(float x, float z, glm::vec3 colour, float size = 2.0F) {
    r::DecalLook look;
    look.color = {colour, 1.0F};
    look.channels = r::decal_channel_albedo;
    look.edge_fade = 0.0F;
    auto d = r::make_decal_gpu(box({x, k_top, z}, {size, 0.6F, size}), look);
    EXPECT_TRUE(d.has_value());
    return d.value_or(r::DecalGpu{});
}

// A 6 m x 6 m quad in the table's plane whose vertex normals are `normal`
// (counter-clockwise from above, and with `both_windings` also clockwise: a
// single-sided material then draws whichever side faces the camera).
[[nodiscard]] std::expected<asset::MeshAsset, Error>
quad(quat::test::GpuContext& g, glm::vec3 normal, bool both_windings = false) {
    std::vector<asset::Vertex> verts;
    for (const glm::vec3 c : {glm::vec3(-3, 0, 3), glm::vec3(3, 0, 3), glm::vec3(3, 0, -3),
                              glm::vec3(-3, 0, -3)}) {
        asset::Vertex v{};
        v.position = c;
        v.normal = normal;
        v.tangent = {1.0F, 0.0F, 0.0F, 1.0F};
        verts.push_back(v);
    }
    std::vector<std::uint32_t> indices{0, 1, 2, 0, 2, 3};
    if (both_windings) indices.insert(indices.end(), {0, 2, 1, 0, 3, 2});
    return quat::test::upload_mesh(g, verts, indices);
}

struct Rig {
    std::optional<Renderer>           scene; // the floor's GBuffer + the DecalPass
    std::optional<r::LightCullPass>   lights;
    std::optional<r::TransparentPass> pass;
    std::optional<asset::MeshAsset>   top;
};

[[nodiscard]] std::expected<Rig, Error> make_rig(quat::test::GpuContext& g) {
    Rig rig;
    auto scene = Renderer::create(g);
    if (!scene) return std::unexpected(scene.error());
    rig.scene.emplace(std::move(*scene));
    auto lights = r::LightCullPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!lights) return std::unexpected(lights.error());
    rig.lights.emplace(std::move(*lights));
    auto pass = r::TransparentPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!pass) return std::unexpected(pass.error());
    rig.pass.emplace(std::move(*pass));
    // A 6 m x 6 m quad facing up (its material is double-sided).
    auto top = quad(g, {0.0F, 1.0F, 0.0F});
    if (!top) return std::unexpected(top.error());
    rig.top.emplace(std::move(*top));
    return rig;
}

// The blended surface the textured cases paint.
constexpr glm::vec3 k_base_albedo{0.1F, 0.2F, 0.9F};
constexpr float     k_base_alpha = 0.4F;
constexpr float     k_base_roughness = 0.5F;

[[nodiscard]] std::expected<asset::MaterialAsset, Error> material(quat::test::GpuContext& g,
                                                                  bool glass,
                                                                  bool double_sided = true) {
    asset::PbrMaterialParams p;
    p.base_color_factor = {k_base_albedo, k_base_alpha};
    p.roughness_factor = k_base_roughness;
    p.metallic_factor = 0.0F;
    p.flags = (glass ? asset::material_transmission : asset::material_blend) |
              (double_sided ? asset::material_double_sided : 0U);
    if (glass) {
        p.base_color_factor = {1.0F, 1.0F, 1.0F, 1.0F};
        p.transmission_factor = 1.0F;
        p.roughness_factor = 0.05F;
        p.ior = 1.5F;
    }
    return asset::upload_material(p, asset::MaterialTextures{}, g.allocator, g.transfer);
}

// The table top drawn over a green background, with `decals` (none: the
// pass gets no clustered decals at all).
struct DrawOptions {
    glm::vec3                    to_light{0.3F, 1.0F, 0.2F};
    std::span<const VkImageView> textures{}; // the decals' texture slots
    const asset::MeshAsset*      mesh = nullptr; // the table top
};

[[nodiscard]] std::expected<HostImage, Error> draw(quat::test::GpuContext& g, Rig& rig,
                                                   const asset::MaterialAsset& mat,
                                                   std::span<const r::DecalGpu> decals,
                                                   const DrawOptions& options = {}) {
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const glm::mat4 vp = projection() * view();
    auto gbuffer = rig.scene->floor_gbuffer(graph, vp);
    if (!gbuffer) return std::unexpected(gbuffer.error());
    const r::DecalPassInputs in{.decals = decals,
                                .textures = options.textures,
                                .view_proj = vp,
                                .inv_view_proj = glm::inverse(vp),
                                .camera = k_eye,
                                .extent = k_extent};
    if (auto d = rig.scene->decal_pass().add_to_graph(graph, *gbuffer, in); !d) {
        return std::unexpected(d.error());
    }
    auto lights = rig.lights->add_to_graph(graph, view(), projection(), {});
    if (!lights) return std::unexpected(lights.error());
    auto clustered = rig.scene->decal_pass().add_cluster_cull(graph, *lights);
    if (!clustered) return std::unexpected(clustered.error());
    if (clustered->valid() == decals.empty()) return std::unexpected(Error{"cluster cull"});

    const rhi::ResourceHandle hdr = graph.create_transient_image(
        "hdr", r::hdr_color_format, k_extent,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
            VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    (void)graph.add_pass("clear", rhi::PassType::transfer)
        .writes(hdr, rhi::ResourceUsage::transfer_dst)
        .execute([=](rhi::PassContext& ctx) {
            const VkClearColorValue green{{0.0F, 1.0F, 0.0F, 1.0F}};
            const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdClearColorImage(ctx.cmd(), ctx.resolve(hdr).image,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &green, 1, &range);
        });
    r::DirectionalLightParams light{};
    light.direction = {options.to_light, 0.0F};
    light.color = {1.0F, 1.0F, 1.0F, 2.0F};
    light.ambient = {0.3F, 0.3F, 0.3F, 0.0F};
    const asset::MeshAsset* mesh = options.mesh != nullptr ? options.mesh : &*rig.top;
    const r::DrawItem item{mesh, &mat, glm::translate(glm::mat4(1.0F), {0.0F, k_top, 0.0F})};
    if (auto ok = rig.pass->add_to_graph(graph, hdr, gbuffer->depth, k_extent, vp, light, k_eye,
                                         {&item, 1}, {}, *lights, 1.0F, {}, {}, *clustered);
        !ok) {
        return std::unexpected(ok.error());
    }
    return quat::test::render_to_host(g, graph, hdr, k_extent, 8);
}

[[nodiscard]] glm::vec3 rgb(const HostImage& img, glm::uvec2 px) {
    return glm::vec3(img.rgba16f(px.x, px.y));
}

// ---- the full forward apply against the CPU reference -------------------------

struct Texture {
    rhi::GpuImage  image;
    rhi::ImageView view;
};

// An RGBA8 texture (levels > 1: with a generated mip chain).
[[nodiscard]] std::expected<Texture, Error> upload_texture(quat::test::GpuContext& g,
                                                           std::span<const std::uint8_t> rgba,
                                                           std::uint32_t size,
                                                           std::uint32_t levels = 1) {
    auto img = rhi::upload_device_image(g.allocator, g.transfer, rgba.data(), rgba.size(),
                                        {size, size}, VK_FORMAT_R8G8B8A8_UNORM,
                                        VK_IMAGE_USAGE_SAMPLED_BIT, levels);
    if (!img) return std::unexpected(img.error());
    auto view = rhi::create_image_view(g.device.handle(), img->handle(),
                                       VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_ASPECT_COLOR_BIT,
                                       levels);
    if (!view) return std::unexpected(view.error());
    return Texture{std::move(*img), std::move(*view)};
}

// The textured decal's three textures, one constant texel each: albedo (with
// an alpha), a normal map tilted toward the texture's +u, and ORM (roughness
// in g, metallic in b).
constexpr std::array<std::uint8_t, 4> k_albedo_texel{200, 160, 100, 180};
constexpr std::array<std::uint8_t, 4> k_normal_texel{200, 128, 255, 255};
constexpr std::array<std::uint8_t, 4> k_orm_texel{255, 64, 150, 255};

[[nodiscard]] glm::vec4 unorm(const std::array<std::uint8_t, 4>& t) {
    return glm::vec4(t[0], t[1], t[2], t[3]) / 255.0F;
}

struct ConstantTextures {
    std::optional<Texture>       albedo, normal, orm;
    std::array<VkImageView, 3>   views{};
};

[[nodiscard]] std::expected<ConstantTextures, Error> constant_textures(quat::test::GpuContext& g) {
    ConstantTextures out;
    const auto one = [&](const std::array<std::uint8_t, 4>& texel, std::optional<Texture>& slot)
        -> std::expected<void, Error> {
        std::array<std::uint8_t, 4> bytes = texel;
        auto t = upload_texture(g, bytes, 1);
        if (!t) return std::unexpected(t.error());
        slot.emplace(std::move(*t));
        return {};
    };
    if (auto ok = one(k_albedo_texel, out.albedo); !ok) return std::unexpected(ok.error());
    if (auto ok = one(k_normal_texel, out.normal); !ok) return std::unexpected(ok.error());
    if (auto ok = one(k_orm_texel, out.orm); !ok) return std::unexpected(ok.error());
    out.views = {out.albedo->view.handle(), out.normal->view.handle(), out.orm->view.handle()};
    return out;
}

// A decal over the table's (-1, 0) with the three constant textures.
[[nodiscard]] r::DecalGpu textured_decal(std::uint32_t channels) {
    r::DecalLook look;
    look.color = {1.0F, 0.6F, 0.3F, 0.8F};
    look.channels = channels;
    look.roughness = 0.8F;
    look.metallic = 1.0F;
    look.normal_strength = 1.0F;
    look.edge_fade = 0.0F;
    look.albedo_slot = 0;
    look.normal_slot = 1;
    look.orm_slot = 2;
    auto d = r::make_decal_gpu(box({-1.0F, k_top, 0.0F}, {2.0F, 0.6F, 2.0F}), look);
    EXPECT_TRUE(d.has_value());
    return d.value_or(r::DecalGpu{});
}

constexpr std::uint32_t k_all_channels = r::decal_channel_albedo | r::decal_channel_normal |
                                         r::decal_channel_roughness | r::decal_channel_metallic;

// What the shader's texture reads return for the constant textures
// (lib/forward_decal_set.slang: the normal's z is rebuilt from xy).
[[nodiscard]] r::ForwardDecalSamples constant_samples(const r::DecalGpu& d) {
    r::ForwardDecalSamples t;
    t.albedo = unorm(k_albedo_texel);
    glm::vec2 nxy = glm::vec2(unorm(k_normal_texel)) * 2.0F - 1.0F;
    nxy *= d.surface.z;
    const float nz = std::sqrt(glm::clamp(1.0F - glm::dot(nxy, nxy), 0.0F, 1.0F));
    t.normal_ts = glm::normalize(glm::vec3(nxy, std::max(nz, 1e-3F)));
    t.orm = unorm(k_orm_texel);
    return t;
}

// The table top's surface after `d`, by the CPU reference, for geometry facing
// `normal`; `opacity` is the decal's before its texture's alpha.
struct Reference {
    r::ForwardDecalSurface surface;
    float                  opacity = 0.0F;
};
[[nodiscard]] Reference cpu_reference(const r::DecalGpu& d, glm::vec3 normal, bool two_sided) {
    Reference ref;
    ref.surface.albedo = k_base_albedo;
    ref.surface.alpha = k_base_alpha;
    ref.surface.roughness = k_base_roughness;
    ref.surface.metallic = 0.0F;
    ref.surface.normal = normal;
    ref.surface.transmission = 0.0F;
    const glm::vec3 at(-1.0F, k_top, 0.0F);
    ref.opacity = r::forward_decal_opacity(d, r::decal_distance_fade(d, k_eye), at, normal,
                                           two_sided);
    r::apply_forward_decal(ref.surface, d, ref.opacity, constant_samples(d), two_sided);
    return ref;
}

// The plain surface `s` describes: a blended material of its colour, alpha,
// roughness and metallic on a quad whose shading normal is `s.normal`.
struct PlainSurface {
    asset::MaterialAsset material;
    asset::MeshAsset     mesh;
};
[[nodiscard]] std::expected<PlainSurface, Error> plain_surface(quat::test::GpuContext& g,
                                                               const r::ForwardDecalSurface& s) {
    asset::PbrMaterialParams p;
    p.base_color_factor = {s.albedo, s.alpha};
    p.roughness_factor = s.roughness;
    p.metallic_factor = s.metallic;
    p.flags = asset::material_blend | asset::material_double_sided;
    auto mat = asset::upload_material(p, asset::MaterialTextures{}, g.allocator, g.transfer);
    if (!mat) return std::unexpected(mat.error());
    auto mesh = quad(g, s.normal);
    if (!mesh) return std::unexpected(mesh.error());
    return PlainSurface{std::move(*mat), std::move(*mesh)};
}

[[nodiscard]] std::expected<HostImage, Error> draw_plain(quat::test::GpuContext& g, Rig& rig,
                                                         const r::ForwardDecalSurface& s,
                                                         DrawOptions options) {
    auto plain = plain_surface(g, s);
    if (!plain) return std::unexpected(plain.error());
    options.mesh = &plain->mesh;
    return draw(g, rig, plain->material, {}, options);
}

// The largest relative difference between the 3x3 patches around `c` (the
// reference's pixel, floored at 0.05, is the scale: a dark pixel is not
// compared on its last bits).
[[nodiscard]] float patch_error(const HostImage& a, const HostImage& b, glm::uvec2 c) {
    float worst = 0.0F;
    for (std::uint32_t dy = 0; dy < 3; ++dy) {
        for (std::uint32_t dx = 0; dx < 3; ++dx) {
            const glm::uvec2 p(c.x + dx - 1U, c.y + dy - 1U);
            const glm::vec3 got = rgb(a, p);
            const glm::vec3 want = rgb(b, p);
            const glm::vec3 rel = glm::abs(got - want) / glm::max(glm::abs(want), glm::vec3(0.05F));
            worst = std::max(worst, std::max(rel.x, std::max(rel.y, rel.z)));
        }
    }
    return worst;
}

constexpr float k_match = 0.02F;     // shader and reference agree to this
constexpr float k_sensitive = 0.05F; // reverting a channel changes the pixel by this much

// The sun at the mirror direction of the view ray to the decal's centre, so
// the specular highlight (roughness, normal) shows in the pixel.
[[nodiscard]] glm::vec3 mirror_light() {
    const glm::vec3 v = k_eye - glm::vec3(-1.0F, k_top, 0.0F);
    return glm::normalize(glm::vec3(-v.x, v.y, -v.z));
}

} // namespace

TEST(GpuTransparentDecals, PaintBlendedSurfacesOnlyInsideTheirBox) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    ASSERT_TRUE(rig->pass->applies_decals()) << "lavapipe and CI GPUs index non-uniformly";
    auto mat = material(*g, false);
    ASSERT_OK(mat);
    auto plain = draw(*g, *rig, *mat, {});
    ASSERT_OK(plain);
    const r::DecalGpu red = decal_at(-1.0F, 0.0F, {1.0F, 0.0F, 0.0F});
    auto painted = draw(*g, *rig, *mat, std::span(&red, 1));
    ASSERT_OK(painted);

    const glm::uvec2 in = pixel_of({-1.0F, k_top, 0.0F});
    const glm::uvec2 out = pixel_of({1.8F, k_top, 0.0F});
    const glm::vec3 before = rgb(*plain, in);
    const glm::vec3 after = rgb(*painted, in);
    // Blue glaze over green before; an opaque red decal: red, and no green
    // shows through any more (the decal covers the surface).
    EXPECT_GT(before.g, before.r);
    EXPECT_GT(after.r, 4.0F * after.g) << "r " << after.r << " g " << after.g;
    EXPECT_LT(after.g, 0.25F * before.g);
    // Off the decal the surface is bit for bit as drawn without decals.
    EXPECT_TRUE(same_pixel(*plain, *painted, out.x, out.y));
}

TEST(GpuTransparentDecals, StackInDrawOrder) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto mat = material(*g, false);
    ASSERT_OK(mat);
    const std::vector<r::DecalGpu> red_then_blue{decal_at(-1.0F, 0.0F, {1.0F, 0.0F, 0.0F}),
                                                 decal_at(-1.0F, 0.0F, {0.0F, 0.0F, 1.0F}, 1.0F)};
    auto img = draw(*g, *rig, *mat, red_then_blue);
    ASSERT_OK(img);
    const glm::vec3 centre = rgb(*img, pixel_of({-1.0F, k_top, 0.0F}));
    const glm::vec3 ring = rgb(*img, pixel_of({-1.0F, k_top, 0.8F}));
    EXPECT_GT(centre.b, 4.0F * centre.r) << "the later decal draws on top";
    EXPECT_GT(ring.r, 4.0F * ring.b) << "outside the smaller blue box the red one shows";
}

TEST(GpuTransparentDecals, CoverGlassSoItStopsTransmitting) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto glass = material(*g, true);
    ASSERT_OK(glass);
    auto clear = draw(*g, *rig, *glass, {});
    ASSERT_OK(clear);
    const r::DecalGpu red = decal_at(-1.0F, 0.0F, {1.0F, 0.0F, 0.0F});
    auto stickered = draw(*g, *rig, *glass, std::span(&red, 1));
    ASSERT_OK(stickered);

    const glm::uvec2 in = pixel_of({-1.0F, k_top, 0.0F});
    const glm::uvec2 out = pixel_of({1.8F, k_top, 0.0F});
    const glm::vec3 before = rgb(*clear, in);
    const glm::vec3 after = rgb(*stickered, in);
    EXPECT_GT(before.g, 0.5F) << "clear glass shows the green behind it";
    EXPECT_LT(after.g, 0.25F * before.g) << "the sticker blocks the transmitted light";
    EXPECT_GT(after.r, 4.0F * after.g);
    EXPECT_TRUE(same_pixel(*clear, *stickered, out.x, out.y));
}

// One pass over several frames: its decal set is one descriptor buffer
// rewritten in place every frame (the pass belongs to one frame-in-flight
// slot). Each frame shows its own decals, none included: nothing is left
// over from the frame before.
TEST(GpuTransparentDecals, OnePassRewritesItsDecalSetEveryFrame) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto mat = material(*g, false);
    ASSERT_OK(mat);
    const glm::uvec2 left = pixel_of({-1.5F, k_top, 0.0F});
    const glm::uvec2 right = pixel_of({1.5F, k_top, 0.0F});

    const r::DecalGpu red = decal_at(-1.5F, 0.0F, {1.0F, 0.0F, 0.0F}, 1.0F);
    auto first = draw(*g, *rig, *mat, std::span(&red, 1));
    ASSERT_OK(first);
    auto plain = draw(*g, *rig, *mat, {});
    ASSERT_OK(plain);
    const r::DecalGpu blue = decal_at(1.5F, 0.0F, {0.0F, 0.0F, 1.0F}, 1.0F);
    auto third = draw(*g, *rig, *mat, std::span(&blue, 1));
    ASSERT_OK(third);

    const glm::vec3 red_px = rgb(*first, left);
    EXPECT_GT(red_px.r, 4.0F * red_px.g) << "frame 1: the red decal";
    EXPECT_TRUE(same_pixel(*first, *plain, right.x, right.y));
    EXPECT_TRUE(same_pixel(*third, *plain, left.x, left.y)) << "frame 3: no red left over";
    const glm::vec3 blue_px = rgb(*third, right);
    const glm::vec3 plain_px = rgb(*plain, right);
    EXPECT_GT(blue_px.b, plain_px.b) << "frame 3: the blue decal";
    EXPECT_LT(blue_px.g, 0.25F * plain_px.g);
}

// Every channel of a textured decal — the albedo's over-blend, roughness,
// metallic and the re-oriented normal — shades the pixel the CPU reference
// says. The decal's textures are constant, so the surface the reference
// computes is the same at every pixel in the box.
TEST(GpuTransparentDecals, TexturedDecalShadesTheSurfaceTheCpuReferenceComputes) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    ASSERT_TRUE(rig->pass->applies_decals());
    auto textures = constant_textures(*g);
    ASSERT_OK(textures);
    auto mat = material(*g, false);
    ASSERT_OK(mat);
    const r::DecalGpu d = textured_decal(k_all_channels);
    const Reference ref = cpu_reference(d, {0.0F, 1.0F, 0.0F}, true);
    ASSERT_GT(ref.opacity, 0.5F);
    // The reference changed every channel (or the comparison below is empty).
    ASSERT_GT(std::abs(ref.surface.roughness - k_base_roughness), 0.1F);
    ASSERT_GT(ref.surface.metallic, 0.1F);
    ASSERT_LT(ref.surface.normal.y, 0.95F);
    ASSERT_GT(ref.surface.alpha, k_base_alpha + 0.2F);

    DrawOptions options;
    options.to_light = mirror_light();
    options.textures = textures->views;
    auto got = draw(*g, *rig, *mat, std::span(&d, 1), options);
    ASSERT_OK(got);
    options.textures = {};
    auto want = draw_plain(*g, *rig, ref.surface, options);
    ASSERT_OK(want);
    const glm::uvec2 c = pixel_of({-1.0F, k_top, 0.0F});
    EXPECT_LT(patch_error(*got, *want, c), k_match) << "the shaded decal differs from its CPU reference";

    // Each channel is visible in the pixel: the surface with that one channel
    // left as the decal found it shades differently.
    const auto without = [&](auto&& revert) {
        r::ForwardDecalSurface s = ref.surface;
        revert(s);
        return draw_plain(*g, *rig, s, options);
    };
    auto no_albedo = without([](r::ForwardDecalSurface& s) {
        s.albedo = k_base_albedo;
        s.alpha = k_base_alpha;
    });
    auto no_metallic = without([](r::ForwardDecalSurface& s) { s.metallic = 0.0F; });
    auto no_normal = without([](r::ForwardDecalSurface& s) { s.normal = {0.0F, 1.0F, 0.0F}; });
    ASSERT_OK(no_albedo);
    ASSERT_OK(no_metallic);
    ASSERT_OK(no_normal);
    EXPECT_GT(patch_error(*got, *no_albedo, c), k_sensitive) << "albedo";
    EXPECT_GT(patch_error(*got, *no_metallic, c), k_sensitive) << "metallic";
    EXPECT_GT(patch_error(*got, *no_normal, c), k_sensitive) << "normal";
}

TEST(GpuTransparentDecals, RoughnessBlendMatchesTheCpuReference) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto textures = constant_textures(*g);
    ASSERT_OK(textures);
    auto mat = material(*g, false);
    ASSERT_OK(mat);
    // Roughness alone, on a flat surface lit at the mirror direction: the
    // highlight's width is the pixel.
    const r::DecalGpu d = textured_decal(r::decal_channel_roughness);
    const Reference ref = cpu_reference(d, {0.0F, 1.0F, 0.0F}, true);
    ASSERT_GT(std::abs(ref.surface.roughness - k_base_roughness), 0.1F);
    ASSERT_EQ(ref.surface.albedo, k_base_albedo) << "no albedo channel: the colour stays";

    DrawOptions options;
    options.to_light = mirror_light();
    options.textures = textures->views;
    auto got = draw(*g, *rig, *mat, std::span(&d, 1), options);
    ASSERT_OK(got);
    options.textures = {};
    auto want = draw_plain(*g, *rig, ref.surface, options);
    ASSERT_OK(want);
    r::ForwardDecalSurface unchanged = ref.surface;
    unchanged.roughness = k_base_roughness;
    auto before = draw_plain(*g, *rig, unchanged, options);
    ASSERT_OK(before);
    const glm::uvec2 c = pixel_of({-1.0F, k_top, 0.0F});
    EXPECT_LT(patch_error(*got, *want, c), k_match);
    EXPECT_GT(patch_error(*got, *before, c), k_sensitive) << "the roughness shows in the pixel";
}

// A surface whose geometry faces away from the projector: a two-sided one (a
// blended draw is always two-sided) takes the decal on the face that looks at
// it, and shades the normal the reference flips back; a single-sided glass
// pane — which the reference leaves alone — shades as without the decal.
TEST(GpuTransparentDecals, BackFacesTakeTheDecalOnlyOnTwoSidedSurfaces) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto textures = constant_textures(*g);
    ASSERT_OK(textures);
    const glm::vec3 down(0.0F, -1.0F, 0.0F);
    const r::DecalGpu d = textured_decal(k_all_channels);
    const Reference two_sided = cpu_reference(d, down, true);
    const Reference one_sided = cpu_reference(d, down, false);
    ASSERT_GT(two_sided.opacity, 0.5F);
    ASSERT_EQ(one_sided.opacity, 0.0F) << "a single-sided surface facing away is not painted";
    ASSERT_LT(two_sided.surface.normal.y, -0.5F) << "the face stays the way it points";

    auto geometry = quad(*g, down);
    ASSERT_OK(geometry);
    auto mat = material(*g, false);
    ASSERT_OK(mat);
    DrawOptions options;
    options.to_light = mirror_light();
    options.mesh = &*geometry;
    const glm::uvec2 c = pixel_of({-1.0F, k_top, 0.0F});
    {
        options.textures = textures->views;
        auto got = draw(*g, *rig, *mat, std::span(&d, 1), options);
        ASSERT_OK(got);
        options.textures = {};
        auto want = draw_plain(*g, *rig, two_sided.surface, options);
        ASSERT_OK(want);
        auto unpainted = draw(*g, *rig, *mat, {}, options);
        ASSERT_OK(unpainted);
        EXPECT_LT(patch_error(*got, *want, c), k_match);
        EXPECT_GT(patch_error(*got, *unpainted, c), k_sensitive) << "the decal paints the back face";
    }
    // Single-sided glass, drawn with both windings so one of them is the
    // front: the decal leaves it exactly as without.
    auto both = quad(*g, down, true);
    ASSERT_OK(both);
    options.mesh = &*both;
    auto one_sided_glass = material(*g, true, false);
    ASSERT_OK(one_sided_glass);
    auto two_sided_glass = material(*g, true, true);
    ASSERT_OK(two_sided_glass);
    options.textures = textures->views;
    auto glass_plain = draw(*g, *rig, *one_sided_glass, {}, options);
    auto glass_decal = draw(*g, *rig, *one_sided_glass, std::span(&d, 1), options);
    auto two_plain = draw(*g, *rig, *two_sided_glass, {}, options);
    auto two_decal = draw(*g, *rig, *two_sided_glass, std::span(&d, 1), options);
    ASSERT_OK(glass_plain);
    ASSERT_OK(glass_decal);
    ASSERT_OK(two_plain);
    ASSERT_OK(two_decal);
    EXPECT_EQ(patch_error(*glass_decal, *glass_plain, c), 0.0F)
        << "single-sided glass facing away is not painted";
    EXPECT_GT(patch_error(*two_decal, *two_plain, c), k_sensitive)
        << "the same pane, double-sided, is";
    EXPECT_GT(patch_error(*glass_plain, *two_plain, c) + 1.0F, 0.0F);
}

// The decal's texture is read upright through the non-uniformly indexed
// table: each quarter of a 2x2 texture lands on its quarter of the box.
TEST(GpuTransparentDecals, TextureQuartersLandWhereTheBoxSaysThey) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    // Row 0 on top: red, green / blue, white — and a stand-in texture in the
    // slot before it, so a wrong slot reads the wrong image.
    const std::vector<std::uint8_t> quarters{255, 0, 0, 255, 0, 255, 0, 255,
                                             0, 0, 255, 255, 255, 255, 255, 255};
    auto tex = [&]() -> std::expected<Texture, Error> {
        auto img = rhi::upload_device_image(g->allocator, g->transfer, quarters.data(),
                                            quarters.size(), {2, 2}, VK_FORMAT_R8G8B8A8_UNORM);
        if (!img) return std::unexpected(img.error());
        auto view = rhi::create_image_view(g->device.handle(), img->handle(),
                                           VK_FORMAT_R8G8B8A8_UNORM);
        if (!view) return std::unexpected(view.error());
        return Texture{std::move(*img), std::move(*view)};
    }();
    ASSERT_OK(tex);
    const std::array<VkImageView, 3> views{VK_NULL_HANDLE, VK_NULL_HANDLE, tex->view.handle()};
    r::DecalLook look;
    look.color = {1.0F, 1.0F, 1.0F, 1.0F};
    look.channels = r::decal_channel_albedo;
    look.edge_fade = 0.0F;
    look.albedo_slot = 2;
    auto d = r::make_decal_gpu(box({-1.0F, k_top, 0.0F}, {2.0F, 0.6F, 2.0F}), look);
    ASSERT_TRUE(d.has_value());
    auto mat = material(*g, false);
    ASSERT_OK(mat);
    DrawOptions options;
    options.textures = views;
    auto img = draw(*g, *rig, *mat, std::span(&*d, 1), options);
    ASSERT_OK(img);
    for (const glm::vec2 xz : {glm::vec2(-1.5F, -0.5F), glm::vec2(-0.5F, -0.5F),
                               glm::vec2(-1.5F, 0.5F), glm::vec2(-0.5F, 0.5F)}) {
        const glm::vec3 point(xz.x, k_top, xz.y);
        const glm::vec2 uv = r::decal_uv(r::decal_local(*d, point));
        const std::size_t texel = (static_cast<std::size_t>(uv.y * 2.0F) * 2U +
                                   static_cast<std::size_t>(uv.x * 2.0F)) * 4U;
        const glm::vec3 want(quarters[texel], quarters[texel + 1], quarters[texel + 2]);
        // An opaque decal: the pixel is the texel's colour lit. A channel
        // the texel lacks stays far below the ones it has.
        const glm::vec3 px = rgb(*img, pixel_of(point));
        const float top = std::max(px.x, std::max(px.y, px.z));
        for (int ch = 0; ch < 3; ++ch) {
            if (want[ch] > 0.5F) {
                EXPECT_GT(px[ch], 0.6F * top) << "(" << xz.x << ", " << xz.y << ") channel " << ch;
            } else {
                EXPECT_LT(px[ch], 0.2F * top) << "(" << xz.x << ", " << xz.y << ") channel " << ch;
            }
        }
    }
}

// The texture's mip comes from the surface's own uv derivatives
// (forward_decal_uv_gradients, SampleGrad): a one-texel checker over a box
// seen from afar averages to grey, as the reference albedo of that grey; with
// no mip chain to fall back on the same texture stays sharp.
TEST(GpuTransparentDecals, DistantTexturesSampleTheirMips) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    constexpr std::uint32_t size = 64;
    std::vector<std::uint8_t> checker(size * size * 4U);
    for (std::uint32_t y = 0; y < size; ++y) {
        for (std::uint32_t x = 0; x < size; ++x) {
            const std::uint8_t v = ((x + y) % 2U) != 0U ? 255 : 0;
            std::uint8_t* px = &checker[(y * size + x) * 4U];
            px[0] = v;
            px[1] = v;
            px[2] = v;
            px[3] = 255;
        }
    }
    auto mipped = upload_texture(*g, checker, size, rhi::full_mip_levels({size, size}));
    ASSERT_OK(mipped);
    auto sharp = upload_texture(*g, checker, size, 1);
    ASSERT_OK(sharp);
    r::DecalLook look;
    look.color = {1.0F, 1.0F, 1.0F, 1.0F};
    look.channels = r::decal_channel_albedo;
    look.edge_fade = 0.0F;
    look.albedo_slot = 0;
    auto d = r::make_decal_gpu(box({-1.0F, k_top, 0.0F}, {2.0F, 0.6F, 2.0F}), look);
    ASSERT_TRUE(d.has_value());
    auto mat = material(*g, false);
    ASSERT_OK(mat);

    r::ForwardDecalSurface grey;
    grey.albedo = glm::vec3(0.5F);
    grey.alpha = 1.0F;
    grey.roughness = k_base_roughness;
    DrawOptions options;
    auto want = draw_plain(*g, *rig, grey, options);
    ASSERT_OK(want);

    const std::array<VkImageView, 1> mip_views{mipped->view.handle()};
    options.textures = mip_views;
    auto with_mips = draw(*g, *rig, *mat, std::span(&*d, 1), options);
    ASSERT_OK(with_mips);
    const std::array<VkImageView, 1> sharp_views{sharp->view.handle()};
    options.textures = sharp_views;
    auto without_mips = draw(*g, *rig, *mat, std::span(&*d, 1), options);
    ASSERT_OK(without_mips);
    const glm::uvec2 c = pixel_of({-1.0F, k_top, 0.0F});
    EXPECT_LT(patch_error(*with_mips, *want, c), 0.05F) << "the checker averages to grey";
    EXPECT_GT(patch_error(*without_mips, *want, c), 0.2F) << "without mips it does not";
}
