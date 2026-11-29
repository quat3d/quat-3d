#pragma once

// Instance level-of-detail selection (ROADMAP R9.4.2) — the pure contract the
// GPU cull kernel (instance_cull.slang, lib/instance_lod.slang) and its CPU
// reference (instance_cull.hpp reference_cull) share, operation for
// operation.
//
// Each view picks a LOD per instance from its projected size:
//   * the camera: the bounding sphere's screen size, its diameter over the
//     screen height — radius * P11 / distance for a perspective projection
//     (P11 = cot(fov_y / 2)), radius * P11 for an orthographic one;
//   * a sun-shadow cascade: the same measure for the shadow texels the
//     caster covers, 2 * radius / texel_world over the reference height (the
//     camera's render height): a caster spanning N texels takes the LOD an
//     object spanning N pixels on screen takes;
// scaled by 2^-bias (the mesh's InstancedMesh::lod_bias, plus
// shadows.lod_bias in shadow views; positive = coarser).
//
// The level is the number of thresholds (lod.screen_thresholds, descending)
// the size falls below, clamped to the mesh's levels. A hysteresis band keeps
// an instance on its current side of each threshold until the size crosses
// threshold * (1 -/+ lod.hysteresis), so an instance sitting at a threshold
// never flip-flops (the band of the per-instance history below).
//
// Crossfade: in camera views a change of level does not pop. The previous
// level fades out while the new one fades in over lod.crossfade_frames
// frames, both drawn with complementary screen-space dither: the incoming
// level keeps a pixel where noise < p, the outgoing one where noise >= p,
// so every pixel is covered exactly once (complementary screen-door masks,
// Mulder, Groen & van Wijk 1998, "Pixel Masks for Screen-Door
// Transparency"; the dithered LOD transition of Unreal Engine and Unity's
// LOD cross-fade; the noise is Jimenez 2014's interleaved gradient noise). A reversal mid-fade
// continues from the current blend instead of restarting. Shadow views pick
// their level with the same hysteresis but switch at once (a dithered
// caster would only add shadow-map noise).
//
// History: one 32-bit word per (view, instance slot), persistent across
// frames. Instance slots are stable (LodSlots: one contiguous range per
// InstancedMesh entity, one slot per placement and part); the slot and the
// range's tag ride in the instance record (InstanceData::normal[1].w /
// normal[2].w). A word whose tag differs (a recycled slot), or that was not
// written the previous frame (the instance was culled or the list
// reordered), is no history: the level is selected afresh, without a fade.

#include <array>
#include <cstdint>
#include <map>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include "engine/renderer/lod_settings.hpp"

