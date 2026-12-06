// The app's DecalRuntime (R24.1) on the decal GPU tests' floor
// (decal_gpu_scene.hpp): a decal whose texture is missing, linked out of the
// project or still loading is not drawn at all (it would paint its whole box
// with the flat tint), a capture waits for a texture still loading
// (capture settle, #419), and the decals it draws are binned into the light
// clusters for the transparent pass (R24.2).

#include <algorithm>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>

#include "app/capture_settle.hpp"
#include "app/decal_runtime.hpp"
#include "app/world_runtime.hpp"
#include "engine/remote/image_encode.hpp"
#include "engine/renderer/light_cull_pass.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/decal.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_snapshot.hpp"
#include "render/decal_gpu_scene.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"
#include "support/temp_dir.hpp"

namespace {

using namespace quat::test::decal_scene;
namespace sc = engine::scene;

// A project with one opaque red texture, tex/red.png, and a registry holding
// one albedo + roughness decal over the middle of the floor naming `albedo`.
struct RuntimeScene {
    quat::test::TempDir project{"decal-runtime"};
    entt::registry      registry;
    glm::mat4           world = box({0.0F, 0.0F, 0.0F}, {6.0F, 1.0F, 6.0F});

    explicit RuntimeScene(const std::string& albedo) {
        std::filesystem::create_directories(project.path() / "tex");
        engine::remote::RgbImage red{.width = 4, .height = 4, .pixels = {}};
        for (int i = 0; i < 16; ++i) red.pixels.insert(red.pixels.end(), {255, 0, 0});
        auto png = engine::remote::encode_png(red);
        EXPECT_TRUE(png.has_value());
        if (!png) return;
        std::ofstream out(project.path() / "tex" / "red.png", std::ios::binary);
        out.write(reinterpret_cast<const char*>(png->data()), static_cast<std::streamsize>(png->size()));
        out.close();
        const entt::entity e = registry.create();
        registry.emplace<sc::Transform>(e, world, world);
        sc::Decal& d = registry.emplace<sc::Decal>(e);
        d.albedo = albedo;
        d.roughness = 0.2F;
        d.channels = sc::decal_albedo | sc::decal_roughness;
    }

    [[nodiscard]] quat::app::DecalRuntime runtime(quat::test::GpuContext& g) const {
        return {g.device, g.allocator, g.cache, g.transfer, g.shader_dir, 1, project.path(), {}};
    }
};

// Declares `runtime`'s decals for the top-down view.
[[nodiscard]] auto declare_with(quat::app::DecalRuntime& runtime, const entt::registry& registry) {
    return [&runtime, &registry](rhi::RenderGraph& graph,
                                 r::GBufferTargets& gbuffer) -> std::expected<void, Error> {
        runtime.add_to_graph(graph, 0, registry, gbuffer, k_extent, top_down(),
                             glm::inverse(top_down()), {0.0F, 50.0F, 0.0F});
        return {};
    };
}

} // namespace

TEST(GpuDecals, AMissingTextureDrawsNothing) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    auto base = rnd->render({});
    ASSERT_OK(base);
    const RuntimeScene scene("tex/no_such.png");
    quat::app::DecalRuntime runtime = scene.runtime(*g);
    auto first = rnd->render_with(declare_with(runtime, scene.registry)); // loading, then failing
    ASSERT_OK(first);
    runtime.wait_for_textures(); // the load has failed now
    EXPECT_FALSE(runtime.loading());
    auto failed = rnd->render_with(declare_with(runtime, scene.registry));
    ASSERT_OK(failed);
    EXPECT_EQ(runtime.drawn(), 0U);
    EXPECT_EQ(runtime.skipped(), 1U);
    for (const Frame* f : {&*first, &*failed}) {
        EXPECT_EQ(f->albedo.bytes, base->albedo.bytes);
        EXPECT_EQ(f->material.bytes, base->material.bytes);
        EXPECT_EQ(f->normal.bytes, base->normal.bytes);
    }
}

