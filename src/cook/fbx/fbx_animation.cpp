// FBX animation stacks -> glTF animations (#338). FBX curves interpolate
// Euler angles with per-key tangents and may use pivots, pre/post rotations
// and layer blending, none of which glTF has; ufbx_bake_anim evaluates the
// stack and resamples it into linear translation / rotation (quaternion) /
// scale keys in each node's local space, the space of the glTF node TRS
// written by fbx_convert.cpp. Linear keys at or above the minimum sample rate
// are kept as authored; key reduction drops keys a linear fit reproduces.

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <set>

#include <ufbx.h>

#include "cook/fbx/internal.hpp"
#include "scene/gltf/gltf_io.hpp"

namespace engine::cook::fbx_detail {

namespace {

namespace gltf = scene::gltf_detail;

struct BakedDeleter {
    void operator()(ufbx_baked_anim* b) const noexcept { ufbx_free_baked_anim(b); }
};
using BakedPtr = std::unique_ptr<ufbx_baked_anim, BakedDeleter>;

[[nodiscard]] std::string to_string(const ufbx_string& s) { return {s.data, s.length}; }

[[nodiscard]] std::string stack_name(const ufbx_anim_stack& s, std::size_t index) {
    std::string n = to_string(s.name);
    if (n.starts_with("AnimStack::")) n.erase(0, 11);
    return n.empty() ? "clip " + std::to_string(index) : n;
}

[[nodiscard]] std::expected<BakedPtr, std::string> bake(const ufbx_scene& scene, const ufbx_anim_stack& stack,
                                                        const FbxConvertOptions& o) {
    const double length = stack.time_end - stack.time_begin;
    if (!(length <= o.limits.max_clip_seconds)) {
        return std::unexpected("it is " + std::to_string(length) + " s long, over the " +
                               std::to_string(o.limits.max_clip_seconds) + " s limit");
    }
    ufbx_bake_opts b{};
    // The scene is held while baking, so the bake gets the same budget as the
    // load, split the same way (FbxLimits::max_parser_bytes).
    for (ufbx_allocator_opts* a : {&b.temp_allocator, &b.result_allocator}) {
        a->memory_limit = static_cast<std::size_t>(o.limits.max_parser_bytes / 2);
        a->allocation_limit = static_cast<std::size_t>(o.limits.max_allocations / 2);
    }
    b.trim_start_time = true;
    b.resample_rate = o.resample_rate;
    b.key_reduction_enabled = true;
    b.key_reduction_rotation = true;
    ufbx_error error{};
    ufbx_baked_anim* baked = ufbx_bake_anim(&scene, stack.anim, &b, &error);
    if (baked == nullptr) {
        return std::unexpected("baking failed (" + to_string(error.description) + ")");
    }
    return BakedPtr(baked);
}

[[nodiscard]] bool near(const ufbx_vec3& a, const ufbx_vec3& b) {
    return std::abs(a.x - b.x) < 1e-6 && std::abs(a.y - b.y) < 1e-6 && std::abs(a.z - b.z) < 1e-6;
}

[[nodiscard]] bool near(const ufbx_quat& a, const ufbx_quat& b) {
    const double d = std::abs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w);
    return d > 1.0 - 1e-9;
}

class ClipWriter {
public:
    explicit ClipWriter(GlbBuilder& glb) : glb_(glb) {}

    // The input accessor for these key times (shared between channels).
    std::size_t times(const std::vector<float>& t) {
        if (const auto hit = inputs_.find(t); hit != inputs_.end()) return hit->second;
        const std::size_t a = glb_.add_floats(t, fastgltf::AccessorType::Scalar, true, std::nullopt);
        inputs_.emplace(t, a);
        return a;
    }

    void channel(fastgltf::Animation& anim, std::size_t node, fastgltf::AnimationPath path,
                 const std::vector<float>& t, const std::vector<float>& values,
                 fastgltf::AccessorType type) {
        fastgltf::AnimationSampler s;
        s.inputAccessor = times(t);
        s.outputAccessor = glb_.add_floats(values, type, false, std::nullopt);
        s.interpolation = fastgltf::AnimationInterpolation::Linear;
        anim.samplers.push_back(s);
        fastgltf::AnimationChannel c;
        c.samplerIndex = anim.samplers.size() - 1;
        c.nodeIndex = node;
        c.path = path;
        anim.channels.push_back(c);
        keys += t.size() + values.size();
    }

    std::uint64_t keys = 0;

private:
    GlbBuilder&                               glb_;
    std::map<std::vector<float>, std::size_t> inputs_;
};

} // namespace

