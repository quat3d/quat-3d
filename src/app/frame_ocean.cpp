// The FFT ocean in the frame (ROADMAP R16.1): its simulation after the wind
// field, and its surface over the atmospherics composite with the foam
// floating hulls leave (R16.3). See frame_renderer.hpp.

#include <cmath>
#include <cstdio>

#include "app/frame_renderer.hpp"
#include "engine/scene/scene.hpp"
#include "engine/water/ocean_spectrum.hpp"
#include "engine/water/wake_foam.hpp"

namespace quat::app {

std::optional<engine::renderer::OceanSimOutput>
FrameRenderer::add_ocean_simulation(engine::rhi::RenderGraph& graph, const FrameScene& fs) {
    if (!fs.ocean) {
        ocean_time_s_.reset();
        ocean_dt_ = 0.0F;
        if (ocean_wake_) ocean_wake_->reset(); // a later ocean starts without this one's foam
        return std::nullopt;
    }
    if (!ocean_sim_) {
        auto sim = engine::renderer::OceanSimPass::create(*device_, *allocator_, *pipeline_cache_, shader_dir_);
        if (!sim) {
            std::fprintf(stderr, "[warn] ocean simulation unavailable: %s\n", sim.error().message.c_str());
            return std::nullopt;
        }
        ocean_sim_.emplace(std::move(*sim));
    }
    const engine::scene::OceanFrame& o = *fs.ocean;
    // Foam decays over the wave time that passed (the clock wraps at the
    // repeat period; a backwards step is a reset).
    float dt = 0.0F;
    if (ocean_time_s_) {
        double d = o.time_s - *ocean_time_s_;
        if (d < -0.5 * engine::water::k_ocean_repeat_s) d += engine::water::k_ocean_repeat_s;
        dt = d > 0.0 ? static_cast<float>(std::min(d, 1.0)) : 0.0F;
        // The clock went back (a scene load, time_s set): drop the hull foam.
        if (d < 0.0 && ocean_wake_) ocean_wake_->reset();
    }
    ocean_time_s_ = o.time_s;
    ocean_dt_ = dt;
    engine::renderer::OceanSimInputs in;
    in.surface = o.surface;
    in.time_s = o.time_s;
    in.dt = dt;
    in.foam = o.look.foam;
    in.foam_decay_s = o.look.foam_decay_s;
    auto out = ocean_sim_->add_to_graph(graph, in);
    if (!out) {
        std::fprintf(stderr, "[warn] ocean simulation: %s\n", out.error().message.c_str());
        return std::nullopt;
    }
    return *out;
}

void FrameRenderer::add_ocean_surface(engine::rhi::RenderGraph& graph, DeferredFrame& fr, const FrameScene& fs,
                                      const engine::scene::CameraMatrices& cam,
                                      const engine::renderer::OceanSimOutput& sim,
                                      const engine::renderer::GBufferTargets& gbuffer,
                                      engine::rhi::ResourceHandle hdr, const engine::renderer::IblViewSet& ibl,
                                      const engine::renderer::RadianceCacheView& gi) {
    if (!fs.ocean || !fr.ocean.valid()) return;
    const engine::scene::OceanFrame& o = *fs.ocean;
    // The white water floating hulls leave (R16.3): the interaction foam
    // map, decaying on the same wave clock as the cascade foam.
    std::optional<engine::renderer::OceanWakeOutput> wake;
    if (!ocean_wake_ && !ocean_wake_failed_ && !o.wake.empty()) {
        auto pass = engine::renderer::OceanWakePass::create(*device_, *allocator_, *pipeline_cache_, shader_dir_);
        if (pass) {
            ocean_wake_.emplace(std::move(*pass));
        } else {
            ocean_wake_failed_ = true; // not every frame: a pipeline build each time, and a warning
            std::fprintf(stderr, "[warn] ocean wake foam unavailable: %s\n", pass.error().message.c_str());
        }
    }
    if (ocean_wake_) {
        engine::renderer::OceanWakeInputs wi;
        wi.stamps = &o.wake;
        wi.camera_xz = glm::vec2(cam.position.x, cam.position.z);
        wi.decay = engine::water::wake_foam_decay(ocean_dt_, o.look.foam_decay_s);
        if (auto w = ocean_wake_->add_to_graph(graph, wi); !w) {
            std::fprintf(stderr, "[warn] ocean wake foam: %s\n", w.error().message.c_str());
        } else {
            wake = *w;
        }
    }
    engine::renderer::OceanSurfaceInputs in;
    in.sim = &sim;
    in.wake = wake ? &*wake : nullptr;
    in.eye = glm::dvec3(cam.position);
    in.sea_level = o.sea_level;
    // Crests rise about Hs above the mean; choppy crests move sideways as far.
    const float hs = engine::water::significant_height(o.surface.spectrum);
    in.wave_extent_m = 1.5F * hs * (1.0F + o.surface.choppiness) + 0.5F;
    in.view_proj = fs.jittered_vp;
    in.motion = fs.motion;
    in.light = fs.light;
    in.pre_exposure = pre_exposure_;
    in.ibl = ibl;
    in.ibl_intensity = settings_.ibl.intensity;
    in.look.absorption = o.look.absorption;
    in.look.scattering = o.look.scattering;
    in.look.subsurface = o.look.subsurface;
    in.look.foam = o.look.foam;
    in.look.roughness = o.look.roughness;
    in.look.wake_foam = o.look.wake_foam;
    in.lod.cell0_m = settings_.ocean.grid_m;
    in.lod.view_distance_m = settings_.ocean.view_distance_m;
    in.reflections = settings_.ocean.reflections;
    in.media = frame_media();
    in.gi = gi;
    if (auto r = fr.ocean.add_to_graph(graph, hdr, gbuffer.velocity, gbuffer.depth, fs.render_extent, in); !r) {
        std::fprintf(stderr, "[warn] ocean surface: %s\n", r.error().message.c_str());
    }
}

} // namespace quat::app
