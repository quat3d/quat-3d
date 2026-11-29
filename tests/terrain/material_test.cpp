// Terrain material blend rules (R26.1): rule coverage, bottom-to-top
// compositing, painted weights, height blending and the presets.

#include <gtest/gtest.h>

#include <algorithm>
#include <numeric>
#include <string_view>

#include "engine/terrain/material.hpp"

namespace {

using engine::terrain::AltitudeRef;
using engine::terrain::LayerRule;
using engine::terrain::LayerWeights;
using engine::terrain::LayerPaint;
using engine::terrain::SurfacePoint;
using engine::terrain::TerrainMaterial;

float sum(const LayerWeights& w) { return std::accumulate(w.begin(), w.end(), 0.0F); }

// Index of the layer called `name` (presets gain painted-only layers, so
// tests look layers up by name rather than position).
std::size_t layer_index(const TerrainMaterial& m, std::string_view name) {
    for (std::size_t i = 0; i < m.layers.size(); ++i) {
        if (m.layers[i].name == name) return i;
    }
    ADD_FAILURE() << "no layer " << name;
    return 0;
}

SurfacePoint flat_point(float height = 0.0F) {
    SurfacePoint p;
    p.height_m = height;
    p.snowline_m = 100.0F;
    p.noise = 0.5F; // no jitter
    return p;
}

// grass (0) < rock on slopes (1) < snow above the snowline (2).
TerrainMaterial three_layers() {
    TerrainMaterial m;
    m.layers.resize(3);
    m.layers[1].rule.slope_deg = {35.0F, 90.0F};
    m.layers[1].rule.slope_softness_deg = 5.0F;
    m.layers[2].rule.altitude_m = {0.0F, 100000.0F};
    m.layers[2].rule.altitude_softness_m = 10.0F;
    m.layers[2].rule.altitude_ref = AltitudeRef::snowline;
    return m;
}

TEST(TerrainMaterial, SlopeBandSelectsLayer) {
    const TerrainMaterial m = three_layers();
    SurfacePoint p = flat_point();
    p.slope_deg = 5.0F;
    LayerWeights w = engine::terrain::layer_weights(m, p);
    EXPECT_FLOAT_EQ(w[0], 1.0F);
    EXPECT_FLOAT_EQ(w[1], 0.0F);

    p.slope_deg = 60.0F;
    w = engine::terrain::layer_weights(m, p);
    EXPECT_FLOAT_EQ(w[1], 1.0F);
    EXPECT_FLOAT_EQ(w[0], 0.0F);

    p.slope_deg = 35.0F; // edge centre: half covered
    w = engine::terrain::layer_weights(m, p);
    EXPECT_NEAR(w[1], 0.5F, 1e-5F);
    EXPECT_NEAR(sum(w), 1.0F, 1e-5F);
}

TEST(TerrainMaterial, OpenSlopeEdgeDoesNotFadeFlatGround) {
    LayerRule r; // slope 0..90: open on both sides
    SurfacePoint p = flat_point();
    p.slope_deg = 0.0F;
    EXPECT_FLOAT_EQ(engine::terrain::rule_coverage(r, p), 1.0F);
    p.slope_deg = 90.0F;
    EXPECT_FLOAT_EQ(engine::terrain::rule_coverage(r, p), 1.0F);
}

TEST(TerrainMaterial, AltitudeFollowsSnowline) {
    const TerrainMaterial m = three_layers();
    SurfacePoint p = flat_point(150.0F); // 50 m above the snowline at 100
    EXPECT_FLOAT_EQ(engine::terrain::layer_weights(m, p)[2], 1.0F);
    p.height_m = 50.0F;
    EXPECT_FLOAT_EQ(engine::terrain::layer_weights(m, p)[2], 0.0F);
    p.snowline_m = 20.0F; // the snowline drops below the point
    EXPECT_FLOAT_EQ(engine::terrain::layer_weights(m, p)[2], 1.0F);
}

TEST(TerrainMaterial, TopLayerCoversLowerOnes) {
    const TerrainMaterial m = three_layers();
    SurfacePoint p = flat_point(200.0F);
    p.slope_deg = 60.0F; // rock slope above the snowline: snow (top) wins
    const LayerWeights w = engine::terrain::layer_weights(m, p);
    EXPECT_FLOAT_EQ(w[2], 1.0F);
    EXPECT_FLOAT_EQ(w[1], 0.0F);
    EXPECT_FLOAT_EQ(w[0], 0.0F);
}

TEST(TerrainMaterial, NoiseJittersTheBandEdge) {
    const TerrainMaterial m = three_layers();
    SurfacePoint p = flat_point();
    p.slope_deg = 35.0F;
    p.noise = 0.0F;
    const float low = engine::terrain::layer_weights(m, p)[1];
    p.noise = 1.0F;
    const float high = engine::terrain::layer_weights(m, p)[1];
    EXPECT_LT(low, 0.5F);
    EXPECT_GT(high, 0.5F);
}

TEST(TerrainMaterial, FlowAndConcavityAffinities) {
    LayerRule r;
    r.flow = 1.0F;
    SurfacePoint p = flat_point();
    p.flow = 0.1F;
    EXPECT_FLOAT_EQ(engine::terrain::rule_coverage(r, p), 0.0F);
    p.flow = 0.9F;
    EXPECT_FLOAT_EQ(engine::terrain::rule_coverage(r, p), 1.0F);
    r.flow = -1.0F; // dry ground only
    EXPECT_FLOAT_EQ(engine::terrain::rule_coverage(r, p), 0.0F);

    LayerRule ridge;
    ridge.concavity = -1.0F;
    p.concavity = -0.8F;
    EXPECT_FLOAT_EQ(engine::terrain::rule_coverage(ridge, p), 1.0F);
    p.concavity = 0.8F;
    EXPECT_FLOAT_EQ(engine::terrain::rule_coverage(ridge, p), 0.0F);
    ridge.concavity = -0.5F; // half affinity keeps half the coverage in a gully
    EXPECT_NEAR(engine::terrain::rule_coverage(ridge, p), 0.5F, 1e-6F);
}

TEST(TerrainMaterial, PaintOverridesRules) {
    TerrainMaterial m = three_layers();
    m.layers[1].rule.paint = LayerPaint::r;
    SurfacePoint p = flat_point();
    p.paint = {1.0F, 0.0F, 0.0F, 0.0F};
    LayerWeights w = engine::terrain::layer_weights(m, p);
    EXPECT_FLOAT_EQ(w[1], 1.0F);
    EXPECT_FLOAT_EQ(w[0], 0.0F);
    p.paint.r = 0.25F;
    w = engine::terrain::layer_weights(m, p);
    EXPECT_FLOAT_EQ(w[1], 0.25F);
    EXPECT_FLOAT_EQ(w[0], 0.75F);
    EXPECT_NEAR(sum(w), 1.0F, 1e-6F);
}

// Painted ground lies under the layers above the topmost painted one: a
// path painted above the snowline is snowed over (G19.1's "under the snow").
TEST(TerrainMaterial, PaintStaysUnderTheSnow) {
    TerrainMaterial m = three_layers();
    m.layers[1].rule.paint = LayerPaint::r;
    SurfacePoint p = flat_point(200.0F); // well above the snowline
    p.paint = {1.0F, 0.0F, 0.0F, 0.0F};
    const LayerWeights w = engine::terrain::layer_weights(m, p);
    EXPECT_FLOAT_EQ(w[2], 1.0F);
    EXPECT_FLOAT_EQ(w[1], 0.0F);

    p = flat_point(100.0F); // snowline: half snow, the paint takes the rest
    p.paint = {1.0F, 0.0F, 0.0F, 0.0F};
    const LayerWeights half = engine::terrain::layer_weights(m, p);
    EXPECT_NEAR(half[2], 0.5F, 1e-5F);
    EXPECT_NEAR(half[1], 0.5F, 1e-5F);
    EXPECT_FLOAT_EQ(half[0], 0.0F);
}

// Every preset gives the terrain edit channels (docs/terrain-edits.md) their
// meaning: r path dirt, g gravel, b garden soil.
TEST(TerrainMaterial, PresetsPaintDirtGravelAndSoil) {
    for (const std::string_view name : engine::terrain::material_preset_names) {
        const auto m = engine::terrain::material_preset(name);
        ASSERT_TRUE(m.has_value()) << name;
        for (const LayerPaint c : {LayerPaint::r, LayerPaint::g, LayerPaint::b}) {
            SurfacePoint p = flat_point();
            p.slope_deg = 5.0F;
            p.paint = {c == LayerPaint::r ? 1.0F : 0.0F, c == LayerPaint::g ? 1.0F : 0.0F,
                       c == LayerPaint::b ? 1.0F : 0.0F, 1.0F};
            const LayerWeights w = engine::terrain::layer_weights(*m, p);
            const auto top = static_cast<std::size_t>(
                std::max_element(w.begin(), w.end()) - w.begin());
            ASSERT_LT(top, m->layers.size()) << name;
            const auto& l = m->layers[top];
            EXPECT_EQ(l.rule.paint, c) << name << " " << l.name;
            EXPECT_NEAR(w[top], 1.0F, 1e-5F) << name << " " << l.name;
            if (c == LayerPaint::g) EXPECT_EQ(l.name, "gravel") << name;
            if (c == LayerPaint::b) EXPECT_EQ(l.name, "soil") << name;
        }
    }
}

TEST(TerrainMaterial, HeightBlendFavoursTallerLayer) {
    LayerWeights w{};
    w[0] = 0.5F;
    w[1] = 0.5F;
    const float heights[] = {0.2F, 0.8F, 1.0F, 1.0F, 1.0F, 1.0F, 1.0F, 1.0F};
    const LayerWeights crisp = engine::terrain::height_blend(w, heights, 0.1F);
    EXPECT_FLOAT_EQ(crisp[1], 1.0F); // rock 0.6 higher, depth 0.1: grass gone
    EXPECT_FLOAT_EQ(crisp[0], 0.0F);
    for (std::size_t i = 2; i < crisp.size(); ++i) EXPECT_EQ(crisp[i], 0.0F); // zero weight stays 0

    const LayerWeights soft = engine::terrain::height_blend(w, heights, 1.0F);
    EXPECT_GT(soft[0], 0.0F);
    EXPECT_GT(soft[1], soft[0]);
    EXPECT_NEAR(sum(soft), 1.0F, 1e-6F);

    const float equal[] = {0.5F, 0.5F, 0, 0, 0, 0, 0, 0};
    const LayerWeights even = engine::terrain::height_blend(w, equal, 0.2F);
    EXPECT_NEAR(even[0], 0.5F, 1e-6F);
}

TEST(TerrainMaterial, PresetsAreValid) {
    for (const std::string_view name : engine::terrain::material_preset_names) {
        const auto m = engine::terrain::material_preset(name);
        ASSERT_TRUE(m.has_value()) << name;
        EXPECT_EQ(m->preset, name);
        EXPECT_GE(m->layers.size(), 3U) << name;
        EXPECT_LE(m->layers.size(), engine::terrain::max_material_layers) << name;
        for (const auto& l : m->layers) {
            EXPECT_TRUE(engine::terrain::is_texture_set(l.texture_set)) << name << " " << l.name;
        }
        // Flat, dry, low ground is mostly the base layer.
        const LayerWeights w = engine::terrain::layer_weights(*m, flat_point());
        EXPECT_EQ(std::max_element(w.begin(), w.end()), w.begin()) << name;
        EXPECT_NEAR(sum(w), 1.0F, 1e-5F) << name;
    }
    EXPECT_TRUE(engine::terrain::material_preset("Temperate Meadow").has_value());
    EXPECT_FALSE(engine::terrain::material_preset("lunar").has_value());
    EXPECT_EQ(engine::terrain::default_terrain_material().preset, "temperate_meadow");
}

TEST(TerrainMaterial, LayerStackEdits) {
    TerrainMaterial m = engine::terrain::default_terrain_material();
    const std::size_t n = m.layers.size();
    EXPECT_TRUE(engine::terrain::add_material_layer(m, "sand"));
    ASSERT_EQ(m.layers.size(), n + 1);
    EXPECT_EQ(m.layers.back().texture_set, "sand");
    EXPECT_FALSE(engine::terrain::add_material_layer(m, "lava"));
    EXPECT_TRUE(engine::terrain::move_material_layer(m, n, -1));
    EXPECT_EQ(m.layers[n - 1].texture_set, "sand");
    EXPECT_FALSE(engine::terrain::move_material_layer(m, 0, -1));
    EXPECT_FALSE(engine::terrain::move_material_layer(m, n, 1)); // already on top
    EXPECT_TRUE(engine::terrain::remove_material_layer(m, n - 1));
    EXPECT_EQ(m.layers.size(), n);
    while (m.layers.size() < engine::terrain::max_material_layers) {
        ASSERT_TRUE(engine::terrain::add_material_layer(m, "rock"));
    }
    EXPECT_FALSE(engine::terrain::add_material_layer(m, "rock"));
    while (m.layers.size() > 1) ASSERT_TRUE(engine::terrain::remove_material_layer(m, 0));
    EXPECT_FALSE(engine::terrain::remove_material_layer(m, 0)); // keeps the base layer
}

TEST(TerrainMaterial, MeadowPutsRockOnCliffsAndSnowUpHigh) {
    const TerrainMaterial m = engine::terrain::default_terrain_material();
    const std::size_t rock = layer_index(m, "rock");
    const std::size_t snow = layer_index(m, "snow");
    SurfacePoint p = flat_point();
    p.slope_deg = 55.0F;
    const LayerWeights cliff = engine::terrain::layer_weights(m, p);
    EXPECT_GT(cliff[rock], 0.99F);
    p.slope_deg = 10.0F;
    p.height_m = 300.0F;        // well above the snowline
    EXPECT_GT(engine::terrain::layer_weights(m, p)[snow], 0.99F);
    p.height_m = 0.0F;
    p.flow = 0.95F;             // a wet gully
    p.concavity = 0.6F;
    EXPECT_GT(engine::terrain::layer_weights(m, p)[layer_index(m, "dirt")], 0.6F); // bare dirt
}

// Issue #59's altitude-aware limit: snow holds on steeper slopes higher above
// the snowline (issue #156: the meadow preset's peaks lost their snow).
TEST(TerrainMaterial, SnowSlopeLimitRisesWithAltitude) {
    LayerRule snow;
    snow.slope_deg = {0.0F, 50.0F};
    snow.slope_softness_deg = 2.0F;
    snow.altitude_m = {0.0F, 100000.0F};
    snow.altitude_ref = AltitudeRef::snowline;
    snow.altitude_softness_m = 1.0F;
    snow.slope_rise_deg = 10.0F;
    snow.slope_rise_m = 200.0F;
    SurfacePoint p = flat_point(110.0F); // 10 m above the snowline at 100
    p.slope_deg = 56.0F;
    EXPECT_FLOAT_EQ(engine::terrain::rule_coverage(snow, p), 0.0F); // limit ~50.5
    p.height_m = 400.0F;                                            // 300 m above: limit 60
    EXPECT_FLOAT_EQ(engine::terrain::rule_coverage(snow, p), 1.0F);
    p.slope_deg = 65.0F; // past the raised limit: bare rock
    EXPECT_FLOAT_EQ(engine::terrain::rule_coverage(snow, p), 0.0F);
    snow.slope_rise_deg = 0.0F; // no rise: the plain band
    p.slope_deg = 56.0F;
    EXPECT_FLOAT_EQ(engine::terrain::rule_coverage(snow, p), 0.0F);
}

TEST(TerrainMaterial, MeadowPeaksKeepTheirSnow) {
    const TerrainMaterial m = engine::terrain::default_terrain_material();
    const std::size_t snow = layer_index(m, "snow");
    SurfacePoint p = flat_point();
    p.snowline_m = 500.0F;
    p.slope_deg = 55.0F; // limit 50 +- 4 at the snowline, 60 +- 4 200 m up
    p.height_m = 750.0F; // a steep face 250 m above the snowline
    EXPECT_GT(engine::terrain::layer_weights(m, p)[snow], 0.99F);
    p.height_m = 505.0F; // the same face just above the snowline sheds it
    EXPECT_LT(engine::terrain::layer_weights(m, p)[snow], 0.01F);
    p.slope_deg = 70.0F; // sheer faces stay rock at any height
    p.height_m = 900.0F;
    EXPECT_GT(engine::terrain::layer_weights(m, p)[layer_index(m, "rock")], 0.99F);
}

// The per-pixel texture budget (review of #150): at most
// max_sampled_layers layers survive, the strongest, renormalised.
TEST(TerrainMaterial, LayerWeightsKeepTheStrongestFour) {
    LayerWeights w{};
    w = {0.30F, 0.05F, 0.20F, 0.02F, 0.15F, 0.18F, 0.10F, 0.0F};
    engine::terrain::cap_layer_weights(w, engine::terrain::max_sampled_layers);
    EXPECT_EQ(std::count_if(w.begin(), w.end(), [](float v) { return v > 0.0F; }), 4);
    EXPECT_EQ(w[1], 0.0F);
    EXPECT_EQ(w[3], 0.0F);
    EXPECT_EQ(w[6], 0.0F);
    EXPECT_NEAR(sum(w), 1.0F, 1e-6F);
    EXPECT_NEAR(w[0] / w[2], 0.30F / 0.20F, 1e-5F); // proportions kept

    // Within budget: untouched.
    LayerWeights few{};
    few[0] = 0.6F;
    few[2] = 0.4F;
    const LayerWeights before = few;
    engine::terrain::cap_layer_weights(few, engine::terrain::max_sampled_layers);
    EXPECT_EQ(few, before);

    // Through layer_weights: eight overlapping layers sample four.
    TerrainMaterial m;
    m.layers.resize(8);
    for (std::size_t i = 1; i < m.layers.size(); ++i) {
        m.layers[i].rule.strength = 0.3F;
        m.layers[i].rule.noise = 0.0F;
    }
    const LayerWeights lw = engine::terrain::layer_weights(m, flat_point());
    EXPECT_LE(std::count_if(lw.begin(), lw.end(), [](float v) { return v > 0.0F; }), 4);
    EXPECT_NEAR(sum(lw), 1.0F, 1e-5F);

    // A lower budget (low-end setting) samples fewer.
    m.sampled_layers = 2;
    const LayerWeights two = engine::terrain::layer_weights(m, flat_point());
    EXPECT_LE(std::count_if(two.begin(), two.end(), [](float v) { return v > 0.0F; }), 2);
    EXPECT_NEAR(sum(two), 1.0F, 1e-5F);
}

} // namespace
