// OceanPrefetcher (R16.1): the next physics tick's surface prepared on a
// worker thread gives exactly the heights a synchronous evaluation gives,
// and a matching request is served without evaluating on the caller.

#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "engine/water/ocean_prefetch.hpp"
#include "engine/water/ocean_reference.hpp"

namespace w = engine::water;

namespace {

std::shared_ptr<const w::OceanReference> reference() {
    w::OceanSurfaceParams p;
    p.layout.resolution = 64;
    p.layout.patch_m = {200.0F, 40.0F, 8.0F};
    auto ref = std::make_shared<w::OceanReference>();
    EXPECT_TRUE(ref->configure(p));
    return ref;
}

} // namespace

TEST(OceanPrefetch, PrefetchedHeightsEqualSynchronousOnes) {
    const auto ref = reference();
    w::OceanPrefetcher prefetch;
    const std::vector<glm::vec2> points{{3.0F, -7.0F}, {150.0F, 22.0F}, {-60.5F, 310.25F}};
    double t = 10.0;
    for (int tick = 0; tick < 20; ++tick) {
        std::vector<w::OceanPrefetcher::Region> regions;
        for (const glm::vec2 p : points) regions.push_back({p, 2.0F});
        w::OceanSnapshot& snap = prefetch.acquire(ref, t, 2);
        w::OceanSnapshot sync;
        sync.prepare(*ref, t, 2);
        for (const glm::vec2 p : points) ASSERT_EQ(snap.height(p), sync.height(p)) << "tick " << tick;
        t += 1.0 / 120.0;
        prefetch.request(ref, t, 2, std::move(regions), 3.0F);
    }
    // Every tick after the first was prefetched.
    EXPECT_EQ(prefetch.stats().misses, 1U);
    EXPECT_EQ(prefetch.stats().hits, 19U);
}

TEST(OceanPrefetch, MismatchedRequestsFallBackToTheCaller) {
    const auto ref = reference();
    w::OceanPrefetcher prefetch;
    prefetch.request(ref, 5.0, 2, {}, 0.0F);
    w::OceanSnapshot& a = prefetch.acquire(ref, 6.0, 2); // another time
    EXPECT_EQ(a.time_s(), 6.0);
    EXPECT_EQ(prefetch.stats().misses, 1U);
    // Asking again for the same instant reuses it.
    (void)prefetch.acquire(ref, 6.0, 2);
    EXPECT_EQ(prefetch.stats().misses, 1U);
    // A rebuilt reference (new sea state) is never mixed with an old one.
    const auto other = reference();
    prefetch.request(ref, 7.0, 2, {}, 0.0F);
    (void)prefetch.acquire(other, 7.0, 2);
    EXPECT_EQ(prefetch.stats().misses, 2U);
}
