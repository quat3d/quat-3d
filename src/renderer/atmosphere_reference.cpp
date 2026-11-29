#include "engine/renderer/atmosphere_reference.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace engine::renderer::atmosphere_ref {

namespace {

constexpr float k_pi = std::numbers::pi_v<float>;
constexpr float k_rg = atmosphere_ground_radius_km;
constexpr float k_rt = atmosphere_top_radius_km;

} // namespace

Medium sample_medium(const AtmosphereMediumGpu& a, float h_km) {
    const float rayleigh_density = std::exp(-h_km / std::max(a.rayleigh.w, 1e-3F));
    const float mie_density = std::exp(-h_km / std::max(a.mie.z, 1e-3F));
    const float ozone_density = std::max(0.0F, 1.0F - std::abs(h_km - 25.0F) / 15.0F);
    Medium m;
    m.rayleigh_scatter = glm::vec3(a.rayleigh) * rayleigh_density;
    m.mie_scatter = a.mie.x * mie_density;
    m.extinction = m.rayleigh_scatter + glm::vec3((a.mie.x + a.mie.y) * mie_density) +
                   glm::vec3(a.ozone) * ozone_density;
    return m;
}

float rayleigh_phase(float cos_theta) {
    return 3.0F / (16.0F * k_pi) * (1.0F + cos_theta * cos_theta);
}

float mie_phase(float cos_theta, float g) {
    const float g2 = g * g;
    const float num = 3.0F * (1.0F - g2) * (1.0F + cos_theta * cos_theta);
    const float den =
        8.0F * k_pi * (2.0F + g2) * std::pow(1.0F + g2 - 2.0F * g * cos_theta, 1.5F);
    return num / den;
}

float hg_phase(float cos_theta, float g) {
    const float g2 = g * g;
    return (1.0F - g2) /
           (4.0F * k_pi * std::pow(std::max(1.0F + g2 - 2.0F * g * cos_theta, 1e-6F), 1.5F));
}

bool intersects_ground(float r, float mu) {
    return mu < 0.0F && r * r * (mu * mu - 1.0F) + k_rg * k_rg >= 0.0F;
}

float distance_to_top(float r, float mu) {
    const float disc = r * r * (mu * mu - 1.0F) + k_rt * k_rt;
    return std::max(0.0F, -r * mu + std::sqrt(std::max(disc, 0.0F)));
}

glm::vec3 transmittance_to_top(const AtmosphereMediumGpu& a, float r, float mu, int steps) {
    // Double precision: thousands of samples of a 100 km path.
    const double d = distance_to_top(r, mu);
    const double dt = d / steps;
    glm::dvec3 depth(0.0);
    for (int i = 0; i < steps; ++i) {
        const double t = (i + 0.5) * dt;
        const double rt = std::sqrt(double(r) * r + t * t + 2.0 * r * t * mu);
        depth += glm::dvec3(sample_medium(a, static_cast<float>(rt - k_rg)).extinction) * dt;
    }
    return glm::vec3(glm::exp(-depth));
}

float height_fog_optical_depth(const glm::vec4& f, float y0, float dir_y, float t0, float t1) {
    if (f.x <= 0.0F || t1 <= t0) return 0.0F;
    const float d0 = f.x;
    const float k = f.y;
    const float b = f.z;
    const float ya = y0 + dir_y * t0;
    const float yb = y0 + dir_y * t1;
    const float dy = std::abs(yb - ya);
    const float len = t1 - t0;
    auto density = [&](float y) { return d0 * std::exp(-k * std::max(y - b, 0.0F)); };
    if (dy < 1e-3F) return density(0.5F * (ya + yb)) * len;
    const float lo = std::min(ya, yb);
    const float hi = std::max(ya, yb);
    const float below = std::max(std::min(hi, b) - lo, 0.0F) * d0;
    float above = 0.0F;
    if (hi > b) {
        const float a0 = std::max(lo, b) - b;
        const float a1 = hi - b;
        above = k * (a1 - a0) < 1e-4F ? d0 * (a1 - a0)
                                      : d0 * (std::exp(-k * a0) - std::exp(-k * a1)) / k;
    }
    return (below + above) * len / dy;
}

double fog_curved_height(double camera_y, double camera_r_km, double mu, double t) {
    const double r = camera_r_km * 1000.0;
    return camera_y + std::sqrt(r * r + t * t + 2.0 * r * t * mu) - r;
}

