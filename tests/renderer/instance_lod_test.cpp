// Instance LOD selection (R9.4.2, instance_lod.hpp): thresholds, the
// hysteresis band, the crossfade state machine and its complementary dither,
// the history word, stable history slots and the per-view LOD sizes.

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/csm.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/instance_cull.hpp"
#include "engine/renderer/instance_lod.hpp"

namespace {

namespace r = engine::renderer;

constexpr std::array<float, 3> k_thresholds{0.25F, 0.1F, 0.04F};

TEST(InstanceLod, ThresholdsPickLevelsAndClampToTheMesh) {
    EXPECT_EQ(r::select_lod(1.0F, -1, k_thresholds, 0.1F, 4), 0U);
    EXPECT_EQ(r::select_lod(0.2F, -1, k_thresholds, 0.1F, 4), 1U);
    EXPECT_EQ(r::select_lod(0.05F, -1, k_thresholds, 0.1F, 4), 2U);
    EXPECT_EQ(r::select_lod(0.001F, -1, k_thresholds, 0.1F, 4), 3U);
    // A mesh with two levels stops at LOD 1; one level is always LOD 0.
    EXPECT_EQ(r::select_lod(0.001F, -1, k_thresholds, 0.1F, 2), 1U);
    EXPECT_EQ(r::select_lod(0.001F, -1, k_thresholds, 0.1F, 1), 0U);
}

TEST(InstanceLod, HysteresisKeepsTheCurrentSideInsideTheBand) {
    const float t = k_thresholds[0];
    // Inside the band (t * 0.9 .. t * 1.1) the current level holds.
    EXPECT_EQ(r::select_lod(t * 0.95F, 0, k_thresholds, 0.1F, 4), 0U);
    EXPECT_EQ(r::select_lod(t * 1.05F, 1, k_thresholds, 0.1F, 4), 1U);
    // Past it the level changes.
    EXPECT_EQ(r::select_lod(t * 0.89F, 0, k_thresholds, 0.1F, 4), 1U);
    EXPECT_EQ(r::select_lod(t * 1.11F, 1, k_thresholds, 0.1F, 4), 0U);
}

TEST(InstanceLod, NoFlipFlopAtAThreshold) {
    // A size jittering around a threshold (camera shake, wind-scaled
    // bounds) inside the band: one change at most, then it holds.
    const float t = k_thresholds[1];
    std::uint32_t word = 0;
    std::uint32_t changes = 0;
    std::uint32_t last = 99;
    for (std::uint32_t frame = 1; frame <= 200; ++frame) {
        const float size = t * (1.0F + 0.08F * std::sin(static_cast<float>(frame) * 1.7F));
        const r::LodStep step =
            r::lod_step(size, word, 7, frame, 4, k_thresholds, 0.1F, r::lod_fade_step(0));
        word = step.word;
        const r::LodHistory h = r::unpack_lod_history(word);
        if (h.cur != last) ++changes;
        last = h.cur;
    }
    EXPECT_EQ(changes, 1U); // the first frame's selection only
    // Without the band the same sizes flip-flop.
    word = 0;
    changes = 0;
    last = 99;
    for (std::uint32_t frame = 1; frame <= 200; ++frame) {
        const float size = t * (1.0F + 0.08F * std::sin(static_cast<float>(frame) * 1.7F));
        word = r::lod_step(size, word, 7, frame, 4, k_thresholds, 0.0F, r::lod_fade_step(0)).word;
        const r::LodHistory h = r::unpack_lod_history(word);
        if (h.cur != last) ++changes;
        last = h.cur;
    }
    EXPECT_GT(changes, 20U);
}

TEST(InstanceLod, CrossfadeBlendsComplementaryFadesOverItsFrames) {
    const std::uint32_t frames = 8;
    const std::uint32_t step = r::lod_fade_step(frames);
    // Frame 1 settles at LOD 0, solid.
    r::LodStep s = r::lod_step(1.0F, 0, 3, 1, 4, k_thresholds, 0.1F, step);
    ASSERT_EQ(s.count, 1U);
    EXPECT_EQ(s.entries[0].bucket, r::solid_bucket(0));
    EXPECT_EQ(s.entries[0].fade, 1.0F);
    // The size drops below LOD 1's band: LOD 1 fades in, LOD 0 out.
    std::uint32_t word = s.word;
    float last = 0.0F;
    for (std::uint32_t f = 2; f < 2 + frames - 1; ++f) {
        s = r::lod_step(0.15F, word, 3, f, 4, k_thresholds, 0.1F, step);
        word = s.word;
        ASSERT_EQ(s.count, 2U) << "frame " << f;
        EXPECT_EQ(s.entries[0].bucket, r::fading_bucket(1));
        EXPECT_EQ(s.entries[1].bucket, r::fading_bucket(0));
        EXPECT_GT(s.entries[0].fade, last);
        EXPECT_LT(s.entries[0].fade, 1.0F);
        EXPECT_FLOAT_EQ(s.entries[1].fade, -s.entries[0].fade);
        EXPECT_NEAR(s.entries[0].fade,
                    static_cast<float>((f - 1) * step) / static_cast<float>(r::lod_fade_full), 1e-6F);
        last = s.entries[0].fade;
    }
    // After `frames` frames the new level is solid.
    s = r::lod_step(0.15F, word, 3, 2 + frames - 1, 4, k_thresholds, 0.1F, step);
    ASSERT_EQ(s.count, 1U);
    EXPECT_EQ(s.entries[0].bucket, r::solid_bucket(1));
}

TEST(InstanceLod, AReversalMidFadeContinuesFromTheCurrentBlend) {
    const std::uint32_t step = r::lod_fade_step(10);
    std::uint32_t word = r::lod_step(1.0F, 0, 5, 1, 4, k_thresholds, 0.1F, step).word;
    r::LodStep s{};
    for (std::uint32_t f = 2; f <= 4; ++f) {
        s = r::lod_step(0.15F, word, 5, f, 4, k_thresholds, 0.1F, step);
        word = s.word;
    }
    const float incoming = s.entries[0].fade; // LOD 1's share
    // Back above the band: LOD 0 fades back in from its current share.
    s = r::lod_step(1.0F, word, 5, 5, 4, k_thresholds, 0.1F, step);
    ASSERT_EQ(s.count, 2U);
    EXPECT_EQ(s.entries[0].bucket, r::fading_bucket(0));
    EXPECT_EQ(s.entries[1].bucket, r::fading_bucket(1));
    EXPECT_NEAR(s.entries[0].fade, 1.0F - incoming + static_cast<float>(step) / static_cast<float>(r::lod_fade_full), 1e-6F);
}

TEST(InstanceLod, StaleOrForeignHistoryIsIgnored) {
    const std::uint32_t step = r::lod_fade_step(8);
    const std::uint32_t word = r::lod_step(1.0F, 0, 9, 1, 4, k_thresholds, 0.1F, step).word;
    // A different tag (a recycled slot) or a gap of a frame (the instance
    // was culled): the level is selected afresh, solid.
    for (const auto [tag, frame] : {std::pair{10U, 2U}, std::pair{9U, 3U}}) {
        const r::LodStep s = r::lod_step(0.15F, word, tag, frame, 4, k_thresholds, 0.1F, step);
        ASSERT_EQ(s.count, 1U);
        EXPECT_EQ(s.entries[0].bucket, r::solid_bucket(1));
    }
    // Tag 0: no history kept at all.
    EXPECT_EQ(r::lod_step(0.15F, word, 0, 2, 4, k_thresholds, 0.1F, step).word, 0U);
}

TEST(InstanceLod, HistoryWordRoundTrips) {
    const r::LodHistory h{0xBEFU, 3, 1, 3000, 13};
    const r::LodHistory back = r::unpack_lod_history(r::pack_lod_history(h));
    EXPECT_EQ(back.tag, h.tag);
    EXPECT_EQ(back.cur, h.cur);
    EXPECT_EQ(back.prev, h.prev);
    EXPECT_EQ(back.progress, h.progress);
    EXPECT_EQ(back.stamp, h.stamp);
}

TEST(InstanceLod, ComplementaryDitherCoversEveryPixelOnce) {
    for (const float p : {0.0F, 0.1F, 0.37F, 0.5F, 0.9F, 1.0F}) {
        std::uint32_t incoming = 0;
        constexpr std::uint32_t k_size = 64;
        for (std::uint32_t y = 0; y < k_size; ++y) {
            for (std::uint32_t x = 0; x < k_size; ++x) {
                const float n = r::lod_dither_noise(glm::vec2(x, y), 3);
                ASSERT_GE(n, 0.0F);
                ASSERT_LT(n, 1.0F);
                const bool in = r::lod_dither_keep(p, n);
                const bool out = r::lod_dither_keep(-p, n);
                EXPECT_NE(in, out) << "pixel " << x << "," << y << " fade " << p;
                incoming += in ? 1U : 0U;
            }
        }
        // The incoming level covers about p of the pixels.
        EXPECT_NEAR(static_cast<float>(incoming) / (k_size * k_size), p, 0.03F) << p;
    }
    // A solid instance keeps every pixel.
    EXPECT_TRUE(r::lod_dither_keep(1.0F, 0.9999F));
}

TEST(InstanceLod, FadeStepCoversTheFrames) {
    EXPECT_EQ(r::lod_fade_step(0), r::lod_fade_full);
    EXPECT_EQ(r::lod_fade_step(1), r::lod_fade_full);
    for (std::uint32_t frames = 2; frames <= 64; ++frames) {
        const std::uint32_t step = r::lod_fade_step(frames);
        // Done within one frame of the request.
        const std::uint32_t needed = (r::lod_fade_full + step - 1) / step;
        EXPECT_NEAR(static_cast<double>(needed), static_cast<double>(frames), 1.0) << frames;
    }
}

TEST(InstanceLod, LodKeysAreExactFloats) {
    r::InstanceData d = r::make_instance_data(glm::mat4(1.0F));
    r::set_lod_key(d, 123456, 4001);
    EXPECT_EQ(static_cast<std::uint32_t>(d.normal[2].w), 123457U);
    EXPECT_EQ(static_cast<std::uint32_t>(d.normal[1].w), 4001U);
    // The normal matrix itself is untouched (xyz).
    EXPECT_EQ(glm::vec3(d.normal[1]), glm::vec3(0.0F, 1.0F, 0.0F));
    r::set_lod_key(d, 5, 0);
    EXPECT_EQ(d.normal[2].w, 0.0F);
}

TEST(LodSlots, RangesAreStableUntilTheirOwnerIsGone) {
    r::LodSlots slots;
    slots.begin_frame();
    const r::LodSlots::Range a = slots.range(1, 100);
    const r::LodSlots::Range b = slots.range(2, 50);
    EXPECT_NE(a.tag, 0U);
    EXPECT_NE(a.tag, b.tag);
    EXPECT_EQ(a.base + a.count, b.base);
    EXPECT_EQ(slots.capacity(), 150U);
    // Same owner, same count: the same range within and across frames.
    EXPECT_EQ(slots.range(1, 100).base, a.base);
    slots.begin_frame();
    const r::LodSlots::Range a2 = slots.range(1, 100);
    EXPECT_EQ(a2.base, a.base);
    EXPECT_EQ(a2.tag, a.tag);
    // Owner 2 was not asked for during that frame: gone, and its slots are
    // reused by a newcomer with a new tag.
    slots.begin_frame();
    (void)slots.range(1, 100);
    EXPECT_EQ(slots.owners(), 1U);
    const r::LodSlots::Range c = slots.range(3, 40);
    EXPECT_EQ(c.base, b.base);
    EXPECT_NE(c.tag, b.tag);
    EXPECT_EQ(slots.capacity(), 150U);
    // A count change reallocates with a new tag.
    const r::LodSlots::Range a3 = slots.range(1, 120);
    EXPECT_NE(a3.tag, a.tag);
    EXPECT_EQ(a3.count, 120U);
}

TEST(LodSlots, FreedNeighboursCoalesce) {
    r::LodSlots slots;
    slots.begin_frame();
    (void)slots.range(1, 10);
    (void)slots.range(2, 10);
    (void)slots.range(3, 10);
    slots.begin_frame();
    (void)slots.range(3, 10); // 1 and 2 go at the next frame
    slots.begin_frame();
    (void)slots.range(3, 10);
    // One free run of 20 at the start holds a range of 20.
    EXPECT_EQ(slots.range(4, 20).base, 0U);
    EXPECT_EQ(slots.capacity(), 30U);
}

TEST(InstanceLod, CameraSizeIsTheScreenFractionOfTheDiameter) {
    const glm::mat4 proj = glm::perspective(glm::radians(60.0F), 1.5F, 0.1F, 100.0F);
    const glm::mat4 view = glm::lookAt(glm::vec3(0.0F), glm::vec3(0.0F, 0.0F, -1.0F),
                                       glm::vec3(0.0F, 1.0F, 0.0F));
    const r::ResolvedCullView v =
        r::resolve_cull_view(r::camera_cull_view(proj * view), r::GpuCascades{});
    const float p11 = 1.0F / std::tan(glm::radians(30.0F));
    EXPECT_NEAR(v.lod_scale, p11, 1e-4F);
    // A 1 m sphere 10 m away (any direction): 2 m of a screen 2 * 10 / P11
    // tall.
    EXPECT_NEAR(r::cull_lod_size(v, {0.0F, 0.0F, -10.0F, 1.0F}, glm::vec3(0.0F)), p11 / 10.0F,
                1e-5F);
    EXPECT_NEAR(r::cull_lod_size(v, {10.0F, 0.0F, 0.0F, 1.0F}, glm::vec3(0.0F)), p11 / 10.0F,
                1e-5F);
    // Orthographic: independent of distance.
    const glm::mat4 ortho = glm::ortho(-5.0F, 5.0F, -5.0F, 5.0F, 0.1F, 100.0F);
    const r::ResolvedCullView o =
        r::resolve_cull_view(r::camera_cull_view(ortho * view), r::GpuCascades{});
    EXPECT_LT(o.lod_scale, 0.0F);
    EXPECT_NEAR(r::cull_lod_size(o, {0.0F, 0.0F, -50.0F, 1.0F}, glm::vec3(0.0F)), 0.2F, 1e-5F);
}

TEST(InstanceLod, CascadeSizeComparesTexelsWithPixels) {
    r::GpuCascades cs{};
    cs.texel_world = glm::vec4(0.05F, 0.1F, 0.2F, 0.4F);
    for (std::uint32_t c = 0; c < 4; ++c) {
        const r::ResolvedCullView v =
            r::resolve_cull_view(r::cascade_cull_view(c, 0.0F, 1000.0F), cs);
        // A 1 m radius caster spans 2 / texel texels: that many pixels of a
        // 1000-pixel screen.
        const float texels = 2.0F / cs.texel_world[static_cast<glm::length_t>(c)];
        EXPECT_NEAR(r::cull_lod_size(v, {0.0F, 0.0F, 0.0F, 1.0F}, glm::vec3(0.0F)),
                    texels / 1000.0F, 1e-5F);
    }
    // Without a reference height cascades stay at LOD 0.
    const r::ResolvedCullView none = r::resolve_cull_view(r::cascade_cull_view(0, 0.0F), cs);
    EXPECT_GT(r::cull_lod_size(none, {0.0F, 0.0F, 0.0F, 1.0F}, glm::vec3(0.0F)), 1e30F);
}

TEST(InstanceLod, ReferenceSplitsDrawsIntoLevelBucketsWithHistory) {
    // A row of instances receding from the camera, one keyed draw of four
    // levels: nearer instances take finer levels; with a crossfade, the
    // second frame after a camera move holds both levels of the movers.
    const glm::mat4 proj = glm::perspective(glm::radians(60.0F), 1.0F, 0.1F, 1000.0F);
    std::vector<r::InstanceData> instances;
    for (int i = 0; i < 20; ++i) {
        r::InstanceData d = r::make_instance_data(glm::translate(
            glm::mat4(1.0F), glm::vec3(0.0F, 0.0F, -5.0F - 8.0F * static_cast<float>(i))));
        r::set_lod_key(d, static_cast<std::uint32_t>(i), 1);
        instances.push_back(d);
    }
    r::CullDrawGpu draw{};
    draw.local_sphere = {0.0F, 0.0F, 0.0F, 1.0F};
    draw.instance_count = 20;
    draw.command_count = 8;
    draw.lod_count = 4;
    const std::array<r::CullDrawGpu, 1> draws{draw};
    std::vector<std::uint32_t> history(20, 0U);
    r::CullLodInput lod;
    const auto at = [&](const glm::vec3& eye, std::uint32_t frame) {
        lod.frame = frame;
        const glm::mat4 view = glm::lookAt(eye, eye + glm::vec3(0.0F, 0.0F, -1.0F),
                                           glm::vec3(0.0F, 1.0F, 0.0F));
        const std::array<r::CullViewGpu, 1> views{r::camera_cull_view(proj * view)};
        return r::reference_cull(views, r::GpuCascades{}, draws, instances, eye, nullptr, lod,
                                 history, 20)[0][0];
    };
    const r::CullBuckets first = at(glm::vec3(0.0F), 1);
    std::size_t solid = 0;
    std::uint32_t prev_lod = 0;
    for (std::uint32_t l = 0; l < 4; ++l) {
        EXPECT_TRUE(first[r::fading_bucket(l)].empty());
        for (const r::CullEntry& e : first[r::solid_bucket(l)]) {
            EXPECT_GE(l, prev_lod) << "levels grow with distance";
            (void)e;
        }
        if (!first[r::solid_bucket(l)].empty()) prev_lod = l;
        solid += first[r::solid_bucket(l)].size();
    }
    EXPECT_EQ(solid, 20U);
    EXPECT_FALSE(first[r::solid_bucket(0)].empty());
    EXPECT_FALSE(first[r::solid_bucket(3)].empty());
    // The camera backs off 30 m: the instances crossing a threshold fade.
    const r::CullBuckets moved = at(glm::vec3(0.0F, 0.0F, 30.0F), 2);
    std::size_t fading = 0;
    for (std::uint32_t l = 0; l < 4; ++l) {
        for (const r::CullEntry& e : moved[r::fading_bucket(l)]) {
            EXPECT_GT(std::abs(e.fade), 0.0F);
            EXPECT_LT(std::abs(e.fade), 1.0F);
            ++fading;
        }
    }
    EXPECT_GT(fading, 0U);
    EXPECT_EQ(fading % 2, 0U); // two entries per crossfading instance
}

TEST(InstanceLod, CasterDistanceFadesOverItsLastMetres) {
    // R9.4.2: a 100 m caster distance fades over its last 10 m (10 %, at
    // least 1 m), in shadow views only, quantised like the kernel's entries.
    EXPECT_FLOAT_EQ(r::shadow_fade_band(100.0F), 10.0F);
    EXPECT_FLOAT_EQ(r::shadow_fade_band(5.0F), 1.0F);
    EXPECT_FLOAT_EQ(r::shadow_fade_band(0.5F), 0.5F);
    r::GpuCascades cs{};
    cs.texel_world = glm::vec4(0.1F);
    const r::ResolvedCullView shadow = r::resolve_cull_view(r::cascade_cull_view(0, 0.0F), cs);
    const r::ResolvedCullView camera =
        r::resolve_cull_view(r::camera_cull_view(glm::mat4(1.0F)), cs);
    r::CullDrawGpu d{};
    d.shadow_distance = 100.0F;
    const auto at = [](float edge) { return glm::vec4(0.0F, 0.0F, -(edge + 1.0F), 1.0F); };
    EXPECT_EQ(r::cull_shadow_fade(shadow, d, at(80.0F), glm::vec3(0.0F)), 1.0F);
    EXPECT_EQ(r::cull_shadow_fade(shadow, d, at(90.0F), glm::vec3(0.0F)), 1.0F);
    EXPECT_NEAR(r::cull_shadow_fade(shadow, d, at(95.0F), glm::vec3(0.0F)), 0.5F, 1e-3F);
    EXPECT_NEAR(r::cull_shadow_fade(shadow, d, at(99.0F), glm::vec3(0.0F)), 0.1F, 1e-3F);
    const float q = r::cull_shadow_fade(shadow, d, at(93.3F), glm::vec3(0.0F));
    EXPECT_FLOAT_EQ(q * static_cast<float>(r::lod_fade_full),
                    std::round(q * static_cast<float>(r::lod_fade_full)));
    // Camera views and unlimited draws never fade.
    EXPECT_EQ(r::cull_shadow_fade(camera, d, at(95.0F), glm::vec3(0.0F)), 1.0F);
    d.shadow_distance = 0.0F;
    EXPECT_EQ(r::cull_shadow_fade(shadow, d, at(95.0F), glm::vec3(0.0F)), 1.0F);
}

TEST(InstanceLod, ReferencePutsFadingCastersInTheFadingBucket) {
    std::vector<r::InstanceData> instances;
    for (int i = 0; i < 12; ++i) {
        instances.push_back(r::make_instance_data(glm::translate(
            glm::mat4(1.0F), glm::vec3(0.0F, 0.0F, -1.0F - 2.0F * static_cast<float>(i)))));
    }
    r::CullDrawGpu draw{};
    draw.local_sphere = {0.0F, 0.0F, 0.0F, 0.5F};
    draw.instance_count = 12;
    draw.command_count = 2;
    draw.shadow_distance = 20.0F; // fades while the sphere edge is 18 .. 20 m away
    r::GpuCascades cs{};
    cs.texel_world = glm::vec4(0.1F);
    cs.view_proj[0] = glm::ortho(-50.0F, 50.0F, -50.0F, 50.0F, -100.0F, 100.0F);
    const std::array<r::CullViewGpu, 1> views{r::cascade_cull_view(0, 0.0F)};
    const std::array<r::CullDrawGpu, 1> draws{draw};
    const r::CullBuckets b =
        r::reference_cull(views, cs, draws, instances, glm::vec3(0.0F))[0][0];
    // Edges at 0.5 + 2i: solid below 18 m, fading 18..20 m, culled beyond.
    std::size_t solid = b[r::solid_bucket(0)].size();
    std::size_t fading = b[r::fading_bucket(0)].size();
    EXPECT_EQ(solid, 9U);  // i = 0..8 (edge <= 16.5)
    EXPECT_EQ(fading, 1U); // i = 9 (edge 18.5)
    for (const r::CullEntry& e : b[r::fading_bucket(0)]) {
        EXPECT_GT(e.fade, 0.0F);
        EXPECT_LT(e.fade, 1.0F);
    }
}

} // namespace
