// Eased weather transitions (R13.2).

#include <cmath>

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>

#include "engine/weather/precipitation.hpp"
#include "engine/weather/weather_state.hpp"
#include "engine/weather/weather_transition.hpp"

namespace {

namespace w = engine::weather;

[[nodiscard]] w::WeatherFieldMask mask_of(std::initializer_list<const char*> names) {
    w::WeatherFieldMask m;
    const auto fields = w::weather_fields();
    for (const char* n : names) {
        for (std::size_t i = 0; i < fields.size(); ++i) {
            if (fields[i].name == n) m.set(i);
        }
    }
    return m;
}

TEST(WeatherTransition, EaseIsSmoothAndMonotone) {
    EXPECT_EQ(w::weather_ease(0.0F), 0.0F);
    EXPECT_EQ(w::weather_ease(1.0F), 1.0F);
    EXPECT_FLOAT_EQ(w::weather_ease(0.5F), 0.5F);
    EXPECT_EQ(w::weather_ease(-1.0F), 0.0F);
    EXPECT_EQ(w::weather_ease(2.0F), 1.0F);
    float prev = 0.0F;
    for (float t = 0.01F; t <= 1.0F; t += 0.01F) {
        const float e = w::weather_ease(t);
        EXPECT_GE(e, prev);
        prev = e;
    }
    // Eased in and out: slow at both ends, fastest in the middle.
    const float h = 0.01F;
    EXPECT_LT(w::weather_ease(h) / h, 0.05F);
    EXPECT_LT((1.0F - w::weather_ease(1.0F - h)) / h, 0.05F);
    EXPECT_NEAR((w::weather_ease(0.5F + h) - w::weather_ease(0.5F - h)) / (2.0F * h), 1.5F, 0.01F);
}

TEST(WeatherTransition, MovesOnlyTheNamedFields) {
    w::WeatherState a;
    a.precipitation = 0.0F;
    a.wind_speed = 2.0F;
    a.cloud_cover = 0.2F;
    w::WeatherState b = a;
    b.precipitation = 0.8F;
    b.cloud_cover = 1.0F;
    b.wind_speed = 30.0F; // not named: must not move
    w::WeatherTransition tr = w::make_transition(a, b, mask_of({"precipitation", "cloud_cover"}), 10.0F);
    w::WeatherState s = a;
    EXPECT_FALSE(w::advance_transition(s, tr, 5.0F));
    EXPECT_NEAR(s.precipitation, 0.4F, 1e-5F);
    EXPECT_NEAR(s.cloud_cover, 0.6F, 1e-5F);
    EXPECT_EQ(s.wind_speed, 2.0F);
    EXPECT_TRUE(w::advance_transition(s, tr, 5.0F));
    EXPECT_FLOAT_EQ(s.precipitation, 0.8F);
    EXPECT_FLOAT_EQ(s.cloud_cover, 1.0F);
}

TEST(WeatherTransition, HeadingTakesTheShorterArc) {
    w::WeatherState a;
    a.wind_dir_deg = 170.0F;
    w::WeatherState b;
    b.wind_dir_deg = -170.0F;
    const w::WeatherState mid = w::blend_weather(a, b, mask_of({"wind_dir_deg"}), 0.5F);
    EXPECT_NEAR(std::abs(mid.wind_dir_deg), 180.0F, 1e-3F);
}

TEST(WeatherTransition, RainTurnsToSnowThroughSleet) {
    w::WeatherState a;
    a.precipitation_type = w::PrecipitationType::rain;
    a.temperature_c = -5.0F;
    w::WeatherState b = a;
    b.precipitation_type = w::PrecipitationType::snow;
    w::WeatherTransition tr = w::make_transition(a, b, mask_of({"precipitation_type"}), 4.0F);
    w::WeatherState s = a;
    float prev = w::transition_snow_share(s, &tr);
    EXPECT_NEAR(prev, w::snow_share(w::PrecipitationType::rain, -5.0F), 1e-6F);
    for (int i = 0; i < 8; ++i) {
        (void)w::advance_transition(s, tr, 0.5F);
        const float share = w::transition_snow_share(s, &tr);
        EXPECT_GE(share, prev);
        prev = share;
        // The type flips at the midpoint.
        EXPECT_EQ(s.precipitation_type,
                  tr.elapsed_s < 2.0F ? w::PrecipitationType::rain : w::PrecipitationType::snow);
    }
    EXPECT_NEAR(prev, 1.0F, 1e-3F);
}

TEST(WeatherTransition, WeatherSystemAdvancesAndRemovesIt) {
    entt::registry r;
    const entt::entity e = r.create();
    w::WeatherState a;
    a.accumulate = false;
    r.emplace<w::WeatherState>(e, a);
    w::WeatherState b = a;
    b.precipitation = 1.0F;
    r.emplace<w::WeatherTransition>(e, w::make_transition(a, b, mask_of({"precipitation"}), 2.0F));
    w::weather_system(r, 1.0F);
    EXPECT_NEAR(r.get<w::WeatherState>(e).precipitation, 0.5F, 1e-5F);
    w::weather_system(r, 0.0F); // paused: holds
    EXPECT_NEAR(r.get<w::WeatherState>(e).precipitation, 0.5F, 1e-5F);
    w::weather_system(r, 1.5F);
    EXPECT_FLOAT_EQ(r.get<w::WeatherState>(e).precipitation, 1.0F);
    EXPECT_FALSE(r.all_of<w::WeatherTransition>(e));
}

TEST(WeatherTransition, ZeroDurationAppliesAtOnce) {
    w::WeatherState a;
    w::WeatherState b;
    b.precipitation = 0.7F;
    w::WeatherTransition tr = w::make_transition(a, b, mask_of({"precipitation"}), 0.0F);
    w::WeatherState s = a;
    EXPECT_TRUE(w::advance_transition(s, tr, 0.0F));
    EXPECT_FLOAT_EQ(s.precipitation, 0.7F);
}

} // namespace
