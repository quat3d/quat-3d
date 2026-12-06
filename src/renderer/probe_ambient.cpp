#include "engine/renderer/probe_ambient.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace engine::renderer {

namespace {

// PROBE_UNTRACED in lib/probe_volume.slang.
constexpr float k_untraced = -1.0e30F;
// CHANGE_THRESHOLD in gi_probe_blend.slang.
constexpr float k_change_threshold = 0.25F;

[[nodiscard]] int euclid_mod(int a, int n) {
    const int m = a % n;
    return m < 0 ? m + n : m;
}

[[nodiscard]] glm::vec3 lattice_position(const GpuProbeVolume& c, int level,
                                         const glm::ivec3& local) {
    const GpuProbeLevel& lv = c.levels[static_cast<std::size_t>(level)];
    return glm::vec3(glm::ivec3(lv.base) + local) * lv.spacing.x;
}

[[nodiscard]] float max3(const glm::vec3& v) { return std::max(v.x, std::max(v.y, v.z)); }

} // namespace

std::optional<glm::vec4> probe_ambient_from_rays(std::span<const glm::vec4> rays) {
    glm::vec3     sum{0.0F};
    std::uint32_t traced = 0;
    std::uint32_t open = 0;
    for (const glm::vec4& r : rays) {
        if (r.a <= 0.5F * k_untraced) continue;
        ++traced;
        if (r.a < 0.0F) continue;
        ++open;
        sum += glm::vec3(r);
    }
    if (traced == 0) return std::nullopt;
    const glm::vec3 mean = open > 0 ? sum / static_cast<float>(open) : glm::vec3(0.0F);
    return glm::vec4(mean, static_cast<float>(open) / static_cast<float>(traced));
}

glm::vec4 blend_probe_ambient(const glm::vec4& previous, const glm::vec4& result, float hysteresis,
                              bool restart) {
    if (restart) return result;
    float h = hysteresis;
    const glm::vec3 delta = glm::abs(glm::vec3(result) - glm::vec3(previous));
    const float scale = std::max(max3(glm::vec3(previous)), 0.05F);
    if (max3(delta) > k_change_threshold * scale) h = std::max(0.0F, h - 0.15F);
    return glm::mix(result, previous, h);
}

float probe_level_coverage(const GpuProbeVolume& c, int level, const glm::vec3& position) {
    if (c.blend.y < 0.5F || level >= c.info.x) return 0.0F;
    const glm::vec3 lo = lattice_position(c, level, glm::ivec3(0));
    const glm::vec3 hi = lattice_position(c, level, glm::ivec3(c.counts) - 1);
    const glm::vec3 inside = glm::min(position - lo, hi - position);
    const float fade = std::max(c.levels[static_cast<std::size_t>(level)].spacing.w, 1e-3F);
    return std::clamp(std::min(inside.x, std::min(inside.y, inside.z)) / fade, 0.0F, 1.0F);
}

glm::vec2 sample_moments(const ProbeMomentAtlas& atlas, const glm::vec2& uv) {
    const glm::vec2 x = uv * glm::vec2(atlas.width, atlas.height) - 0.5F;
    const glm::vec2 f = glm::floor(x);
    const glm::vec2 t = x - f;
    const auto at = [&](int i, int j) {
        const int cx = std::clamp(i, 0, atlas.width - 1);
        const int cy = std::clamp(j, 0, atlas.height - 1);
        return atlas.texels[static_cast<std::size_t>(cy) * static_cast<std::size_t>(atlas.width) +
                            static_cast<std::size_t>(cx)];
    };
    const int i = static_cast<int>(f.x);
    const int j = static_cast<int>(f.y);
    const glm::vec2 a = glm::mix(at(i, j), at(i + 1, j), t.x);
    const glm::vec2 b = glm::mix(at(i, j + 1), at(i + 1, j + 1), t.x);
    return glm::mix(a, b, t.y);
}

// The visibility term's two constants, as lib/probe_volume.slang names them.
constexpr float probe_visibility_spread_of_mean = 0.3F;
constexpr float probe_visibility_bleed_amount = 0.5F;

