#pragma once

// CPU mirror of the aerial perspective volume (atmos_aerial.slang, R13.3;
// Hillaire 2020 sec. 5.3), for tests: the same slices and sub-steps, the
// same medium (lib/atmosphere.slang sample_medium), and the atmosphere's
// transmittance and multiple-scattering LUTs read back from the device and
// sampled bilinearly here, so only the volume's own arithmetic is checked.
// Doubles throughout: the GPU's float32 differs from it by ~1e-6.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

namespace quat::test::aerial {

inline constexpr double k_ground = 6360.0; // km, ATMOS_GROUND_RADIUS
inline constexpr double k_top = 6460.0;    // km, ATMOS_TOP_RADIUS
inline constexpr double k_view = 6360.2;   // km, ATMOS_VIEW_HEIGHT
inline constexpr double k_pi = 3.14159265358979;
inline constexpr std::uint32_t k_size = 32;   // AP_SIZE
inline constexpr std::uint32_t k_slices = 32; // AP_SLICES
inline constexpr double k_max_km = 96.0;      // AP_MAX_KM

using dvec3 = glm::dvec3;

struct Medium {
    dvec3  rayleigh{0.0};
    double mie = 0.0;
    dvec3  extinction{0.0};
};

[[nodiscard]] inline Medium sample_medium(double h) {
    const dvec3  rayleigh_scatter{0.005802, 0.013558, 0.033100};
    const double mie_scatter = 0.003996;
    const double mie_absorb = 0.004440;
    const dvec3  ozone_absorb{0.000650, 0.001881, 0.000085};
    const double rd = std::exp(-h / 8.0);
    const double md = std::exp(-h / 1.2);
    const double od = std::max(0.0, 1.0 - std::abs(h - 25.0) / 15.0);
    Medium m;
    m.rayleigh = rayleigh_scatter * rd;
    m.mie = mie_scatter * md;
    m.extinction = m.rayleigh + dvec3((mie_scatter + mie_absorb) * md) + ozone_absorb * od;
    return m;
}

[[nodiscard]] inline double rayleigh_phase(double c) {
    return 3.0 / (16.0 * k_pi) * (1.0 + c * c);
}

[[nodiscard]] inline double mie_phase(double c) {
    const double g = 0.8;
    const double g2 = g * g;
    return 3.0 * (1.0 - g2) * (1.0 + c * c) /
           (8.0 * k_pi * (2.0 + g2) * std::pow(1.0 + g2 - 2.0 * g * c, 1.5));
}

// A read-back RGBA LUT sampled as a bilinear, clamp-to-edge sampler does.
struct Lut {
    std::vector<glm::vec4> texels;
    std::uint32_t          width = 0;
    std::uint32_t          height = 0;

