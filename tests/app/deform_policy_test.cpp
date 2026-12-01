// frame_deform's per-entity decisions (#302): the weights uploaded for a
// mesh, the zero-weight skip (no morph dispatch when the shape is the base
// this frame and last) and the release of buffers no frame uses any more.

#include <cmath>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <vector>

#include <gtest/gtest.h>

#include "app/deform_policy.hpp"

namespace {

using quat::app::morph_needed;
using quat::app::morph_weights_for;
using quat::app::prune_unused;

TEST(DeformPolicy, WeightsArePaddedCutAndSanitized) {
    std::vector<float> out{9.0F, 9.0F, 9.0F, 9.0F, 9.0F}; // reused, longer
    const std::vector<float> given{0.5F, std::numeric_limits<float>::quiet_NaN()};
    morph_weights_for(given, 3, out);
    EXPECT_EQ(out, (std::vector<float>{0.5F, 0.0F, 0.0F}));
    morph_weights_for(std::vector<float>{1.0F, 2.0F, 3.0F}, 2, out);
    EXPECT_EQ(out, (std::vector<float>{1.0F, 2.0F}));
}

TEST(DeformPolicy, MorphRunsWhileEitherFrameIsOffTheBaseShape) {
    const std::vector<float> zero{0.0F, 0.0F};
    const std::vector<float> some{0.0F, 0.25F};
    EXPECT_FALSE(morph_needed(zero, zero)) << "the base mesh: no dispatch";
    EXPECT_TRUE(morph_needed(some, zero));
    EXPECT_TRUE(morph_needed(zero, some)) << "returning to the base still moves (velocity)";
    EXPECT_FALSE(morph_needed({}, {}));
}

struct Slot {
    std::uint64_t used_frame = 0;
};

TEST(DeformPolicy, BuffersNotUsedThisFrameAreReleased) {
    std::unordered_map<int, Slot> slots{{1, {7}}, {2, {6}}, {3, {7}}};
    prune_unused(slots, 7);
    EXPECT_EQ(slots.size(), 2U);
    EXPECT_FALSE(slots.contains(2)) << "entity 2 was not drawn deformed in frame 7";
    prune_unused(slots, 8);
    EXPECT_TRUE(slots.empty());
}

} // namespace
