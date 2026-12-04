// #572: classification keeps the probes beside surfaces the GI voxel scene
// does not hold. Blended and transmissive draws are not voxelised, yet the
// frame shades them from the cache; probes with no voxelised surface within
// a spacing are switched off, so a pane in open air read black. The frame
// passes the world boxes of its blended draws (GiLitBox) and the probes
// within one spacing of one stay active (gi_probe_relocate.slang).
//
// A floor alone: every probe above its first row is in empty space and
// switched off. A thin box floating 3 m up (a pane's AABB) is given as a lit
// box in one run and not in the other.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <expected>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "render/gi_fixtures.hpp"
#include "support/expect_ok.hpp"
#include "support/volume_readback.hpp"

namespace {

using namespace quat::test::gi;

struct Classified {
    int near_active = 0, near_off = 0; // probes within one spacing of the box
    int far_active = 0, far_off = 0;   // probes beyond two spacings of it, clear of the floor
};

std::expected<Classified, Error> classify(quat::test::GpuContext& g, bool with_box) {
    const occ::Camera cam = occ::look_at({0.0F, 1.0F, 6.0F}, {0.0F, 1.0F, 0.0F});
    r::GiSettings gi = test_gi();
    gi.probes_y = 8; // rows above and below the box
    const Box floor{{-9.0F, -0.5F, -9.0F}, {9.0F, 0.0F, 9.0F}, 0};
    auto scene = make_scene(g, {floor}, {glm::vec3(0.5F)}, cam);
    if (!scene) return std::unexpected(scene.error());
    auto passes = make_passes(g);
    if (!passes) return std::unexpected(passes.error());
    r::DirectionalLightParams light;
    light.color = {1.0F, 1.0F, 1.0F, 0.0F};
    light.ambient = {1.0F, 1.0F, 1.0F, 0.0F};
    // A 2 x 2 m pane, 4 cm thick, at the lattice row y = 3 m (spacing 1.5).
    const r::GiLitBox pane{{-1.0F, 3.0F, -1.0F}, {1.0F, 3.04F, 1.0F}};
    std::vector<r::GiLitBox> boxes;
    if (with_box) boxes.push_back(pane);
    if (auto rr = render(g, *passes, *scene, light, gi, 4, {}, nullptr, boxes); !rr) {
        return std::unexpected(rr.error());
    }
    const rhi::GpuImage* image = passes->probes.probe_data_atlas();
    if (image == nullptr) return std::unexpected(Error{"no probe data atlas"});
    auto data = quat::test::read_rgba16f_volume(g, image->handle(), image->extent());
    if (!data) return std::unexpected(data.error());
    const r::ProbeGrid& grid = passes->probes.cascade().finest();
    const glm::ivec3 n = grid.counts;
    Classified out;
    for (int z = 0; z < n.z; ++z) {
        for (int y = 0; y < n.y; ++y) {
            for (int x = 0; x < n.x; ++x) {
                const glm::ivec3 local(x, y, z);
                const glm::vec3 w = glm::vec3(grid.base + local) * grid.spacing;
                const glm::vec3 gap =
                    glm::max(glm::max(pane.min - w, w - pane.max), glm::vec3(0.0F));
                const float cheb = std::max(gap.x, std::max(gap.y, gap.z));
                const glm::ivec3 slot = ((grid.base + local) % n + n) % n;
                const std::size_t texel = static_cast<std::size_t>(slot.z) * image->extent().width +
                                          static_cast<std::size_t>(slot.x + n.x * slot.y);
                const bool active = (*data)[texel].w < 0.5F;
                // The floor keeps its own first rows on: judge only probes a spacing above it.
                if (cheb <= 0.9F * grid.spacing && w.y > 1.0F * grid.spacing) {
                    (active ? out.near_active : out.near_off) += 1;
                } else if (cheb >= 1.6F * grid.spacing && w.y > 1.6F * grid.spacing) {
                    (active ? out.far_active : out.far_off) += 1;
                }
            }
        }
    }
    return out;
}

TEST(GpuGiLitBoxes, WithoutABoxTheProbesInEmptySpaceAreSwitchedOff) {
    QUAT_REQUIRE_GPU(g);
    auto c = classify(*g, false);
    ASSERT_OK(c);
    ASSERT_GT(c->near_off + c->near_active, 0);
    EXPECT_EQ(c->near_active, 0) << "probes in empty space must be off, or the box proves nothing";
}

TEST(GpuGiLitBoxes, ProbesWithinOneSpacingOfALitBoxStayActiveAndTheRestStayOff) {
    QUAT_REQUIRE_GPU(g);
    auto c = classify(*g, true);
    ASSERT_OK(c);
    ASSERT_GT(c->near_active + c->near_off, 0);
    ASSERT_GT(c->far_active + c->far_off, 0);
    EXPECT_EQ(c->near_off, 0) << c->near_off << " of " << (c->near_off + c->near_active)
                              << " probes within a spacing of the box were switched off";
    EXPECT_EQ(c->far_active, 0) << c->far_active << " of " << (c->far_off + c->far_active)
                                << " probes beyond two spacings of the box stayed on";
}

} // namespace