double height_fog_depth_curved(const glm::vec4& f, double camera_y, double camera_r_km, double mu,
                               double t0, double t1, int steps) {
    if (f.x <= 0.0F || t1 <= t0 || steps <= 0) return 0.0;
    const double dt = (t1 - t0) / steps;
    double tau = 0.0;
    for (int i = 0; i < steps; ++i) {
        const double y = fog_curved_height(camera_y, camera_r_km, mu, t0 + (i + 0.5) * dt);
        tau += double(f.x) * std::exp(-double(f.y) * std::max(y - double(f.z), 0.0)) * dt;
    }
    return tau;
}

glm::vec2 transmittance_uv(float r, float mu) {
    const float h = std::sqrt(k_rt * k_rt - k_rg * k_rg);
    const float rho = std::sqrt(std::max(r * r - k_rg * k_rg, 0.0F));
    const float d = distance_to_top(r, mu);
    const float d_min = k_rt - r;
    const float d_max = rho + h;
    return {(d - d_min) / std::max(d_max - d_min, 1e-6F), rho / h};
}

glm::vec2 multiscatter_uv(float r, float mu_sun) {
    return {mu_sun * 0.5F + 0.5F, (r - k_rg) / (k_rt - k_rg)};
}

float ap_depth_km(float w) { return aerial_perspective_max_km * w * w; }

glm::vec3 ap_view_ray(const glm::mat4& inv_view_proj, glm::vec2 uv) {
    const glm::vec2 ndc = uv * 2.0F - 1.0F;
    const glm::vec4 a = inv_view_proj * glm::vec4(ndc, 1.0F, 1.0F);
    const glm::vec4 b = inv_view_proj * glm::vec4(ndc, 0.5F, 1.0F);
    return glm::normalize(glm::vec3(a) / a.w - glm::vec3(b) / b.w);
}

LightField analytic_light_field(const AtmosphereMediumGpu& a) {
    LightField f;
    f.transmittance = [a](float r, float mu) { return transmittance_to_top(a, r, mu, 256); };
    f.multiscatter = [](float, float) { return glm::vec3(0.0F); };
    return f;
}

std::vector<ApValue> integrate_column(const ApFrameGpu& frame, const glm::vec3& dir,
                                      const LightField& light, int substeps) {
    const float r0 = std::clamp(frame.view.x, k_rg + 1e-4F, k_rt - 1e-4F);
    const glm::vec3 origin(0.0F, r0, 0.0F);
    const float cam_y = frame.view.y;
    const float fog_start_m = frame.view.z;
    const bool fog_on = frame.view.w > 0.5F && frame.height_fog.x > 0.0F;
    const float g = frame.medium.mie.w;
    const glm::vec4 lights[2] = {frame.sun, frame.moon};
    const glm::vec3 albedo(frame.fog_albedo);

    std::vector<ApValue> out;
    out.reserve(aerial_perspective_slices);
    glm::dvec3 lum(0.0);
    glm::dvec3 trans(1.0);
    double t = 0.0;
    for (std::uint32_t k = 0; k < aerial_perspective_slices; ++k) {
        const double t_end =
            ap_depth_km((static_cast<float>(k) + 0.5F) / static_cast<float>(aerial_perspective_slices));
        const double dt = (t_end - t) / substeps;
        for (int s = 0; s < substeps; ++s) {
            const glm::vec3 pos = origin + dir * static_cast<float>(t + dt * 0.5);
            const float r = std::clamp(glm::length(pos), k_rg + 1e-4F, k_rt);
            const Medium m = sample_medium(frame.medium, r - k_rg);
            glm::vec3 src(0.0F);
            for (const glm::vec4& l : lights) {
                if (l.w <= 0.0F) continue;
                const glm::vec3 to(l);
                const float mu = glm::dot(pos, to) / glm::length(pos);
                const float cos_theta = glm::dot(dir, to);
                const glm::vec3 beam =
                    intersects_ground(r, mu) ? glm::vec3(0.0F) : light.transmittance(r, mu) * l.w;
                const glm::vec3 multi = light.multiscatter(r, mu) * l.w;
                src += m.rayleigh_scatter * rayleigh_phase(cos_theta) * beam +
                       m.mie_scatter * mie_phase(cos_theta, g) * beam +
                       (m.rayleigh_scatter + m.mie_scatter) * multi;
            }
            glm::vec3 ext = m.extinction;
            if (fog_on) {
                const float t0_m = std::max(static_cast<float>(t * 1000.0), fog_start_m);
                const float t1_m = static_cast<float>((t + dt) * 1000.0);
                // On the curved planet (#222), by quadrature within the step.
                const float tau = static_cast<float>(
                    height_fog_depth_curved(frame.height_fog, cam_y, r0, dir.y, t0_m, t1_m, 16));
                if (tau > 0.0F) {
                    // Lit as FogPass lights it: the directional light
                    // (frame.fog_sun, through the transmittance here) and
                    // the flat ambient (the reference has no IBL cube).
                    const glm::vec3 to(frame.sun);
                    const float mu = glm::dot(pos, to) / glm::length(pos);
                    const glm::vec3 beam =
                        intersects_ground(r, mu) ? glm::vec3(0.0F) : light.transmittance(r, mu);
                    const glm::vec3 fog_light =
                        glm::vec3(frame.fog_sun) * beam * hg_phase(glm::dot(dir, to), frame.height_fog.w) +
                        glm::vec3(frame.fog_ambient);
                    const float sigma = static_cast<float>(tau / dt);
                    src += albedo * sigma * fog_light;
                    ext += sigma;
                }
            }
            // Energy-conserving step (Hillaire 2015): the source integrated
            // against the step's own extinction.
            const glm::dvec3 e(ext);
            const glm::dvec3 step_trans = glm::exp(-e * dt);
            const glm::dvec3 src_d(src);
            lum += trans * (src_d - src_d * step_trans) / glm::max(e, glm::dvec3(1e-6));
            trans *= step_trans;
            t += dt;
        }
        out.push_back({glm::vec3(lum), glm::vec3(trans)});
    }
    return out;
}

