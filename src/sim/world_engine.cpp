// The engine's command kinds, systems and state blocks (engine/sim/world.hpp).

#include <string>

#include "engine/sim/bytes.hpp"
#include "engine/sim/world.hpp"

namespace engine::sim {

namespace {

// Positions must stay inside the range where vector products are exact
// (engine/sim/fixed.hpp): ±16 384 units.
constexpr std::int32_t k_max_coordinate_raw = (std::int32_t{1} << 30) - 1;

bool in_world(FixVec2 p) {
    return p.x.raw() >= -k_max_coordinate_raw && p.x.raw() <= k_max_coordinate_raw &&
           p.y.raw() >= -k_max_coordinate_raw && p.y.raw() <= k_max_coordinate_raw;
}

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

void apply_spawn(SimWorld& world, const Command& c) {
    auto spawn = decode_spawn(c.data);
    if (!spawn) return;
    const auto def = world.defs().intern(spawn->def);
    if (!def) return;
    UnitSpawn u;
    u.def = *def;
    u.team = spawn->team;
    u.owner = spawn->owner;
    u.facing = spawn->facing;
    u.radius = spawn->radius;
    for (const FixVec2& p : spawn->positions) {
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
void integrate(SimWorld& world) {
    UnitTable& u = world.units();
    const Fix32 dt = world.dt();
    const Fix32 lim = Fix32::from_raw(k_max_coordinate_raw);
    for (std::size_t i = 0; i < u.size(); ++i) {
        if (u.vel[i] == FixVec2{}) continue;
        const FixVec2 p = u.pos[i] + u.vel[i] * dt;
        u.pos[i] = {clamp(p.x, -lim, lim), clamp(p.y, -lim, lim)};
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
    (void)add_block("sim.commands",
                    StateBlock{[](const SimWorld& w, ByteWriter& out) { w.save_commands(out); },
                               [](SimWorld& w, ByteReader& in) { return w.load_commands(in); }});
    (void)add_block("sim.defs", StateBlock{[](const SimWorld& w, ByteWriter& out) { w.defs().save(out); },
                                           [](SimWorld& w, ByteReader& in) { return w.defs().load(in); }});
    (void)add_block("sim.units", StateBlock{[](const SimWorld& w, ByteWriter& out) { w.units().save(out); },
                                            [](SimWorld& w, ByteReader& in) { return w.units().load(in); }});
}

} // namespace engine::sim
