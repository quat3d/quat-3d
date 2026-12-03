// asset.reload's cache keys (#305 review, #514): a model spawned through the
// remote API is cached under its absolute path, the same file loaded by a
// scene under the project-relative one. Reloading must drop both.

#include <expected>
#include <filesystem>

#include <gtest/gtest.h>

#include "app/model_reload.hpp"
#include "engine/asset/asset_manager.hpp"
#include "engine/core/error.hpp"

namespace {

using engine::asset::AssetManager;
using engine::core::Error;

struct Dummy {
    int value = 0;
};

Dummy load(AssetManager& manager, const std::string& key, int value) {
    return *manager.load<Dummy>(key, [value](const std::filesystem::path&) -> std::expected<Dummy, Error> {
        return Dummy{value};
    });
}

TEST(ModelReload, DropsTheAbsoluteAndTheProjectRelativeKey) {
    const std::filesystem::path root = std::filesystem::path("/project");
    const std::filesystem::path model = root / "assets" / "models" / "hero.glb";
    AssetManager manager;
    (void)load(manager, model.generic_string() + "#mesh0", 1);      // as a spawn caches it
    (void)load(manager, "assets/models/hero.glb#mesh0", 2);         // as a scene file names it
    (void)load(manager, "assets/models/other.glb#mesh0", 3);        // another model

    EXPECT_EQ(quat::app::reload_model_cache(manager, root, model), 2U);

    int reads = 0;
    const auto again = [&](const std::string& key) {
        return manager.load<Dummy>(key, [&](const std::filesystem::path&) -> std::expected<Dummy, Error> {
            ++reads;
            return Dummy{9};
        });
    };
    EXPECT_EQ(again(model.generic_string() + "#mesh0")->value, 9);
    EXPECT_EQ(again("assets/models/hero.glb#mesh0")->value, 9);
    EXPECT_EQ(again("assets/models/other.glb#mesh0")->value, 3) << "the other model stayed cached";
    EXPECT_EQ(reads, 2);
}

} // namespace
