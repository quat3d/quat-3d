// Frame-sequence capture (capture_sequence.hpp): the strict parse of
// QUAT_SCREENSHOT_SEQUENCE + the QUAT_SCREENSHOT pattern, how AppConfig turns
// them into a bounded run, and (GPU) the writer's ring: a 3-frame sequence
// writes three correctly named files, and frame k is byte-identical to what
// the single capture of frame k writes.

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "app/app_config.hpp"
#include "app/capture_sequence.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/offscreen_present_target.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/scoped_env.hpp"
#include "support/temp_dir.hpp"

namespace {

using quat::app::CaptureSequence;
using quat::app::CaptureSequenceWriter;
using quat::test::ScopedEnv;

[[nodiscard]] std::filesystem::path pattern(const char* text) {
    return engine::core::path_from_utf8(text);
}

TEST(CaptureSequenceParse, InclusiveRangeAndFileNames) {
    auto seq = CaptureSequence::parse("60:179", pattern("out/frame_%05d.ppm"));
    ASSERT_OK(seq);
    EXPECT_EQ(seq->first(), 60U);
    EXPECT_EQ(seq->last(), 179U);
    EXPECT_EQ(seq->count(), 120U);
    EXPECT_FALSE(seq->contains(59));
    EXPECT_TRUE(seq->contains(60));
    EXPECT_TRUE(seq->contains(179));
    EXPECT_FALSE(seq->contains(180));
    // The frame index (not its position in the range) numbers the file.
    EXPECT_EQ(engine::core::path_to_generic_utf8(seq->path_for(60)), "out/frame_00060.ppm");
    EXPECT_EQ(engine::core::path_to_generic_utf8(seq->path_for(179)), "out/frame_00179.ppm");
}

TEST(CaptureSequenceParse, SingleFrameAndWidthsAndWiderNumbers) {
    auto one = CaptureSequence::parse("7:7", pattern("a/%03d.ppm"));
    ASSERT_OK(one);
    EXPECT_EQ(one->count(), 1U);
    EXPECT_EQ(engine::core::path_to_generic_utf8(one->path_for(7)), "a/007.ppm");
    auto wide = CaptureSequence::parse("999:1001", pattern("f%01d"));
    ASSERT_OK(wide);
    EXPECT_EQ(engine::core::path_to_generic_utf8(wide->path_for(1001)), "f1001"); // grows
}

TEST(CaptureSequenceParse, MaximumCountIsAccepted) {
    EXPECT_OK(CaptureSequence::parse("0:3599", pattern("f_%04d.ppm")));
    EXPECT_OK(CaptureSequence::parse("100:3699", pattern("f_%04d.ppm")));
}

TEST(CaptureSequenceParse, RangeErrorsNameTheProblem) {
    const auto p = pattern("f_%05d.ppm");
    struct Case {
        const char* range;
        const char* expect; // a substring of the message
    };
    for (const Case& c : {
             Case{"", "expected <first>:<last>"},
             Case{"10", "expected <first>:<last>"},
             Case{":10", "first frame is missing"},
             Case{"10:", "last frame is missing"},
             Case{"-1:5", "'-1' is not a whole number"},
             Case{"1:x", "'x' is not a whole number"},
             Case{"1.5:3", "'1.5' is not a whole number"},
             Case{" 1:3", "' 1' is not a whole number"},
             Case{"1:2:3", "'2:3' is not a whole number"},
             Case{"10:9", "last frame 9 is before the first frame 10"},
             Case{"0:3600", "3601 frames is more than the limit of 3600"},
             Case{"5:99999999999999999999", "above the limit"},
             Case{"1000000001:1000000001", "above the limit"},
         }) {
        const auto seq = CaptureSequence::parse(c.range, p);
        ASSERT_FALSE(seq.has_value()) << c.range;
        EXPECT_NE(seq.error().message.find(c.expect), std::string::npos)
            << c.range << ": " << seq.error().message;
    }
}

TEST(CaptureSequenceParse, PatternErrorsNameTheProblem) {
    struct Case {
        const char* pattern;
        const char* expect;
    };
    for (const Case& c : {
             Case{"", "file-name pattern"},
             Case{"out/", "file-name pattern"},
             Case{"out/frame.ppm", "exactly one %0<N>d"},
             Case{"out/frame_%d.ppm", "%0<N>d with N from 1 to 9"},
             Case{"out/frame_%5d.ppm", "%0<N>d with N from 1 to 9"},
             Case{"out/frame_%00d.ppm", "%0<N>d with N from 1 to 9"},
             Case{"out/frame_%05x.ppm", "%0<N>d with N from 1 to 9"},
             Case{"out/frame_%05", "%0<N>d with N from 1 to 9"},
             Case{"out/frame_%05d_%03d.ppm", "only one %"},
             Case{"out/%%_%05d.ppm", "%0<N>d with N from 1 to 9"},
             Case{"out_%02d/frame.ppm", "not in a directory name"},
         }) {
        const auto seq = CaptureSequence::parse("0:2", pattern(c.pattern));
        ASSERT_FALSE(seq.has_value()) << c.pattern;
        EXPECT_NE(seq.error().message.find(c.expect), std::string::npos)
            << c.pattern << ": " << seq.error().message;
    }
}

// A pattern in an existing directory (config checks the directory exists).
[[nodiscard]] std::string pattern_in(const quat::test::TempDir& dir) {
    return engine::core::path_to_utf8(dir.path() / "frame_%05d.ppm");
}

TEST(CaptureSequenceConfig, SequenceBoundsTheRunAndSetsTheCaptureDefaults) {
    const quat::test::TempDir dir("capture-sequence-config");
    const ScopedEnv shot("QUAT_SCREENSHOT", pattern_in(dir).c_str());
    const ScopedEnv range("QUAT_SCREENSHOT_SEQUENCE", "60:179");
    const ScopedEnv frames("QUAT_MAX_FRAMES", nullptr);
    const ScopedEnv dt("QUAT_FIXED_DT", nullptr);
    const auto config = quat::app::app_config_from_environment();
    EXPECT_EQ(config.config_error, "");
    ASSERT_TRUE(config.screenshot_sequence.has_value());
    EXPECT_EQ(config.max_frames, 180U); // the run ends after the last frame
    ASSERT_TRUE(config.fixed_dt.has_value()); // a capture run: reproducible
    EXPECT_FLOAT_EQ(*config.fixed_dt, 1.0F / 60.0F);
    EXPECT_TRUE(config.settle_exposure);
}

TEST(CaptureSequenceConfig, MatchingMaxFramesIsAccepted) {
    const quat::test::TempDir dir("capture-sequence-config");
    const ScopedEnv shot("QUAT_SCREENSHOT", pattern_in(dir).c_str());
    const ScopedEnv range("QUAT_SCREENSHOT_SEQUENCE", "0:2");
    const ScopedEnv frames("QUAT_MAX_FRAMES", "3");
    const auto config = quat::app::app_config_from_environment();
    EXPECT_EQ(config.config_error, "");
    EXPECT_EQ(config.max_frames, 3U);
}

TEST(CaptureSequenceConfig, BadRequestsStopTheRun) {
    const ScopedEnv frames("QUAT_MAX_FRAMES", nullptr);
    {
        const ScopedEnv shot("QUAT_SCREENSHOT", nullptr);
        const ScopedEnv range("QUAT_SCREENSHOT_SEQUENCE", "0:2");
        const auto config = quat::app::app_config_from_environment();
        EXPECT_NE(config.config_error.find("needs QUAT_SCREENSHOT"), std::string::npos);
        EXPECT_FALSE(config.screenshot_sequence.has_value());
    }
    {
        const ScopedEnv shot("QUAT_SCREENSHOT", "out/frame.ppm");
        const ScopedEnv range("QUAT_SCREENSHOT_SEQUENCE", "0:2");
        const auto config = quat::app::app_config_from_environment();
        EXPECT_NE(config.config_error.find("exactly one %0<N>d"), std::string::npos);
    }
    {
        const quat::test::TempDir dir("capture-sequence-config");
        const ScopedEnv shot("QUAT_SCREENSHOT", pattern_in(dir).c_str());
        const ScopedEnv range("QUAT_SCREENSHOT_SEQUENCE", "0:2");
        const ScopedEnv conflicting("QUAT_MAX_FRAMES", "10");
        const auto config = quat::app::app_config_from_environment();
        EXPECT_NE(config.config_error.find("conflicts"), std::string::npos);
        EXPECT_NE(config.config_error.find("needs 3"), std::string::npos);
    }
}

TEST(CaptureSequenceConfig, MissingDirectoryStopsTheRunAtOnce) {
    const quat::test::TempDir dir("capture-sequence-config");
    const std::string pattern = engine::core::path_to_utf8(dir.path() / "no_such_dir" /
                                                           "frame_%05d.ppm");
    const ScopedEnv shot("QUAT_SCREENSHOT", pattern.c_str());
    const ScopedEnv range("QUAT_SCREENSHOT_SEQUENCE", "0:2");
    const ScopedEnv frames("QUAT_MAX_FRAMES", nullptr);
    const auto config = quat::app::app_config_from_environment();
    EXPECT_NE(config.config_error.find("no_such_dir' does not exist"), std::string::npos)
        << config.config_error;
    EXPECT_FALSE(config.screenshot_sequence.has_value());
}

TEST(CaptureSequenceConfig, WithoutASequenceNothingChanges) {
    const ScopedEnv shot("QUAT_SCREENSHOT", "out/final.ppm");
    const ScopedEnv range("QUAT_SCREENSHOT_SEQUENCE", nullptr);
    const ScopedEnv frames("QUAT_MAX_FRAMES", "24");
    const auto config = quat::app::app_config_from_environment();
    EXPECT_EQ(config.config_error, "");
    EXPECT_FALSE(config.screenshot_sequence.has_value());
    EXPECT_EQ(config.max_frames, 24U);
}

// ---- GPU: the writer's ring against the single capture --------------------------

constexpr VkFormat    k_format = VK_FORMAT_B8G8R8A8_UNORM; // the swapchain's usual
constexpr VkExtent2D  k_extent{37, 21};                    // odd: no accidental padding
constexpr std::uint32_t k_slots = 2;                       // frames in flight

[[nodiscard]] std::vector<std::uint8_t> read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// The colour frame k clears to: a fixed-dt "scene" is a function of the frame
// index alone, as it is in a QUAT_FIXED_DT run.
[[nodiscard]] VkClearColorValue frame_color(std::uint64_t k) {
    const auto v = static_cast<float>(40 * k + 10) / 255.0F;
    return {{v, 1.0F - v, 128.0F / 255.0F, 1.0F}};
}

// Renders and captures frames the way FrameRenderer does: two slots, a command
// buffer and a fence each; a slot's fence is waited before it is recorded
// again, and `capture(cmd, slot, frame, source)` adds the copy to the frame.
class MiniFrameLoop {
public:
    // Renders into a ring of images the caller owns (a present target's), each
    // left in `layout` as the frame ends, as the frame loop leaves them.
    MiniFrameLoop(quat::test::GpuContext& g, std::span<const VkImage> ring, VkFormat format,
                  VkImageLayout layout)
        : MiniFrameLoop(g) {
        owned_.reset();
        ring_.assign(ring.begin(), ring.end());
        format_ = format;
        layout_ = layout;
        used_.assign(ring_.size(), false);
    }
    explicit MiniFrameLoop(quat::test::GpuContext& g) : g_(g) {
        VkCommandPoolCreateInfo pool_info{};
        pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pool_info.queueFamilyIndex = g.device.queue_families().graphics;
        EXPECT_EQ(vkCreateCommandPool(g.device.handle(), &pool_info, nullptr, &pool_), VK_SUCCESS);
        VkCommandBufferAllocateInfo alloc{};
        alloc.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        alloc.commandPool = pool_;
        alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        alloc.commandBufferCount = k_slots;
        EXPECT_EQ(vkAllocateCommandBuffers(g.device.handle(), &alloc, cmds_.data()), VK_SUCCESS);
        for (VkFence& f : fences_) {
            VkFenceCreateInfo fi{};
            fi.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
            fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
            EXPECT_EQ(vkCreateFence(g.device.handle(), &fi, nullptr, &f), VK_SUCCESS);
        }
        auto image = g.allocator.create_image(
            k_format, k_extent,
            VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        EXPECT_OK(image);
        if (image) {
            owned_ = std::move(*image);
            ring_ = {owned_->handle()};
            used_ = {false};
        }
    }
    ~MiniFrameLoop() {
        wait_all();
        for (const VkFence f : fences_) vkDestroyFence(g_.device.handle(), f, nullptr);
        vkDestroyCommandPool(g_.device.handle(), pool_, nullptr);
    }
    MiniFrameLoop(const MiniFrameLoop&) = delete;
    MiniFrameLoop& operator=(const MiniFrameLoop&) = delete;

    // Frame k's image, as the frame leaves it.
    [[nodiscard]] quat::app::ReadbackSource source(std::uint64_t k) const {
        return {ring_[k % ring_.size()], format_, k_extent, layout_,
                VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT};
    }
    // Waits the slot of frame k (the frame loop's wait_for_slot) and returns it.
    std::uint32_t begin(std::uint64_t k) {
        const auto slot = static_cast<std::uint32_t>(k % k_slots);
        EXPECT_EQ(vkWaitForFences(g_.device.handle(), 1, &fences_[slot], VK_TRUE, ~0ULL),
                  VK_SUCCESS);
        return slot;
    }
    // Clears the image to frame k's colour, lets `capture` add its copy, and
    // submits on the slot's fence.
    template <typename Capture>
    void render(std::uint64_t k, std::uint32_t slot, Capture&& capture) {
        VkCommandBuffer cmd = cmds_[slot];
        vkResetCommandBuffer(cmd, 0);
        VkCommandBufferBeginInfo begin_info{};
        begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        vkBeginCommandBuffer(cmd, &begin_info);
        VkImageMemoryBarrier2 to_dst{};
        to_dst.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        to_dst.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        to_dst.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT;
        to_dst.dstStageMask = VK_PIPELINE_STAGE_2_CLEAR_BIT;
        to_dst.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        const std::size_t index = k % ring_.size();
        const VkImage     image = ring_[index];
        to_dst.oldLayout = used_[index] ? layout_ : VK_IMAGE_LAYOUT_UNDEFINED;
        used_[index] = true;
        to_dst.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        to_dst.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        to_dst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        to_dst.image = image;
        to_dst.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.imageMemoryBarrierCount = 1;
        dep.pImageMemoryBarriers = &to_dst;
        vkCmdPipelineBarrier2(cmd, &dep);
        const VkClearColorValue color = frame_color(k);
        const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color, 1, &range);
        // The frame ends in its layout (what the graph leaves a present image in).
        VkImageMemoryBarrier2 to_end = to_dst;
        to_end.srcStageMask = VK_PIPELINE_STAGE_2_CLEAR_BIT;
        to_end.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        to_end.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        to_end.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT;
        to_end.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        to_end.newLayout = layout_;
        dep.pImageMemoryBarriers = &to_end;
        vkCmdPipelineBarrier2(cmd, &dep);
        capture(cmd, slot);
        EXPECT_EQ(vkEndCommandBuffer(cmd), VK_SUCCESS);

        VkCommandBufferSubmitInfo cmd_info{};
        cmd_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
        cmd_info.commandBuffer = cmd;
        VkSubmitInfo2 submit{};
        submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
        submit.commandBufferInfoCount = 1;
        submit.pCommandBufferInfos = &cmd_info;
        EXPECT_EQ(vkResetFences(g_.device.handle(), 1, &fences_[slot]), VK_SUCCESS);
        EXPECT_EQ(vkQueueSubmit2(g_.device.graphics_queue(), 1, &submit, fences_[slot]),
                  VK_SUCCESS);
    }
    void wait_all() {
        vkWaitForFences(g_.device.handle(), k_slots, fences_.data(), VK_TRUE, ~0ULL);
    }

private:
    quat::test::GpuContext&             g_;
    VkCommandPool                       pool_ = VK_NULL_HANDLE;
    std::array<VkCommandBuffer, k_slots> cmds_{};
    std::array<VkFence, k_slots>        fences_{};
    std::optional<engine::rhi::GpuImage> owned_;
    std::vector<VkImage>                ring_;
    std::vector<bool>                   used_;
    VkFormat                            format_ = k_format;
    VkImageLayout                       layout_ = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
};

// What a PPM of frame k must hold: header + every pixel's RGB.
[[nodiscard]] std::vector<std::uint8_t> expected_ppm(std::uint64_t k) {
    const VkClearColorValue c = frame_color(k);
    const auto byte = [](float v) { return static_cast<std::uint8_t>(v * 255.0F + 0.5F); };
    const std::string       header = "P6\n37 21\n255\n";
    std::vector<std::uint8_t> out(header.begin(), header.end());
    for (std::uint32_t i = 0; i < k_extent.width * k_extent.height; ++i) {
        out.push_back(byte(c.float32[0]));
        out.push_back(byte(c.float32[1]));
        out.push_back(byte(c.float32[2]));
    }
    return out;
}

TEST(GpuCaptureSequence, ThreeFramesWriteThreeNamedFilesAndFrame2MatchesTheSingleCapture) {
    QUAT_REQUIRE_GPU(g);
    const quat::test::TempDir dir("capture-sequence");

    // The sequence: frames 0..2, two slots, so slot 0 is reused by frame 2.
    auto seq = CaptureSequence::parse("0:2", dir.path() / "frame_%05d.ppm");
    ASSERT_OK(seq);
    {
        MiniFrameLoop      loop(*g);
        CaptureSequenceWriter writer(*seq, k_slots);
        for (std::uint64_t k = 0; k < 3; ++k) {
            const std::uint32_t slot = loop.begin(k);
            writer.on_slot_complete(slot); // the slot's earlier capture has landed
            loop.render(k, slot, [&](VkCommandBuffer cmd, std::uint32_t s) {
                EXPECT_TRUE(writer.record(cmd, s, k, loop.source(k), g->allocator));
            });
        }
        loop.wait_all();
        writer.flush();
        EXPECT_EQ(writer.written(), 3U);
        EXPECT_EQ(writer.failed(), 0U);
    }

    // The single capture of frame 2: what QUAT_MAX_FRAMES=3 + QUAT_SCREENSHOT
    // does (record_readback_copy, then write_ppm once the frame finished).
    const std::filesystem::path single = dir.path() / "single.ppm";
    {
        MiniFrameLoop loop(*g);
        engine::rhi::GpuBuffer buffer = quat::app::create_readback_buffer(g->allocator, k_extent);
        ASSERT_NE(buffer.mapped(), nullptr);
        for (std::uint64_t k = 0; k < 3; ++k) {
            const std::uint32_t slot = loop.begin(k);
            loop.render(k, slot, [&](VkCommandBuffer cmd, std::uint32_t) {
                if (k == 2) quat::app::record_readback_copy(cmd, loop.source(k), buffer.handle());
            });
        }
        loop.wait_all();
        ASSERT_OK(buffer.invalidate_mapped());
        ASSERT_OK(quat::app::write_ppm(single, k_extent, quat::app::is_bgra(k_format),
                                       static_cast<const std::uint8_t*>(buffer.mapped())));
    }

    for (std::uint64_t k = 0; k < 3; ++k) {
        const std::filesystem::path file = dir.path() / ("frame_0000" + std::to_string(k) + ".ppm");
        ASSERT_TRUE(std::filesystem::is_regular_file(file)) << file;
        EXPECT_EQ(read_file(file), expected_ppm(k)) << "frame " << k;
    }
    EXPECT_FALSE(std::filesystem::exists(dir.path() / "frame_00003.ppm"));
    // Frame 2 of the sequence is the single capture of frame 2, byte for byte.
    const std::vector<std::uint8_t> single_bytes = read_file(single);
    ASSERT_FALSE(single_bytes.empty());
    EXPECT_EQ(read_file(dir.path() / "frame_00002.ppm"), single_bytes);
}

// QUAT_HEADLESS=1 (S11.3): frames render into an offscreen present target's
// ring and leave it in TRANSFER_SRC, with no swapchain at all. The sequence
// captures from that ring exactly as from a window's.
TEST(GpuCaptureSequence, HeadlessPresentTargetRingWritesTheSequence) {
    QUAT_REQUIRE_GPU(g);
    const quat::test::TempDir dir("capture-sequence-headless");
    auto target = engine::rhi::OffscreenPresentTarget::create(
        g->device, g->allocator, k_extent,
        {.image_count = k_slots, .mutable_format = false, .format = k_format});
    ASSERT_OK(target);
    ASSERT_EQ(target->images().size(), k_slots);
    ASSERT_EQ(target->format(), k_format);
    ASSERT_EQ(target->extent().width, k_extent.width);
    auto seq = CaptureSequence::parse("0:2", dir.path() / "h_%05d.ppm");
    ASSERT_OK(seq);
    {
        MiniFrameLoop loop(*g, target->images(), target->format(), target->present_layout());
        CaptureSequenceWriter writer(*seq, k_slots);
        for (std::uint64_t k = 0; k < 3; ++k) {
            const std::uint32_t slot = loop.begin(k);
            writer.on_slot_complete(slot);
            loop.render(k, slot, [&](VkCommandBuffer cmd, std::uint32_t s) {
                EXPECT_TRUE(writer.record(cmd, s, k, loop.source(k), g->allocator));
            });
        }
        loop.wait_all();
        writer.flush();
        EXPECT_EQ(writer.written(), 3U);
        EXPECT_EQ(writer.failed(), 0U);
    }
    for (std::uint64_t k = 0; k < 3; ++k) {
        EXPECT_EQ(read_file(dir.path() / ("h_0000" + std::to_string(k) + ".ppm")), expected_ppm(k))
            << "frame " << k;
    }
}

// A directory that vanishes (or cannot be written) mid-run is counted, and the
// run exits non-zero on it (Application::run).
TEST(GpuCaptureSequence, UnwritableFilesAreCountedAsFailed) {
    QUAT_REQUIRE_GPU(g);
    const quat::test::TempDir dir("capture-sequence-unwritable");
    auto seq = CaptureSequence::parse("0:1", dir.path() / "gone" / "f_%02d.ppm"); // never created
    ASSERT_OK(seq);
    MiniFrameLoop         loop(*g);
    CaptureSequenceWriter writer(*seq, k_slots);
    for (std::uint64_t k = 0; k < 2; ++k) {
        const std::uint32_t slot = loop.begin(k);
        writer.on_slot_complete(slot);
        loop.render(k, slot, [&](VkCommandBuffer cmd, std::uint32_t s) {
            EXPECT_TRUE(writer.record(cmd, s, k, loop.source(k), g->allocator));
        });
    }
    loop.wait_all();
    writer.flush();
    EXPECT_EQ(writer.written(), 0U);
    EXPECT_EQ(writer.failed(), 2U);
}

TEST(GpuCaptureSequence, FramesOutsideTheRangeAreNotCaptured) {
    QUAT_REQUIRE_GPU(g);
    const quat::test::TempDir dir("capture-sequence-range");
    auto seq = CaptureSequence::parse("1:2", dir.path() / "f_%02d.ppm");
    ASSERT_OK(seq);
    {
        MiniFrameLoop      loop(*g);
        CaptureSequenceWriter writer(*seq, k_slots);
        for (std::uint64_t k = 0; k < 4; ++k) {
            const std::uint32_t slot = loop.begin(k);
            writer.on_slot_complete(slot);
            loop.render(k, slot, [&](VkCommandBuffer cmd, std::uint32_t s) {
                EXPECT_EQ(writer.record(cmd, s, k, loop.source(k), g->allocator), k == 1 || k == 2)
                    << k;
            });
        }
        loop.wait_all();
        writer.flush();
        EXPECT_EQ(writer.written(), 2U);
    }
    EXPECT_FALSE(std::filesystem::exists(dir.path() / "f_00.ppm"));
    EXPECT_EQ(read_file(dir.path() / "f_01.ppm"), expected_ppm(1));
    EXPECT_EQ(read_file(dir.path() / "f_02.ppm"), expected_ppm(2));
    EXPECT_FALSE(std::filesystem::exists(dir.path() / "f_03.ppm"));
}

} // namespace
