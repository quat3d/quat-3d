// Move, trash, restore and duplicate of assets (ROADMAP E2.5, docs/design/asset-db.md
// D7): a file and its `.meta` travel together — both or neither — and a failure
// halfway puts back what was already done.

#include <algorithm>
#include <set>

#include "engine/asset_db/asset_database.hpp"
#include "engine/asset_db/asset_meta.hpp"
#include "engine/asset_db/gltf_files.hpp"
#include "engine/asset_db/meta_layout.hpp"
#include "engine/core/confined_file.hpp"
#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"

namespace engine::asset_db {

namespace fs = std::filesystem;

namespace {

constexpr std::string_view k_trash_dir = ".quat/trash";
constexpr std::size_t      k_max_files_per_operation = 200'000;
constexpr std::uint64_t    k_max_copy_bytes = 2ULL << 30U;

using Error = core::Error;

[[nodiscard]] std::unexpected<Error> fail(std::string message) { return std::unexpected(Error{std::move(message)}); }

struct Pair {
    std::string from;
    std::string to;
};

// What a folder or file consists of: files (metas included) and directories,
// project-relative, in walk order (a directory before its contents).
struct Plan {
    std::vector<Pair>        files;
    std::vector<std::string> dirs; // source directories, parents first
    bool                     is_dir = false;
};

[[nodiscard]] bool is_under(std::string_view path, std::string_view folder) {
    return path.size() > folder.size() && path.starts_with(folder) && path[folder.size()] == '/';
}

[[nodiscard]] std::string retarget(std::string_view path, std::string_view from, std::string_view to) {
    return std::string(to) + std::string(path.substr(from.size()));
}

// Lists `from` (a file or a folder) for a move to `to`. Symlinks are refused: a
// link cannot be carried safely and the scan never indexes one that leaves the project.
[[nodiscard]] std::expected<Plan, Error> make_plan(const fs::path& root, const std::string& from, const std::string& to) {
    const auto absolute = core::confine_to_root(root, from);
    if (!absolute) return fail("path: " + absolute.error().message);
    std::error_code ec;
    Plan            plan;
    if (fs::is_symlink(*absolute, ec)) return fail("'" + from + "' is a link; links are not moved");
    if (fs::is_regular_file(*absolute, ec)) {
        plan.files.push_back({from, to});
    } else if (fs::is_directory(*absolute, ec)) {
        plan.is_dir = true;
        plan.dirs.push_back(from);
        fs::recursive_directory_iterator it(*absolute, fs::directory_options::none, ec);
        for (const fs::recursive_directory_iterator end; !ec && it != end; it.increment(ec)) {
            if (plan.files.size() + plan.dirs.size() > k_max_files_per_operation) {
                return fail("'" + from + "' holds more than " + std::to_string(k_max_files_per_operation) + " entries");
            }
            const std::string rel = core::path_to_generic_utf8(fs::relative(it->path(), root, ec));
            if (it->is_symlink(ec)) return fail("'" + rel + "' is a link; links are not moved");
            if (it->is_directory(ec)) {
                plan.dirs.push_back(rel);
            } else if (it->is_regular_file(ec)) {
                plan.files.push_back({rel, retarget(rel, from, to)});
            } else {
                return fail("'" + rel + "' is neither a file nor a folder");
            }
        }
        if (ec) return fail("cannot list '" + from + "': " + ec.message());
    } else {
        return fail("path: no file or folder '" + from + "' in the project");
    }
    // The folder's own meta (`<folder>.meta`) sits beside it, not inside; a file's
    // meta is `<file>.meta` and moves with it.
    const std::string meta = meta_path_for(from);
    if (fs::is_regular_file(root / core::path_from_utf8(meta), ec)) plan.files.push_back({meta, meta_path_for(to)});
    return plan;
}

// Renames every file of `plan`; on a failure puts the renamed ones back. Missing
// target folders are created (and removed again on failure). Source folders left
// empty are removed.
[[nodiscard]] std::expected<void, Error> carry_out(const fs::path& root, const Plan& plan, const std::string& from,
                                                   const std::string& to) {
    std::vector<fs::path> made; // target directories this call created, parents first
    const auto            make_dir = [&](const std::string& rel) -> std::expected<void, Error> {
        const auto absolute = core::confine_to_root(root, rel);
        if (!absolute) return fail("path: " + absolute.error().message);
        std::error_code ec;
        if (fs::exists(*absolute, ec)) return {};
        // Remember the topmost missing ancestor so a rollback removes what was created.
        fs::path top = *absolute;
        while (top.has_parent_path() && !fs::exists(top.parent_path(), ec)) top = top.parent_path();
        fs::create_directories(*absolute, ec);
        if (ec) return fail("cannot create '" + rel + "': " + ec.message());
        made.push_back(top);
        return {};
    };
    const auto undo_dirs = [&] {
        std::error_code ec;
        for (auto it = made.rbegin(); it != made.rend(); ++it) fs::remove_all(*it, ec);
    };
    if (plan.is_dir) {
        for (const std::string& dir : plan.dirs) {
            if (auto ok = make_dir(retarget(dir, from, to)); !ok) {
                undo_dirs();
                return ok;
            }
        }
    }
    std::vector<const Pair*> done;
    for (const Pair& p : plan.files) {
        if (!plan.is_dir || !is_under(p.from, from)) { // a file, or the folder's own meta: its parent must exist
            const std::string parent = core::path_to_generic_utf8(core::path_from_utf8(p.to).parent_path());
            if (!parent.empty()) {
                if (auto ok = make_dir(parent); !ok) {
                    for (auto it = done.rbegin(); it != done.rend(); ++it) (void)core::rename_confined(root, (*it)->to, (*it)->from);
                    undo_dirs();
                    return ok;
                }
            }
        }
        if (auto ok = core::rename_confined(root, p.from, p.to); !ok) {
            for (auto it = done.rbegin(); it != done.rend(); ++it) (void)core::rename_confined(root, (*it)->to, (*it)->from);
            undo_dirs();
            return fail("cannot move '" + p.from + "' to '" + p.to + "': " + ok.error().message);
        }
        done.push_back(&p);
    }
    if (plan.is_dir) { // the emptied source folders, deepest first
        std::error_code ec;
        for (auto it = plan.dirs.rbegin(); it != plan.dirs.rend(); ++it) {
            if (const auto absolute = core::confine_to_root(root, *it)) fs::remove(*absolute, ec);
        }
    }
    return {};
}

[[nodiscard]] bool valid_trash_id(std::string_view id) {
    return !id.empty() && id.size() <= 64 &&
           std::all_of(id.begin(), id.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '-' || c == '_'; });
}

} // namespace

