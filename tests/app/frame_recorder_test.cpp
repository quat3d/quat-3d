// view.record (A14, #545) through the remote endpoint: the handler's parameter
// validation and project-root confinement, the one-recording-at-a-time rule,
// and (GPU, lavapipe on CI) short real recordings whose files are checked for
// count, size and content. view.record is deferred, so these run over a
// loopback socket like render.screenshot's tests.

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <expected>
#include <fstream>
#include <functional>
#include <future>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "app/frame_recorder.hpp"
#include "engine/core/error.hpp"
#include "engine/remote/rpc_server.hpp"
#include "engine/remote/world_commands.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/scene/scene.hpp"
#include "remote/socket.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace fs = std::filesystem;
using engine::remote::Json;
using engine::remote::RecordFormat;
using engine::remote::RecordRequest;
using engine::remote::Responder;
using quat::app::FrameRecorder;

constexpr int k_invalid_params = engine::remote::rpc_code::invalid_params;
constexpr int k_failed = engine::remote::rpc_code::failed;

class ViewRecord : public ::testing::Test {
protected:
    quat::test::TempDir                      root_{"view-record"};
    engine::scene::Scene                     scene;
    std::optional<engine::remote::RpcServer> server;
    // After the server (destroyed first): a parked Responder answers "dropped"
    // while the server still exists.
    std::unique_ptr<FrameRecorder>           recorder;
    // The recorder's deadlines read this clock: tests move it instead of waiting.
    FrameRecorder::Clock::time_point         clock_now = FrameRecorder::Clock::now();
    engine::remote::detail::Socket           sock;
    std::string                              inbuf;
    int                                      next_id = 1;
    // Replaces the recorder as view.record's service (validation tests).
    std::function<void(const RecordRequest&, Responder)> fake;
    std::vector<RecordRequest>               seen;

    void SetUp() override {
        engine::remote::RpcServerConfig config;
        config.port = 0;
        config.token = "view-record-test";
        auto listened = engine::remote::RpcServer::listen(config);
        ASSERT_OK(listened);
        server.emplace(std::move(*listened));
        recorder = std::make_unique<FrameRecorder>(2, [this] { return clock_now; });
        engine::remote::WorldServices s;
        s.project_root = [this] { return root_.path(); };
        s.cancel_record = [this] { return recorder && recorder->cancel(); };
        s.record_frames = [this](const RecordRequest& r, Responder responder) {
            seen.push_back(r);
            if (fake) {
                fake(r, std::move(responder));
            } else {
                recorder->request(r, std::move(responder));
            }
        };
        engine::remote::register_world_commands(*server, scene, std::move(s));
        auto c = engine::remote::detail::connect_loopback(server->port());
        ASSERT_OK(c);
        sock = std::move(*c);
        const Json hello = rpc("session.hello", {{"token", "view-record-test"}});
        ASSERT_TRUE(hello.is_object() && hello.contains("result")) << hello.dump();
    }

