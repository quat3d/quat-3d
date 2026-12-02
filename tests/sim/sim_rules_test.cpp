// The simulation's determinism rules, checked on its sources (ROADMAP G21.0,
// docs/design/rts.md §4.6): engine_sim holds no float or double, includes no
// <cmath> (libm's results differ in the last bit between platforms), and
// iterates no unordered container (its order differs between standard
// libraries). It also uses no std::hash (implementation-defined values), no
// container ordered by pointer (addresses differ per run), and no std::sort
// (unstable: equal keys land in an order each standard library chooses; use
// std::stable_sort, or a comparator that is a total order on unique keys,
// through stable_sort all the same). engine/sim/convert.hpp and src/sim/convert.cpp are the one
// allowed bridge to floating point, for load time and presentation. Modelled
// on vendored_math_rule_test.cpp; comments and string literals may name
// anything.

#include <array>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "engine/core/utf8_path.hpp"

namespace {

namespace fs = std::filesystem;

// Whole identifiers that may not appear in simulation code.
constexpr std::array<std::string_view, 7> k_banned_identifiers = {
    "float", "double", "unordered_map", "unordered_set", "unordered_multimap", "unordered_multiset", "rand"};
// Qualified names that may not appear (followed by a non-identifier).
constexpr std::array<std::string_view, 4> k_banned_qualified = {"std::hash", "std::sort", "std::ranges::sort",
                                                                "qsort"};
// Ordered containers whose first template argument (the key) must not be a
// pointer: std::map<T*, ...>, std::set<T*>, ...
constexpr std::array<std::string_view, 6> k_ordered_containers = {"map",      "set",      "multimap",
                                                                  "multiset", "flat_map", "flat_set"};

bool identifier_char(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_'; }

// True when `code` names an ordered container whose key type holds a '*'.
bool pointer_keyed(std::string_view code) {
    for (const std::string_view name : k_ordered_containers) {
        for (std::size_t at = code.find(name); at != std::string_view::npos; at = code.find(name, at + 1)) {
            if (at > 0 && identifier_char(code[at - 1])) continue;
            std::size_t i = at + name.size();
            while (i < code.size() && (code[i] == ' ' || code[i] == '\t')) ++i;
            if (i >= code.size() || code[i] != '<') continue;
            int depth = 0;
            for (++i; i < code.size(); ++i) {
                const char c = code[i];
                if (c == '<') ++depth;
                if (c == '>' && depth-- == 0) break;
                if (c == ',' && depth == 0) break;
                if (c == '*' && depth == 0) return true;
            }
        }
    }
    return false;
}

// Headers that may not be included.
constexpr std::array<std::string_view, 5> k_banned_headers = {"<cmath>", "<math.h>", "<random>", "<unordered_map>",
                                                              "<unordered_set>"};
// Files allowed to convert to and from floating point.
constexpr std::array<std::string_view, 2> k_allowed = {"convert.hpp", "convert.cpp"};

// The code of a line without comments and the contents of string and
// character literals; `in_block` carries a /* comment across lines.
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
        const char c = line[i];
        // A ' between digits is a digit separator (1'000), not a literal.
        if (c == '\'' && i > 0 && std::isalnum(static_cast<unsigned char>(line[i - 1])) != 0) {
            out.push_back(c);
            continue;
        }
        if ((c == '"' || c == '\'') && !(c == '"' && line.substr(0, i).find("#include") != std::string_view::npos)) {
            // Skip the literal (escapes included); keep the quotes.
            out.push_back(c);
            for (++i; i < line.size() && line[i] != c; ++i) {
                if (line[i] == '\\') ++i;
            }
            out.push_back(c);
            continue;
        }
        out.push_back(c);
    }
    return out;
}

