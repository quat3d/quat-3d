// The ImGui overlay pass (editor builds): a borderless solid-red window
// covering the upper-left quadrant is rasterised over a cleared target, and
// pixels outside it are left untouched; a draw list past 65535 vertices is
// split with VtxOffset and drawn in place (#10); the font atlas follows ImGui
// 1.92's texture requests (E8.4c): glyphs baked on demand, other font sizes
// and a recreated pass need no atlas rebuild by the caller. The tests drive a
// private ImGui context so they never disturb the editor's.

#ifdef ENGINE_EDITOR

#include <algorithm>
#include <expected>
#include <functional>
#include <memory>
#include <utility>

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <imgui.h>
#include <imgui_internal.h> // RegisterUserTexture: application-owned textures
#include <vulkan/vulkan.h>

#include "engine/renderer/imgui_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
using engine::core::Error;
using quat::test::HostImage;

constexpr VkExtent2D k_extent{64, 64};
constexpr VkFormat   k_format = VK_FORMAT_R8G8B8A8_UNORM;

// Creates a private ImGui context for its lifetime, restoring the previous one.
class ScopedImGuiContext {
public:
    ScopedImGuiContext() : previous_(ImGui::GetCurrentContext()), ctx_(ImGui::CreateContext()) {
        ImGui::SetCurrentContext(ctx_);
    }
    ~ScopedImGuiContext() {
        ImGui::DestroyContext(ctx_);
        ImGui::SetCurrentContext(previous_);
    }
    ScopedImGuiContext(const ScopedImGuiContext&) = delete;
    ScopedImGuiContext& operator=(const ScopedImGuiContext&) = delete;

private:
    ImGuiContext* previous_;
    ImGuiContext* ctx_;
};

std::expected<HostImage, Error> render_red_window(quat::test::GpuContext& g) {
    const ScopedImGuiContext scoped;
    auto pass = r::ImGuiPass::create(g.device, g.allocator, g.cache, g.shader_dir, k_format);
    if (!pass) return std::unexpected(pass.error());

    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(static_cast<float>(k_extent.width), static_cast<float>(k_extent.height));
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(32, 32));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(1.0F, 0.0F, 0.0F, 1.0F));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0F);
    ImGui::Begin("imgui_pass_test", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings);
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    ImGui::Render();

    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const rhi::ResourceHandle target = graph.create_transient_image(
        "ui_target", k_format, k_extent,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    // The UI pass loads (LOAD_OP_LOAD), so clear the transient underneath it.
    (void)graph.add_pass("clear", rhi::PassType::graphics)
        .writes(target, rhi::ResourceUsage::color_attachment)
        .execute([target](rhi::PassContext& ctx) {
            VkRenderingAttachmentInfo color{};
            color.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
            color.imageView = ctx.resolve(target).view;
            color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            color.clearValue.color = {{0.0F, 0.0F, 0.0F, 0.0F}};
            VkRenderingInfo rendering{};
            rendering.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
            rendering.renderArea = {{0, 0}, k_extent};
            rendering.layerCount = 1;
            rendering.colorAttachmentCount = 1;
            rendering.pColorAttachments = &color;
            vkCmdBeginRendering(ctx.cmd(), &rendering);
            vkCmdEndRendering(ctx.cmd());
        });
    if (auto added = pass->add_to_graph(graph, target, k_extent, ImGui::GetDrawData()); !added) {
        return std::unexpected(added.error());
    }
    return quat::test::render_to_host(g, graph, target, k_extent, 4);
}

const std::expected<HostImage, Error>& ui_frame(quat::test::GpuContext& g) {
    static const std::expected<HostImage, Error> image = render_red_window(g);
    return image;
}

// One draw list past the 16-bit index range (#10): red lines over the top
// half, then — only after the 65536th vertex — green lines over the bottom
// half. The green lines' indices are relative to a non-zero VtxOffset, so a
// pass ignoring it would draw them over the red vertices instead.
constexpr int k_red_lines = 18'000;  // >= 4 vertices each: past 65535 alone
constexpr int k_green_lines = 2'000;

struct BigListFrame {
    HostImage image;
    int       max_list_vertices = 0;
    int       commands_with_vtx_offset = 0;
    bool      indices_in_range = true; // every index + VtxOffset < list size
};

