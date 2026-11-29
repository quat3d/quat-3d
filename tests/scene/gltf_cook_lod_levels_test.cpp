// Cooked levels of detail (quat-cook --lods, ROADMAP R17.1): solid geometry
// gets edge-collapsed levels within each level's error bound, aggregate
// foliage nested thinned levels that keep its coverage; every level is
// stored in the primitive's QUAT_mesh_lod extension over one vertex buffer.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/asset/mesh_asset.hpp"
#include "engine/cook/gltf_cooker.hpp"
#include "engine/scene/gltf_loader.hpp"
#include "support/expect_ok.hpp"
#include "support/lod_geometry.hpp"
#include "support/temp_dir.hpp"

static_assert(engine::cook::max_lod_levels == engine::asset::max_mesh_lods,
              "the cooker and the runtime must agree on the LOD count");

namespace {

namespace fs = std::filesystem;
using engine::scene::GltfLoader;
using engine::scene::MeshData;
using quat::test::total_area;

engine::cook::CookOptions lod_options(std::size_t lods) {
    engine::cook::CookOptions o;
    o.textures.enabled = false;
    o.meshes.lod_count = lods;
    return o;
}

nlohmann::json glb_json(const fs::path& path) {
    std::ifstream f(path, std::ios::binary);
    std::vector<char> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (bytes.size() < 20) return {};
    std::uint32_t length = 0;
    std::memcpy(&length, bytes.data() + 12, 4);
    if (20 + static_cast<std::size_t>(length) > bytes.size()) return {};
    return nlohmann::json::parse(bytes.begin() + 20, bytes.begin() + 20 + length, nullptr, false);
}

// Level `lod` of submesh 0.
engine::asset::SubMeshLod range(const MeshData& m, std::uint32_t lod) {
    if (lod == 0) return {m.submeshes[0].index_offset, m.submeshes[0].index_count};
    return m.lods[(lod - 1) * m.submeshes.size()];
}

// Height of the level's surface above (x, z), from the triangle whose xz
// projection holds it; nullopt outside the level.
std::optional<float> surface_height(const MeshData& m, engine::asset::SubMeshLod r, float x,
                                    float z) {
    for (std::size_t t = r.index_offset; t + 2 < r.index_offset + r.index_count; t += 3) {
        const glm::vec3 a = m.vertices[m.indices[t]].position;
        const glm::vec3 b = m.vertices[m.indices[t + 1]].position;
        const glm::vec3 c = m.vertices[m.indices[t + 2]].position;
        const float det = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
        if (std::abs(det) < 1e-12F) continue;
        const float u = ((b.z - c.z) * (x - c.x) + (c.x - b.x) * (z - c.z)) / det;
        const float v = ((c.z - a.z) * (x - c.x) + (a.x - c.x) * (z - c.z)) / det;
        const float w = 1.0F - u - v;
        constexpr float eps = -1e-4F;
        if (u >= eps && v >= eps && w >= eps) return u * a.y + v * b.y + w * c.y;
    }
    return std::nullopt;
}

// Centres of the position-welded components (cards) of a level.
std::vector<glm::vec3> card_centres(const MeshData& m, engine::asset::SubMeshLod r) {
    std::map<std::tuple<float, float, float>, std::uint32_t> weld;
    std::vector<glm::vec3> points;
    std::vector<std::uint32_t> parent;
    const auto id = [&](const glm::vec3& p) {
        const auto [it, added] =
            weld.try_emplace({p.x, p.y, p.z}, static_cast<std::uint32_t>(points.size()));
        if (added) {
            points.push_back(p);
            parent.push_back(it->second);
        }
        return it->second;
    };
    const auto root = [&](std::uint32_t v) {
        while (parent[v] != v) v = parent[v] = parent[parent[v]];
        return v;
    };
    for (std::size_t t = r.index_offset; t + 2 < r.index_offset + r.index_count; t += 3) {
        const std::uint32_t a = id(m.vertices[m.indices[t]].position);
        for (std::size_t k = 1; k < 3; ++k) {
            const std::uint32_t b = root(id(m.vertices[m.indices[t + k]].position));
            if (b != root(a)) parent[b] = root(a);
        }
    }
    std::map<std::uint32_t, std::pair<glm::vec3, int>> sum;
    for (std::uint32_t v = 0; v < points.size(); ++v) {
        auto& s = sum[root(v)];
        s.first += points[v];
        ++s.second;
    }
    std::vector<glm::vec3> out;
    for (const auto& [r_id, s] : sum) out.push_back(s.first / static_cast<float>(s.second));
    return out;
}

} // namespace