std::expected<std::vector<AssetDatabase::Moved>, core::Error> AssetDatabase::move(std::string_view from_in, std::string_view to_in) {
    const auto from_n = normalize_asset_path(from_in);
    if (!from_n) return fail("from: " + from_n.error());
    const auto to_n = normalize_asset_path(to_in);
    if (!to_n) return fail("to: " + to_n.error());
    const std::string& from = *from_n;
    const std::string& to = *to_n;
    const std::scoped_lock lock(writers_);
    const std::shared_ptr<const Index> index = snapshot();
    for (const std::string* p : {&from, &to}) {
        if (is_hidden_path(*p) || is_meta_path(*p) || !in_roots(*p)) {
            return fail("path: '" + *p + "' is not under an asset root, or is hidden or a meta file");
        }
    }
    if (path_key(from) == path_key(to)) return fail("to: '" + to + "' is the same path");
    if (is_under(path_key(to), path_key(from))) return fail("to: '" + to + "' is inside '" + from + "'");
    if (const IndexEntry* e = index->find_path(from); e != nullptr && e->builtin) {
        return fail("from: '" + from + "' is a built-in asset (read-only)");
    }
    if (index->is_collision(to) || index->find_path(to) != nullptr || index->is_unmanaged(to)) {
        return fail("to: '" + to + "' already exists");
    }
    std::error_code ec;
    if (fs::exists(root_ / core::path_from_utf8(to), ec)) return fail("to: '" + to + "' already exists");
    // A file keeps its kind: the meta says what it is.
    const fs::path from_abs = root_ / core::path_from_utf8(from);
    if (fs::is_regular_file(from_abs, ec) &&
        asset::asset_kind_from_extension(core::path_from_utf8(to)) != asset::asset_kind_from_extension(core::path_from_utf8(from))) {
        return fail("to: '" + to + "' would change the file's kind (" +
                    std::string(asset::asset_kind_name(asset::asset_kind_from_extension(core::path_from_utf8(from)))) + "); keep the extension");
    }
    if (fs::path(from).extension() == ".gltf") {
        const std::string from_dir = core::path_to_generic_utf8(core::path_from_utf8(from).parent_path());
        const std::string to_dir = core::path_to_generic_utf8(core::path_from_utf8(to).parent_path());
        const std::vector<std::string> companions = gltf_external_files(root_, from);
        if (from_dir != to_dir && !companions.empty()) {
            return fail("from: '" + from + "' names external files (" + companions.front() +
                        (companions.size() > 1 ? ", ..." : "") + "); move the folder that holds them instead");
        }
    }
    auto plan = make_plan(root_, from, to);
    if (!plan) return std::unexpected(plan.error());
    std::vector<Moved> moved;
    for (const IndexEntry& e : index->entries()) {
        if (e.path == from || is_under(e.path, from)) moved.push_back({e.guid, e.path, retarget(e.path, from, to)});
    }
    if (moved.empty()) moved.push_back({std::nullopt, from, to});
    if (auto ok = carry_out(root_, *plan, from, to); !ok) return std::unexpected(ok.error());
    ScanOptions options;
    options.roots = roots_;
    options.builtin_root = builtin_root_;
    if (auto ok = scan_locked(options); !ok) return std::unexpected(ok.error());
    note_moved(moved);
    return moved;
}

