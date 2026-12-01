// glTF skins (skeletons) and animation clips.

#define GLM_ENABLE_EXPERIMENTAL

#include "engine/scene/gltf_loader.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include <fastgltf/core.hpp>
#include <fastgltf/math.hpp>
#include <fastgltf/tools.hpp>
#include <fastgltf/types.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/matrix_decompose.hpp>

#include "engine/core/utf8_path.hpp"
#include "engine/animation/clip.hpp"
#include "engine/animation/skeleton.hpp"
#include "engine/asset/asset_manager.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "scene/gltf/internal.hpp"

namespace engine::scene {

namespace gltf_detail {

// glTF node local transform as a glm matrix (column-major). A node carries either
// an explicit matrix or a TRS triple; both resolve to the same composition.
[[nodiscard]] glm::mat4 node_local_matrix(const fastgltf::Node& node) {
    return std::visit(
        fastgltf::visitor{
            [](const fastgltf::TRS& trs) {
                const glm::vec3 t = to_glm(trs.translation);
                // fastgltf quaternion is [x, y, z, w]; glm::quat ctor is (w,x,y,z).
                const glm::quat q(trs.rotation[3], trs.rotation[0], trs.rotation[1],
                                  trs.rotation[2]);
                const glm::vec3 s = to_glm(trs.scale);
                return glm::translate(glm::mat4(1.0F), t) * glm::mat4_cast(q) *
                       glm::scale(glm::mat4(1.0F), s);
            },
            [](const fastgltf::math::fmat4x4& m) {
                glm::mat4 out(1.0F);
                for (int c = 0; c < 4; ++c) {
                    for (int r = 0; r < 4; ++r) {
                        out[c][r] = m[c][r];
                    }
                }
                return out;
            }},
        node.transform);
}

// A node's local transform as TRS (a matrix is decomposed; glTF requires
// animated nodes to use TRS, so only static nodes take this path).
[[nodiscard]] animation::JointPose node_rest_pose(const fastgltf::Node& node) {
    animation::JointPose out;
    std::visit(fastgltf::visitor{
                   [&](const fastgltf::TRS& trs) {
                       out.translation = to_glm(trs.translation);
                       // fastgltf quaternion is [x,y,z,w]; glm::quat is (w,x,y,z).
                       out.rotation = glm::quat(trs.rotation[3], trs.rotation[0],
                                                trs.rotation[1], trs.rotation[2]);
                       out.scale = to_glm(trs.scale);
                   },
                   [&](const fastgltf::math::fmat4x4& m) {
                       glm::vec3 skew;
                       glm::vec4 perspective;
                       glm::decompose(to_glm_mat4(m), out.scale, out.rotation, out.translation,
                                      skew, perspective);
                   }},
               node.transform);
    return out;
}

// Convert a fastgltf column-major 4x4 to glm (also column-major).
[[nodiscard]] glm::mat4 to_glm_mat4(const fastgltf::math::fmat4x4& m) {
    glm::mat4 out(1.0F);
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) {
            out[c][r] = m[c][r];
        }
    }
    return out;
}

namespace {
// Flatten one glTF skin into a SkeletonAsset: joint names, parent indices within
// the joint set (with the offsets of the nodes in between), bind-pose local TRS
// (from each joint node), and inverse bind matrices.
[[nodiscard]] animation::SkeletonAsset extract_skin(const fastgltf::Asset& asset,
                                                    const fastgltf::Skin& skin) {
    animation::SkeletonAsset out;
    const std::size_t n = skin.joints.size();
    out.joints.resize(n);

    // node index -> joint index, and node -> parent node over the whole graph.
    std::unordered_map<std::size_t, int> node_to_joint;
    for (std::size_t i = 0; i < n; ++i) {
        node_to_joint[skin.joints[i]] = static_cast<int>(i);
    }
    std::vector<int> parent_node(asset.nodes.size(), -1);
    for (std::size_t ni = 0; ni < asset.nodes.size(); ++ni) {
        for (std::size_t child : asset.nodes[ni].children) {
            parent_node[child] = static_cast<int>(ni);
        }
    }

    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t node_index = skin.joints[i];
        const fastgltf::Node& node = asset.nodes[node_index];
        animation::Joint& j = out.joints[i];
        j.name.assign(node.name.begin(), node.name.end());
        j.node = static_cast<int>(node_index);

        // The nearest joint above this one, through any non-joint nodes in
        // between (their locals become the offset). Without one, the offset
        // is the parent node's scene global: every root joint keeps its own
        // ancestors (glTF 2.0 §3.7.3.3: joint matrices use the joints' global
        // transforms; only the skinned mesh node's own transform is ignored).
        j.parent = -1;
        j.parent_offset = glm::mat4(1.0F);
        int pn = parent_node[node_index];
        for (std::size_t guard = 0; pn >= 0 && guard < asset.nodes.size(); ++guard) {
            if (const auto it = node_to_joint.find(static_cast<std::size_t>(pn));
                it != node_to_joint.end()) {
                j.parent = it->second;
                break;
            }
            j.parent_offset = node_local_matrix(asset.nodes[static_cast<std::size_t>(pn)]) *
                              j.parent_offset;
            pn = parent_node[static_cast<std::size_t>(pn)];
        }

        const animation::JointPose rest = node_rest_pose(node);
        j.translation = rest.translation;
        j.rotation = rest.rotation;
        j.scale = rest.scale;
    }

