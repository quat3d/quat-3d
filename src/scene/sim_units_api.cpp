// units.spawn / units.query: creating and reading simulation units
// (engine/scene/sim_api.hpp; docs/design/rts.md §12).

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "engine/scene/sim_api.hpp"
#include "engine/scene/sim_session.hpp"
#include "engine/sim/convert.hpp"
#include "scene/sim_api_internal.hpp"

namespace engine::scene {

using nlohmann::json;
using namespace sim_api_detail;

namespace {

// Ground-plane coordinates (world X / Z) accepted from requests: inside the
// range where the sim's vector products are exact (engine/sim/fixed.hpp).
constexpr double k_max_coordinate = 16000.0;

std::expected<sim::FixVec2, SimApiError> read_point(const json& v, const std::string& field) {
    double x = 0.0;
    double z = 0.0;
    if (!v.is_array() || v.size() != 2 || !core::JsonFields::read_double(v[0], x) ||
        !core::JsonFields::read_double(v[1], z) || x < -k_max_coordinate || x > k_max_coordinate ||
        z < -k_max_coordinate || z > k_max_coordinate) {
        return invalid(field + ": expected [x, z] with each in [-16000, 16000]");
    }
    return sim::FixVec2{*sim::fix_from_double(x), *sim::fix_from_double(z)};
}

std::expected<std::vector<sim::FixVec2>, SimApiError> read_positions(const json& v) {
    if (!v.is_array() || v.empty() || v.size() > sim::SpawnData::k_max_units) {
        return invalid("units.spawn.positions: expected 1 to 10000 [x, z] points");
    }
    std::vector<sim::FixVec2> out;
    out.reserve(v.size());
    for (std::size_t i = 0; i < v.size(); ++i) {
        auto p = read_point(v[i], "units.spawn.positions[" + std::to_string(i) + "]");
        if (!p) return std::unexpected(p.error());
        out.push_back(*p);
    }
    return out;
}

std::expected<std::vector<sim::FixVec2>, SimApiError> read_grid(const json& v) {
    core::JsonFields g(v, "units.spawn.grid");
    std::uint32_t cols = 0;
    std::uint32_t rows = 0;
    double spacing = 2.0;
    g.integer("cols", cols, 1, 10000).integer("rows", rows, 1, 10000).number("spacing", spacing, 0.01, 1000.0);
    const json* origin = g.raw("origin");
    if (auto ok = finish(g); !ok) return std::unexpected(ok.error());
    if (origin == nullptr || cols == 0U || rows == 0U) {
        return invalid("units.spawn.grid: needs origin [x, z], cols and rows (spacing defaults to 2)");
    }
    if (static_cast<std::uint64_t>(cols) * rows > sim::SpawnData::k_max_units) {
        return invalid("units.spawn.grid: cols * rows must be at most 10000");
    }
    auto o = read_point(*origin, "units.spawn.grid.origin");
    if (!o) return std::unexpected(o.error());
    const double ox = sim::to_double(o->x);
    const double oz = sim::to_double(o->y);
    std::vector<sim::FixVec2> out;
    out.reserve(static_cast<std::size_t>(cols) * rows);
    for (std::uint32_t r = 0; r < rows; ++r) {
        for (std::uint32_t c = 0; c < cols; ++c) {
            const double x = ox + spacing * c;
            const double z = oz + spacing * r;
            if (x > k_max_coordinate || z > k_max_coordinate) {
                return invalid("units.spawn.grid: the grid reaches past 16000");
            }
            out.push_back({*sim::fix_from_double(x), *sim::fix_from_double(z)});
        }
    }
    return out;
}

json unit_json(const SimSession& s, std::size_t i) {
    const sim::UnitTable& u = s.world().units();
    const entt::entity e = s.entity_of(u.id[i]);
    return json{{"sim_id", u.id[i].value},
                {"id", e == entt::null ? json(nullptr) : json(entt::to_integral(e))},
                {"def", std::string(s.world().defs().name(u.def[i]))},
                {"team", u.team[i]},
                {"player", u.owner[i]},
                {"pos", {sim::to_double(u.pos[i].x), sim::to_double(u.pos[i].y)}},
                {"vel", {sim::to_double(u.vel[i].x), sim::to_double(u.vel[i].y)}},
                {"facing_deg", sim::to_degrees(u.facing[i])},
                {"radius", sim::to_double(u.radius[i])}};
}

} // namespace

SimApiResult units_spawn(entt::registry& registry, const json& params) {
    core::JsonFields f(params, "units.spawn");
    sim::SpawnData spawn;
    std::uint32_t team = 0;
    std::uint32_t player = 0;
    double facing_deg = 0.0;
    double radius = 0.5;
    f.string("def", spawn.def, sim::DefTable::k_max_name)
        .integer("team", team, 0, 255)
        .integer("player", player, 0, 255)
        .number("facing_deg", facing_deg, -360000.0, 360000.0)
        .number("radius", radius, 0.01, 1000.0);
    const json* positions = f.raw("positions");
    const json* grid = f.raw("grid");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (spawn.def.empty()) return invalid("units.spawn.def: required (the unit definition's name)");
    if ((positions == nullptr) == (grid == nullptr)) {
        return invalid("units.spawn: give exactly one of positions ([[x, z], ...]) or grid ({origin, cols, rows, spacing})");
    }
    auto s = session(registry);
    if (!s) return std::unexpected(s.error());
    if ((*s)->replay() != nullptr) {
        // A live command would interleave with the recorded ones (and could
        // take a recorded command's sequence number).
        return invalid("units.spawn: a replay is playing (sim.status.replay); commands are refused until it ends");
    }
    auto points = positions != nullptr ? read_positions(*positions) : read_grid(*grid);
    if (!points) return std::unexpected(points.error());
    spawn.positions = std::move(*points);
    spawn.team = static_cast<std::uint8_t>(team);
    spawn.owner = static_cast<std::uint8_t>(player);
    spawn.facing = *sim::angle_from_degrees(facing_deg);
    spawn.radius = *sim::fix_from_double(radius);
    sim::Command c;
    c.kind = static_cast<std::uint16_t>(sim::CommandKind::spawn);
    c.player = static_cast<std::uint8_t>(player);
    c.data = sim::encode_spawn(spawn);
    auto stamp = (*s)->world().submit(std::move(c));
    if (!stamp) return invalid("units.spawn: " + stamp.error().message);
    return json{{"tick", stamp->tick}, {"sequence", stamp->sequence}, {"count", spawn.positions.size()}};
}

SimApiResult units_query(entt::registry& registry, const json& params) {
    core::JsonFields f(params, "units.query");
    std::uint32_t team = 0;
    std::uint32_t player = 0;
    std::uint32_t after = 0;
    std::uint32_t limit = 1000;
    std::string def;
    const bool has_team = f.has("team");
    const bool has_player = f.has("player");
    f.integer("team", team, 0, 255)
        .integer("player", player, 0, 255)
        .string("def", def, sim::DefTable::k_max_name)
        .integer("after", after, 0, 0xFFFFFFFFLL)
        .integer("limit", limit, 1, 10000);
    const json* ids = f.raw("ids");
    const json* region = f.raw("region");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    auto s = session(registry);
    if (!s) return std::unexpected(s.error());
    const SimSession& session = **s;
    const sim::UnitTable& u = session.world().units();

    std::vector<sim::SimId> wanted;
    if (ids != nullptr) {
        if (!ids->is_array() || ids->size() > 10000) return invalid("units.query.ids: expected at most 10000 sim ids");
        for (std::size_t i = 0; i < ids->size(); ++i) {
            std::int64_t v = 0;
            if (!core::JsonFields::read_int((*ids)[i], v) || v < 1 || v > 0xFFFFFFFFLL) {
                return invalid("units.query.ids[" + std::to_string(i) + "]: expected a sim id (a positive integer)");
            }
            wanted.push_back(sim::SimId{static_cast<std::uint32_t>(v)});
        }
        std::sort(wanted.begin(), wanted.end());
    }

    // Region: a rect [x0, z0, x1, z1] or a circle {center: [x, z], radius},
    // compared exactly in fixed point.
    std::optional<std::pair<sim::FixVec2, sim::FixVec2>> rect;
    std::optional<std::pair<sim::FixVec2, std::uint64_t>> circle; // centre, radius² in Q32.32
    if (region != nullptr) {
        core::JsonFields r(*region, "units.query.region");
        const json* rect_v = r.raw("rect");
        const json* circle_v = r.raw("circle");
        if (auto ok = finish(r); !ok) return std::unexpected(ok.error());
        if ((rect_v == nullptr) == (circle_v == nullptr)) {
            return invalid("units.query.region: give exactly one of rect [x0, z0, x1, z1] or circle {center, radius}");
        }
        if (rect_v != nullptr) {
            if (!rect_v->is_array() || rect_v->size() != 4) return invalid("units.query.region.rect: expected [x0, z0, x1, z1]");
            auto a = read_point(json::array({(*rect_v)[0], (*rect_v)[1]}), "units.query.region.rect");
            auto b = read_point(json::array({(*rect_v)[2], (*rect_v)[3]}), "units.query.region.rect");
            if (!a) return std::unexpected(a.error());
            if (!b) return std::unexpected(b.error());
            rect = std::pair{sim::FixVec2{sim::min(a->x, b->x), sim::min(a->y, b->y)},
                             sim::FixVec2{sim::max(a->x, b->x), sim::max(a->y, b->y)}};
        } else {
            core::JsonFields c(*circle_v, "units.query.region.circle");
            double radius = -1.0;
            c.number("radius", radius, 0.0, 32000.0);
            const json* center = c.raw("center");
            if (auto ok = finish(c); !ok) return std::unexpected(ok.error());
            if (center == nullptr || radius < 0.0) return invalid("units.query.region.circle: needs center [x, z] and radius");
            auto ctr = read_point(*center, "units.query.region.circle.center");
            if (!ctr) return std::unexpected(ctr.error());
            const auto rf = sim::fix_from_double(radius);
            const auto rr = static_cast<std::uint64_t>(rf->raw());
            circle = std::pair{*ctr, rr * rr};
        }
    }

    const std::optional<std::uint16_t> def_index =
        def.empty() ? std::optional<std::uint16_t>{} : session.world().defs().find(def);
    json units = json::array();
    std::size_t total = 0;
    std::optional<std::uint32_t> next_after;
    std::uint32_t last_returned = 0;
    for (std::size_t i = 0; i < u.size(); ++i) {
        if (u.id[i].value <= after) continue;
        if (has_team && u.team[i] != team) continue;
        if (has_player && u.owner[i] != player) continue;
        if (!def.empty() && (!def_index || u.def[i] != *def_index)) continue;
        if (ids != nullptr && !std::binary_search(wanted.begin(), wanted.end(), u.id[i])) continue;
        if (rect && (u.pos[i].x < rect->first.x || u.pos[i].x > rect->second.x || u.pos[i].y < rect->first.y ||
                     u.pos[i].y > rect->second.y)) {
            continue;
        }
        if (circle) {
            // |d| < 2^31 raw per axis, so each square is below 2^62: the sum
            // fits uint64 (length_sq_q32's tighter range is for products).
            const std::uint64_t dx = sim::detail::magnitude(static_cast<std::int64_t>(u.pos[i].x.raw()) - circle->first.x.raw());
            const std::uint64_t dz = sim::detail::magnitude(static_cast<std::int64_t>(u.pos[i].y.raw()) - circle->first.y.raw());
            if (dx * dx + dz * dz > circle->second) continue;
        }
        ++total;
        if (units.size() < limit) {
            units.push_back(unit_json(session, i));
            last_returned = u.id[i].value;
        } else {
            next_after = last_returned; // more match: continue after the last one returned
        }
    }
    json out{{"tick", session.world().tick()}, {"total", total}, {"units", std::move(units)}};
    out["next_after"] = next_after ? json(*next_after) : json(nullptr);
    return out;
}

} // namespace engine::scene
