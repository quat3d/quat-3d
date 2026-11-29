// Terrain height-field bodies: add_terrain_body places Jolt's height field
// exactly under the rendered tile, so a sphere dropped through the ECS
// physics system rests on the sampled surface height.

#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/physics/physics_world.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "engine/terrain/generator.hpp"
#include "support/expect_ok.hpp"

namespace {

namespace s = engine::scene;
namespace t = engine::terrain;
using engine::physics::PhysicsWorld;

[[nodiscard]] t::TerrainParams small_tile() {
    t::TerrainParams tp;
    tp.resolution = 65;
    tp.tile_size_m = 64.0F;
    tp.height_m = 8.0F;
    tp.octaves = 4;
    tp.erosion_droplets = 0;
    return tp;
}

class TerrainPhysics : public ::testing::Test {
protected:
    void SetUp() override {
        auto w = PhysicsWorld::create();
        ASSERT_OK(w);
        world.emplace(std::move(*w));

        // The terrain entity's translation is the tile centre; its y offsets
        // the surface.
        terrain = registry.create();
        registry.emplace<s::Terrain>(terrain, s::Terrain{params});
        auto& tf = registry.emplace<s::Transform>(terrain);
        tf.local = glm::translate(glm::mat4(1.0F), glm::vec3(10.0F, 2.0F, -5.0F));
        tf.world = tf.local;
    }

    const t::TerrainParams      params = small_tile();
    const t::Heightmap          map = t::generate(params);
    std::optional<PhysicsWorld> world;
    entt::registry              registry;
    entt::entity                terrain = entt::null;
};

TEST_F(TerrainPhysics, AddsABodyForTheTerrainEntity) {
    EXPECT_NE(s::add_terrain_body(registry, *world, map), PhysicsWorld::invalid_body)
        << "body creation failed";
}

TEST_F(TerrainPhysics, NoTerrainEntityAddsNoBody) {
    registry.destroy(terrain);
    EXPECT_EQ(s::add_terrain_body(registry, *world, map), PhysicsWorld::invalid_body);
}

TEST_F(TerrainPhysics, DroppedSphereRestsOnTheSurface) {
    ASSERT_NE(s::add_terrain_body(registry, *world, map), PhysicsWorld::invalid_body);

    // Drop a sphere onto the tile centre through the ECS physics system.
    constexpr float radius = 0.5F;
    const entt::entity sphere = registry.create();
    auto& st = registry.emplace<s::Transform>(sphere);
    st.local = glm::translate(glm::mat4(1.0F), glm::vec3(10.0F, 40.0F, -5.0F));
    st.world = st.local;
    s::Collider col;
    col.shape = s::ColliderShape::sphere;
    col.half_extents = glm::vec3(radius);
    registry.emplace<s::Collider>(sphere, col);
    s::RigidBody rb;
    rb.motion = s::BodyMotion::dynamic;
    registry.emplace<s::RigidBody>(sphere, rb);

    for (int i = 0; i < 300; ++i) s::physics_system(registry, *world, 1.0F / 60.0F);

    // The drop at (10, -5) lands at the heightmap centre; entity y (2)
    // offsets the surface.
    const float surface = 2.0F + map.sample(map.tile_size_m * 0.5F, map.tile_size_m * 0.5F);
    const float y = registry.get<s::Transform>(sphere).world[3].y;
    EXPECT_LE(y, 39.0F) << "sphere did not fall";
    EXPECT_NEAR(y, surface + radius, 1.0F) << "sphere not resting on the terrain surface";
}

} // namespace