    if (skin.inverseBindMatrices.has_value()) {
        // validate_asset(): at least one float MAT4 per joint. Only those
        // are read, so skins sharing one large accessor cost their joints,
        // not the accessor's count each.
        const fastgltf::Accessor& acc = asset.accessors[skin.inverseBindMatrices.value()];
        for (std::size_t i = 0; i < out.joints.size(); ++i) {
            out.joints[i].inverse_bind =
                to_glm_mat4(fastgltf::getAccessorElement<fastgltf::math::fmat4x4>(asset, acc, i));
        }
    }
    return out;
}
} // namespace

[[nodiscard]] std::vector<animation::SkeletonAsset>
extract_skeletons(const fastgltf::Asset& asset) {
    std::vector<animation::SkeletonAsset> out;
    out.reserve(asset.skins.size());
    for (const fastgltf::Skin& skin : asset.skins) {
        out.push_back(extract_skin(asset, skin));
    }
    return out;
}

[[nodiscard]] std::expected<std::vector<animation::SkeletonAsset>, core::Error>
parse_and_extract_skeletons(fastgltf::GltfDataBuffer& data,
                            const std::filesystem::path& base_dir) {
    auto asset = parse_gltf(data, base_dir);
    if (!asset) return std::unexpected(asset.error());
    return extract_skeletons(*asset);
}

