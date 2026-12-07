#include "engine/pack/assets_cli.hpp"

#include <filesystem>
#include <ostream>

#include "engine/asset_db/asset_db_api.hpp"
#include "engine/asset_db/guid.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/scene/asset_migrate.hpp"
#include "engine/scene/asset_migrate_api.hpp"

namespace engine::pack {

namespace fs = std::filesystem;

std::string_view assets_usage() {
    return "usage: quat-assets migrate [--check] [--project <dir>]\n"
           "       quat-assets references <path | guid> [--project <dir>]\n"
           "\n"
           "  migrate     give every asset a .meta (GUID) and rewrite scene files to format 3\n"
           "              ({guid, path} references); idempotent. --check writes nothing and\n"
           "              exits 1 if anything would change.\n"
           "  references  list the scenes and scripts that name an asset\n"
           "\n"
           "exit codes: 0 ok, 1 --check found changes, 2 usage error, 3 failure\n";
}

int run_assets_cli(std::span<const std::string> args, std::ostream& out, std::ostream& err) {
    const auto usage_error = [&](const std::string& why) {
        err << "quat-assets: " << why << '\n' << assets_usage();
        return 2;
    };
    if (args.empty()) return usage_error("a command is needed");
    if (args[0] == "--help" || args[0] == "-h" || args[0] == "help") {
        out << assets_usage();
        return 0;
    }
    const std::string& command = args[0];
    if (command != "migrate" && command != "references") return usage_error("unknown command '" + command + "'");

    bool        check = false;
    fs::path    project = fs::current_path();
    std::string target;
    for (std::size_t i = 1; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (a == "--check" && command == "migrate") {
            check = true;
        } else if (a == "--project") {
            if (i + 1 >= args.size()) return usage_error("--project needs a folder");
            project = core::path_from_utf8(args[++i]);
        } else if (command == "references" && target.empty() && !a.starts_with("--")) {
            target = a;
        } else {
            return usage_error("unexpected argument '" + a + "'");
        }
    }
    std::error_code ec;
    if (!fs::is_directory(project, ec)) return usage_error("--project: '" + core::path_to_utf8(project) + "' is not a folder");

    if (command == "migrate") {
        scene::MigrateOptions options;
        options.dry_run = check;
        auto report = scene::migrate_assets(project, options);
        if (!report) {
            err << "quat-assets: " << report.error().message << '\n';
            return 3;
        }
        for (const std::string& path : report->minted) out << (check ? "would mint " : "minted ") << path << ".meta\n";
        for (const scene::SceneMigration& s : report->scenes) {
            out << (check ? "would rewrite " : "rewrote ") << s.path << " (version " << s.version_from << " -> 3, " << s.references
                << " references)\n";
        }
        for (const std::string& w : report->warnings) out << "warning: " << w << '\n';
        out << (report->changed() ? (check ? "changes needed\n" : "migrated\n") : "up to date\n");
        return check && report->changed() ? 1 : 0;
    }

    if (target.empty()) return usage_error("references needs a path or a GUID");
    nlohmann::json params = nlohmann::json::object();
    if (asset_db::guid_from_string(target, /*lenient=*/true)) {
        params["guid"] = target;
    } else {
        params["path"] = target;
    }
    auto found = scene::asset_references_call(project, params);
    if (!found) {
        err << "quat-assets: " << found.error().message << '\n';
        return 3;
    }
    out << found->dump(2) << '\n';
    return 0;
}

} // namespace engine::pack