namespace engine::renderer {

struct InstanceData;

// Levels a mesh can have (asset::max_mesh_lods) and the thresholds between
// them.
inline constexpr std::uint32_t max_instance_lods = 4;
inline constexpr std::uint32_t max_lod_thresholds = max_instance_lods - 1;
// Visible-list buckets of a (view, draw): one solid and one fading bucket per
// level — the solid ones draw with the plain pipelines, the fading ones with
// the dithered variants.
inline constexpr std::uint32_t lod_bucket_count = 2 * max_instance_lods;
[[nodiscard]] constexpr std::uint32_t solid_bucket(std::uint32_t lod) { return lod; }
[[nodiscard]] constexpr std::uint32_t fading_bucket(std::uint32_t lod) {
    return max_instance_lods + lod;
}

// The history word: tag 12 bits, current and previous level 2 bits each,
// fade progress 12 bits (of lod_fade_full), frame stamp 4 bits.
inline constexpr std::uint32_t lod_tag_mask = 0xFFFU;
inline constexpr std::uint32_t lod_fade_full = 4095;

// Fade progress steps per frame (of lod_fade_full) for `frames` crossfade
// frames.
[[nodiscard]] std::uint32_t lod_fade_step(std::uint32_t frames);

// One (view, instance) history word.
struct LodHistory {
    std::uint32_t tag = 0;      // the slot's range tag; 0 = empty
    std::uint32_t cur = 0;      // level drawn (fading in while progress < full)
    std::uint32_t prev = 0;     // level fading out while progress < full
    std::uint32_t progress = lod_fade_full;
    std::uint32_t stamp = 0;    // frame & 15 it was written
};
[[nodiscard]] std::uint32_t pack_lod_history(const LodHistory& h);
[[nodiscard]] LodHistory unpack_lod_history(std::uint32_t word);

// The level for `size` (already biased) among `lod_count` levels; `current`
// is the history's level (-1: none, no hysteresis).
[[nodiscard]] std::uint32_t select_lod(float size, std::int32_t current,
                                       const std::array<float, max_lod_thresholds>& thresholds,
                                       float hysteresis, std::uint32_t lod_count);

// One visible-list entry an instance produces in a view.
struct LodEntry {
    std::uint32_t bucket = 0;
    float         fade = 1.0F; // sign clear: keep noise < fade; set: keep noise >= -fade
};

// The step for one instance in one view: `word` is its history word (0 if it
// has none — no slot), `tag` its slot's tag (0: no history kept), `frame`
// the cull's frame counter. Returns the new word (0 when no history is kept)
// and fills `entries` (one solid entry, or two fading ones) — `count`.
struct LodStep {
    std::uint32_t            word = 0;
    std::array<LodEntry, 2>  entries{};
    std::uint32_t            count = 0;
};
[[nodiscard]] LodStep lod_step(float size, std::uint32_t word, std::uint32_t tag,
                               std::uint32_t frame, std::uint32_t lod_count,
                               const std::array<float, max_lod_thresholds>& thresholds,
                               float hysteresis, std::uint32_t fade_step);

// Interleaved gradient noise (Jimenez 2014, "Next Generation Post Processing
// in Call of Duty: Advanced Warfare", SIGGRAPH Advances) at pixel `pixel`,
// offset per frame: the dither the crossfade tests against, in [0, 1).
[[nodiscard]] float lod_dither_noise(glm::vec2 pixel, std::uint32_t frame);
// Whether a fragment with dither `noise` of an instance faded by `fade` is
// kept (instancing.slang lod_dither_keep).
[[nodiscard]] bool lod_dither_keep(float fade, float noise);

// The history key an instance record carries: slot + 1 in normal[2].w (0 =
// none) and the range's tag in normal[1].w, both small integers stored as
// exact floats (shader: uint(...)).
inline constexpr std::uint32_t max_lod_slots = 1U << 24;
void set_lod_key(InstanceData& instance, std::uint32_t slot, std::uint32_t tag);

// Stable history slots for instances whose list position changes from frame
// to frame (CPU culling, entities appearing). Each owner (the app keys
// InstancedMesh entities by their entt id) gets one contiguous range of
// `count` slots and a tag; a range is freed when its owner is not asked for
// during a whole frame, or asks for a different count (it is then
// reallocated with a new tag, so a recycled slot's stale history is
// ignored). CPU-only, shared by the frames in flight and every view's
// history buffer.
class LodSlots {
public:
    struct Range {
        std::uint32_t base = 0;
        std::uint32_t count = 0;
        std::uint32_t tag = 0; // 0: no range (out of slots)
    };

    // Ends the previous frame: owners it did not ask for lose their ranges.
    void begin_frame();
    // The owner's range this frame (idempotent within a frame).
    [[nodiscard]] Range range(std::uint64_t owner, std::uint32_t count);
    // Slots in use or freed: the size a history buffer needs.
    [[nodiscard]] std::uint32_t capacity() const { return capacity_; }
    [[nodiscard]] std::size_t owners() const { return owners_.size(); }
    void reset();

private:
    struct Owned {
        Range         range;
        std::uint64_t frame = 0;
    };
    [[nodiscard]] std::uint32_t allocate(std::uint32_t count);
    void release(const Range& r);

    std::unordered_map<std::uint64_t, Owned> owners_;
    std::map<std::uint32_t, std::uint32_t>   free_; // base -> count, coalesced
    std::uint64_t frame_ = 1;
    std::uint32_t capacity_ = 0;
    std::uint32_t next_tag_ = 1;
};

} // namespace engine::renderer