TEST(GltfCookLodLevels, SolidLevelsShrinkWithinTheirErrorBounds) {
    quat::test::TempDir dir("gltf-lod-levels-hill");
    const quat::test::LodGeometry g = quat::test::hill();
    const fs::path src = quat::test::write_gltf(dir.path(), g, "OPAQUE");
    const fs::path out = dir.path() / "hill.glb";
    const engine::cook::CookOptions o = lod_options(4);
    auto stats = engine::cook::cook_gltf(src, out, o);
    ASSERT_OK(stats);
    EXPECT_EQ(stats->lod_triangles[0], g.indices.size() / 3);

    auto m = GltfLoader::load_mesh_data(out);
    ASSERT_OK(m);
    ASSERT_EQ(m->lod_count, 4U);
    ASSERT_EQ(m->lods.size(), 3U);
    EXPECT_EQ(range(*m, 0).index_count, g.indices.size()); // LOD 0 untouched
    const glm::vec3 size = m->bounds.max - m->bounds.min;
    const float extent = std::max({size.x, size.y, size.z});
    for (std::uint32_t l = 1; l < 4; ++l) {
        const engine::asset::SubMeshLod r = range(*m, l);
        EXPECT_EQ(r.index_count, stats->lod_triangles[l] * 3);
        EXPECT_LT(r.index_count, range(*m, l - 1).index_count) << "level " << l;
        EXPECT_GE(m->lod_error[l], m->lod_error[l - 1]);
        EXPECT_LE(m->lod_error[l], o.meshes.lod_error[l] * 1.01F) << "level " << l;
        // The full surface stays within the bound of every level (a vertical
        // check: the height field's normal is near vertical where it bends).
        const float bound = o.meshes.lod_error[l] * extent * 1.5F + 1e-3F;
        float worst = 0.0F;
        const engine::asset::SubMeshLod lod0 = range(*m, 0);
        for (std::size_t i = lod0.index_offset; i < lod0.index_offset + lod0.index_count; i += 7) {
            const glm::vec3 p = m->vertices[m->indices[i]].position;
            if (const auto y = surface_height(*m, r, p.x, p.z)) {
                worst = std::max(worst, std::abs(*y - p.y));
            }
        }
        EXPECT_LE(worst, bound) << "level " << l;
    }
}

