#pragma once

// World-state snapshots and diffs (ROADMAP A14.2, issue #328): the records
// behind scene.snapshot / scene.diff. A record keeps each entity's codec
// JSON as compact text, so two records compare entity by entity with a
// string compare and only the entities that differ are parsed and walked.

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include <entt/entity/fwd.hpp>
#include <nlohmann/json.hpp>

namespace engine::remote::world {

struct EntityRecord {
    std::uint32_t id = 0; // entt's full identifier (version included)
    std::string   name;
    std::uint32_t parent = 0xFFFFFFFFU; // none
    std::string   components; // encode_components(...).dump()
};

// Every entity of a registry, sorted by id.
struct WorldRecord {
    std::vector<EntityRecord> entities;
    std::size_t               bytes = 0; // approximate memory held
};

[[nodiscard]] WorldRecord record_world(const entt::registry& registry);

struct DiffOptions {
    // Only these entity ids (null: every entity).
    std::optional<std::unordered_set<std::uint32_t>> entities;
    // Only these components (empty: every component; name and parent changes
    // are reported only without a component filter).
    std::vector<std::string> components;
    // Numbers that differ by at most this much are equal.
    double epsilon = 0.0;
    // Detail entries (entities added / removed, field changes) reported
    // before the reply is cut; the counts always cover everything.
    std::size_t max_changes = 500;
    // Approximate serialized size of the detail entries before the reply is
    // cut (below quat-mcp's large-result hint), so a few huge changes can't
    // build a multi-megabyte reply on the main thread.
    std::size_t max_bytes = std::size_t{256} << 10;
    // An `old` / `new` value larger than this is elided:
    // {elided: "array"|"object"|"string", length}; scene.get has it whole.
    std::size_t max_value_bytes = std::size_t{4} << 10;
};

// {added:[{entity, name}], removed:[...], changed:[{entity, name, name_change?,
// parent_change?, components:[{component, op, path, old?, new?, length?}]}],
// counts:{added, removed, changed, field_changes}, truncated}. A list whose
// length changed reports {op: "resized", length: {old, new}}, then per-index
// entries over the common prefix and one added / removed entry per extra index.
[[nodiscard]] nlohmann::json diff_worlds(const WorldRecord& a, const WorldRecord& b,
                                         const DiffOptions& options);

struct Snapshot {
    std::uint32_t                         id = 0;
    std::string                           label;
    WorldRecord                           world;
    std::chrono::steady_clock::time_point taken{};
    std::optional<std::uint64_t>          frame;
    std::optional<double>                 sim_time_s;
};

struct SnapshotLimits {
    std::size_t          max_count = 16;
    std::size_t          max_bytes = std::size_t{256} << 20;
    std::chrono::seconds ttl{30 * 60};
};

// The bounded, expiring snapshot list: at most `max_count` snapshots and
// `max_bytes` of records; each lives `ttl` from when it was taken; the
// oldest go first when a new one needs room.
class SnapshotStore {
public:
    using Limits = SnapshotLimits;
    using Clock = std::function<std::chrono::steady_clock::time_point()>;

    explicit SnapshotStore(Limits limits = {}, Clock clock = {});

    // Stores `snapshot` (its id and time are assigned here). Fails when the
    // record alone exceeds max_bytes; else returns the ids evicted for room.
    [[nodiscard]] std::expected<std::vector<std::uint32_t>, std::string> add(Snapshot snapshot,
                                                                            std::uint32_t& id);
    // Drops expired snapshots. Only this and add() free snapshots, so a
    // request prunes once up front and the pointers its lookups return stay
    // valid until it ends (two lookups in one diff must not free each other).
    void prune();
    // By id, or by label (the newest snapshot carrying it). Null if unknown
    // or expired; never frees anything.
    [[nodiscard]] const Snapshot* find(std::uint32_t id) const;
    [[nodiscard]] const Snapshot* find(const std::string& label) const;
    bool erase(std::uint32_t id);
    void clear();
    // Snapshots, oldest first (including any expired since the last prune).
    [[nodiscard]] const std::deque<Snapshot>& all() const { return snapshots_; }
    [[nodiscard]] std::chrono::seconds expires_in(const Snapshot& s) const;
    [[nodiscard]] std::size_t bytes() const { return bytes_; }
    [[nodiscard]] const Limits& limits() const { return limits_; }

private:
    [[nodiscard]] bool expired(const Snapshot& s) const;
    [[nodiscard]] std::chrono::steady_clock::time_point now() const;

    Limits               limits_;
    Clock                clock_;
    std::deque<Snapshot> snapshots_;
    std::size_t          bytes_ = 0;
    std::uint32_t        next_id_ = 1;
};

} // namespace engine::remote::world
