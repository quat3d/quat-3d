// Scatter brush strokes (ROADMAP R9.5): exact replay (undo = pop a stroke and
// regenerate), add counts and spacing, erase strength, ground and masks.

#include <cmath>
#include <optional>
#include <vector>

#include <gtest/gtest.h>

#include "engine/scene/scatter_domains.hpp"

namespace quat::test {
namespace {

namespace s = engine::scene;

struct Layer {
    s::ScatterStyle style{};
    float           min_spacing = 0.75F;
    glm::vec3       origin{100.0F, 2.0F, -50.0F};
    s::ScatterGround ground{};
    s::ScatterMaskSet masks{};

    [[nodiscard]] std::vector<s::ScatterPlacement> replay(const std::vector<s::ScatterStroke>& strokes,
                                                          std::size_t limit = 100000) const {
        std::vector<s::ScatterPlacement> out;
        for (const s::ScatterStroke& st : strokes) {
            s::apply_stroke(out, st, style, min_spacing, origin, ground, masks, limit);
        }
        return out;
    }
};

[[nodiscard]] std::vector<s::ScatterStroke> painting() {
    using enum s::ScatterStrokeOp;
    return {
        {.op = add, .centre = {0, 0}, .radius = 6.0F, .density = 0.8F, .seed = 11},
        {.op = add, .centre = {4, 1}, .radius = 5.0F, .density = 0.8F, .seed = 12},
        {.op = erase, .centre = {2, 0}, .radius = 2.0F, .strength = 1.0F, .seed = 13},
        {.op = add, .centre = {-6, 3}, .radius = 3.0F, .density = 1.5F, .seed = 14},
        {.op = erase, .centre = {-6, 3}, .radius = 3.0F, .strength = 0.5F, .seed = 15},
        {.op = add, .centre = {1, -2}, .radius = 2.5F, .density = 2.0F, .seed = 16},
    };
}

TEST(ScatterBrush, ReplayIsExactAndUndoIsPop) {
    Layer layer;
    layer.ground.sample = [](float x, float z) -> std::optional<s::GroundSample> {
        return s::GroundSample{0.05F * x - 0.02F * z, glm::normalize(glm::vec3(-0.05F, 1.0F, 0.02F))};
    };
    const std::vector<s::ScatterStroke> strokes = painting();
    std::vector<std::vector<s::ScatterPlacement>> after; // state after each stroke, applied incrementally
    std::vector<s::ScatterPlacement> live;
    for (const s::ScatterStroke& st : strokes) {
        s::apply_stroke(live, st, layer.style, layer.min_spacing, layer.origin, layer.ground, layer.masks, 100000);
        after.push_back(live);
    }
    // Replaying any prefix from scratch gives exactly the incremental state:
    // undoing the last k strokes is popping them and regenerating.
    for (std::size_t n = 1; n <= strokes.size(); ++n) {
        const std::vector<s::ScatterStroke> prefix(strokes.begin(), strokes.begin() + static_cast<std::ptrdiff_t>(n));
        EXPECT_EQ(layer.replay(prefix), after[n - 1]) << "prefix " << n;
    }
    EXPECT_EQ(layer.replay(strokes), layer.replay(strokes));
    EXPECT_GT(after.back().size(), 50U);
}

TEST(ScatterBrush, AddFillsTheDiscAtTheDensityWithSpacing) {
    Layer layer;
    layer.min_spacing = 0.0F;
    const s::ScatterStroke dab{.op = s::ScatterStrokeOp::add, .centre = {3, 4}, .radius = 4.0F, .density = 1.0F, .seed = 2};
    const auto out = layer.replay({dab});
    EXPECT_EQ(out.size(), static_cast<std::size_t>(std::round(3.14159265F * 16.0F)));
    for (const auto& p : out) {
        EXPECT_LE(glm::distance(glm::vec2(p.position.x, p.position.z), glm::vec2(103.0F, -46.0F)), 4.0F + 1e-4F);
        EXPECT_FLOAT_EQ(p.position.y, 2.0F); // flat ground at the brush entity's height
    }
    // With spacing, painting the same spot twice fills gaps instead of piling up.
    layer.min_spacing = 1.0F;
    s::ScatterStroke again = dab;
    again.seed = 3;
    const auto twice = layer.replay({dab, again});
    for (std::size_t i = 0; i < twice.size(); ++i) {
        for (std::size_t j = i + 1; j < twice.size(); ++j) {
            const glm::vec2 a(twice[i].position.x, twice[i].position.z);
            const glm::vec2 b(twice[j].position.x, twice[j].position.z);
            ASSERT_GE(glm::distance(a, b), 1.0F - 1e-5F);
        }
    }
    EXPECT_LE(twice.size(), 2U * out.size());
}

TEST(ScatterBrush, EraseRemovesTheStrengthFraction) {
    Layer layer;
    layer.min_spacing = 0.0F;
    using enum s::ScatterStrokeOp;
    const s::ScatterStroke fill{.op = add, .centre = {0, 0}, .radius = 20.0F, .density = 2.0F, .seed = 1};
    const auto full = layer.replay({fill});
    const auto cleared = layer.replay({fill, {.op = erase, .centre = {0, 0}, .radius = 5.0F, .strength = 1.0F, .seed = 9}});
    std::size_t inside = 0;
    for (const auto& p : full) inside += glm::distance(glm::vec2(p.position.x, p.position.z), glm::vec2(100, -50)) <= 5.0F;
    EXPECT_EQ(cleared.size(), full.size() - inside);
    const auto half = layer.replay({fill, {.op = erase, .centre = {0, 0}, .radius = 20.0F, .strength = 0.5F, .seed = 9}});
    const double kept = static_cast<double>(half.size()) / static_cast<double>(full.size());
    EXPECT_NEAR(kept, 0.5, 0.03); // ~2500 placements: 3 sigma is about 0.03
    // Erase strength 0 is a no-op.
    EXPECT_EQ(layer.replay({fill, {.op = erase, .centre = {0, 0}, .radius = 20.0F, .strength = 0.0F, .seed = 9}}), full);
}

TEST(ScatterBrush, AddsRespectGroundMasksAndTheLimit) {
    Layer layer;
    layer.ground.sample = [](float x, float) -> std::optional<s::GroundSample> {
        if (x < 100.0F) return std::nullopt; // the western half is not loaded
        return s::GroundSample{7.0F, glm::vec3(0, 1, 0)};
    };
    s::ScatterMask path;
    path.kind = s::ScatterMaskKind::box;
    path.centre = {104.0F, 7.0F, -50.0F};
    path.half_extents = {1.0F, 1.0F, 10.0F};
    layer.masks.entries.push_back({&path, {}});
    const s::ScatterStroke dab{.op = s::ScatterStrokeOp::add, .centre = {0, 0}, .radius = 8.0F, .density = 1.0F, .seed = 4};
    const auto out = layer.replay({dab});
    ASSERT_FALSE(out.empty());
    for (const auto& p : out) {
        EXPECT_GE(p.position.x, 100.0F);
        EXPECT_FALSE(std::abs(p.position.x - 104.0F) <= 1.0F);
        EXPECT_FLOAT_EQ(p.position.y, 7.0F);
    }
    EXPECT_EQ(layer.replay({dab}, 5).size(), 5U);
}

TEST(ScatterBrush, InvalidStrokesAreIgnored) {
    Layer layer;
    EXPECT_TRUE(layer.replay({{.radius = -1.0F}}).empty());
    EXPECT_TRUE(layer.replay({{.radius = std::nanf("")}}).empty());
    EXPECT_TRUE(layer.replay({{.centre = {std::nanf(""), 0}}}).empty());
    EXPECT_TRUE(layer.replay({{.density = std::nanf("")}}).empty());
}

} // namespace
} // namespace quat::test
