// R13.2: the TAA resolve honours the reactive mask. A thin bright streak that
// lands somewhere new every frame (rain) is averaged away by the history —
// the neighbourhood clamp keeps a dark history whenever the 3x3 box spans
// the streak and its background — unless the reactive mask tells the
// resolve to keep less history there.

#include <algorithm>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/precipitation_pass.hpp"
#include "engine/renderer/taa_pass.hpp"
#include "engine/renderer/upscaler.hpp"
#include "render/temporal_rig.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
using quat::test::TemporalFrame;
using quat::test::TemporalRig;

constexpr VkExtent2D k_extent{32, 32};
constexpr float      k_dark = 0.05F;
constexpr float      k_streak = 2.0F;

// A dark frame of `extent`, with a one-pixel-wide vertical streak through its
// middle when `streak`.
[[nodiscard]] TemporalFrame frame(VkExtent2D extent, bool streak) {
    TemporalFrame f;
    f.color.assign(static_cast<std::size_t>(extent.width) * extent.height,
                   glm::vec4(k_dark, k_dark, k_dark, 1.0F));
    if (streak) {
        const std::uint32_t x = extent.width / 2;
        for (std::uint32_t y = extent.height * 5 / 16; y < extent.height * 11 / 16; ++y) {
            f.color[y * extent.width + x] = glm::vec4(k_streak);
        }
    }
    return f;
}

// Resolves a dark history, then a frame with a one-pixel-wide streak, with
// the reactive mask (render resolution) cleared to `reactive` (negative: no
// mask). Returns the streak's brightest resolved pixel across the middle
// output row (the streak lands within a pixel or two of the middle column).
[[nodiscard]] float streak_after_history(quat::test::GpuContext& g, float reactive,
                                         VkExtent2D render = k_extent, VkExtent2D display = k_extent) {
    auto rig = TemporalRig::create(g, render, display);
    auto up = r::TaaUpscaler::create(g.device, g.allocator, g.cache, g.shader_dir, 2);
    if (!rig || !up) return -1.0F;
    for (std::uint32_t i = 0; i < 12; ++i) {
        const bool last = i == 11;
        auto out = rig->frame(frame(render, last), [&](rhi::RenderGraph& graph, const r::UpscalerInputs& in) {
            r::UpscalerInputs with = in;
            if (reactive >= 0.0F && last) {
                const rhi::ResourceHandle mask = graph.create_transient_image(
                    "reactive", r::precipitation_reactive_format, render,
                    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
                (void)graph.add_pass("reactive_clear", rhi::PassType::transfer)
                    .writes(mask, rhi::ResourceUsage::transfer_dst)
                    .execute([mask, reactive](rhi::PassContext& ctx) {
                        VkClearColorValue c{};
                        c.float32[0] = reactive;
                        const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                        vkCmdClearColorImage(ctx.cmd(), ctx.resolve(mask).image,
                                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &c, 1, &range);
                    });
                with.reactive = mask;
            }
            return (*up)->add_to_graph(graph, i % 2, with);
        });
        if (!out) return -1.0F;
        if (last) {
            float best = 0.0F;
            const std::uint32_t mid = display.width / 2;
            for (std::uint32_t x = mid - 2; x <= mid + 2; ++x) {
                best = std::max(best, quat::test::grey(*out, x, display.height / 2));
            }
            return best;
        }
    }
    return -1.0F;
}

TEST(GpuTaaReactive, WithoutAMaskTheHistoryAveragesAStreakAway) {
    QUAT_REQUIRE_GPU(g);
    const float v = streak_after_history(*g, -1.0F);
    ASSERT_GE(v, 0.0F);
    EXPECT_LT(v, 0.5F * k_streak);
}

TEST(GpuTaaReactive, AReactivePixelShowsTheCurrentFrame) {
    QUAT_REQUIRE_GPU(g);
    const float v = streak_after_history(*g, 1.0F);
    ASSERT_GE(v, 0.0F);
    EXPECT_NEAR(v, k_streak, 0.02F * k_streak);
}

TEST(GpuTaaReactive, ZeroReactivityChangesNothing) {
    QUAT_REQUIRE_GPU(g);
    const float none = streak_after_history(*g, -1.0F);
    const float zero = streak_after_history(*g, 0.0F);
    EXPECT_NEAR(none, zero, 1e-3F);
}

// With the render scale below 1 (HiDPI's automatic upscaling, #149) the mask
// is at render resolution and the resolve at the display's: a reactive
// streak still shows through, an unmarked one is still averaged away.
TEST(GpuTaaReactive, WorksWhenUpscaling) {
    QUAT_REQUIRE_GPU(g);
    constexpr VkExtent2D render{16, 16};
    const float none = streak_after_history(*g, -1.0F, render, k_extent);
    const float marked = streak_after_history(*g, 1.0F, render, k_extent);
    ASSERT_GE(none, 0.0F);
    ASSERT_GE(marked, 0.0F);
    EXPECT_GT(marked, 2.0F * none);
    EXPECT_GT(marked, 0.3F * k_streak) << "a 1-render-pixel streak spread over ~2 output pixels";
}

} // namespace