std::expected<std::vector<AssetDatabase::Moved>, core::Error> AssetDatabase::trash(std::string_view path_in, std::string_view trash_id) {
    const auto path_n = normalize_asset_path(path_in);
    if (!path_n) return fail("path: " + path_n.error());
    const std::string& path = *path_n;
    if (!valid_trash_id(trash_id)) return fail("trash_id: expected letters, digits, '-' and '_'");
    const std::scoped_lock lock(writers_);
    const std::shared_ptr<const Index> index = snapshot();
    if (is_hidden_path(path) || is_meta_path(path) || !in_roots(path)) {
        return fail("path: '" + path + "' is not under an asset root, or is hidden or a meta file");
    }
    if (const IndexEntry* e = index->find_path(path); e != nullptr && e->builtin) {
        return fail("path: '" + path + "' is a built-in asset (read-only)");
    }
    const std::string to = std::string(k_trash_dir) + "/" + std::string(trash_id) + "/" + path;
    std::error_code  ec;
    if (fs::exists(root_ / core::path_from_utf8(to), ec)) return fail("trash_id: '" + std::string(trash_id) + "' already holds '" + path + "'");
    auto plan = make_plan(root_, path, to);
    if (!plan) return std::unexpected(plan.error());
    std::vector<Moved> moved;
    for (const IndexEntry& e : index->entries()) {
        if (e.path == path || is_under(e.path, path)) moved.push_back({e.guid, e.path, retarget(e.path, path, to)});
    }
    if (moved.empty()) moved.push_back({std::nullopt, path, to});
    if (auto ok = carry_out(root_, *plan, path, to); !ok) return std::unexpected(ok.error());
    ScanOptions options;
    options.roots = roots_;
    options.builtin_root = builtin_root_;
    if (auto ok = scan_locked(options); !ok) return std::unexpected(ok.error());
    return moved;
}

