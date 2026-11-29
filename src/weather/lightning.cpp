// Lightning schedule, bolt geometry, flash and thunder (R13.2). See
// engine/weather/lightning.hpp for the models.

#include "engine/weather/lightning.hpp"

#include <algorithm>
#include <cmath>

namespace engine::weather {

namespace {

constexpr float k_two_pi = 6.28318530718F;

// SplitMix64 (Steele, Lea & Flood, OOPSLA 2014): a stateless hash of
// (seed, slot), and the bolt's sequential generator.
[[nodiscard]] std::uint64_t splitmix(std::uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27U)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31U);
}

[[nodiscard]] double unit(std::uint64_t h) {
    return static_cast<double>(h >> 11U) * (1.0 / 9007199254740992.0);
}

[[nodiscard]] std::uint64_t slot_key(std::uint32_t seed, std::int64_t slot, std::uint64_t stream) {
    return splitmix(splitmix((static_cast<std::uint64_t>(seed) << 32U) ^
                             static_cast<std::uint64_t>(slot)) ^ stream);
}

class Rng {
public:
    explicit Rng(std::uint64_t seed) : state_(seed) {}
    // One draw per call (no two draws in one expression: evaluation order
    // differs between compilers, LEARNINGS R14).
    double next() {
        state_ = splitmix(state_);
        return unit(state_);
    }
    // Standard normal (Box-Muller, one value per two draws).
    double normal() {
        const double u1 = std::max(next(), 1e-12);
        const double u2 = next();
        return std::sqrt(-2.0 * std::log(u1)) * std::cos(static_cast<double>(k_two_pi) * u2);
    }

private:
    std::uint64_t state_;
};

[[nodiscard]] glm::vec3 any_perpendicular(const glm::vec3& d) {
    const glm::vec3 a = std::abs(d.y) < 0.9F ? glm::vec3(0.0F, 1.0F, 0.0F) : glm::vec3(1.0F, 0.0F, 0.0F);
    return glm::normalize(glm::cross(d, a));
}

// Turns `dir` by a normally distributed angle (sigma radians) about a random
// axis perpendicular to it.
[[nodiscard]] glm::vec3 perturb(const glm::vec3& dir, double sigma, Rng& rng) {
    const glm::vec3 t = any_perpendicular(dir);
    const glm::vec3 b = glm::cross(dir, t);
    const double roll = rng.next() * static_cast<double>(k_two_pi);
    const double angle = rng.normal() * sigma;
    const glm::vec3 axis = t * static_cast<float>(std::cos(roll)) + b * static_cast<float>(std::sin(roll));
    const float s = static_cast<float>(std::sin(angle));
    const float c = static_cast<float>(std::cos(angle));
    return glm::normalize(dir * c + axis * s);
}

struct Walk {
    glm::vec3     start;
    glm::vec3     target;     // walks toward it
    float         stop_y;     // ends below this height
    float         width;
    float         brightness;
    std::uint32_t depth;
};

} // namespace

float lightning_rate(float amount) {
    const float a = std::clamp(std::isfinite(amount) ? amount : 0.0F, 0.0F, 1.0F);
    return a * k_lightning_max_per_minute / 60.0F;
}

bool lightning_in_slot(std::uint32_t seed, std::int64_t slot, float amount) {
    const double p = static_cast<double>(lightning_rate(amount)) * k_lightning_slot_s;
    return p > 0.0 && unit(slot_key(seed, slot, 1U)) < p;
}

LightningStrike make_strike(std::uint32_t seed, std::int64_t slot, double time_s,
                            const glm::vec3& anchor, float anchor_ground_y, float cloud_base_m,
                            std::optional<glm::vec2> bearing) {
    LightningStrike s;
    s.time_s = time_s;
    s.seed = static_cast<std::uint32_t>(slot_key(seed, slot, 2U));
    glm::vec2 dir;
    if (bearing && glm::length(*bearing) > 1e-6F) {
        dir = glm::normalize(*bearing);
    } else {
        const double a = unit(slot_key(seed, slot, 3U)) * static_cast<double>(k_two_pi);
        dir = {static_cast<float>(std::cos(a)), static_cast<float>(std::sin(a))};
    }
    // Uniform over the ring's area.
    const double u = unit(slot_key(seed, slot, 4U));
    const double r0 = k_lightning_min_distance_m;
    const double r1 = k_lightning_max_distance_m;
    const float r = static_cast<float>(std::sqrt(r0 * r0 + u * (r1 * r1 - r0 * r0)));
    s.ground = {anchor.x + dir.x * r, anchor_ground_y, anchor.z + dir.y * r};
    // The channel leaves the cloud base up to a fifth of the base height
    // away horizontally.
    const double ca = unit(slot_key(seed, slot, 5U)) * static_cast<double>(k_two_pi);
    const float off = 0.2F * cloud_base_m * static_cast<float>(unit(slot_key(seed, slot, 6U)));
    s.cloud = {s.ground.x + off * static_cast<float>(std::cos(ca)), anchor_ground_y + cloud_base_m,
               s.ground.z + off * static_cast<float>(std::sin(ca))};
    s.distance_m = glm::length(s.ground - anchor);
    return s;
}