    [[nodiscard]] dvec3 at(int x, int y) const {
        x = std::clamp(x, 0, static_cast<int>(width) - 1);
        y = std::clamp(y, 0, static_cast<int>(height) - 1);
        return dvec3(glm::vec3(texels[static_cast<std::size_t>(y) * width + x]));
    }
    [[nodiscard]] dvec3 sample(double u, double v) const {
        const double x = u * width - 0.5;
        const double y = v * height - 0.5;
        const int    x0 = static_cast<int>(std::floor(x));
        const int    y0 = static_cast<int>(std::floor(y));
        const double fx = x - x0;
        const double fy = y - y0;
        return glm::mix(glm::mix(at(x0, y0), at(x0 + 1, y0), fx),
                        glm::mix(at(x0, y0 + 1), at(x0 + 1, y0 + 1), fx), fy);
    }
};

[[nodiscard]] inline bool intersects_ground(double r, double mu) {
    return mu < 0.0 && r * r * (mu * mu - 1.0) + k_ground * k_ground >= 0.0;
}

[[nodiscard]] inline dvec3 transmittance(const Lut& lut, double r, double mu) {
    if (intersects_ground(r, mu)) return dvec3(0.0);
    const double h = std::sqrt(k_top * k_top - k_ground * k_ground);
    const double rho = std::sqrt(std::max(r * r - k_ground * k_ground, 0.0));
    const double disc = r * r * (mu * mu - 1.0) + k_top * k_top;
    const double d = std::max(0.0, -r * mu + std::sqrt(std::max(disc, 0.0)));
    const double d_min = k_top - r;
    const double d_max = rho + h;
    return lut.sample((d - d_min) / std::max(d_max - d_min, 1e-6), rho / h);
}

[[nodiscard]] inline dvec3 multiscatter(const Lut& lut, double r, double mu) {
    return lut.sample(mu * 0.5 + 0.5, (r - k_ground) / (k_top - k_ground));
}

// One light's in-scattered radiance per unit length at `pos` (km, planet
// centred): light_scattering in atmos_aerial.slang.
[[nodiscard]] inline dvec3 light_scattering(const Lut& trans_lut, const Lut& ms_lut,
                                            const dvec3& pos, const dvec3& to_light,
                                            double irradiance, double cos_theta,
                                            const Medium& m) {
    if (irradiance <= 0.0) return dvec3(0.0);
    const double r = glm::length(pos);
    const double mu = glm::dot(pos, to_light) / r;
    const dvec3  phased = m.rayleigh * rayleigh_phase(cos_theta) + dvec3(m.mie * mie_phase(cos_theta));
    const dvec3  total = m.rayleigh + dvec3(m.mie);
    return irradiance * (phased * transmittance(trans_lut, r, mu) + total * multiscatter(ms_lut, r, mu));
}

// The volume's AP_SLICES texels along unit view direction `dir`, for a sun
// toward `sun_to` with extra-atmospheric irradiance `sun` (no moon):
// rgb in-scattering, a mean transmittance.
[[nodiscard]] inline std::vector<glm::dvec4> march(const Lut& trans_lut, const Lut& ms_lut,
                                                   const dvec3& dir, const dvec3& sun_to,
                                                   double sun) {
    std::vector<glm::dvec4> out;
    out.reserve(k_slices);
    const dvec3  origin{0.0, k_view, 0.0};
    const double cos_sun = glm::dot(dir, sun_to);
    dvec3        lum(0.0);
    dvec3        trans(1.0);
    double       t = 0.0;
    for (std::uint32_t k = 0; k < k_slices; ++k) {
        const double w = (k + 0.5) / k_slices;
        const double t_end = k_max_km * w * w;
        const double dt = (t_end - t) * 0.5;
        for (int s = 0; s < 2; ++s) {
            const dvec3  pos = origin + dir * (t + dt * 0.5);
            const double r = std::clamp(glm::length(pos), k_ground + 1e-4, k_top);
            const Medium m = sample_medium(r - k_ground);
            const dvec3  sc = light_scattering(trans_lut, ms_lut, pos, sun_to, sun, cos_sun, m);
            const dvec3  step = glm::exp(-m.extinction * dt);
            lum += trans * (sc - sc * step) / glm::max(m.extinction, dvec3(1e-6));
            trans *= step;
            t += dt;
        }
        out.emplace_back(lum, (trans.x + trans.y + trans.z) / 3.0);
    }
    return out;
}

// The volume read back (k_size x k_size x k_slices) sampled at screen uv and
// distance `km`, as sample_aerial_perspective does: trilinear, clamped, with
// the fade to "no atmosphere" in front of the first slice centre.
[[nodiscard]] inline glm::dvec4 sample_volume(const std::vector<glm::vec4>& v, double u, double vv,
                                              double km) {
    const double w = std::sqrt(std::clamp(km / k_max_km, 0.0, 1.0));
    auto at = [&](int x, int y, int z) {
        x = std::clamp(x, 0, static_cast<int>(k_size) - 1);
        y = std::clamp(y, 0, static_cast<int>(k_size) - 1);
        z = std::clamp(z, 0, static_cast<int>(k_slices) - 1);
        return glm::dvec4(v[(static_cast<std::size_t>(z) * k_size + y) * k_size + x]);
    };
    const double x = u * k_size - 0.5;
    const double y = vv * k_size - 0.5;
    const double z = w * k_slices - 0.5;
    const int    x0 = static_cast<int>(std::floor(x));
    const int    y0 = static_cast<int>(std::floor(y));
    const int    z0 = static_cast<int>(std::floor(z));
    const double fx = x - x0;
    const double fy = y - y0;
    const double fz = z - z0;
    auto plane = [&](int zz) {
        return glm::mix(glm::mix(at(x0, y0, zz), at(x0 + 1, y0, zz), fx),
                        glm::mix(at(x0, y0 + 1, zz), at(x0 + 1, y0 + 1, zz), fx), fy);
    };
    glm::dvec4 s = glm::mix(plane(z0), plane(z0 + 1), fz);
    const double w0 = 0.5 / k_slices;
    if (w < w0) {
        const double f = std::clamp(km / (k_max_km * w0 * w0), 0.0, 1.0);
        s = glm::mix(glm::dvec4(0.0, 0.0, 0.0, 1.0), s, f);
    }
    return s;
}

} // namespace quat::test::aerial
