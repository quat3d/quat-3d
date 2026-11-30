// The ambient illuminance estimate (#211, #225) on the CPU: physically sized
// and monotonic in the sun's elevation.

#include <cmath>
#include <limits>

#include <gtest/gtest.h>

#include "engine/renderer/ambient_illuminance.hpp"
#include "engine/renderer/photometry.hpp"

namespace {

namespace ph = engine::renderer::photometry;

// The reference sun (intensity 8: 128 klux above the atmosphere).
[[nodiscard]] float reference_sun_lux(float elevation_deg) {
    return ph::estimate_ambient_illuminance_lux({elevation_deg, 8.0F, true});
}

} // namespace

// A clear-sky noon gives ~100-110 klux on the ground, a sun on the horizon
// ~1 klux of skylight, civil twilight's end (-6 deg) a few lux.
TEST(AmbientIlluminance, ReferenceSunHasClearSkyLevels) {
    EXPECT_GT(reference_sun_lux(64.6F), 95000.0F);
    EXPECT_LT(reference_sun_lux(64.6F), 120000.0F);
    EXPECT_NEAR(reference_sun_lux(0.0F), 1000.0F, 5.0F);
    EXPECT_GT(reference_sun_lux(-6.0F), 1.0F);
    EXPECT_LT(reference_sun_lux(-6.0F), 10.0F);
    // No sun: the night-sky floor alone.
    EXPECT_FLOAT_EQ(ph::estimate_ambient_illuminance_lux({}), ph::k_night_sky_floor_lux);
}

TEST(AmbientIlluminance, DarkensMonotonicallyAsTheSunSets) {
    float higher = reference_sun_lux(90.0F);
    for (float e = 90.0F; e >= -12.0F; e -= 0.1F) {
        const float lux = reference_sun_lux(e);
        EXPECT_LE(lux, higher * 1.0001F) << "sun " << e << " deg";
        higher = lux;
    }
}

// Through the atmosphere the direct sun is attenuated by the air mass and
// the sky is the atmosphere's (at the reference sun); an authored light in
// an HDRI scene counts at its full intensity, without a sky estimate.
TEST(AmbientIlluminance, DirectSunFollowsTheAtmosphere) {
    const float e = 5.5F;
    const float sin_e = std::sin(e * 3.14159265F / 180.0F);
    const float sky = ph::atmosphere_sky_illuminance_lux(e);
    const float t = ph::atmosphere_sun_transmittance(e);
    EXPECT_GT(t, 0.25F);
    EXPECT_LT(t, 0.35F);
    EXPECT_NEAR(ph::estimate_ambient_illuminance_lux({e, 7.0F, true}),
                7.0F * 16000.0F * t * sin_e + sky + ph::k_night_sky_floor_lux, 1.0F);
    EXPECT_NEAR(ph::estimate_ambient_illuminance_lux({e, 7.0F, false}),
                7.0F * 16000.0F * sin_e + ph::k_night_sky_floor_lux, 1.0F);
    EXPECT_FLOAT_EQ(ph::atmosphere_sun_transmittance(-1.0F), 0.0F);
    EXPECT_FLOAT_EQ(ph::atmosphere_sun_transmittance(std::numeric_limits<float>::quiet_NaN()),
                    0.0F);
}

// The dusk curve's knees (photometry.hpp) are the reference sun's
// illuminance at the landmarks of the day, read off this table: golden hour
// starts at +6 deg, the sun sets at 0 deg, civil twilight ends at -6 deg and
// the fade ends near -8 deg. Within 3 %: the knees are rounded.
TEST(AmbientIlluminance, DuskKneesAreTheReferenceSunsLandmarks) {
    const auto reference = [](float elevation) {
        return ph::estimate_ambient_illuminance_lux(
            {elevation, ph::k_sun_reference_lux / ph::k_nits_per_unit, true});
    };
    const auto& k = ph::k_dusk_illuminance_lux;
    EXPECT_NEAR(k[3], reference(6.0F), 0.03F * k[3]);
    EXPECT_NEAR(k[2], reference(0.0F), 0.03F * k[2]);
    EXPECT_NEAR(k[1], reference(-6.0F), 0.03F * k[1]);
    EXPECT_NEAR(std::log2(k[0]), std::log2(reference(-8.0F)), 0.25F);
}
