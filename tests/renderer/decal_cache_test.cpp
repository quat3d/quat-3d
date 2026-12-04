// The per-entity cache of GPU decal records (#469): rebuilt only when the
// world matrix or the look changed.

#include <cstdint>
#include <cstring>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/decal_cache.hpp"

namespace {

namespace r = engine::renderer;

[[nodiscard]] glm::mat4 box_at(float x) {
    return glm::scale(glm::translate(glm::mat4(1.0F), {x, 0.0F, 0.0F}), glm::vec3(2.0F));
}

TEST(DecalGpuCache, RebuildsOnlyWhatChanged) {
    r::DecalGpuCache cache;
    r::DecalLook look;
    const r::DecalGpu* first = cache.get(7, box_at(1.0F), look);
    ASSERT_NE(first, nullptr);
    EXPECT_EQ(cache.rebuilt(), 1U);
    const r::DecalGpu expected = *r::make_decal_gpu(box_at(1.0F), look);
    EXPECT_EQ(std::memcmp(first, &expected, sizeof(expected)), 0);
    cache.end_frame();

    // Next frame, nothing changed: reused.
    ASSERT_NE(cache.get(7, box_at(1.0F), look), nullptr);
    EXPECT_EQ(cache.rebuilt(), 0U);
    EXPECT_EQ(cache.reused(), 1U);
    cache.end_frame();

    // Moved: rebuilt, and the record follows the matrix.
    const r::DecalGpu* moved = cache.get(7, box_at(3.0F), look);
    ASSERT_NE(moved, nullptr);
    EXPECT_EQ(cache.rebuilt(), 1U);
    EXPECT_FLOAT_EQ(moved->box_to_world[0].w, 3.0F);
    cache.end_frame();

    // Look changed: rebuilt.
    look.roughness = 0.25F;
    const r::DecalGpu* restyled = cache.get(7, box_at(3.0F), look);
    ASSERT_NE(restyled, nullptr);
    EXPECT_EQ(cache.rebuilt(), 1U);
    EXPECT_FLOAT_EQ(restyled->surface.x, 0.25F);
}

TEST(DecalGpuCache, DropsEntitiesNoLongerAskedFor) {
    r::DecalGpuCache cache;
    const r::DecalLook look;
    (void)cache.get(1, box_at(0.0F), look);
    (void)cache.get(2, box_at(1.0F), look);
    cache.end_frame();
    EXPECT_EQ(cache.size(), 2U);
    (void)cache.get(2, box_at(1.0F), look);
    cache.end_frame();
    EXPECT_EQ(cache.size(), 1U) << "entity 1 was not asked for";
    (void)cache.get(1, box_at(0.0F), look);
    EXPECT_EQ(cache.rebuilt(), 1U) << "a returning entity is rebuilt";
}

TEST(DecalGpuCache, RemembersDegenerateBoxes) {
    r::DecalGpuCache cache;
    const r::DecalLook look;
    const glm::mat4 flat = glm::scale(glm::mat4(1.0F), {1.0F, 0.0F, 1.0F});
    EXPECT_EQ(cache.get(3, flat, look), nullptr);
    EXPECT_EQ(cache.rebuilt(), 1U);
    cache.end_frame();
    EXPECT_EQ(cache.get(3, flat, look), nullptr);
    EXPECT_EQ(cache.rebuilt(), 0U) << "a box that covers nothing is not re-inverted every frame";
    EXPECT_NE(cache.get(3, box_at(0.0F), look), nullptr) << "fixing the matrix brings it back";
}

} // namespace
