#pragma once

// Interaction foam (ROADMAP R16.3): the white water floating hulls make,
// in a world-space map around the camera that the ocean surface adds to its
// own (cascade, Jacobian) foam. The cascade foam lives in periodic patch
// textures, so foam stamped there would repeat every patch length; this map
// is not periodic.
//
// The map is k_wake_foam_resolution^2 texels of k_wake_foam_texel_m, centred
// on the camera and snapped to whole texels: texel (i, j) covers world
// (x, z) from (origin + (i, j)) * texel_m, centre at + 0.5 texel. Each frame
// every texel becomes
//
//   new = max(previous * decay, stamps)
//
// where `previous` is the texel at the same world position in last frame's
// map (moving the window by whole texels; a texel the old window did not
// cover reads 0, so recentring never smears foam), decay = e^{-dt / tau} on
// the wave clock (frame-rate independent: the factors of any frame split
// multiply to the same e^{-T / tau}), and `stamps` the strongest hull stamp
// covering the texel centre. A stamp is a waterline segment of a hull: foam
// `intensity` (0..1) falling off as 1 - d^2 / w^2 within `half_width` w of
// the segment. Max-blending makes a steady emitter reach its level at any
// frame rate, and a moving hull leaves a trail that fades with the decay.
//
// The GPU pass (assets/shaders/ocean_wake.slang) evaluates the same
// expressions from WakeStamps: every reciprocal is computed here, so the
// shader never divides, and texel centres come from integer lattice indices
// (exact int -> float, one multiply). wake_foam_update is the CPU reference
// the GPU test compares with. The GPU tests a texel only against the hulls
// binned to its tile (bin_wake_bodies): a superset of those whose bounds
// hold the texel, so the max is the same as testing every hull.

#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>

namespace engine::water {

inline constexpr std::uint32_t k_wake_foam_resolution = 1024;
inline constexpr float         k_wake_foam_texel_m = 0.25F; // 256 m across
inline constexpr std::uint32_t k_wake_max_segments = 4096;  // per frame, all hulls
inline constexpr std::uint32_t k_wake_max_bodies = 256;
inline constexpr std::uint32_t k_wake_tile = 32;            // texels per tile side (bin_wake_bodies)

// One hull waterline segment, world xz.
struct WakeSegment {
    glm::vec2 a{0.0F};
    glm::vec2 b{0.0F};
    float     half_width = 0.5F; // m
    float     intensity = 0.0F;  // 0..1
};

// GPU layouts (std430; assets/shaders/ocean_wake.slang declares the same).
struct WakeSegmentGpu {
    glm::vec4 ad{0.0F}; // a.x, a.y, (b - a).x, (b - a).y
    glm::vec4 k{0.0F};  // 1 / |b - a|^2 (0 for a point), 1 / w^2, intensity, unused
};
static_assert(sizeof(WakeSegmentGpu) == 32);
struct WakeBodyGpu {
    glm::vec4  bounds{0.0F}; // the stamps' world xz bounding box: min.x, min.y, max.x, max.y
    glm::uvec4 range{0U};    // x first segment, y count
};
static_assert(sizeof(WakeBodyGpu) == 32);

// One frame's stamps, grouped by hull (a texel tests a hull's bounds before
// its segments).
struct WakeStamps {
    std::vector<WakeSegmentGpu> segments;
    std::vector<WakeBodyGpu>    bodies;
    [[nodiscard]] bool empty() const { return segments.empty(); }
};

// The hulls each tile of a window may stamp: tile (tx, tz) of
// `per_side`^2 lists bodies[ranges[tz * per_side + tx].x ..][.y], indices
// into WakeStamps::bodies, in ascending order.
struct WakeTiles {
    std::uint32_t              per_side = 0;
    std::vector<glm::uvec2>    ranges;
    std::vector<std::uint32_t> bodies;
};

// Adds one hull's segments (at most k_wake_max_segments in all and
// k_wake_max_bodies hulls; the rest are dropped). Segments with a
// non-finite coordinate, a non-positive width or no intensity are skipped.
void add_wake_body(WakeStamps& stamps, std::span<const WakeSegment> segments);

// The window's lower-left texel for a camera at world `xz`: the camera's
// texel, half of a `resolution`-texel map to either side.
[[nodiscard]] glm::ivec2 wake_foam_origin(glm::vec2 camera_xz,
                                          std::uint32_t resolution = k_wake_foam_resolution);

// Bins the hulls of `stamps` into tiles of `tile` texels over the window at
// `origin` (n texels per side): a tile lists every hull whose bounds hold
// one of its texel centres (and, conservatively, hulls within a texel of
// that). Hulls off the window are in no tile.
void bin_wake_bodies(const WakeStamps& stamps, glm::ivec2 origin, std::uint32_t n, std::uint32_t tile,
                     WakeTiles& out);

// The strongest stamp at world point `p` (0 when none covers it).
[[nodiscard]] float wake_stamp_at(const WakeStamps& stamps, glm::vec2 p);

// One frame of the map, CPU reference: `out` (n * n, row j = z) from
// `previous` (last frame's map, its window at `previous_origin`) for the
// window at `origin`. The GPU map is R32F (a half-float map would round
// each frame's decayed value by the implementation's conversion mode).
void wake_foam_update(std::span<const float> previous, glm::ivec2 previous_origin, std::span<float> out,
                      glm::ivec2 origin, std::uint32_t n, float decay, const WakeStamps& stamps);

// e^{-dt / tau} (det_math: the same factor on every platform); 0 for
// tau <= 0 (no persistence), 1 for dt <= 0.
[[nodiscard]] float wake_foam_decay(float dt_s, float tau_s);

} // namespace engine::water
