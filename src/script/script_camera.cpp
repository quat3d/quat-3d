// ScriptRuntime::camera_hook (G15.2): a follow rig's per-frame Lua hook,
// `on_camera(self, dt, pose)` — see include/engine/script/script_runtime.hpp
// and docs/scripting.md ("Cameras").

#include "engine/script/script_runtime.hpp"

#include "runtime_impl.hpp"

namespace engine::script {

bool ScriptRuntime::camera_hook(entt::entity camera, float dt, scene::FollowPose& pose) {
    detail::Session* s = impl_->session.get();
    if (s == nullptr || s->vm == nullptr) return false;
    detail::Instance* inst = s->find(camera);
    if (inst == nullptr || !inst->started || inst->failed) return false;
    // Raw lookups, as invoke() does: no script metamethod runs unprotected.
    sol::object fn = inst->self.raw_get<sol::object>("on_camera");
    if (fn.get_type() == sol::type::lua_nil) fn = inst->module.raw_get<sol::object>("on_camera");
    if (fn.get_type() != sol::type::function) return false;
    // The handle is made once per session; every call reuses it.
    if (!s->camera_pose_ref.valid()) {
        s->camera_pose_ref = sol::make_object(s->vm->state(), &s->camera_pose);
    }
    s->camera_pose = pose;
    // Input reads see the last update's sample, as on_update did.
    if (s->ctx.action_service != nullptr) s->ctx.action_sample = &s->update_sample;
    impl_->invoke(*inst, "on_camera", dt, s->camera_pose_ref);
    if (inst->failed) return false;
    pose = s->camera_pose;
    return true;
}

} // namespace engine::script
