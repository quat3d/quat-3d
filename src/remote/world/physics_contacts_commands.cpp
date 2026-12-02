// physics.contacts — what an entity touches right now (ROADMAP A14.2, issue
// #330): the body pairs the physics world's contact tracking keeps between
// contact_added and contact_removed (and sensor overlaps), so a model can ask
// "is the player on the ground / in the trigger" without replaying events.

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/physics/physics_world.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

constexpr std::size_t k_max_contacts = 256;

RpcResult physics_contacts(Context& ctx, const Json& params) {
    const entt::registry& r = ctx.scene->registry();
    core::JsonFields f(params, "");
    auto e = required_entity(f, r, "entity");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!e) return std::unexpected(e.error());
    const physics::PhysicsWorld* world = ctx.services.physics_world ? ctx.services.physics_world() : nullptr;
    if (world == nullptr) {
        return unavailable("the physics world (contacts exist while playing: sim.play)");
    }
    std::vector<physics::PhysicsWorld::ActiveContact> contacts =
        world->contacts_of(static_cast<std::uint32_t>(entt::to_integral(*e)));
    // Oldest first, then by the other body: deterministic.
    std::ranges::sort(contacts, [](const auto& a, const auto& b) {
        return a.since_step != b.since_step ? a.since_step < b.since_step : a.other_body < b.other_body;
    });
    const std::uint64_t now = world->step_count();
    const double step_s = now > 0 ? world->simulated_time() / static_cast<double>(now) : 1.0 / 120.0;
    Json out = Json::array();
    for (std::size_t i = 0; i < contacts.size() && i < k_max_contacts; ++i) {
        const auto& c = contacts[i];
        Json row = {{"kind", c.trigger ? "trigger" : "contact"},
                    {"entity", nullptr},
                    {"point", vec3_json(c.point)},
                    {"normal", vec3_json(c.normal)},
                    {"age_s", static_cast<double>(now - std::min(now, c.since_step)) * step_s},
                    {"sleeping", c.sleeping}};
        // The other side's entity (null: static world geometry no entity owns,
        // or an entity destroyed since).
        const auto other = static_cast<entt::entity>(c.other_owner);
        if (c.other_owner != physics::PhysicsWorld::no_owner && r.valid(other)) {
            row["entity"] = entity_json(other);
            const auto* n = r.try_get<scene::Name>(other);
            row["name"] = n != nullptr ? n->value : std::string();
        }
        out.push_back(std::move(row));
    }
    Json reply = {{"entity", entity_json(*e)}, {"contacts", std::move(out)}, {"total", contacts.size()}};
    if (contacts.size() > k_max_contacts) reply["truncated"] = true;
    return reply;
}

} // namespace

void register_physics_contacts_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("physics.contacts",
                      "What an entity touches now: {entity} -> {entity, contacts:[{kind: contact|trigger, "
                      "entity, name?, point, normal, age_s, sleeping}], total, truncated?}. Play mode only.",
                      [ctx](const Json& p) { return physics_contacts(*ctx, p); });
}

} // namespace engine::remote::world
