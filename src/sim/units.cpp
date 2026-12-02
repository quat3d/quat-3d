// Dense SimId-ordered unit storage (engine/sim/units.hpp).

#include "engine/sim/units.hpp"

#include <algorithm>
#include <cassert>

#include "engine/sim/bytes.hpp"

namespace engine::sim {

std::optional<std::uint16_t> DefTable::intern(std::string_view name) {
    if (const auto found = find(name)) return found;
    if (names_.size() >= k_max_defs || name.size() > k_max_name) return std::nullopt;
    names_.emplace_back(name);
    return static_cast<std::uint16_t>(names_.size() - 1U);
}

std::optional<std::uint16_t> DefTable::find(std::string_view name) const {
    for (std::size_t i = 0; i < names_.size(); ++i) {
        if (names_[i] == name) return static_cast<std::uint16_t>(i);
    }
    return std::nullopt;
}

std::string_view DefTable::name(std::uint16_t index) const {
    return index < names_.size() ? std::string_view(names_[index]) : std::string_view();
}

void DefTable::save(ByteWriter& w) const {
    w.u32(static_cast<std::uint32_t>(names_.size()));
    for (const std::string& n : names_) w.str(n);
}

bool DefTable::load(ByteReader& r) {
    const std::uint32_t n = r.u32();
    if (!r.ok() || n > k_max_defs) return false;
    std::vector<std::string> names;
    names.reserve(n);
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string name = r.str(k_max_name);
        if (!r.ok() || name.empty()) return false;
        for (const std::string& seen : names) {
            if (seen == name) return false; // a name maps to one index
        }
        names.push_back(std::move(name));
    }
    names_ = std::move(names);
    return true;
}

void UnitTable::add(SimId new_id, const UnitSpawn& s) {
    assert((id.empty() || id.back() < new_id) && "SimIds are appended in increasing order");
    id.push_back(new_id);
    def.push_back(s.def);
    team.push_back(s.team);
    owner.push_back(s.owner);
    pos.push_back(s.pos);
    vel.push_back(FixVec2{});
    facing.push_back(s.facing);
    radius.push_back(s.radius);
}

namespace {

// Keeps column[i] where keep[i], in order.
template <class T> void compact(std::vector<T>& column, const std::vector<bool>& keep) {
    std::size_t out = 0;
    for (std::size_t i = 0; i < column.size(); ++i) {
        if (keep[i]) column[out++] = column[i];
    }
    column.resize(out);
}

} // namespace

void UnitTable::remove(std::span<const SimId> ids) {
    std::vector<bool> keep(id.size(), true);
    bool any = false;
    for (const SimId v : ids) {
        if (const auto i = find(v)) {
            keep[*i] = false;
            any = true;
        }
    }
    if (!any) return;
    compact(id, keep);
    compact(def, keep);
    compact(team, keep);
    compact(owner, keep);
    compact(pos, keep);
    compact(vel, keep);
    compact(facing, keep);
    compact(radius, keep);
}

void UnitTable::clear() { *this = UnitTable{}; }

std::optional<std::size_t> UnitTable::find(SimId v) const {
    const auto it = std::lower_bound(id.begin(), id.end(), v);
    if (it == id.end() || *it != v) return std::nullopt;
    return static_cast<std::size_t>(it - id.begin());
}

// Row by row (one unit's fields together), so a state diff can name the
// first differing unit by reading the bytes in order.
void UnitTable::save(ByteWriter& w) const {
    w.u32(static_cast<std::uint32_t>(id.size()));
    for (std::size_t i = 0; i < id.size(); ++i) {
        w.id(id[i]);
        w.u16(def[i]);
        w.u8(team[i]);
        w.u8(owner[i]);
        w.vec(pos[i]);
        w.vec(vel[i]);
        w.angle(facing[i]);
        w.fix(radius[i]);
    }
}

bool UnitTable::load(ByteReader& r) {
    constexpr std::size_t k_row_bytes = 4 + 2 + 1 + 1 + 8 + 8 + 2 + 4;
    const std::uint32_t n = r.u32();
    if (!r.ok() || n > r.remaining() / k_row_bytes) return false;
    UnitTable t;
    for (std::uint32_t i = 0; i < n; ++i) {
        const SimId v = r.id();
        UnitSpawn s;
        s.def = r.u16();
        s.team = r.u8();
        s.owner = r.u8();
        s.pos = r.vec();
        const FixVec2 velocity = r.vec();
        s.facing = r.angle();
        s.radius = r.fix();
        if (!r.ok() || !v.valid() || (!t.id.empty() && !(t.id.back() < v))) return false;
        t.add(v, s);
        t.vel.back() = velocity;
    }
    *this = std::move(t);
    return true;
}

} // namespace engine::sim
