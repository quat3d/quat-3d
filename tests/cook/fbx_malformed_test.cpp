// FBX import (#338): untrusted files are refused with precise errors, never
// crash the converter, and leave no output behind. Fuzz-style: every prefix
// length class and seeded byte corruptions of a valid file either convert
// to a GLB that validates or fail cleanly.

#include <random>

#include <gtest/gtest.h>

#include "cook/fbx_fixtures.hpp"
#include "engine/cook/fbx_import.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace fs = std::filesystem;

std::string error_for(const fs::path& dir, const std::string& bytes, const engine::cook::FbxConvertOptions& o = {}) {
    const fs::path fbx = dir / "in.fbx";
    const fs::path glb = dir / "out.glb";
    fbx_fixture::write_text(fbx, bytes);
    auto r = engine::cook::convert_fbx(fbx, glb, o);
    EXPECT_FALSE(r.has_value());
    EXPECT_FALSE(fs::exists(glb));
    EXPECT_FALSE(fs::exists(dir / "out.glb.partial"));
    return r ? std::string{} : r.error().message;
}

#define EXPECT_CONTAINS(haystack, needle) \
    EXPECT_NE((haystack).find(needle), std::string::npos) << (haystack)

// A binary FBX header (magic, version 7400) followed by `body`.
std::string binary(std::string_view body) {
    std::string out("Kaydara FBX Binary  \0\x1a\0", 23);
    const std::uint32_t version = 7400;
    out.append(reinterpret_cast<const char*>(&version), 4);
    out.append(body);
    return out;
}

TEST(FbxImport, MalformedFilesAreRefusedPrecisely) {
    quat::test::TempDir dir("fbx-bad");
    EXPECT_CONTAINS(error_for(dir.path(), ""), "empty");
    EXPECT_CONTAINS(error_for(dir.path(), "PK\x03\x04 this is a zip, not FBX"), "not an FBX file");
    // A binary header whose first node record is cut off.
    EXPECT_CONTAINS(error_for(dir.path(), binary(std::string("\x40\x00\x00", 3))), "truncated");
    // An ASCII file cut inside a node.
    const std::string ascii = fbx_fixture::skinned_character();
    EXPECT_CONTAINS(error_for(dir.path(), ascii.substr(0, ascii.find("TypeFlags"))), "truncated");
    // Parses, but holds nothing to convert (the scene graph without geometry).
    test_fbx::Writer empty;
    empty.connect(empty.model("Lonely", "Null"), 0);
    EXPECT_CONTAINS(error_for(dir.path(), empty.text()), "nothing to convert");
    // Over the size cap: refused before reading.
    engine::cook::FbxConvertOptions small;
    small.limits.max_file_bytes = 64;
    EXPECT_CONTAINS(error_for(dir.path(), fbx_fixture::skinned_character(), small), "over the 64-byte limit");
    // Over the parser memory cap.
    engine::cook::FbxConvertOptions tight;
    tight.limits.max_parser_bytes = 64 * 1024;
    EXPECT_CONTAINS(error_for(dir.path(), fbx_fixture::skinned_character(), tight), "memory limit");
}

TEST(FbxImport, DeepHierarchiesAreRefused) {
    quat::test::TempDir dir("fbx-deep");
    test_fbx::Writer w;
    std::int64_t parent = 0;
    for (int i = 0; i < 300; ++i) {
        const auto n = w.model("n" + std::to_string(i), "Null");
        w.connect(n, parent);
        parent = n;
    }
    EXPECT_CONTAINS(error_for(dir.path(), w.text()), "deeper than 256 levels");
}

TEST(FbxImport, TruncatedAndCorruptedFilesNeverCrash) {
    quat::test::TempDir dir("fbx-fuzz");
    const std::string good = fbx_fixture::skinned_character();
    std::mt19937 rng(338);
    int converted = 0;
    int refused = 0;
    const auto run = [&](const std::string& bytes) {
        const fs::path fbx = dir.path() / "f.fbx";
        const fs::path glb = dir.path() / "f.glb";
        fbx_fixture::write_text(fbx, bytes);
        std::error_code ec;
        fs::remove(glb, ec);
        auto r = engine::cook::convert_fbx(fbx, glb);
        if (r) {
            ++converted; // convert_fbx re-validated the GLB before writing it
            EXPECT_TRUE(fs::exists(glb));
        } else {
            ++refused;
            EXPECT_FALSE(r.error().message.empty());
            EXPECT_FALSE(fs::exists(glb));
        }
    };
    // Truncations.
    for (std::size_t len = 0; len < good.size(); len += good.size() / 40 + 1) run(good.substr(0, len));
    // Seeded corruptions: overwrite a few bytes with digits, separators and noise.
    static constexpr std::string_view k_noise = "0123456789-,.:*{}\"\n\xff\x00";
    for (int i = 0; i < 120; ++i) {
        std::string bytes = good;
        const int flips = 1 + static_cast<int>(rng() % 6);
        for (int f = 0; f < flips; ++f) {
            bytes[rng() % bytes.size()] = k_noise[rng() % k_noise.size()];
        }
        run(bytes);
    }
    // Binary noise after a valid header.
    for (int i = 0; i < 40; ++i) {
        std::string body(64 + rng() % 512, '\0');
        for (char& c : body) c = static_cast<char>(rng());
        run(binary(body));
    }
    EXPECT_GT(refused, 0);
    EXPECT_GE(converted + refused, 200);
}

} // namespace
