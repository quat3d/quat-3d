// Issue #110: one-time submits (uploads, bakes) report a lost device as such,
// so a bake that fails because a shader took the GPU down says so.

#include <string>

#include <gtest/gtest.h>

#include "engine/rhi/queue_submit.hpp"

namespace {

using engine::rhi::queue_error_message;

TEST(QueueSubmit, DeviceLossIsNamedInTheError) {
    const std::string m = queue_error_message("ibl", "vkQueueWaitIdle", VK_ERROR_DEVICE_LOST);
    EXPECT_EQ(m, "ibl: GPU device lost (vkQueueWaitIdle returned -4)");
}

TEST(QueueSubmit, OtherFailuresNameTheCallAndResult) {
    const std::string m =
        queue_error_message("one-time commands", "vkQueueSubmit2", VK_ERROR_OUT_OF_DEVICE_MEMORY);
    EXPECT_EQ(m, "one-time commands: vkQueueSubmit2 failed (-2)");
    EXPECT_EQ(m.find("device lost"), std::string::npos);
}

} // namespace
