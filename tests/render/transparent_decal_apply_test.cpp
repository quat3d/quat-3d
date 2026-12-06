// The forward decal apply against its CPU reference (R24.2,
// apply_forward_decal in decal_clusters.hpp): the shaded pixel of a surface a
// decal paints is compared with the pixel of a plain surface whose material
// (and shading normal) are what the reference computed. The decal's textures
// are constant, so every pixel inside its box has the same reference surface;
// a shader that drifts from the reference shades a different surface and the
// pixels differ. Each case also shows that the pixel is sensitive to the
// channel it checks. The scene is transparent_decal_rig.hpp's.

#include <array>
#include <cmath>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "render/transparent_decal_rig.hpp"
#include "support/expect_ok.hpp"

namespace {

using namespace quat::test::transparent_scene;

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
[[nodiscard]] r::DecalGpu textured_decal(std::uint32_t channels,
                                         glm::vec3 emissive = {0.0F, 0.0F, 0.0F}) {
    r::DecalLook look;
    look.emissive = emissive;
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
    p.emissive_factor = {s.emission, 0.0F}; // R24.3: what the decals' emission stands for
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
    EXPECT_LT(patch_error(*glass_plain, *two_plain, c), k_match)
        << "the single-sided pane is drawn, shading as the double-sided one";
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

// The footprint the shader hands SampleGrad is the surface's own: a texture
// whose mip level k is the flat grey (16 + 32 k) / 255 shows, as the pixel's
// grey, the level the sampler chose. The CPU reference of the footprint
// (forward_decal_uv_gradients on the rasterised surface's world-position
// derivatives) brackets that level: from the footprint's short side (what an
// anisotropic sampler reads with enough taps) to its long side (what an
// isotropic one reads). A gradient twice too large leaves the bracket on any
// sampler (mutation-tested: level +1), as does one four times too small; one
// half too small stays inside it, because an anisotropic sampler legitimately
// reads a level lower than the short side. lavapipe reads the long side.
TEST(GpuTransparentDecals, TextureLevelFollowsTheSurfacesFootprint) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    constexpr std::uint32_t size = 64;
    constexpr std::uint32_t levels = 7; // 64 ... 1
    std::vector<std::uint8_t> texels;
    std::vector<rhi::ImageLevelRegion> regions;
    for (std::uint32_t k = 0; k < levels; ++k) {
        const std::uint32_t w = size >> k;
        regions.push_back({texels.size(), static_cast<VkDeviceSize>(w) * w * 4U, w, w});
        const auto grey = static_cast<std::uint8_t>(16U + 32U * k);
        for (std::uint32_t i = 0; i < w * w; ++i) texels.insert(texels.end(), {grey, grey, grey, 255});
    }
    auto img = rhi::upload_device_image_levels(g->allocator, g->transfer, texels.data(),
                                               texels.size(), {size, size},
                                               VK_FORMAT_R8G8B8A8_UNORM, regions);
    ASSERT_OK(img);
    auto level_view = rhi::create_image_view(g->device.handle(), img->handle(), VK_FORMAT_R8G8B8A8_UNORM,
                                       VK_IMAGE_ASPECT_COLOR_BIT, levels);
    ASSERT_OK(level_view);
    const std::array<VkImageView, 1> views{level_view->handle()};
    r::DecalLook look;
    look.color = {1.0F, 1.0F, 1.0F, 1.0F};
    look.channels = r::decal_channel_albedo;
    look.edge_fade = 0.0F;
    look.albedo_slot = 0;
    auto d = r::make_decal_gpu(box({-1.0F, k_top, 0.0F}, {2.0F, 0.6F, 2.0F}), look);
    ASSERT_TRUE(d.has_value());
    auto mat = material(*g, false);
    ASSERT_OK(mat);
    DrawOptions options;
    options.textures = views;
    auto shaded = draw(*g, *rig, *mat, std::span(&*d, 1), options);
    ASSERT_OK(shaded);

    // The shading is affine in the albedo: two plain greys give its scale.
    const glm::uvec2 c = pixel_of({-1.0F, k_top, 0.0F});
    const auto lit = [&](float grey) -> std::expected<float, Error> {
        r::ForwardDecalSurface s;
        s.albedo = glm::vec3(grey);
        s.alpha = 1.0F;
        s.roughness = k_base_roughness;
        auto img = draw_plain(*g, *rig, s, DrawOptions{});
        if (!img) return std::unexpected(img.error());
        return rgb(*img, c).g;
    };
    auto lo = lit(0.1F);
    auto hi = lit(0.9F);
    ASSERT_OK(lo);
    ASSERT_OK(hi);
    ASSERT_GT(*hi - *lo, 0.05F);
    const float grey = 0.1F + 0.8F * (rgb(*shaded, c).g - *lo) / (*hi - *lo);
    const float lod = (grey * 255.0F - 16.0F) / 32.0F;

    // The footprint of pixel c on the table top: the world points the
    // neighbouring pixel centres see, from the camera's rays through them.
    const glm::mat4 inverse_vp = glm::inverse(projection() * view());
    const auto world_at = [&](glm::vec2 pixel) {
        const glm::vec2 ndc = pixel / 64.0F * 2.0F - 1.0F;
        glm::vec4 near_p = inverse_vp * glm::vec4(ndc, 0.0F, 1.0F);
        glm::vec4 far_p = inverse_vp * glm::vec4(ndc, 1.0F, 1.0F);
        const glm::vec3 a = glm::vec3(near_p) / near_p.w;
        const glm::vec3 b = glm::vec3(far_p) / far_p.w;
        return a + (b - a) * ((k_top - a.y) / (b.y - a.y));
    };
    const glm::vec2 centre = glm::vec2(c) + 0.5F;
    const glm::vec3 p0 = world_at(centre);
    const r::DecalUvGradients grads = r::forward_decal_uv_gradients(
        *d, world_at(centre + glm::vec2(1, 0)) - p0, world_at(centre + glm::vec2(0, 1)) - p0);
    const float lx = glm::length(grads.ddx) * static_cast<float>(size);
    const float ly = glm::length(grads.ddy) * static_cast<float>(size);
    const float major = std::log2(std::max(lx, ly));
    const float minor = std::log2(std::min(lx, ly));
    ASSERT_GT(major, 1.0F) << "the box is seen from far enough to need mips";
    SCOPED_TRACE("level " + std::to_string(lod) + ", footprint log2 sides " +
                 std::to_string(minor) + " .. " + std::to_string(major));
    EXPECT_GE(lod, minor - 0.5F) << "a footprint too small samples a sharper level";
    EXPECT_LE(lod, major + 0.5F) << "a footprint too large samples a blurrier one";
}

// ---- R24.3: emissive decals and the receiver flag ------------------------------

// The emissive channel adds light to a blended surface exactly as the same
// radiance in the material's own emissive factor does (the reference's
// `emission`, then a plain surface that emits it), and shows in the pixel.
TEST(GpuTransparentDecals, EmissiveDecalAddsLightAsTheMaterialsEmissionDoes) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto textures = constant_textures(*g);
    ASSERT_OK(textures);
    auto mat = material(*g, false);
    ASSERT_OK(mat);
    const r::DecalGpu d = textured_decal(r::decal_channel_emissive, {3.0F, 1.5F, 0.5F});
    const Reference ref = cpu_reference(d, {0.0F, 1.0F, 0.0F}, true);
    ASSERT_GT(ref.surface.emission.x, 0.5F) << "the reference emits";
    ASSERT_EQ(ref.surface.albedo, k_base_albedo) << "no albedo channel: the colour stays";