// Rule violations in `text`, one "<label>:<line>: <what>" per finding.
std::vector<std::string> violations_in(std::string_view label, std::string_view text) {
    std::vector<std::string> out;
    bool in_block = false;
    int n = 0;
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = text.find('\n', start);
        if (end == std::string_view::npos) end = text.size();
        const std::string_view line = text.substr(start, end - start);
        ++n;
        const std::string code = code_of(line, in_block);
        for (const std::string_view name : k_banned_identifiers) {
            for (std::size_t at = code.find(name); at != std::string::npos; at = code.find(name, at + 1)) {
                if (at > 0 && identifier_char(code[at - 1])) continue;
                const std::size_t after = at + name.size();
                if (after < code.size() && identifier_char(code[after])) continue;
                out.push_back(std::string(label) + ":" + std::to_string(n) + ": " + std::string(name));
            }
        }
        for (const std::string_view name : k_banned_qualified) {
            for (std::size_t at = code.find(name); at != std::string::npos; at = code.find(name, at + 1)) {
                if (at > 0 && (identifier_char(code[at - 1]) || code[at - 1] == ':')) continue;
                const std::size_t after = at + name.size();
                if (after < code.size() && identifier_char(code[after])) continue;
                out.push_back(std::string(label) + ":" + std::to_string(n) + ": " + std::string(name));
            }
        }
        if (pointer_keyed(code)) {
            out.push_back(std::string(label) + ":" + std::to_string(n) + ": container ordered by pointer");
        }
        if (code.find("#include") != std::string::npos) {
            for (const std::string_view header : k_banned_headers) {
                if (code.find(header) != std::string::npos) {
                    out.push_back(std::string(label) + ":" + std::to_string(n) + ": " + std::string(header));
                }
            }
        }
        start = end + 1;
    }
    return out;
}

std::string read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

bool allowed(const fs::path& file) {
    const std::string name = engine::core::path_to_generic_utf8(file.filename());
    for (const std::string_view a : k_allowed) {
        if (name == a) return true;
    }
    return false;
}

} // namespace

// The scanner itself: a control that must find what the rule forbids, so the
// real check below cannot pass by finding nothing.
TEST(SimRules, ScannerFindsViolations) {
    EXPECT_EQ(violations_in("t", "float x = 1;").size(), 1U);
    EXPECT_EQ(violations_in("t", "static double f(double);").size(), 2U);
    EXPECT_EQ(violations_in("t", "#include <cmath>").size(), 1U);
    EXPECT_EQ(violations_in("t", "std::unordered_map<int, int> m;").size(), 1U);
    EXPECT_EQ(violations_in("t", "int a; /* float\n double */ int b;").size(), 0U);
    EXPECT_EQ(violations_in("t", "// a double-checked float").size(), 0U);
    EXPECT_EQ(violations_in("t", "log(\"no float here\");").size(), 0U);
    EXPECT_EQ(violations_in("t", "int floats = 0; int my_double = 1; rand_state++;").size(), 0U);
    EXPECT_EQ(violations_in("t", "#include \"engine/sim/fixed.hpp\"").size(), 0U);
    EXPECT_EQ(violations_in("t", "std::size_t h = std::hash<int>{}(3);").size(), 1U);
    EXPECT_EQ(violations_in("t", "std::sort(v.begin(), v.end());").size(), 1U);
    EXPECT_EQ(violations_in("t", "std::ranges::sort(v);").size(), 1U);
    EXPECT_EQ(violations_in("t", "std::stable_sort(v.begin(), v.end(), less);").size(), 0U);
    EXPECT_EQ(violations_in("t", "std::map<const Unit*, int> by_unit;").size(), 1U);
    EXPECT_EQ(violations_in("t", "std::set<Unit *> seen;").size(), 1U);
    EXPECT_EQ(violations_in("t", "std::map<std::uint32_t, Unit*> by_id;").size(), 0U);
    EXPECT_EQ(violations_in("t", "std::uint64_t hash() const; hash_ = 0;").size(), 0U);
}

TEST(SimRules, SimulationCodeHasNoFloatingPointOrUnorderedContainers) {
    const fs::path root = engine::core::path_from_utf8(QUAT_PROJECT_ROOT);
    std::vector<fs::path> files;
    for (const fs::path& dir : {root / "src" / "sim", root / "include" / "engine" / "sim"}) {
        ASSERT_TRUE(fs::is_directory(dir)) << engine::core::path_to_generic_utf8(dir);
        for (const auto& entry : fs::recursive_directory_iterator(dir)) {
            const fs::path& p = entry.path();
            const fs::path ext = p.extension();
            if (ext == ".cpp" || ext == ".hpp" || ext == ".inc") files.push_back(p);
        }
    }
    ASSERT_GE(files.size(), 6U);
    std::vector<std::string> found;
    for (const fs::path& f : files) {
        if (allowed(f)) continue;
        const std::vector<std::string> v =
            violations_in(engine::core::path_to_generic_utf8(f.lexically_relative(root)), read_file(f));
        found.insert(found.end(), v.begin(), v.end());
    }
    std::string list;
    for (const std::string& s : found) list += "\n  " + s;
    EXPECT_TRUE(found.empty()) << "simulation code must stay integer and ordered (docs/design/rts.md §4.6): "
                                  "convert through engine/sim/convert.hpp, sort with std::stable_sort, key by SimId:"
                               << list;
}