// Texture reads are confined to the project (#385): a folder linked out of
// it is refused, so the decal is not drawn.
TEST(GpuDecals, ATextureLinkedOutOfTheProjectDrawsNothing) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    auto base = rnd->render({});
    ASSERT_OK(base);
    const RuntimeScene scene("linked/red.png");
    const quat::test::TempDir outside{"decal-outside"};
    std::error_code ec;
    std::filesystem::copy_file(scene.project.path() / "tex" / "red.png", outside.path() / "red.png", ec);
    ASSERT_FALSE(ec) << ec.message();
    std::filesystem::create_directory_symlink(outside.path(), scene.project.path() / "linked", ec);
    if (ec) GTEST_SKIP() << "no directory symlinks here: " << ec.message();
    quat::app::DecalRuntime runtime = scene.runtime(*g);
    (void)rnd->render_with(declare_with(runtime, scene.registry));
    runtime.wait_for_textures();
    auto out = rnd->render_with(declare_with(runtime, scene.registry));
    ASSERT_OK(out);
    EXPECT_EQ(runtime.drawn(), 0U);
    EXPECT_EQ(out->albedo.bytes, base->albedo.bytes);
}

TEST(GpuDecals, ATextureStillLoadingDrawsNothingThenTheDecal) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    auto base = rnd->render({});
    ASSERT_OK(base);
    const RuntimeScene scene("tex/red.png");
    // A runtime's first frame starts the load, which only poll() (at the
    // start of a later frame) uploads: each target from a fresh runtime.
    using Target = Renderer::Target;
    for (const Target target : {Target::albedo, Target::material, Target::normal}) {
        quat::app::DecalRuntime fresh = scene.runtime(*g);
        auto img = rnd->render_target(target, declare_with(fresh, scene.registry));
        ASSERT_OK(img);
        EXPECT_TRUE(fresh.loading());
        EXPECT_EQ(fresh.drawn(), 0U);
        EXPECT_EQ(fresh.skipped(), 1U);
        const HostImage& want = target == Target::albedo     ? base->albedo
                                : target == Target::material ? base->material
                                                             : base->normal;
        EXPECT_EQ(img->bytes, want.bytes) << "target " << static_cast<int>(target);
    }
    // Once loaded, the same decal draws: red inside its box.
    quat::app::DecalRuntime runtime = scene.runtime(*g);
    (void)rnd->render_target(Target::albedo, declare_with(runtime, scene.registry));
    runtime.wait_for_textures();
    EXPECT_FALSE(runtime.loading());
    auto out = rnd->render_with(declare_with(runtime, scene.registry));
    ASSERT_OK(out);
    EXPECT_EQ(runtime.drawn(), 1U);
    const glm::uvec2 c = pixel_at(0.1F, 0.1F);
    EXPECT_EQ(out->albedo.rgba8(c.x, c.y).r, 255);
    EXPECT_EQ(out->albedo.rgba8(c.x, c.y).g, 0);
    EXPECT_NEAR(out->material.rgba8(c.x, c.y).g, 51, 1); // roughness 0.2
    const glm::uvec2 out_of_box = pixel_at(5.0F, 5.0F);
    EXPECT_TRUE(same_pixel(base->albedo, out->albedo, out_of_box.x, out_of_box.y));
}

// Declares `runtime`'s decals for a view shifted by `clip_shift` (clip-space x).
[[nodiscard]] auto declare_shifted(quat::app::DecalRuntime& runtime, const entt::registry& registry,
                                   float clip_shift) {
    return [&runtime, &registry, clip_shift](rhi::RenderGraph& graph,
                                             r::GBufferTargets& gbuffer) -> std::expected<void, Error> {
        const glm::mat4 vp = glm::translate(glm::mat4(1.0F), {clip_shift, 0.0F, 0.0F}) * top_down();
        runtime.add_to_graph(graph, 0, registry, gbuffer, k_extent, vp, glm::inverse(vp),
                             {0.0F, 50.0F, 0.0F});
        return {};
    };
}

// A decal the frustum culls for longer than the textures' idle window keeps
// its texture: the cache evicts only what no live decal references, so the
// decal draws the moment it is back in view instead of popping in after a
// reload (#469).
TEST(GpuDecals, ACulledDecalKeepsItsTextureForTheWholeTimeItIsAway) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    const RuntimeScene scene("tex/red.png");
    quat::app::DecalRuntime runtime = scene.runtime(*g);
    runtime.set_texture_evict_after_frames(3);
    (void)rnd->render_target(Renderer::Target::albedo, declare_with(runtime, scene.registry));
    runtime.wait_for_textures();
    auto in_view = rnd->render_with(declare_with(runtime, scene.registry));
    ASSERT_OK(in_view);
    ASSERT_EQ(runtime.drawn(), 1U);

    // Away for many times the idle window (three add_to_graph calls a render).
    for (int i = 0; i < 4; ++i) {
        auto away = rnd->render_with(declare_shifted(runtime, scene.registry, 10.0F));
        ASSERT_OK(away);
        EXPECT_EQ(runtime.drawn(), 0U) << "culled by the frustum";
        EXPECT_EQ(runtime.skipped(), 0U);
    }
    // Back: drawn at once, nothing reloading.
    auto back = rnd->render_with(declare_with(runtime, scene.registry));
    ASSERT_OK(back);
    EXPECT_FALSE(runtime.loading());
    EXPECT_EQ(runtime.skipped(), 0U) << "the texture was still resident";
    EXPECT_EQ(runtime.drawn(), 1U);
}