    DrawOptions options;
    options.to_light = mirror_light();
    options.textures = textures->views;
    auto got = draw(*g, *rig, *mat, std::span(&d, 1), options);
    ASSERT_OK(got);
    options.textures = {};
    auto want = draw_plain(*g, *rig, ref.surface, options);
    ASSERT_OK(want);
    r::ForwardDecalSurface dark = ref.surface;
    dark.emission = glm::vec3(0.0F);
    auto unlit = draw_plain(*g, *rig, dark, options);
    ASSERT_OK(unlit);
    const glm::uvec2 c = pixel_of({-1.0F, k_top, 0.0F});
    EXPECT_LT(patch_error(*got, *want, c), k_match);
    EXPECT_GT(patch_error(*got, *unlit, c), k_sensitive) << "the glow shows in the pixel";
}

// Glass: the decal's light is the glass's own (it takes the media with the
// reflection, like the material's emission) and is not part of the
// transmitted scene colour, so it appears once: the same radiance as the
// pane's emissive factor matches; twice the radiance does not.
TEST(GpuTransparentDecals, EmissiveDecalOnGlassIsNotCountedTwiceWithTheTransmission) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto textures = constant_textures(*g);
    ASSERT_OK(textures);
    const r::DecalGpu d = textured_decal(r::decal_channel_emissive, {3.0F, 1.5F, 0.5F});
    const Reference ref = cpu_reference(d, {0.0F, 1.0F, 0.0F}, true);
    auto plain_glass = material(*g, true);
    auto emitting = material(*g, true, true, 0, ref.surface.emission);
    auto doubled = material(*g, true, true, 0, ref.surface.emission * 2.0F);
    ASSERT_OK(plain_glass);
    ASSERT_OK(emitting);
    ASSERT_OK(doubled);
    DrawOptions options;
    options.to_light = mirror_light();
    options.textures = textures->views;
    auto got = draw(*g, *rig, *plain_glass, std::span(&d, 1), options);
    auto once = draw(*g, *rig, *emitting, {}, options);
    auto twice = draw(*g, *rig, *doubled, {}, options);
    auto none = draw(*g, *rig, *plain_glass, {}, options);
    ASSERT_OK(got);
    ASSERT_OK(once);
    ASSERT_OK(twice);
    ASSERT_OK(none);
    const glm::uvec2 c = pixel_of({-1.0F, k_top, 0.0F});
    EXPECT_LT(patch_error(*got, *once, c), k_match);
    EXPECT_GT(patch_error(*got, *twice, c), k_sensitive) << "counted once, not twice";
    EXPECT_GT(patch_error(*got, *none, c), k_sensitive) << "the glass glows";
}

