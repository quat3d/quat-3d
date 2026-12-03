#pragma once

// Simulation identity (ROADMAP G21.0, docs/design/rts.md §4.6).
//
// A SimId is allocated by the simulation in creation order, from 1, and is
// never reused. It is independent of entt entity ids, which differ between
// machines as soon as presentation creates its own entities (VFX, UI). Every
// iteration in the simulation follows SimId order.

#include <compare>
#include <cstdint>

namespace engine::sim {

struct SimId {
    std::uint32_t value = 0; // 0: no unit

    [[nodiscard]] constexpr bool valid() const { return value != 0U; }
    friend constexpr auto operator<=>(SimId, SimId) = default;
    friend constexpr bool operator==(SimId, SimId) = default;
};

} // namespace engine::sim