namespace {

// G19.1: a terrain edit rewrites the height field in place; rays see the new
// ground and the untouched texels keep theirs.
TEST(TerrainPhysicsEdits, RegionUpdateMovesTheGroundInPlace) {
    auto w = PhysicsWorld::create();
    ASSERT_OK(w);
    PhysicsWorld world = std::move(*w);
    t::Heightmap map = t::generate(small_tile());
    ASSERT_TRUE(map.valid());
    const glm::vec3 origin(-32.0F, 0.0F, -32.0F); // tile centred on the world origin
    const std::uint32_t body = s::add_height_field_body(world, map, origin);
    ASSERT_NE(body, PhysicsWorld::invalid_body);
    const std::uint32_t shapes = world.shape_count();

    const auto ground_at = [&](float x, float z) -> std::optional<float> {
        const auto hit = world.cast_ray(glm::vec3(x, 500.0F, z), glm::vec3(0, -1, 0), 1000.0F);
        if (!hit) return std::nullopt;
        return hit->point.y;
    };
    const float far_before = ground_at(25.0F, 25.0F).value_or(-1e9F);

    // Flatten a plinth at 20 m around the tile centre (texel = 1 m).
    t::TerrainStamp plinth;
    plinth.shape = t::StampShape::polygon;
    plinth.points = {{-6, -6}, {6, -6}, {6, 6}, {-6, 6}};
    plinth.falloff = 3.0F;
    plinth.op = t::StampOp::flatten;
    plinth.height = 20.0F;
    const t::TileFrame frame{{0, 0}, map.resolution, map.tile_size_m};
    const t::TexelRect done = t::apply_edits(map, frame, std::vector<t::TerrainStamp>{plinth});
    ASSERT_FALSE(done.empty());
    ASSERT_TRUE(s::update_height_field_body(world, body, map, done));
    EXPECT_EQ(world.shape_count(), shapes); // in place, no new shape

    const std::optional<float> centre = ground_at(0.5F, 0.5F);
    ASSERT_TRUE(centre);
    EXPECT_NEAR(*centre, 20.0F, 0.05F);
    EXPECT_NEAR(ground_at(25.0F, 25.0F).value_or(1e9F), far_before, 1e-3F);

    // Beyond the reserved headroom: refused, nothing changed.
    t::TerrainStamp tower = plinth;
    tower.height = map.max_height + s::height_field_edit_headroom_m + 50.0F;
    const t::TexelRect again = t::apply_edits(map, frame, std::vector<t::TerrainStamp>{tower});
    EXPECT_FALSE(s::update_height_field_body(world, body, map, again));
    EXPECT_NEAR(ground_at(0.5F, 0.5F).value_or(-1e9F), 20.0F, 0.05F);
}

} // namespace

