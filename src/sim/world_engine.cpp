// The engine's command kinds, systems and state blocks (engine/sim/world.hpp).

#include <algorithm>
#include <string>

#include "engine/sim/bytes.hpp"
#include "engine/sim/world.hpp"

namespace engine::sim {

namespace {

bool in_world(FixVec2 p) { return SimWorld::in_world(p); }

std::expected<void, core::Error> validate_spawn(const SimWorld& world, const Command& c) {
    if (!c.units.empty()) return std::unexpected(core::make_error("takes no units"));
    auto spawn = decode_spawn(c.data);
    if (!spawn) return std::unexpected(spawn.error());
    if (spawn->def.empty()) return std::unexpected(core::make_error("def is empty"));
    if (spawn->positions.empty()) return std::unexpected(core::make_error("no positions"));
    if (spawn->radius <= Fix32::zero()) return std::unexpected(core::make_error("radius must be positive"));
    for (std::size_t i = 0; i < spawn->positions.size(); ++i) {
        if (!in_world(spawn->positions[i])) {
            return std::unexpected(core::make_error("positions[" + std::to_string(i) + "] is outside ±16384"));
        }
    }
    if (!world.defs().find(spawn->def) && world.defs().size() >= DefTable::k_max_defs) {
        return std::unexpected(core::make_error("too many unit definitions in this match"));
    }
    return {};
}

// Total: a payload that would not validate (a forged replay) spawns
// nothing, or skips the positions outside the world.
void apply_spawn(SimWorld& world, const Command& c) {
    auto spawn = decode_spawn(c.data);
    if (!spawn || spawn->def.empty() || spawn->radius <= Fix32::zero()) return;
    const auto def = world.defs().intern(spawn->def);
    if (!def) return;
    UnitSpawn u;
    u.def = *def;
    u.team = spawn->team;
    u.owner = spawn->owner;
    u.facing = spawn->facing;
    u.radius = spawn->radius;
    for (const FixVec2& p : spawn->positions) {
        if (!in_world(p)) continue;
        u.pos = p;
        world.units().add(world.allocate_id(), u);
    }
}

std::expected<void, core::Error> validate_remove(const SimWorld&, const Command& c) {
    if (c.units.empty()) return std::unexpected(core::make_error("no units"));
    return {};
}

void apply_remove(SimWorld& world, const Command& c) { world.units().remove(c.units); }

// pos += vel * dt, in SimId order, clamped to the world's coordinate range.
// The sum is formed in int64, so a fast unit at a low tick rate (dt = 1 at
// 1 Hz) clamps at the edge instead of wrapping to the far side.
std::int32_t step_axis(Fix32 pos, Fix32 vel, Fix32 dt) {
    const std::int64_t next = static_cast<std::int64_t>(pos.raw()) + detail::mul_q16(vel.raw(), dt.raw());
    return static_cast<std::int32_t>(
        std::clamp<std::int64_t>(next, -SimWorld::k_max_coordinate_raw, SimWorld::k_max_coordinate_raw));
}

void integrate(SimWorld& world) {
    UnitTable& u = world.units();
    const Fix32 dt = world.dt();
    for (std::size_t i = 0; i < u.size(); ++i) {
        if (u.vel[i] == FixVec2{}) continue;
        u.pos[i] = {Fix32::from_raw(step_axis(u.pos[i].x, u.vel[i].x, dt)),
                    Fix32::from_raw(step_axis(u.pos[i].y, u.vel[i].y, dt))};
    }
}

} // namespace

void SimWorld::register_engine() {
    // Registration of fixed engine names cannot fail.
    (void)register_command(static_cast<std::uint16_t>(CommandKind::spawn),
                           CommandHandler{"spawn", validate_spawn, apply_spawn});
    (void)register_command(static_cast<std::uint16_t>(CommandKind::remove),
                           CommandHandler{"remove", validate_remove, apply_remove});
    (void)register_system("integrate", integrate);
    (void)add_block("sim.core", StateBlock{[](const SimWorld& w, ByteWriter& out) { w.save_core(out); },
                                           [](SimWorld& w, ByteReader& in) { return w.load_core(in); }});
    (void)add_block("sim.defs", StateBlock{[](const SimWorld& w, ByteWriter& out) { w.defs().save(out); },
                                           [](SimWorld& w, ByteReader& in) { return w.defs().load(in); }});
    (void)add_block("sim.units", StateBlock{[](const SimWorld& w, ByteWriter& out) { w.units().save(out); },
                                            [](SimWorld& w, ByteReader& in) { return w.units().load(in); }});
}

} // namespace engine::sim
