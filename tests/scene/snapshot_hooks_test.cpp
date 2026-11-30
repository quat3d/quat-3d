// Snapshot copy hooks on the component codec (ROADMAP S9.7.2): Play/Stop and
// Duplicate copy every registered component through its codec, so a
// component is covered from the moment it registers, engine or game module.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <utility>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/scene/camera_rig.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/dynamic_mesh.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_snapshot.hpp"
#include "engine/weather/weather_state.hpp"

namespace {

namespace s = engine::scene;
using nlohmann::json;

// One entity per addable component, each added from `{}` (its defaults).
struct EveryComponent {
    std::vector<std::pair<const s::ComponentCodec*, entt::entity>> entities;
};

EveryComponent add_every_component(s::Scene& scene) {
    EveryComponent all;
    const s::ComponentRegistry& components = s::component_registry();
    for (std::size_t i = 0; i < components.size(); ++i) {
        const s::ComponentCodec& codec = components.at(i);
        if (!codec.addable || !codec.writable) continue;
        const entt::entity e = scene.create_entity(codec.name);
        const auto added = codec.apply(scene.registry(), e, json::object(), /*strict=*/false);
        EXPECT_TRUE(added.has_value())
            << codec.name << ": " << (added ? "" : added.error().message);
        // A component whose defaults count as absent (an empty material
        // override) is not added from `{}`: nothing to copy.
        if (codec.has(scene.registry(), e)) all.entities.emplace_back(&codec, e);
    }
    return all;
}

// Every registered component comes back from Stop as it was at Play: the
// codec encodes the same JSON before and after.
TEST(SnapshotHooks, EveryRegisteredComponentSurvivesPlayStop) {
    s::Scene scene;
    entt::registry& r = scene.registry();
    const EveryComponent all = add_every_component(scene);
    ASSERT_FALSE(all.entities.empty());
    std::vector<json> before;
    for (const auto& [codec, e] : all.entities) before.push_back(codec->encode(r, e, {}));

    const s::SceneSnapshot snapshot = s::capture_scene(scene);
    // A destructive play session: every entity gone, a new one made.
    r.clear();
    (void)scene.create_entity("intruder");
    s::restore_scene(scene, snapshot);

    for (std::size_t i = 0; i < all.entities.size(); ++i) {
        const auto& [codec, e] = all.entities[i];
        ASSERT_TRUE(r.valid(e)) << codec->name;
        ASSERT_TRUE(codec->has(r, e)) << codec->name << " was dropped by Play/Stop";
        EXPECT_EQ(codec->encode(r, e, {}), before[i]) << codec->name;
    }
}

TEST(SnapshotHooks, EveryRegisteredComponentIsDuplicated) {
    s::Scene scene;
    const EveryComponent all = add_every_component(scene);
    for (const auto& [codec, e] : all.entities) {
        const entt::entity copy = s::duplicate_entity(scene, e);
        ASSERT_TRUE(scene.registry().valid(copy)) << codec->name;
        EXPECT_TRUE(codec->has(scene.registry(), copy)) << codec->name << " was not duplicated";
    }
}

TEST(SnapshotHooks, EveryCodecHasCopyHooks) {
    const s::ComponentRegistry& components = s::component_registry();
    for (std::size_t i = 0; i < components.size(); ++i) {
        EXPECT_TRUE(components.at(i).snapshot) << components.at(i).name;
        EXPECT_TRUE(components.at(i).duplicate) << components.at(i).name;
    }
}

// Missing from the hand-written list before S9.7.2: the rig (its authored
// targets and its damped state) and its input map came back from Stop gone.
TEST(SnapshotHooks, CameraRigAndInputRoundTrip) {
    s::Scene scene;
    entt::registry& r = scene.registry();
    const entt::entity e = scene.create_entity("strategy camera");
    s::CameraRig rig;
    rig.focus = glm::vec3(10.0F, 0.0F, -4.0F);
    rig.yaw_deg = 90.0F;
    rig.distance = 55.0F;
    rig.yaw_step_deg = 45.0F;
    rig.state.valid = true;
    rig.state.focus = glm::vec3(9.0F, 0.5F, -4.0F);
    r.emplace<s::CameraRig>(e, rig);
    s::CameraRigInput input;
    input.pan = "camera_pan";
    input.zoom = "camera_zoom";
    input.zoom_step = 1.3F;
    r.emplace<s::CameraRigInput>(e, input);

    const s::SceneSnapshot snapshot = s::capture_scene(scene);
    r.get<s::CameraRig>(e).focus = glm::vec3(0.0F);
    r.get<s::CameraRig>(e).state.focus = glm::vec3(0.0F);
    r.remove<s::CameraRigInput>(e);
    s::restore_scene(scene, snapshot);

    ASSERT_TRUE(r.all_of<s::CameraRig>(e));
    const s::CameraRig& back = r.get<s::CameraRig>(e);
    EXPECT_EQ(back.focus, rig.focus);
    EXPECT_FLOAT_EQ(back.yaw_deg, 90.0F);
    EXPECT_FLOAT_EQ(back.distance, 55.0F);
    EXPECT_FLOAT_EQ(back.yaw_step_deg, 45.0F);
    EXPECT_TRUE(back.state.valid);
    EXPECT_EQ(back.state.focus, rig.state.focus);
    ASSERT_TRUE(r.all_of<s::CameraRigInput>(e));
    EXPECT_EQ(r.get<s::CameraRigInput>(e).pan, "camera_pan");
    EXPECT_EQ(r.get<s::CameraRigInput>(e).zoom, "camera_zoom");
    EXPECT_FLOAT_EQ(r.get<s::CameraRigInput>(e).zoom_step, 1.3F);
}

// The scene's weather (one per scene, R13): rain a play session started and
// the wetness it left stop on Stop.
TEST(SnapshotHooks, WeatherRoundTrips) {
    s::Scene scene;
    entt::registry& r = scene.registry();
    const entt::entity e = scene.create_entity("weather");
    engine::weather::WeatherState weather;
    weather.wind_speed = 9.0F;
    weather.cloud_cover = 0.8F;
    weather.snow = 0.25F;
    weather.temperature_c = -3.0F;
    r.emplace<engine::weather::WeatherState>(e, weather);

    const s::SceneSnapshot snapshot = s::capture_scene(scene);
    auto& live = r.get<engine::weather::WeatherState>(e);
    live.precipitation = 1.0F;
    live.wetness = 0.9F;
    live.snow = 0.0F;
    s::restore_scene(scene, snapshot);

    ASSERT_TRUE(r.all_of<engine::weather::WeatherState>(e));
    const auto& back = r.get<engine::weather::WeatherState>(e);
    EXPECT_FLOAT_EQ(back.wind_speed, 9.0F);
    EXPECT_FLOAT_EQ(back.cloud_cover, 0.8F);
    EXPECT_FLOAT_EQ(back.precipitation, 0.0F);
    EXPECT_FLOAT_EQ(back.wetness, 0.0F);
    EXPECT_FLOAT_EQ(back.snow, 0.25F);
    EXPECT_FLOAT_EQ(back.temperature_c, -3.0F);
}

// The bindings no codec owns: the resolved MeshRenderer and SkinnedMesh.
TEST(SnapshotHooks, ResolvedMeshBindingsSurvivePlayStopAndDuplicate) {
    s::Scene scene;
    entt::registry& r = scene.registry();
    const entt::entity e = scene.create_entity("hero");
    r.emplace<s::MeshRenderer>(e);
    r.emplace<s::SkinnedMesh>(e).joint_matrices.resize(3, glm::mat4(2.0F));

    const s::SceneSnapshot snapshot = s::capture_scene(scene);
    r.remove<s::MeshRenderer, s::SkinnedMesh>(e);
    s::restore_scene(scene, snapshot);
    ASSERT_TRUE(r.all_of<s::MeshRenderer>(e));
    ASSERT_TRUE(r.all_of<s::SkinnedMesh>(e));
    EXPECT_EQ(r.get<s::SkinnedMesh>(e).joint_matrices.size(), 3U);

    const entt::entity copy = s::duplicate_entity(scene, e);
    ASSERT_TRUE((r.all_of<s::MeshRenderer, s::SkinnedMesh>(copy)));
    EXPECT_EQ(r.get<s::SkinnedMesh>(copy).joint_matrices.size(), 3U);
}

// The dynamic mesh's resolved runtime goes with it through Play/Stop, but a
// duplicate resolves its own (it must not share the source's collider body).
TEST(SnapshotHooks, DuplicateResolvesItsOwnDynamicMesh) {
    s::Scene scene;
    entt::registry& r = scene.registry();
    const entt::entity e = scene.create_entity("wall");
    r.emplace<s::DynamicMesh>(e);
    s::DynamicMeshRuntime runtime;
    runtime.resolved_version = 4;
    runtime.body = 12U;
    r.emplace<s::DynamicMeshRuntime>(e, runtime);

    const s::SceneSnapshot snapshot = s::capture_scene(scene);
    r.get<s::DynamicMeshRuntime>(e).body = 99U;
    s::restore_scene(scene, snapshot);
    ASSERT_TRUE(r.all_of<s::DynamicMeshRuntime>(e));
    EXPECT_EQ(r.get<s::DynamicMeshRuntime>(e).body, 12U);
    EXPECT_EQ(r.get<s::DynamicMeshRuntime>(e).resolved_version, 4U);

    const entt::entity copy = s::duplicate_entity(scene, e);
    ASSERT_TRUE((r.all_of<s::DynamicMesh, s::DynamicMeshRuntime>(copy)));
    EXPECT_EQ(r.get<s::DynamicMeshRuntime>(copy).body, s::DynamicMeshRuntime{}.body);
    EXPECT_EQ(r.get<s::DynamicMeshRuntime>(copy).resolved_version, 0U);
    EXPECT_EQ(r.get<s::DynamicMeshRuntime>(e).body, 12U); // the source keeps its body
}

// A game module's component (registered at boot, G17.1) is covered with no
// engine edit, resets included; a tag type the codec also owns goes with it.
struct Lantern {
    float         brightness = 1.0F;
    std::uint32_t light_handle = 0; // session state
};
struct LanternLit {};

TEST(SnapshotHooks, GameModuleComponentsAreCovered) {
    s::ComponentCodec codec{.name = "test_lantern_copy", .summary = "Test lantern"};
    codec.encode = [](const entt::registry& r, entt::entity e, const s::EncodeOptions&) {
        return json{{"brightness", r.get<Lantern>(e).brightness}};
    };
    codec.apply = [](entt::registry& r, entt::entity e, const json&,
                     bool) -> std::expected<void, engine::core::Error> {
        (void)r.get_or_emplace<Lantern>(e);
        return {};
    };
    s::ComponentCodec typed = s::typed_codec<Lantern>(
        std::move(codec), {.snapshot = [](Lantern& l) { l.light_handle = 0; },
                           .duplicate = [](Lantern& l) { l.light_handle = 0; }});
    s::add_copy_hooks<LanternLit>(typed);
    auto& registry = s::component_registry();
    ASSERT_TRUE(registry.add(std::move(typed)));
    struct Unregister {
        ~Unregister() { (void)s::component_registry().remove("test_lantern_copy"); }
    } unregister;

    s::Scene scene;
    entt::registry& r = scene.registry();
    const entt::entity e = scene.create_entity("lantern");
    r.emplace<Lantern>(e, Lantern{.brightness = 3.5F, .light_handle = 7U});
    r.emplace<LanternLit>(e);

    const s::SceneSnapshot snapshot = s::capture_scene(scene);
    r.remove<Lantern, LanternLit>(e);
    s::restore_scene(scene, snapshot);
    ASSERT_TRUE(r.all_of<Lantern>(e));
    EXPECT_FLOAT_EQ(r.get<Lantern>(e).brightness, 3.5F);
    EXPECT_EQ(r.get<Lantern>(e).light_handle, 0U) << "the snapshot reset runs on the copy";
    EXPECT_TRUE(r.all_of<LanternLit>(e));

    r.get<Lantern>(e).light_handle = 9U;
    const entt::entity copy = s::duplicate_entity(scene, e);
    ASSERT_TRUE((r.all_of<Lantern, LanternLit>(copy)));
    EXPECT_FLOAT_EQ(r.get<Lantern>(copy).brightness, 3.5F);
    EXPECT_EQ(r.get<Lantern>(copy).light_handle, 0U);
    EXPECT_EQ(r.get<Lantern>(e).light_handle, 9U) << "the source is untouched";
}

} // namespace