// A material flagged no_decals takes none: blended or glass, painting or
// glowing, it draws as without the decal; the same material without the flag
// is changed.
TEST(GpuTransparentDecals, NoDecalsMaterialsAreLeftAlone) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto textures = constant_textures(*g);
    ASSERT_OK(textures);
    const r::DecalGpu d = textured_decal(k_all_channels | r::decal_channel_emissive,
                                         {3.0F, 1.5F, 0.5F});
    DrawOptions options;
    options.to_light = mirror_light();
    options.textures = textures->views;
    const glm::uvec2 c = pixel_of({-1.0F, k_top, 0.0F});
    for (const bool glass : {false, true}) {
        SCOPED_TRACE(glass ? "glass" : "blended");
        auto skipping = material(*g, glass, true, asset::material_no_decals);
        auto receiving = material(*g, glass);
        ASSERT_OK(skipping);
        ASSERT_OK(receiving);
        auto skipped = draw(*g, *rig, *skipping, std::span(&d, 1), options);
        auto skipped_plain = draw(*g, *rig, *skipping, {}, options);
        auto painted = draw(*g, *rig, *receiving, std::span(&d, 1), options);
        auto painted_plain = draw(*g, *rig, *receiving, {}, options);
        ASSERT_OK(skipped);
        ASSERT_OK(skipped_plain);
        ASSERT_OK(painted);
        ASSERT_OK(painted_plain);
        EXPECT_EQ(patch_error(*skipped, *skipped_plain, c), 0.0F);
        EXPECT_GT(patch_error(*painted, *painted_plain, c), k_sensitive);
    }
}