std::vector<LightningStrike> strikes_between(std::uint32_t seed, float amount, double t0, double t1,
                                             const glm::vec3& anchor, float anchor_ground_y,
                                             float cloud_base_m) {
    std::vector<LightningStrike> out;
    if (!(t1 > t0) || lightning_rate(amount) <= 0.0F) return out;
    const auto first = static_cast<std::int64_t>(std::ceil(t0 / k_lightning_slot_s));
    const auto last = static_cast<std::int64_t>(std::ceil(t1 / k_lightning_slot_s));
    for (std::int64_t k = first; k < last; ++k) {
        if (lightning_in_slot(seed, k, amount)) {
            out.push_back(make_strike(seed, k, static_cast<double>(k) * k_lightning_slot_s, anchor,
                                      anchor_ground_y, cloud_base_m));
        }
    }
    return out;
}

std::vector<BoltSegment> build_bolt(const LightningStrike& strike) {
    std::vector<BoltSegment> out;
    out.reserve(k_bolt_max_segments);
    Rng rng(splitmix(strike.seed));
    const float height = std::max(strike.cloud.y - strike.ground.y, 10.0F);
    // Segment length: ~1/60 of the channel's height (Reed & Wyvill walk
    // segments are a few metres to tens of metres).
    const float step = height / 60.0F;
    constexpr double k_sigma = 16.0 * 3.14159265358979 / 180.0;
    std::vector<Walk> walks{{strike.cloud, strike.ground, strike.ground.y, 2.0F, 1.0F, 0}};
    for (std::size_t w = 0; w < walks.size() && out.size() < k_bolt_max_segments; ++w) {
        const Walk walk = walks[w];
        glm::vec3 p = walk.start;
        for (int i = 0; i < 400 && out.size() < k_bolt_max_segments; ++i) {
            const glm::vec3 to_target = walk.target - p;
            const float remaining = glm::length(to_target);
            if (p.y <= walk.stop_y || remaining < 1e-3F) break;
            glm::vec3 d = perturb(to_target / remaining, k_sigma, rng);
            if (d.y > -0.2F) d = glm::normalize(glm::vec3(d.x, -0.2F, d.z)); // always descending
            const float len_draw = static_cast<float>(rng.next());
            float len = step * (0.5F + len_draw);
            const bool last = walk.depth == 0 && remaining < len * 1.5F;
            const glm::vec3 q = last ? walk.target : p + d * len;
            out.push_back({p, q, walk.width, walk.brightness, walk.depth});
            if (last) break;
            // Branching: more likely on the main channel, never past the
            // third order, each shorter and dimmer.
            const double branch_p = walk.depth == 0 ? 0.09 : 0.04;
            if (walk.depth < 3 && rng.next() < branch_p) {
                const float frac = 0.25F + 0.35F * static_cast<float>(rng.next());
                const float fall = (q.y - walk.stop_y) * frac;
                const glm::vec3 side = perturb(glm::normalize(glm::vec3(d.x, 0.0F, d.z) +
                                                              glm::vec3(0.0F, -0.6F, 0.0F)),
                                               0.6, rng);
                const glm::vec3 target = q + side * (fall * 1.6F) + glm::vec3(0.0F, -fall, 0.0F);
                walks.push_back({q, target, q.y - fall, walk.width * 0.55F,
                                 walk.brightness * 0.55F, walk.depth + 1});
            }
            p = q;
        }
    }
    return out;
}

float lightning_flash(const LightningStrike& strike, double t) {
    if (t < -0.06 || t > static_cast<double>(k_lightning_duration_s)) return 0.0F;
    if (t < 0.0) return static_cast<float>(0.08 * (1.0 + t / 0.06)); // stepped leader
    // Strokes: the first at t = 0 (amplitude 1), then 2-4 more.
    Rng rng(splitmix(static_cast<std::uint64_t>(strike.seed) ^ 0x5EEDULL));
    const double count_draw = rng.next();
    const int strokes = 3 + static_cast<int>(count_draw * 3.0);
    double at = 0.0;
    double amplitude = 1.0;
    double value = 0.0;
    for (int k = 0; k < strokes; ++k) {
        if (k > 0) {
            const double gap = rng.next();
            at += 0.04 + 0.06 * gap;
            const double amp = rng.next();
            amplitude = 0.35 + 0.45 * amp;
        }
        if (t >= at) value = std::max(value, amplitude * std::exp(-(t - at) / 0.03));
    }
    return static_cast<float>(std::clamp(std::max(value, static_cast<double>(lightning_glow(strike, t))),
                                         0.0, 1.0));
}

float lightning_glow(const LightningStrike& /*strike*/, double t) {
    if (t < 0.0 || t > static_cast<double>(k_lightning_duration_s)) return 0.0F;
    // A slower envelope of the lit cloud: up within 20 ms, down over ~0.3 s,
    // ending at zero at the flash's duration.
    const double rise = std::min(t / 0.02, 1.0);
    const double fall = std::exp(-t / 0.3) * (1.0 - t / static_cast<double>(k_lightning_duration_s));
    return static_cast<float>(0.45 * rise * fall);
}

float thunder_delay_s(float distance_m) {
    return std::max(distance_m, 0.0F) / k_speed_of_sound_m_s;
}

float thunder_gain(float distance_m) {
    const float d = std::max(distance_m, k_lightning_min_distance_m);
    // 1/r from the minimum distance, and ~0.5 dB / 100 m of air absorption
    // in the low frequencies thunder keeps at range.
    const float spread = k_lightning_min_distance_m / d;
    const float absorb = std::pow(10.0F, -0.005F * (d - k_lightning_min_distance_m) / 20.0F);
    return std::clamp(spread * absorb, 0.0F, 1.0F);
}

} // namespace engine::weather
