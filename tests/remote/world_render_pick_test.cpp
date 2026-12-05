// render.pick (issue #333) over a real connection with a fake pick service:
// the deferred reply, its JSON for a mesh, an instance, the terrain and a
// miss, and the parameter checks.

#include <chrono>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "engine/scene/components.hpp"
#include "remote/socket.hpp"
#include "remote/world_fixture.hpp"
#include "support/expect_ok.hpp"

namespace {

using quat::test::Json;
namespace code = engine::remote::rpc_code;
namespace remote = engine::remote;

class RenderPick : public ::testing::Test {
protected:
    engine::scene::Scene                                          scene;
    std::optional<remote::RpcServer>                              server;
    std::vector<std::pair<remote::PickRequest, remote::PickReply>> asked;
    bool                                                          with_service = true;
    remote::detail::Socket                                        sock;
    std::string                                                   inbuf;
    int                                                           next_id = 1;

    void start() {
        remote::RpcServerConfig config;
        config.port = 0;
        config.token = "render-pick-test";
        auto listened = remote::RpcServer::listen(config);
        ASSERT_OK(listened);
        server.emplace(std::move(*listened));
        remote::WorldServices s;
        if (with_service) {
            s.pick = [this](const remote::PickRequest& r, remote::PickReply reply) {
                asked.emplace_back(r, std::move(reply));
            };
        }
        remote::register_world_commands(*server, scene, std::move(s));
        auto c = remote::detail::connect_loopback(server->port());
        ASSERT_OK(c);
        sock = std::move(*c);
        const Json hello = rpc("session.hello", {{"token", "render-pick-test"}});
        ASSERT_TRUE(hello.contains("result")) << hello.dump();
    }

    void send(const Json& msg) {
        const std::string line = msg.dump() + "\n";
        std::size_t off = 0;
        for (int spins = 0; off < line.size() && spins < 1000; ++spins) {
            const auto r = remote::detail::send_some(sock, line.data() + off, line.size() - off);
            if (r.status == remote::detail::IoStatus::ok) off += r.bytes;
        }
        ASSERT_EQ(off, line.size());
    }

