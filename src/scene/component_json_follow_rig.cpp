// Component JSON codec: follow_rig and follow_rig_input (G15.2).

#include "component_json_follow_rig.hpp"

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>

#include <entt/entity/registry.hpp>

#include "engine/scene/components.hpp"

namespace engine::scene::detail {

namespace {

using json = nlohmann::json;
using core::JsonFields;

constexpr float k_max_coord = 1.0e4F; // offsets, metres
constexpr std::size_t k_max_name = 256;

[[nodiscard]] json vec3_json(const glm::vec3& v) { return json::array({v.x, v.y, v.z}); }

// `e`'s name when no other entity has it, else empty: only a unique name can
// stand for the entity in a scene file.
[[nodiscard]] std::string unique_name(const entt::registry& r, entt::entity e) {
    const auto* n = r.try_get<Name>(e);
    if (n == nullptr || n->value.empty()) return {};
    for (auto [other, name] : r.view<const Name>().each()) {
        if (other != e && name.value == n->value) return {};
    }
    return n->value;
}

[[nodiscard]] json entity_or_null(entt::entity e) {
    return e == entt::null ? json(nullptr) : json(entt::to_integral(e));
}

// `target`: a unique entity name (kept, and re-resolved when the entity is
// gone: scene files refer by name), an entity id, or null.
void read_target(JsonFields& f, const entt::registry& r, entt::entity self, FollowRig& rig) {
    const json* v = f.raw("target");
    if (v == nullptr) return;
    if (v->is_null()) {
        rig.target = entt::null;
        rig.target_name.clear();
        return;
    }
    if (v->is_string()) {
        const std::string& name = v->get_ref<const std::string&>();
        if (name.empty() || name.size() > k_max_name) {
            f.fail("target", "expected a non-empty entity name of at most 256 bytes");
            return;
        }
        entt::entity found = entt::null;
        int matches = 0;
        for (auto [e, n] : r.view<const Name>().each()) {
            if (n.value != name) continue;
            found = e;
            ++matches;
        }
        if (matches > 1) {
            f.fail("target", "'" + name + "' names " + std::to_string(matches) + " entities; use an id");
            return;
        }
        if (found == self) {
            f.fail("target", "a follow rig cannot follow its own entity");
            return;
        }
        // Not found yet is fine: a scene file may list the target later; the
        // system resolves the name when it appears.
        rig.target = found;
        rig.target_name = name;
        return;
    }
    std::int64_t id = 0;
    if (!JsonFields::read_int(*v, id) || id < 0 ||
        id > static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max())) {
        f.fail("target", "expected an entity name, an entity id, or null");
        return;
    }
    const auto e = static_cast<entt::entity>(static_cast<std::uint32_t>(id));
    if (!r.valid(e)) {
        f.fail("target", "no entity with id " + std::to_string(id));
        return;
    }
    if (e == self) {
        f.fail("target", "a follow rig cannot follow its own entity");
        return;
    }
    rig.target = e;
    rig.target_name = unique_name(r, e); // empty: the id is kept instead
}

void read_offset(JsonFields& f, std::string_view key, glm::vec3& out) {
    glm::vec3 v = out;
    f.vec3(key, v);
    if (glm::any(glm::greaterThan(glm::abs(v), glm::vec3(k_max_coord)))) {
        f.fail(key, "expected offsets within 10000 metres");
        return;
    }
    out = v;
}

} // namespace

json encode_follow_rig(const entt::registry& registry, const FollowRig& r, bool runtime) {
    // The name when it still names exactly this entity (scene files refer by
    // name); otherwise the live entity's id; else the name, unresolved yet.
    json target = nullptr;
    const bool live = r.target != entt::null && registry.valid(r.target);
    if (live) {
        const std::string name = unique_name(registry, r.target);
        target = !name.empty() && name == r.target_name ? json(name) : json(entt::to_integral(r.target));
    } else if (!r.target_name.empty()) {
        target = r.target_name;
    }
    json out = {{"target", target},
                {"pivot_offset", vec3_json(r.pivot_offset)},
                {"shoulder_offset", r.shoulder_offset},
                {"look_height", r.look_height},
                {"yaw_deg", r.yaw_deg},
                {"pitch_deg", r.pitch_deg},
                {"distance", r.distance},
                {"min_distance", r.min_distance},
                {"max_distance", r.max_distance},
                {"min_pitch_deg", r.min_pitch_deg},
                {"max_pitch_deg", r.max_pitch_deg},
                {"position_halflife_s", r.position_halflife_s},
                {"vertical_halflife_s", r.vertical_halflife_s},
                {"rotation_halflife_s", r.rotation_halflife_s},
                {"zoom_halflife_s", r.zoom_halflife_s},
                {"shoulder_halflife_s", r.shoulder_halflife_s},
                {"look_ahead_s", r.look_ahead_s},
                {"look_ahead_max", r.look_ahead_max},
                {"look_ahead_halflife_s", r.look_ahead_halflife_s},
                {"snap_distance", r.snap_distance},
                {"collision", r.collision},
                {"collision_radius", r.collision_radius},
                {"collision_min_distance", r.collision_min_distance},
                {"collision_ease_out_halflife_s", r.collision_ease_out_halflife_s},
                {"focus_lens", r.focus_lens}};
    if (!runtime) return out;
    // Read-only: the resolved target, and where the camera is now (the
    // damped pose after collision).
    out["target_entity"] =
        entity_or_null(r.target != entt::null && registry.valid(r.target) ? r.target : entt::entity{entt::null});
    const FollowRigState& s = r.state;
    if (s.valid) {
        out["current"] = {{"pivot", vec3_json(s.pivot)},
                          {"yaw_deg", s.yaw_deg},
                          {"pitch_deg", s.pitch_deg},
                          {"distance", std::exp(s.log_distance)},
                          {"shoulder", s.shoulder},
                          {"eye", vec3_json(s.eye)},
                          {"aim", vec3_json(s.aim)},
                          {"collision_distance", s.distance},
                          {"blocked", s.blocked},
                          {"too_close", s.too_close}};
    }
    return out;
}

