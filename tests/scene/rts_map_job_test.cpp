// RTS map bake jobs (ROADMAP G21.0b, #611): a bake spread over frames that
// matches the synchronous one, lands on the same frame every run, restarts a
// gather the scene moved under, cancels, and checks staleness without
// blocking.

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/core/async_lockstep.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/rts_map_api.hpp"
#include "engine/scene/rts_map_job.hpp"
#include "engine/sim/rts_map.hpp"
#include "engine/terrain/heightmap.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_dir.hpp"

namespace {

using namespace engine;
using nlohmann::json;

std::vector<std::byte> read_bytes(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<char> chars((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<std::byte> bytes(chars.size());
    for (std::size_t i = 0; i < chars.size(); ++i) bytes[i] = static_cast<std::byte>(chars[i]);
    return bytes;
}

class RtsMapJobTest : public ::testing::Test {
protected:
    quat::test::TempDir dir{"rts-map-job"};
    entt::registry registry;
    terrain::Heightmap heightmap;
    scene::RtsMapTerrainProvider provider;

    void SetUp() override {
        heightmap.resolution = 129;
        heightmap.tile_size_m = 128.0F;
        heightmap.heights.assign(129U * 129U, 2.0F);
        provider = [this] {
            scene::RtsMapTerrain t;
            t.tiles.push_back({&heightmap, glm::vec3(64.0F, 0.0F, 64.0F)});
            return t;
        };
        scene::rts_map_jobs(registry).set_fixed_rows(16);
        core::set_async_lockstep(true); // the bake lands on a fixed poll, as in a capture
    }
    void TearDown() override { core::set_async_lockstep(false); }

    void add_wall(float x) {
        const entt::entity e = registry.create();
        scene::Transform t;
        t.local = t.world = glm::translate(glm::mat4(1.0F), glm::vec3(x, 3.0F, 30.0F));
        registry.emplace<scene::Transform>(e, t);
        scene::Collider c;
        c.half_extents = glm::vec3(2.0F, 1.0F, 2.0F);
        registry.emplace<scene::Collider>(e, c);
    }
    // Steps until the job is finished; returns the number of frames it took.
    int run(std::uint32_t id, int limit = 2000) {
        scene::RtsMapJob* job = scene::rts_map_jobs(registry).find(id);
        int frames = 0;
        while (job != nullptr && !scene::rts_map_job_finished(job->state()) && frames < limit) {
            scene::step_rts_map_jobs(registry);
            ++frames;
        }
        return frames;
    }
    std::uint32_t start(scene::RtsMapJobKind kind, const std::string& path, bool navmesh = false) {
        auto id = scene::start_rts_map_job(registry, kind, path, dir.path(), scene::RtsMapBakeSettings{}, navmesh, provider);
        EXPECT_TRUE(id.has_value()) << (id ? "" : id.error().message);
        return id ? *id : 0;
    }
    json sync_bake(const std::string& path) {
        auto r = scene::rts_map_bake(registry, {{"path", path}}, dir.path(), provider);
        EXPECT_TRUE(r.has_value()) << (r ? "" : r.error().message);
        return r ? *r : json{};
    }
};

TEST_F(RtsMapJobTest, AnAsyncBakeWritesTheBytesTheSynchronousBakeWrites) {
    add_wall(40.0F);
    sync_bake("sync.rtsmap");
    const std::uint32_t id = start(scene::RtsMapJobKind::bake, "async.rtsmap");
    ASSERT_GT(run(id), 1) << "the gather takes several frames at 16 rows each";
    const scene::RtsMapJob* job = scene::rts_map_jobs(registry).find(id);
    ASSERT_EQ(job->state(), scene::RtsMapJobState::done) << job->report().dump();
    EXPECT_EQ(read_bytes(dir.path() / "async.rtsmap"), read_bytes(dir.path() / "sync.rtsmap"));
    EXPECT_EQ(job->result()["hash"], sync_bake("again.rtsmap")["hash"]);
    EXPECT_DOUBLE_EQ(job->report()["progress"].get<double>(), 1.0);
}

TEST_F(RtsMapJobTest, TheBakeLandsOnTheSameFrameEveryRun) {
    add_wall(40.0F);
    int first = 0;
    for (int run_index = 0; run_index < 3; ++run_index) {
        const std::uint32_t id = start(scene::RtsMapJobKind::bake, "frame.rtsmap");
        const int frames = run(id);
        if (run_index == 0) first = frames;
        EXPECT_EQ(frames, first) << "run " << run_index;
    }
    EXPECT_GT(first, 8);
}

TEST_F(RtsMapJobTest, AGatherTheSceneMovedUnderStartsOver) {
    const std::uint32_t id = start(scene::RtsMapJobKind::bake, "torn.rtsmap");
    scene::RtsMapJob* job = scene::rts_map_jobs(registry).find(id);
    scene::step_rts_map_jobs(registry);
    scene::step_rts_map_jobs(registry);
    ASSERT_EQ(job->state(), scene::RtsMapJobState::gathering);
    add_wall(20.0F); // mid-gather
    run(id);
    ASSERT_EQ(job->state(), scene::RtsMapJobState::done) << job->report().dump();
    EXPECT_GE(job->report()["restarts"].get<int>(), 1);
    // The map is the bake of the scene as it ended up, never a mix.
    const auto written = sim::parse_rts_map(read_bytes(dir.path() / "torn.rtsmap"));
    ASSERT_TRUE(written.has_value());
    EXPECT_EQ(job->result()["hash"], sync_bake("final.rtsmap")["hash"]);
    EXPECT_FALSE(written->passable(0, 20 - 0, 30)) << "the wall added mid-gather is in the map";
}

TEST_F(RtsMapJobTest, ASceneThatNeverStopsChangingFailsTheJob) {
    const std::uint32_t id = start(scene::RtsMapJobKind::bake, "never.rtsmap");
    scene::RtsMapJob* job = scene::rts_map_jobs(registry).find(id);
    for (int i = 0; i < 50 && !scene::rts_map_job_finished(job->state()); ++i) {
        add_wall(10.0F + static_cast<float>(i));
        scene::step_rts_map_jobs(registry);
    }
    ASSERT_EQ(job->state(), scene::RtsMapJobState::failed);
    EXPECT_NE(job->error().find("kept changing"), std::string::npos) << job->error();
    EXPECT_FALSE(std::filesystem::exists(dir.path() / "never.rtsmap"));
}

TEST_F(RtsMapJobTest, CancellingWhileGatheringStopsAtOnce) {
    const std::uint32_t id = start(scene::RtsMapJobKind::bake, "cancel.rtsmap");
    scene::RtsMapJob* job = scene::rts_map_jobs(registry).find(id);
    scene::step_rts_map_jobs(registry);
    job->cancel();
    EXPECT_EQ(job->state(), scene::RtsMapJobState::cancelled);
    scene::step_rts_map_jobs(registry);
    EXPECT_FALSE(std::filesystem::exists(dir.path() / "cancel.rtsmap"));
    EXPECT_EQ(job->report()["state"], "cancelled");
}

TEST_F(RtsMapJobTest, CancellingWhileTheWorkerBakesStopsIt) {
    // Big enough that the bake is still running when the cancel lands.
    scene::RtsMapBakeSettings big;
    big.origin = glm::vec2(0.0F);
    big.width = big.height = 1024;
    scene::rts_map_jobs(registry).set_fixed_rows(1024);
    heightmap.resolution = 2;
    heightmap.tile_size_m = 1.0F; // far smaller than the map: off-terrain cells block, which is fine here
    heightmap.heights.assign(4U, 0.0F);
    auto id = scene::start_rts_map_job(registry, scene::RtsMapJobKind::bake, "big.rtsmap", dir.path(), big, false, provider);
    ASSERT_TRUE(id.has_value());
    scene::RtsMapJob* job = scene::rts_map_jobs(registry).find(*id);
    int guard = 0;
    while (job->state() == scene::RtsMapJobState::gathering && guard++ < 100) scene::step_rts_map_jobs(registry);
    ASSERT_EQ(job->state(), scene::RtsMapJobState::baking) << job->report().dump();
    job->cancel();
    EXPECT_TRUE(job->cancel_requested());
    run(*id, 100);
    EXPECT_EQ(job->state(), scene::RtsMapJobState::cancelled) << job->report().dump();
    EXPECT_FALSE(std::filesystem::exists(dir.path() / "big.rtsmap"));
}

TEST_F(RtsMapJobTest, ACheckJobFindsStaleMapsWithoutBlocking) {
    sync_bake("check.rtsmap");
    {
        const std::uint32_t id = start(scene::RtsMapJobKind::check, "check.rtsmap");
        run(id);
        const scene::RtsMapJob* job = scene::rts_map_jobs(registry).find(id);
        ASSERT_EQ(job->state(), scene::RtsMapJobState::done) << job->report().dump();
        EXPECT_EQ(job->result()["stale"], false);
    }
    add_wall(50.0F);
    const std::uint32_t id = start(scene::RtsMapJobKind::check, "check.rtsmap");
    run(id);
    const scene::RtsMapJob* job = scene::rts_map_jobs(registry).find(id);
    ASSERT_EQ(job->state(), scene::RtsMapJobState::done);
    EXPECT_EQ(job->result()["stale"], true);
    EXPECT_NE(job->result()["stale_reason"].get<std::string>().find("rts.map.bake"), std::string::npos);
    // The editor's panel reads the last result.
    EXPECT_TRUE(scene::rts_map_jobs(registry).last.known);
    EXPECT_TRUE(scene::rts_map_jobs(registry).last.stale);
}

TEST_F(RtsMapJobTest, ACheckOfAnUnchangedSceneReusesTheGather) {
    sync_bake("cache.rtsmap");
    // The sync bake remembered its gather; a status under the same stamp
    // answers from it. Change the terrain's heights without a revision bump
    // and the sampled-height stamp still sees it.
    EXPECT_EQ(scene::rts_map_status(registry, {{"path", "cache.rtsmap"}}, dir.path(), provider).value()["stale"], false);
    for (float& h : heightmap.heights) h += 1.0F; // a regenerated tile of the same size
    EXPECT_EQ(scene::rts_map_status(registry, {{"path", "cache.rtsmap"}}, dir.path(), provider).value()["stale"], true);
}

TEST_F(RtsMapJobTest, ThePanelFollowsTheEditorsJob) {
    const std::string path = "maps/panel.rtsmap";
    auto view = scene::rts_map_panel_view(registry, "");
    EXPECT_FALSE(view.has_path);
    EXPECT_FALSE(view.can_start);
    view = scene::rts_map_panel_view(registry, "maps/panel.json");
    EXPECT_FALSE(view.has_path);
    view = scene::rts_map_panel_view(registry, path);
    EXPECT_TRUE(view.can_start);
    EXPECT_EQ(view.badge, scene::RtsMapBadge::unknown);

    // The button only asks; the application (here: the test) starts the job.
    scene::rts_map_panel_request(registry, scene::RtsMapJobKind::bake, path, false);
    view = scene::rts_map_panel_view(registry, path);
    EXPECT_TRUE(view.running);
    EXPECT_FALSE(view.can_start);
    auto& jobs = scene::rts_map_jobs(registry);
    ASSERT_TRUE(jobs.editor_request.has_value());
    jobs.editor_job = start(jobs.editor_request->kind, jobs.editor_request->path);
    jobs.editor_request.reset();
    scene::step_rts_map_jobs(registry);
    view = scene::rts_map_panel_view(registry, path);
    EXPECT_TRUE(view.running);
    EXPECT_TRUE(view.can_cancel);
    EXPECT_NE(view.status.find("gathering"), std::string::npos) << view.status;
    EXPECT_GT(view.progress, 0.0F);
    run(jobs.editor_job);
    view = scene::rts_map_panel_view(registry, path);
    EXPECT_FALSE(view.running);
    EXPECT_TRUE(view.can_start);
    EXPECT_EQ(view.badge, scene::RtsMapBadge::up_to_date);

    // A change makes a check say stale; the badge follows.
    add_wall(50.0F);
    jobs.editor_job = start(scene::RtsMapJobKind::check, path);
    run(jobs.editor_job);
    view = scene::rts_map_panel_view(registry, path);
    EXPECT_EQ(view.badge, scene::RtsMapBadge::stale);
    EXPECT_FALSE(view.message.empty());
    EXPECT_EQ(scene::rts_map_panel_view(registry, "maps/other.rtsmap").badge, scene::RtsMapBadge::unknown);

    // Cancel while running.
    jobs.editor_job = start(scene::RtsMapJobKind::bake, path);
    scene::step_rts_map_jobs(registry);
    scene::rts_map_panel_cancel(registry);
    EXPECT_FALSE(scene::rts_map_panel_view(registry, path).running);
}

TEST_F(RtsMapJobTest, DestroyingTheRegistryMidBakeStopsTheWorkerPromptly) {
    // A scene unload or shutdown while a worker bakes: ~RtsMapJob cancels it
    // and waits for its next check; nothing is written.
    auto owned = std::make_unique<entt::registry>();
    scene::rts_map_jobs(*owned).set_fixed_rows(1024);
    heightmap.resolution = 2;
    heightmap.tile_size_m = 1.0F;
    heightmap.heights.assign(4U, 0.0F);
    scene::RtsMapBakeSettings big;
    big.origin = glm::vec2(0.0F);
    big.width = big.height = 1024;
    auto id = scene::start_rts_map_job(*owned, scene::RtsMapJobKind::bake, "gone.rtsmap", dir.path(), big, false, provider);
    ASSERT_TRUE(id.has_value());
    scene::RtsMapJob* job = scene::rts_map_jobs(*owned).find(*id);
    for (int guard = 0; job->state() == scene::RtsMapJobState::gathering && guard < 100; ++guard) {
        scene::step_rts_map_jobs(*owned);
    }
    ASSERT_EQ(job->state(), scene::RtsMapJobState::baking);
    const auto before = std::chrono::steady_clock::now();
    owned.reset();
    EXPECT_LT(std::chrono::steady_clock::now() - before, std::chrono::seconds(15));
    EXPECT_FALSE(std::filesystem::exists(dir.path() / "gone.rtsmap"));

    // And a check still loading its file.
    ASSERT_TRUE(scene::rts_map_bake(registry, {{"path", "loading.rtsmap"}, {"origin", {0, 0}}, {"size", {32, 32}}},
                                    dir.path(), provider).has_value());
    auto second = std::make_unique<entt::registry>();
    ASSERT_TRUE(scene::start_rts_map_job(*second, scene::RtsMapJobKind::check, "loading.rtsmap", dir.path(),
                                         scene::RtsMapBakeSettings{}, false, provider).has_value());
    second.reset();
}

TEST_F(RtsMapJobTest, AJobSurvivesThePlayStopRestoreOfItsScene) {
    // Stop restores the edit scene with restore_scene: it clears the same
    // registry object and refills it, and the registry context (the job
    // table) stays. A gather running across that sees the scene change,
    // restarts, and finishes with the restored scene.
    add_wall(40.0F);
    const std::uint32_t id = start(scene::RtsMapJobKind::bake, "restored.rtsmap");
    scene::RtsMapJob* job = scene::rts_map_jobs(registry).find(id);
    scene::step_rts_map_jobs(registry);
    scene::step_rts_map_jobs(registry);
    ASSERT_EQ(job->state(), scene::RtsMapJobState::gathering);
    registry.clear(); // Play's scene is dropped...
    add_wall(70.0F);  // ...and the edit scene comes back
    run(id);
    ASSERT_EQ(job->state(), scene::RtsMapJobState::done) << job->report().dump();
    EXPECT_GE(job->report()["restarts"].get<int>(), 1);
    const auto map = sim::parse_rts_map(read_bytes(dir.path() / "restored.rtsmap"));
    ASSERT_TRUE(map.has_value());
    EXPECT_FALSE(map->passable(0, 70, 30)) << "the restored scene's wall is in the map";
    EXPECT_TRUE(map->passable(0, 40, 30)) << "the dropped scene's wall is not";
}

TEST_F(RtsMapJobTest, OnlyOneBakeMayWriteAPathAtATime) {
    const std::uint32_t first = start(scene::RtsMapJobKind::bake, "same.rtsmap");
    auto second = scene::start_rts_map_job(registry, scene::RtsMapJobKind::bake, "same.rtsmap", dir.path(),
                                           scene::RtsMapBakeSettings{}, false, provider);
    ASSERT_FALSE(second.has_value());
    EXPECT_NE(second.error().message.find("already baking"), std::string::npos) << second.error().message;
    EXPECT_NE(second.error().message.find(std::to_string(first)), std::string::npos);
    // A check may read beside it, and another path is free.
    sync_bake("other.rtsmap");
    EXPECT_TRUE(scene::start_rts_map_job(registry, scene::RtsMapJobKind::check, "other.rtsmap", dir.path(),
                                         scene::RtsMapBakeSettings{}, false, provider).has_value());
    EXPECT_TRUE(scene::start_rts_map_job(registry, scene::RtsMapJobKind::bake, "elsewhere.rtsmap", dir.path(),
                                         scene::RtsMapBakeSettings{}, false, provider).has_value());
    // Once the first has finished the path is free again.
    run(first);
    EXPECT_TRUE(scene::start_rts_map_job(registry, scene::RtsMapJobKind::bake, "same.rtsmap", dir.path(),
                                         scene::RtsMapBakeSettings{}, false, provider).has_value());
}

TEST_F(RtsMapJobTest, ACheckOnAKnownStampSkipsTheGather) {
    sync_bake("known.rtsmap"); // remembers (settings, stamp, hash)
    const std::uint32_t id = start(scene::RtsMapJobKind::check, "known.rtsmap");
    // Loading takes two polls in lockstep; the very next step finds the stamp in the cache. A real
    // gather of this 128-row map at 16 rows per step would need eight more steps.
    int steps = 0;
    const scene::RtsMapJob* job = scene::rts_map_jobs(registry).find(id);
    while (!scene::rts_map_job_finished(job->state()) && steps < 3) {
        scene::step_rts_map_jobs(registry);
        ++steps;
    }
    ASSERT_EQ(job->state(), scene::RtsMapJobState::done) << job->report().dump();
    EXPECT_EQ(job->result()["stale"], false);
}

TEST_F(RtsMapJobTest, CancellingWhileGatheringUpdatesTheEditorsLastResult) {
    auto& jobs = scene::rts_map_jobs(registry);
    jobs.editor_job = start(scene::RtsMapJobKind::bake, "last.rtsmap");
    scene::step_rts_map_jobs(registry);
    scene::rts_map_panel_cancel(registry); // gathering: cancelled at once
    scene::step_rts_map_jobs(registry);    // the table notes the finish
    EXPECT_EQ(jobs.last.state, scene::RtsMapJobState::cancelled);
    EXPECT_EQ(jobs.last.path, "last.rtsmap");
    EXPECT_EQ(scene::rts_map_panel_view(registry, "last.rtsmap").badge, scene::RtsMapBadge::unknown);
}

TEST_F(RtsMapJobTest, TheJobMethodsReportAndCancel) {
    const json started = scene::rts_map_bake(registry, {{"path", "m.rtsmap"}, {"async", true}}, dir.path(), provider).value();
    const std::uint32_t id = started["job"].get<std::uint32_t>();
    EXPECT_EQ(started["kind"], "bake");
    EXPECT_TRUE(scene::rts_map_job(registry, {{"id", id}}).has_value());
    EXPECT_EQ(scene::rts_map_job(registry, {{"id", id}, {"cancel", true}}).value()["state"], "cancelled");
    EXPECT_EQ(scene::rts_map_job(registry, json::object()).value()["jobs"].size(), 1U);
    EXPECT_FALSE(scene::rts_map_job(registry, {{"id", 999}}).has_value());
    EXPECT_FALSE(scene::rts_map_job(registry, {{"cancel", true}}).has_value());
    EXPECT_FALSE(scene::rts_map_job(registry, {{"id", id}, {"bogus", 1}}).has_value());
    const json status = scene::rts_map_status(registry, {{"path", "m.rtsmap"}, {"async", true}}, dir.path(), provider).value();
    EXPECT_EQ(status["kind"], "check");
}

} // namespace
