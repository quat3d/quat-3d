// rts.map.bake / .job / .cancel / .status (ROADMAP G21.0b, docs/design/rts.md §12): the
// remote surface of the RTS map bake, on a bare scene with a heightmap
// provider standing in for the application's terrain.

#include <chrono>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "engine/core/async_lockstep.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/rts_map_bake.hpp"
#include "engine/sim/rts_map.hpp"
#include "engine/terrain/heightmap.hpp"
#include "remote/world_fixture.hpp"
#include "support/temp_dir.hpp"

namespace {

using quat::test::Json;
namespace code = engine::remote::rpc_code;
namespace s = engine::scene;

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

std::vector<std::byte> read_bytes(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<char> chars((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<std::byte> bytes(chars.size());
    for (std::size_t i = 0; i < chars.size(); ++i) bytes[i] = static_cast<std::byte>(chars[i]);
    return bytes;
}

class RtsMapCommands : public quat::test::WorldCommands {
protected:
    quat::test::TempDir dir{"rts-map-commands"};
    engine::terrain::Heightmap heightmap;
    std::shared_ptr<s::RtsMapJobs> jobs = std::make_shared<s::RtsMapJobs>();

    // Waits for a bake job (the frame loop's poll, here by hand) and returns
    // its job report.
    Json wait_for(const Json& started) {
        EXPECT_EQ(started["state"], "running") << started.dump();
        for (int i = 0; i < 6000; ++i) {
            jobs->poll();
            const Json job = ok("rts.map.job", {{"job", started["job"]}});
            if (job["state"] != "running") return job;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        ADD_FAILURE() << "the bake job did not finish";
        return Json();
    }
    // Bakes and waits: the finished bake's report, as rts.map.bake gave it
    // before it ran on a worker.
    Json bake(const Json& params) {
        const Json job = wait_for(ok("rts.map.bake", params));
        EXPECT_EQ(job["state"], "done") << job.dump();
        return job.value("result", Json::object());
    }

    void SetUp() override {
        services.rts_map_jobs = jobs;
        heightmap.resolution = 65;
        heightmap.tile_size_m = 64.0F;
        heightmap.heights.assign(65U * 65U, 3.0F);
        services.project_root = [this] { return dir.path(); };
        services.rts_map_terrain = [this] {
            s::RtsMapTerrain t;
            t.tiles.push_back({&heightmap, glm::vec3(32.0F, 0.0F, 32.0F)});
            return t;
        };
        register_commands();
    }
    void add_wall() {
        const entt::entity e = reg().create();
        s::Transform t;
        t.local = t.world = glm::translate(glm::mat4(1.0F), glm::vec3(20.0F, 4.0F, 20.0F)); // spans 3..5 m over the 3 m ground
        reg().emplace<s::Transform>(e, t);
        s::Collider c;
        c.half_extents = glm::vec3(2.0F, 1.0F, 2.0F);
        reg().emplace<s::Collider>(e, c);
    }
};

TEST_F(RtsMapCommands, BakeWritesAFileTheStatusReadsBack) {
    const Json baked = bake({{"path", "maps/skirmish.rtsmap"}});
    EXPECT_EQ(baked["width"], 64);
    EXPECT_EQ(baked["height"], 64);
    EXPECT_EQ(baked["sectors"], Json::array({2, 2}));
    EXPECT_GT(baked["portals"].get<int>(), 0);
    EXPECT_EQ(baked["navmesh"], false);
    const auto bytes = read_bytes(dir.path() / "maps" / "skirmish.rtsmap");
    ASSERT_EQ(bytes.size(), baked["bytes"].get<std::size_t>());
    const auto map = engine::sim::parse_rts_map(bytes);
    ASSERT_TRUE(map.has_value()) << map.error().message;
    EXPECT_EQ(map->height_cm[0], 300);

    const Json status = ok("rts.map.status", {{"path", "maps/skirmish.rtsmap"}});
    EXPECT_EQ(status["hash"], baked["hash"]);
    EXPECT_EQ(status["stale"], false);
}

TEST_F(RtsMapCommands, ASceneChangeMakesTheMapStale) {
    bake({{"path", "a.rtsmap"}});
    add_wall();
    const Json status = ok("rts.map.status", {{"path", "a.rtsmap"}});
    EXPECT_EQ(status["stale"], true);
    EXPECT_TRUE(contains(status["stale_reason"], "rts.map.bake")) << status.dump();
    bake({{"path", "a.rtsmap"}});
    EXPECT_EQ(ok("rts.map.status", {{"path", "a.rtsmap"}})["stale"], false);
}

TEST_F(RtsMapCommands, BakeParametersAreRespected) {
    const Json baked = bake({{"path", "b.rtsmap"}, {"origin", {8, 8}}, {"size", {40, 24}},
                                           {"radii_cm", {50, 100, 200, 400}}, {"max_slope_cm_per_m", 80}});
    EXPECT_EQ(baked["width"], 40);
    EXPECT_EQ(baked["height"], 24);
    EXPECT_EQ(baked["origin"], Json::array({8.0, 8.0}));
    const auto map = engine::sim::parse_rts_map(read_bytes(dir.path() / "b.rtsmap"));
    ASSERT_TRUE(map.has_value());
    EXPECT_EQ(map->class_radius_cm[3], 400);
    EXPECT_EQ(map->max_slope_cm_per_m, 80U);
    // The status rebuilds the same sources from the file alone.
    EXPECT_EQ(ok("rts.map.status", {{"path", "b.rtsmap"}})["stale"], false);
}

TEST_F(RtsMapCommands, ParametersAreValidatedAndNamed) {
    EXPECT_TRUE(contains(err("rts.map.bake", Json::object(), code::invalid_params), "path"));
    EXPECT_TRUE(contains(err("rts.map.bake", {{"path", "x.json"}}, code::invalid_params), ".rtsmap"));
    EXPECT_TRUE(contains(err("rts.map.bake", {{"path", "../x.rtsmap"}}, code::invalid_params), "rts.map.bake.path"));
    EXPECT_TRUE(contains(err("rts.map.bake", {{"path", "x.rtsmap"}, {"size", {0, 5}}}, code::invalid_params), "size"));
    EXPECT_TRUE(contains(err("rts.map.bake", {{"path", "x.rtsmap"}, {"size", {5000, 5}}}, code::invalid_params), "size"));
    EXPECT_TRUE(contains(err("rts.map.bake", {{"path", "x.rtsmap"}, {"radii_cm", {1, 2, 3}}}, code::invalid_params), "radii_cm"));
    EXPECT_TRUE(contains(err("rts.map.bake", {{"path", "x.rtsmap"}, {"navmesh", true}}, code::invalid_params), "navmesh"));
    err("rts.map.bake", {{"path", "x.rtsmap"}, {"bogus", 1}}, code::invalid_params);
    EXPECT_FALSE(std::filesystem::exists(dir.path() / "x.rtsmap"));
}

TEST_F(RtsMapCommands, NumbersMustBeWholeAndInRange) {
    const auto bad = [&](Json extra, const char* field) {
        Json p = {{"path", "n.rtsmap"}};
        p.update(extra);
        const std::string msg = err("rts.map.bake", p, code::invalid_params);
        EXPECT_TRUE(contains(msg, field)) << msg;
    };
    bad({{"size", {8.5, 8}}}, "size");
    bad({{"size", {8, 4097}}}, "size");
    bad({{"radii_cm", {50, 150, 300.5, 600}}}, "radii_cm");
    bad({{"radii_cm", {50, 150, 300, 70000}}}, "radii_cm");
    bad({{"radii_cm", {50, 150, -1, 600}}}, "radii_cm");
    bad({{"max_slope_cm_per_m", 0}}, "max_slope_cm_per_m");
    bad({{"max_slope_cm_per_m", 100001}}, "max_slope_cm_per_m");
    bad({{"unknown_field", 1}}, "unknown_field");
    err("rts.map.status", {{"path", "n.rtsmap"}, {"unknown_field", 1}}, code::invalid_params);
    EXPECT_FALSE(std::filesystem::exists(dir.path() / "n.rtsmap"));
}

TEST_F(RtsMapCommands, AMapBakedWithTheNavmeshIsStaleWithoutOne) {
    // Write a map whose flags say it agreed with a navmesh; no navmesh exists.
    bake({{"path", "nav.rtsmap"}});
    auto map = engine::sim::parse_rts_map(read_bytes(dir.path() / "nav.rtsmap"));
    ASSERT_TRUE(map.has_value());
    map->flags = engine::sim::k_rts_map_uses_navmesh;
    const auto bytes = engine::sim::write_rts_map(*map);
    {
        std::ofstream out(dir.path() / "nav.rtsmap", std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    const Json status = ok("rts.map.status", {{"path", "nav.rtsmap"}});
    EXPECT_EQ(status["stale"], true);
    EXPECT_TRUE(contains(status["stale_reason"], "navmesh")) << status.dump();
}

TEST_F(RtsMapCommands, OriginMustBeFiniteAndInRange) {
    for (const double bad : {1.0e30, -1.0e30, 16385.0}) {
        EXPECT_TRUE(contains(err("rts.map.bake", {{"path", "o.rtsmap"}, {"origin", {bad, 0}}, {"size", {8, 8}}},
                                 code::invalid_params), "origin")) << bad;
    }
    // JSON has no NaN or infinity: they arrive as null (or fail to parse).
    err("rts.map.bake", {{"path", "o.rtsmap"}, {"origin", {std::numeric_limits<double>::quiet_NaN(), 0}}, {"size", {8, 8}}},
        code::invalid_params);
    EXPECT_FALSE(std::filesystem::exists(dir.path() / "o.rtsmap"));
}

// A link inside the project that points outside it must not be followed
// (core::read_confined / write_confined, #385). Skipped where links cannot
// be made.
TEST_F(RtsMapCommands, LinksOutOfTheProjectAreNotFollowed) {
    quat::test::TempDir outside{"rts-map-outside"};
    std::error_code ec;
    std::filesystem::create_directory_symlink(outside.path(), dir.path() / "out", ec);
    if (ec) GTEST_SKIP() << "cannot create symlinks here: " << ec.message();
    std::filesystem::create_symlink(outside.path() / "target.rtsmap", dir.path() / "file.rtsmap", ec);
    ASSERT_FALSE(ec);

    // A linked folder leading out: both calls refuse, nothing is created outside.
    EXPECT_TRUE(contains(err("rts.map.bake", {{"path", "out/x.rtsmap"}}, code::invalid_params), "rts.map.bake.path"));
    err("rts.map.status", {{"path", "out/x.rtsmap"}}, code::invalid_params);
    EXPECT_FALSE(std::filesystem::exists(outside.path() / "x.rtsmap"));

    // A linked file leading out: a write replaces the link (never writes
    // through it), a read refuses it.
    {
        std::ofstream(outside.path() / "target.rtsmap", std::ios::binary) << "outside";
    }
    err("rts.map.status", {{"path", "file.rtsmap"}}, code::invalid_params);
    bake({{"path", "file.rtsmap"}});
    EXPECT_EQ(read_bytes(outside.path() / "target.rtsmap").size(), 7U) << "the outside file must be untouched";
    EXPECT_FALSE(std::filesystem::is_symlink(dir.path() / "file.rtsmap"));
}

TEST_F(RtsMapCommands, StatusReportsMissingAndCorruptFiles) {
    const std::string missing = err("rts.map.status", {{"path", "nope.rtsmap"}}, code::not_found);
    EXPECT_TRUE(contains(missing, "'nope.rtsmap'")) << missing;
    EXPECT_FALSE(contains(missing, dir.path().string())) << "errors name the request's path, not the resolved one: " << missing;
    {
        std::ofstream out(dir.path() / "junk.rtsmap", std::ios::binary);
        out << "this is not a map file at all";
    }
    EXPECT_TRUE(contains(err("rts.map.status", {{"path", "junk.rtsmap"}}, code::invalid_params), "rtsmap:"));
}

// The jobs (G21.0b.3, #611).

// The async bake is the synchronous one: the bytes the worker writes are the
// bytes the CPU reference gives for the same scene.
TEST_F(RtsMapCommands, TheWorkersFileIsByteIdenticalToTheSynchronousBake) {
    add_wall();
    bake({{"path", "async.rtsmap"}, {"size", {64, 48}}});
    s::RtsMapBakeSettings settings;
    settings.width = 64;
    settings.height = 48;
    const s::NavTerrainTile tile{&heightmap, glm::vec3(32.0F, 0.0F, 32.0F)};
    auto reference = s::bake_scene_rts_map(reg(), std::span(&tile, 1), settings);
    ASSERT_TRUE(reference.has_value()) << reference.error().message;
    EXPECT_EQ(read_bytes(dir.path() / "async.rtsmap"), engine::sim::write_rts_map(*reference));
}

TEST_F(RtsMapCommands, TheJobReportsProgressBySectorRow) {
    const Json job = wait_for(ok("rts.map.bake", {{"path", "p.rtsmap"}}));
    EXPECT_EQ(job["state"], "done");
    EXPECT_EQ(job["phase"], "bake");
    EXPECT_EQ(job["rows_total"], 2); // 64 cells: two sector rows
    EXPECT_EQ(job["rows_done"], 2);
    EXPECT_EQ(job["cancel_requested"], false);
    EXPECT_EQ(job["result"]["width"], 64);
    EXPECT_EQ(job["scene_changed"], false);
}

TEST_F(RtsMapCommands, ACancelledJobLeavesTheFileAsItWas) {
    // Big enough that the worker is still gathering when the cancel lands.
    const Json started = ok("rts.map.bake", {{"path", "big.rtsmap"}, {"origin", {0, 0}}, {"size", {4096, 4096}}});
    const Json asked = ok("rts.map.cancel", {{"job", started["job"]}});
    EXPECT_EQ(asked["cancel_requested"], true) << asked.dump();
    const Json job = wait_for(started);
    EXPECT_EQ(job["state"], "cancelled") << job.dump();
    EXPECT_FALSE(job.contains("result"));
    EXPECT_FALSE(std::filesystem::exists(dir.path() / "big.rtsmap"));
    // Cancelling again, or a finished job, only reports it.
    EXPECT_EQ(ok("rts.map.cancel", {{"job", started["job"]}})["state"], "cancelled");
}

TEST_F(RtsMapCommands, CancellingAFinishedJobChangesNothing) {
    const Json job = wait_for(ok("rts.map.bake", {{"path", "f.rtsmap"}}));
    ASSERT_EQ(job["state"], "done");
    const Json after = ok("rts.map.cancel", {{"job", job["job"]}});
    EXPECT_EQ(after["state"], "done");
    EXPECT_EQ(after["cancel_requested"], false);
    EXPECT_TRUE(std::filesystem::exists(dir.path() / "f.rtsmap"));
}

TEST_F(RtsMapCommands, AJobNamesWhatIsWrongWithItsId) {
    EXPECT_TRUE(contains(err("rts.map.job", {{"job", 999}}, code::not_found), "no job 999"));
    EXPECT_TRUE(contains(err("rts.map.job", Json::object(), code::invalid_params), "job"));
    EXPECT_TRUE(contains(err("rts.map.cancel", {{"job", 999}}, code::not_found), "no job 999"));
    err("rts.map.job", {{"job", 0}}, code::invalid_params);
    err("rts.map.job", {{"job", 1}, {"bogus", 1}}, code::invalid_params);
}

// The snapshot is taken when the bake starts: a scene that changes after it
// is reported, and the map is stale against the new scene.
TEST_F(RtsMapCommands, ASceneThatChangedSinceTheSnapshotIsReported) {
    const Json job = wait_for(ok("rts.map.bake", {{"path", "s.rtsmap"}}));
    ASSERT_EQ(job["state"], "done");
    EXPECT_EQ(ok("rts.map.job", {{"job", job["job"]}})["scene_changed"], false);
    add_wall();
    EXPECT_EQ(ok("rts.map.job", {{"job", job["job"]}})["scene_changed"], true);
    EXPECT_EQ(ok("rts.map.status", {{"path", "s.rtsmap"}})["stale"], true);
}

// A job started on one scene bakes that scene, however the scene changes
// while the worker runs.
TEST_F(RtsMapCommands, AJobBakesTheSceneItWasStartedOn) {
    const Json started = ok("rts.map.bake", {{"path", "snap.rtsmap"}, {"size", {64, 64}}});
    add_wall(); // after the snapshot, before the worker is taken
    heightmap.heights.assign(heightmap.heights.size(), 9.0F);
    const Json job = wait_for(started);
    ASSERT_EQ(job["state"], "done") << job.dump();
    const auto map = engine::sim::parse_rts_map(read_bytes(dir.path() / "snap.rtsmap"));
    ASSERT_TRUE(map.has_value());
    EXPECT_EQ(map->height_cm[0], 300) << "the heightmap the job was started on, not the edited one";
    EXPECT_EQ(job["scene_changed"], true);
}

// rts.map.status gathers once per scene revision (#611).
TEST_F(RtsMapCommands, StatusGathersOncePerSceneRevision) {
    const Json baked = bake({{"path", "c.rtsmap"}});
    const s::NavTerrainTile tile{&heightmap, glm::vec3(32.0F, 0.0F, 32.0F)};
    const auto map = engine::sim::parse_rts_map(read_bytes(dir.path() / "c.rtsmap"));
    ASSERT_TRUE(map.has_value());
    const auto key_now = [&] {
        return s::RtsMapJobs::cache_key(s::rts_map_world_revision(reg(), std::span(&tile, 1), nullptr), map->width,
                                        map->height, map->origin,
                                        engine::sim::RtsMapBakeParams{map->class_radius_cm, map->max_slope_cm_per_m, false});
    };
    // The bake already cached the hash of the scene it baked.
    ASSERT_TRUE(jobs->cached_source_hash(key_now()).has_value());
    EXPECT_EQ(*jobs->cached_source_hash(key_now()), map->source_hash);
    EXPECT_EQ(ok("rts.map.status", {{"path", "c.rtsmap"}})["stale"], false);
    EXPECT_EQ(baked["source_hash"], ok("rts.map.status", {{"path", "c.rtsmap"}})["source_hash"]);

    // A changed scene is a new revision: a miss, filled by the next status.
    add_wall();
    EXPECT_FALSE(jobs->cached_source_hash(key_now()).has_value());
    EXPECT_EQ(ok("rts.map.status", {{"path", "c.rtsmap"}})["stale"], true);
    ASSERT_TRUE(jobs->cached_source_hash(key_now()).has_value());
    EXPECT_NE(*jobs->cached_source_hash(key_now()), map->source_hash);
}

// Reproducible runs (#529, #613): the frame a job is seen to finish on does
// not depend on how fast the worker was.
TEST_F(RtsMapCommands, InLockstepAJobFinishesOnTheSecondPoll) {
    struct Restore {
        ~Restore() { engine::core::set_async_lockstep(false); }
    } restore;
    engine::core::set_async_lockstep(true);
    const Json started = ok("rts.map.bake", {{"path", "l.rtsmap"}});
    // Long after the worker is done, the first poll still sees nothing, and
    // progress reads zero (it is wall-clock dependent).
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    jobs->poll();
    Json job = ok("rts.map.job", {{"job", started["job"]}});
    EXPECT_EQ(job["state"], "running");
    EXPECT_EQ(job["rows_done"], 0);
    jobs->poll(); // the second takes it, waiting for the worker if need be
    job = ok("rts.map.job", {{"job", started["job"]}});
    EXPECT_EQ(job["state"], "done") << job.dump();
}

class RtsMapCommandsWithoutTerrain : public quat::test::WorldCommands {
protected:
    quat::test::TempDir dir{"rts-map-commands-none"};
    void SetUp() override {
        services.project_root = [this] { return dir.path(); };
        register_commands();
    }
};

class RtsMapCommandsWithoutRoot : public quat::test::WorldCommands {
protected:
    void SetUp() override {
        services.rts_map_terrain = [] { return s::RtsMapTerrain{}; };
        register_commands(); // no project_root service
    }
};

TEST_F(RtsMapCommandsWithoutRoot, ThereIsNowhereToWrite) {
    err("rts.map.bake", {{"path", "x.rtsmap"}}, code::unavailable);
    // A bad path is reported as such first, in both methods.
    err("rts.map.bake", {{"path", "x.json"}}, code::invalid_params);
    err("rts.map.status", {{"path", "x.json"}}, code::invalid_params);
}

TEST_F(RtsMapCommandsWithoutTerrain, TheMethodsAreUnavailable) {
    err("rts.map.bake", {{"path", "x.rtsmap"}}, code::unavailable);
    err("rts.map.status", {{"path", "x.rtsmap"}}, code::unavailable);
    // The path is checked before the terrain source, as in rts.map.bake.
    err("rts.map.status", {{"path", "x.json"}}, code::invalid_params);
}

} // namespace