namespace {

// Review of #135: a body asleep on the terrain wakes when an edit moves the
// ground under it and settles on the new surface, neither tunnelling nor
// being launched; also when it rests on the seam between two tiles' fields.
[[nodiscard]] t::Heightmap flat_map(std::uint32_t res, float size, float h) {
    t::Heightmap m;
    m.resolution = res;
    m.tile_size_m = size;
    m.heights.assign(static_cast<std::size_t>(res) * res, h);
    m.min_height = h;
    m.max_height = h;
    return m;
}

// Steps until the body sleeps (or `max_s` of simulated time); true if asleep.
bool settle(PhysicsWorld& world, std::uint32_t body, float max_s = 10.0F) {
    for (float t = 0.0F; t < max_s; t += PhysicsWorld::max_update_dt) {
        world.update(PhysicsWorld::max_update_dt);
        const auto st = world.body_state(body);
        if (st && !st->awake) return true;
    }
    return false;
}

std::uint32_t drop_box(PhysicsWorld& world, glm::vec3 at) {
    PhysicsWorld::BodyParams p;
    p.shape = world.create_box(glm::vec3(0.5F));
    p.position = at;
    p.motion = engine::physics::Motion::dynamic;
    p.layer = engine::physics::Layer::dynamic;
    p.friction = 0.8F;
    return world.add_body(p);
}

TEST(TerrainPhysicsEdits, RestingBodyWakesAndSettlesOnTheEditedGround) {
    auto w = PhysicsWorld::create();
    ASSERT_OK(w);
    PhysicsWorld world = std::move(*w);
    t::Heightmap map = flat_map(65, 64.0F, 10.0F);
    const t::TileFrame frame{{0, 0}, map.resolution, map.tile_size_m};
    const std::uint32_t ground = s::add_height_field_body(world, map, glm::vec3(-32, 0, -32));
    ASSERT_NE(ground, PhysicsWorld::invalid_body);
    const std::uint32_t box = drop_box(world, glm::vec3(0.3F, 11.0F, 0.3F));
    ASSERT_TRUE(settle(world, box)) << "box never slept";
    const float rest_y = world.body_state(box)->position.y;
    EXPECT_NEAR(rest_y, 10.5F, 0.05F);

    // Lower the ground 0.5 m under it: the sleeping box must wake and drop.
    t::TerrainStamp dig;
    dig.points = {{0.0F, 0.0F}};
    dig.radius = 6.0F;
    dig.falloff = 3.0F;
    dig.op = t::StampOp::lower;
    dig.amount = 0.5F;
    t::TexelRect rect = t::apply_edits(map, frame, std::vector<t::TerrainStamp>{dig});
    ASSERT_TRUE(s::update_height_field_body(world, ground, map, rect));
    EXPECT_TRUE(world.body_state(box)->awake) << "edit did not wake the resting body";
    ASSERT_TRUE(settle(world, box));
    EXPECT_NEAR(world.body_state(box)->position.y, rest_y - 0.5F, 0.05F);

    // Raise it 4 cm back under the box: it ends on top, not launched.
    t::TerrainStamp bump = dig;
    bump.op = t::StampOp::raise;
    bump.amount = 0.04F;
    rect = t::apply_edits(map, frame, std::vector<t::TerrainStamp>{dig, bump});
    ASSERT_TRUE(s::update_height_field_body(world, ground, map, rect));
    float max_up = 0.0F;
    for (int i = 0; i < 240; ++i) {
        world.update(1.0F / 120.0F);
        max_up = std::max(max_up, world.body_state(box)->linear_velocity.y);
    }
    EXPECT_LT(max_up, 1.0F) << "the box was launched";
    EXPECT_NEAR(world.body_state(box)->position.y, rest_y - 0.46F, 0.05F);
}

TEST(TerrainPhysicsEdits, BodyOnATileSeamSettlesOnBothEditedFields) {
    auto w = PhysicsWorld::create();
    ASSERT_OK(w);
    PhysicsWorld world = std::move(*w);
    // Tiles (0,0) and (1,0) of 64 m: their shared edge is x = 32.
    t::Heightmap left = flat_map(65, 64.0F, 5.0F);
    t::Heightmap right = flat_map(65, 64.0F, 5.0F);
    const t::TileFrame lf{{0, 0}, 65, 64.0F};
    const t::TileFrame rf{{1, 0}, 65, 64.0F};
    const std::uint32_t lb = s::add_height_field_body(world, left, glm::vec3(-32, 0, -32));
    const std::uint32_t rb = s::add_height_field_body(world, right, glm::vec3(32, 0, -32));
    ASSERT_NE(lb, PhysicsWorld::invalid_body);
    ASSERT_NE(rb, PhysicsWorld::invalid_body);
    const std::uint32_t box = drop_box(world, glm::vec3(32.0F, 6.0F, 0.2F));
    ASSERT_TRUE(settle(world, box));
    const float rest_y = world.body_state(box)->position.y;

    t::TerrainStamp level;
    level.points = {{32.0F, 0.0F}};
    level.radius = 5.0F;
    level.falloff = 4.0F;
    level.op = t::StampOp::flatten;
    level.height = 4.4F;
    const std::vector<t::TerrainStamp> stamps{level};
    ASSERT_TRUE(s::update_height_field_body(world, lb, left, t::apply_edits(left, lf, stamps)));
    ASSERT_TRUE(s::update_height_field_body(world, rb, right, t::apply_edits(right, rf, stamps)));
    EXPECT_TRUE(world.body_state(box)->awake);
    ASSERT_TRUE(settle(world, box));
    EXPECT_NEAR(world.body_state(box)->position.y, rest_y - 0.6F, 0.05F);
    EXPECT_NEAR(world.body_state(box)->position.x, 32.0F, 0.3F); // no slide off the seam
}

} // namespace
