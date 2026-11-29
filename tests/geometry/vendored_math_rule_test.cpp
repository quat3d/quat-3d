// The vendored geometry libraries call no libm transcendental (ROADMAP R23.1,
// docs/geometry.md "Determinism"): Clipper2's and MikkTSpace's trigonometry
// is routed to det_math (quat_geometry_det_*), because the C runtimes' sin,
// cos, acos, atan2, pow, log ... differ in the last bit between MSVC, glibc
// and Apple libm, and Clipper2 turns that into different round-join vertex
// counts. Checked on the sources, so an upgrade of either library that
// brings a call back fails on every platform. Only the compiled translation
// units are scanned: clipper.h's double-precision and Ellipse helpers use
// std::pow / sin / cos, and engine_geometry does not call them.

#include <array>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "engine/core/utf8_path.hpp"

namespace {

namespace fs = std::filesystem;

constexpr std::array<std::string_view, 34> k_transcendentals = {
    "sin",   "cos",   "tan",    "asin",  "acos",   "atan",  "atan2", "sinh",  "cosh",
    "tanh",  "exp",   "exp2",   "expm1", "log",    "log2",  "log10", "log1p", "pow",
    "cbrt",  "hypot", "sinf",   "cosf",  "tanf",   "acosf", "asinf", "atanf", "atan2f",
    "expf",  "logf",  "powf",   "sincos", "sincosf", "erf", "tgamma"};

bool identifier_char(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_'; }

// The code part of a line: without `//` and `/* ... */` comments (which may
// span lines: `in_block` carries the state), so prose naming cos() is fine.
std::string code_of(std::string_view line, bool& in_block) {
    std::string out;
    for (std::size_t i = 0; i < line.size(); ++i) {
        if (in_block) {
            if (line.compare(i, 2, "*/") == 0) {
                in_block = false;
                ++i;
            }
            continue;
        }
        if (line.compare(i, 2, "/*") == 0) {
            in_block = true;
            ++i;
            continue;
        }
        if (line.compare(i, 2, "//") == 0) break;
        out.push_back(line[i]);
    }
    return out;
}

// "name(" with `name` a whole identifier (std::name( counts too).
std::vector<std::string> calls_in(const fs::path& file) {
    std::vector<std::string> out;
    std::ifstream in(file, std::ios::binary);
    std::string line;
    bool in_block = false;
    for (int n = 1; std::getline(in, line); ++n) {
        const std::string code = code_of(line, in_block);
        for (const std::string_view name : k_transcendentals) {
            for (std::size_t at = code.find(name); at != std::string_view::npos; at = code.find(name, at + 1)) {
                if (at > 0 && identifier_char(code[at - 1])) continue;
                std::size_t end = at + name.size();
                if (end < code.size() && identifier_char(code[end])) continue;
                while (end < code.size() && (code[end] == ' ' || code[end] == '\t')) ++end;
                if (end < code.size() && code[end] == '(') {
                    out.push_back(engine::core::path_to_generic_utf8(file.filename()) + ":" + std::to_string(n) + ": " + line);
                }
            }
        }
    }
    return out;
}

} // namespace

TEST(VendoredMathRule, CompiledVendorSourcesCallNoLibmTranscendental) {
    const fs::path vendor = engine::core::path_from_utf8(QUAT_PROJECT_ROOT) / "src" / "geometry" / "vendor";
    std::vector<fs::path> files;
    for (const auto& entry : fs::directory_iterator(vendor / "clipper2" / "src")) {
        if (entry.path().extension() == ".cpp") files.push_back(entry.path());
    }
    files.push_back(vendor / "mikktspace" / "mikktspace.c");
    ASSERT_GE(files.size(), 4U) << "vendored sources not found under " << engine::core::path_to_generic_utf8(vendor);
    std::vector<std::string> found;
    for (const fs::path& f : files) {
        ASSERT_TRUE(fs::exists(f)) << engine::core::path_to_generic_utf8(f);
        const std::vector<std::string> calls = calls_in(f);
        found.insert(found.end(), calls.begin(), calls.end());
    }
    std::string list;
    for (const std::string& s : found) list += "\n  " + s;
    EXPECT_TRUE(found.empty()) << "route these through quat_geometry_det_* (det_math.cpp):" << list;
}
