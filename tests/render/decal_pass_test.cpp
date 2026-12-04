// Deferred decals in the GBuffer (R24.1, DecalPass): a decal changes only the
// GBuffer texels inside its box, fades with the surface's angle as the CPU
// reference says, stacks in sort order, writes only its enabled channels,
// moves its normal map onto the surface, reads its texture upright, and a
// culled decal changes nothing. A flat floor is drawn by the real MeshPass
// under a straight-down view (decal_gpu_scene.hpp); DecalPass then runs on
// its GBuffer. The app's DecalRuntime is tested in decal_runtime_test.cpp.

#include <array>
#include <cmath>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/decal.hpp"
#include "engine/renderer/decal_pass.hpp"
#include "render/decal_gpu_scene.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

using namespace quat::test::decal_scene;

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

// GBuffer albedo.a belongs to the surface (shading-model IDs, #455; relief
// codes, #513): a decal rewrites the albedo's rgb only. The floor's albedo is
// cleared to alpha 200/255 before a half-opacity decal, whose own alpha must
// not reach the texel.
TEST(GpuDecals, KeepTheAlbedoAlpha) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    r::DecalLook half = solid({1, 0, 0});
    half.color.a = 0.5F;
    const r::DecalGpu d = decal(box({0, 0, 0}, {6, 1, 6}), half);
    auto img = rnd->render_target(Renderer::Target::albedo, [&](rhi::RenderGraph& graph,
                                                                r::GBufferTargets& gbuffer)
                                                                -> std::expected<void, Error> {
        const rhi::ResourceHandle albedo = gbuffer.albedo;
        (void)graph.add_pass("albedo_alpha", rhi::PassType::graphics)
            .writes(albedo, rhi::ResourceUsage::color_attachment)
            .execute([albedo](rhi::PassContext& ctx) {
                VkRenderingAttachmentInfo a{};
                a.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
                a.imageView = ctx.resolve(albedo).view;
                a.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                a.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
                a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
                a.clearValue.color = {{0.2F, 0.2F, 0.2F, 200.0F / 255.0F}};
                VkRenderingInfo info{};
                info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
                info.renderArea = {{0, 0}, k_extent};
                info.layerCount = 1;
                info.colorAttachmentCount = 1;
                info.pColorAttachments = &a;
                vkCmdBeginRendering(ctx.cmd(), &info);
                vkCmdEndRendering(ctx.cmd());
            });
        const r::DecalPassInputs in{.decals = std::span(&d, 1),
                                    .textures = {},
                                    .view_proj = top_down(),
                                    .inv_view_proj = glm::inverse(top_down()),
                                    .camera = {0.0F, 50.0F, 0.0F},
                                    .extent = k_extent};
        auto declared = rnd->decal_pass().add_to_graph(graph, gbuffer, in);
        if (!declared) return std::unexpected(declared.error());
        return {};
    });
    ASSERT_OK(img);
    const glm::uvec2 c = pixel_at(0.0F, 0.0F);
    const glm::ivec4 inside = img->rgba8(c.x, c.y);
    EXPECT_GT(inside.r, 80) << "the decal blended in";
    EXPECT_EQ(inside.a, 200);
    for (std::uint32_t y = 0; y < 64; ++y) {
        for (std::uint32_t x = 0; x < 64; ++x) {
            ASSERT_EQ(img->rgba8(x, y).a, 200) << x << ", " << y;
        }
    }
}