namespace {
// Flatten one glTF animation into an AnimClipAsset. Channels the engine cannot
// play are left out and described in `skipped` (one entry each).
// Binds a weights channel's sampler (already in `clip`) to the target
// node's morph targets: one value per target per key, three groups of them
// per key for a cubic spline. Returns why the channel cannot play, or empty.
[[nodiscard]] std::string bind_weights(const fastgltf::Asset& asset,
                                       const fastgltf::AnimationChannel& ch,
                                       animation::AnimClipAsset& clip) {
    const fastgltf::Node& node = asset.nodes[*ch.nodeIndex];
    const std::size_t targets = node.meshIndex.has_value() &&
                                        !asset.meshes[*node.meshIndex].primitives.empty()
                                    ? asset.meshes[*node.meshIndex].primitives[0].targets.size()
                                    : 0;
    if (targets == 0) return "the node's mesh has no morph targets";
    if (ch.samplerIndex >= clip.samplers.size()) return "sampler out of range";
    animation::AnimSampler& smp = clip.samplers[ch.samplerIndex];
    if (smp.weight_count != 0 && smp.weight_count != targets) {
        return "sampler shared with a mesh of " + std::to_string(smp.weight_count) + " targets";
    }
    const std::size_t groups = smp.interpolation == animation::Interpolation::cubic_spline ? 3 : 1;
    const std::size_t want = smp.input.size() * targets * groups;
    if (!smp.in_tangents.empty() || smp.output.size() != want) {
        return std::to_string(smp.output.size()) + " values, expected " + std::to_string(want);
    }
    smp.weight_count = static_cast<std::uint32_t>(targets);
    return {};
}

[[nodiscard]] animation::AnimClipAsset extract_animation(const fastgltf::Asset& asset,
                                                         const fastgltf::Animation& anim,
                                                         std::vector<std::string>& skipped) {
    animation::AnimClipAsset clip;
    clip.name.assign(anim.name.begin(), anim.name.end());

    clip.samplers.reserve(anim.samplers.size());
    for (const fastgltf::AnimationSampler& smp : anim.samplers) {
        animation::AnimSampler out;
        const fastgltf::Accessor& in_acc = asset.accessors[smp.inputAccessor];
        out.input.reserve(in_acc.count);
        fastgltf::iterateAccessor<float>(asset, in_acc,
                                         [&](float v) { out.input.push_back(v); });

        const bool cubic = smp.interpolation == fastgltf::AnimationInterpolation::CubicSpline;
        out.interpolation = cubic ? animation::Interpolation::cubic_spline
                            : smp.interpolation == fastgltf::AnimationInterpolation::Step
                                ? animation::Interpolation::step
                                : animation::Interpolation::linear;

        const fastgltf::Accessor& out_acc = asset.accessors[smp.outputAccessor];
        std::vector<glm::vec4> raw;
        raw.reserve(out_acc.count);
        // validate_asset() allows SCALAR, VEC3 and VEC4 outputs; each is
        // read as its own type (a wider read would run past the view).
        if (out_acc.type == fastgltf::AccessorType::Vec4) {
            fastgltf::iterateAccessor<fastgltf::math::fvec4>(
                asset, out_acc, [&](fastgltf::math::fvec4 v) { raw.push_back(to_glm(v)); });
        } else if (out_acc.type == fastgltf::AccessorType::Scalar) {
            fastgltf::iterateAccessor<float>(
                asset, out_acc, [&](float v) { raw.emplace_back(v, 0.0F, 0.0F, 0.0F); });
        } else {
            fastgltf::iterateAccessor<fastgltf::math::fvec3>(
                asset, out_acc,
                [&](fastgltf::math::fvec3 v) { raw.emplace_back(to_glm(v), 0.0F); });
        }

        // Morph-target weights hold one value per target per key (times
        // three for CUBICSPLINE): kept whole so the sampler indices stay
        // intact; no channel reads them yet.
        const bool weights = out_acc.type == fastgltf::AccessorType::Scalar;
        if (weights) {
            out.output = std::move(raw);
        } else if (cubic) {
            // [inTangent, value, outTangent] per key (glTF 2.0 Appendix C).
            const std::size_t keys = std::min(out.input.size(), raw.size() / 3);
            out.output.reserve(keys);
            out.in_tangents.reserve(keys);
            out.out_tangents.reserve(keys);
            for (std::size_t k = 0; k < keys; ++k) {
                out.in_tangents.push_back(raw[k * 3]);
                out.output.push_back(raw[k * 3 + 1]);
                out.out_tangents.push_back(raw[k * 3 + 2]);
            }
        } else {
            out.output = std::move(raw);
        }

        // A sampler's output must hold one value per input key. Malformed
        // files can disagree; keep only the keys that have a value (the
        // sampler also clamps, but the duration must not outrun the data).
        if (!weights && out.output.size() != out.input.size()) {
            std::fprintf(stderr,
                         "[gltf] animation '%s': sampler has %zu keys but %zu values; "
                         "truncating\n",
                         clip.name.c_str(), out.input.size(), out.output.size());
            const std::size_t n = std::min(out.input.size(), out.output.size());
            out.input.resize(n);
            out.output.resize(n);
            if (cubic) {
                out.in_tangents.resize(n);
                out.out_tangents.resize(n);
            }
        }
        if (!out.input.empty()) {
            clip.duration = std::max(clip.duration, out.input.back());
        }
        clip.samplers.push_back(std::move(out));
    }

    clip.channels.reserve(anim.channels.size());
    const std::string clip_label = clip.name.empty() ? std::string("(unnamed)") : clip.name;
    for (const fastgltf::AnimationChannel& ch : anim.channels) {
        animation::AnimChannel out;
        out.target_node = ch.nodeIndex.has_value() ? static_cast<int>(ch.nodeIndex.value()) : -1;
        out.sampler = ch.samplerIndex;
        const std::string target =
            "'" + clip_label + "' node " + (ch.nodeIndex.has_value() ? std::to_string(*ch.nodeIndex) : "-");
        if (out.target_node < 0) {
            skipped.push_back(target + " (no target node)");
            continue;
        }
        switch (ch.path) {
        case fastgltf::AnimationPath::Translation:
            out.path = animation::AnimPath::translation;
            break;
        case fastgltf::AnimationPath::Rotation:
            out.path = animation::AnimPath::rotation;
            break;
        case fastgltf::AnimationPath::Scale:
            out.path = animation::AnimPath::scale;
            break;
        case fastgltf::AnimationPath::Weights: {
            if (auto why = bind_weights(asset, ch, clip); !why.empty()) {
                skipped.push_back(target + " weights (" + why + ")");
                continue;
            }
            out.path = animation::AnimPath::weights;
            break;
        }
        default:
            skipped.push_back(target + " (unsupported path)");
            continue;
        }
        clip.channels.push_back(out);
    }
    return clip;
}
} // namespace

