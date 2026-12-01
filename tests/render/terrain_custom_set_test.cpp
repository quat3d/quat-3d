// A project terrain texture set (#295) on the GPU: a folder of PBR maps is
// cooked by the --terrain-set path, found under the project root by the
// terrain pass, and drawn: the ground takes the set's albedo, where the same
// material without the cooked set draws the layer's untextured fallback. One
// pass lives through the whole test, so a set cooked after a failed load and
// a set re-cooked in place must both be picked up without a restart.

#include <chrono>
#include <expected>
#include <filesystem>
#include <optional>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <stb_image_write.h>
#include <vulkan/vulkan.h>

#include "engine/cook/terrain_set.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/terrain_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/terrain/heightmap.hpp"
#include "engine/terrain/material.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

namespace fs = std::filesystem;
namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace t = engine::terrain;
using engine::core::Error;

constexpr std::uint32_t k_res = 65;
constexpr float k_size = 64.0F;
constexpr int k_src = 32;
constexpr const char* k_set = "assets/ground/red_clay";
constexpr VkExtent2D k_extent{64, 64};

void write_png(const fs::path& p, std::uint8_t r8, std::uint8_t g8, std::uint8_t b8) {
    std::vector<std::uint8_t> px(static_cast<std::size_t>(k_src) * k_src * 4);
    for (std::size_t i = 0; i < px.size(); i += 4) {
        px[i] = r8;
        px[i + 1] = g8;
        px[i + 2] = b8;
        px[i + 3] = 255;
    }
    std::vector<std::uint8_t> png;
    stbi_write_png_to_func(
        [](void* ctx, void* data, int size) {
            auto* out = static_cast<std::vector<std::uint8_t>*>(ctx);
            const auto* b = static_cast<const std::uint8_t*>(data);
            out->insert(out->end(), b, b + size);
        },
        &png, k_src, k_src, 4, px.data(), k_src * 4);
    std::ofstream f(p, std::ios::binary);
    f.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
}

t::Heightmap flat_map() {
    t::Heightmap m;
    m.resolution = k_res;
    m.tile_size_m = k_size;
    m.heights.assign(static_cast<std::size_t>(k_res) * k_res, 0.0F);
    return m;
}

// One full-coverage layer naming the project set; no macro variation or
// distance fade, so the centre pixel is the set's albedo times the tint.
t::TerrainMaterial custom_material() {
    t::TerrainMaterial m;
    m.layers.resize(1);
    m.layers[0].texture_set = k_set;
    m.layers[0].rule.noise = 0.0F;
    m.macro_strength = 0.0F;
    m.far_start_m = 100000.0F;
    return m;
}

// One terrain pass kept for the whole test, as in a running engine: sets are
// looked up under `project_root`, and a re-cooked set must be picked up by
// the same pass (TerrainTextures::recheck), not only by a new one.
struct Scene {
    std::optional<r::MeshPass>    mesh;
    std::optional<r::TerrainPass> terrain;
};

std::expected<void, Error> make_scene(quat::test::GpuContext& g, const fs::path& project_root,
                                      Scene& scene) {
    auto mesh_pass = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!mesh_pass) return std::unexpected(mesh_pass.error());
    scene.mesh.emplace(std::move(*mesh_pass));
    auto pass = r::TerrainPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!pass) return std::unexpected(pass.error());
    scene.terrain.emplace(std::move(*pass));
    scene.terrain->set_texture_roots(project_root, project_root);
    return scene.terrain->set_tile(glm::ivec2(0, 0), flat_map(), g.transfer);
}

// Linear albedo at the centre of the view, after (re)applying the material
// and waiting for its texture sets.
std::expected<glm::vec3, Error> centre_albedo(quat::test::GpuContext& g, Scene& scene) {
    scene.terrain->set_material(custom_material());
    scene.terrain->wait_for_textures();
    const glm::vec3 eye(32.0F, 40.0F, 32.0F);
    const glm::mat4 view = glm::lookAt(eye, glm::vec3(32.0F, 0.0F, 32.0F), glm::vec3(0.0F, 0.0F, 1.0F));
    glm::mat4 proj = glm::perspective(glm::radians(50.0F), 1.0F, 0.1F, 500.0F);
    proj[1][1] *= -1.0F;
    const glm::mat4 view_proj = proj * view;
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    auto targets = scene.mesh->add_to_graph(graph, k_extent, view_proj, r::InstancedDrawList{});
    if (!targets) return std::unexpected(targets.error());
    scene.terrain->add_to_graph(graph, *targets, k_extent, view_proj, eye,
                                glm::vec3(32.0F, 0.0F, 32.0F), 1000.0F);
    auto albedo = quat::test::render_to_host(g, graph, targets->albedo, k_extent, 4);
    if (!albedo) return std::unexpected(albedo.error());
    return glm::vec3(albedo->rgba8(k_extent.width / 2, k_extent.height / 2)) / 255.0F;
}

class GpuTerrainCustomSet : public ::testing::Test {
protected:
    fs::path root;
    void SetUp() override {
        root = fs::temp_directory_path() /
               ("quat_gpu_custom_set_" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()));
        fs::remove_all(root);
        const fs::path set = root / k_set;
        fs::create_directories(set);
        write_png(set / "red_clay_diff_1k.png", 220, 40, 30); // strongly red
        write_png(set / "red_clay_nor_gl_1k.png", 128, 128, 255);
        write_png(set / "red_clay_arm_1k.png", 255, 200, 0);
        std::ofstream(set / "terrain_set.json") << R"({"size": 64})";
    }
    void TearDown() override { fs::remove_all(root); }

    void cook() const {
        engine::cook::TerrainSetCookOptions o;
        o.threads = 1;
        ASSERT_OK(engine::cook::cook_terrain_set(root / k_set, k_set, o));
    }
};

TEST_F(GpuTerrainCustomSet, CookedProjectSetReplacesTheFallbackColour) {
    QUAT_REQUIRE_GPU(g);
    Scene scene;
    auto made = make_scene(*g, root, scene);
    ASSERT_TRUE(made) << made.error().message;

    // Not cooked yet: the load fails and the layer draws its untextured
    // fallback (grey).
    auto fallback = centre_albedo(*g, scene);
    ASSERT_TRUE(fallback) << fallback.error().message;
    EXPECT_LT(std::abs(fallback->r - fallback->g), 0.08F) << "fallback is not neutral";

    // Cooked after the failed load: the same pass retries it.
    cook();
    auto textured = centre_albedo(*g, scene);
    ASSERT_TRUE(textured) << textured.error().message;
    EXPECT_GT(textured->r, 2.0F * textured->g) << "the set's red albedo is not drawn";
    EXPECT_GT(textured->r - fallback->r, 0.2F);
    EXPECT_GT(glm::length(*textured - *fallback), 0.3F);

    // Re-cooked from a new albedo: the same pass reloads it. (The cooked
    // file's time is moved on: some filesystems keep coarse times.)
    write_png(root / k_set / "red_clay_diff_1k.png", 30, 200, 40); // now green
    cook();
    const fs::path albedo = root / k_set / "albedo.ktx2";
    fs::last_write_time(albedo, fs::last_write_time(albedo) + std::chrono::seconds(5));
    auto recooked = centre_albedo(*g, scene);
    ASSERT_TRUE(recooked) << recooked.error().message;
    EXPECT_GT(recooked->g, 2.0F * recooked->r) << "the re-cooked green albedo is not drawn";
}

} // namespace
