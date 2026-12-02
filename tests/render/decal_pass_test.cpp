// Deferred decals in the GBuffer (R24.1, DecalPass): a decal changes only the
// GBuffer texels inside its box, fades with the surface's angle as the CPU
// reference says, stacks in sort order, writes only its enabled channels,
// moves its normal map onto the surface, reads its texture upright, and a
// culled decal changes nothing. A flat floor is drawn by the real MeshPass
// under a straight-down view; DecalPass then runs on its GBuffer.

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
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/decal.hpp"
#include "engine/renderer/decal_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace asset = engine::asset;
using engine::core::Error;
using quat::test::HostImage;

constexpr VkExtent2D k_extent{64, 64};
constexpr float      k_half = 8.0F; // the view spans x, z in [-8, 8]: 0.25 m per pixel
constexpr float      k_floor_albedo = 0.3F;
constexpr float      k_floor_roughness = 0.9F;

// Straight down over x, z in [-half, half] (clip.x = x / half, clip.y =
// z / half, depth = 0.5 + y / 100).
[[nodiscard]] glm::mat4 top_down() {
    glm::mat4 m(0.0F);
    m[0] = {1.0F / k_half, 0.0F, 0.0F, 0.0F};
    m[1] = {0.0F, 0.0F, 0.01F, 0.0F};
    m[2] = {0.0F, 1.0F / k_half, 0.0F, 0.0F};
    m[3] = {0.0F, 0.0F, 0.5F, 1.0F};
    return m;
}

// World x, z of pixel (x, y)'s centre on the floor.
[[nodiscard]] glm::vec2 floor_xz(std::uint32_t x, std::uint32_t y) {
    const glm::vec2 ndc =
        (glm::vec2(static_cast<float>(x), static_cast<float>(y)) + 0.5F) / 64.0F * 2.0F - 1.0F;
    return ndc * k_half;
}

// The pixel whose centre lies nearest world (x, z).
[[nodiscard]] glm::uvec2 pixel_at(float x, float z) {
    const glm::vec2 p = (glm::vec2(x, z) / k_half * 0.5F + 0.5F) * 64.0F;
    return {static_cast<std::uint32_t>(p.x), static_cast<std::uint32_t>(p.y)};
}

[[nodiscard]] glm::mat4 box(glm::vec3 centre, glm::vec3 size) {
    return glm::scale(glm::translate(glm::mat4(1.0F), centre), size);
}

[[nodiscard]] r::DecalGpu decal(const glm::mat4& world, const r::DecalLook& look) {
    auto d = r::make_decal_gpu(world, look);
    EXPECT_TRUE(d.has_value());
    return d.value_or(r::DecalGpu{});
}

[[nodiscard]] r::DecalLook solid(glm::vec3 color, std::uint32_t channels = r::decal_channel_albedo) {
    r::DecalLook look;
    look.color = {color, 1.0F};
    look.channels = channels;
    return look;
}

[[nodiscard]] glm::vec3 tilted(float degrees) {
    const float a = glm::radians(degrees);
    return {std::sin(a), std::cos(a), 0.0F};
}

