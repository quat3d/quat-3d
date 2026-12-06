// #670: the GI quality presets. A preset overrides the cost-driving counts
// wherever the settings are used (sanitized), `custom` changes nothing, and
// the presets order by cost. CPU-only.

#include <gtest/gtest.h>

#include "engine/renderer/gi_auto_spacing.hpp"
#include "engine/renderer/gi_settings.hpp"

namespace {

namespace r = engine::renderer;

constexpr int q(r::GiQuality v) { return static_cast<int>(v); }

TEST(GiQuality, CustomLeavesEveryCountAsSetAndTheDefaultIsCustom) {
    r::GiSettings s;
    EXPECT_EQ(s.quality, q(r::GiQuality::custom));
    s.probes_xz = 20;
    s.probes_y = 5;
    s.rays_per_probe = 77;
    s.cascades = 2;
    s.update_period = 3;
    const r::GiSettings t = s.sanitized();
    EXPECT_EQ(t.probes_xz, 20);
    EXPECT_EQ(t.probes_y, 5);
    EXPECT_EQ(t.rays_per_probe, 77);
    EXPECT_EQ(t.cascades, 2);
    EXPECT_EQ(t.update_period, 3);
}

TEST(GiQuality, HighIsTheEnginesDefaults) {
    const r::GiSettings d;
    const r::GiQualityPreset high = r::gi_quality_preset(q(r::GiQuality::high));
    EXPECT_EQ(high.probes_xz, d.probes_xz);
    EXPECT_EQ(high.probes_y, d.probes_y);
    EXPECT_EQ(high.rays_per_probe, d.rays_per_probe);
    EXPECT_EQ(high.cascades, d.cascades);
    EXPECT_EQ(high.update_period, d.update_period);
}

TEST(GiQuality, APresetOverridesTheCountsButNotTheRest) {
    r::GiSettings s;
    s.quality = q(r::GiQuality::apple);
    s.probes_xz = 32;
    s.rays_per_probe = 256;
    s.cascades = 3;
    s.update_period = 1;
    s.intensity = 2.0F;
    s.hysteresis = 0.9F;
    s.probe_spacing_m = 0.75F;
    s.relocation = false;
    const r::GiSettings t = s.sanitized();
    const r::GiQualityPreset apple = r::gi_quality_preset(q(r::GiQuality::apple));
    EXPECT_EQ(t.probes_xz, apple.probes_xz);
    EXPECT_EQ(t.probes_y, apple.probes_y);
    EXPECT_EQ(t.rays_per_probe, apple.rays_per_probe);
    EXPECT_EQ(t.cascades, apple.cascades);
    EXPECT_EQ(t.update_period, apple.update_period);
    EXPECT_FLOAT_EQ(t.intensity, 2.0F);
    EXPECT_FLOAT_EQ(t.hysteresis, 0.9F);
    EXPECT_FLOAT_EQ(t.probe_spacing_m, 0.75F);
    EXPECT_FALSE(t.relocation);
}

TEST(GiQuality, OutOfRangeIsClampedToAKnownPreset) {
    r::GiSettings s;
    s.quality = 99;
    EXPECT_EQ(s.sanitized().quality, q(r::GiQuality::apple));
    s.quality = -4;
    EXPECT_EQ(s.sanitized().quality, q(r::GiQuality::custom));
}

TEST(GiQuality, EveryPresetStaysInsideTheSettingsRanges) {
    for (int i = 1; i < static_cast<int>(r::gi_quality_names.size()); ++i) {
        const r::GiQualityPreset p = r::gi_quality_preset(i);
        EXPECT_EQ(r::GiSettings::k_probes_xz.clamp(p.probes_xz), p.probes_xz) << i;
        EXPECT_EQ(r::GiSettings::k_probes_y.clamp(p.probes_y), p.probes_y) << i;
        EXPECT_EQ(r::GiSettings::k_rays.clamp(p.rays_per_probe), p.rays_per_probe) << i;
        EXPECT_EQ(r::GiSettings::k_cascades.clamp(p.cascades), p.cascades) << i;
        EXPECT_EQ(r::GiSettings::k_update_period.clamp(p.update_period), p.update_period) << i;
    }
}

TEST(GiQuality, CostFallsFromHighToLowAndAppleIsAboutAnEighthOfHigh) {
    const auto rays = [](r::GiQuality v) {
        r::GiSettings s;
        s.quality = q(v);
        return r::gi_cost(s).rays_per_frame;
    };
    EXPECT_EQ(rays(r::GiQuality::high), 196608U);
    EXPECT_EQ(rays(r::GiQuality::medium), 65536U);
    EXPECT_EQ(rays(r::GiQuality::apple), 18432U);
    EXPECT_EQ(rays(r::GiQuality::low), 3600U);
    EXPECT_GT(rays(r::GiQuality::high), rays(r::GiQuality::medium));
    EXPECT_GT(rays(r::GiQuality::medium), rays(r::GiQuality::apple));
    EXPECT_GT(rays(r::GiQuality::apple), rays(r::GiQuality::low));
}

TEST(GiQuality, AutoSpacingDoesNotWidenAPresetBackUpButStillWidensCustom) {
    r::GiSettings custom;
    EXPECT_EQ(r::gi_settings_with_spacing(custom, 0.5F).probes_xz, 32);
    r::GiSettings apple;
    apple.quality = q(r::GiQuality::apple);
    const r::GiSettings fine = r::gi_settings_with_spacing(apple, 0.5F);
    EXPECT_FLOAT_EQ(fine.probe_spacing_m, 0.5F);
    EXPECT_EQ(fine.sanitized().probes_xz, 12);
    EXPECT_EQ(fine.sanitized().probes_y, 6);
}

} // namespace