float probe_chebyshev(const GpuProbeVolume& c, int level, float dist, const glm::vec2& moments) {
    if (dist <= moments.x) return 1.0F;
    const float error = c.blend.z * c.levels[static_cast<std::size_t>(level)].spacing.x;
    // Mirrors lib/probe_volume.slang (its comment has the reasoning and the
    // numbers): the spread of a lobe's hits capped at 0.3 of their mean
    // (#504), never below the tracer's error.
    const float spread = std::max(probe_visibility_spread_of_mean * moments.x, error);
    const float variance =
        std::clamp(std::abs(moments.x * moments.x - moments.y), error * error, spread * spread);
    const float d = dist - moments.x;
    float chebyshev = variance / (variance + d * d);
    // Light-bleeding reduction, as lib/probe_volume.slang (Lauritzen, GPU Gems 3
    // ch. 8, sec. 8.4.3).
    chebyshev = std::clamp((chebyshev - probe_visibility_bleed_amount) /
                               (1.0F - probe_visibility_bleed_amount),
                           0.0F, 1.0F);
    return std::max(chebyshev * chebyshev * chebyshev, 0.0F);
}

float probe_crush(float weight) {
    constexpr float crush = 0.2F;
    return weight < crush ? weight * (weight * weight / (crush * crush)) : weight;
}

glm::vec4 probe_ambient_level(const GpuProbeVolume& c, const ProbeMediaImages& m, int level,
                              const glm::vec3& position) {
    const GpuProbeLevel& lv = c.levels[static_cast<std::size_t>(level)];
    const glm::ivec3 counts(c.counts);
    const glm::vec3 rel = (position - lattice_position(c, level, glm::ivec3(0))) / lv.spacing.x;
    const glm::ivec3 base = glm::clamp(glm::ivec3(glm::floor(rel)), glm::ivec3(0), counts - 1);
    const glm::vec3 alpha = glm::clamp(rel - glm::vec3(base), 0.0F, 1.0F);
    const int n = c.atlas.y; // the moment tiles' interior
    const glm::vec2 atlas_size(m.moments.width, m.moments.height);
    const auto texel = [](const ProbeAmbientImage& img, const glm::ivec2& tile) {
        return img.texels[static_cast<std::size_t>(tile.y) * static_cast<std::size_t>(img.width) +
                          static_cast<std::size_t>(tile.x)];
    };
    glm::vec3 sum{0.0F};
    float     weights = 0.0F;
    for (int i = 0; i < 8; ++i) {
        const glm::ivec3 offset(i & 1, (i >> 1) & 1, (i >> 2) & 1);
        const glm::ivec3 local = glm::clamp(base + offset, glm::ivec3(0), counts - 1);
        const glm::ivec3 lattice = glm::ivec3(lv.base) + local;
        const glm::ivec3 slot(euclid_mod(lattice.x, counts.x), euclid_mod(lattice.y, counts.y),
                              euclid_mod(lattice.z, counts.z));
        const glm::ivec2 tile = probe_tile(counts, slot, level);
        const glm::vec4 v = texel(m.ambient, tile);
        const glm::vec4 data = texel(m.probe_data, tile);
        const glm::vec3 probe = lattice_position(c, level, local) + glm::vec3(data) * lv.spacing.x;
        const glm::vec3 to_point = position - probe;
        const float dist = glm::length(to_point);
        const glm::vec3 dir = dist > 1e-4F ? to_point / dist : glm::vec3(0.0F, 1.0F, 0.0F);
        // probe_atlas_uv in lib/probe_volume.slang.
        const glm::vec2 oct = oct_encode(dir);
        const glm::vec2 at = glm::vec2(tile * (n + 2)) + 1.0F + (oct * 0.5F + 0.5F) * static_cast<float>(n);
        const glm::vec2 moments = sample_moments(m.moments, at / atlas_size);
        float w = probe_crush(
            std::max(1e-6F, std::max(0.05F, probe_chebyshev(c, level, dist, moments))));
        const glm::vec3 t = glm::max(glm::vec3(0.001F), glm::mix(1.0F - alpha, alpha, glm::vec3(offset)));
        w *= t.x * t.y * t.z * v.a;
        sum += w * glm::vec3(v);
        weights += w;
    }
    return {weights > 1e-6F ? sum / weights : glm::vec3(0.0F), weights};
}

glm::vec4 probe_ambient(const GpuProbeVolume& c, const ProbeMediaImages& m,
                        const glm::vec3& position) {
    glm::vec3 sum{0.0F};
    float     remaining = 1.0F;
    for (int l = 0; l < c.info.x && remaining > 1e-3F; ++l) {
        const float coverage = probe_level_coverage(c, l, position);
        if (coverage <= 0.0F) continue;
        sum += remaining * coverage * glm::vec3(probe_ambient_level(c, m, l, position));
        remaining *= 1.0F - coverage;
    }
    const float covered = 1.0F - remaining;
    return {covered > 1e-4F ? sum / covered : glm::vec3(0.0F), covered};
}

} // namespace engine::renderer
