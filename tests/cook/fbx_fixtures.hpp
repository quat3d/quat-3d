#pragma once

// FBX files built in the tests (#338): a skinned character with two clips,
// a PBR prop, a Z-up centimetre scene. No third-party FBX file is committed.

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <stb_image_write.h>

#include "support/fbx_writer.hpp"

namespace fbx_fixture {

inline void write_text(const std::filesystem::path& p, const std::string& text) {
    std::ofstream f(p, std::ios::binary);
    f << text;
}

// A w x h RGBA image filled with `rgba`, PNG-encoded.
inline std::vector<std::uint8_t> png(int w, int h, std::array<std::uint8_t, 4> rgba) {
    std::vector<std::uint8_t> pixels;
    for (int i = 0; i < w * h; ++i) pixels.insert(pixels.end(), rgba.begin(), rgba.end());
    std::vector<std::uint8_t> out;
    stbi_write_png_to_func(
        [](void* ctx, void* data, int size) {
            auto* v = static_cast<std::vector<std::uint8_t>*>(ctx);
            v->insert(v->end(), static_cast<std::uint8_t*>(data), static_cast<std::uint8_t*>(data) + size);
        },
        &out, w, h, 4, pixels.data(), w * 4);
    return out;
}

// The character's bones: name, parent (-1 root), local translation (m).
struct Bone {
    const char*   name;
    int           parent;
    test_fbx::Vec3 local;
};
inline constexpr std::array<Bone, 5> k_bones{{{"hips", -1, {0, 1.0, 0}},
                                               {"spine", 0, {0, 0.5, 0}},
                                               {"chest", 1, {0, 0.5, 0}},
                                               {"neck", 2, {0, 0.3, 0}},
                                               {"head", 3, {0, 0.2, 0}}}};
inline constexpr std::array<double, 5> k_bone_height{1.0, 1.5, 2.0, 2.3, 2.5};

// A column of three quads (heights 1.0 .. 2.5, x = +-0.2) skinned to a
// five-bone chain. The bottom pairs follow hips / spine / chest; the top
// pair has five influences (head .4, neck .25, chest .15, spine .12,
// hips .08). Clips: "Walk" (1 s, spine Z rotation 0 -> 30 deg) and "Wave"
// (2 s, chest X rotation 0 -> 90 deg). Y-up, metres.
inline std::string skinned_character() {
    test_fbx::Writer w;
    test_fbx::Geometry g;
    const std::array<double, 4> rows{1.0, 1.5, 2.0, 2.5};
    for (const double y : rows) {
        g.positions.push_back({-0.2, y, 0});
        g.positions.push_back({0.2, y, 0});
    }
    std::vector<test_fbx::Vec2> uv;
    for (int q = 0; q < 3; ++q) {
        const int a = q * 2;
        g.polygons.push_back({a, a + 1, a + 3, a + 2});
        for (int k = 0; k < 4; ++k) g.normals.push_back({0, 0, 1});
        uv.insert(uv.end(), {{0, q / 3.0}, {1, q / 3.0}, {1, (q + 1) / 3.0}, {0, (q + 1) / 3.0}});
    }
    g.uv_sets.push_back({"map1", uv});
    const auto geo = w.geometry("Body", g);
    const auto mesh = w.model("Body", "Mesh");
    w.connect(mesh, 0);
    w.connect(geo, mesh);
    const auto mat = w.material("Skin", "lambert", {{"DiffuseColor", "Color", {0.8, 0.6, 0.5}, {}}});
    w.connect(mat, mesh);

    std::array<std::int64_t, 5> bones{};
    for (std::size_t i = 0; i < k_bones.size(); ++i) {
        bones[i] = w.model(k_bones[i].name, "LimbNode", k_bones[i].local);
        w.bone_attribute(bones[i]);
        w.connect(bones[i], k_bones[i].parent < 0 ? 0 : bones[static_cast<std::size_t>(k_bones[i].parent)]);
    }
    const auto skin = w.skin(geo);
    // Vertex influences per bone.
    std::array<std::vector<int>, 5> idx;
    std::array<std::vector<double>, 5> wt;
    const auto add = [&](int bone, int vertex, double weight) {
        idx[static_cast<std::size_t>(bone)].push_back(vertex);
        wt[static_cast<std::size_t>(bone)].push_back(weight);
    };
    for (int v = 0; v < 2; ++v) add(0, v, 1.0);
    for (int v = 2; v < 4; ++v) add(1, v, 1.0);
    for (int v = 4; v < 6; ++v) add(2, v, 1.0);
    for (int v = 6; v < 8; ++v) {
        add(4, v, 0.40);
        add(3, v, 0.25);
        add(2, v, 0.15);
        add(1, v, 0.12);
        add(0, v, 0.08);
    }
    for (std::size_t b = 0; b < bones.size(); ++b) {
        w.cluster(skin, bones[b], idx[b], wt[b], test_fbx::translation({0, -k_bone_height[b], 0}),
                  test_fbx::translation({0, k_bone_height[b], 0}));
    }
    const auto walk = w.anim_stack("Walk", 1.0);
    const std::array<double, 2> t1{0.0, 1.0};
    const std::array<double, 2> walk_v{0.0, 30.0};
    w.curve(walk, bones[1], "Lcl Rotation", 'Z', t1, walk_v);
    const auto wave = w.anim_stack("Wave", 2.0);
    const std::array<double, 2> t2{0.0, 2.0};
    const std::array<double, 2> wave_v{0.0, 90.0};
    w.curve(wave, bones[2], "Lcl Rotation", 'X', t2, wave_v);
    return w.text();
}

// The skinned character as 3ds Max or Unreal exports it: Z up, centimetres.
// The same five-bone chain stands along +Z (hips 100 cm .. head 250 cm), the
// column of quads is skinned rigidly to hips / spine / chest / head, and two
// clips move it: "Move" (1 s, hips Z translation 100 -> 200 cm) and "Nod"
// (2 s, chest X rotation 0 -> 90 deg). In the engine (metres, +Y up) the
// bones stand along +Y at k_bone_height, and Move ends with the hips at
// 2.0 m.
inline std::string z_up_centimetre_character() {
    test_fbx::Writer w;
    w.axes(2, 1, 1, -1, 0, 1).unit_scale_factor(1.0);
    test_fbx::Geometry g;
    const std::array<double, 4> rows{100.0, 150.0, 200.0, 250.0};
    for (const double z : rows) {
        g.positions.push_back({-20, 0, z});
        g.positions.push_back({20, 0, z});
    }
    for (int q = 0; q < 3; ++q) {
        const int a = q * 2;
        g.polygons.push_back({a, a + 1, a + 3, a + 2});
        for (int k = 0; k < 4; ++k) g.normals.push_back({0, -1, 0});
    }
    const auto geo = w.geometry("Body", g);
    const auto mesh = w.model("Body", "Mesh");
    w.connect(mesh, 0);
    w.connect(geo, mesh);
    std::array<std::int64_t, 5> bones{};
    for (std::size_t i = 0; i < k_bones.size(); ++i) {
        bones[i] = w.model(k_bones[i].name, "LimbNode", {0, 0, k_bones[i].local[1] * 100.0});
        w.bone_attribute(bones[i]);
        w.connect(bones[i], k_bones[i].parent < 0 ? 0 : bones[static_cast<std::size_t>(k_bones[i].parent)]);
    }
    const auto skin = w.skin(geo);
    // Rows 0..3 follow hips, spine, chest, head.
    const std::array<std::size_t, 4> row_bone{0, 1, 2, 4};
    for (std::size_t b = 0; b < bones.size(); ++b) {
        std::vector<int> idx;
        std::vector<double> wt;
        for (std::size_t r = 0; r < row_bone.size(); ++r) {
            if (row_bone[r] != b) continue;
            for (int k = 0; k < 2; ++k) {
                idx.push_back(static_cast<int>(r) * 2 + k);
                wt.push_back(1.0);
            }
        }
        const double h = k_bone_height[b] * 100.0;
        w.cluster(skin, bones[b], idx, wt, test_fbx::translation({0, 0, -h}), test_fbx::translation({0, 0, h}));
    }
    const auto move = w.anim_stack("Move", 1.0);
    const std::array<double, 2> t1{0.0, 1.0};
    const std::array<double, 2> move_v{100.0, 200.0};
    w.curve(move, bones[0], "Lcl Translation", 'Z', t1, move_v);
    const auto nod = w.anim_stack("Nod", 2.0);
    const std::array<double, 2> t2{0.0, 2.0};
    const std::array<double, 2> nod_v{0.0, 90.0};
    w.curve(nod, bones[2], "Lcl Rotation", 'X', t2, nod_v);
    return w.text();
}

// A Z-up, centimetre scene: a triangle with a vertex at (0, 0, 100) cm under
// a mesh node translated by (10, 20, 30) cm, and a bone at (0, 0, 50) cm.
inline std::string z_up_centimetres() {
    test_fbx::Writer w;
    w.axes(2, 1, 1, -1, 0, 1).unit_scale_factor(1.0);
    test_fbx::Geometry g;
    g.positions = {{0, 0, 0}, {100, 0, 0}, {0, 0, 100}};
    g.polygons = {{0, 1, 2}};
    const auto geo = w.geometry("Tri", g);
    const auto mesh = w.model("Tri", "Mesh", {10, 20, 30});
    w.connect(mesh, 0);
    w.connect(geo, mesh);
    const auto bone = w.model("Marker", "Null", {0, 0, 50});
    w.connect(bone, 0);
    return w.text();
}

} // namespace fbx_fixture