// E8.4b: a Hidden decal (its own Visibility, or an ancestor's) projects
// nothing and draws again once it is shown.
TEST(GpuDecals, AHiddenDecalDrawsNothing) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    RuntimeScene scene("tex/red.png");
    quat::app::DecalRuntime runtime = scene.runtime(*g);
    (void)rnd->render_target(Renderer::Target::albedo, declare_with(runtime, scene.registry));
    runtime.wait_for_textures();
    auto shown = rnd->render_with(declare_with(runtime, scene.registry));
    ASSERT_OK(shown);
    ASSERT_EQ(runtime.drawn(), 1U);

    const entt::entity decal = scene.registry.view<sc::Decal>().front();
    scene.registry.emplace<sc::Hidden>(decal);
    auto hidden = rnd->render_with(declare_with(runtime, scene.registry));
    ASSERT_OK(hidden);
    EXPECT_EQ(runtime.drawn(), 0U);
    EXPECT_EQ(runtime.skipped(), 0U);

    scene.registry.remove<sc::Hidden>(decal);
    auto again = rnd->render_with(declare_with(runtime, scene.registry));
    ASSERT_OK(again);
    EXPECT_EQ(runtime.drawn(), 1U);
}

// The runtime's bookkeeping advances on every frame, also the ones with no
// decal in the scene: the cached GPU record of a deleted decal is dropped.
TEST(GpuDecals, DeletingTheLastDecalDropsItsCachedRecord) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    RuntimeScene scene("");
    quat::app::DecalRuntime runtime = scene.runtime(*g);
    ASSERT_OK(rnd->render_with(declare_with(runtime, scene.registry)));
    EXPECT_EQ(runtime.cached_records(), 1U);
    scene.registry.clear<sc::Decal>();
    ASSERT_OK(rnd->render_with(declare_with(runtime, scene.registry)));
    EXPECT_EQ(runtime.cached_records(), 0U);
}

// The GPU record cache is keyed by entity: Play/Stop restores the registry
// with the same entity ids, so a decal edited during play must come back as
// it was before it, not as the record cached while it played (#596).
TEST(GpuDecals, TheRecordCacheFollowsAPlayStopRestore) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    quat::test::TempDir project("decal-playstop");
    sc::Scene scene;
    const glm::mat4 world = box({0.0F, 0.0F, 0.0F}, {6.0F, 1.0F, 6.0F});
    const entt::entity e = scene.create_entity("mark");
    // create_entity gave it a Transform already: emplacing a second one is
    // undefined behaviour (a duplicate entry in the pool, which crashed the
    // restore's clear on Windows, #620), so the pose is assigned.
    scene.registry().get<sc::Transform>(e) = sc::Transform{world, world};
    sc::Decal& d = scene.registry().emplace<sc::Decal>(e);
    d.roughness = 0.2F;
    d.channels = sc::decal_albedo | sc::decal_roughness;
    quat::app::DecalRuntime runtime(g->device, g->allocator, g->cache, g->transfer, g->shader_dir, 1,
                                    project.path(), {});
    const glm::uvec2 c = pixel_at(0.1F, 0.1F);
    const auto roughness_now = [&] {
        auto img = rnd->render_target(Renderer::Target::material,
                                      declare_with(runtime, scene.registry()));
        EXPECT_TRUE(img.has_value());
        return img ? img->rgba8(c.x, c.y).g : -1;
    };
    EXPECT_NEAR(roughness_now(), 51, 1);

    const sc::SceneSnapshot before_play = sc::capture_scene(scene);
    scene.registry().get<sc::Decal>(e).roughness = 0.8F; // edited while playing
    EXPECT_NEAR(roughness_now(), 204, 1);
    sc::restore_scene(scene, before_play); // Stop: same entities, the old look
    EXPECT_TRUE(scene.registry().all_of<sc::Decal>(e));
    EXPECT_NEAR(roughness_now(), 51, 1) << "the cache rebuilt the record for the restored look";
    EXPECT_EQ(runtime.cached_records(), 1U);
}