TEST(GltfCookLodLevels, FoliageLevelsKeepCoverageAndAreNested) {
    quat::test::TempDir dir("gltf-lod-levels-leaves");
    const quat::test::LodGeometry g = quat::test::leaves();
    const fs::path src = quat::test::write_gltf(dir.path(), g, "MASK");
    const fs::path out = dir.path() / "leaves.glb";
    const engine::cook::CookOptions o = lod_options(4);
    ASSERT_OK(engine::cook::cook_gltf(src, out, o));
    auto m = GltfLoader::load_mesh_data(out);
    ASSERT_OK(m);
    ASSERT_EQ(m->lod_count, 4U);

    const engine::asset::SubMeshLod lod0 = range(*m, 0);
    EXPECT_EQ(lod0.index_count, g.indices.size());
    const double area0 = total_area(*m, lod0.index_offset, lod0.index_count);
    // LOD 0 keeps every card at its own size (grown cards are copies).
    EXPECT_NEAR(area0, 4096.0 * 0.06 * 0.06, 1e-3 * area0);
    // LOD 0's vertices come first in the shared vertex buffer.
    std::set<std::uint32_t> lod0_vertices(m->indices.begin() + lod0.index_offset,
                                          m->indices.begin() + lod0.index_offset + lod0.index_count);
    EXPECT_EQ(*lod0_vertices.rbegin() + 1, lod0_vertices.size());

    std::vector<glm::vec3> finer = card_centres(*m, lod0);
    for (std::uint32_t l = 1; l < 4; ++l) {
        const engine::asset::SubMeshLod r = range(*m, l);
        const double share = static_cast<double>(r.index_count) / lod0.index_count;
        EXPECT_NEAR(share, o.meshes.lod_ratio[l], o.meshes.lod_ratio[l] * 0.2) << "level " << l;
        EXPECT_EQ(r.index_count % 6, 0U); // whole cards
        // Coverage: the grown survivors keep the canopy's total area.
        EXPECT_NEAR(total_area(*m, r.index_offset, r.index_count) / area0, 1.0, 0.15)
            << "level " << l;
        EXPECT_GT(m->lod_error[l], m->lod_error[l - 1]);
        for (std::size_t i = r.index_offset; i < r.index_offset + r.index_count; ++i) {
            ASSERT_LT(m->indices[i], m->vertices.size());
        }
        // Nested: every card of this level is (a grown copy of) a card of
        // the finer one, about the same centre.
        const std::vector<glm::vec3> coarser = card_centres(*m, r);
        EXPECT_EQ(coarser.size() * 6, r.index_count);
        std::size_t unmatched = 0;
        for (const glm::vec3& c : coarser) {
            const bool found = std::any_of(finer.begin(), finer.end(), [&](const glm::vec3& f) {
                return glm::length(f - c) < 2e-3F;
            });
            unmatched += found ? 0 : 1;
        }
        EXPECT_EQ(unmatched, 0U) << "level " << l;
        finer = coarser;
    }
}

TEST(GltfCookLodLevels, LevelsLeaveLodZeroAsCookedWithoutThem) {
    quat::test::TempDir dir("gltf-lod-levels-lod0");
    const quat::test::LodGeometry g = quat::test::leaves(512);
    const fs::path src = quat::test::write_gltf(dir.path(), g, "MASK");
    ASSERT_OK(engine::cook::cook_gltf(src, dir.path() / "one.glb", lod_options(1)));
    ASSERT_OK(engine::cook::cook_gltf(src, dir.path() / "four.glb", lod_options(4)));
    auto one = GltfLoader::load_mesh_data(dir.path() / "one.glb");
    auto four = GltfLoader::load_mesh_data(dir.path() / "four.glb");
    ASSERT_OK(one);
    ASSERT_OK(four);
    EXPECT_EQ(one->lod_count, 1U);
    EXPECT_TRUE(one->lods.empty());
    EXPECT_EQ(four->lod_count, 4U);
    EXPECT_EQ(one->indices.size(), range(*four, 0).index_count);
    EXPECT_NEAR(total_area(*one), total_area(*four, 0, range(*four, 0).index_count),
                1e-4 * total_area(*one));
    EXPECT_GT(four->vertices.size(), one->vertices.size()); // grown copies appended
}