struct Frame {
    HostImage albedo;
    HostImage material;
    HostImage normal; // RG16F octahedral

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

// A 1-level RGBA8 texture and its view, `w` x `h` texels (row 0 = top).
struct Texture {
    rhi::GpuImage  image;
    rhi::ImageView view;
};
[[nodiscard]] std::expected<Texture, Error> texture(quat::test::GpuContext& g,
                                                    std::span<const std::uint8_t> rgba,
                                                    std::uint32_t w, std::uint32_t h) {
    auto img = rhi::upload_device_image(g.allocator, g.transfer, rgba.data(), rgba.size(), {w, h},
                                        VK_FORMAT_R8G8B8A8_UNORM);
    if (!img) return std::unexpected(img.error());
    auto view = rhi::create_image_view(g.device.handle(), img->handle(), VK_FORMAT_R8G8B8A8_UNORM);
    if (!view) return std::unexpected(view.error());
    return Texture{std::move(*img), std::move(*view)};
}

class Renderer {
public:
    // A floor at y = 0 covering the view, with shading normal `normal`.
    static std::expected<Renderer, Error> create(quat::test::GpuContext& g,
                                                 glm::vec3 normal = {0.0F, 1.0F, 0.0F}) {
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
        p.flags |= asset::material_double_sided;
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
        Frame f;
        for (int target = 0; target < 3; ++target) {
            rhi::TransientImagePool pool(g_->device, g_->allocator);
            rhi::RenderGraph graph(pool);
            const std::array<r::DrawItem, 1> items{{{&mesh_, &material_, glm::mat4(1.0F)}}};
            auto gbuffer = mesh_pass_.add_to_graph(graph, k_extent, top_down(), items);
            if (!gbuffer) return std::unexpected(gbuffer.error());
            const r::DecalPassInputs in{.decals = decals,
                                        .textures = textures,
                                        .view_proj = top_down(),
                                        .inv_view_proj = glm::inverse(top_down()),
                                        .camera = {0.0F, 50.0F, 0.0F},
                                        .extent = k_extent};
            const rhi::ResourceHandle normal_before = gbuffer->normal;
            auto declared = decal_pass_.add_to_graph(graph, *gbuffer, in);
            if (!declared) return std::unexpected(declared.error());
            if (*declared != !decals.empty()) return std::unexpected(Error{"unexpected declaration"});
            if (!*declared && gbuffer->normal.index != normal_before.index) {
                return std::unexpected(Error{"normal target moved without decals"});
            }
            const rhi::ResourceHandle handle =
                target == 0 ? gbuffer->albedo : target == 1 ? gbuffer->material : gbuffer->normal;
            auto img = quat::test::render_to_host(*g_, graph, handle, k_extent, 4);
            if (!img) return std::unexpected(img.error());
            (target == 0 ? f.albedo : target == 1 ? f.material : f.normal) = std::move(*img);
        }
        return f;
    }

private:
    explicit Renderer(quat::test::GpuContext& g) : g_(&g) {}
    quat::test::GpuContext* g_;
    asset::MeshAsset     mesh_;
    asset::MaterialAsset material_;
    r::MeshPass          mesh_pass_;
    r::DecalPass         decal_pass_;
};

[[nodiscard]] bool same_pixel(const HostImage& a, const HostImage& b, std::uint32_t x,
                              std::uint32_t y) {
    return std::memcmp(a.at(x, y), b.at(x, y), a.bytes_per_pixel) == 0;
}

// Whether pixel (x, y)'s floor point is inside / outside `d`'s box by more
// than a pixel's footprint (the boundary pixels are not classified).
enum class Side : std::uint8_t { inside, outside, edge };
[[nodiscard]] Side side(const r::DecalGpu& d, std::uint32_t x, std::uint32_t y) {
    constexpr float step = 2.0F * k_half / 64.0F;
    int in = 0;
    for (const glm::vec2 o : {glm::vec2(0, 0), glm::vec2(step, 0), glm::vec2(-step, 0),
                              glm::vec2(0, step), glm::vec2(0, -step)}) {
        const glm::vec2 xz = floor_xz(x, y) + o;
        in += r::decal_inside(r::decal_local(d, {xz.x, 0.0F, xz.y})) ? 1 : 0;
    }
    return in == 5 ? Side::inside : in == 0 ? Side::outside : Side::edge;
}

} // namespace

TEST(GpuDecals, ChangeOnlyTheGBufferInsideTheirBox) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    auto base = rnd->render({});
    ASSERT_OK(base);
    // Rotated 30 degrees about Y so its edges cross pixel rows diagonally.
    const glm::mat4 world = glm::rotate(glm::translate(glm::mat4(1.0F), {1.5F, 0.0F, -1.0F}),
                                        glm::radians(30.0F), {0, 1, 0}) *
                            glm::scale(glm::mat4(1.0F), {5.0F, 1.0F, 3.0F});
    r::DecalLook look = solid({1.0F, 0.0F, 0.0F}, r::decal_channel_albedo | r::decal_channel_roughness);
    look.roughness = 0.2F;
    const r::DecalGpu d = decal(world, look);
    auto out = rnd->render(std::span(&d, 1));
    ASSERT_OK(out);
    int inside = 0;
    int outside = 0;
    for (std::uint32_t y = 0; y < 64; ++y) {
        for (std::uint32_t x = 0; x < 64; ++x) {
            // The normal is never touched (no normal channel): bit for bit.
            EXPECT_TRUE(same_pixel(base->normal, out->normal, x, y)) << x << "," << y;
            const Side s = side(d, x, y);
            if (s == Side::outside) {
                ++outside;
                EXPECT_TRUE(same_pixel(base->albedo, out->albedo, x, y)) << x << "," << y;
                EXPECT_TRUE(same_pixel(base->material, out->material, x, y)) << x << "," << y;
            } else if (s == Side::inside) {
                ++inside;
                EXPECT_EQ(out->albedo.rgba8(x, y).r, 255) << x << "," << y;
                EXPECT_EQ(out->albedo.rgba8(x, y).g, 0) << x << "," << y;
                EXPECT_NEAR(out->material.rgba8(x, y).g, 51, 1) << x << "," << y; // 0.2
                EXPECT_EQ(out->material.rgba8(x, y).r, base->material.rgba8(x, y).r);
                EXPECT_EQ(out->material.rgba8(x, y).a, base->material.rgba8(x, y).a);
            }
        }
    }
    EXPECT_GT(inside, 150); // 15 m² at 0.0625 m² per pixel, less the edges
    EXPECT_GT(outside, 3000);
}

