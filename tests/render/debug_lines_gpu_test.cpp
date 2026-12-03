// The debug-line pass (issue #277) on a real device: a world-space segment
// lands on the pixels it projects to, in its colour, at full strength where
// nothing is in front of it and faint where the scene depth hides it; an
// empty list leaves the image untouched.

#include <cstdint>
#include <expected>
#include <optional>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/debug_line_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_commands.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
using engine::core::Error;

constexpr VkExtent2D    k_extent{64, 64};
constexpr VkFormat      k_color_format = VK_FORMAT_R8G8B8A8_UNORM;
constexpr VkFormat      k_depth_format = VK_FORMAT_R32_SFLOAT; // scene depth, sampled
constexpr VkImageLayout k_ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
constexpr float         k_line_distance = 5.0F;
constexpr std::uint32_t k_red = 0xFF0000FFU; // r | a << 24

struct Image {
    rhi::GpuImage  image;
    rhi::ImageView view;
};

[[nodiscard]] std::expected<Image, Error> make_image(quat::test::GpuContext& g, VkFormat format,
                                                     VkImageUsageFlags usage) {
    auto img = g.allocator.create_image(format, k_extent,
                                        usage | VK_IMAGE_USAGE_SAMPLED_BIT |
                                            VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                                            VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    if (!img) return std::unexpected(img.error());
    auto view = rhi::create_image_view(g.device.handle(), img->handle(), format);
    if (!view) return std::unexpected(view.error());
    return Image{std::move(*img), std::move(*view)};
}

// Clears `img` to `value` (all channels; alpha 1) and leaves it SHADER_READ_ONLY.
void clear(VkCommandBuffer cmd, const Image& img, float value) {
    const VkImage h = img.image.handle();
    quat::test::image_barrier(cmd, h, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                              VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                              VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, 0,
                              VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkClearColorValue c{};
    c.float32[0] = c.float32[1] = c.float32[2] = value;
    c.float32[3] = 1.0F;
    const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdClearColorImage(cmd, h, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &c, 1, &range);
    quat::test::image_barrier(cmd, h, VK_IMAGE_ASPECT_COLOR_BIT,
                              VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, k_ro,
                              VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                              VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                              VK_ACCESS_2_SHADER_SAMPLED_READ_BIT |
                                  VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT);
}

// The engine's projection: depth [0, 1], Vulkan's y flip; camera at the
// origin looking down -Z.
[[nodiscard]] glm::mat4 projection() {
    glm::mat4 p = glm::perspective(0.8F, 1.0F, 0.1F, 100.0F);
    p[1][1] *= -1.0F;
    return p;
}

// The [0, 1] depth of a point `distance` in front of the camera.
[[nodiscard]] float depth_at(float distance) {
    const glm::vec4 clip = projection() * glm::vec4(0.0F, 0.0F, -distance, 1.0F);
    return clip.z / clip.w;
}

struct Rig {
    std::optional<r::DebugLinePass> pass;
    Image                           color;
    Image                           depth;
};

[[nodiscard]] std::expected<Rig, Error> make_rig(quat::test::GpuContext& g) {
    Rig rig;
    auto pass = r::DebugLinePass::create(g.device, g.allocator, g.cache, g.shader_dir,
                                         k_color_format);
    if (!pass) return std::unexpected(pass.error());
    rig.pass = std::move(*pass);
    auto color = make_image(g, k_color_format, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    if (!color) return std::unexpected(color.error());
    rig.color = std::move(*color);
    auto depth = make_image(g, k_depth_format, 0);
    if (!depth) return std::unexpected(depth.error());
    rig.depth = std::move(*depth);
    return rig;
}

// Draws `lines` over a black image with the scene depth cleared to
// `scene_depth` and returns the image.
[[nodiscard]] std::expected<quat::test::HostImage, Error>
draw(quat::test::GpuContext& g, Rig& rig, const std::vector<r::DebugLine>& lines,
     float scene_depth) {
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph        graph(pool);
    const rhi::ResourceHandle color =
        graph.import_image("test_color", rig.color.image.handle(), rig.color.view.handle(),
                           k_color_format, k_extent, k_ro, k_ro);
    const rhi::ResourceHandle depth =
        graph.import_image("test_depth", rig.depth.image.handle(), rig.depth.view.handle(),
                           k_depth_format, k_extent, k_ro, k_ro);
    r::DebugLineFrame frame;
    frame.projection = projection();
    frame.view_proj = frame.projection; // view = identity
    frame.output_extent = k_extent;
    frame.depth_extent = k_extent;
    if (auto a = rig.pass->add_to_graph(graph, color, depth, lines, frame); !a) {
        return std::unexpected(a.error());
    }
    return quat::test::render_to_host(g, graph, color, k_extent, 4, [&](VkCommandBuffer cmd) {
        clear(cmd, rig.color, 0.0F);
        clear(cmd, rig.depth, scene_depth);
    });
}

// A horizontal segment across the middle of the view, k_line_distance away.
[[nodiscard]] std::vector<r::DebugLine> centre_line() {
    return {r::DebugLine{glm::vec3(-1.0F, 0.0F, -k_line_distance), k_red,
                         glm::vec3(1.0F, 0.0F, -k_line_distance), 0.0F}};
}

// The brightest red value in column `x` (the line crosses every column it
// spans at the centre row, give or take a pixel).
[[nodiscard]] int column_peak(const quat::test::HostImage& img, std::uint32_t x) {
    int peak = 0;
    for (std::uint32_t y = 0; y < k_extent.height; ++y) peak = std::max(peak, img.rgba8(x, y).r);
    return peak;
}

} // namespace

TEST(GpuDebugLines, LineLandsOnItsProjectedPixelsInItsColour) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto img = draw(*g, *rig, centre_line(), 1.0F); // sky: nothing in front
    ASSERT_OK(img);
    // The segment spans x in [-1, 1] at 5 m: inside the view, around the
    // centre column. Its pixels are pure red; rows away from the centre and
    // columns past its ends stay black.
    const std::uint32_t cx = k_extent.width / 2;
    const std::uint32_t cy = k_extent.height / 2;
    int best = 0;
    for (std::uint32_t y = cy - 2; y <= cy + 1; ++y) best = std::max(best, img->rgba8(cx, y).r);
    EXPECT_GE(best, 250) << "full red on the line";
    EXPECT_LE(img->rgba8(cx, cy).g, 2);
    EXPECT_LE(img->rgba8(cx, cy).b, 2);
    EXPECT_EQ(img->rgba8(cx, 4).r, 0) << "far from the line";
    EXPECT_EQ(img->rgba8(cx, k_extent.height - 4).r, 0);
    // The ends: x = +-1 at 5 m projects to tan-space 0.2 / tan(0.4) = 0.47.
    EXPECT_GE(column_peak(*img, cx + 12), 250) << "inside the segment";
    EXPECT_EQ(column_peak(*img, cx + 20), 0) << "past its end";
}

TEST(GpuDebugLines, HiddenPartsAreFaint) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    // A wall 2 m away hides the line 5 m away: drawn at the hidden opacity.
    auto hidden = draw(*g, *rig, centre_line(), depth_at(2.0F));
    ASSERT_OK(hidden);
    const int faint = column_peak(*hidden, k_extent.width / 2);
    EXPECT_GE(faint, 60);
    EXPECT_LE(faint, 100) << "0.3 opacity over black";
    // A wall behind the line (8 m) hides nothing.
    auto visible = draw(*g, *rig, centre_line(), depth_at(8.0F));
    ASSERT_OK(visible);
    EXPECT_GE(column_peak(*visible, k_extent.width / 2), 250);
    // The line lying on a surface at its own depth stays fully visible (no
    // flicker between the two states).
    auto on_surface = draw(*g, *rig, centre_line(), depth_at(k_line_distance));
    ASSERT_OK(on_surface);
    EXPECT_GE(column_peak(*on_surface, k_extent.width / 2), 250);
}

TEST(GpuDebugLines, NothingDrawnForAnEmptyListOrASegmentBehindTheCamera) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    const std::vector<r::DebugLine> behind{
        r::DebugLine{glm::vec3(-1.0F, 0.0F, 3.0F), k_red, glm::vec3(1.0F, 0.0F, 3.0F), 0.0F}};
    for (const std::vector<r::DebugLine>& lines : {std::vector<r::DebugLine>{}, behind}) {
        auto img = draw(*g, *rig, lines, 1.0F);
        ASSERT_OK(img);
        int any = 0;
        for (std::uint32_t y = 0; y < k_extent.height; ++y) {
            for (std::uint32_t x = 0; x < k_extent.width; ++x) any = std::max(any, img->rgba8(x, y).r);
        }
        EXPECT_EQ(any, 0) << lines.size() << " lines";
    }
}