TEST(GltfCookLodLevels, ExtensionIsUsedButNotRequired) {
    quat::test::TempDir dir("gltf-lod-levels-ext");
    const quat::test::LodGeometry g = quat::test::hill(32);
    const fs::path src = quat::test::write_gltf(dir.path(), g, "OPAQUE");
    const fs::path out = dir.path() / "hill.glb";
    ASSERT_OK(engine::cook::cook_gltf(src, out, lod_options(3)));
    const nlohmann::json j = glb_json(out);
    ASSERT_TRUE(j.is_object());
    const auto has = [&](const char* list) {
        return j.contains(list) &&
               std::find(j[list].begin(), j[list].end(), "QUAT_mesh_lod") != j[list].end();
    };
    EXPECT_TRUE(has("extensionsUsed"));
    EXPECT_FALSE(has("extensionsRequired"));
    const nlohmann::json& levels =
        j["meshes"][0]["primitives"][0]["extensions"]["QUAT_mesh_lod"]["levels"];
    ASSERT_TRUE(levels.is_array());
    ASSERT_EQ(levels.size(), 2U);
    for (const auto& level : levels) {
        ASSERT_TRUE(level["indices"].is_number_unsigned());
        ASSERT_TRUE(level["error"].is_number());
        EXPECT_GE(level["error"].get<double>(), 0.0);
        EXPECT_LT(level["indices"].get<std::size_t>(), j["accessors"].size());
    }
}

TEST(GltfCookLodLevels, LevelsComposeWithSimplify) {
    quat::test::TempDir dir("gltf-lod-levels-simplify");
    const quat::test::LodGeometry g = quat::test::hill();
    const fs::path src = quat::test::write_gltf(dir.path(), g, "OPAQUE");
    engine::cook::CookOptions o = lod_options(3);
    o.meshes.simplify_ratio = 0.5F;
    auto stats = engine::cook::cook_gltf(src, dir.path() / "hill.glb", o);
    ASSERT_OK(stats);
    EXPECT_LE(stats->lod_triangles[0], g.indices.size() / 3 / 2 + 2);
    EXPECT_LT(stats->lod_triangles[1], stats->lod_triangles[0]);
    EXPECT_LT(stats->lod_triangles[2], stats->lod_triangles[1]);
    EXPECT_EQ(stats->lod_triangles[3], 0U);
}

TEST(GltfCookLodLevels, FoliageLevelsShrinkAfterSimplify) {
    // The Poly Haven foliage is cooked `--simplify 0.15 --lods 4`: the
    // in-place thinning keeps the cards whose hash is lowest, and the levels
    // must still take their share of those survivors (an absolute hash
    // threshold kept all of them at 0.5 and 0.25 of LOD 0).
    quat::test::TempDir dir("gltf-lod-levels-leaves-simplify");
    const quat::test::LodGeometry g = quat::test::leaves();
    const fs::path src = quat::test::write_gltf(dir.path(), g, "MASK");
    engine::cook::CookOptions o = lod_options(4);
    o.meshes.simplify_ratio = 0.15F;
    auto stats = engine::cook::cook_gltf(src, dir.path() / "leaves.glb", o);
    ASSERT_OK(stats);
    const double lod0 = static_cast<double>(stats->lod_triangles[0]);
    EXPECT_NEAR(lod0, 0.15 * static_cast<double>(g.indices.size() / 3), 0.03 * lod0 + 4.0);
    for (std::size_t l = 1; l < 4; ++l) {
        const double want = lod0 * static_cast<double>(o.meshes.lod_ratio[l]);
        EXPECT_NEAR(static_cast<double>(stats->lod_triangles[l]), want, 0.1 * want + 4.0)
            << "level " << l;
    }
}

TEST(GltfCookLodLevels, LodCountOutOfRangeIsRejected) {
    quat::test::TempDir dir("gltf-lod-levels-range");
    const fs::path src = quat::test::write_gltf(dir.path(), quat::test::hill(16), "OPAQUE");
    EXPECT_ERR(engine::cook::cook_gltf(src, dir.path() / "a.glb", lod_options(0)));
    EXPECT_ERR(engine::cook::cook_gltf(src, dir.path() / "b.glb",
                                       lod_options(engine::cook::max_lod_levels + 1)));
}