glm::vec3 integrate_sky_ray(const AtmosphereMediumGpu& a, float r, const glm::vec3& dir,
                            const glm::vec3& sun_to, const LightField& light, int steps) {
    const float mu = dir.y;
    const bool ground = intersects_ground(r, mu);
    const float disc = r * r * (mu * mu - 1.0F) + k_rg * k_rg;
    const double len = ground ? -r * mu - std::sqrt(std::max(disc, 0.0F)) : distance_to_top(r, mu);
    const double dt = len / steps;
    const float cos_theta = glm::dot(dir, sun_to);
    const float g = a.mie.w;
    const glm::vec3 origin(0.0F, r, 0.0F);
    glm::dvec3 lum(0.0);
    glm::dvec3 trans(1.0);
    for (int i = 0; i < steps; ++i) {
        const glm::vec3 pos = origin + dir * static_cast<float>((i + 0.5) * dt);
        const float rt = std::clamp(glm::length(pos), k_rg + 1e-4F, k_rt);
        const Medium m = sample_medium(a, rt - k_rg);
        const float mu_sun = std::clamp(glm::dot(pos, sun_to) / glm::length(pos), -1.0F, 1.0F);
        const glm::vec3 beam =
            intersects_ground(rt, mu_sun) ? glm::vec3(0.0F) : light.transmittance(rt, mu_sun);
        const glm::vec3 multi = light.multiscatter(rt, mu_sun);
        const glm::vec3 src = m.rayleigh_scatter * rayleigh_phase(cos_theta) * beam +
                              m.mie_scatter * mie_phase(cos_theta, g) * beam +
                              (m.rayleigh_scatter + m.mie_scatter) * multi;
        const glm::dvec3 e(m.extinction);
        const glm::dvec3 st = glm::exp(-e * dt);
        lum += trans * (glm::dvec3(src) - glm::dvec3(src) * st) / glm::max(e, glm::dvec3(1e-9));
        trans *= st;
    }
    if (ground) {
        // Lit where the ray lands: the sun's zenith at the ground point.
        const glm::vec3 hit = origin + dir * static_cast<float>(len);
        const float mu_sun = std::clamp(glm::dot(hit, sun_to) / glm::length(hit), -1.0F, 1.0F);
        glm::vec3 e = mu_sun > 0.0F ? light.transmittance(k_rg + 1e-3F, mu_sun) * mu_sun
                                    : glm::vec3(0.0F);
        if (light.sky_irradiance) e += light.sky_irradiance(mu_sun);
        lum += trans * glm::dvec3(e * glm::vec3(a.ground) / k_pi);
    }
    return glm::vec3(lum);
}

} // namespace engine::renderer::atmosphere_ref
