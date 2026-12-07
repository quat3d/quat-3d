// Asset references in scene data: see include/engine/scene/asset_refs.hpp.

#include "engine/scene/asset_refs.hpp"

#include <mutex>
#include <set>
#include <string_view>
#include <utility>

#include "engine/asset_db/asset_database.hpp"
#include "engine/asset_db/meta_layout.hpp"
#include "scene/component_json_internal.hpp"

namespace engine::scene {

namespace {

std::mutex                                g_default_mutex;
std::shared_ptr<asset_db::AssetDatabase>  g_default_db;

} // namespace

struct AssetRefScope {
    std::shared_ptr<asset_db::AssetDatabase> database;
    AssetRefReport*                          report = nullptr;
    bool                                     write_refs = false;
    std::string                              owner;
    AssetRefScope*                           previous = nullptr;
};

namespace {
thread_local AssetRefScope* t_scope = nullptr;
} // namespace

void set_default_asset_database(std::shared_ptr<asset_db::AssetDatabase> database) {
    const std::scoped_lock lock(g_default_mutex);
    g_default_db = std::move(database);
}

std::shared_ptr<asset_db::AssetDatabase> default_asset_database() {
    const std::scoped_lock lock(g_default_mutex);
    return g_default_db;
}

ScopedAssetRefs::ScopedAssetRefs(Options options) : state_(std::make_unique<AssetRefScope>()) {
    // A scope without a database of its own inherits the enclosing scope's (or the default).
    if (options.database) {
        state_->database = std::move(options.database);
    } else if (t_scope != nullptr && t_scope->database) {
        state_->database = t_scope->database;
    } else {
        state_->database = default_asset_database();
    }
    state_->report = options.report;
    state_->write_refs = options.write_refs;
    previous_ = t_scope;
    state_->previous = t_scope;
    t_scope = state_.get();
}

ScopedAssetRefs::~ScopedAssetRefs() { t_scope = previous_; }

void ScopedAssetRefs::set_owner(std::string owner) { state_->owner = std::move(owner); }

void set_asset_ref_owner(std::string owner) {
    if (t_scope != nullptr) t_scope->owner = std::move(owner);
}

std::vector<std::string> AssetRefReport::warnings() const {
    std::vector<std::string>             out;
    std::set<std::pair<std::string, std::string>> seen; // (guid, written): once per asset
    for (const AssetRefEvent& e : events) {
        if (e.state == AssetRefEvent::State::ok) continue;
        if (!seen.emplace(e.guid, e.written).second) continue;
        const std::string who = (e.owner.empty() ? std::string() : e.owner + " ") + e.field;
        if (e.state == AssetRefEvent::State::stale_hint) {
            out.push_back(who + ": the path hint '" + e.written + "' is stale; the asset is now at '" + e.path +
                          "' (GUID " + e.guid + "); saving the scene updates the hint");
        } else {
            out.push_back(who + ": asset " + (e.guid.empty() ? std::string("(no GUID)") : "GUID " + e.guid) +
                          " (last path '" + e.written + "') was not found; the default asset is used");
        }
    }
    return out;
}

std::shared_ptr<asset_db::AssetDatabase> active_asset_database() {
    if (t_scope != nullptr && t_scope->database) return t_scope->database;
    return default_asset_database();
}

namespace detail {

namespace {

[[nodiscard]] std::shared_ptr<asset_db::AssetDatabase> active_database() { return active_asset_database(); }

[[nodiscard]] std::string strip_prefix(const std::string& path, std::string_view prefix) {
    if (prefix.empty()) return path;
    return path.starts_with(prefix) ? path.substr(prefix.size()) : std::string();
}

} // namespace

ResolvedAssetRef resolve_asset_ref(std::string_view field, const std::optional<asset_db::Guid>& guid,
                                   const std::string& hint, std::string_view prefix) {
    ResolvedAssetRef out;
    out.path = hint;
    out.guid = guid;
    const auto db = active_database();
    if (!db) return out; // no database: a reference is its path hint, as before

    asset_db::AssetRef ref;
    ref.guid = guid;
    if (!hint.empty()) ref.path = std::string(prefix) + hint;
    const asset_db::Resolution res = db->resolve(ref);
    AssetRefEvent::State state = AssetRefEvent::State::ok;
    switch (res.state) {
    case asset_db::Resolution::State::ok: break;
    case asset_db::Resolution::State::stale_hint: state = AssetRefEvent::State::stale_hint; break;
    case asset_db::Resolution::State::missing: state = AssetRefEvent::State::missing; break;
    }
    if (res.state == asset_db::Resolution::State::missing) {
        // A path-only reference to a file that is not there is the loader's to
        // report, as it always was; only a GUID that no asset has is "missing".
        if (!guid) state = AssetRefEvent::State::ok;
    } else {
        std::string relative = strip_prefix(res.path, prefix);
        if (relative.empty()) {
            // Found, but outside the folder this field is relative to: unusable here.
            state = AssetRefEvent::State::missing;
        } else {
            out.path = std::move(relative);
            if (res.guid) out.guid = res.guid;
        }
    }
    out.state = state;
    if (t_scope != nullptr && t_scope->report != nullptr &&
        (state != AssetRefEvent::State::ok || t_scope->report->keep_ok)) {
        AssetRefEvent e;
        e.state = state;
        e.field = std::string(field);
        e.owner = t_scope->owner;
        e.guid = out.guid ? asset_db::guid_to_string(*out.guid) : std::string();
        e.written = hint;
        e.path = out.path;
        t_scope->report->events.push_back(std::move(e));
    }
    return out;
}

void asset_ref_field(core::JsonFields& f, std::string_view key, std::string& path, std::size_t max_len,
                     std::string_view field, std::string_view prefix) {
    const json* v = f.raw(key);
    if (v == nullptr || v->is_null()) return;
    std::optional<asset_db::Guid> guid;
    std::string                   hint;
    if (v->is_string()) {
        std::string text;
        if (!core::JsonFields::read_string(*v, text) || text.size() > max_len) {
            f.fail(key, "expected a path string of at most " + std::to_string(max_len) + " bytes");
            return;
        }
        if (text.starts_with("guid:")) {
            guid = asset_db::guid_from_string(std::string_view(text).substr(5), /*lenient=*/true);
            if (!guid) {
                f.fail(key, "'guid:' needs 32 hex digits");
                return;
            }
        } else {
            hint = std::move(text);
        }
    } else if (v->is_object()) {
        core::JsonFields obj(*v, "");
        std::string      guid_text;
        obj.string("guid", guid_text, 64).string("path", hint, max_len);
        if (auto ok = obj.finish(); !ok) {
            f.fail(key, ok.error().message);
            return;
        }
        if (!guid_text.empty()) {
            guid = asset_db::guid_from_string(guid_text, /*lenient=*/true);
            if (!guid) {
                f.fail(key, "guid: expected 32 hex digits");
                return;
            }
        }
        if (!guid && hint.empty() && !obj.has("path")) {
            f.fail(key, "an asset reference needs a guid or a path");
            return;
        }
    } else {
        f.fail(key, "expected a path string, \"guid:<hex>\" or {guid, path}");
        return;
    }
    path = resolve_asset_ref(field, guid, hint, prefix).path;
}

json asset_ref_json(const std::string& path, std::string_view prefix) {
    if (t_scope == nullptr || !t_scope->write_refs || path.empty()) return json(path);
    const auto db = active_database();
    if (!db) return json(path);
    const auto guid = db->guid_of(std::string(prefix) + path);
    if (!guid) return json(path);
    return json{{"guid", asset_db::guid_to_string(*guid)}, {"path", path}};
}

} // namespace detail

} // namespace engine::scene