std::expected<BigListFrame, Error> render_big_draw_list(quat::test::GpuContext& g) {
    const ScopedImGuiContext scoped;
    auto pass = r::ImGuiPass::create(g.device, g.allocator, g.cache, g.shader_dir, k_format);
    if (!pass) return std::unexpected(pass.error());

    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(static_cast<float>(k_extent.width), static_cast<float>(k_extent.height));
    ImGui::NewFrame();
    ImDrawList* list = ImGui::GetForegroundDrawList();
    const float width = static_cast<float>(k_extent.width);
    for (int i = 0; i < k_red_lines; ++i) {
        const float y = 4.0F + static_cast<float>(i % 24); // rows 4..27
        list->AddLine(ImVec2(0.0F, y), ImVec2(width, y), IM_COL32(255, 0, 0, 255), 1.0F);
    }
    for (int i = 0; i < k_green_lines; ++i) {
        const float y = 36.0F + static_cast<float>(i % 24); // rows 36..59
        list->AddLine(ImVec2(0.0F, y), ImVec2(width, y), IM_COL32(0, 255, 0, 255), 1.0F);
    }
    ImGui::Render();

    BigListFrame out;
    const ImDrawData* draw_data = ImGui::GetDrawData();
    for (int li = 0; li < draw_data->CmdListsCount; ++li) {
        const ImDrawList* dl = draw_data->CmdLists[li];
        out.max_list_vertices = std::max(out.max_list_vertices, dl->VtxBuffer.Size);
        for (const ImDrawCmd& cmd : dl->CmdBuffer) {
            if (cmd.VtxOffset != 0) ++out.commands_with_vtx_offset;
            for (unsigned int k = 0; k < cmd.ElemCount; ++k) {
                const unsigned int index = dl->IdxBuffer[static_cast<int>(cmd.IdxOffset + k)];
                if (cmd.VtxOffset + index >= static_cast<unsigned int>(dl->VtxBuffer.Size)) {
                    out.indices_in_range = false;
                }
            }
        }
    }

    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const rhi::ResourceHandle target = graph.create_transient_image(
        "ui_target", k_format, k_extent,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    if (auto added = pass->add_to_graph(graph, target, k_extent, draw_data, {}, /*clear=*/true);
        !added) {
        return std::unexpected(added.error());
    }
    auto image = quat::test::render_to_host(g, graph, target, k_extent, 4);
    if (!image) return std::unexpected(image.error());
    out.image = std::move(*image);
    return out;
}

const std::expected<BigListFrame, Error>& big_list_frame(quat::test::GpuContext& g) {
    static const std::expected<BigListFrame, Error> frame = render_big_draw_list(g);
    return frame;
}


// ---- Dynamic textures (E8.4c) -------------------------------------------------

// A private ImGui context with a pass created on it; the pass goes before the
// context (member order), as the editor tears them down.
struct Rig {
    ScopedImGuiContext scoped;
    r::ImGuiPass       pass;
};

std::expected<std::unique_ptr<Rig>, Error> make_rig(quat::test::GpuContext& g) {
    auto rig = std::make_unique<Rig>();
    auto pass = r::ImGuiPass::create(g.device, g.allocator, g.cache, g.shader_dir, k_format);
    if (!pass) return std::unexpected(pass.error());
    rig->pass = std::move(*pass);
    return rig;
}

// One frame of `ui` (ImGui calls between NewFrame and Render) over a cleared
// target, read back.
std::expected<HostImage, Error> draw_frame(quat::test::GpuContext& g, Rig& rig,
                                           const std::function<void()>& ui) {
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(static_cast<float>(k_extent.width), static_cast<float>(k_extent.height));
    ImGui::NewFrame();
    ui();
    ImGui::Render();

    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const rhi::ResourceHandle target = graph.create_transient_image(
        "ui_target", k_format, k_extent,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    if (auto added = rig.pass.add_to_graph(graph, target, k_extent, ImGui::GetDrawData(), {},
                                           /*clear=*/true);
        !added) {
        return std::unexpected(added.error());
    }
    return quat::test::render_to_host(g, graph, target, k_extent, 4);
}

// Lit (text) pixels: the clear colour is black and the text white.
int lit_pixels(const HostImage& image) {
    int n = 0;
    for (std::uint32_t y = 0; y < k_extent.height; ++y) {
        for (std::uint32_t x = 0; x < k_extent.width; ++x) {
            if (image.rgba8(static_cast<int>(x), static_cast<int>(y)).r > 64) ++n;
        }
    }
    return n;
}

void text_at(float size, const char* text) {
    ImGui::GetForegroundDrawList()->AddText(nullptr, size, ImVec2(2.0F, 2.0F),
                                            IM_COL32(255, 255, 255, 255), text);
}

} // namespace

TEST(GpuImGuiPass, TheFontAtlasIsUploadedWhenImGuiAsksForIt) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    EXPECT_NE(ImGui::GetIO().BackendFlags & ImGuiBackendFlags_RendererHasTextures, 0)
        << "the pass advertises that it follows texture requests";
    EXPECT_EQ((*rig)->pass.textures()->texture_count(), 0U) << "nothing is built before a frame";
    auto frame = draw_frame(*g, **rig, [] { text_at(13.0F, "Hello"); });
    ASSERT_OK(frame);
    EXPECT_EQ((*rig)->pass.textures()->texture_count(), 1U) << "the atlas page";
    EXPECT_GT(lit_pixels(*frame), 10) << "the text is drawn from the uploaded atlas";
}