std::expected<void, core::Error>
convert_animations(const ufbx_scene& scene, const std::vector<std::optional<std::size_t>>& node_index,
                   const FbxConvertOptions& options, fastgltf::Asset& asset, GlbBuilder& glb,
                   FbxReport& report) {
    ClipWriter writer(glb);
    for (std::size_t si = 0; si < scene.anim_stacks.count; ++si) {
        const ufbx_anim_stack& stack = *scene.anim_stacks.data[si];
        const std::string name = stack_name(stack, si);
        auto baked = bake(scene, stack, options);
        if (!baked) {
            report.notes.push_back("clip '" + name + "' skipped: " + baked.error());
            continue;
        }
        fastgltf::Animation anim;
        anim.name = name;
        std::uint32_t animated = 0;
        for (const ufbx_baked_node& bn : (*baked)->nodes) {
            if (bn.typed_id >= node_index.size() || !node_index[bn.typed_id]) continue;
            const std::size_t node = *node_index[bn.typed_id];
            const ufbx_transform& rest = scene.nodes.data[bn.typed_id]->local_transform;
            bool any = false;
            const auto vec3 = [&](const ufbx_baked_vec3_list& keys, bool constant, const ufbx_vec3& rest_value,
                                  fastgltf::AnimationPath path) {
                if (keys.count == 0 || (constant && near(keys.data[0].value, rest_value))) return;
                std::vector<float> t;
                std::vector<float> v;
                for (const ufbx_baked_vec3& k : keys) {
                    t.push_back(static_cast<float>(k.time));
                    v.insert(v.end(), {static_cast<float>(k.value.x), static_cast<float>(k.value.y),
                                       static_cast<float>(k.value.z)});
                }
                writer.channel(anim, node, path, t, v, fastgltf::AccessorType::Vec3);
                any = true;
            };
            vec3(bn.translation_keys, bn.constant_translation, rest.translation, fastgltf::AnimationPath::Translation);
            vec3(bn.scale_keys, bn.constant_scale, rest.scale, fastgltf::AnimationPath::Scale);
            if (bn.rotation_keys.count > 0 &&
                !(bn.constant_rotation && near(bn.rotation_keys.data[0].value, rest.rotation))) {
                std::vector<float> t;
                std::vector<float> v;
                ufbx_quat prev{};
                prev.w = 1.0;
                for (const ufbx_baked_quat& k : bn.rotation_keys) {
                    ufbx_quat q = k.value;
                    // Keep consecutive keys in one hemisphere (shortest slerp).
                    if (q.x * prev.x + q.y * prev.y + q.z * prev.z + q.w * prev.w < 0.0) {
                        q.x = -q.x;
                        q.y = -q.y;
                        q.z = -q.z;
                        q.w = -q.w;
                    }
                    prev = q;
                    t.push_back(static_cast<float>(k.time));
                    v.insert(v.end(), {static_cast<float>(q.x), static_cast<float>(q.y),
                                       static_cast<float>(q.z), static_cast<float>(q.w)});
                }
                writer.channel(anim, node, fastgltf::AnimationPath::Rotation, t, v, fastgltf::AccessorType::Vec4);
                any = true;
            }
            if (any) ++animated;
        }
        if (writer.keys > gltf::k_max_animation_elements) {
            return fail("the animations have more than " + std::to_string(gltf::k_max_animation_elements) +
                        " keys and values (the loader's limit)");
        }
        FbxClipInfo clip;
        clip.name = name;
        clip.seconds = std::max((*baked)->playback_duration, (*baked)->key_time_max);
        clip.nodes = animated;
        report.clips.push_back(clip);
        if (anim.channels.empty()) {
            report.notes.push_back("clip '" + name + "' animates nothing that was converted; skipped");
            continue;
        }
        asset.animations.push_back(std::move(anim));
    }
    return {};
}

void describe_animations(const ufbx_scene& scene, const FbxConvertOptions& o, FbxReport& report) {
    for (std::size_t si = 0; si < scene.anim_stacks.count; ++si) {
        const ufbx_anim_stack& stack = *scene.anim_stacks.data[si];
        FbxClipInfo clip;
        clip.name = stack_name(stack, si);
        clip.seconds = stack.time_end - stack.time_begin;
        auto baked = bake(scene, stack, o);
        if (baked) {
            std::set<std::uint32_t> nodes;
            for (const ufbx_baked_node& bn : (*baked)->nodes) {
                if (bn.typed_id >= scene.nodes.count) continue;
                const ufbx_transform& rest = scene.nodes.data[bn.typed_id]->local_transform;
                const auto moves_v = [](const ufbx_baked_vec3_list& k, bool constant, const ufbx_vec3& r) {
                    return k.count > 0 && !(constant && near(k.data[0].value, r));
                };
                const bool moves =
                    moves_v(bn.translation_keys, bn.constant_translation, rest.translation) ||
                    moves_v(bn.scale_keys, bn.constant_scale, rest.scale) ||
                    (bn.rotation_keys.count > 0 &&
                     !(bn.constant_rotation && near(bn.rotation_keys.data[0].value, rest.rotation)));
                if (moves) nodes.insert(bn.typed_id);
            }
            clip.nodes = static_cast<std::uint32_t>(nodes.size());
            clip.seconds = std::max((*baked)->playback_duration, (*baked)->key_time_max);
        } else {
            report.notes.push_back("clip '" + clip.name + "' will be skipped: " + baked.error());
        }
        report.clips.push_back(clip);
    }
}

} // namespace engine::cook::fbx_detail
