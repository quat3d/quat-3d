// FogVolume component codec (R13.3): scene files, scene.* remote methods,
// Lua and the editor read and write local fog volumes through it.

#include <string>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/scene/component_json.hpp"
#include "engine/scene/fog_volume.hpp"
#include "support/expect_ok.hpp"

namespace {

using json = nlohmann::json;
namespace s = engine::scene;

class FogVolumeCodec : public ::testing::Test {
protected:
    entt::registry r;
    entt::entity   e = r.create();

    [[nodiscard]] auto apply(const json& v, bool strict = true) {
        return s::apply_component(r, e, "fog_volume", v, strict);
    }
    [[nodiscard]] const s::FogVolume& fog() const { return r.get<s::FogVolume>(e); }
};

TEST_F(FogVolumeCodec, RoundTripsEveryField) {
    const json authored = {{"shape", "ellipsoid"},
                           {"density", 0.05},
                           {"albedo", {0.8, 0.85, 0.9}},
                           {"edge_fade", 0.4},
                           {"height_falloff", 3.0}};
    ASSERT_OK(apply(authored));
    EXPECT_EQ(fog().shape, s::FogVolumeShape::ellipsoid);
    EXPECT_FLOAT_EQ(fog().density, 0.05F);
    EXPECT_FLOAT_EQ(fog().albedo.z, 0.9F);

    const json encoded = s::encode_components(r, e)["fog_volume"];
    ASSERT_EQ(encoded.size(), authored.size());
    EXPECT_EQ(encoded["shape"], "ellipsoid");
    for (const char* key : {"density", "edge_fade", "height_falloff"}) {
        EXPECT_FLOAT_EQ(encoded[key].get<float>(), authored[key].get<float>()) << key;
    }
    for (int i = 0; i < 3; ++i) {
        EXPECT_FLOAT_EQ(encoded["albedo"][i].get<float>(), authored["albedo"][i].get<float>());
    }

    // Decoding what was encoded onto another entity gives the same encoding.
    const entt::entity copy = r.create();
    ASSERT_OK(s::apply_component(r, copy, "fog_volume", encoded, true));
    EXPECT_EQ(s::encode_components(r, copy)["fog_volume"], encoded);
}

TEST_F(FogVolumeCodec, MergeKeepsFieldsNotMentioned) {
    ASSERT_OK(apply({{"density", 0.1}, {"shape", "ellipsoid"}}));
    ASSERT_OK(apply({{"edge_fade", 0.5}}));
    EXPECT_FLOAT_EQ(fog().density, 0.1F);
    EXPECT_EQ(fog().shape, s::FogVolumeShape::ellipsoid);
    EXPECT_FLOAT_EQ(fog().edge_fade, 0.5F);
    EXPECT_FLOAT_EQ(fog().height_falloff, s::FogVolume{}.height_falloff);
}

TEST_F(FogVolumeCodec, StrictErrorsNameTheFieldAndChangeNothing) {
    ASSERT_OK(apply({{"density", 0.02}}));
    const struct {
        json        value;
        const char* field;
    } bad[] = {
        {{{"shape", "cylinder"}}, "shape"},
        {{{"density", -0.1}}, "density"},
        {{{"density", 5.0}}, "density"},
        {{{"edge_fade", 1.5}}, "edge_fade"},
        {{{"height_falloff", "steep"}}, "height_falloff"},
        {{{"albedo", {1, 2}}}, "albedo"},
        {{{"densty", 0.1}}, "densty"},
    };
    for (const auto& b : bad) {
        const auto result = apply(b.value);
        ASSERT_FALSE(result.has_value()) << b.value.dump();
        EXPECT_NE(result.error().message.find(b.field), std::string::npos)
            << result.error().message;
        EXPECT_FLOAT_EQ(fog().density, 0.02F) << "a rejected edit must not apply: "
                                              << b.value.dump();
    }
}

TEST_F(FogVolumeCodec, IsListedAddableAndRemovable) {
    const s::ComponentInfo* info = s::find_component_info("fog_volume");
    ASSERT_NE(info, nullptr);
    EXPECT_TRUE(info->addable);
    EXPECT_TRUE(info->writable);
    ASSERT_OK(apply(json::object()));
    EXPECT_TRUE(r.all_of<s::FogVolume>(e));
    EXPECT_TRUE(s::remove_component(r, e, "fog_volume"));
    EXPECT_FALSE(r.all_of<s::FogVolume>(e));
}

} // namespace
