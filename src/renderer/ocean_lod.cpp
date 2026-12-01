// The ocean surface mesh's LOD selection — see
// include/engine/renderer/ocean_lod.hpp. lib/ocean_surface.slang evaluates
// ocean_vertex() for every drawn vertex.

#include "engine/renderer/ocean_lod.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace engine::renderer {

namespace {

struct Box {
    glm::vec3 lo{0.0F};
    glm::vec3 hi{0.0F};
};

float box_distance(const Box& b) {
    const glm::vec3 d = glm::max(glm::max(b.lo, -b.hi), glm::vec3(0.0F));
    return glm::length(d);
}

bool box_in_frustum(const std::array<glm::vec4, 6>& planes, const Box& b) {
    for (const glm::vec4& p : planes) {
        if (glm::vec3(p) == glm::vec3(0.0F)) continue;
        const glm::vec3 v(p.x >= 0.0F ? b.hi.x : b.lo.x, p.y >= 0.0F ? b.hi.y : b.lo.y,
                          p.z >= 0.0F ? b.hi.z : b.lo.z);
        if (glm::dot(glm::vec3(p), v) + p.w < 0.0F) return false;
    }
    return true;
}

class Selector {
public:
    Selector(const OceanLodLevels& levels, const OceanLodView& view, std::vector<OceanPatch>& out)
        : levels_(levels), view_(view), out_(out) {}

    // Node / quadrant with lattice corner `c` (in level-0 cells) and side
    // `quads` level-0 cells.
    [[nodiscard]] Box box(glm::i64vec2 c, std::int64_t quads) const {
        const double cell = levels_.cell0_m;
        const double ext = view_.wave_extent_m;
        Box b;
        b.lo = glm::vec3(static_cast<float>(static_cast<double>(c.x) * cell - view_.eye.x - ext),
                         static_cast<float>(view_.sea_level - ext - view_.eye.y),
                         static_cast<float>(static_cast<double>(c.y) * cell - view_.eye.z - ext));
        b.hi = glm::vec3(
            static_cast<float>(static_cast<double>(c.x + quads) * cell - view_.eye.x + ext),
            static_cast<float>(view_.sea_level + ext - view_.eye.y),
            static_cast<float>(static_cast<double>(c.y + quads) * cell - view_.eye.z + ext));
        return b;
    }

    void emit(glm::i64vec2 c, std::uint32_t level) {
        const std::int64_t quads = static_cast<std::int64_t>(k_ocean_patch_quads) << level;
        const Box b = box(c, quads);
        if (!box_in_frustum(view_.frustum, b)) return;
        if (box_distance(b) > levels_.range(levels_.count - 1)) return;
        const double cell = levels_.cell0_m;
        out_.push_back({glm::vec2(static_cast<float>(static_cast<double>(c.x) * cell - view_.eye.x),
                                  static_cast<float>(static_cast<double>(c.y) * cell - view_.eye.z)),
                        levels_.cell(level), level});
    }

    void emit_quadrants(glm::i64vec2 c, std::uint32_t level) {
        const std::int64_t half = static_cast<std::int64_t>(k_ocean_patch_quads) << level;
        for (std::int64_t j = 0; j < 2; ++j) {
            for (std::int64_t i = 0; i < 2; ++i) emit(c + glm::i64vec2(i * half, j * half), level);
        }
    }

    // Strugar's LODSelect: false when the node lies outside its level's range
    // (its parent draws that quadrant at the parent's level).
    bool select(glm::i64vec2 c, std::uint32_t level) {
        const std::int64_t quads = static_cast<std::int64_t>(2 * k_ocean_patch_quads) << level;
        const Box b = box(c, quads);
        const float d = box_distance(b);
        if (d > levels_.range(level)) return false;
        if (!box_in_frustum(view_.frustum, b)) return true; // handled: nothing visible
        if (level == 0 || d > levels_.range(level - 1)) {
            emit_quadrants(c, level);
            return true;
        }
        const std::int64_t half = quads / 2;
        for (std::int64_t j = 0; j < 2; ++j) {
            for (std::int64_t i = 0; i < 2; ++i) {
                const glm::i64vec2 child = c + glm::i64vec2(i * half, j * half);
                if (!select(child, level - 1)) emit(child, level);
            }
        }
        return true;
    }

private:
    const OceanLodLevels& levels_;
    const OceanLodView& view_;
    std::vector<OceanPatch>& out_;
};

} // namespace

float ocean_min_lod_ratio(float morph_start) {
    // The node's 3D diagonal must fit inside the morph-free part of the range.
    return std::sqrt(3.0F) / std::clamp(morph_start, 0.05F, 0.95F);
}

OceanLodLevels ocean_lod_levels(const OceanLodConfig& config) {
    OceanLodLevels out;
    out.cell0_m = std::max(config.cell0_m, 0.01F);
    out.morph_start = std::clamp(config.morph_start, 0.05F, 0.95F);
    const float ratio = std::max(config.lod_ratio, ocean_min_lod_ratio(out.morph_start));
    out.range0_m = ratio * out.cell0_m * static_cast<float>(2 * k_ocean_patch_quads);
    out.count = 1;
    while (out.count < k_ocean_max_levels && out.range(out.count - 1) < config.view_distance_m) {
        ++out.count;
    }
    return out;
}

std::vector<OceanPatch> ocean_select(const OceanLodLevels& levels, const OceanLodView& view) {
    std::vector<OceanPatch> out;
    if (levels.count == 0) return out;
    const std::uint32_t top = levels.count - 1;
    const std::int64_t root_quads = static_cast<std::int64_t>(2 * k_ocean_patch_quads) << top;
    const double root_m = static_cast<double>(root_quads) * levels.cell0_m;
    const double reach = levels.range(top);
    const auto span = [&](double e) {
        return std::pair(static_cast<std::int64_t>(std::floor((e - reach) / root_m)),
                         static_cast<std::int64_t>(std::floor((e + reach) / root_m)));
    };
    const auto [x0, x1] = span(view.eye.x);
    const auto [z0, z1] = span(view.eye.z);
    Selector sel(levels, view, out);
    for (std::int64_t z = z0; z <= z1; ++z) {
        for (std::int64_t x = x0; x <= x1; ++x) {
            (void)sel.select(glm::i64vec2(x * root_quads, z * root_quads), top);
        }
    }
    std::ranges::sort(out, {}, [](const OceanPatch& p) {
        return std::tuple(p.level, p.corner_rel.y, p.corner_rel.x);
    });
    return out;
}

OceanVertex ocean_vertex(const OceanLodLevels& levels, const OceanLodView& view,
                         const OceanPatch& patch, std::uint32_t gx, std::uint32_t gz) {
    glm::vec2 p = patch.corner_rel + glm::vec2(static_cast<float>(gx), static_cast<float>(gz)) * patch.cell;
    const float dy = view.sea_level - static_cast<float>(view.eye.y);
    const float d = std::sqrt(p.x * p.x + dy * dy + p.y * p.y);
    const float range = levels.range(patch.level);
    const float prev = patch.level == 0 ? 0.0F : levels.range(patch.level - 1);
    const float start = prev + levels.morph_start * (range - prev);
    const float k = std::clamp((d - start) / (range - start), 0.0F, 1.0F);
    // Odd grid coordinates slide onto their lower even neighbour.
    p.x -= static_cast<float>(gx & 1U) * patch.cell * k;
    p.y -= static_cast<float>(gz & 1U) * patch.cell * k;
    return {p, k};
}

} // namespace engine::renderer
