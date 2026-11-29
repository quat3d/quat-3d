// Every scene shipped under assets/scenes/ decodes with today's component
// codecs. A codec change that retires a field (R22.2.1 replaced
// point_light.intensity by lumens) must update the scenes in the same PR:
// otherwise the scene only fails when the game loads it (a CI screenshot row
// that crashes at startup), not in the tests.

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/scene/scene_references.hpp"

namespace {

namespace fs = std::filesystem;

[[nodiscard]] std::vector<fs::path> shipped_scene_files() {
    std::vector<fs::path> out;
    const fs::path dir = fs::path(QUAT_PROJECT_ROOT) / "assets/scenes";
    std::error_code ec;
    for (const fs::directory_entry& e : fs::directory_iterator(dir, ec)) {
        if (e.is_regular_file() && e.path().extension() == ".json") out.push_back(e.path());
    }
    return out;
}

TEST(ShippedScenes, EveryShippedSceneDecodes) {
    const std::vector<fs::path> files = shipped_scene_files();
    ASSERT_FALSE(files.empty()) << "no scenes under assets/scenes";
    int scenes = 0;
    for (const fs::path& file : files) {
        std::ifstream in(file);
        const nlohmann::json doc = nlohmann::json::parse(in, nullptr, /*allow_exceptions=*/false);
        if (!engine::scene::is_scene_document(doc)) continue; // other JSON (e.g. a demo manifest)
        ++scenes;
        const auto refs = engine::scene::scene_file_references(file);
        EXPECT_TRUE(refs.has_value()) << (refs ? std::string() : refs.error().message);
    }
    EXPECT_GT(scenes, 0);
}

} // namespace