TEST(GpuDecals, AngleFadeMatchesTheCpuReference) {
    QUAT_REQUIRE_GPU(g);
    r::DecalLook look = solid({1.0F, 1.0F, 1.0F});
    look.angle_fade_start_deg = 40.0F;
    look.angle_fade_end_deg = 60.0F;
    const r::DecalGpu d = decal(box({0, 0, 0}, {6, 1, 6}), look);
    const glm::uvec2 c = pixel_at(0.1F, 0.1F);
    for (const float tilt : {0.0F, 45.0F, 50.0F, 55.0F, 65.0F}) {
        auto rnd = Renderer::create(*g, tilted(tilt));
        ASSERT_OK(rnd);
        auto base = rnd->render({});
        auto out = rnd->render(std::span(&d, 1));
        ASSERT_OK(base);
        ASSERT_OK(out);
        // The fade is judged on the GBuffer normal as stored (octahedral RG16F).
        const float fade = r::decal_angle_fade(d, out->n(c.x, c.y));
        const int floor_byte = base->albedo.rgba8(c.x, c.y).r;
        const float want = (static_cast<float>(floor_byte) / 255.0F) * (1.0F - fade) + fade;
        EXPECT_NEAR(static_cast<float>(out->albedo.rgba8(c.x, c.y).r) / 255.0F, want, 1.5F / 255.0F)
            << "tilt " << tilt << " fade " << fade;
        if (tilt == 0.0F) EXPECT_EQ(out->albedo.rgba8(c.x, c.y).r, 255);
        if (tilt == 65.0F) EXPECT_EQ(out->albedo.rgba8(c.x, c.y).r, floor_byte);
    }
}

TEST(GpuDecals, StackInSortOrder) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    const r::DecalGpu red = decal(box({-1, 0, 0}, {4, 1, 4}), solid({1, 0, 0}));
    const r::DecalGpu blue = decal(box({1, 0, 0}, {4, 1, 4}), solid({0, 0, 1}));
    const glm::uvec2 overlap = pixel_at(0.1F, 0.1F);
    const glm::uvec2 red_only = pixel_at(-2.5F, 0.1F);
    for (const bool blue_on_top : {true, false}) {
        const std::array<r::DecalCandidate, 2> c{{{red, blue_on_top ? 0 : 5, 0},
                                                  {blue, 1, 1}}};
        std::vector<r::DecalGpu> list;
        for (const std::uint32_t i : r::select_decals(c, {0.0F, 50.0F, 0.0F})) list.push_back(c[i].gpu);
        auto out = rnd->render(list);
        ASSERT_OK(out);
        const glm::ivec4 o = out->albedo.rgba8(overlap.x, overlap.y);
        EXPECT_EQ(o.r, blue_on_top ? 0 : 255);
        EXPECT_EQ(o.b, blue_on_top ? 255 : 0);
        EXPECT_EQ(out->albedo.rgba8(red_only.x, red_only.y).r, 255);
    }
}

TEST(GpuDecals, WriteOnlyTheirChannels) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    auto base = rnd->render({});
    ASSERT_OK(base);
    const glm::uvec2 c = pixel_at(0.1F, 0.1F);
    r::DecalLook rough = solid({1, 0, 0}, r::decal_channel_roughness);
    rough.roughness = 0.0F;
    r::DecalLook metal = solid({1, 0, 0}, r::decal_channel_metallic);
    metal.metallic = 1.0F;
    const r::DecalGpu dr = decal(box({0, 0, 0}, {4, 1, 4}), rough);
    const r::DecalGpu dm = decal(box({0, 0, 0}, {4, 1, 4}), metal);
    auto out_r = rnd->render(std::span(&dr, 1));
    auto out_m = rnd->render(std::span(&dm, 1));
    ASSERT_OK(out_r);
    ASSERT_OK(out_m);
    const glm::ivec4 bm = base->material.rgba8(c.x, c.y);
    EXPECT_TRUE(same_pixel(base->albedo, out_r->albedo, c.x, c.y));
    EXPECT_EQ(out_r->material.rgba8(c.x, c.y), glm::ivec4(bm.r, 0, bm.b, bm.a));
    EXPECT_TRUE(same_pixel(base->albedo, out_m->albedo, c.x, c.y));
    EXPECT_EQ(out_m->material.rgba8(c.x, c.y), glm::ivec4(255, bm.g, bm.b, bm.a));
    EXPECT_TRUE(same_pixel(base->normal, out_m->normal, c.x, c.y));
}

