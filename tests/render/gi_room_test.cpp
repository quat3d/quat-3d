// WORK IN PROGRESS (#413, disabled until it asserts): gi-room
// (assets/scenes/gi_room.json) under the probe volume: the pillar
// and the floor around it against a dense-probe reference (#413).

#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "render/gi_fixtures.hpp"
#include "support/expect_ok.hpp"
#include "support/volume_readback.hpp"

namespace {

using namespace quat::test::gi;

bool sweep_ = false;
const int* variant_ = nullptr;
int cascades_ = 3, rays_ = 128, xz_ = 16, y_ = 8;

float srgb_to_linear(float c) {
    return c <= 0.04045F ? c / 12.92F : std::pow((c + 0.055F) / 1.055F, 2.4F);
}
glm::vec3 hex(unsigned rgb) {
    return {srgb_to_linear(static_cast<float>((rgb >> 16U) & 0xFFU) / 255.0F),
            srgb_to_linear(static_cast<float>((rgb >> 8U) & 0xFFU) / 255.0F),
            srgb_to_linear(static_cast<float>(rgb & 0xFFU) / 255.0F)};
}
// gi_room.json's cubes: centre and scale (a unit cube scaled).
Box cube(glm::vec3 c, glm::vec3 s, int material) { return {c - 0.5F * s, c + 0.5F * s, material}; }

std::vector<Box> gi_room_boxes() {
    return {
        cube({0, -0.5F, 0}, {60, 1, 60}, 0),            // ground
        cube({0, 0.05F, 0}, {10.6F, 0.1F, 8.6F}, 1),     // floor
        cube({-5.15F, 2, 0}, {0.3F, 4, 8.6F}, 2),        // wall_red
        cube({5.15F, 2, 0}, {0.3F, 4, 8.6F}, 3),         // wall_green
        cube({0, 2, -4.15F}, {10.6F, 4, 0.3F}, 1),       // wall_back
        cube({0, 2, 4.15F}, {10.6F, 4, 0.3F}, 1),        // wall_front
        cube({-3.4F, 4.15F, 0}, {3.8F, 0.3F, 8.6F}, 1),  // ceiling_left
        cube({3.4F, 4.15F, 0}, {3.8F, 0.3F, 8.6F}, 1),   // ceiling_right
        cube({0, 4.15F, 2.15F}, {3, 0.3F, 4.3F}, 1),     // ceiling_front
        cube({0, 4.15F, -3.35F}, {3, 0.3F, 1.9F}, 1),    // ceiling_back
        cube({-2.2F, 1.1F, -1.8F}, {1, 2.2F, 1}, 1),     // pillar
        cube({2, 0.5F, -2.4F}, {1.2F, 1, 1.2F}, 4),      // block
    };
}

r::DirectionalLightParams gi_room_sun() {
    r::DirectionalLightParams light;
    light.direction = {0.92F, 0.37F, 0.11F, 0.0F}; // toward the sun
    light.color = {1.0F, 0.96F, 0.9F, 3.0F};
    light.ambient = {0.3F, 0.4F, 0.6F, 0.0F}; // flat sky
    return light;
}

struct Samples {
    float pillar_face = 0;  // the pillar's +z face, mid height
    float pillar_side = 0;  // its +x face
    float back_wall = 0;    // the back wall at the same height
    float floor_near = 0;   // floor 0.15 m in front of the pillar's base
    float floor_far = 0;    // floor 1.5 m in front of it
};

TEST(GpuGiRoom, DISABLED_DiagnosticPillarAgainstDenseReference) {
    QUAT_REQUIRE_GPU(g);
    const occ::Camera cam = occ::look_at({0.0F, 1.7F, 3.2F}, {0.0F, 1.3F, -4.0F}, 78.0F);
    auto scene = make_scene(*g, gi_room_boxes(),
                            {hex(0x6f6a5e), hex(0xd9d4ca), hex(0xb3332b), hex(0x3d8a3f),
                             hex(0xd8b23a)},
                            cam);
    ASSERT_OK(scene);
    const auto sample = [&](float spacing, int frames) -> Samples {
        auto passes = make_passes(*g);
        EXPECT_OK(passes);
        r::GiSettings gi;
        gi.enabled = true;
        gi.hysteresis = 0.5F;
        gi.update_period = 1;
        gi.probe_spacing_m = spacing;
        if (variant_ != nullptr) {
            gi.cascades = cascades_;
            gi.rays_per_probe = rays_;
            gi.probes_xz = xz_;
            gi.probes_y = y_;
        }
        if (sweep_) { // one cascade over the whole room, same rays at every spacing
            gi.probes_xz = static_cast<int>(std::ceil(16.0F / spacing));
            gi.probes_y = static_cast<int>(std::ceil(5.0F / spacing));
            gi.cascades = 1;
            gi.rays_per_probe = 64;
        }
        auto on = render(*g, *passes, *scene, gi_room_sun(), gi, frames);
        EXPECT_OK(on);
        Samples s;
        if (!on) return s;
        for (const auto& [label, pt] : std::array<std::pair<const char*, glm::vec3>, 3>{{
                 {"wall", {-0.5F, 1.1F, -4.0F}}, {"face", {-2.2F, 1.1F, -1.3F}},
                 {"floor_near", {-2.2F, 0.1F, -1.15F}}}}) {
            const glm::vec3 c = at(on->last, cam, pt) / hex(0xd9d4ca);
            const float used_inactive = c.y / c.x - 20.0F;
            const float cov_w = c.z / c.x - 20.0F;
            std::printf("[ DIAG ] spacing %.1f %s: used %.0f inactive %.0f coverage %.2f weights %.3f\n",
                        spacing, label, std::floor(used_inactive),
                        (used_inactive - std::floor(used_inactive)) * 10.0F, std::floor(cov_w) / 10.0F,
                        cov_w - std::floor(cov_w));
        }
        {
            // Skylight opening (x -1.5..1.5, z -2.4..0) at ceiling height, level 0.
            const rhi::GpuImage* vimg = passes->tracer->albedo_volume();
            const r::VoxelVolume& v = passes->tracer->volume(0);
            auto vb = quat::test::read_image_bytes(*g, vimg->handle(), vimg->extent(), 4);
            int open_cells = 0, solid_cells = 0;
            const float vs = v.voxel_size;
            for (float x = -1.5F + 0.5F * vs; x < 1.5F; x += vs) {
                for (float z = -2.4F + 0.5F * vs; z < 0.0F; z += vs) {
                    const glm::ivec3 p(glm::floor((glm::vec3(x, 4.15F, z) - v.min_corner()) / vs));
                    const std::size_t i =
                        (static_cast<std::size_t>(p.z) * static_cast<std::size_t>(v.dims.y) +
                         static_cast<std::size_t>(p.y)) * static_cast<std::size_t>(v.dims.x) +
                        static_cast<std::size_t>(p.x);
                    ++open_cells;
                    if (std::to_integer<int>((*vb)[i * 4 + 3]) > 127) ++solid_cells;
                }
            }
            std::printf("[ OPENING ] spacing %.2f voxel %.3f m: %d of %d opening cells solid (%.0f %%)\n",
                        spacing, vs, solid_cells, open_cells, 100.0 * solid_cells / std::max(open_cells, 1));
        }
        if (false) {
            const rhi::GpuImage* img = passes->probes.probe_data_atlas();
            auto d = quat::test::read_rgba16f_volume(*g, img->handle(), img->extent());
            const r::ProbeGrid& grid = passes->probes.cascade().finest();
            const glm::ivec3 n = grid.counts;
            for (int z = 0; z < n.z; ++z) {
                for (int y = 0; y < n.y; ++y) {
                    for (int x = 0; x < n.x; ++x) {
                        const glm::ivec3 local(x, y, z);
                        const glm::vec3 w = glm::vec3(grid.base + local) * grid.spacing;
                        if (w.x < -3.1F || w.x > -1.4F || w.z < -3.1F || w.z > 0.1F || w.y > 3.1F ||
                            w.y < -0.1F) {
                            continue;
                        }
                        const glm::ivec3 slot = ((grid.base + local) % n + n) % n;
                        const glm::vec4 t = (*d)[static_cast<std::size_t>(slot.z) * img->extent().width +
                                                 static_cast<std::size_t>(slot.x + n.x * slot.y)];
                        std::printf("[ PROBE ] (%g,%g,%g) %s offset (%.2f %.2f %.2f) m\n", w.x, w.y,
                                    w.z, t.w < 0.5F ? "active  " : "INACTIVE", t.x * grid.spacing,
                                    t.y * grid.spacing, t.z * grid.spacing);
                    }
                }
            }
        }
        s.pillar_face = luminance(at(on->last, cam, {-2.2F, 1.1F, -1.3F}));
        s.pillar_side = luminance(at(on->last, cam, {-1.7F, 1.1F, -1.6F}));
        s.back_wall = luminance(at(on->last, cam, {-0.5F, 1.1F, -4.0F}));
        s.floor_near = luminance(at(on->last, cam, {-2.2F, 0.1F, -1.15F}));
        s.floor_far = luminance(at(on->last, cam, {-2.2F, 0.1F, 0.2F}));
        return s;
    };
    struct Variant { const char* name; int cascades; int rays; int xz; int y; };
    for (const Variant v : {Variant{"defaults", 3, 128, 16, 8}, Variant{"cascades 1", 1, 128, 16, 8},
                            Variant{"rays 64", 3, 64, 16, 8}, Variant{"counts 11x4", 3, 128, 11, 4},
                            Variant{"c1 r64 11x4", 1, 64, 11, 4}}) {
        variant_ = &v.cascades;
        cascades_ = v.cascades; rays_ = v.rays; xz_ = v.xz; y_ = v.y;
        const Samples x = sample(1.5F, 24);
        std::printf("[ VAR ] %-12s face %.4f side %.4f wall %.4f floor_near %.4f floor_far %.4f\n",
                    v.name, x.pillar_face, x.pillar_side, x.back_wall, x.floor_near, x.floor_far);
    }
    variant_ = nullptr;
    sweep_ = false;
    const Samples def = sample(1.5F, 24);
    const Samples ref = sample(0.5F, 24);
    std::printf("[ DIAG ] default: face %.4f side %.4f wall %.4f floor_near %.4f floor_far %.4f\n",
                def.pillar_face, def.pillar_side, def.back_wall, def.floor_near, def.floor_far);
    std::printf("[ DIAG ] dense:   face %.4f side %.4f wall %.4f floor_near %.4f floor_far %.4f\n",
                ref.pillar_face, ref.pillar_side, ref.back_wall, ref.floor_near, ref.floor_far);
}

} // namespace
