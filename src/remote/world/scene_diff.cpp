// World-state snapshots and diffs — see scene_diff.hpp.

#include "scene_diff.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include <entt/entity/registry.hpp>

#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

using Json = nlohmann::json;

constexpr std::uint32_t k_none = 0xFFFFFFFFU;
// Serialized size of an entity's {entity, name} (plus the name), or of a
// name / parent change, without its strings.
constexpr std::size_t k_brief_bytes = 48;

[[nodiscard]] std::uint32_t id_of(entt::entity e) { return entt::to_integral(e); }

[[nodiscard]] Json id_json(std::uint32_t id) { return id == k_none ? Json(nullptr) : Json(id); }

// Approximate serialized size of `v`, counting no further than `cap` (so a
// huge value costs O(cap) to measure, not O(size)). Numbers count as a
// typical length; strings ignore escapes.
[[nodiscard]] std::size_t approx_size(const Json& v, std::size_t cap) {
    switch (v.type()) {
    case Json::value_t::object: {
        std::size_t n = 2;
        for (auto it = v.begin(); it != v.end() && n <= cap; ++it) {
            n += it.key().size() + 4 + approx_size(*it, cap - std::min(n, cap));
        }
        return n;
    }
    case Json::value_t::array: {
        std::size_t n = 2;
        for (auto it = v.begin(); it != v.end() && n <= cap; ++it) n += 1 + approx_size(*it, cap - std::min(n, cap));
        return n;
    }
    case Json::value_t::string: return v.get_ref<const std::string&>().size() + 2;
    case Json::value_t::number_float: return 16; // shortest round-trip form, typically 8-18 chars
    case Json::value_t::number_integer:
    case Json::value_t::number_unsigned: return 10;
    default: return 5;
    }
}

// Emits detail entries while both budgets (entries and bytes) last; counts
// the rest. Once one runs out nothing more is emitted, so a cut reply is a
// prefix of the full one.
struct Budget {
    std::size_t entries;
    std::size_t bytes;
    bool        cut = false;
    [[nodiscard]] bool take(std::size_t size) {
        if (cut || entries == 0 || size > bytes) {
            cut = true;
            return false;
        }
        --entries;
        bytes -= size;
        return true;
    }
    // Header bytes for entries already taken (a changed entity's {entity, name}).
    void charge(std::size_t size) { bytes -= std::min(size, bytes); }
};

[[nodiscard]] bool numbers_equal(const Json& a, const Json& b, double epsilon) {
    if (!a.is_number() || !b.is_number()) return false;
    return std::abs(a.get<double>() - b.get<double>()) <= epsilon;
}

// Short numeric arrays (vectors, colours, quaternions) change as a whole.
[[nodiscard]] bool is_leaf_array(const Json& v) {
    return v.is_array() && v.size() <= 4 &&
           std::all_of(v.begin(), v.end(), [](const Json& x) { return x.is_number(); });
}

[[nodiscard]] bool same(const Json& a, const Json& b, double epsilon) {
    if (a == b) return true;
    if (epsilon <= 0.0) return false;
    if (numbers_equal(a, b, epsilon)) return true;
    if (a.is_array() && b.is_array() && a.size() == b.size()) {
        for (std::size_t i = 0; i < a.size(); ++i) {
            if (!same(a[i], b[i], epsilon)) return false;
        }
        return true;
    }
    if (a.is_object() && b.is_object() && a.size() == b.size()) {
        for (auto it = a.begin(); it != a.end(); ++it) {
            const auto other = b.find(it.key());
            if (other == b.end() || !same(*it, *other, epsilon)) return false;
        }
        return true;
    }
    return false;
}

// `v` itself if it is small enough to report, else a stand-in naming its
// type and length.
[[nodiscard]] Json bounded(const Json& v, std::size_t max_bytes) {
    if (approx_size(v, max_bytes) <= max_bytes) return v;
    const char* type = v.is_array() ? "array" : v.is_object() ? "object" : "string";
    const std::size_t length = v.is_string() ? v.get_ref<const std::string&>().size() : v.size();
    return Json{{"elided", type}, {"length", length}};
}

class FieldDiff {
public:
    FieldDiff(const std::string& component, const DiffOptions& options, Budget& budget, Json& out,
              std::size_t& count)
        : component_(component), options_(options), budget_(budget), out_(out), count_(count) {}

