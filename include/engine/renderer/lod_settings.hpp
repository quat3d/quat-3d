#pragma once

// Tunable settings of instance levels of detail (ROADMAP R9.4.2; selection,
// hysteresis and crossfade in instance_lod.hpp). A POD with the valid range
// of every numeric field next to it, like shadow_ao_settings.hpp; the
// passes call sanitized() on whatever they are given.

#include <algorithm>
#include <array>
#include <cmath>

#include "engine/renderer/shadow_ao_settings.hpp"

namespace engine::renderer {

struct LodSettings {
    // Off: every instance draws its mesh's full detail (A/B profiling).
    bool  enabled = true;
    // Screen sizes (bounding diameter over the screen height) below which
    // LOD 1, 2 and 3 are used; descending (sanitized() enforces it). A level
    // past a mesh's last is clamped to its coarsest.
    float screen_threshold_1 = 0.25F;
    float screen_threshold_2 = 0.1F;
    float screen_threshold_3 = 0.04F;
    // Relative band around each threshold an instance must cross before it
    // changes level (against flip-flopping at a threshold).
    float hysteresis = 0.1F;
    // Frames a level change blends over with a dithered crossfade (camera
    // views); 0 = switch at once.
    int   crossfade_frames = 8;

    static constexpr FloatRange k_screen_threshold{0.0F, 4.0F};
    static constexpr FloatRange k_hysteresis{0.0F, 0.5F};
    static constexpr IntRange   k_crossfade_frames{0, 64};

    [[nodiscard]] std::array<float, 3> thresholds() const {
        return {screen_threshold_1, screen_threshold_2, screen_threshold_3};
    }

    [[nodiscard]] LodSettings sanitized() const {
        LodSettings s = *this;
        const auto finite = [](float v) { return std::isfinite(v) ? v : 0.0F; };
        s.screen_threshold_1 = k_screen_threshold.clamp(finite(screen_threshold_1));
        s.screen_threshold_2 =
            std::min(k_screen_threshold.clamp(finite(screen_threshold_2)), s.screen_threshold_1);
        s.screen_threshold_3 =
            std::min(k_screen_threshold.clamp(finite(screen_threshold_3)), s.screen_threshold_2);
        s.hysteresis = k_hysteresis.clamp(finite(hysteresis));
        s.crossfade_frames = k_crossfade_frames.clamp(crossfade_frames);
        return s;
    }
};

} // namespace engine::renderer
