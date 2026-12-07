#include "engine/asset_db/asset_db_api.hpp"

#include <map>
#include <mutex>

#include "engine/asset_db/cook_jobs.hpp"
#include "engine/asset_db/cook_stamp.hpp"
#include "engine/asset_db/import_settings.hpp"
#include "engine/asset_db/meta_layout.hpp"
#include "engine/core/json_fields.hpp"
#include "engine/core/utf8_path.hpp"

namespace engine::asset_db {

namespace {

using Json = nlohmann::json;
namespace fs = std::filesystem;

constexpr std::size_t k_max_refs = 10'000;

[[nodiscard]] std::unexpected<ApiError> invalid(std::string message) {
    return std::unexpected(ApiError{ApiError::Kind::invalid_params, std::move(message)});
}

[[nodiscard]] Json kind_json(AssetType type) { return type_name(type); }

[[nodiscard]] Json resolution_json(const Resolution& r) {
    Json out{{"guid", r.guid ? Json(guid_to_string(*r.guid)) : Json(nullptr)},
             {"path", r.path},
             {"state", std::string(state_name(r.state))},
             {"managed", r.managed}};
    if (r.state != Resolution::State::missing) out["kind"] = kind_json(r.type);
    return out;
}

// "guid:<hex>" or a path.
[[nodiscard]] std::expected<AssetRef, ApiError> ref_from_json(const Json& j, std::size_t index) {
    const std::string where = "refs[" + std::to_string(index) + "]";
    AssetRef           ref;
    if (j.is_string()) {
        std::string      text;
        const Json       holder{{"ref", j}}; // JsonFields reads objects: the checked read of a bare string
        core::JsonFields wrapper(holder, where);
        wrapper.string("ref", text, 4096);
        if (auto ok = wrapper.finish(); !ok) return invalid(ok.error().message);
        if (text.starts_with("guid:")) {
            const auto guid = guid_from_string(std::string_view(text).substr(5), /*lenient=*/true);
            if (!guid) return invalid(where + ": 'guid:' needs 32 hex digits");
            ref.guid = guid;
        } else {
            ref.path = text;
        }
    } else if (j.is_object()) {
        core::JsonFields f(j, where);
        std::string      guid_text;
        f.string("guid", guid_text, 64).string("path", ref.path, 4096);
        if (auto ok = f.finish(); !ok) return invalid(ok.error().message);
        if (!guid_text.empty()) {
            ref.guid = guid_from_string(guid_text, true);
            if (!ref.guid) return invalid(where + ".guid: expected 32 hex digits");
        }
    } else {
        return invalid(where + ": expected a path string, \"guid:<hex>\" or {guid?, path?}");
    }
    if (!ref.guid && ref.path.empty()) return invalid(where + ": needs a guid or a path");
    return ref;
}

[[nodiscard]] bool is_model(AssetType type) {
    return !type.folder && (type.kind == asset::AssetKind::model || type.kind == asset::AssetKind::animation);
}

// {settings, schema?, cook?, stale}: the kind's settings with defaults filled
// in, and for a model the state of its cooked file under cooked/ (uncooked:
// none; cooked; stale: the stamp beside it no longer matches the source or the
// settings). `import` is the meta's overrides, valid or not.
void add_import_view(Json& out, const fs::path& root, const IndexEntry& entry, const Json& import) {
    if (!has_import_settings(entry.type)) return;
    if (!validate_import(entry.type, import)) return; // reported as a warning by the caller
    const Json settings = effective_import(entry.type, import);
    out["settings"] = settings;
    if (!is_model(entry.type)) return;
    CookState state = CookState::uncooked;
    if (auto stamp = model_cook_stamp(root, entry.path, settings)) state = cook_state(cooked_path(root, entry.path), *stamp);
    out["cook"] = std::string(to_string(state));
    out["stale"] = state == CookState::stale;
}

} // namespace

std::shared_ptr<AssetDatabase> shared_database(const fs::path& project_root) {
    static std::mutex                                     mutex;
    static std::map<std::string, std::shared_ptr<AssetDatabase>> databases;
    std::string key = core::path_to_generic_utf8(project_root.lexically_normal());
    while (key.size() > 1 && key.back() == '/') key.pop_back();
    const std::scoped_lock lock(mutex);
    auto&                  slot = databases[key];
    if (!slot) slot = std::make_shared<AssetDatabase>(project_root);
    return slot;
}

std::expected<void, ApiError> refresh(AssetDatabase& db) {
    // Read-only (AssetDatabase::rescan): nothing is written (no meta, no cache),
    // duplicates are reported under provisional GUIDs. Writers are asset.mint and
    // the editor's own scan; the roots and the built-in root are those of the
    // last scan (the application's start-up scan sets them).
    if (auto ok = db.rescan(); !ok) return std::unexpected(ApiError{ApiError::Kind::failed, ok.error().message});
    return {};
}

std::expected<Json, ApiError> asset_info(AssetDatabase& db, const Json& params) {
    core::JsonFields f(params, "");
    std::string      path;
    std::string      guid_text;
    f.string("path", path, 4096).string("guid", guid_text, 64);
    if (auto ok = f.finish(); !ok) return invalid(ok.error().message);
    if (path.empty() == guid_text.empty()) return invalid("give exactly one of 'path' and 'guid'");

    std::optional<Guid> guid;
    if (!guid_text.empty()) {
        guid = guid_from_string(guid_text, true);
        if (!guid) return invalid("guid: expected 32 hex digits");
    } else {
        auto normal = normalize_asset_path(path);
        if (!normal) return invalid("path: " + normal.error());
        path = std::move(*normal);
    }
    if (auto ok = refresh(db); !ok) return std::unexpected(ok.error());
    const std::shared_ptr<const Index> index = db.snapshot();
    if (!guid && index->is_collision(path)) {
        const IndexEntry* winner = index->find_path(path);
        return std::unexpected(ApiError{ApiError::Kind::failed,
                                        "path: '" + path + "' differs from '" + (winner ? winner->path : std::string()) +
                                            "' only in case and was left out of the index; rename one of them"});
    }
    const IndexEntry* entry = guid ? index->find_guid(*guid) : index->find_path(path);
    if (entry == nullptr) {
        if (!guid && index->is_unmanaged(path)) {
            const AssetType type{asset::asset_kind_from_extension(core::path_from_utf8(path)), false};
            return Json{{"guid", nullptr}, {"path", path}, {"kind", kind_json(type)}, {"managed", false},
                        {"note", "the file has no .meta yet; use asset.mint to give it a GUID"}};
        }
        if (guid) return std::unexpected(ApiError{ApiError::Kind::not_found, "guid: no asset has GUID " + guid_to_string(*guid)});
        return std::unexpected(ApiError{ApiError::Kind::not_found, "path: no asset '" + path + "' under the asset roots"});
    }
    Json out{{"guid", guid_to_string(entry->guid)}, {"path", entry->path}, {"kind", kind_json(entry->type)},
             {"managed", true}};
    if (entry->type.folder) out["folder"] = true;
    if (auto meta = db.read_meta(*entry)) {
        out["import"] = meta->import;
        add_import_view(out, db.project_root(), *entry, meta->import);
    } else {
        out["import"] = Json::object();
        out["warnings"] = Json::array({meta.error().message});
    }
    for (const Diagnostic& d : index->diagnostics()) {
        if (d.path == entry->path || d.path == meta_path_for(entry->path)) {
            if (!out.contains("warnings")) out["warnings"] = Json::array();
            out["warnings"].push_back(d.message);
        }
    }
    return out;
}

std::expected<Json, ApiError> asset_mint(AssetDatabase& db, const Json& params) {
    core::JsonFields f(params, "");
    std::string      path;
    f.string("path", path, 4096);
    if (auto ok = f.finish(); !ok) return invalid(ok.error().message);
    if (path.empty()) return invalid("path: required (a file, or a folder to make an asset folder)");
    auto normal = normalize_asset_path(path);
    if (!normal) return invalid("path: " + normal.error());
    if (auto ok = refresh(db); !ok) return std::unexpected(ok.error());
    const bool created = db.snapshot()->find_path(*normal) == nullptr;
    auto       guid = db.mint(*normal);
    if (!guid) return std::unexpected(ApiError{ApiError::Kind::failed, guid.error().message});
    const IndexEntry* entry = db.snapshot()->find_guid(*guid);
    Json              out{{"guid", guid_to_string(*guid)}, {"path", *normal}, {"created", created}};
    if (entry != nullptr) out["kind"] = kind_json(entry->type);
    return out;
}

std::expected<Json, ApiError> asset_set_import(AssetDatabase& db, const Json& params) {
    core::JsonFields f(params, "");
    std::string      path;
    std::string      guid_text;
    bool             recook = false;
    f.string("path", path, 4096).string("guid", guid_text, 64).boolean("recook", recook);
    const Json* import = f.raw("import");
    if (auto ok = f.finish(); !ok) return invalid(ok.error().message);
    if (path.empty() == guid_text.empty()) return invalid("give exactly one of 'path' and 'guid'");
    if (import == nullptr || !import->is_object()) {
        return invalid("import: required, an object of overrides ({} restores the defaults)");
    }
    if (json_nesting_depth(import->dump(-1, ' ', false, Json::error_handler_t::replace)) > k_meta_max_depth) {
        return invalid("import: nested too deeply");
    }
    if (auto ok = refresh(db); !ok) return std::unexpected(ok.error());
    const std::shared_ptr<const Index> index = db.snapshot();
    const IndexEntry*                  entry = nullptr;
    if (!guid_text.empty()) {
        const auto guid = guid_from_string(guid_text, true);
        if (!guid) return invalid("guid: expected 32 hex digits");
        entry = index->find_guid(*guid);
        if (entry == nullptr) return std::unexpected(ApiError{ApiError::Kind::not_found, "guid: no asset has GUID " + guid_to_string(*guid)});
    } else {
        const auto normal = normalize_asset_path(path);
        if (!normal) return invalid("path: " + normal.error());
        entry = index->find_path(*normal);
        if (entry == nullptr) {
            return std::unexpected(ApiError{ApiError::Kind::not_found,
                                            index->is_unmanaged(*normal)
                                                ? "path: '" + *normal + "' has no .meta yet; use asset.mint first"
                                                : "path: no asset '" + *normal + "' under the asset roots"});
        }
    }
    // Refuse before anything is written: an error response leaves the meta as it was.
    if (recook && !is_model(entry->type)) return invalid("recook: only models are cooked");
    const auto stored = db.set_import(entry->guid, *import);
    if (!stored) {
        // A schema problem is the caller's to correct; anything else is a failure.
        const bool schema = stored.error().message.starts_with("import:");
        return std::unexpected(ApiError{schema ? ApiError::Kind::invalid_params : ApiError::Kind::failed, stored.error().message});
    }
    Json out{{"guid", guid_to_string(entry->guid)}, {"path", entry->path}, {"kind", kind_json(entry->type)},
             {"import", stored->import}, {"changed", stored->changed}, {"stale", false}};
    add_import_view(out, db.project_root(), *entry, stored->import);
    if (recook) {
        // A long cook runs as a job (asset.cook_job); the settings are already stored.
        if (auto job = CookJobs::instance().start(db.project_root(), entry->path)) {
            out["job"] = CookJobs::instance().status(*job);
        } else {
            out["recook_error"] = job.error().message;
        }
    }
    return out;
}

std::expected<Json, ApiError> asset_cook_job(AssetDatabase& /*db*/, const Json& params) {
    core::JsonFields f(params, "");
    std::string      id;
    bool             cancel = false;
    f.string("id", id, 64).boolean("cancel", cancel);
    if (auto ok = f.finish(); !ok) return invalid(ok.error().message);
    CookJobs& jobs = CookJobs::instance();
    if (id.empty()) {
        if (cancel) return invalid("cancel: needs the job's id");
        return jobs.list();
    }
    if (cancel && !jobs.cancel(id) && jobs.status(id).is_null()) {
        return std::unexpected(ApiError{ApiError::Kind::not_found, "id: no cook job '" + id + "'"});
    }
    Json status = jobs.status(id);
    if (status.is_null()) return std::unexpected(ApiError{ApiError::Kind::not_found, "id: no cook job '" + id + "'"});
    if (cancel) status["cancel_requested"] = true;
    return status;
}

std::expected<Json, ApiError> asset_resolve(AssetDatabase& db, const Json& params) {
    core::JsonFields f(params, "");
    const Json*      refs = nullptr;
    refs = f.raw("refs");
    if (auto ok = f.finish(); !ok) return invalid(ok.error().message);
    if (refs == nullptr || !refs->is_array()) return invalid("refs: expected an array of references");
    if (refs->size() > k_max_refs) return invalid("refs: at most " + std::to_string(k_max_refs) + " references per call");
    std::vector<AssetRef> parsed;
    parsed.reserve(refs->size());
    for (std::size_t i = 0; i < refs->size(); ++i) {
        auto ref = ref_from_json((*refs)[i], i);
        if (!ref) return std::unexpected(ref.error());
        parsed.push_back(std::move(*ref));
    }
    if (auto ok = refresh(db); !ok) return std::unexpected(ok.error());
    Json resolved = Json::array();
    for (const AssetRef& ref : parsed) resolved.push_back(resolution_json(db.resolve(ref)));
    return Json{{"resolved", std::move(resolved)}};
}

} // namespace engine::asset_db
