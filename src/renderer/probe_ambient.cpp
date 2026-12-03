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

glm::vec4 probe_ambient_level(const GpuProbeVolume& c, const ProbeAmbientImage& image, int level,
                              const glm::vec3& position) {
    const GpuProbeLevel& lv = c.levels[static_cast<std::size_t>(level)];
    const glm::ivec3 counts(c.counts);
    const glm::vec3 rel = (position - lattice_position(c, level, glm::ivec3(0))) / lv.spacing.x;
    const glm::ivec3 base = glm::clamp(glm::ivec3(glm::floor(rel)), glm::ivec3(0), counts - 1);
    const glm::vec3 alpha = glm::clamp(rel - glm::vec3(base), 0.0F, 1.0F);
    glm::vec3 sum{0.0F};
    float     weights = 0.0F;
    for (int i = 0; i < 8; ++i) {
        const glm::ivec3 offset(i & 1, (i >> 1) & 1, (i >> 2) & 1);
        const glm::ivec3 local = glm::clamp(base + offset, glm::ivec3(0), counts - 1);
        const glm::ivec3 lattice = glm::ivec3(lv.base) + local;
        const glm::ivec3 slot(euclid_mod(lattice.x, counts.x), euclid_mod(lattice.y, counts.y),
                              euclid_mod(lattice.z, counts.z));
        const glm::ivec2 tile = probe_tile(counts, slot, level);
        const glm::vec4 v =
            image.texels[static_cast<std::size_t>(tile.y) * static_cast<std::size_t>(image.width) +
                         static_cast<std::size_t>(tile.x)];
        const glm::vec3 t = glm::mix(1.0F - alpha, alpha, glm::vec3(offset));
        const float w = t.x * t.y * t.z * v.a;
        sum += w * glm::vec3(v);
        weights += w;
    }
    return {weights > 1e-6F ? sum / weights : glm::vec3(0.0F), weights};
}

glm::vec4 probe_ambient(const GpuProbeVolume& c, const ProbeAmbientImage& image,
                        const glm::vec3& position) {
    glm::vec3 sum{0.0F};
    float     remaining = 1.0F;
    for (int l = 0; l < c.info.x && remaining > 1e-3F; ++l) {
        const float coverage = probe_level_coverage(c, l, position);
        if (coverage <= 0.0F) continue;
        sum += remaining * coverage * glm::vec3(probe_ambient_level(c, image, l, position));
        remaining *= 1.0F - coverage;
    }
    const float covered = 1.0F - remaining;
    return {covered > 1e-4F ? sum / covered : glm::vec3(0.0F), covered};
}

} // namespace engine::renderer
