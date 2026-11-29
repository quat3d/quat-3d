#pragma once

// Lightning (ROADMAP R13.2): when strikes happen, where, what the bolt looks
// like, how its light flickers and when its thunder arrives. Graphics-free
// and deterministic: the same seed and the same simulated time give the same
// strikes on every platform, so renders and tests can fix a flash by seed.
//
//   schedule  a Poisson process on the simulated clock: each
//             k_lightning_slot_s slot holds a strike with probability
//             rate x slot (rate from WeatherState::lightning), decided by a
//             hash of (seed, slot), so any time window can be queried
//             independently and in any order;
//   bolt      Reed & Wyvill, "Visual simulation of lightning" (SIGGRAPH
//             1994): the channel is a random walk from the cloud base to
//             the ground, each segment turning by a normally distributed
//             angle (mean ~16 degrees) about the direction to its target,
//             with branches leaving it at random and walking downward for
//             a decaying fraction of the remaining height; branches are
//             thinner and dimmer;
//   flash     a cloud-to-ground flash is a leader then several return
//             strokes 40-100 ms apart (Rakov & Uman, "Lightning: Physics
//             and Effects", 2003: 3-5 strokes typical), each a sharp peak
//             decaying in tens of milliseconds, over a dimmer, longer glow
//             of the lit cloud;
//   thunder   sound travels at k_speed_of_sound_m_s: it arrives distance /
//             speed after the flash, quieter with distance.

#include <cstdint>
#include <optional>
#include <vector>

#include <glm/glm.hpp>

namespace engine::weather {

inline constexpr float k_lightning_slot_s = 0.1F;
inline constexpr float k_lightning_max_per_minute = 12.0F; // at lightning = 1
inline constexpr float k_lightning_min_distance_m = 400.0F;
inline constexpr float k_lightning_max_distance_m = 4000.0F;
inline constexpr float k_lightning_duration_s = 0.9F;
inline constexpr float k_speed_of_sound_m_s = 343.0F;
inline constexpr std::uint32_t k_bolt_max_segments = 512;

// Strikes per second at WeatherState::lightning `amount` (0..1).
[[nodiscard]] float lightning_rate(float amount);

// Whether slot `slot` (time slot * k_lightning_slot_s) holds a strike.
[[nodiscard]] bool lightning_in_slot(std::uint32_t seed, std::int64_t slot, float amount);

struct LightningStrike {
    double        time_s = 0.0;   // simulated time of the first return stroke
    std::uint32_t seed = 0;       // bolt shape and stroke timing
    glm::vec3     ground{0.0F};   // where the channel meets the ground (world)
    glm::vec3     cloud{0.0F};    // where it leaves the cloud base (world)
    float         distance_m = 0.0F; // from the listener when it struck
};

// The strike of slot `slot`, `anchor` being the camera (it strikes between
// the min and max distance around it, at ground height anchor_ground_y, from
// a cloud base `cloud_base_m` above that). `bearing` (unit XZ), when set,
// puts it in that direction instead of a random one (a forced strike in
// view).
[[nodiscard]] LightningStrike make_strike(std::uint32_t seed, std::int64_t slot, double time_s,
                                          const glm::vec3& anchor, float anchor_ground_y,
                                          float cloud_base_m,
                                          std::optional<glm::vec2> bearing = std::nullopt);

// Every strike whose slot starts in [t0, t1).
[[nodiscard]] std::vector<LightningStrike> strikes_between(std::uint32_t seed, float amount,
                                                           double t0, double t1,
                                                           const glm::vec3& anchor,
                                                           float anchor_ground_y,
                                                           float cloud_base_m);

struct BoltSegment {
    glm::vec3 a{0.0F};
    glm::vec3 b{0.0F};
    float     width_m = 1.0F;
    float     brightness = 1.0F; // main channel 1, branches less
    std::uint32_t depth = 0;     // 0 = main channel, n = n-th order branch
};

// The bolt of `strike`: the main channel from cloud to ground first (its
// segments chained a -> b), then branches; at most k_bolt_max_segments.
[[nodiscard]] std::vector<BoltSegment> build_bolt(const LightningStrike& strike);

// Brightness of the channel / flash (0..1) `t` seconds after the strike's
// first return stroke (t < 0: the stepped leader's faint glow just before
// it; 0 after k_lightning_duration_s). Peaks at 1 at t = 0.
[[nodiscard]] float lightning_flash(const LightningStrike& strike, double t);

// The cloud's glow alone (the slower part of the flash), for the sky.
[[nodiscard]] float lightning_glow(const LightningStrike& strike, double t);

// When its thunder reaches a listener `distance_m` away, after the flash.
[[nodiscard]] float thunder_delay_s(float distance_m);

// Thunder loudness (linear gain, 0..1) at that distance: spherical spreading
// from 1 at the minimum strike distance, with air absorption.
[[nodiscard]] float thunder_gain(float distance_m);

} // namespace engine::weather
