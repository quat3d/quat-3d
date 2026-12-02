// animation.pose — the current skeleton pose of a skinned model (ROADMAP
// A14.1, issue #333): every joint's transform, as the animation system last
// posed it, in world space or relative to its parent joint.

#define GLM_ENABLE_EXPERIMENTAL // glm/gtx/euler_angles.hpp
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/euler_angles.hpp>
#include <nlohmann/json.hpp>

#include "engine/animation/skeleton.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/skeleton_pose.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

constexpr std::size_t k_max_skins = 32;
constexpr std::size_t k_max_joint_names = 256;
constexpr std::size_t k_max_joints = 4096; // per reply, over every skin

// Position, rotation (Euler degrees, YXZ like the transform component, and a
// unit quaternion [x, y, z, w]) and scale of an affine matrix.
[[nodiscard]] Json trs_json(const glm::mat4& m) {
    glm::vec3 scale{glm::length(glm::vec3(m[0])), glm::length(glm::vec3(m[1])),
                    glm::length(glm::vec3(m[2]))};
    if (glm::determinant(glm::mat3(m)) < 0.0F) scale.x = -scale.x; // mirrored
    glm::mat3 rot(1.0F);
    for (glm::length_t c = 0; c < 3; ++c) {
        rot[c] = std::abs(scale[c]) > 1e-12F ? glm::vec3(m[c]) / scale[c] : glm::vec3(0.0F);
    }
    float yaw = 0.0F;
    float pitch = 0.0F;
    float roll = 0.0F;
    glm::extractEulerAngleYXZ(glm::mat4(rot), yaw, pitch, roll);
    const glm::quat q = glm::normalize(glm::quat_cast(rot));
    return Json{{"position", vec3_json(glm::vec3(m[3]))},
                {"rotation", vec3_json(glm::degrees(glm::vec3(pitch, yaw, roll)))},
                {"quaternion", Json::array({q.x, q.y, q.z, q.w})},
                {"scale", vec3_json(scale)}};
}

[[nodiscard]] std::string entity_name(const entt::registry& r, entt::entity e) {
    const auto* n = r.try_get<scene::Name>(e);
    return n != nullptr ? n->value : std::string();
}

// The requested names, duplicates dropped (a name repeated is still one joint).
[[nodiscard]] std::expected<std::vector<std::string>, RpcError> read_joint_names(const Json* list) {
    std::vector<std::string> names;
    if (list == nullptr || list->is_null()) return names;
    if (!list->is_array() || list->empty() || list->size() > k_max_joint_names) {
        return bad_params("joints: expected a non-empty array of at most " +
                          std::to_string(k_max_joint_names) + " joint names");
    }
    for (std::size_t i = 0; i < list->size(); ++i) {
        const Json& n = (*list)[i];
        if (!n.is_string() || n.get_ref<const std::string&>().empty() ||
            n.get_ref<const std::string&>().size() > 256) {
            return bad_params("joints[" + std::to_string(i) + "]: expected a joint name");
        }
        if (std::ranges::find(names, n.get_ref<const std::string&>()) == names.end()) {
            names.push_back(n.get<std::string>());
        }
    }
    return names;
}

// "mesh_a: Hips, Spine, … (52 joints); mesh_b: …": a sample of each skin's
// joints for error messages.
[[nodiscard]] std::string joint_samples(const entt::registry& r,
                                        const std::vector<entt::entity>& skins) {
    std::string out;
    for (const entt::entity s : skins) {
        const animation::SkeletonAsset& skeleton = *r.get<scene::SkinnedMesh>(s).skeleton;
        out += (out.empty() ? "" : "; ") + entity_name(r, s) + ": ";
        const std::size_t shown = std::min<std::size_t>(skeleton.joints.size(), 12);
        for (std::size_t i = 0; i < shown; ++i) out += (i == 0 ? "" : ", ") + skeleton.joints[i].name;
        if (shown < skeleton.joints.size()) out += ", …";
        out += " (" + std::to_string(skeleton.joints.size()) + " joints)";
    }
    return out;
}

