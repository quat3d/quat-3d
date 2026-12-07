// Import settings by kind (ROADMAP E2.4, docs/design/asset-db.md D6, §4.4):
// the schemas, overrides-only storage and the `.meta` parse.

#include <string>

#include <gtest/gtest.h>

#include "asset_db_support.hpp"
#include "engine/asset_db/import_settings.hpp"
#include "support/expect_ok.hpp"

namespace {

using namespace engine::asset_db;
using engine::asset::AssetKind;
using nlohmann::json;

constexpr AssetType k_texture{AssetKind::texture, false};
constexpr AssetType k_model{AssetKind::model, false};
constexpr AssetType k_hdri{AssetKind::hdri, false};
constexpr AssetType k_audio{AssetKind::audio, false};

TEST(ImportSettings, EmptyMeansTheDefaultsOfEveryKind) {
    EXPECT_EQ(*parse_texture_import(json::object()), TextureImport{});
    EXPECT_EQ(*parse_model_import(json::object()), ModelImport{});
    EXPECT_EQ(*parse_hdri_import(json::object()), HdriImport{});
    EXPECT_EQ(*parse_audio_import(json::object()), AudioImport{});
    // The defaults of docs/design/asset-db.md §4.4.
    const TextureImport t;
    EXPECT_EQ(t.color_space, TextureColorSpace::srgb);
    EXPECT_EQ(t.normal_layout, NormalLayout::xy);
    EXPECT_TRUE(t.mips);
    EXPECT_EQ(t.max_size, 8192);
    EXPECT_EQ(t.codec, TextureCodec::etc1s);
    const ModelImport m;
    EXPECT_EQ(m.scale, 1.0F);
    EXPECT_EQ(m.up_axis, UpAxis::y);
    EXPECT_EQ(m.simplify, 1.0F);
    EXPECT_EQ(m.lods, 1);
    EXPECT_FALSE(m.blend_to_mask.has_value());
    EXPECT_EQ(m.colliders, ColliderMode::none);
    EXPECT_TRUE(HdriImport{}.extract_sun);
    EXPECT_EQ(AudioImport{}.stream, AudioStream::automatic);
    EXPECT_FALSE(AudioImport{}.loop);
    EXPECT_EQ(AudioImport{}.gain_db, 0.0F);
}

TEST(ImportSettings, ReadsEverySettingOfEveryKind) {
    auto t = parse_texture_import(json{{"color_space", "normal"}, {"normal_layout", "rgb"}, {"mips", false}, {"max_size", 1024}, {"codec", "uastc"}});
    ASSERT_TRUE(t.has_value()) << t.error().message;
    EXPECT_EQ(t->color_space, TextureColorSpace::normal);
    EXPECT_EQ(t->normal_layout, NormalLayout::rgb);
    EXPECT_FALSE(t->mips);
    EXPECT_EQ(t->max_size, 1024);
    EXPECT_EQ(t->codec, TextureCodec::uastc);

    auto m = parse_model_import(json{{"scale", 0.01}, {"up_axis", "z"}, {"simplify", 0.5}, {"lods", 3}, {"lod_ratio", {0.6, 0.3}},
                                     {"blend_to_mask", 0.5}, {"colliders", "convex"}});
    ASSERT_TRUE(m.has_value()) << m.error().message;
    EXPECT_FLOAT_EQ(m->scale, 0.01F);
    EXPECT_EQ(m->up_axis, UpAxis::z);
    EXPECT_FLOAT_EQ(m->simplify, 0.5F);
    EXPECT_EQ(m->lods, 3);
    EXPECT_FLOAT_EQ(m->lod_ratio[0], 0.6F);
    EXPECT_FLOAT_EQ(m->lod_ratio[1], 0.3F);
    EXPECT_FLOAT_EQ(m->lod_ratio[2], 0.125F) << "levels not given keep their default";
    ASSERT_TRUE(m->blend_to_mask.has_value());
    EXPECT_FLOAT_EQ(*m->blend_to_mask, 0.5F);
    EXPECT_EQ(m->colliders, ColliderMode::convex);
    EXPECT_FALSE(parse_model_import(json{{"blend_to_mask", "off"}})->blend_to_mask.has_value()) << "\"off\" spelled out";

    auto h = parse_hdri_import(json{{"max_width", 2048}, {"extract_sun", false}});
    ASSERT_TRUE(h.has_value()) << h.error().message;
    EXPECT_EQ(h->max_width, 2048);
    EXPECT_FALSE(h->extract_sun);

    auto a = parse_audio_import(json{{"stream", "always"}, {"loop", true}, {"gain_db", -6.5}});
    ASSERT_TRUE(a.has_value()) << a.error().message;
    EXPECT_EQ(a->stream, AudioStream::always);
    EXPECT_TRUE(a->loop);
    EXPECT_FLOAT_EQ(a->gain_db, -6.5F);
}

TEST(ImportSettings, AnUnknownKeyIsAnErrorNamingTheKnownOnes) {
    auto m = parse_model_import(json{{"lod", 2}});
    ASSERT_FALSE(m.has_value());
    EXPECT_NE(m.error().message.find("meta.import.lod"), std::string::npos) << m.error().message;
    EXPECT_NE(m.error().message.find("unknown field"), std::string::npos) << m.error().message;
    for (const char* key : {"scale", "up_axis", "simplify", "lods", "lod_ratio", "blend_to_mask", "colliders"}) {
        EXPECT_NE(m.error().message.find(key), std::string::npos) << key << " missing from: " << m.error().message;
    }
    auto t = parse_texture_import(json{{"srgb", true}});
    ASSERT_FALSE(t.has_value());
    EXPECT_NE(t.error().message.find("color_space"), std::string::npos) << t.error().message;
    EXPECT_FALSE(parse_hdri_import(json{{"width", 1}}).has_value());
    EXPECT_FALSE(parse_audio_import(json{{"volume", 1}}).has_value());
}

TEST(ImportSettings, ValuesOutOfRangeNameTheKey) {
    const auto message = [](auto parse, const json& j) {
        auto r = parse(j);
        EXPECT_FALSE(r.has_value()) << j.dump();
        return r ? std::string() : r.error().message;
    };
    EXPECT_NE(message(parse_texture_import, json{{"color_space", "hdr"}}).find("color_space"), std::string::npos);
    EXPECT_NE(message(parse_texture_import, json{{"max_size", 3}}).find("max_size"), std::string::npos);
    EXPECT_NE(message(parse_texture_import, json{{"max_size", 16385}}).find("max_size"), std::string::npos);
    EXPECT_NE(message(parse_texture_import, json{{"mips", "yes"}}).find("mips"), std::string::npos);
    EXPECT_NE(message(parse_model_import, json{{"scale", 0}}).find("scale"), std::string::npos);
    EXPECT_NE(message(parse_model_import, json{{"scale", -1}}).find("scale"), std::string::npos);
    EXPECT_NE(message(parse_model_import, json{{"up_axis", "x"}}).find("up_axis"), std::string::npos);
    EXPECT_NE(message(parse_model_import, json{{"simplify", 1.5}}).find("simplify"), std::string::npos);
    EXPECT_NE(message(parse_model_import, json{{"lods", 5}}).find("lods"), std::string::npos);
    EXPECT_NE(message(parse_model_import, json{{"lods", 2.5}}).find("lods"), std::string::npos);
    EXPECT_NE(message(parse_model_import, json{{"lod_ratio", json::array()}}).find("lod_ratio"), std::string::npos);
    EXPECT_NE(message(parse_model_import, json{{"lod_ratio", {0.5, 0.4, 0.3, 0.2}}}).find("lod_ratio"), std::string::npos);
    EXPECT_NE(message(parse_model_import, json{{"lod_ratio", {0}}}).find("lod_ratio"), std::string::npos);
    EXPECT_NE(message(parse_model_import, json{{"blend_to_mask", 2}}).find("blend_to_mask"), std::string::npos);
    EXPECT_NE(message(parse_model_import, json{{"blend_to_mask", "on"}}).find("blend_to_mask"), std::string::npos);
    EXPECT_NE(message(parse_model_import, json{{"colliders", "box"}}).find("colliders"), std::string::npos);
    EXPECT_NE(message(parse_hdri_import, json{{"max_width", 10}}).find("max_width"), std::string::npos);
    EXPECT_NE(message(parse_hdri_import, json{{"max_width", 40000}}).find("max_width"), std::string::npos);
    EXPECT_NE(message(parse_audio_import, json{{"stream", "yes"}}).find("stream"), std::string::npos);
    EXPECT_NE(message(parse_audio_import, json{{"gain_db", 100}}).find("gain_db"), std::string::npos);
    EXPECT_FALSE(parse_model_import(json::array()).has_value()) << "import is an object";
    EXPECT_FALSE(parse_model_import(json{{"scale", "big"}}).has_value());
}

TEST(ImportSettings, EveryOtherKindMustHaveAnEmptyImport) {
    for (const AssetKind kind : {AssetKind::scene, AssetKind::data, AssetKind::shader, AssetKind::script, AssetKind::lut,
                                 AssetKind::font, AssetKind::text, AssetKind::map}) {
        const AssetType type{kind, false};
        EXPECT_OK(validate_import(type, json::object())) << type_name(type);
        auto bad = validate_import(type, json{{"anything", 1}});
        ASSERT_FALSE(bad.has_value()) << type_name(type);
        EXPECT_NE(bad.error().message.find(type_name(type)), std::string::npos) << bad.error().message;
        EXPECT_NE(bad.error().message.find("anything"), std::string::npos) << bad.error().message;
        EXPECT_FALSE(has_import_settings(type));
        EXPECT_TRUE(import_schema(type).is_null());
        EXPECT_TRUE(effective_import(type, json::object()).is_null());
    }
    const AssetType folder{AssetKind::other, true};
    EXPECT_OK(validate_import(folder, json::object()));
    EXPECT_FALSE(validate_import(folder, json{{"lods", 2}}).has_value());
}

TEST(ImportSettings, AnimationUsesTheModelSchemaAndOnlyTheFourKindsHaveSettings) {
    EXPECT_OK(validate_import(AssetType{AssetKind::animation, false}, json{{"lods", 2}}));
    for (const AssetType type : {k_texture, k_model, k_hdri, k_audio}) {
        EXPECT_TRUE(has_import_settings(type)) << type_name(type);
        EXPECT_TRUE(import_schema(type).is_object());
    }
    const json schema = import_schema(k_model);
    EXPECT_EQ(schema["lods"]["default"], 1);
    EXPECT_EQ(schema["blend_to_mask"]["default"], "off");
    EXPECT_TRUE(schema["colliders"]["allowed"].is_string());
}

TEST(ImportSettings, OnlyWhatDiffersFromTheDefaultsIsStored) {
    auto c = canonical_import(k_model, json{{"lods", 3}, {"scale", 1.0}, {"up_axis", "y"}, {"blend_to_mask", "off"}, {"simplify", 0.5}});
    ASSERT_TRUE(c.has_value()) << c.error().message;
    EXPECT_EQ(*c, (json{{"lods", 3}, {"simplify", 0.5}})) << "defaults spelled out are dropped";
    EXPECT_EQ(*canonical_import(k_model, json::object()), json::object());
    EXPECT_EQ(*canonical_import(k_model, json{{"scale", 0.01}}), (json{{"scale", 0.01}})) << "stored as written, not as a float's expansion";
    EXPECT_EQ(canonical_import(k_model, json{{"scale", 0.01}})->dump(), R"({"scale":0.01})");
    EXPECT_EQ(*canonical_import(k_texture, json{{"mips", true}, {"codec", "uastc"}}), (json{{"codec", "uastc"}}));
    EXPECT_EQ(*canonical_import(k_hdri, json{{"extract_sun", true}, {"max_width", 0}}), json::object());
    EXPECT_EQ(*canonical_import(k_audio, json{{"gain_db", 0}, {"loop", true}}), (json{{"loop", true}}));
    EXPECT_EQ(*canonical_import(k_model, json{{"lod_ratio", {0.5, 0.25, 0.125}}}), json::object()) << "the default list";
    EXPECT_EQ(*canonical_import(k_model, json{{"lod_ratio", {0.5}}}), json::object()) << "a short list that equals the default";
    EXPECT_EQ((*canonical_import(k_model, json{{"lod_ratio", {0.4}}}))["lod_ratio"], (json{0.4, 0.25, 0.125}));
    EXPECT_EQ(*canonical_import(AssetType{AssetKind::text, false}, json::object()), json::object());
    EXPECT_FALSE(canonical_import(k_model, json{{"nope", 1}}).has_value());
}

TEST(ImportSettings, EffectiveSettingsFillInTheDefaults) {
    const json s = effective_import(k_model, json{{"lods", 3}});
    EXPECT_EQ(s["lods"], 3);
    EXPECT_EQ(s["scale"], 1.0);
    EXPECT_EQ(s["up_axis"], "y");
    EXPECT_EQ(s["blend_to_mask"], "off");
    EXPECT_EQ(s["colliders"], "none");
    EXPECT_EQ(effective_import(k_texture, json::object())["max_size"], 8192);
}

TEST(ImportSettings, AMetaWithAnInvalidImportDoesNotParse) {
    const std::string guid = guid_to_string(quat::test::guid_n(1));
    const auto        parse = [&](const std::string& kind, const std::string& import, AssetType type) {
        const std::string text = R"({"format":1,"guid":")" + guid + R"(","kind":")" + kind + R"(","import":)" + import + "}";
        return parse_meta(std::as_bytes(std::span<const char>(text.data(), text.size())), type);
    };
    EXPECT_OK(parse("model", R"({"lods":2})", k_model));
    auto unknown = parse("model", R"({"lod":2})", k_model);
    ASSERT_FALSE(unknown.has_value());
    EXPECT_NE(unknown.error().message.find("known:"), std::string::npos) << unknown.error().message;
    EXPECT_FALSE(parse("texture", R"({"max_size":1})", k_texture).has_value());
    EXPECT_FALSE(parse("script", R"({"x":1})", AssetType{AssetKind::script, false}).has_value());
    EXPECT_OK(parse("script", "{}", AssetType{AssetKind::script, false}));
}

} // namespace
