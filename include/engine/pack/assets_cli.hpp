#pragma once

// quat-assets: the asset database's command line (ROADMAP E2.3,
// docs/design/asset-db.md §8). The executable (tools/quat-assets/main.cpp) only
// forwards its arguments.
//
//   quat-assets migrate [--check] [--project <dir>]
//       Gives every asset a .meta and rewrites scene files to format 3
//       ({guid, path} references). Idempotent. With --check nothing is written
//       and the exit code is 1 when anything would change (for CI), else 0.
//   quat-assets references <path | guid> [--project <dir>]
//       The scenes and scripts that name an asset.
//
// Exit codes: 0 ok, 1 --check found changes, 2 usage error, 3 failure.

#include <iosfwd>
#include <span>
#include <string>
#include <string_view>

namespace engine::pack {

[[nodiscard]] std::string_view assets_usage();

// `args` excludes the program name. Output goes to `out`, problems to `err`.
[[nodiscard]] int run_assets_cli(std::span<const std::string> args, std::ostream& out, std::ostream& err);

} // namespace engine::pack
