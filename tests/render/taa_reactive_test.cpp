// R13.2: the TAA resolve honours the reactive mask. A thin bright streak that
// lands somewhere new every frame (rain) is averaged away by the history —
// the neighbourhood clamp keeps a dark history whenever the 3x3 box spans
// the streak and its background — unless the reactive mask tells the
// resolve to keep less history there.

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

[[nodiscard]] TemporalFrame frame(bool streak) {
    TemporalFrame f;
    f.color.assign(static_cast<std::size_t>(k_extent.width) * k_extent.height,
                   glm::vec4(k_dark, k_dark, k_dark, 1.0F));
    if (streak) {
        for (std::uint32_t y = 10; y < 22; ++y) f.color[y * k_extent.width + 16] = glm::vec4(k_streak);
    }
    return f;
}

// Resolves a dark history, then a frame with a one-pixel-wide streak, with
// the reactive mask cleared to `reactive` (negative: no mask). Returns the
// streak's resolved brightness at its middle.
[[nodiscard]] float streak_after_history(quat::test::GpuContext& g, float reactive) {
    auto rig = TemporalRig::create(g, k_extent, k_extent);
    auto up = r::TaaUpscaler::create(g.device, g.allocator, g.cache, g.shader_dir, 2);
    if (!rig || !up) return -1.0F;
    for (std::uint32_t i = 0; i < 12; ++i) {
        const bool last = i == 11;
        auto out = rig->frame(frame(last), [&](rhi::RenderGraph& graph, const r::UpscalerInputs& in) {
            r::UpscalerInputs with = in;
            if (reactive >= 0.0F && last) {
                const rhi::ResourceHandle mask = graph.create_transient_image(
                    "reactive", r::precipitation_reactive_format, k_extent,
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
        if (last) return quat::test::grey(*out, 16, 16);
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

} // namespace