std::expected<std::vector<AssetDatabase::Moved>, core::Error> AssetDatabase::restore(std::string_view path_in, std::string_view trash_id) {
    const auto path_n = normalize_asset_path(path_in);
    if (!path_n) return fail("path: " + path_n.error());
    const std::string& path = *path_n;
    if (!valid_trash_id(trash_id)) return fail("trash_id: expected letters, digits, '-' and '_'");
    const std::scoped_lock lock(writers_);
    const std::shared_ptr<const Index> index = snapshot();
    if (is_hidden_path(path) || is_meta_path(path) || !in_roots(path)) {
        return fail("path: '" + path + "' is not under an asset root, or is hidden or a meta file");
    }
    const std::string from = std::string(k_trash_dir) + "/" + std::string(trash_id) + "/" + path;
    std::error_code   ec;
    if (fs::exists(root_ / core::path_from_utf8(path), ec) || index->find_path(path) != nullptr || index->is_collision(path)) {
        return fail("path: '" + path + "' exists again; move or delete it first");
    }
    auto plan = make_plan(root_, from, path);
    if (!plan) return std::unexpected(plan.error());
    if (auto ok = carry_out(root_, *plan, from, path); !ok) return std::unexpected(ok.error());
    // The trash folders this emptied, up to the id's folder.
    for (fs::path dir = (root_ / core::path_from_utf8(from)).parent_path(); dir != root_ / core::path_from_utf8(std::string(k_trash_dir)); dir = dir.parent_path()) {
        if (!fs::remove(dir, ec) || ec) break;
    }
    ScanOptions options;
    options.roots = roots_;
    options.builtin_root = builtin_root_;
    if (auto ok = scan_locked(options); !ok) return std::unexpected(ok.error());
    std::vector<Moved> moved;
    for (const IndexEntry& e : snapshot()->entries()) {
        if (e.path == path || is_under(e.path, path)) moved.push_back({e.guid, retarget(e.path, path, from), e.path});
    }
    if (moved.empty()) moved.push_back({std::nullopt, from, path});
    std::vector<Moved> names_again = moved; // the paths name files again; the trash is no alias
    for (Moved& m : names_again) m.guid.reset();
    note_moved(names_again);
    return moved;
}

void AssetDatabase::empty_trash() {
    const std::scoped_lock lock(writers_);
    std::error_code        ec;
    fs::remove_all(root_ / core::path_from_utf8(std::string(k_trash_dir)), ec);
}

