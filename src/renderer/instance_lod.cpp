// Instance LOD selection, history and slots — see
// include/engine/renderer/instance_lod.hpp. lib/instance_lod.slang mirrors
// select_lod / lod_step operation for operation.

#include "engine/renderer/instance_lod.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "engine/renderer/draw_batching.hpp"

namespace engine::renderer {

namespace {

constexpr std::uint32_t k_tag_bits = lod_tag_mask;
constexpr std::uint32_t k_full = lod_fade_full;

} // namespace

std::uint32_t lod_fade_step(std::uint32_t frames) {
    if (frames <= 1) return k_full;
    return std::max(1U, (k_full + frames / 2) / frames);
}

std::uint32_t pack_lod_history(const LodHistory& h) {
    return (h.tag & k_tag_bits) | ((h.cur & 3U) << 12) | ((h.prev & 3U) << 14) |
           ((h.progress & 0xFFFU) << 16) | ((h.stamp & 15U) << 28);
}

LodHistory unpack_lod_history(std::uint32_t word) {
    LodHistory h;
    h.tag = word & k_tag_bits;
    h.cur = (word >> 12) & 3U;
    h.prev = (word >> 14) & 3U;
    h.progress = (word >> 16) & 0xFFFU;
    h.stamp = (word >> 28) & 15U;
    return h;
}

std::uint32_t select_lod(float size, std::int32_t current,
                         const std::array<float, max_lod_thresholds>& thresholds,
                         float hysteresis, std::uint32_t lod_count) {
    if (lod_count <= 1) return 0;
    std::uint32_t lod = 0;
    for (std::uint32_t i = 0; i + 1 < lod_count && i < max_lod_thresholds; ++i) {
        const float t = thresholds[i];
        // Coarser than boundary i: below the threshold, with the band
        // keeping the current side.
        bool coarser = false;
        if (current < 0) {
            coarser = size < t;
        } else if (static_cast<std::uint32_t>(current) > i) {
            coarser = size <= t * (1.0F + hysteresis);
        } else {
            coarser = size < t * (1.0F - hysteresis);
        }
        if (coarser) lod = i + 1;
    }
    return lod;
}

LodStep lod_step(float size, std::uint32_t word, std::uint32_t tag, std::uint32_t frame,
                 std::uint32_t lod_count, const std::array<float, max_lod_thresholds>& thresholds,
                 float hysteresis, std::uint32_t fade_step) {
    LodStep out;
    const std::uint32_t levels = std::clamp(lod_count, 1U, max_instance_lods);
    const LodHistory h = unpack_lod_history(word);
    const bool keep = tag != 0;
    const bool has = keep && h.tag == (tag & k_tag_bits) && h.stamp == ((frame - 1U) & 15U) &&
                     h.cur < levels && h.prev < levels;
    const std::uint32_t lod =
        select_lod(size, has ? static_cast<std::int32_t>(h.cur) : -1, thresholds, hysteresis,
                   levels);
    LodHistory n;
    n.tag = tag & k_tag_bits;
    n.stamp = frame & 15U;
    if (!has) {
        n.cur = n.prev = lod;
        n.progress = k_full;
    } else if (lod == h.cur) {
        n.cur = h.cur;
        n.prev = h.prev;
        n.progress = std::min(k_full, h.progress + fade_step);
    } else if (lod == h.prev && h.progress < k_full) {
        // Reversal mid-fade: continue from the current blend.
        n.cur = h.prev;
        n.prev = h.cur;
        n.progress = std::min(k_full, (k_full - h.progress) + fade_step);
    } else {
        n.cur = lod;
        n.prev = h.cur;
        n.progress = std::min(k_full, fade_step);
    }
    if (n.progress >= k_full) n.prev = n.cur;
    out.word = keep ? pack_lod_history(n) : 0U;
    if (n.progress >= k_full) {
        out.entries[0] = {solid_bucket(n.cur), 1.0F};
        out.count = 1;
    } else {
        const float p = static_cast<float>(n.progress) / static_cast<float>(k_full);
        out.entries[0] = {fading_bucket(n.cur), p};
        out.entries[1] = {fading_bucket(n.prev), -p};
        out.count = 2;
    }
    return out;
}

float lod_dither_noise(glm::vec2 pixel, std::uint32_t frame) {
    // Jimenez 2014: fract(52.9829189 * fract(dot(p, (0.06711056, 0.00583715)))),
    // the pixel shifted by 5.588238 per frame for a temporal sequence.
    const glm::vec2 p = pixel + 5.588238F * static_cast<float>(frame & 63U);
    const float f = glm::fract(0.06711056F * p.x + 0.00583715F * p.y);
    return glm::fract(52.9829189F * f);
}

bool lod_dither_keep(float fade, float noise) {
    // The sign bit tells the halves apart, so an outgoing -0 keeps everything.
    return !std::signbit(fade) ? noise < fade : noise >= -fade;
}

void set_lod_key(InstanceData& instance, std::uint32_t slot, std::uint32_t tag) {
    if (tag == 0 || slot >= max_lod_slots - 1) {
        instance.normal[2].w = 0.0F;
        instance.normal[1].w = 0.0F;
        return;
    }
    instance.normal[2].w = static_cast<float>(slot + 1);
    instance.normal[1].w = static_cast<float>(tag & k_tag_bits);
}

void LodSlots::begin_frame() {
    for (auto it = owners_.begin(); it != owners_.end();) {
        if (it->second.frame != frame_) {
            release(it->second.range);
            it = owners_.erase(it);
        } else {
            ++it;
        }
    }
    ++frame_;
}

void LodSlots::reset() {
    owners_.clear();
    free_.clear();
    capacity_ = 0;
    ++frame_;
}

LodSlots::Range LodSlots::range(std::uint64_t owner, std::uint32_t count) {
    auto it = owners_.find(owner);
    if (it != owners_.end()) {
        if (it->second.range.count == count) {
            it->second.frame = frame_;
            return it->second.range;
        }
        release(it->second.range);
        owners_.erase(it);
    }
    if (count == 0) return {};
    const std::uint32_t base = allocate(count);
    if (base == max_lod_slots) return {};
    Range r{base, count, next_tag_};
    next_tag_ = next_tag_ >= k_tag_bits ? 1U : next_tag_ + 1U; // never 0
    owners_.emplace(owner, Owned{r, frame_});
    return r;
}

std::uint32_t LodSlots::allocate(std::uint32_t count) {
    for (auto it = free_.begin(); it != free_.end(); ++it) {
        if (it->second < count) continue;
        const std::uint32_t base = it->first;
        const std::uint32_t left = it->second - count;
        free_.erase(it);
        if (left > 0) free_.emplace(base + count, left);
        return base;
    }
    if (count > max_lod_slots - 1 - capacity_) return max_lod_slots;
    const std::uint32_t base = capacity_;
    capacity_ += count;
    return base;
}

void LodSlots::release(const Range& r) {
    if (r.count == 0) return;
    auto [it, inserted] = free_.emplace(r.base, r.count);
    if (!inserted) return;
    // Coalesce with the neighbours.
    if (auto next = std::next(it); next != free_.end() && it->first + it->second == next->first) {
        it->second += next->second;
        free_.erase(next);
    }
    if (it != free_.begin()) {
        auto prev = std::prev(it);
        if (prev->first + prev->second == it->first) {
            prev->second += it->second;
            free_.erase(it);
        }
    }
}

} // namespace engine::renderer