    int send(const std::string& method, const Json& params) {
        const int         id = next_id++;
        const Json        msg{{"jsonrpc", "2.0"}, {"id", id}, {"method", method}, {"params", params}};
        const std::string line = msg.dump() + "\n";
        std::size_t       off = 0;
        for (int spins = 0; off < line.size() && spins < 1000; ++spins) {
            const auto r =
                engine::remote::detail::send_some(sock, line.data() + off, line.size() - off);
            if (r.status == engine::remote::detail::IoStatus::ok) off += r.bytes;
        }
        return id;
    }
    // One poll of the server and the socket; the next complete reply, if any.
    std::optional<Json> try_read() {
        server->poll();
        char       buf[4096];
        const auto r = engine::remote::detail::recv_some(sock, buf, sizeof(buf));
        if (r.status == engine::remote::detail::IoStatus::ok) inbuf.append(buf, r.bytes);
        if (const auto nl = inbuf.find('\n'); nl != std::string::npos) {
            const std::string reply = inbuf.substr(0, nl);
            inbuf.erase(0, nl + 1);
            return Json::parse(reply, nullptr, false);
        }
        return std::nullopt;
    }
    Json read_reply(std::chrono::seconds limit = std::chrono::seconds(2)) {
        const auto deadline = std::chrono::steady_clock::now() + limit;
        while (std::chrono::steady_clock::now() < deadline) {
            if (auto reply = try_read()) return *reply;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return nullptr;
    }
    Json rpc(const std::string& method, const Json& params) {
        send(method, params);
        return read_reply();
    }
    // Polls until the recorder has the request (it waits there for a frame).
    [[nodiscard]] bool wait_until_busy() {
        for (int i = 0; i < 2000 && !recorder->busy(); ++i) {
            if (const auto early = try_read()) {
                ADD_FAILURE() << "view.record was answered before any frame: " << early->dump();
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return recorder->busy();
    }
    // The reply's error message, expecting error `code`.
    std::string error_of(const Json& params, int code) {
        const Json reply = rpc("view.record", params);
        EXPECT_TRUE(reply.contains("error")) << params.dump() << " -> " << reply.dump();
        if (!reply.contains("error")) return {};
        EXPECT_EQ(reply["error"]["code"], code) << reply.dump();
        return reply["error"]["message"].get<std::string>();
    }
};

// ---- validation and confinement (no GPU) -------------------------------------------

TEST_F(ViewRecord, ValidRequestReachesTheApplicationConfinedAndNormalised) {
    fake = [](const RecordRequest&, Responder r) { r.reply(Json{{"ok", true}}); };
    Json reply = rpc("view.record", {{"count", 12}, {"directory", "captures/./run1"}});
    ASSERT_TRUE(reply.contains("result")) << reply.dump();
    ASSERT_EQ(seen.size(), 1U);
    EXPECT_EQ(seen[0].count, 12U);
    EXPECT_EQ(seen[0].stride, 1U);
    EXPECT_EQ(seen[0].prefix, "frame_");
    EXPECT_EQ(seen[0].format, RecordFormat::png);
    EXPECT_EQ(seen[0].directory_relative, "captures/run1");
    EXPECT_EQ(fs::weakly_canonical(seen[0].directory),
              fs::weakly_canonical(root_.path() / "captures" / "run1"));

    reply = rpc("view.record", {{"count", 3600},
                                {"stride", 600},
                                {"directory", "out"},
                                {"prefix", "shot-1.a_"},
                                {"format", "ppm"}});
    EXPECT_TRUE(reply.contains("error")) << "3600 x 600 frames exceeds the span limit";
    reply = rpc("view.record", {{"count", 100},
                                {"stride", 600},
                                {"directory", "out"},
                                {"prefix", "shot-1.a_"},
                                {"format", "ppm"}});
    ASSERT_TRUE(reply.contains("result")) << reply.dump();
    ASSERT_EQ(seen.size(), 2U);
    EXPECT_EQ(seen[1].count, 100U);
    EXPECT_EQ(seen[1].stride, 600U);
    EXPECT_EQ(seen[1].prefix, "shot-1.a_");
    EXPECT_EQ(seen[1].format, RecordFormat::ppm);
}

TEST_F(ViewRecord, CountIsRequiredAndBounded) {
    EXPECT_NE(error_of({{"directory", "out"}}, k_invalid_params).find("count"), std::string::npos);
    for (const Json& bad : {Json(0), Json(-1), Json(3601), Json(1.5), Json("10"), Json(nullptr)}) {
        const std::string message = error_of({{"count", bad}, {"directory", "out"}}, k_invalid_params);
        EXPECT_NE(message.find("count"), std::string::npos) << bad.dump() << ": " << message;
    }
    EXPECT_TRUE(seen.empty()) << "nothing reaches the application";
}

TEST_F(ViewRecord, StrideFormatPrefixAndUnknownFieldsAreChecked) {
    for (const Json& bad : {Json(0), Json(601), Json(-2), Json("2")}) {
        EXPECT_NE(error_of({{"count", 5}, {"stride", bad}, {"directory", "out"}}, k_invalid_params)
                      .find("stride"),
                  std::string::npos)
            << bad.dump();
    }
    const std::string format =
        error_of({{"count", 5}, {"directory", "out"}, {"format", "jpeg"}}, k_invalid_params);
    EXPECT_NE(format.find("format"), std::string::npos);
    EXPECT_NE(format.find("png"), std::string::npos) << "the message names the choices: " << format;
    for (const char* bad : {"", ".hidden", "a/b", "..", "a%05d", "a b", "dir\\x"}) {
        EXPECT_NE(error_of({{"count", 5}, {"directory", "out"}, {"prefix", bad}}, k_invalid_params)
                      .find("prefix"),
                  std::string::npos)
            << "prefix '" << bad << "'";
    }
    EXPECT_NE(error_of({{"count", 5}, {"directory", "out"}, {"fps", 30}}, k_invalid_params)
                  .find("fps"),
              std::string::npos)
        << "an unknown field is named";
    const std::string span = error_of({{"count", 3600}, {"stride", 100}, {"directory", "out"}},
                                      k_invalid_params);
    EXPECT_NE(span.find("count * stride"), std::string::npos) << span;
    EXPECT_TRUE(seen.empty());
}

TEST_F(ViewRecord, DirectoryStaysInsideTheProjectRoot) {
    EXPECT_NE(error_of({{"count", 2}}, k_invalid_params).find("directory"), std::string::npos)
        << "the directory is required";
    const fs::path escaped = root_.path().parent_path() / "view-record-escape";
    for (const char* bad : {"../view-record-escape", "out/../../view-record-escape",
                            "/tmp/view-record-escape", "/", ""}) {
        const std::string message = error_of({{"count", 2}, {"directory", bad}}, k_invalid_params);
        EXPECT_NE(message.find("directory"), std::string::npos) << bad << ": " << message;
    }
    EXPECT_FALSE(fs::exists(escaped)) << "nothing is created outside the project root";
    for (const Json& bad : {Json(5), Json(true), Json::array()}) {
        error_of({{"count", 2}, {"directory", bad}}, k_invalid_params);
    }
    EXPECT_TRUE(seen.empty());
}

TEST_F(ViewRecord, TheProjectRootItselfIsRefusedWithAFolderWording) {
    const std::string message = error_of({{"count", 1}, {"directory", "."}}, k_invalid_params);
    EXPECT_NE(message.find("below the project root"), std::string::npos) << message;
    EXPECT_EQ(message.find("file path"), std::string::npos) << message;
}

TEST_F(ViewRecord, DirectoryThatIsAFileIsRefused) {
    {
        std::ofstream out(root_.path() / "not_a_dir");
        out << "x";
    }
    const std::string message = error_of({{"count", 2}, {"directory", "not_a_dir"}}, k_invalid_params);
    EXPECT_NE(message.find("not a directory"), std::string::npos) << message;
    EXPECT_TRUE(seen.empty());
}

TEST_F(ViewRecord, ASecondRecordingIsRefusedWhileOneRuns) {
    const int first = send("view.record", {{"count", 4}, {"directory", "a"}});
    ASSERT_TRUE(wait_until_busy()) << "the first request is parked until a frame renders";

    const Json refused = rpc("view.record", {{"count", 2}, {"directory", "b"}});
    ASSERT_TRUE(refused.contains("error")) << refused.dump();
    EXPECT_EQ(refused["error"]["code"], k_failed);
    EXPECT_NE(refused["error"]["message"].get<std::string>().find("already running"),
              std::string::npos);
    EXPECT_NE(refused["id"], first) << "the refusal answers the second request, not the first";
    EXPECT_FALSE(fs::exists(root_.path() / "b"));

    // The engine going away answers the parked request with an error.
    recorder.reset();
    const Json dropped = read_reply();
    ASSERT_TRUE(dropped.contains("error")) << dropped.dump();
    EXPECT_EQ(dropped["id"], first);
}

TEST_F(ViewRecord, ARecordingThatNeverGetsAFrameTimesOut) {
    const int id = send("view.record", {{"count", 4}, {"directory", "a"}});
    ASSERT_TRUE(wait_until_busy());
    clock_now += FrameRecorder::k_stall_timeout + std::chrono::seconds(1);
    recorder->service(); // the frame loop's per-frame call; no frame has rendered
    const Json reply = read_reply();
    ASSERT_TRUE(reply.contains("error")) << reply.dump();
    EXPECT_EQ(reply["id"], id);
    EXPECT_EQ(reply["error"]["code"], k_failed);
    EXPECT_NE(reply["error"]["message"].get<std::string>().find("no frame was rendered"),
              std::string::npos)
        << reply.dump();
    EXPECT_FALSE(recorder->busy()) << "the endpoint is free again";
    EXPECT_FALSE(fs::exists(root_.path() / "a"));
}

TEST_F(ViewRecord, CancelEndsTheRecordingAndSaysSo) {
    EXPECT_EQ(rpc("view.record_cancel", Json::object())["result"]["cancelled"], false)
        << "nothing to cancel";
    const int first = send("view.record", {{"count", 4}, {"directory", "a"}});
    ASSERT_TRUE(wait_until_busy());
    // The cancelled request's error and the cancel's result arrive in either order.
    const int cancel_id = send("view.record_cancel", Json::object());
    Json      cancel;
    Json      reply;
    for (int i = 0; i < 2; ++i) {
        const Json got = read_reply();
        ASSERT_TRUE(got.is_object()) << "reply " << i << " is missing";
        (got["id"] == cancel_id ? cancel : reply) = got;
    }
    ASSERT_TRUE(cancel.contains("result")) << cancel.dump();
    EXPECT_EQ(cancel["result"]["cancelled"], true);
    ASSERT_TRUE(reply.contains("error")) << reply.dump();
    EXPECT_EQ(reply["id"], first);
    EXPECT_NE(reply["error"]["message"].get<std::string>().find("cancelled"), std::string::npos);
    EXPECT_FALSE(recorder->busy());
}

TEST_F(ViewRecord, ADisconnectedClientReleasesTheRecorder) {
    send("view.record", {{"count", 4}, {"directory", "a"}});
    ASSERT_TRUE(wait_until_busy());
    sock = engine::remote::detail::Socket{}; // the client goes away
    for (int i = 0; i < 2000 && recorder->busy(); ++i) {
        server->poll(); // notices the closed connection
        recorder->service();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_FALSE(recorder->busy()) << "nobody is waiting for the recording";
}

// ---- a real recording (GPU) --------------------------------------------------------

constexpr VkFormat      k_format = VK_FORMAT_B8G8R8A8_UNORM; // the swapchain's usual
constexpr VkExtent2D    k_extent{37, 21};                    // odd: no accidental padding
constexpr std::uint32_t k_slots = 2;

[[nodiscard]] std::vector<std::uint8_t> read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

class GpuViewRecord : public ViewRecord {
protected:
    std::optional<engine::rhi::GpuImage> image;
    bool                                 image_used = false;
    std::uint64_t                        frame = 0;
    // The size the recorder is told the frame has (a test changes it to model a
    // resize; the image itself keeps its size, and no copy is recorded then).
    VkExtent2D                           reported_extent = k_extent;
    // The format the recorder is told the frame has (the image's own is fixed).
    VkFormat                             reported_format = k_format;
    // The frame being rendered is for a screenshot's own camera (RemoteBridge
    // tells the recorder through ScreenshotCapture::renders_for_request()).
    bool                                 renders_for_request = false;
    // Submit the frame without collecting its slot (a copy left in flight).
    bool                                 collect_slot = true;

    // Renders one frame like the frame loop does: the image is cleared to a
    // colour of the frame's number, and the recorder adds its copy. The
    // submission is waited on (the slot's fence), then the slot is collected,
    // and the bridge's per-frame poll runs.
    void render_frame(quat::test::GpuContext& g) {
        const std::uint32_t slot = static_cast<std::uint32_t>(frame % k_slots);
        const float         v = static_cast<float>(10 + 30 * frame) / 255.0F;
        const VkClearColorValue color{{v, 128.0F / 255.0F, 1.0F - v, 1.0F}};
        const VkImageLayout     layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        ASSERT_OK(quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
            VkImageMemoryBarrier2 to_dst{};
            to_dst.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
            to_dst.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
            to_dst.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT;
            to_dst.dstStageMask = VK_PIPELINE_STAGE_2_CLEAR_BIT;
            to_dst.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            to_dst.oldLayout = image_used ? layout : VK_IMAGE_LAYOUT_UNDEFINED;
            to_dst.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            to_dst.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            to_dst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            to_dst.image = image->handle();
            to_dst.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            VkDependencyInfo dep{};
            dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
            dep.imageMemoryBarrierCount = 1;
            dep.pImageMemoryBarriers = &to_dst;
            vkCmdPipelineBarrier2(cmd, &dep);
            vkCmdClearColorImage(cmd, image->handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color,
                                 1, &to_dst.subresourceRange);
            VkImageMemoryBarrier2 to_end = to_dst;
            to_end.srcStageMask = VK_PIPELINE_STAGE_2_CLEAR_BIT;
            to_end.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            to_end.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
            to_end.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT;
            to_end.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            to_end.newLayout = layout;
            dep.pImageMemoryBarriers = &to_end;
            vkCmdPipelineBarrier2(cmd, &dep);
            quat::app::ReadbackSource src;
            src.image = image->handle();
            src.format = reported_format;
            src.extent = reported_extent;
            src.layout = layout;
            recorder->record_viewport_frame(cmd, slot, &frame, renders_for_request, src,
                                            g.allocator);
        }));
        image_used = true;
        if (collect_slot) recorder->on_slot_complete(slot);
        server->poll();
        recorder->service();
        ++frame;
    }

    // Renders frames until the reply to `id` arrives (at most `limit` frames),
    // then keeps the per-frame service going without new frames: the last
    // files are written on worker threads and the reply goes out from the first
    // service() after they finished (#573), which a test running frames back
    // to back reaches before the encoders do.
    Json record_until_reply(quat::test::GpuContext& g, int id, int limit) {
        for (int i = 0; i < limit; ++i) {
            render_frame(g);
            if (HasFatalFailure()) return nullptr;
            if (const auto reply = try_read()) {
                EXPECT_EQ((*reply)["id"], id) << reply->dump();
                return *reply;
            }
        }
        for (int i = 0; i < 3000; ++i) { // up to ~3 s for the writes
            recorder->service();
            if (const auto reply = try_read()) {
                EXPECT_EQ((*reply)["id"], id) << reply->dump();
                return *reply;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ADD_FAILURE() << "no reply after " << limit << " frames";
        return nullptr;
    }

    void make_image(quat::test::GpuContext& g) {
        auto created = g.allocator.create_image(
            k_format, k_extent, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        ASSERT_OK(created);
        image = std::move(*created);
    }
};

TEST_F(GpuViewRecord, ThreePngFramesAreWrittenAndReported) {
    QUAT_REQUIRE_GPU(g);
    make_image(*g);
    for (int i = 0; i < 3; ++i) render_frame(*g); // frames before the request are not captured
    const int id = send("view.record", {{"count", 3}, {"directory", "rec/png"}});
    ASSERT_TRUE(wait_until_busy());
    const Json reply = record_until_reply(*g, id, 12);
    ASSERT_TRUE(reply.contains("result")) << reply.dump();
    const Json& r = reply["result"];
    EXPECT_EQ(r["count"], 3);
    EXPECT_EQ(r["stride"], 1);
    EXPECT_EQ(r["width"], k_extent.width);
    EXPECT_EQ(r["height"], k_extent.height);
    EXPECT_EQ(r["format"], "png");
    EXPECT_EQ(r["directory"], "rec/png");
    EXPECT_EQ(r["first_frame"], 3) << "the first frame rendered after the request";
    ASSERT_EQ(r["files"].size(), 3U);

    std::uint64_t total = 0;
    for (std::size_t i = 0; i < 3; ++i) {
        const std::string name = "rec/png/frame_0000" + std::to_string(i) + ".png";
        EXPECT_EQ(r["files"][i], name);
        const auto bytes = read_file(root_.path() / name);
        ASSERT_GT(bytes.size(), 8U) << name;
        const std::array<std::uint8_t, 8> signature{0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
        EXPECT_TRUE(std::equal(signature.begin(), signature.end(), bytes.begin())) << name;
        total += bytes.size();
    }
    EXPECT_EQ(r["bytes"], total) << "bytes is the sum of the files' sizes";
    EXPECT_FALSE(fs::exists(root_.path() / "rec/png/frame_00003.png")) << "exactly count files";
    EXPECT_FALSE(recorder->busy());

    // Recording again works once the first finished.
    const int again = send("view.record", {{"count", 1}, {"directory", "rec/png"}});
    ASSERT_TRUE(wait_until_busy());
    ASSERT_TRUE(record_until_reply(*g, again, 8).contains("result"));
}

TEST_F(GpuViewRecord, PpmWithAStrideWritesEveryNthFrameAtTheExpectedSize) {
    QUAT_REQUIRE_GPU(g);
    make_image(*g);
    const int id = send("view.record", {{"count", 3},
                                        {"stride", 2},
                                        {"directory", "rec/ppm"},
                                        {"prefix", "clip_"},
                                        {"format", "ppm"}});
    ASSERT_TRUE(wait_until_busy());
    const Json reply = record_until_reply(*g, id, 16);
    ASSERT_TRUE(reply.contains("result")) << reply.dump();
    const Json& r = reply["result"];
    ASSERT_EQ(r["files"].size(), 3U);
    EXPECT_EQ(r["stride"], 2);

    const std::string   header = "P6\n37 21\n255\n";
    const std::uint64_t one = header.size() + std::uint64_t{k_extent.width} * k_extent.height * 3;
    EXPECT_EQ(r["bytes"], 3 * one);
    for (std::uint64_t i = 0; i < 3; ++i) {
        const std::string name = "rec/ppm/clip_0000" + std::to_string(i) + ".ppm";
        EXPECT_EQ(r["files"][i], name);
        const auto bytes = read_file(root_.path() / name);
        ASSERT_EQ(bytes.size(), one) << name;
        // The recording's frames 0, 2, 4 are the frames rendered 0, 2, 4 after
        // the request: colour = 10 + 30 * frame (B and R swapped: the image is BGRA).
        const auto expected_r = static_cast<std::uint8_t>((10.0F + 30.0F * static_cast<float>(i * 2) +
                                                           0.0F) / 255.0F * 255.0F + 0.5F);
        const std::size_t first_pixel = header.size();
        EXPECT_EQ(bytes[first_pixel + 0], expected_r) << name << ": red follows the frame number";
        EXPECT_EQ(bytes[first_pixel + 1], 128) << name;
    }
    EXPECT_FALSE(fs::exists(root_.path() / "rec/ppm/clip_00003.ppm"));
}

TEST_F(GpuViewRecord, AStalledRecordingEndsWithAnErrorAndALaterOneSucceeds) {
    QUAT_REQUIRE_GPU(g);
    make_image(*g);
    // No frame at all: the request times out and frees the recorder.
    const int idle = send("view.record", {{"count", 2}, {"directory", "rec/none"}});
    ASSERT_TRUE(wait_until_busy());
    clock_now += FrameRecorder::k_stall_timeout + std::chrono::seconds(1);
    recorder->service();
    Json reply = read_reply();
    ASSERT_TRUE(reply.contains("error")) << reply.dump();
    EXPECT_EQ(reply["id"], idle);

    // The frame loop stops part-way through a recording.
    const int stalled = send("view.record", {{"count", 5}, {"directory", "rec/stall"}});
    ASSERT_TRUE(wait_until_busy());
    render_frame(*g);
    render_frame(*g);
    clock_now += FrameRecorder::k_stall_timeout + std::chrono::seconds(1);
    recorder->service();
    reply = read_reply();
    ASSERT_TRUE(reply.contains("error")) << reply.dump();
    EXPECT_EQ(reply["id"], stalled);
    EXPECT_NE(reply["error"]["message"].get<std::string>().find("no frame was rendered for"),
              std::string::npos)
        << reply.dump();
    EXPECT_FALSE(recorder->busy());

    // A later recording works.
    const int later = send("view.record", {{"count", 2}, {"directory", "rec/later"}});
    ASSERT_TRUE(wait_until_busy());
    reply = record_until_reply(*g, later, 8);
    ASSERT_TRUE(reply.contains("result")) << reply.dump();
    EXPECT_EQ(reply["result"]["files"].size(), 2U);
}

TEST_F(GpuViewRecord, ResizingTheViewMidRecordingEndsItWithAnError) {
    QUAT_REQUIRE_GPU(g);
    make_image(*g);
    const int id = send("view.record", {{"count", 4}, {"directory", "rec/resize"}});
    ASSERT_TRUE(wait_until_busy());
    render_frame(*g);
    reported_extent = {k_extent.width + 8, k_extent.height};
    const Json reply = record_until_reply(*g, id, 4);
    ASSERT_TRUE(reply.contains("error")) << reply.dump();
    EXPECT_NE(reply["error"]["message"].get<std::string>().find("resized"), std::string::npos)
        << reply.dump();
    EXPECT_FALSE(recorder->busy());
}

// ---- the gaps #573 listed ------------------------------------------------------------

// A recording the disk cannot hold is refused when it arms, before any file or
// copy, and the message says how much it needs. The query is asked about the
// nearest folder that exists (the directory is made by the first write).
TEST_F(GpuViewRecord, ARecordingThatDoesNotFitOnTheDiskIsRefusedWhenItArms) {
    QUAT_REQUIRE_GPU(g);
    make_image(*g);
    std::optional<std::uint64_t> free_bytes = 1000; // far below 3 frames
    fs::path                     asked;
    recorder = std::make_unique<FrameRecorder>(
        2, [this] { return clock_now; },
        [&](const fs::path& path) -> std::optional<std::uint64_t> {
            asked = path;
            return free_bytes;
        });
    const int id = send("view.record", {{"count", 3}, {"directory", "rec/a/b"}});
    ASSERT_TRUE(wait_until_busy());
    const Json reply = record_until_reply(*g, id, 4);
    ASSERT_TRUE(reply.contains("error")) << reply.dump();
    EXPECT_EQ(reply["error"]["code"], k_failed);
    const std::string message = reply["error"]["message"].get<std::string>();
    EXPECT_NE(message.find("are free"), std::string::npos) << message;
    EXPECT_NE(message.find("37x21"), std::string::npos) << message;
    EXPECT_NE(message.find("rec/a/b"), std::string::npos) << message;
    EXPECT_FALSE(recorder->busy());
    EXPECT_FALSE(fs::exists(root_.path() / "rec")) << "nothing was created";
    std::error_code ec;
    EXPECT_TRUE(fs::equivalent(asked, root_.path(), ec))
        << "asked about the nearest existing folder, got '" << asked.string() << "'";

    // Exactly enough space is accepted; the volume's size not being known is too.
    free_bytes = std::uint64_t{3} * (37 * 21 * 3 + 64);
    const int fits = send("view.record", {{"count", 3}, {"directory", "rec/fits"}});
    ASSERT_TRUE(wait_until_busy());
    EXPECT_TRUE(record_until_reply(*g, fits, 10).contains("result"));
    free_bytes.reset();
    const int unknown = send("view.record", {{"count", 1}, {"directory", "rec/unknown"}});
    ASSERT_TRUE(wait_until_busy());
    EXPECT_TRUE(record_until_reply(*g, unknown, 8).contains("result"));
}

// The readback understands 4-byte BGRA / RGBA texels; anything else is refused
// when the recording arms, and the recorder is free again.
TEST_F(GpuViewRecord, AFrameFormatTheReadbackCannotReadIsRefused) {
    QUAT_REQUIRE_GPU(g);
    make_image(*g);
    reported_format = VK_FORMAT_R16G16B16A16_SFLOAT;
    const int id = send("view.record", {{"count", 2}, {"directory", "rec/hdr"}});
    ASSERT_TRUE(wait_until_busy());
    const Json reply = record_until_reply(*g, id, 4);
    ASSERT_TRUE(reply.contains("error")) << reply.dump();
    EXPECT_EQ(reply["error"]["code"], k_failed);
    EXPECT_NE(reply["error"]["message"].get<std::string>().find("8-bit RGBA/BGRA"),
              std::string::npos)
        << reply.dump();
    EXPECT_FALSE(recorder->busy());
    EXPECT_FALSE(fs::exists(root_.path() / "rec")) << "nothing was written";

    // The same recorder records once the frames are readable again.
    reported_format = k_format;
    const int again = send("view.record", {{"count", 1}, {"directory", "rec/hdr"}});
    ASSERT_TRUE(wait_until_busy());
    EXPECT_TRUE(record_until_reply(*g, again, 8).contains("result"));
}

// A frame rendered for a screenshot's own camera is not a viewport frame: it is
// neither captured nor counted, so the recording's frames 0, 1, 2 are the
// viewport frames rendered 0, 3, 4 (RemoteBridge::record_capture passes
// ScreenshotCapture::renders_for_request()).
TEST_F(GpuViewRecord, FramesRenderedForAScreenshotCameraAreNotCaptured) {
    QUAT_REQUIRE_GPU(g);
    make_image(*g);
    const int id = send("view.record", {{"count", 3}, {"directory", "rec/skip"}, {"format", "ppm"}});
    ASSERT_TRUE(wait_until_busy());
    render_frame(*g); // frame 0: recorded
    renders_for_request = true;
    render_frame(*g); // frames 1, 2: a screenshot's own camera
    render_frame(*g);
    renders_for_request = false;
    const Json reply = record_until_reply(*g, id, 6); // frames 3, 4 complete it
    ASSERT_TRUE(reply.contains("result")) << reply.dump();
    const Json& r = reply["result"];
    EXPECT_EQ(r["first_frame"], 0);
    ASSERT_EQ(r["files"].size(), 3U);
    const std::string header = "P6\n37 21\n255\n";
    const std::uint64_t rendered[] = {0, 3, 4};
    for (std::size_t i = 0; i < 3; ++i) {
        const auto bytes = read_file(root_.path() / r["files"][i].get<std::string>());
        ASSERT_GT(bytes.size(), header.size());
        // Red is 10 + 30 * the number of the frame rendered.
        EXPECT_EQ(bytes[header.size()], static_cast<std::uint8_t>(10 + 30 * rendered[i]))
            << "file " << i << " holds the viewport frame rendered " << rendered[i];
    }
}

// A recording ended while a copy is still in flight (the slot's fence has not
// signalled): the buffer stays alive, the copy is collected by the frames that
// follow and its file is still written, and the recorder is free at once.
TEST_F(GpuViewRecord, AnAbortWithACopyInFlightKeepsItsBufferUntilCollected) {
    QUAT_REQUIRE_GPU(g);
    make_image(*g);
    const int id = send("view.record", {{"count", 4}, {"directory", "rec/abort"}, {"format", "ppm"}});
    ASSERT_TRUE(wait_until_busy());
    collect_slot = false;
    render_frame(*g); // frame 0: its copy is in flight in slot 0
    collect_slot = true;
    ASSERT_TRUE(recorder->cancel());
    const Json reply = read_reply();
    ASSERT_TRUE(reply.contains("error")) << reply.dump();
    EXPECT_EQ(reply["id"], id);
    EXPECT_NE(reply["error"]["message"].get<std::string>().find("cancelled"), std::string::npos)
        << reply.dump();
    EXPECT_FALSE(recorder->busy()) << "the next recording can start at once";

    // The fence signals later: the drained writer collects the copy and writes it.
    recorder->on_slot_complete(0);
    const fs::path file = root_.path() / "rec/abort/frame_00000.ppm";
    for (int i = 0; i < 2000 && !fs::exists(file); ++i) {
        recorder->service();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_TRUE(fs::exists(file)) << "the in-flight copy was written after the abort";
    for (int i = 0; i < 200; ++i) recorder->service(); // the drain is released
    // A new recording works alongside.
    const int next = send("view.record", {{"count", 1}, {"directory", "rec/next"}});
    ASSERT_TRUE(wait_until_busy());
    EXPECT_TRUE(record_until_reply(*g, next, 8).contains("result"));
}

// The last frame's file writes finish on worker threads: the frame loop must
// not join them. service() keeps returning while a write is still running, and
// the reply goes out from the first service() after it finished (#573).
TEST_F(GpuViewRecord, TheReplyWaitsForTheLastWriteWithoutBlockingTheFrameLoop) {
    QUAT_REQUIRE_GPU(g);
    make_image(*g);
    std::promise<void> release;
    std::shared_future<void> gate = release.get_future().share();
    std::atomic<bool> encoding{false};
    struct Release { // a failing assertion must not leave the worker blocked
        std::promise<void>& p;
        bool done = false;
        void now() { if (!done) { done = true; p.set_value(); } }
        ~Release() { now(); }
    } guard{release};
    recorder = std::make_unique<FrameRecorder>(
        2, [this] { return clock_now; }, FrameRecorder::FreeSpaceFn{},
        [gate, &encoding](VkExtent2D, bool, const std::uint8_t*)
            -> std::expected<std::vector<std::byte>, engine::core::Error> {
            encoding = true;
            gate.wait();
            return std::vector<std::byte>{std::byte{0x89}, std::byte{'P'}, std::byte{'N'},
                                          std::byte{'G'}};
        });
    const int id = send("view.record", {{"count", 1}, {"directory", "rec/slow"}});
    ASSERT_TRUE(wait_until_busy());
    render_frame(*g); // captures its only frame; the write blocks on the gate
    for (int i = 0; i < 2000 && !encoding; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    ASSERT_TRUE(encoding) << "the write started";
    // These return at once although the file is still being written.
    for (int i = 0; i < 5; ++i) {
        recorder->service();
        server->poll();
    }
    EXPECT_FALSE(try_read().has_value()) << "no reply before the file is written";
    EXPECT_TRUE(recorder->busy());

    guard.now();
    Json reply = nullptr;
    for (int i = 0; i < 4000 && reply.is_null(); ++i) {
        recorder->service();
        if (auto r = try_read()) reply = *r;
        else std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(reply.is_object() && reply.contains("result")) << reply.dump();
    EXPECT_EQ(reply["id"], id);
    EXPECT_EQ(reply["result"]["files"].size(), 1U);
    EXPECT_TRUE(fs::exists(root_.path() / "rec/slow/frame_00000.png"));
    EXPECT_FALSE(recorder->busy());
}

// Confinement holds when the files are written, not only when the request is
// read: a directory swapped for a symlink in between, and a symlink already in
// the directory, are never followed out of the project root.
TEST_F(GpuViewRecord, FilesAreNeverWrittenThroughASymlinkOutOfTheRoot) {
    QUAT_REQUIRE_GPU(g);
    make_image(*g);
    const quat::test::TempDir outside("view-record-outside");
    std::error_code           ec;
    fs::create_directories(root_.path() / "rec", ec);

    // 1. The directory is swapped for a link to the outside after the request.
    const int swapped = send("view.record", {{"count", 2}, {"directory", "rec/swap"}});
    ASSERT_TRUE(wait_until_busy());
    fs::create_directory_symlink(outside.path(), root_.path() / "rec" / "swap", ec);
    if (ec) GTEST_SKIP() << "cannot create symlinks here: " << ec.message();
    Json reply = record_until_reply(*g, swapped, 12);
    ASSERT_TRUE(reply.contains("error")) << reply.dump();
    EXPECT_EQ(reply["error"]["code"], k_failed);
    EXPECT_TRUE(fs::is_empty(outside.path())) << "nothing was written outside the root";
    EXPECT_FALSE(recorder->busy());

    // 2. A link already at a file's name is replaced, not written through.
    const fs::path victim = outside.path() / "victim.txt";
    {
        std::ofstream out(victim);
        out << "keep";
    }
    fs::create_directories(root_.path() / "rec" / "real", ec);
    fs::create_symlink(victim, root_.path() / "rec" / "real" / "frame_00000.png", ec);
    ASSERT_FALSE(ec) << ec.message();
    const int linked = send("view.record", {{"count", 1}, {"directory", "rec/real"}});
    ASSERT_TRUE(wait_until_busy());
    reply = record_until_reply(*g, linked, 8);
    ASSERT_TRUE(reply.contains("result")) << reply.dump();
    EXPECT_EQ(read_file(victim), (std::vector<std::uint8_t>{'k', 'e', 'e', 'p'}))
        << "the file the link pointed at is untouched";
    EXPECT_FALSE(fs::is_symlink(root_.path() / "rec" / "real" / "frame_00000.png"));
    EXPECT_GT(fs::file_size(root_.path() / "rec" / "real" / "frame_00000.png"), 8U);
}

} // namespace
