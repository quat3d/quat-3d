#pragma once

// AnimClipAsset — a sampled animation clip (Phase 5, Slice 5.2).
//
// A glTF animation flattened into samplers (keyframe times + values) and channels
// (which node/path each sampler drives). Supports LINEAR, STEP and CUBICSPLINE
// (cubic Hermite with the file's tangents) interpolation. The animation systems
// sample each channel at the current time and apply it to a skeleton joint or
// to the model node's entity.

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace engine::animation {

// Which component of a joint's local transform a channel drives, or the
// morph-target weights of the node's mesh (glTF 2.0 3.11.4, "weights").
enum class AnimPath : std::uint8_t { translation, rotation, scale, weights };

// Keyframe interpolation (glTF 2.0 §3.11.7 and Appendix C).
enum class Interpolation : std::uint8_t { linear, step, cubic_spline };

// Keyframe times + values for one animated quantity. `output` holds a vec3 in
// xyz (translation/scale, w unused) or a quaternion as (x, y, z, w) (rotation),
// one per input time. A cubic spline also has an in- and an out-tangent per
// key (same layout, units per second); they are empty otherwise.
struct AnimSampler {
    std::vector<float>     input;  // ascending keyframe times (seconds)
    std::vector<glm::vec4> output; // one value per input time
    std::vector<glm::vec4> in_tangents;  // cubic_spline only, one per key
    std::vector<glm::vec4> out_tangents; // cubic_spline only, one per key
    Interpolation          interpolation = Interpolation::linear;
    // Morph-target weights samplers only (set when a weights channel binds
    // the sampler): the weights per key. `output` then holds scalars in x,
    // `weight_count` per key, or for a cubic spline three groups of them per
    // key: in-tangents, values, out-tangents (glTF 2.0 Appendix C). The
    // tangent arrays stay empty.
    std::uint32_t          weight_count = 0;

    // Sample at time `t` (clamped to the keyframe range).
    [[nodiscard]] glm::vec3 sample_vec3(float t) const;
    [[nodiscard]] glm::quat sample_quat(float t) const;
    // A weights sampler at time `t` into the first min(out.size(),
    // weight_count) entries of `out` (the others are left alone).
    void sample_weights(float t, std::span<float> out) const;
};

// Binds a sampler to the node/path it animates.
struct AnimChannel {
    int         target_node = -1;
    AnimPath    path = AnimPath::translation;
    std::size_t sampler = 0; // index into AnimClipAsset::samplers
};

struct CompressedClip; // compression.hpp

struct AnimClipAsset {
    std::string              name;
    float                    duration = 0.0F; // max keyframe time across samplers
    std::vector<AnimSampler> samplers;
    std::vector<AnimChannel> channels;
    // ACL-compressed form for one skeleton; samplers/channels may be empty
    // once it exists (CompressionSettings::keep_raw).
    std::shared_ptr<const CompressedClip> compressed;

    [[nodiscard]] bool valid() const noexcept { return !channels.empty() || compressed != nullptr; }
};

} // namespace engine::animation