std::expected<std::vector<AssetDatabase::Moved>, core::Error> AssetDatabase::duplicate(std::string_view from_in, std::string_view to_in) {
    const auto from_n = normalize_asset_path(from_in);
    if (!from_n) return fail("from: " + from_n.error());
    const auto to_n = normalize_asset_path(to_in);
    if (!to_n) return fail("to: " + to_n.error());
    const std::string& from = *from_n;
    const std::string& to = *to_n;
    const std::scoped_lock lock(writers_);
    const std::shared_ptr<const Index> index = snapshot();
    for (const std::string* p : {&from, &to}) {
        if (is_hidden_path(*p) || is_meta_path(*p) || !in_roots(*p)) {
            return fail("path: '" + *p + "' is not under an asset root, or is hidden or a meta file");
        }
    }
    if (path_key(from) == path_key(to)) return fail("to: '" + to + "' is the same path");
    if (is_under(path_key(to), path_key(from))) return fail("to: '" + to + "' is inside '" + from + "'");
    if (index->is_collision(to) || index->find_path(to) != nullptr || index->is_unmanaged(to)) {
        return fail("to: '" + to + "' already exists");
    }
    std::error_code ec;
    if (fs::exists(root_ / core::path_from_utf8(to), ec)) return fail("to: '" + to + "' already exists");
    if (fs::is_regular_file(root_ / core::path_from_utf8(from), ec) &&
        asset::asset_kind_from_extension(core::path_from_utf8(to)) != asset::asset_kind_from_extension(core::path_from_utf8(from))) {
        return fail("to: '" + to + "' would change the file's kind; keep the extension");
    }
    if (fs::path(from).extension() == ".gltf" &&
        core::path_from_utf8(from).parent_path() != core::path_from_utf8(to).parent_path() && !gltf_external_files(root_, from).empty()) {
        return fail("from: '" + from + "' names external files; duplicate it in its own folder, or duplicate the folder");
    }
    auto plan = make_plan(root_, from, to);
    if (!plan) return std::unexpected(plan.error());
    // Copy every file but the metas; each source meta becomes a copy with a fresh GUID.
    std::vector<std::string> created; // files written, for rollback
    std::vector<fs::path>    created_dirs;
    const auto rollback = [&] {
        for (auto it = created.rbegin(); it != created.rend(); ++it) (void)core::remove_confined(root_, *it);
        for (auto it = created_dirs.rbegin(); it != created_dirs.rend(); ++it) fs::remove_all(*it, ec);
    };
    if (const auto target_parent = core::confine_to_root(root_, core::path_to_generic_utf8(core::path_from_utf8(to).parent_path())); target_parent && !fs::exists(*target_parent, ec)) {
        fs::path top = *target_parent;
        while (top.has_parent_path() && !fs::exists(top.parent_path(), ec)) top = top.parent_path();
        fs::create_directories(*target_parent, ec);
        created_dirs.push_back(top);
    }
    std::set<Guid>     used;
    std::vector<Moved> result;
    const auto         fresh_guid = [&]() {
        Guid g;
        do {
            g = random_guid();
        } while (g.is_null() || index->find_guid(g) != nullptr || used.count(g) != 0);
        used.insert(g);
        return g;
    };
    for (const std::string& dir : plan->dirs) {
        const auto absolute = core::confine_to_root(root_, retarget(dir, from, to));
        if (!absolute) {
            rollback();
            return fail("path: " + absolute.error().message);
        }
        fs::create_directories(*absolute, ec);
    }
    if (plan->is_dir) created_dirs.push_back(root_ / core::path_from_utf8(to));
    for (const Pair& p : plan->files) {
        if (is_meta_path(p.from)) {
            auto bytes = core::read_confined(root_, p.from, k_meta_max_bytes);
            const std::string source_asset = asset_path_of_meta(p.from);
            const IndexEntry* entry = index->find_path(source_asset);
            if (!bytes || entry == nullptr) continue; // an unreadable or unindexed meta: the copy is simply unmanaged
            auto meta = parse_meta(*bytes, entry->type);
            if (!meta) continue;
            meta->guid = fresh_guid();
            const std::string text = serialize_meta(*meta);
            if (auto ok = core::write_confined(root_, p.to, std::as_bytes(std::span<const char>(text.data(), text.size()))); !ok) {
                rollback();
                return fail("cannot write '" + p.to + "': " + ok.error().message);
            }
            created.push_back(p.to);
            result.push_back({meta->guid, source_asset, asset_path_of_meta(p.to)});
            continue;
        }
        auto bytes = core::read_confined(root_, p.from, k_max_copy_bytes);
        if (!bytes) {
            rollback();
            return fail("cannot read '" + p.from + "': " + bytes.error().message);
        }
        if (auto ok = core::write_confined(root_, p.to, *bytes); !ok) {
            rollback();
            return fail("cannot write '" + p.to + "': " + ok.error().message);
        }
        created.push_back(p.to);
    }
    ScanOptions options;
    options.roots = roots_;
    options.builtin_root = builtin_root_;
    if (auto ok = scan_locked(options); !ok) return std::unexpected(ok.error());
    if (result.empty()) result.push_back({std::nullopt, from, to});
    return result;
}

} // namespace engine::asset_db
