#pragma once

// The deterministic simulation (ROADMAP G21.0, docs/design/rts.md §4 and §9).
//
// A SimWorld advances in fixed ticks (20 Hz by default). Each step():
//   1. applies the commands stamped for this tick, in (player, sequence)
//      order, through their kind's handler;
//   2. runs the registered systems in registration order (the engine's
//      `integrate` first, then game systems);
//   3. serialises the whole state canonically and hashes it (xxhash64),
//      keeping the last hashes in a ring.
// Everything it holds is integer and iterated in SimId or name order, so two
// worlds fed the same commands produce the same bytes on every platform,
// whatever the frame rate that drove them.
//
// State is a list of named blocks. The engine's are "sim.core", "sim.defs"
// and "sim.units"; games register theirs with register_state (G17.1's
// Registrar::sim_state will forward to it). save() writes every block in
// name order: the same bytes serve the per-tick hash, replay snapshots,
// (G11) save games and (G21.6) desync dumps.
//
// Commands not yet applied are inputs, not state: when a command arrives
// differs between lockstep peers and between a match and its replay, so the
// pending queue and the per-player sequence counters are outside the hash
// (save_pending / load_pending carry them for a save game).
//
// Not thread-safe; it lives on the main thread with the rest of the world.

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "engine/core/error.hpp"
#include "engine/sim/bytes.hpp"
#include "engine/sim/command.hpp"
#include "engine/sim/fixed.hpp"
#include "engine/sim/rng.hpp"
#include "engine/sim/units.hpp"

namespace engine::sim {

class SimWorld;

struct SimConfig {
    std::uint64_t seed = 0;
    std::uint32_t tick_hz = 20;        // clamped to 1 .. SimWorld::k_max_tick_hz
    std::uint32_t hash_history = 1000; // ticks kept; clamped to 1 .. SimWorld::k_max_hash_history
};

// A command kind: `validate` runs when the command is submitted, so the
// submitter gets a precise error; `apply` runs at the execution tick and
// must be total: it copes with a world that changed since (a unit gone, a
// target dead) and with any payload (a replay file or a peer may send what
// was never validated here) by skipping what does not apply. Neither may
// read anything but the world and the command.
struct CommandHandler {
    std::string name;
    std::function<std::expected<void, core::Error>(const SimWorld&, const Command&)> validate;
    std::function<void(SimWorld&, const Command&)> apply;
};

using SystemFn = std::function<void(SimWorld&)>;

// A named block of game state: `save` writes it canonically (integers,
// fixed order), `load` reads exactly that back (false on malformed input).
struct StateBlock {
    std::function<void(const SimWorld&, ByteWriter&)> save;
    std::function<bool(SimWorld&, ByteReader&)> load;
};

// What submit() stamped.
struct CommandStamp {
    std::uint32_t tick = 0;
    std::uint32_t sequence = 0;
};

class SimWorld {
public:
    static constexpr std::uint32_t k_max_tick_hz = 1000;
    static constexpr std::uint32_t k_max_hash_history = 100000;
    static constexpr std::size_t k_max_pending = 65536;
    // Unit positions stay within ±16 384 (2^30 raw), where vector products
    // are exact (engine/sim/fixed.hpp); spawns refuse, integrate clamps and
    // load refuses anything outside.
    static constexpr std::int32_t k_max_coordinate_raw = (std::int32_t{1} << 30) - 1;
    [[nodiscard]] static constexpr bool in_world(FixVec2 p) {
        return p.x.raw() >= -k_max_coordinate_raw && p.x.raw() <= k_max_coordinate_raw &&
               p.y.raw() >= -k_max_coordinate_raw && p.y.raw() <= k_max_coordinate_raw;
    }

    // Registers the engine's command kinds, systems and state blocks.
    explicit SimWorld(const SimConfig& config);

    // ---- registration (before the first tick, refused after it; names are
    // unique; register_state rehashes, so hash() covers the new block) ----
    [[nodiscard]] std::expected<void, core::Error> register_command(std::uint16_t kind, CommandHandler handler);
    [[nodiscard]] std::expected<void, core::Error> register_system(std::string name, SystemFn fn);
    // Game block names may not start with "sim." (the engine's prefix).
    [[nodiscard]] std::expected<void, core::Error> register_state(std::string name, StateBlock block);

    // ---- commands ----
    // Validates `c` and queues it for tick() + delay (delay >= 1), stamping
    // its tick and the player's next sequence number.
    [[nodiscard]] std::expected<CommandStamp, core::Error> submit(Command c, std::uint32_t delay = 1);
    // Queues a command that already carries its stamp (a replay, a lockstep
    // peer). Its tick must be after tick() and its (player, sequence) new.
    // Validation::skip is for commands that were validated when first
    // submitted (a replay's log): apply() runs on them as they are.
    enum class Validation : std::uint8_t { run, skip };
    [[nodiscard]] std::expected<void, core::Error> submit_stamped(Command c, Validation validation = Validation::run);
    [[nodiscard]] std::span<const Command> pending() const { return pending_; }
    // Called with each command as it is applied, in application order (the
    // replay recorder listens here).
    void set_command_observer(std::function<void(const Command&)> observer) { observer_ = std::move(observer); }
    // Called at the end of each step(), after the hash (the recorder logs it).
    void set_step_observer(std::function<void(const SimWorld&)> observer) { step_observer_ = std::move(observer); }

