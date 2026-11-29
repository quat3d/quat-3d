#include <algorithm>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "engine/scene/dynamic_mesh.hpp"
#include "engine/scene/dynamic_mesh_gpu.hpp"
#include "scene/dynamic_mesh_store_impl.hpp"
#include "support/expect_ok.hpp"

namespace s = engine::scene;
namespace geo = engine::geometry;

namespace {

geo::MeshData triangle(float z = 0.0F) {
    geo::MeshData m;
    m.vertices.resize(3);
    m.vertices[0].position = {0, 0, z};
    m.vertices[1].position = {1, 0, z};
    m.vertices[2].position = {0, 1, z};
    m.indices = {0, 1, 2};
    return m;
}

} // namespace

TEST(DynamicMeshStore, SubmitValidatesAndVersions) {
    s::DynamicMeshStore store;
    EXPECT_ERR(store.submit("", triangle()));
    EXPECT_ERR(store.submit("has space", triangle()));
    EXPECT_ERR(store.submit(std::string(129, 'a'), triangle()));
    geo::MeshData broken = triangle();
    broken.indices = {0, 1, 7};
    EXPECT_ERR(store.submit("a", std::move(broken)));
    EXPECT_FALSE(store.contains("a"));

    auto v1 = store.submit("wall/segment-1", triangle());
    ASSERT_OK(v1);
    EXPECT_EQ(*v1, 1U);
    auto v2 = store.submit("wall/segment-1", triangle(1.0F));
    ASSERT_OK(v2);
    EXPECT_EQ(*v2, 2U);
    const auto info = store.info("wall/segment-1");
    ASSERT_TRUE(info.has_value());
    EXPECT_EQ(info->version, 2U);
    EXPECT_EQ(info->resident_version, 0U); // nothing uploaded yet
    EXPECT_EQ(info->triangles, 1U);
    EXPECT_FLOAT_EQ(info->bounds.min.z, 1.0F);
    // Neither upload had started, so the newer version took the older one's
    // place (one queued version per id).
    EXPECT_EQ(store.stats().pending_uploads, 1U);
    EXPECT_EQ(store.impl().uploads.front().version, 2U);
    // An upload that has started is kept; the newest queues behind it.
    store.impl().uploads.front().staged = 16; // as if recording had begun
    ASSERT_OK(store.submit("wall/segment-1", triangle(2.0F)));
    ASSERT_OK(store.submit("wall/segment-1", triangle(3.0F)));
    ASSERT_EQ(store.stats().pending_uploads, 2U);
    EXPECT_EQ(store.impl().uploads[0].version, 2U);
    EXPECT_EQ(store.impl().uploads[1].version, 4U);
    // Each upload stages its own version's bytes, not the latest.
    EXPECT_FLOAT_EQ(store.impl().uploads[0].data->vertices[0].position.z, 1.0F);
    EXPECT_FLOAT_EQ(store.impl().uploads[1].data->vertices[0].position.z, 3.0F);
    EXPECT_EQ(store.list().size(), 1U);
}

TEST(DynamicMeshStore, RefusesMeshesOverTheSizeLimit) {
    s::DynamicMeshStore::Config config;
    config.max_mesh_bytes = 64;
    s::DynamicMeshStore store(config);
    auto r = store.submit("big", triangle());
    ASSERT_ERR(r);
    EXPECT_NE(r.error().message.find("byte limit"), std::string::npos);
}

TEST(DynamicMeshStore, UpdateVerticesChecksTheRange) {
    s::DynamicMeshStore store;
    ASSERT_OK(store.submit("t", triangle()));
    std::vector<engine::asset::Vertex> two(2);
    EXPECT_ERR(store.update_vertices("missing", 0, two));
    EXPECT_ERR(store.update_vertices("t", 2, two)); // [2, 4) outside 3 vertices
    two[0].position = {5, 5, 5};
    auto v = store.update_vertices("t", 1, two);
    ASSERT_OK(v);
    EXPECT_EQ(*v, 2U);
    EXPECT_EQ(store.mesh("t")->vertices[1].position, glm::vec3(5, 5, 5));
    // Nothing resident yet, so this is a full upload, not a region update.
    const auto& upload = store.impl().uploads.front();
    EXPECT_FALSE(upload.region);
}

TEST(DynamicMeshStore, RemoveAndClear) {
    s::DynamicMeshStore store;
    ASSERT_OK(store.submit("a", triangle()));
    ASSERT_OK(store.submit("b", triangle()));
    EXPECT_TRUE(store.remove("a"));
    EXPECT_FALSE(store.remove("a"));
    EXPECT_EQ(store.stats().pending_uploads, 1U);
    store.clear();
    EXPECT_EQ(store.stats().meshes, 0U);
    EXPECT_FALSE(s::dynamic_mesh_resident(store, "b").valid());
}

TEST(DynamicMeshStore, TotalBudgetCoversEveryMesh) {
    s::DynamicMeshStore::Config config;
    const std::size_t one = 3 * sizeof(engine::asset::Vertex) + 3 * sizeof(std::uint32_t);
    config.max_total_bytes = 2 * one;
    s::DynamicMeshStore store(config);
    ASSERT_OK(store.submit("a", triangle()));
    ASSERT_OK(store.submit("b", triangle()));
    EXPECT_EQ(store.stats().total_bytes, 2 * one);
    auto third = store.submit("c", triangle());
    ASSERT_ERR(third);
    EXPECT_NE(third.error().message.find("budget"), std::string::npos);
    ASSERT_OK(store.submit("a", triangle(1.0F))); // replacing a mesh fits
    EXPECT_TRUE(store.remove("b"));
    EXPECT_OK(store.submit("c", triangle()));
    EXPECT_EQ(store.stats().total_bytes, 2 * one);
}

// Play mode: what a session submits, changes or removes is undone at Stop.
TEST(DynamicMeshStore, SnapshotRestoresThePlayStartState) {
    s::DynamicMeshStore store;
    ASSERT_OK(store.submit("kept", triangle()));
    ASSERT_OK(store.submit("changed", triangle()));
    ASSERT_OK(store.submit("removed", triangle()));
    const s::DynamicMeshStore::Snapshot at_play = store.snapshot();
    const std::uint64_t kept_version = store.info("kept")->version;

    ASSERT_OK(store.submit("changed", triangle(4.0F)));
    EXPECT_TRUE(store.remove("removed"));
    ASSERT_OK(store.submit("added", triangle()));

    store.restore(at_play);
    EXPECT_FALSE(store.contains("added"));
    ASSERT_TRUE(store.contains("removed"));
    EXPECT_FLOAT_EQ(store.mesh("changed")->vertices[0].position.z, 0.0F);
    EXPECT_EQ(store.info("kept")->version, kept_version); // unchanged: not resubmitted
    const auto kept = std::find_if(at_play.meshes.begin(), at_play.meshes.end(),
                                   [](const auto& m) { return m.first == "kept"; });
    ASSERT_NE(kept, at_play.meshes.end());
    EXPECT_EQ(store.mesh("kept"), kept->second.get()); // shared, not copied
}