void decode_follow_rig(JsonFields& f, const entt::registry& registry, entt::entity self, FollowRig& r) {
    (void)f.raw("current");       // read-only, written back by scene files: ignored
    (void)f.raw("target_entity"); // read-only
    read_target(f, registry, self, r);
    read_offset(f, "pivot_offset", r.pivot_offset);
    f.number("shoulder_offset", r.shoulder_offset, -k_max_coord, k_max_coord);
    f.number("look_height", r.look_height, -k_max_coord, k_max_coord);
    f.number("yaw_deg", r.yaw_deg, -3600.0F, 3600.0F);
    f.number("pitch_deg", r.pitch_deg, -89.0F, 89.0F);
    f.number("distance", r.distance, 0.01F, 1.0e4F);
    f.number("min_distance", r.min_distance, 0.01F, 1.0e4F);
    f.number("max_distance", r.max_distance, 0.01F, 1.0e4F);
    f.number("min_pitch_deg", r.min_pitch_deg, -89.0F, 89.0F);
    f.number("max_pitch_deg", r.max_pitch_deg, -89.0F, 89.0F);
    f.number("position_halflife_s", r.position_halflife_s, 0.0F, 10.0F);
    f.number("vertical_halflife_s", r.vertical_halflife_s, 0.0F, 10.0F);
    f.number("rotation_halflife_s", r.rotation_halflife_s, 0.0F, 10.0F);
    f.number("zoom_halflife_s", r.zoom_halflife_s, 0.0F, 10.0F);
    f.number("shoulder_halflife_s", r.shoulder_halflife_s, 0.0F, 10.0F);
    f.number("look_ahead_s", r.look_ahead_s, 0.0F, 10.0F);
    f.number("look_ahead_max", r.look_ahead_max, 0.0F, 100.0F);
    f.number("look_ahead_halflife_s", r.look_ahead_halflife_s, 0.0F, 10.0F);
    f.number("snap_distance", r.snap_distance, 0.01F, 1.0e6F);
    f.boolean("collision", r.collision);
    f.number("collision_radius", r.collision_radius, 0.0F, 10.0F);
    f.number("collision_min_distance", r.collision_min_distance, 0.0F, 100.0F);
    f.number("collision_ease_out_halflife_s", r.collision_ease_out_halflife_s, 0.0F, 10.0F);
    f.boolean("focus_lens", r.focus_lens);
    if (r.max_distance < r.min_distance) f.fail("max_distance", "must be >= min_distance");
    if (r.max_pitch_deg < r.min_pitch_deg) f.fail("max_pitch_deg", "must be >= min_pitch_deg");
}

json encode_follow_rig_input(const FollowRigInput& in) {
    return {{"orbit", in.orbit},
            {"pitch", in.pitch},
            {"orbit_delta", in.orbit_delta},
            {"pitch_delta", in.pitch_delta},
            {"zoom", in.zoom},
            {"orbit_speed_deg", in.orbit_speed_deg},
            {"pitch_speed_deg", in.pitch_speed_deg},
            {"orbit_delta_deg", in.orbit_delta_deg},
            {"invert_pitch", in.invert_pitch},
            {"zoom_step", in.zoom_step}};
}

void decode_follow_rig_input(JsonFields& f, FollowRigInput& in) {
    f.string("orbit", in.orbit, 64);
    f.string("pitch", in.pitch, 64);
    f.string("orbit_delta", in.orbit_delta, 64);
    f.string("pitch_delta", in.pitch_delta, 64);
    f.string("zoom", in.zoom, 64);
    f.number("orbit_speed_deg", in.orbit_speed_deg, 0.0F, 3600.0F);
    f.number("pitch_speed_deg", in.pitch_speed_deg, 0.0F, 3600.0F);
    f.number("orbit_delta_deg", in.orbit_delta_deg, -100.0F, 100.0F);
    f.boolean("invert_pitch", in.invert_pitch);
    f.number("zoom_step", in.zoom_step, 1.001F, 4.0F);
}

} // namespace engine::scene::detail
