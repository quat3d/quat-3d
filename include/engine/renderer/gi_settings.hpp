#pragma once

// Tunable settings of the diffuse global illumination (ROADMAP R15): the
// world-space radiance cache the lighting pass reads indirect diffuse light
// from. Tier 0 (R15.1) is a camera-centred irradiance probe volume in the
// style of DDGI (Majercik et al. 2019, 2021) traced against a voxel scene
// (probe_volume.hpp, voxel_scene.hpp). The `gi` group of A8's RenderSettings
// (render_settings.hpp), whose descriptor table drives the editor panel,
// render.settings.* and scene files.

#include "engine/renderer/shadow_ao_settings.hpp" // FloatRange, IntRange

namespace engine::renderer {

struct GiSettings {
    // Off by default: one full probe update traces probes x rays voxel
    // marches per frame (3 x 2048 x 160 at the defaults), which a desktop GPU
    // should run in a few milliseconds but which takes most of a frame on a
    // software rasteriser; scenes that want bounced light turn it on.
    bool  enabled = false;
    // Distance between neighbouring probes. A per-scene setting (#442): keep
    // at least four probe rows between floor and ceiling, i.e. a spacing of
    // at most a quarter of the free height (a 4 m room wants 1 m or less;
    // assets/scenes/gi_room.json uses 0.75 m with 32 x 16 x 32 probes and 256
    // rays, about 2.8 times the default settings' GI cost on lavapipe). Coarser
    // probes read up to 1.2 to 1.9 times too bright between them in small
    // rooms; gi_spacing_advice.hpp warns once when a scene breaks the rule.
    float probe_spacing_m = 1.5F;
    int   probes_xz = 16;         // probes along x and z (the volume follows the camera)
    int   probes_y = 8;           // probes along y
    int   rays_per_probe = 128;   // rays traced from every probe each frame
    // Cascade levels: each doubles the spacing and the covered extent
    // (16 x 1.5 m probes: 24, 48, 96 m across).
    int   cascades = 3;
    // Share of a probe's previous value kept each frame (DDGI's hysteresis):
    // higher converges slower with less noise.
    float hysteresis = 0.97F;
    // Amortised updates: each frame traces and blends 1 / update_period of
    // the probes (interleaved, round robin), so every probe updates once
    // every update_period frames; probes without history (scrolled in, a
    // restart) update at once. The per-update hysteresis is
    // hysteresis^update_period, so the light follows changes as fast (in
    // frames) as with every probe updating, with fewer rays averaged.
    int   update_period = 4;
    float intensity = 1.0F; // multiplies the indirect diffuse light
    // Shading-point offsets before the probe lookup, in probe spacings:
    // along the surface normal and toward the viewer (DDGI's surface bias).
    // The normal bias must exceed the tier-0 tracer's hit-distance error
    // (up to half a voxel, a sixth of a spacing): below it, floor points
    // under a probe relocated just above the floor read as occluded and show
    // dark marks (gi-room, PR #285).
    float normal_bias = 0.25F;
    float view_bias = 0.3F;
    // Move probes out of geometry and away from nearby walls (Majercik 2021).
    bool  relocation = true;
    // Switch off probes inside geometry (all rays hit back faces).
    bool  classification = true;

    static constexpr FloatRange k_spacing_m{0.25F, 8.0F};
    static constexpr IntRange   k_probes_xz{4, 32};
    static constexpr IntRange   k_probes_y{2, 16};
    static constexpr IntRange   k_rays{32, 256};
    static constexpr IntRange   k_cascades{1, 3};
    static constexpr FloatRange k_hysteresis{0.5F, 0.995F};
    static constexpr IntRange   k_update_period{1, 8};
    static constexpr FloatRange k_intensity{0.0F, 4.0F};
    static constexpr FloatRange k_bias{0.0F, 1.0F};

    [[nodiscard]] constexpr GiSettings sanitized() const {
        GiSettings s = *this;
        s.probe_spacing_m = k_spacing_m.clamp(probe_spacing_m);
        s.probes_xz = k_probes_xz.clamp(probes_xz);
        s.probes_y = k_probes_y.clamp(probes_y);
        s.rays_per_probe = k_rays.clamp(rays_per_probe);
        s.cascades = k_cascades.clamp(cascades);
        s.hysteresis = k_hysteresis.clamp(hysteresis);
        s.update_period = k_update_period.clamp(update_period);
        s.intensity = k_intensity.clamp(intensity);
        s.normal_bias = k_bias.clamp(normal_bias);
        s.view_bias = k_bias.clamp(view_bias);
        return s;
    }
};

} // namespace engine::renderer