TEST(GpuDecals, NormalMapIsMovedOntoTheSurface) {
    QUAT_REQUIRE_GPU(g);
    // A normal map tilting 30 degrees toward the texture's +u.
    const std::array<std::uint8_t, 4> texel{191, 128, 255, 255};
    auto tex = texture(*g, texel, 1, 1);
    ASSERT_OK(tex);
    const std::array<VkImageView, 1> views{tex->view.handle()};
    r::DecalLook look = solid({1, 1, 1}, r::decal_channel_normal);
    look.normal_slot = 0;
    const glm::uvec2 c = pixel_at(0.1F, 0.1F);
    for (const float surface_tilt : {0.0F, 20.0F}) {
        auto rnd = Renderer::create(*g, tilted(surface_tilt));
        ASSERT_OK(rnd);
        // Rotated 90 degrees about Y: the texture's u runs along -Z.
        const glm::mat4 world = glm::rotate(glm::mat4(1.0F), glm::radians(90.0F), {0, 1, 0}) *
                                glm::scale(glm::mat4(1.0F), {6, 1, 6});
        const r::DecalGpu d = decal(world, look);
        auto base = rnd->render({});
        auto out = rnd->render(std::span(&d, 1), views);
        ASSERT_OK(base);
        ASSERT_OK(out);
        const glm::vec3 surface = base->n(c.x, c.y);
        glm::vec2 xy = glm::vec2(191.0F, 128.0F) / 255.0F * 2.0F - 1.0F;
        const glm::vec3 ts = glm::normalize(glm::vec3(xy, std::sqrt(1.0F - glm::dot(xy, xy))));
        const glm::vec3 want = r::decal_reorient_normal(d, surface, ts);
        const glm::vec3 got = out->n(c.x, c.y);
        EXPECT_GT(glm::dot(got, want), 0.9995F) << "surface tilt " << surface_tilt;
        EXPECT_LT(got.z, -0.4F); // tilted toward the texture's u, world -Z
        // Far outside the box the normal is the floor's, bit for bit.
        EXPECT_EQ(out->oct(2, 2), base->oct(2, 2));
    }
}

TEST(GpuDecals, ReadTheirTextureUpright) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    // 2x2, row 0 on top: red, green / blue, white.
    const std::array<std::uint8_t, 16> rgba{255, 0, 0, 255, 0, 255, 0, 255,
                                            0, 0, 255, 255, 255, 255, 255, 255};
    auto tex = texture(*g, rgba, 2, 2);
    ASSERT_OK(tex);
    const std::array<VkImageView, 3> views{VK_NULL_HANDLE, VK_NULL_HANDLE, tex->view.handle()};
    r::DecalLook look = solid({1, 1, 1});
    look.albedo_slot = 2;
    const r::DecalGpu d = decal(box({0, 0, 0}, {4, 1, 4}), look);
    auto out = rnd->render(std::span(&d, 1), views);
    ASSERT_OK(out);
    const auto px = [&](float x, float z) {
        const glm::uvec2 p = pixel_at(x, z);
        return out->albedo.rgba8(p.x, p.y);
    };
    // The image's top edge lies toward -Z, its left edge toward -X.
    const glm::ivec4 tl = px(-1.0F, -1.0F);
    const glm::ivec4 tr = px(1.0F, -1.0F);
    const glm::ivec4 bl = px(-1.0F, 1.0F);
    const glm::ivec4 br = px(1.0F, 1.0F);
    EXPECT_GT(tl.r, 200);
    EXPECT_LT(tl.g, 60);
    EXPECT_GT(tr.g, 200);
    EXPECT_LT(tr.r, 60);
    EXPECT_GT(bl.b, 200);
    EXPECT_LT(bl.r, 60);
    EXPECT_GT(br.r, 200);
    EXPECT_GT(br.g, 200);
}

TEST(GpuDecals, CulledOrTransparentDecalsChangeNothing) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    auto base = rnd->render({});
    ASSERT_OK(base);
    r::DecalLook faded = solid({1, 0, 0});
    faded.color.a = 0.0F;
    r::DecalLook far = solid({1, 0, 0});
    far.fade_distance = 10.0F; // the camera is 50 m above the floor
    const std::array<r::DecalGpu, 3> decals{decal(box({40, 0, 0}, {4, 1, 4}), solid({1, 0, 0})),
                                            decal(box({0, 0, 0}, {4, 1, 4}), faded),
                                            decal(box({0, 0, 0}, {4, 1, 4}), far)};
    auto out = rnd->render(decals);
    ASSERT_OK(out);
    EXPECT_EQ(out->albedo.bytes, base->albedo.bytes);
    EXPECT_EQ(out->material.bytes, base->material.bytes);
    EXPECT_EQ(out->normal.bytes, base->normal.bytes);
}