    Json pump(int ms) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        while (std::chrono::steady_clock::now() < deadline) {
            if (const auto nl = inbuf.find('\n'); nl != std::string::npos) {
                const std::string line = inbuf.substr(0, nl);
                inbuf.erase(0, nl + 1);
                return Json::parse(line, nullptr, false);
            }
            server->poll();
            char buf[4096];
            const auto r = remote::detail::recv_some(sock, buf, sizeof(buf));
            if (r.status == remote::detail::IoStatus::ok) {
                inbuf.append(buf, r.bytes);
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        return nullptr;
    }

    Json rpc(const std::string& method, const Json& params, int wait_ms = 2000) {
        send({{"jsonrpc", "2.0"}, {"id", next_id++}, {"method", method}, {"params", params}});
        return pump(wait_ms);
    }
};

TEST_F(RenderPick, RepliesWithTheEntityOnceTheFrameAnswers) {
    start();
    const entt::entity crate = scene.create_entity("crate");
    EXPECT_TRUE(rpc("render.pick", {{"x", 0.25}, {"y", 0.75}}, 100).is_null())
        << "replied before the frame";
    ASSERT_EQ(asked.size(), 1U);
    EXPECT_FLOAT_EQ(asked[0].first.x, 0.25F);
    EXPECT_FLOAT_EQ(asked[0].first.y, 0.75F);

    remote::PickResult hit;
    hit.hit = true;
    hit.object = entt::to_integral(crate);
    hit.point = {1.0F, 2.0F, 3.0F};
    hit.normal = {0.0F, 1.0F, 0.0F};
    hit.distance = 4.5F;
    asked[0].second(hit);
    const Json reply = pump(2000);
    ASSERT_TRUE(reply.contains("result")) << reply.dump();
    const Json& r = reply["result"];
    EXPECT_EQ(r["hit"], true);
    EXPECT_EQ(r["kind"], "mesh");
    EXPECT_EQ(r["entity"], entt::to_integral(crate));
    EXPECT_EQ(r["name"], "crate");
    EXPECT_FLOAT_EQ(r["point"][2].get<float>(), 3.0F);
    EXPECT_FLOAT_EQ(r["distance"].get<float>(), 4.5F);
    EXPECT_FALSE(r.contains("instance"));
}

TEST_F(RenderPick, ReportsInstancesTerrainMissesAndFailures) {
    start();
    const entt::entity forest = scene.create_entity("forest");
    const entt::entity ground = scene.create_entity("ground");
    scene.registry().emplace<engine::scene::Terrain>(ground);

    const auto ask = [&](const remote::PickResult& result) {
        send({{"jsonrpc", "2.0"}, {"id", next_id++}, {"method", "render.pick"},
              {"params", {{"x", 0.5}, {"y", 0.5}}}});
        (void)pump(50);
        EXPECT_FALSE(asked.empty());
        if (asked.empty()) return Json();
        asked.back().second(result);
        return pump(2000);
    };

    remote::PickResult instance;
    instance.hit = true;
    instance.object = entt::to_integral(forest);
    instance.instanced = true;
    instance.element = 41;
    Json r = ask(instance)["result"];
    EXPECT_EQ(r["kind"], "instance");
    EXPECT_EQ(r["instance"], 41);
    EXPECT_EQ(r["name"], "forest");

    // R14.4: a GPU-placed biome instance names its recipe and placement.
    const entt::entity land = scene.create_entity("land");
    remote::PickResult placed;
    placed.hit = true;
    placed.object = entt::to_integral(land);
    placed.biome = remote::PickResult::Biome{1, "pines", {-2, 3}, 517, 1};
    r = ask(placed)["result"];
    EXPECT_EQ(r["kind"], "biome");
    EXPECT_EQ(r["entity"], entt::to_integral(land));
    EXPECT_EQ(r["name"], "land");
    EXPECT_EQ(r["biome"], (Json{{"recipe", 1}, {"recipe_name", "pines"}, {"block", {-2, 3}}, {"placement", 517},
                               {"part", 1}}));
    EXPECT_FALSE(r.contains("instance"));

    remote::PickResult terrain;
    terrain.hit = true;
    terrain.terrain = true;
    r = ask(terrain)["result"];
    EXPECT_EQ(r["kind"], "terrain");
    EXPECT_EQ(r["entity"], entt::to_integral(ground));

    // An entity destroyed between the frame and the reply.
    remote::PickResult stale;
    stale.hit = true;
    stale.object = 123456;
    r = ask(stale)["result"];
    EXPECT_TRUE(r["entity"].is_null());

    r = ask(remote::PickResult{})["result"];
    EXPECT_EQ(r, (Json{{"hit", false}}));

    send({{"jsonrpc", "2.0"}, {"id", next_id++}, {"method", "render.pick"},
          {"params", {{"x", 0.5}, {"y", 0.5}}}});
    (void)pump(50);
    asked.back().second(std::unexpected(engine::core::Error{"device lost"}));
    const Json failed = pump(2000);
    ASSERT_TRUE(failed.contains("error")) << failed.dump();
    EXPECT_EQ(failed["error"]["code"], code::failed);
}

TEST_F(RenderPick, ValidatesItsParameters) {
    start();
    Json r = rpc("render.pick", {{"x", 0.5}});
    ASSERT_TRUE(r.contains("error")) << r.dump();
    EXPECT_EQ(r["error"]["code"], code::invalid_params);
    EXPECT_NE(r["error"]["message"].get<std::string>().find("y"), std::string::npos);
    r = rpc("render.pick", {{"x", 1.5}, {"y", 0.5}});
    EXPECT_EQ(r["error"]["code"], code::invalid_params);
    r = rpc("render.pick", {{"x", 0.5}, {"y", 0.5}, {"camera", 1}});
    EXPECT_EQ(r["error"]["code"], code::invalid_params);
    EXPECT_TRUE(asked.empty());
}

TEST_F(RenderPick, IsUnavailableWithoutARenderer) {
    with_service = false;
    start();
    const Json r = rpc("render.pick", {{"x", 0.5}, {"y", 0.5}});
    EXPECT_EQ(r["error"]["code"], code::unavailable) << r.dump();
}

} // namespace
