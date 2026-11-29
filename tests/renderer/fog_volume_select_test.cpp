// Selection of the fog volumes FogPass is given (R13.3, select_fog_volumes):
// frustum and range culling of each volume's bounding sphere, nearest
// first, at most fog_max_volumes.

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/fog_pass.hpp"

namespace {

namespace r = engine::renderer;

// A camera at the origin looking down -Z (Vulkan clip space, depth [0, 1]).
[[nodiscard]] glm::mat4 view_proj() {
    glm::mat4 proj = glm::perspective(glm::radians(70.0F), 16.0F / 9.0F, 0.1F, 5000.0F);
    proj[1][1] *= -1.0F;
    return proj * glm::lookAt(glm::vec3(0.0F), glm::vec3(0.0F, 0.0F, -1.0F), glm::vec3(0, 1, 0));
}

// A 2 m box at `centre`, tagged with `id` in its extinction so the output
// order can be read back.
[[nodiscard]] r::FogVolumeCandidate box_at(const glm::vec3& centre, float id) {
    const glm::mat4 world = glm::translate(glm::mat4(1.0F), centre);
    return {world, r::make_fog_volume(world, false, id, glm::vec3(1.0F), 0.2F, 0.0F)};
}

[[nodiscard]] std::vector<float> ids(const std::vector<r::FogVolumeGpu>& v) {
    std::vector<float> out;
    for (const r::FogVolumeGpu& g : v) out.push_back(g.albedo_density.w);
    return out;
}

TEST(FogVolumeSelection, CullsBehindTheCameraAndBeyondTheGrid) {
    const std::vector<r::FogVolumeCandidate> c{
        box_at({0.0F, 0.0F, -20.0F}, 1.0F),   // ahead
        box_at({0.0F, 0.0F, 20.0F}, 2.0F),    // behind
        box_at({0.0F, 0.0F, -900.0F}, 3.0F),  // ahead, past the 500 m grid
        box_at({300.0F, 0.0F, -10.0F}, 4.0F), // far off to the side
    };
    EXPECT_EQ(ids(r::select_fog_volumes(c, view_proj(), glm::vec3(0.0F), 500.0F)),
              std::vector<float>{1.0F});
}

TEST(FogVolumeSelection, KeepsAVolumeAroundTheCamera) {
    // A 100 m volume centred behind the camera still contains it.
    const glm::mat4 world =
        glm::scale(glm::translate(glm::mat4(1.0F), glm::vec3(0.0F, 0.0F, 30.0F)), glm::vec3(50.0F));
    const std::vector<r::FogVolumeCandidate> c{
        {world, r::make_fog_volume(world, true, 7.0F, glm::vec3(1.0F), 0.2F, 0.0F)}};
    EXPECT_EQ(ids(r::select_fog_volumes(c, view_proj(), glm::vec3(0.0F), 500.0F)),
              std::vector<float>{7.0F});
}

TEST(FogVolumeSelection, KeepsTheNearestWhenThereAreTooMany) {
    std::vector<r::FogVolumeCandidate> c;
    const std::uint32_t n = r::fog_max_volumes + 16;
    // Inserted far to near: ECS order must not decide which survive.
    for (std::uint32_t i = 0; i < n; ++i) {
        const float d = 10.0F + 5.0F * static_cast<float>(n - 1 - i);
        c.push_back(box_at({0.0F, 0.0F, -d}, d));
    }
    const std::vector<float> got = ids(r::select_fog_volumes(c, view_proj(), glm::vec3(0.0F), 1e4F));
    ASSERT_EQ(got.size(), r::fog_max_volumes);
    for (std::size_t i = 0; i < got.size(); ++i) {
        EXPECT_FLOAT_EQ(got[i], 10.0F + 5.0F * static_cast<float>(i)) << "nearest first";
    }
}

} // namespace
