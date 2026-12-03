// Command encoding (engine/sim/command.hpp).

#include "engine/sim/command.hpp"

#include <string>

#include "engine/sim/angle.hpp"
#include "engine/sim/bytes.hpp"
#include "engine/sim/units.hpp"

namespace engine::sim {

namespace {
constexpr std::uint8_t k_command_version = 1;
}

void encode(ByteWriter& w, const Command& c) {
    w.u8(k_command_version);
    w.u32(c.tick);
    w.u8(c.player);
    w.u32(c.sequence);
    w.u16(c.kind);
    w.u16(c.flags);
    w.u32(static_cast<std::uint32_t>(c.units.size()));
    for (const SimId id : c.units) w.id(id);
    w.u8(static_cast<std::uint8_t>(c.target.kind));
    w.vec(c.target.point);
    w.id(c.target.unit);
    w.u32(c.param);
    w.u32(static_cast<std::uint32_t>(c.data.size()));
    w.raw(c.data);
}

std::expected<Command, core::Error> decode_command(ByteReader& r) {
    const std::uint8_t version = r.u8();
    if (r.ok() && version != k_command_version) {
        return std::unexpected(core::make_error("command: unsupported version " + std::to_string(version)));
    }
    Command c;
    c.tick = r.u32();
    c.player = r.u8();
    c.sequence = r.u32();
    c.kind = r.u16();
    c.flags = r.u16();
    const std::uint32_t n_units = r.u32();
    if (!r.ok()) return std::unexpected(core::make_error("command: truncated"));
    if (n_units > k_max_command_units || n_units > r.remaining() / 4U) {
        return std::unexpected(core::make_error("command: too many units (" + std::to_string(n_units) + ")"));
    }
    c.units.reserve(n_units);
    for (std::uint32_t i = 0; i < n_units; ++i) c.units.push_back(r.id());
    const std::uint8_t target = r.u8();
    if (r.ok() && target > static_cast<std::uint8_t>(TargetKind::unit)) {
        return std::unexpected(core::make_error("command: unknown target kind " + std::to_string(target)));
    }
    c.target.kind = static_cast<TargetKind>(target);
    c.target.point = r.vec();
    c.target.unit = r.id();
    c.param = r.u32();
    const std::uint32_t n_data = r.u32();
    if (!r.ok()) return std::unexpected(core::make_error("command: truncated"));
    if (n_data > k_max_command_data) {
        return std::unexpected(core::make_error("command: payload too large (" + std::to_string(n_data) + " bytes)"));
    }
    const auto bytes = r.take(n_data);
    if (!r.ok()) return std::unexpected(core::make_error("command: truncated"));
    c.data.assign(bytes.begin(), bytes.end());
    return c;
}

std::vector<std::byte> encode_spawn(const SpawnData& s) {
    ByteWriter w;
    w.str(s.def);
    w.u8(s.team);
    w.u8(s.owner);
    w.angle(s.facing);
    w.fix(s.radius);
    w.u32(static_cast<std::uint32_t>(s.positions.size()));
    for (const FixVec2& p : s.positions) w.vec(p);
    return w.take();
}

std::expected<SpawnData, core::Error> decode_spawn(const std::vector<std::byte>& data) {
    ByteReader r(data);
    SpawnData s;
    s.def = r.str(DefTable::k_max_name);
    s.team = r.u8();
    s.owner = r.u8();
    s.facing = r.angle();
    s.radius = r.fix();
    const std::uint32_t n = r.u32();
    if (!r.ok()) return std::unexpected(core::make_error("spawn: truncated payload"));
    if (n > SpawnData::k_max_units || n > r.remaining() / 8U) {
        return std::unexpected(core::make_error("spawn: too many positions (" + std::to_string(n) + ")"));
    }
    s.positions.reserve(n);
    for (std::uint32_t i = 0; i < n; ++i) s.positions.push_back(r.vec());
    if (!r.ok() || !r.at_end()) return std::unexpected(core::make_error("spawn: malformed payload"));
    return s;
}

} // namespace engine::sim
