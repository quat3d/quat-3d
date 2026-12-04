// #495 item 5 (the #486 review): a lit particle's ambient light (the radiance
// cache's mean radiance, or the frame's flat ambient) is evaluated once per
// particle by the simulation and stored in the particle, not four times by the
// draw's vertex shader (once per quad corner).
//
// GpuParticleAmbient.LitParticlesStoreTheFlatAmbientWithoutACache: with no
// cache the lookup returns the frame's ambient, so the stored value is exactly
// it for lit emitters, and an unlit emitter's particles keep 0. (The draw test
// LitParticlesTakeTheSceneLight pins the rendered value: 0.5 (0.03 + 1/pi).)

#include <cstdint>
#include <expected>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/particle_pass.hpp"
#include "engine/renderer/particles.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/particle_harness.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
using quat::test::Camera;
using quat::test::TestEmitter;

constexpr float k_dt = 1.0F / 60.0F;
const Camera    k_cam = quat::test::look_at({0.0F, 0.0F, 0.0F}, {0.0F, 0.0F, -1.0F});

[[nodiscard]] TestEmitter cloud(std::uint32_t count, r::ParticleLighting lighting) {
    TestEmitter e;
    e.settings.max_particles = count;
    e.settings.rate = 0.0F;
    e.settings.burst_count = count;
    e.settings.lifetime = {1000.0F, 1000.0F};
    e.settings.speed = {0.0F, 0.0F};
    e.settings.gravity = glm::vec3(0.0F);
    e.settings.size = {0.3F, 0.3F};
    e.settings.shape = r::ParticleShape::box;
    e.settings.box_half_extents = glm::vec3(5.0F, 3.0F, 2.0F);
    e.settings.color_keys = 1;
    e.settings.color_curve[0] = {0.0F, glm::vec4(0.5F, 0.5F, 0.5F, 1.0F)};
    e.settings.blend = r::ParticleBlend::additive;
    e.settings.lighting = lighting;
    e.world = glm::translate(glm::mat4(1.0F), glm::vec3(0.0F, 0.0F, -8.0F));
    e.settings = r::sanitize(e.settings);
    return e;
}

TEST(GpuParticleAmbient, LitParticlesStoreTheFlatAmbientWithoutACache) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::ParticlePass::create(g->device, g->allocator, g->cache, g->transfer,
                                        g->shader_dir, 1, 256);
    ASSERT_OK(pass);
    TestEmitter lit = cloud(16, r::ParticleLighting::lit);
    TestEmitter unlit = cloud(16, r::ParticleLighting::unlit);
    unlit.slot = 1;
    unlit.base = 16;
    const std::vector<r::ParticleEmitterInput> inputs{lit.input(k_dt), unlit.input(k_dt)};
    r::ParticleFrame frame = quat::test::make_frame(inputs, k_cam, k_dt);
    frame.light.ambient = glm::vec4(0.03F, 0.05F, 0.07F, 0.0F);
    auto snap = quat::test::run_particle_frame(*g, *pass, frame);
    ASSERT_OK(snap);
    const auto lit_particles = snap->drawn_particles(lit);
    const auto unlit_particles = snap->drawn_particles(unlit);
    ASSERT_EQ(lit_particles.size(), 16U);
    ASSERT_EQ(unlit_particles.size(), 16U);
    for (const r::ParticleGpu& p : lit_particles) {
        EXPECT_NEAR(p.ambient.x, 0.03F, 1e-6F);
        EXPECT_NEAR(p.ambient.y, 0.05F, 1e-6F);
        EXPECT_NEAR(p.ambient.z, 0.07F, 1e-6F);
    }
    for (const r::ParticleGpu& p : unlit_particles) {
        EXPECT_EQ(p.ambient, glm::vec3(0.0F)) << "an unlit particle's ambient is never written";
    }
}

} // namespace