// R24.2: the decals a frame draws reach the transparent pass through the
// light clusters, with their texture table; a frame that draws none (the
// texture still loading) hands it none.
TEST(GpuDecals, TheDecalsAFrameDrawsAreClusteredForTheTransparentPass) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    auto lights = r::LightCullPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(lights);
    const RuntimeScene scene("tex/red.png");
    quat::app::DecalRuntime runtime = scene.runtime(*g);
    glm::mat4 proj = glm::perspective(glm::radians(60.0F), 1.0F, 0.1F, 100.0F);
    proj[1][1] *= -1.0F;
    const glm::mat4 view = glm::lookAt(glm::vec3(0.0F, 8.0F, 4.0F), glm::vec3(0.0F),
                                       glm::vec3(0.0F, 1.0F, 0.0F));
    r::ClusteredDecals got{};
    const auto declare = [&](rhi::RenderGraph& graph,
                             r::GBufferTargets& gbuffer) -> std::expected<void, Error> {
        if (auto d = declare_with(runtime, scene.registry)(graph, gbuffer); !d) return d;
        auto cl = lights->add_to_graph(graph, view, proj, {});
        if (!cl) return std::unexpected(cl.error());
        got = runtime.add_cluster_cull(graph, 0, *cl);
        return {};
    };
    ASSERT_OK(rnd->render_target(Renderer::Target::albedo, declare));
    EXPECT_FALSE(got.valid()) << "nothing drawn while the texture loads";
    runtime.wait_for_textures();
    ASSERT_OK(rnd->render_target(Renderer::Target::albedo, declare));
    ASSERT_EQ(runtime.drawn(), 1U);
    ASSERT_TRUE(got.valid());
    EXPECT_EQ(got.count, 1U);
    ASSERT_EQ(got.textures.size(), r::decal_max_textures);
    EXPECT_NE(got.textures[0], VK_NULL_HANDLE) << "the decal's albedo slot";
}

// Capture settle (#419): WorldRuntime names a decal texture that is still
// loading as pending work, so a capture holds until the frame that draws the
// decal instead of saving the floor without it.
TEST(GpuDecals, ACaptureWaitsForAPendingDecalTexture) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    const RuntimeScene scene("tex/red.png");
    engine::scene::Scene world_scene;
    quat::app::WorldRuntime world;
    world.init(g->device, g->allocator, g->cache, g->shader_dir, scene.project.path(), {},
               world_scene);
    quat::app::DecalRuntime* decals = world.decals();
    ASSERT_NE(decals, nullptr);
    const auto decal_pending = [&world] {
        std::vector<std::string_view> pending;
        world.pending_async_work(pending);
        return std::ranges::find(pending, std::string_view("decal textures")) != pending.end();
    };
    EXPECT_FALSE(decal_pending()) << "no decal has asked for a texture yet";
    quat::app::CaptureSettle settle(60.0);
    std::optional<HostImage> captured;
    double now_s = 0.0;
    for (int frame = 0; frame < 1000 && !captured; ++frame) {
        auto img = rnd->render_target(Renderer::Target::albedo, declare_with(*decals, scene.registry));
        ASSERT_OK(img);
        // A runtime's first frame starts the load; only a later poll() uploads it.
        if (frame == 0) EXPECT_TRUE(decal_pending()) << "the first frame must hold";
        if (!world.capture_holds(settle, now_s)) captured = std::move(*img);
        now_s += 0.01;
    }
    ASSERT_TRUE(captured.has_value()) << "never settled; pending: " << settle.pending();
    EXPECT_GE(settle.held_frames(), 1U);
    EXPECT_FALSE(settle.timed_out());
    EXPECT_EQ(decals->drawn(), 1U) << "the captured frame draws the decal";
    const glm::uvec2 c = pixel_at(0.1F, 0.1F);
    EXPECT_EQ(captured->rgba8(c.x, c.y).r, 255);
    EXPECT_EQ(captured->rgba8(c.x, c.y).g, 0);
}
