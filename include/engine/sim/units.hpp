#pragma once

// Unit storage for the simulation (ROADMAP G21.0, docs/design/rts.md §4.6
// and §5.4): a structure of arrays, dense and sorted by SimId. Creation
// appends (SimIds only grow), removal compacts in place keeping the order,
// and lookup is a binary search: no hash map, so iteration order is SimId
// order on every machine.
//
// The columns are the engine's unit state (SimUnit + SimBody in the design).
// Later G21 items add columns (orders, formation slots); games keep their
// own per-unit state in sim state blocks keyed by SimId.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "engine/sim/angle.hpp"
#include "engine/sim/fixed.hpp"
#include "engine/sim/sim_id.hpp"

namespace engine::sim {

class ByteReader;
class ByteWriter;

// The unit definitions a match has used, by name. A definition's index is
// stable for the match (names are added in command order, never removed);
// unit-definition files (docs/design/rts.md §10.2) attach data to them later.
class DefTable {
public:
    static constexpr std::size_t k_max_defs = 4096;
    static constexpr std::size_t k_max_name = 128;

    // The index of `name`, adding it if new; nullopt when the table is full.
    [[nodiscard]] std::optional<std::uint16_t> intern(std::string_view name);
    [[nodiscard]] std::optional<std::uint16_t> find(std::string_view name) const;
    [[nodiscard]] std::string_view name(std::uint16_t index) const;
    [[nodiscard]] std::size_t size() const { return names_.size(); }

    void save(ByteWriter& w) const;
    [[nodiscard]] bool load(ByteReader& r);

private:
    std::vector<std::string> names_;
};

struct UnitSpawn {
    std::uint16_t def = 0;
    std::uint8_t team = 0;
    std::uint8_t owner = 0; // the player slot that controls it
    FixVec2 pos;
    Angle16 facing;
    Fix32 radius;
};

class UnitTable {
public:
    // Appends a unit; `id` must be greater than every id in the table.
    void add(SimId id, const UnitSpawn& spawn);
    // Removes the listed units (unknown ids are ignored); keeps SimId order.
    void remove(std::span<const SimId> ids);
    void clear();

    [[nodiscard]] std::optional<std::size_t> find(SimId id) const;
    [[nodiscard]] std::size_t size() const { return id.size(); }
    [[nodiscard]] bool empty() const { return id.empty(); }

    void save(ByteWriter& w) const;
    [[nodiscard]] bool load(ByteReader& r);

    // Columns, all of size(), index i is one unit; ids ascending.
    std::vector<SimId> id;
    std::vector<std::uint16_t> def;
    std::vector<std::uint8_t> team;
    std::vector<std::uint8_t> owner;
    std::vector<FixVec2> pos;
    std::vector<FixVec2> vel; // units per second
    std::vector<Angle16> facing;
    std::vector<Fix32> radius;
};

} // namespace engine::sim
