#pragma once

// Automatic probe spacing for the tier-0 GI (R15, #442). The radiance cache
// is only as good as the probes between a floor and its ceiling: with fewer
// than about five rows of probes across the free height, irradiance falls
// off toward corners and wall tops faster than the probes resolve and the
// cache reads up to 1.2 to 1.9 times the path-traced light (#442's
// measurements; 0.75 m probes in gi-room's 4 m height read 1.05 to 1.31).
// The lattice itself is DDGI's (Majercik et al. 2019, JCGT 8(2); probe
// relocation and classification, Majercik et al. 2021, JCGT 10(2)); choosing
// its spacing from the free height is the engine's own rule, measured on
// gi-room against tests/support/box_path_tracer.
//
// `gi.probe_spacing_m` 0 (the default) means auto: the spacing is picked from
// the frame's opaque draws, the same ones the voxel scene is built from.
// Any other value is a manual override and is used as is.
//
//  * Free height is measured over a neighbourhood around the camera (a grid
//    of columns), not one column, and the median taken: a table or a doorway
//    under the camera changes a few columns, not the answer. Columns with no
//    floor or no ceiling (an open side) are ignored; with too few left, the
//    height is unmeasured and the coarsest rung is used (open air).
//  * The spacing is one rung of a ladder (0.5, 0.75, 1.0, 1.5 m), with
//    hysteresis on the rung boundaries and a debounce over several
//    measurements, since a change re-lattices the cache (a few frames of
//    convergence).
//  * Reproducible runs (a fixed frame time; captures, CI screenshots) choose
//    once and never change: a re-lattice must not land in a captured frame.
//    The choice waits for a loaded scene: it freezes once two measurements in
//    a row (a measure period apart) see the same draw count and the same
//    answer, or, when nothing can be measured (open air), once the draw count
//    has stayed put for k_unmeasured_settle periods. Until then the cache
//    follows the measurement undebounced.
//  * A cost budget: a finer spacing means more probes (the lattice widens to
//    keep the room covered), so a rung whose finest cascade would hold more
//    than k_gi_auto_max_probes probes is skipped for the next coarser one
//    that fits (0.5 m would need 32 x 16 x 32 = 16384). The status says when
//    the budget lowered the pick.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include <glm/glm.hpp>

#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/gi_settings.hpp"

namespace engine::renderer {

// The spacings auto chooses from, finest first.
inline constexpr std::array<float, 4> k_gi_spacing_ladder{0.5F, 0.75F, 1.0F, 1.5F};
// The probe rows wanted between floor and ceiling: 4 m of free height gets
// 0.75 m (5.3 rows), 6 m gets 1 m, 7.5 m or more gets 1.5 m.
inline constexpr float k_gi_auto_rows = 5.0F;
// The finest cascade's extent auto keeps when it picks a finer spacing than
// the default: probes_xz and probes_y grow (up to their maxima) so the
// volume still holds a room around the camera, not just the nearest few
// metres: 18 m across and 8 m tall (a ceiling 2.3 m above a standing camera
// and the fade band of the volume's outermost spacing below the top).
inline constexpr float k_gi_auto_extent_m = 18.0F;
inline constexpr float k_gi_auto_height_m = 8.0F;

// The most probes one cascade may hold on an auto pick: the 0.75 m rung of a
// room (24 x 11 x 24 = 6336), about 3x the default 1.5 m lattice.
inline constexpr std::uint64_t k_gi_auto_max_probes = 6400;

// What a GI configuration costs each frame: the finest cascade's probes, and
// the rays traced (every cascade, 1 / update_period of the probes per frame).
struct GiCost {
    std::uint64_t probes_per_cascade = 0;
    std::uint64_t rays_per_frame = 0;
};
[[nodiscard]] GiCost gi_cost(const GiSettings& settings);

struct GiFreeHeight {
    bool  measured = false;
    float height_m = 0.0F; // median over the columns that have a floor and a ceiling
    int   columns = 0;     // how many did
};

// The free height around `camera` from the draws' world bounds: a grid of
// columns (2 m either side, 1 m apart), each from the highest top at or
// below the camera to the lowest underside at or above it, among boxes that
// are at least a metre across in x and z (a floor, a ceiling: not a lamp or
// a pillar). Unmeasured when fewer than 40 % of the columns have both.
[[nodiscard]] GiFreeHeight measure_gi_free_height(std::span<const DrawItem> items,
                                                  const glm::vec3& camera);

// The ladder rung (an index into k_gi_spacing_ladder) for `free_height_m`;
// `current` (-1: none yet) adds hysteresis: a finer rung once the height
// needs it by a tenth, a coarser one once it allows it by 15 %.
[[nodiscard]] int pick_gi_spacing_rung(float free_height_m, int current = -1);

// `settings` with the spacing `spacing_m` and, when it is finer than the
// default, a volume as wide and tall as the default one's useful part
// (probes_xz and probes_y raised, never lowered, up to their maxima).
[[nodiscard]] GiSettings gi_settings_with_spacing(const GiSettings& settings, float spacing_m);

// What the chooser did, for the GI status (render settings, MCP).
struct GiSpacingStatus {
    bool  automatic = true;   // probe_spacing_m is 0 (a manual value is used as is)
    bool  frozen = false;     // chosen once for a reproducible run
    bool  measured = false;   // the last measurement found a floor and a ceiling
    float free_height_m = 0.0F;
    float spacing_m = GiSettings::k_default_spacing_m; // what the cache uses
    int   rung = -1;           // the rung the height wants (before the budget)
    bool  limited = false;     // the probe budget made spacing_m coarser than `rung`
    float wanted_spacing_m = GiSettings::k_default_spacing_m; // the rung's, before the budget
};

class GiAutoSpacing {
public:
    static constexpr unsigned k_measure_frames = 30;  // re-measure this often ...
    static constexpr unsigned k_debounce = 3;         // ... and switch after this many agreeing measurements
    static constexpr unsigned k_unmeasured_settle = 10; // reproducible: freeze open air after this many periods

    // The settings the cache runs with this frame: `settings` as is for a
    // manual spacing, else with the auto spacing applied. `reproducible`:
    // choose on the first frame with draws and never change.
    [[nodiscard]] GiSettings resolve(const GiSettings& settings, std::span<const DrawItem> items,
                                     const glm::vec3& camera, bool reproducible);

    [[nodiscard]] const GiSpacingStatus& status() const { return status_; }

private:
    GiSpacingStatus status_{};
    std::size_t     measured_draws_ = static_cast<std::size_t>(-1);
    unsigned        since_measured_ = 0;
    int             candidate_ = -1;
    unsigned        candidate_count_ = 0;
    int             last_wanted_ = -1;   // the previous measurement's rung (-1: none / unmeasured)
    unsigned        stable_ = 0;         // reproducible: consecutive agreeing measurements
    unsigned        settled_ = 0;        // reproducible: periods with an unchanged draw count
};

} // namespace engine::renderer