TEST(GpuImGuiPass, GlyphsBakedLaterReachTheAtlasWithoutARebuild) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    ASSERT_OK(draw_frame(*g, **rig, [] { text_at(13.0F, "A"); }));
    // Glyphs the atlas has not seen: ImGui bakes them on first use and asks
    // for a partial update of the existing page.
    auto later = draw_frame(*g, **rig, [] { text_at(13.0F, "Zq%#&@"); });
    ASSERT_OK(later);
    EXPECT_EQ((*rig)->pass.textures()->texture_count(), 1U) << "the same page, updated";
    EXPECT_GT(lit_pixels(*later), 40) << "six new glyphs are visible";
}

TEST(GpuImGuiPass, AnotherFontSizeNeedsNoRebuild) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto small = draw_frame(*g, **rig, [] { text_at(13.0F, "Size"); });
    ASSERT_OK(small);
    auto large = draw_frame(*g, **rig, [] { text_at(30.0F, "Size"); });
    ASSERT_OK(large);
    EXPECT_GT(lit_pixels(*large), 2 * lit_pixels(*small))
        << "30 px text is rasterised on demand, not scaled from the 13 px bitmap";
}

// An application-owned RGBA texture (what E6's thumbnails will be): created,
// updated in a sub-rectangle only, destroyed once unused for the frames in
// flight, its staging released after them.
TEST(GpuImGuiPass, AnApplicationTextureIsCreatedUpdatedInPlaceAndDestroyed) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    r::ImGuiTextures& cache = *(*rig)->pass.textures();

    constexpr int k_tex = 16; // drawn 2x over a 32 x 32 square at the target's corner
    ImTextureData tex;
    tex.Create(ImTextureFormat_RGBA32, k_tex, k_tex);
    const auto fill = [&](int x0, int y0, int x1, int y1, unsigned char r, unsigned char gr,
                          unsigned char b) {
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                auto* px = static_cast<unsigned char*>(tex.GetPixelsAt(x, y));
                px[0] = r; px[1] = gr; px[2] = b; px[3] = 255;
            }
        }
    };
    fill(0, 0, k_tex, k_tex, 0, 255, 0); // green
    tex.SetStatus(ImTextureStatus_WantCreate);
    ImGui::RegisterUserTexture(&tex);

    const auto draw = [&](bool with_texture) {
        return draw_frame(*g, **rig, [&] {
            text_at(13.0F, "t"); // keeps the pass drawing every frame
            if (with_texture) {
                ImGui::GetForegroundDrawList()->AddImage(tex.GetTexRef(), ImVec2(32, 32),
                                                         ImVec2(64, 64));
            }
        });
    };

    // 1. Created: the whole texture is uploaded.
    auto created = draw(true);
    ASSERT_OK(created);
    EXPECT_EQ(cache.texture_count(), 2U) << "the atlas page and the application texture";
    EXPECT_EQ(tex.Status, ImTextureStatus_OK);
    EXPECT_NE(tex.TexID, ImTextureID_Invalid);
    EXPECT_GT(created->rgba8(48, 48).g, 200);
    EXPECT_LT(created->rgba8(48, 48).r, 50);

    // 2. Updated: only the queued rectangle (texels 0..3 x 0..3, red) is
    // copied. Texels 8..11 are changed in CPU memory too but not queued: they
    // must still read green on the GPU.
    fill(0, 0, 4, 4, 255, 0, 0);
    fill(8, 8, 12, 12, 0, 0, 255);
    tex.UpdateRect = {0, 0, 4, 4};
    tex.SetStatus(ImTextureStatus_WantUpdates);
    auto updated = draw(true);
    ASSERT_OK(updated);
    EXPECT_EQ(tex.Status, ImTextureStatus_OK);
    EXPECT_GT(updated->rgba8(34, 34).r, 200) << "the updated corner is red";
    EXPECT_LT(updated->rgba8(34, 34).g, 50);
    EXPECT_GT(updated->rgba8(48 + 8, 48 + 8).g, 200) << "texel (12, 12) was not in the update";
    EXPECT_LT(updated->rgba8(32 + 20, 32 + 20).b, 50) << "texels outside the rectangle stay as uploaded";
    EXPECT_EQ(cache.texture_count(), 2U) << "updated in place, no new page";

    // 3. Destroyed: held until the texture has been unused for the frames in
    // flight (ImGui counts the frames for its own textures; the application
    // does for its own), then the GPU copy is retired.
    tex.SetStatus(ImTextureStatus_WantDestroy);
    for (int frame = 1; frame < r::ImGuiTextures::unused_frames_before_destroy; ++frame) {
        tex.UnusedFrames = frame;
        ASSERT_OK(draw(false));
        EXPECT_EQ(cache.texture_count(), 2U) << "still in use by a frame in flight (" << frame << ")";
    }
    tex.UnusedFrames = r::ImGuiTextures::unused_frames_before_destroy;
    ASSERT_OK(draw(false));
    EXPECT_EQ(cache.texture_count(), 1U) << "the application texture is gone";
    // ImGui re-arms a destroyed texture that still has pixels as WantCreate;
    // nothing draws it, so it is not created again.
    EXPECT_EQ(tex.Status, ImTextureStatus_WantCreate);
    EXPECT_EQ(tex.TexID, ImTextureID_Invalid);
    EXPECT_GT(cache.retired_count(), 0U) << "its image waits for the frames in flight";

    // 4. The retired image and every staging buffer drain after the frames
    // in flight have been recorded.
    for (int frame = 0; frame < 4; ++frame) ASSERT_OK(draw(false));
    EXPECT_EQ(cache.retired_count(), 0U);

    ImGui::UnregisterUserTexture(&tex);
}

