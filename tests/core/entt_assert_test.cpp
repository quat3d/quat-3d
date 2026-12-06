// entt's asserts stay active in ENGINE_ENTT_ASSERTS builds (#629): a child
// engine_tests process misuses the registry on purpose (a second emplace of a
// component the entity already has: what #620 did, silently, in a release
// build); the parent expects it to abort with entt's message. Skipped in
// builds without the option, where that misuse is undefined behaviour.

#include <chrono>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>

#include "engine/core/child_process.hpp"
#include "engine/core/env.hpp"
#include "support/scoped_env.hpp"

namespace {

using namespace std::chrono_literals;
namespace core = engine::core;

constexpr const char* k_misuse_env = "QUAT_TEST_ENTT_MISUSE";

struct Thing {
    int value = 0;
};

// The misuse the parent provokes. Skipped unless the parent asked.
TEST(EnttAssertSelfTest, EmplacesTwice) {
    if (!core::env_utf8(k_misuse_env)) GTEST_SKIP() << "run by EnttAsserts.*";
    entt::registry registry;
    const entt::entity e = registry.create();
    registry.emplace<Thing>(e, 1);
    registry.emplace<Thing>(e, 2); // aborts here with ENGINE_ENTT_ASSERTS
    FAIL() << "the second emplace did not abort";
}

TEST(EnttAsserts, AMisuseAbortsWithEnttsMessage) {
#if !defined(ENGINE_ENTT_ASSERTS)
    GTEST_SKIP() << "built without ENGINE_ENTT_ASSERTS";
#else
    const std::optional<std::filesystem::path> self = core::current_executable_path();
    ASSERT_TRUE(self.has_value());
    const quat::test::ScopedEnv misuse(k_misuse_env, "1");
    const std::vector<std::string> args{"--gtest_filter=EnttAssertSelfTest.EmplacesTwice", "--gtest_brief=1",
                                        "--gtest_catch_exceptions=0"};
    core::ProcessOptions options;
    options.timeout = 60s;
    auto result = core::run_process(*self, args, options);
    ASSERT_TRUE(result.has_value());
    EXPECT_FALSE(result->succeeded()) << result->output;
    EXPECT_NE(result->output.find("ENTT_ASSERT failed"), std::string::npos) << result->output;
    EXPECT_NE(result->output.find("Slot not available"), std::string::npos)
        << "entt's own message names the misuse: " << result->output;
#endif
}

} // namespace