[[nodiscard]] std::vector<animation::AnimClipAsset>
extract_animations(const fastgltf::Asset& asset, std::string_view label) {
    std::vector<animation::AnimClipAsset> out;
    out.reserve(asset.animations.size());
    std::vector<std::string> skipped;
    for (const fastgltf::Animation& anim : asset.animations) {
        out.push_back(extract_animation(asset, anim, skipped));
    }
    if (!skipped.empty()) { // one line per file, naming what will not play
        std::string list;
        for (std::size_t i = 0; i < skipped.size() && i < 16; ++i) {
            list += (i == 0 ? "" : ", ") + skipped[i];
        }
        if (skipped.size() > 16) list += ", ... (" + std::to_string(skipped.size() - 16) + " more)";
        std::fprintf(stderr, "[gltf] %.*s: %zu animation channel(s) not played: %s\n",
                     static_cast<int>(label.size()), label.data(), skipped.size(), list.c_str());
    }
    return out;
}

[[nodiscard]] std::expected<std::vector<animation::AnimClipAsset>, core::Error>
parse_and_extract_animations(fastgltf::GltfDataBuffer& data,
                             const std::filesystem::path& base_dir) {
    auto asset = parse_gltf(data, base_dir);
    if (!asset) return std::unexpected(asset.error());
    return extract_animations(*asset);
}


} // namespace gltf_detail

using namespace gltf_detail;

std::expected<std::vector<animation::SkeletonAsset>, core::Error>
GltfLoader::load_skeletons(const std::filesystem::path& path) {
    auto data = fastgltf::GltfDataBuffer::FromPath(path);
    if (data.error() != fastgltf::Error::None) {
        return fail("fastgltf: could not read '" + core::path_to_utf8(path) + "': " +
                    std::string(fastgltf::getErrorMessage(data.error())));
    }
    return parse_and_extract_skeletons(data.get(), path.parent_path());
}

std::expected<std::vector<animation::SkeletonAsset>, core::Error>
GltfLoader::load_skeletons_from_memory(std::span<const std::byte> bytes,
                                       const std::filesystem::path& base_dir) {
    auto data = fastgltf::GltfDataBuffer::FromBytes(bytes.data(), bytes.size());
    if (data.error() != fastgltf::Error::None) {
        return fail("fastgltf: could not wrap memory buffer: " +
                    std::string(fastgltf::getErrorMessage(data.error())));
    }
    return parse_and_extract_skeletons(data.get(), base_dir);
}

std::expected<std::vector<animation::AnimClipAsset>, core::Error>
GltfLoader::load_animations(const std::filesystem::path& path) {
    auto data = fastgltf::GltfDataBuffer::FromPath(path);
    if (data.error() != fastgltf::Error::None) {
        return fail("fastgltf: could not read '" + core::path_to_utf8(path) + "': " +
                    std::string(fastgltf::getErrorMessage(data.error())));
    }
    return parse_and_extract_animations(data.get(), path.parent_path());
}

std::expected<std::vector<animation::AnimClipAsset>, core::Error>
GltfLoader::load_animations_from_memory(std::span<const std::byte> bytes,
                                        const std::filesystem::path& base_dir) {
    auto data = fastgltf::GltfDataBuffer::FromBytes(bytes.data(), bytes.size());
    if (data.error() != fastgltf::Error::None) {
        return fail("fastgltf: could not wrap memory buffer: " +
                    std::string(fastgltf::getErrorMessage(data.error())));
    }
    return parse_and_extract_animations(data.get(), base_dir);
}

} // namespace engine::scene