TEST(GpuImGuiPass, AReplacedPassUploadsTheAtlasAgain) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    ASSERT_OK(draw_frame(*g, **rig, [] { text_at(13.0F, "Atlas"); }));
    // A swapchain rebuild replaces the passes (and their texture cache): the
    // atlas ImGui still holds must be uploaded to the new one.
    auto fresh = r::ImGuiPass::create(g->device, g->allocator, g->cache, g->shader_dir, k_format);
    ASSERT_OK(fresh);
    (*rig)->pass = std::move(*fresh);
    EXPECT_EQ((*rig)->pass.textures()->texture_count(), 0U);
    auto frame = draw_frame(*g, **rig, [] { text_at(13.0F, "Atlas"); });
    ASSERT_OK(frame);
    EXPECT_EQ((*rig)->pass.textures()->texture_count(), 1U);
    EXPECT_GT(lit_pixels(*frame), 10);
}

TEST(GpuImGuiPass, FrameSlotsShareOneTextureCache) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto second = r::ImGuiPass::create(g->device, g->allocator, g->cache, g->shader_dir, k_format,
                                       (*rig)->pass.textures());
    ASSERT_OK(second);
    EXPECT_EQ(second->textures(), (*rig)->pass.textures());
    // The atlas is uploaded once, by whichever slot draws first.
    auto frame = draw_frame(*g, **rig, [] { text_at(13.0F, "Shared"); });
    ASSERT_OK(frame);
    EXPECT_EQ(second->textures()->texture_count(), 1U);
}

TEST(GpuImGuiPass, WindowPixelIsTheRedBackground) {
    QUAT_REQUIRE_GPU(g);
    const auto& ui = ui_frame(*g);
    ASSERT_OK(ui);
    const glm::ivec4 inside = ui->rgba8(16, 16);
    EXPECT_GE(inside.r, 128);
    EXPECT_GT(inside.r, inside.b) << "window pixel is not red-dominant";
}

TEST(GpuImGuiPass, PixelsOutsideTheWindowAreUntouched) {
    QUAT_REQUIRE_GPU(g);
    const auto& ui = ui_frame(*g);
    ASSERT_OK(ui);
    EXPECT_EQ(glm::ivec3(ui->rgba8(56, 56)), glm::ivec3(0));
}

TEST(GpuImGuiPass, DrawListPast16BitIndicesSplitsWithVtxOffset) {
    QUAT_REQUIRE_GPU(g);
    const auto& frame = big_list_frame(*g);
    ASSERT_OK(frame);
    EXPECT_GT(frame->max_list_vertices, 65535);
    EXPECT_GT(frame->commands_with_vtx_offset, 0)
        << "ImGui did not split the list: RendererHasVtxOffset is not set";
    EXPECT_TRUE(frame->indices_in_range);
}

TEST(GpuImGuiPass, CommandsPastTheFirst64kVerticesDrawWhereTheyBelong) {
    QUAT_REQUIRE_GPU(g);
    const auto& frame = big_list_frame(*g);
    ASSERT_OK(frame);
    const glm::ivec4 top = frame->image.rgba8(32, 16);
    EXPECT_GE(top.r, 128);
    EXPECT_GT(top.r, top.g) << "top half is not red";
    const glm::ivec4 bottom = frame->image.rgba8(32, 48);
    EXPECT_GE(bottom.g, 128);
    EXPECT_GT(bottom.g, bottom.r) << "lines after the VtxOffset split are missing or misplaced";
}

#endif // ENGINE_EDITOR
