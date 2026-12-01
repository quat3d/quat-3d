// G15.2: the application takes a follow rig's cut (a snap) to restart
// temporal history, only when that rig drives the view (app/follow_rigs.hpp).

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>

#include "app/follow_rigs.hpp"
#include "engine/scene/follow_rig.hpp"

namespace quat::test {
namespace {

using engine::scene::FollowRig;

TEST(FollowRigCut, TakenOnceAndOnlyForTheViewCamera) {
    entt::registry r;
    const entt::entity view = r.create();
    const entt::entity other = r.create();
    r.emplace<FollowRig>(view).state.cut = true;
    r.emplace<FollowRig>(other).state.cut = true;
    EXPECT_FALSE(app::take_follow_cut(r, entt::null)) << "the fly camera has the view";
    EXPECT_FALSE(r.get<FollowRig>(view).state.cut) << "taken anyway: an old cut never fires later";

    r.get<FollowRig>(other).state.cut = true;
    EXPECT_FALSE(app::take_follow_cut(r, view)) << "another rig's cut is not the view's";
    r.get<FollowRig>(view).state.cut = true;
    EXPECT_TRUE(app::take_follow_cut(r, view));
    EXPECT_FALSE(app::take_follow_cut(r, view)) << "once";
}

} // namespace
} // namespace quat::test
