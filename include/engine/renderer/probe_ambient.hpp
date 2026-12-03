#pragma once

// The radiance cache's per-probe ambient term (R15.2): each probe's mean
// incident radiance over the sphere (the L0 term of its radiance), which
// participating media (froxel fog, particles) read where a surface would read
// the octahedral irradiance. CPU reference of gi_probe_blend.slang's
// blend_ambient and of lib/gi_lookup.slang's media lookup; see that module
// for the technique and its references (Hillaire 2015, Hooker 2016).

#include <optional>
#include <span>

#include <glm/glm.hpp>

#include "engine/renderer/probe_grid.hpp"

namespace engine::renderer {

// One probe's rays this frame (rgb radiance, a hit distance: negative for a
// back face, PROBE_UNTRACED for a ray an inactive probe skipped), in ray
// order: rgb the mean radiance of the rays that did not hit a back face,
// a the share of traced rays that did not. Nothing when no ray was traced.
// Sums in ray order in float, as the shader does.
[[nodiscard]] std::optional<glm::vec4> probe_ambient_from_rays(std::span<const glm::vec4> rays);

// The rays' value folded into the probe's history: taken outright on a
// restart, else lerp(result, previous, h) with DDGI's hysteresis `h`
// (GpuProbeVolume::blend.x) lowered by 0.15 for a change beyond a quarter of
// the previous value (Majercik et al. 2021, sec. 4).
[[nodiscard]] glm::vec4 blend_probe_ambient(const glm::vec4& previous, const glm::vec4& result,
                                            float hysteresis, bool restart);

// A read-back ambient image (gi_ambient_format, one texel per probe in the
// probe-data layout: probe_tile), row-major, `width` texels per row.
struct ProbeAmbientImage {
    std::span<const glm::vec4> texels;
    int                        width = 0;
};

// One level's mean radiance at `position` (rgb) and the sum of the weights
// behind it (a): the eight lattice probes around it, trilinear, each weighted
// by its open share. Mirrors probe_ambient_level in lib/gi_lookup.slang.
[[nodiscard]] glm::vec4 probe_ambient_level(const GpuProbeVolume& c, const ProbeAmbientImage& image,
                                            int level, const glm::vec3& position);

// The cache's mean radiance at `position` (rgb) and its coverage (a), the
// levels blended as ProbeVolumeCache.irradiance() does. Mirrors probe_ambient
// in lib/gi_lookup.slang.
[[nodiscard]] glm::vec4 probe_ambient(const GpuProbeVolume& c, const ProbeAmbientImage& image,
                                      const glm::vec3& position);

// How much cascade `level` covers `position` (probe_level_coverage in
// lib/probe_volume.slang).
[[nodiscard]] float probe_level_coverage(const GpuProbeVolume& c, int level,
                                         const glm::vec3& position);

} // namespace engine::renderer