// The apply pass keeps one bit per decal per tile in 32-bit words, and
// applies the set bits in ascending order. 70 decals share one tile (three
// words), each region of it covered by decals from different words, opaque:
// the one that is last in the list shows, whichever word its bit is in.
TEST(GpuDecals, StackInListOrderAcrossTheTileMaskWords) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    const auto colour_box = [](float x, float z, float size, glm::vec3 colour) {
        return decal(box({x, 0.0F, z}, {size, 1.0F, size}), solid(colour));
    };
    // Fillers across the tile (pixels 0..15 are x, z in [-8, -4)), clear of
    // the three regions below.
    std::vector<r::DecalGpu> decals;
    for (int i = 0; i < 70; ++i) {
        decals.push_back(colour_box(-7.6F + 0.5F * static_cast<float>(i % 8),
                                    -6.0F + 0.4F * static_cast<float>(i / 8), 0.3F,
                                    {0.5F, 0.5F, 0.5F}));
    }
    const glm::vec3 red{1, 0, 0};
    const glm::vec3 green{0, 1, 0};
    const glm::vec3 blue{0, 0, 1};
    // Word 0, 1, 2: bits 5, 40 and 65. The last one in the list wins.
    for (const auto& [index, colour] : {std::pair{5, red}, {40, green}, {65, blue}}) {
        decals[static_cast<std::size_t>(index)] = colour_box(-7.2F, -7.2F, 0.8F, colour);
    }
    // Words 0 and 1: bits 2 and 33.
    for (const auto& [index, colour] : {std::pair{2, red}, {33, green}}) {
        decals[static_cast<std::size_t>(index)] = colour_box(-6.0F, -7.2F, 0.8F, colour);
    }
    // Either side of the first word boundary: bits 31 and 32.
    for (const auto& [index, colour] : {std::pair{31, red}, {32, green}}) {
        decals[static_cast<std::size_t>(index)] = colour_box(-4.8F, -7.2F, 0.8F, colour);
    }
    auto out = rnd->render(decals);
    ASSERT_OK(out);
    const auto px = [&](float x, float z) {
        const glm::uvec2 p = pixel_at(x, z);
        return out->albedo.rgba8(p.x, p.y);
    };
    EXPECT_EQ(glm::ivec3(px(-7.2F, -7.2F)), glm::ivec3(0, 0, 255)) << "bit 65 over 40 over 5";
    EXPECT_EQ(glm::ivec3(px(-6.0F, -7.2F)), glm::ivec3(0, 255, 0)) << "bit 33 over 2";
    EXPECT_EQ(glm::ivec3(px(-4.8F, -7.2F)), glm::ivec3(0, 255, 0)) << "bit 32 over 31";
}

// The apply pass's tiles are rejected by their surfaces' depth range: a box
// that covers pixels in screen space but lies wholly in front of or behind
// the floor there paints nothing.
TEST(GpuDecals, AreaOverlappingOnlyInScreenSpaceChangesNothing) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    auto base = rnd->render({});
    ASSERT_OK(base);
    const std::array<r::DecalGpu, 2> decals{decal(box({0, 6, 0}, {10, 1, 10}), solid({1, 0, 0})),
                                            decal(box({0, -6, 0}, {10, 1, 10}), solid({0, 1, 0}))};
    auto out = rnd->render(decals);
    ASSERT_OK(out);
    EXPECT_EQ(out->albedo.bytes, base->albedo.bytes);
    EXPECT_EQ(out->material.bytes, base->material.bytes);
    EXPECT_EQ(out->normal.bytes, base->normal.bytes);
}

// The pass's descriptor buffers are made once and rewritten every frame
// (#469): frames that swap decals, textures and the decal count in and out
// come out as they did the first time round, not as a stale set left them.
TEST(GpuDecals, FramesRewriteTheirDescriptorsWithNothingLeftOver) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    const std::array<std::uint8_t, 4> red{255, 0, 0, 255};
    const std::array<std::uint8_t, 4> blue{0, 0, 255, 255};
    auto tex_red = texture(*g, red, 1, 1);
    auto tex_blue = texture(*g, blue, 1, 1);
    ASSERT_OK(tex_red);
    ASSERT_OK(tex_blue);
    const std::array<VkImageView, 1> views_red{tex_red->view.handle()};
    const std::array<VkImageView, 1> views_blue{tex_blue->view.handle()};
    r::DecalLook look = solid({1, 1, 1});
    look.albedo_slot = 0;
    const std::array<r::DecalGpu, 2> two{decal(box({-3, 0, 0}, {4, 1, 4}), look),
                                         decal(box({3, 0, 0}, {4, 1, 4}), look)};
    auto base = rnd->render({});
    auto a = rnd->render(two, views_red);
    auto b = rnd->render(std::span(two).first(1), views_blue);
    auto a_again = rnd->render(two, views_red);
    auto none = rnd->render({});
    auto b_again = rnd->render(std::span(two).first(1), views_blue);
    ASSERT_OK(base);
    ASSERT_OK(a);
    ASSERT_OK(b);
    ASSERT_OK(a_again);
    ASSERT_OK(none);
    ASSERT_OK(b_again);
    EXPECT_NE(a->albedo.bytes, base->albedo.bytes);
    EXPECT_NE(a->albedo.bytes, b->albedo.bytes);
    EXPECT_EQ(a->albedo.bytes, a_again->albedo.bytes);
    EXPECT_EQ(b->albedo.bytes, b_again->albedo.bytes);
    EXPECT_EQ(none->albedo.bytes, base->albedo.bytes);
}

