#include "support/box_path_tracer.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace quat::test::gi {
namespace {

constexpr float k_pi = 3.14159265358979F;
constexpr float k_eps = 1e-4F; // m: ray origins leave the surface by this much

// PCG32 (O'Neill 2014): the same sequence on every standard library.
struct Rng {
    std::uint64_t state;
    explicit Rng(std::uint32_t seed) : state(0x853c49e6748fea9bULL + seed * 0x9E3779B97F4A7C15ULL) {}
    float next() {
        const std::uint64_t old = state;
        state = old * 6364136223846793005ULL + 1442695040888963407ULL;
        const auto xorshifted = static_cast<std::uint32_t>(((old >> 18U) ^ old) >> 27U);
        const auto rot = static_cast<std::uint32_t>(old >> 59U);
        const std::uint32_t r = (xorshifted >> rot) | (xorshifted << ((32U - rot) & 31U));
        return static_cast<float>(r >> 8U) * (1.0F / 16777216.0F);
    }
};

struct Hit {
    float     t = std::numeric_limits<float>::max();
    glm::vec3 normal{0.0F};
    int       box = -1;
};

// Nearest entry into any box along the ray (slab test). Rays start outside
// every box (offset off the surface they leave), so exits are not hits.
Hit intersect(const TracedScene& s, const glm::vec3& o, const glm::vec3& d) {
    Hit h;
    for (std::size_t b = 0; b < s.boxes.size(); ++b) {
        const TracedBox& box = s.boxes[b];
        float t_near = 0.0F;
        float t_far = h.t;
        int axis = -1;
        bool miss = false;
        for (int a = 0; a < 3; ++a) {
            if (std::abs(d[a]) < 1e-12F) {
                if (o[a] < box.lo[a] || o[a] > box.hi[a]) miss = true;
                continue;
            }
            const float inv = 1.0F / d[a];
            float t0 = (box.lo[a] - o[a]) * inv;
            float t1 = (box.hi[a] - o[a]) * inv;
            if (t0 > t1) std::swap(t0, t1);
            if (t0 > t_near) {
                t_near = t0;
                axis = a;
            }
            t_far = std::min(t_far, t1);
        }
        if (miss || axis < 0 || t_near > t_far || t_near >= h.t) continue;
        h.t = t_near;
        h.normal = glm::vec3(0.0F);
        h.normal[axis] = d[axis] > 0.0F ? -1.0F : 1.0F;
        h.box = static_cast<int>(b);
    }
    return h;
}

// Cosine-weighted direction around `n` (Malley: a uniform disk lifted).
glm::vec3 cosine_sample(const glm::vec3& n, Rng& rng) {
    const float r = std::sqrt(rng.next());
    const float phi = 2.0F * k_pi * rng.next();
    const glm::vec3 t = glm::normalize(std::abs(n.x) > 0.5F ? glm::cross(n, glm::vec3(0, 1, 0))
                                                            : glm::cross(n, glm::vec3(1, 0, 0)));
    const glm::vec3 b = glm::cross(n, t);
    const float z = std::sqrt(std::max(0.0F, 1.0F - r * r));
    return glm::normalize(t * (r * std::cos(phi)) + b * (r * std::sin(phi)) + n * z);
}

// Radiance arriving at `o` from direction `d`, excluding the direct sun
// (a delta light no ray hits).
glm::vec3 incoming(const TracedScene& s, glm::vec3 o, glm::vec3 d, Rng& rng) {
    glm::vec3 sum(0.0F);
    glm::vec3 throughput(1.0F);
    for (int depth = 0; depth < 64; ++depth) {
        const Hit h = intersect(s, o, d);
        if (h.box < 0) {
            sum += throughput * s.sky;
            break;
        }
        const glm::vec3 x = o + d * h.t + h.normal * k_eps;
        const glm::vec3 a = s.boxes[static_cast<std::size_t>(h.box)].albedo;
        // Lambertian: L = a / pi * E. Next-event estimation of the sun...
        const float ndotl = glm::dot(h.normal, s.sun_to);
        if (ndotl > 0.0F && intersect(s, x, s.sun_to).box < 0) {
            sum += throughput * a * s.sun_irradiance * (ndotl / k_pi);
        }
        // ...and the rest by a cosine-weighted bounce (the pdf cancels the
        // cosine and the 1 / pi).
        throughput *= a;
        if (depth >= 3) { // Russian roulette
            const float keep = std::min(0.95F, std::max(throughput.x, std::max(throughput.y, throughput.z)));
            if (rng.next() >= keep) break;
            throughput /= keep;
        }
        o = x;
        d = cosine_sample(h.normal, rng);
    }
    return sum;
}

} // namespace

SurfacePoint first_hit(const TracedScene& scene, const glm::vec3& origin, const glm::vec3& dir) {
    const Hit h = intersect(scene, origin, glm::normalize(dir));
    SurfacePoint s;
    if (h.box < 0) return s;
    s.position = origin + glm::normalize(dir) * h.t;
    s.normal = h.normal;
    s.box = h.box;
    return s;
}

glm::vec3 reference_indirect(const TracedScene& scene, const glm::vec3& p, const glm::vec3& n,
                             int paths, std::uint32_t seed) {
    Rng rng(seed);
    const glm::vec3 nn = glm::normalize(n);
    const glm::vec3 o = p + nn * k_eps;
    glm::vec3 sum(0.0F);
    for (int i = 0; i < paths; ++i) sum += incoming(scene, o, cosine_sample(nn, rng), rng);
    // Cosine-weighted mean radiance = E / pi.
    return sum / static_cast<float>(std::max(paths, 1));
}

} // namespace quat::test::gi
