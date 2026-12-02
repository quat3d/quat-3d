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
#include "internal.hpp"

namespace engine::remote::world {

namespace {

constexpr std::size_t k_max_skins = 32;
constexpr std::size_t k_max_joint_names = 256;
constexpr std::size_t k_max_joints = 4096; // per reply, over every skin

enum class Space : std::uint8_t { world, local };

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

// The skinned meshes `root` shows: itself and its descendants.
[[nodiscard]] std::vector<entt::entity> skins_under(const entt::registry& r, entt::entity root) {
    std::vector<entt::entity> out;
    for (const entt::entity e : subtree(r, root)) {
        const auto* sm = r.try_get<scene::SkinnedMesh>(e);
        if (sm != nullptr && sm->skeleton.valid() && sm->skeleton.is_loaded()) out.push_back(e);
    }
    return out;
}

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
        names.push_back(n.get<std::string>());
    }
    return names;
}

// "a, b, c, … (N joints)": a sample of a skeleton's names for error messages.
[[nodiscard]] std::string joint_sample(const animation::SkeletonAsset& skeleton) {
    std::string out;
    const std::size_t shown = std::min<std::size_t>(skeleton.joints.size(), 16);
    for (std::size_t i = 0; i < shown; ++i) out += (i == 0 ? "" : ", ") + skeleton.joints[i].name;
    if (shown < skeleton.joints.size()) out += ", …";
    return out + " (" + std::to_string(skeleton.joints.size()) + " joints)";
}

[[nodiscard]] Json skin_json(const entt::registry& r, entt::entity e,
                             const std::vector<std::string>& wanted, Space space,
                             std::vector<bool>& found, std::size_t& budget) {
    const scene::SkinnedMesh& sm = r.get<scene::SkinnedMesh>(e);
    const animation::SkeletonAsset& skeleton = *sm.skeleton;
    Json out = {{"entity", entity_json(e)},
                {"name", entity_name(r, e)},
                {"joint_count", skeleton.joints.size()}};
    // joint_matrices are skinning matrices (joint world * inverse bind); the
    // animation system writes them every tick, so before the first one the
    // model has no pose to report.
    if (sm.joint_matrices.size() != skeleton.joints.size()) {
        out["posed"] = false;
        out["joints"] = Json::array();
        return out;
    }
    std::vector<glm::mat4> world(skeleton.joints.size());
    for (std::size_t i = 0; i < world.size(); ++i) {
        world[i] = sm.joint_matrices[i] * glm::inverse(skeleton.joints[i].inverse_bind);
    }
    const glm::mat4 entity_world = world_matrix(r, e);
    Json joints = Json::array();
    for (std::size_t i = 0; i < skeleton.joints.size() && budget > 0; ++i) {
        const animation::Joint& j = skeleton.joints[i];
        if (!wanted.empty()) {
            const auto it = std::ranges::find(wanted, j.name);
            if (it == wanted.end()) continue;
            found[static_cast<std::size_t>(it - wanted.begin())] = true;
        }
        glm::mat4 m = world[i];
        if (space == Space::local) {
            const glm::mat4 parent = j.parent >= 0 && static_cast<std::size_t>(j.parent) < world.size()
                                         ? world[static_cast<std::size_t>(j.parent)]
                                         : entity_world;
            m = glm::inverse(parent) * m;
        }
        Json row = trs_json(m);
        row["index"] = i;
        row["name"] = j.name;
        row["parent"] = j.parent;
        joints.push_back(std::move(row));
        --budget;
    }
    out["posed"] = true;
    out["joints"] = std::move(joints);
    return out;
}

RpcResult animation_pose(Context& ctx, const Json& params) {
    const entt::registry& r = ctx.scene->registry();
    core::JsonFields f(params, "");
    auto e = required_entity(f, r, "entity");
    const Json* joints_param = f.raw("joints");
    Space space = Space::world;
    static constexpr core::EnumName<Space> k_spaces[] = {{"world", Space::world},
                                                         {"local", Space::local}};
    f.enumeration("space", space, k_spaces);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!e) return std::unexpected(e.error());
    auto wanted = read_joint_names(joints_param);
    if (!wanted) return std::unexpected(wanted.error());

    const std::vector<entt::entity> skins = skins_under(r, *e);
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

    std::vector<bool> found(wanted->size(), false);
    std::size_t budget = k_max_joints;
    Json out_skins = Json::array();
    for (const entt::entity s : skins) {
        out_skins.push_back(skin_json(r, s, *wanted, space, found, budget));
    }
    for (std::size_t i = 0; i < found.size(); ++i) {
        if (found[i]) continue;
        return bad_params("joints[" + std::to_string(i) + "]: no joint named '" + (*wanted)[i] +
                          "' (joints: " +
                          joint_sample(*r.get<scene::SkinnedMesh>(skins.front()).skeleton) + ")");
    }
    Json out = {{"entity", entity_json(*e)},
                {"space", space == Space::world ? "world" : "local"},
                {"skins", std::move(out_skins)}};
    if (budget == 0) out["truncated"] = true;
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