    // ---- stepping ----
    void step();
    // Ticks completed; the state after tick() ticks.
    [[nodiscard]] std::uint32_t tick() const { return tick_; }
    [[nodiscard]] std::uint32_t tick_hz() const { return tick_hz_; }
    // The match seed the world was created with (informational: the RNG's
    // state, which save() includes, is what determines results).
    [[nodiscard]] std::uint64_t seed() const { return seed_; }
    // One tick's duration in seconds (1 / tick_hz, rounded toward zero).
    [[nodiscard]] Fix32 dt() const { return dt_; }
    // The hash of the current state (after the last step, or of the
    // initial / loaded state).
    [[nodiscard]] std::uint64_t hash() const { return hash_; }
    // The hash after tick `t`, while it is in the history ring.
    [[nodiscard]] std::optional<std::uint64_t> hash_at(std::uint32_t t) const;
    // The oldest tick still in the history ring.
    [[nodiscard]] std::uint32_t oldest_hashed_tick() const;

    // ---- state ----
    [[nodiscard]] UnitTable& units() { return units_; }
    [[nodiscard]] const UnitTable& units() const { return units_; }
    [[nodiscard]] DefTable& defs() { return defs_; }
    [[nodiscard]] const DefTable& defs() const { return defs_; }
    [[nodiscard]] SimRng& rng() { return rng_; }
    // A new SimId (creation order, never reused).
    [[nodiscard]] SimId allocate_id() { return SimId{next_id_++}; }
    [[nodiscard]] SimId next_id() const { return SimId{next_id_}; }

    // The canonical serialisation of every state block.
    [[nodiscard]] std::vector<std::byte> save() const;
    void save_into(ByteWriter& w) const;
    // Replaces the state with `bytes` (from save()); the registered blocks
    // must match exactly and be consistent with each other (every unit id
    // below next_id, def indices known, positions in the world, radii
    // positive). Pending commands and sequence counters are cleared (they
    // belonged to the old timeline). All or nothing: on error the world is
    // as it was. Bytes from files and requests are untrusted.
    [[nodiscard]] std::expected<void, core::Error> load(std::span<const std::byte> bytes);
    // The tick a saved state was taken at (its sim.core block), without
    // loading it; nullopt when the bytes are not a readable state.
    [[nodiscard]] static std::optional<std::uint32_t> tick_of(std::span<const std::byte> state);
    // The pending commands and per-player sequence counters, for a save
    // game; load_pending restores them after load().
    [[nodiscard]] std::vector<std::byte> save_pending() const;
    [[nodiscard]] std::expected<void, core::Error> load_pending(std::span<const std::byte> bytes);
    // Hashes the current state now (step() does this itself).
    void rehash();

private:
    struct NamedSystem {
        std::string name;
        SystemFn fn;
    };
    struct NamedBlock {
        std::string name;
        StateBlock block;
    };
    struct KindEntry {
        std::uint16_t kind = 0;
        CommandHandler handler;
    };

    [[nodiscard]] const CommandHandler* handler(std::uint16_t kind) const;
    [[nodiscard]] std::expected<void, core::Error> add_block(std::string name, StateBlock block);
    [[nodiscard]] std::expected<void, core::Error> registration_open(std::string_view what) const;
    [[nodiscard]] std::expected<void, core::Error> load_blocks(std::span<const std::byte> bytes);
    [[nodiscard]] std::expected<void, core::Error> check_consistent() const;
    void insert_pending(Command c);
    void register_engine();
    void save_core(ByteWriter& w) const;
    [[nodiscard]] bool load_core(ByteReader& r);
    void set_tick_hz(std::uint32_t hz);

    std::uint64_t seed_ = 0;
    std::uint32_t tick_ = 0;
    std::uint32_t tick_hz_ = 20;
    Fix32 dt_;
    SimRng rng_;
    std::uint32_t next_id_ = 1;
    UnitTable units_;
    DefTable defs_;
    std::vector<Command> pending_;               // sorted by command_before
    std::array<std::uint32_t, 256> next_sequence_{}; // per player slot

    std::vector<KindEntry> kinds_;   // sorted by kind
    std::vector<NamedSystem> systems_; // run order
    std::vector<NamedBlock> blocks_; // sorted by name

    std::uint64_t hash_ = 0;
    std::vector<std::uint64_t> hash_ring_; // hash of tick t at t % size
    std::uint32_t ring_start_ = 0;         // the first tick of this world's (or load's) history
    ByteWriter scratch_;
    std::function<void(const Command&)> observer_;
    std::function<void(const SimWorld&)> step_observer_;
};

} // namespace engine::sim