    void walk(const Json& a, const Json& b, const std::string& path) {
        if (same(a, b, options_.epsilon)) return;
        if (a.is_object() && b.is_object()) {
            for (auto it = a.begin(); it != a.end(); ++it) {
                const std::string sub = join(path, it.key());
                const auto other = b.find(it.key());
                if (other == b.end()) {
                    emit("removed", sub, *it, nullptr);
                } else {
                    walk(*it, *other, sub);
                }
            }
            for (auto it = b.begin(); it != b.end(); ++it) {
                if (!a.contains(it.key())) emit("added", join(path, it.key()), nullptr, *it);
            }
            return;
        }
        if (a.is_array() && b.is_array() && !is_leaf_array(a) && !is_leaf_array(b)) {
            // A list that grew or shrank (a spline gaining a point) is not
            // one change carrying both lists: report the new length, then
            // walk the common prefix and the extra indices one by one.
            if (a.size() != b.size()) {
                ++count_;
                if (budget_.take(path.size() + component_.size() + 96)) {
                    out_.push_back(Json{{"component", component_},
                                        {"op", "resized"},
                                        {"path", path},
                                        {"length", {{"old", a.size()}, {"new", b.size()}}}});
                }
            }
            const std::size_t common = std::min(a.size(), b.size());
            for (std::size_t i = 0; i < common; ++i) walk(a[i], b[i], index(path, i));
            for (std::size_t i = common; i < a.size(); ++i) emit("removed", index(path, i), a[i], nullptr);
            for (std::size_t i = common; i < b.size(); ++i) emit("added", index(path, i), nullptr, b[i]);
            return;
        }
        emit("changed", path, a, b);
    }

    void emit(const char* op, const std::string& path, const Json& old_value, const Json& new_value) {
        ++count_;
        if (budget_.cut) return; // counting only: skip building the entry
        Json e = {{"component", component_}, {"op", op}, {"path", path}};
        if (!old_value.is_null()) e["old"] = bounded(old_value, options_.max_value_bytes);
        if (!new_value.is_null()) e["new"] = bounded(new_value, options_.max_value_bytes);
        if (!budget_.take(approx_size(e, options_.max_bytes))) return;
        out_.push_back(std::move(e));
    }

private:
    [[nodiscard]] static std::string join(const std::string& path, const std::string& key) {
        return path.empty() ? key : path + "." + key;
    }
    [[nodiscard]] static std::string index(const std::string& path, std::size_t i) {
        return path + "[" + std::to_string(i) + "]";
    }

    const std::string& component_;
    const DiffOptions& options_;
    Budget&            budget_;
    Json&              out_;
    std::size_t&       count_;
};

[[nodiscard]] Json brief(const EntityRecord& e) { return Json{{"entity", e.id}, {"name", e.name}}; }

[[nodiscard]] bool wanted(const DiffOptions& o, std::uint32_t id) {
    return !o.entities || o.entities->contains(id);
}

[[nodiscard]] bool component_wanted(const DiffOptions& o, const std::string& name) {
    return o.components.empty() || std::ranges::find(o.components, name) != o.components.end();
}

// The field changes of one entity present in both records; returns how many
// there were (all of them, whatever the budget let through).
std::size_t diff_entity(const EntityRecord& a, const EntityRecord& b, const DiffOptions& o, Budget& budget,
                        Json& changes) {
    std::size_t count = 0;
    if (a.components != b.components) {
        const Json ja = Json::parse(a.components, nullptr, false);
        const Json jb = Json::parse(b.components, nullptr, false);
        const Json empty = Json::object();
        const Json& ca = ja.is_object() ? ja : empty;
        const Json& cb = jb.is_object() ? jb : empty;
        for (auto it = ca.begin(); it != ca.end(); ++it) {
            if (!component_wanted(o, it.key())) continue;
            FieldDiff fd(it.key(), o, budget, changes, count);
            const auto other = cb.find(it.key());
            if (other == cb.end()) {
                fd.emit("removed", "", *it, nullptr);
            } else {
                fd.walk(*it, *other, "");
            }
        }
        for (auto it = cb.begin(); it != cb.end(); ++it) {
            if (!component_wanted(o, it.key()) || ca.contains(it.key())) continue;
            FieldDiff fd(it.key(), o, budget, changes, count);
            fd.emit("added", "", nullptr, *it);
        }
    }
    return count;
}

} // namespace

WorldRecord record_world(const entt::registry& registry) {
    WorldRecord out;
    for (const entt::entity e : registry.view<entt::entity>()) {
        EntityRecord rec;
        rec.id = id_of(e);
        if (const auto* n = registry.try_get<scene::Name>(e)) rec.name = n->value;
        const entt::entity p = parent_of(registry, e);
        rec.parent = p == entt::null ? k_none : id_of(p);
        rec.components = scene::encode_components(registry, e).dump();
        out.bytes += sizeof(EntityRecord) + rec.name.capacity() + rec.components.capacity();
        out.entities.push_back(std::move(rec));
    }
    std::ranges::sort(out.entities, {}, &EntityRecord::id);
    return out;
}