[[nodiscard]] Json skin_json(const entt::registry& r, entt::entity e,
                             const std::vector<std::string>& wanted, scene::PoseSpace space,
                             std::size_t& budget) {
    const animation::SkeletonAsset& skeleton = *r.get<scene::SkinnedMesh>(e).skeleton;
    Json out = {{"entity", entity_json(e)},
                {"name", entity_name(r, e)},
                {"joint_count", skeleton.joints.size()}};
    // joint_matrices are written by the animation system every tick: before
    // the first one the skin has no pose to report.
    const std::vector<glm::mat4> pose = scene::skeleton_pose(r, e, space);
    out["posed"] = !pose.empty();
    Json joints = Json::array();
    bool cut = false;
    for (std::size_t i = 0; i < pose.size(); ++i) {
        const animation::Joint& j = skeleton.joints[i];
        if (!wanted.empty() && std::ranges::find(wanted, j.name) == wanted.end()) continue;
        if (budget == 0) {
            cut = true;
            break;
        }
        Json row = trs_json(pose[i]);
        row["index"] = i;
        row["name"] = j.name;
        row["parent"] = j.parent;
        joints.push_back(std::move(row));
        --budget;
    }
    out["joints"] = std::move(joints);
    if (cut) out["truncated"] = true; // re-query this skin (pass it as `entity`)
    return out;
}

RpcResult animation_pose(Context& ctx, const Json& params) {
    const entt::registry& r = ctx.scene->registry();
    core::JsonFields f(params, "");
    auto e = required_entity(f, r, "entity");
    const Json* joints_param = f.raw("joints");
    scene::PoseSpace space = scene::PoseSpace::world;
    static constexpr core::EnumName<scene::PoseSpace> k_spaces[] = {
        {"world", scene::PoseSpace::world}, {"local", scene::PoseSpace::local}};
    f.enumeration("space", space, k_spaces);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!e) return std::unexpected(e.error());
    auto wanted = read_joint_names(joints_param);
    if (!wanted) return std::unexpected(wanted.error());

    const std::vector<entt::entity> skins = scene::skinned_meshes_under(r, *e);
    if (skins.empty()) {
        return bad_params("entity: '" + entity_name(r, *e) +
                          "' has no skinned mesh in its subtree (animation.pose reads skeletons of "
                          "spawned glTF models; scene.query {all:[\"animator\"]} finds them)");
    }
    if (skins.size() > k_max_skins) {
        return bad_params("entity: its subtree has " + std::to_string(skins.size()) +
                          " skinned meshes; at most " + std::to_string(k_max_skins) +
                          " are reported per call (pass one of them as `entity`)");
    }
    // Every requested name must be a joint of some skin: checked against the
    // skeletons, so the joint budget below can never turn into a false error.
    for (std::size_t i = 0; i < wanted->size(); ++i) {
        const bool known = std::ranges::any_of(
            skins, [&](entt::entity s) { return scene::find_joint(r, s, (*wanted)[i]).has_value(); });
        if (!known) {
            return bad_params("joints: no joint named '" + (*wanted)[i] + "' (" + joint_samples(r, skins) +
                              ")");
        }
    }

    std::size_t budget = k_max_joints;
    bool truncated = false;
    Json out_skins = Json::array();
    for (const entt::entity s : skins) {
        Json skin = skin_json(r, s, *wanted, space, budget);
        truncated = truncated || skin.contains("truncated");
        out_skins.push_back(std::move(skin));
    }
    Json out = {{"entity", entity_json(*e)},
                {"space", space == scene::PoseSpace::world ? "world" : "local"},
                {"skins", std::move(out_skins)}};
    if (truncated) out["truncated"] = true;
    return out;
}

} // namespace

void register_animation_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("animation.pose",
                      "Skeleton pose of a skinned model: {entity, joints?: [names], space?: "
                      "world|local} -> {entity, space, skins:[{entity, name, joint_count, posed, "
                      "joints:[{index, name, parent, position, rotation, quaternion, scale}]}]}.",
                      [ctx](const Json& p) { return animation_pose(*ctx, p); });
}

} // namespace engine::remote::world
