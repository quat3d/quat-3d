// The Inspector's Import section (ROADMAP E2.5): a settings change is one undoable step through
// asset.set_import, and the section draws for every kind that has settings.

#ifdef ENGINE_EDITOR

#include <memory>
#include <string>

#include <gtest/gtest.h>

#include "asset_db/asset_db_support.hpp"
#include "editor/asset_import_panel.hpp"
#include "engine/asset_db/asset_database.hpp"
#include "engine/asset_db/import_settings.hpp"
#include "engine/core/command_stack.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_project.hpp"

namespace {

namespace ed = engine::editor;
using nlohmann::json;
using quat::test::guid_n;
using quat::test::meta_text;

struct Fixture {
    quat::test::TempProject                          p{"quat_import_panel"};
    std::shared_ptr<engine::asset_db::AssetDatabase> db = std::make_shared<engine::asset_db::AssetDatabase>(p.path());
    engine::core::CommandStack                       stack;
    ed::AssetBrowserOps                              ops;
    Fixture() {
        p.write("assets/m.glb", "glb");
        p.write("assets/m.glb.meta", meta_text(guid_n(1), "model"));
        p.write("assets/t.png", "png");
        p.write("assets/t.png.meta", meta_text(guid_n(2), "texture"));
        EXPECT_TRUE(db->scan(quat::test::plain_scan()).has_value());
        ops.db = db;
        ops.undo = &stack;
        ops.enabled = true;
    }
};

TEST(AssetImportPanel, ASettingsChangeIsOneUndoStepThatWritesTheMeta) {
    Fixture f;
    ASSERT_OK(f.stack.execute(ed::make_import_command(f.ops, "assets/m.glb", json::object(), json{{"lods", 3}, {"scale", 0.5}})));
    EXPECT_EQ(f.stack.undo_count(), 1U);
    EXPECT_EQ(f.stack.undo_label(), "Import settings m.glb");
    EXPECT_NE(f.p.read("assets/m.glb.meta").find("\"lods\": 3"), std::string::npos);
    ASSERT_OK(f.stack.undo());
    EXPECT_EQ(f.p.read("assets/m.glb.meta").find("lods"), std::string::npos) << "back to the defaults";
    ASSERT_OK(f.stack.redo());
    EXPECT_NE(f.p.read("assets/m.glb.meta").find("\"scale\": 0.5"), std::string::npos);
    // A step that sets what is already there is not an error; an invalid one is refused and not recorded.
    EXPECT_FALSE(f.stack.execute(ed::make_import_command(f.ops, "assets/m.glb", json::object(), json{{"lods", 99}})).has_value());
    EXPECT_EQ(f.stack.undo_count(), 1U);
}

TEST(AssetImportPanel, SettingsRoundTripThroughTheStructsTheRowsEdit) {
    using namespace engine::asset_db;
    ModelImport m;
    m.lods = 3;
    m.blend_to_mask = 0.25F;
    m.up_axis = UpAxis::z;
    auto back = parse_model_import(import_to_json(m));
    ASSERT_TRUE(back.has_value()) << back.error().message;
    EXPECT_EQ(*back, m);
    const AssetType model{engine::asset::AssetKind::model, false};
    auto            overrides = canonical_import(model, import_to_json(m));
    ASSERT_TRUE(overrides.has_value());
    EXPECT_EQ(*overrides, (json{{"blend_to_mask", 0.25}, {"lods", 3}, {"up_axis", "z"}}));
    TextureImport t;
    t.max_size = 512;
    EXPECT_EQ(*parse_texture_import(import_to_json(t)), t);
    HdriImport h;
    h.max_width = 2048;
    EXPECT_EQ(*parse_hdri_import(import_to_json(h)), h);
    AudioImport a;
    a.gain_db = -3.5F;
    EXPECT_EQ(*parse_audio_import(import_to_json(a)), a);
}

} // namespace

#endif // ENGINE_EDITOR
