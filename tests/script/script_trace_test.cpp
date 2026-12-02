// Script output tagged with its entity, and a stopped script as an event
// (#330): print lines and the error line carry the instance's entity
// (debug.log {entity}, debug.trace), and the error is noted to the scene's
// change log as script_error pointing at the line that says why.

#include <cstdint>

#include "engine/core/event_ring.hpp"
#include "engine/core/log.hpp"
#include "engine/scene/scene_changes.hpp"
#include "script/script_fixture.hpp"

namespace quat::test {
namespace {

namespace core = engine::core;

TEST_F(ScriptTest, OutputAndErrorsCarryTheEntity) {
    write("noisy.lua", R"(
        function on_start(self) print("hello from noisy") end
        function on_update(self, dt) error("boom") end
    )");
    const entt::entity e = scripted("noisy", "noisy.lua");
    const auto id = static_cast<std::uint32_t>(entt::to_integral(e));
    const std::uint64_t mark = core::log_ring().last_seq();
    start();
    frames(2);

    core::LogQuery q;
    q.since_seq = mark;
    q.entity = id;
    const core::LogQueryResult lines = core::log_ring().query(q);
    ASSERT_EQ(lines.lines.size(), 2U);
    EXPECT_NE(lines.lines[0].message.find("hello from noisy"), std::string::npos);
    EXPECT_EQ(lines.lines[1].level, core::LogLevel::error);
    EXPECT_NE(lines.lines[1].message.find("boom"), std::string::npos);

    core::EventRing ring;
    (void)engine::scene::change_log(scene.registry())->flush(ring, 0.0);
    int errors = 0;
    for (const core::Event& ev : ring.query(0, 64).events) {
        if (ev.kind != core::EventKind::script_error) continue;
        ++errors;
        EXPECT_EQ(ev.entity_a, id);
        EXPECT_EQ(ev.components, lines.lines[1].seq) << "points at the error line";
    }
    EXPECT_EQ(errors, 1);
}

} // namespace
} // namespace quat::test