Json diff_worlds(const WorldRecord& a, const WorldRecord& b, const DiffOptions& o) {
    Budget budget{o.max_changes, o.max_bytes};
    Json added = Json::array();
    Json removed = Json::array();
    Json changed = Json::array();
    std::size_t n_added = 0;
    std::size_t n_removed = 0;
    std::size_t n_changed = 0;
    std::size_t n_fields = 0;
    const bool entity_fields = o.components.empty();

    auto ia = a.entities.begin();
    auto ib = b.entities.begin();
    while (ia != a.entities.end() || ib != b.entities.end()) {
        if (ib == b.entities.end() || (ia != a.entities.end() && ia->id < ib->id)) {
            if (wanted(o, ia->id)) {
                ++n_removed;
                if (budget.take(k_brief_bytes + ia->name.size())) removed.push_back(brief(*ia));
            }
            ++ia;
            continue;
        }
        if (ia == a.entities.end() || ib->id < ia->id) {
            if (wanted(o, ib->id)) {
                ++n_added;
                if (budget.take(k_brief_bytes + ib->name.size())) added.push_back(brief(*ib));
            }
            ++ib;
            continue;
        }
        if (wanted(o, ia->id)) {
            Json entry = brief(*ib);
            std::size_t count = 0;
            if (entity_fields && ia->name != ib->name) {
                ++count;
                if (budget.take(k_brief_bytes + ia->name.size() + ib->name.size())) {
                    entry["name_change"] = Json{{"old", ia->name}, {"new", ib->name}};
                }
            }
            if (entity_fields && ia->parent != ib->parent) {
                ++count;
                if (budget.take(k_brief_bytes)) {
                    entry["parent_change"] = Json{{"old", id_json(ia->parent)}, {"new", id_json(ib->parent)}};
                }
            }
            Json fields = Json::array();
            count += diff_entity(*ia, *ib, o, budget, fields);
            if (count > 0) {
                ++n_changed;
                n_fields += count;
                if (!fields.empty() || entry.contains("name_change") || entry.contains("parent_change")) {
                    entry["components"] = std::move(fields);
                    budget.charge(k_brief_bytes + ib->name.size());
                    changed.push_back(std::move(entry));
                }
            }
        }
        ++ia;
        ++ib;
    }
    return Json{{"added", std::move(added)},
                {"removed", std::move(removed)},
                {"changed", std::move(changed)},
                {"counts",
                 {{"added", n_added}, {"removed", n_removed}, {"changed", n_changed}, {"field_changes", n_fields}}},
                {"truncated", budget.cut}};
}

// ---- SnapshotStore -----------------------------------------------------------

SnapshotStore::SnapshotStore(Limits limits, Clock clock) : limits_(limits), clock_(std::move(clock)) {}

std::chrono::steady_clock::time_point SnapshotStore::now() const {
    return clock_ ? clock_() : std::chrono::steady_clock::now();
}

void SnapshotStore::prune() {
    const auto t = now();
    while (!snapshots_.empty() && t - snapshots_.front().taken >= limits_.ttl) {
        bytes_ -= snapshots_.front().world.bytes;
        snapshots_.pop_front();
    }
}

std::expected<std::vector<std::uint32_t>, std::string> SnapshotStore::add(Snapshot snapshot, std::uint32_t& id) {
    prune();
    if (snapshot.world.bytes > limits_.max_bytes) {
        return std::unexpected("the scene's record (" + std::to_string(snapshot.world.bytes >> 20) +
                               " MiB) exceeds the snapshot budget (" + std::to_string(limits_.max_bytes >> 20) +
                               " MiB)");
    }
    std::vector<std::uint32_t> evicted;
    while (!snapshots_.empty() && (snapshots_.size() >= limits_.max_count ||
                                   bytes_ + snapshot.world.bytes > limits_.max_bytes)) {
        evicted.push_back(snapshots_.front().id);
        bytes_ -= snapshots_.front().world.bytes;
        snapshots_.pop_front();
    }
    snapshot.id = next_id_++;
    snapshot.taken = now();
    id = snapshot.id;
    bytes_ += snapshot.world.bytes;
    snapshots_.push_back(std::move(snapshot));
    return evicted;
}

bool SnapshotStore::expired(const Snapshot& s) const { return now() - s.taken >= limits_.ttl; }

const Snapshot* SnapshotStore::find(std::uint32_t id) const {
    const auto it = std::ranges::find(snapshots_, id, &Snapshot::id);
    return it == snapshots_.end() || expired(*it) ? nullptr : &*it;
}

const Snapshot* SnapshotStore::find(const std::string& label) const {
    for (auto it = snapshots_.rbegin(); it != snapshots_.rend(); ++it) {
        if (it->label == label && !expired(*it)) return &*it;
    }
    return nullptr;
}

bool SnapshotStore::erase(std::uint32_t id) {
    const auto it = std::ranges::find(snapshots_, id, &Snapshot::id);
    if (it == snapshots_.end() || expired(*it)) return false;
    bytes_ -= it->world.bytes;
    snapshots_.erase(it);
    return true;
}

void SnapshotStore::clear() {
    snapshots_.clear();
    bytes_ = 0;
}

std::chrono::seconds SnapshotStore::expires_in(const Snapshot& s) const {
    const auto left = limits_.ttl - std::chrono::duration_cast<std::chrono::seconds>(now() - s.taken);
    return std::max(left, std::chrono::seconds{0});
}

} // namespace engine::remote::world