TEST(GltfCookLodLevels, SeamBlockedLevelsFallBackToClusteringWithinTheBound) {
    // Every triangle its own UV island: seams block edge collapse, so the
    // levels come from meshopt_simplifySloppy — only within their bound.
    const quat::test::LodGeometry w = quat::test::hill(32);
    quat::test::LodGeometry g;
    for (std::size_t t = 0; t < w.indices.size(); ++t) {
        const std::uint32_t v = w.indices[t];
        g.positions.insert(g.positions.end(),
                           {w.positions[v * 3], w.positions[v * 3 + 1], w.positions[v * 3 + 2]});
        g.normals.insert(g.normals.end(),
                         {w.normals[v * 3], w.normals[v * 3 + 1], w.normals[v * 3 + 2]});
        g.uvs.insert(g.uvs.end(), {static_cast<float>((t / 3) % 97) / 97.0F,
                                   static_cast<float>(t % 3) * 0.3F});
        g.indices.push_back(static_cast<std::uint32_t>(t));
    }
    quat::test::TempDir dir("gltf-lod-levels-seams");
    const fs::path src = quat::test::write_gltf(dir.path(), g, "OPAQUE");
    const fs::path out = dir.path() / "seams.glb";
    engine::cook::CookOptions o = lod_options(3);
    o.meshes.lod_error = {0.0F, 0.05F, 0.05F, 0.05F};
    auto stats = engine::cook::cook_gltf(src, out, o);
    ASSERT_OK(stats);
    EXPECT_LT(stats->lod_triangles[2], stats->lod_triangles[0] / 2);
    auto m = GltfLoader::load_mesh_data(out);
    ASSERT_OK(m);
    ASSERT_EQ(m->lod_count, 3U);
    EXPECT_LE(m->lod_error[2], 0.05F * 1.01F);
    const glm::vec3 size = m->bounds.max - m->bounds.min;
    const float bound = 0.05F * std::max({size.x, size.y, size.z}) * 1.5F;
    const engine::asset::SubMeshLod lod0 = range(*m, 0);
    for (std::size_t i = lod0.index_offset; i < lod0.index_offset + lod0.index_count; i += 5) {
        const glm::vec3 p = m->vertices[m->indices[i]].position;
        if (const auto y = surface_height(*m, range(*m, 2), p.x, p.z)) {
            EXPECT_LE(std::abs(*y - p.y), bound);
        }
    }
}

TEST(GltfCookLodLevels, TightBoundKeepsTheShapeAndSharesUnchangedLevels) {
    // A bound edge collapse cannot meet leaves the level at its finer
    // level's triangles; it then shares that level's index accessor.
    quat::test::TempDir dir("gltf-lod-levels-tight");
    const quat::test::LodGeometry g = quat::test::hill(32);
    const fs::path src = quat::test::write_gltf(dir.path(), g, "OPAQUE");
    const fs::path out = dir.path() / "hill.glb";
    engine::cook::CookOptions o = lod_options(4);
    o.meshes.lod_error = {0.0F, 1e-7F, 1e-7F, 1e-7F};
    auto stats = engine::cook::cook_gltf(src, out, o);
    ASSERT_OK(stats);
    const nlohmann::json j = glb_json(out);
    const nlohmann::json& prim = j["meshes"][0]["primitives"][0];
    const nlohmann::json& levels = prim["extensions"]["QUAT_mesh_lod"]["levels"];
    ASSERT_EQ(levels.size(), 3U);
    std::size_t finer = prim["indices"].get<std::size_t>();
    for (std::size_t l = 0; l < 3; ++l) {
        EXPECT_LE(stats->lod_triangles[l + 1], stats->lod_triangles[l]);
        const std::size_t accessor = levels[l]["indices"].get<std::size_t>();
        if (stats->lod_triangles[l + 1] == stats->lod_triangles[l]) {
            EXPECT_EQ(accessor, finer) << "level " << l + 1;
        }
        EXPECT_LE(levels[l]["error"].get<double>(), 1e-7 * 16.0 * 1.01);
        finer = accessor;
    }
    auto m = GltfLoader::load_mesh_data(out);
    ASSERT_OK(m);
    EXPECT_EQ(m->lod_count, 4U);
    for (const std::uint32_t i : m->indices) ASSERT_LT(i, m->vertices.size());
}
