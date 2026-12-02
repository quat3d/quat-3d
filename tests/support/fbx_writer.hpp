#pragma once

// Builds small ASCII FBX 7.4 files for the FBX import tests (#338), so no
// third-party FBX file is committed. Only what the tests need: models
// (meshes, bones, nulls), polygon geometry with normals / UV sets /
// per-polygon materials, materials with arbitrary properties, textures
// (external files or embedded content), skin deformers with clusters, and
// animation stacks with linear curves. Object ids are assigned in order.

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace test_fbx {

using Vec2 = std::array<double, 2>;
using Vec3 = std::array<double, 3>;

// One Properties70 entry: P: "<name>", "<type>", "<label>", "<flags>", values.
struct Prop {
    std::string         name;
    std::string         type;   // "Color", "double", "Number", "int", "bool", "KString", ...
    std::vector<double> values; // numeric values (empty for strings)
    std::string         text;   // string value (KString)
};

struct Geometry {
    std::vector<Vec3>             positions;
    std::vector<std::vector<int>> polygons; // vertex indices, any size >= 3
    // Per polygon-vertex, in polygon order (optional).
    std::vector<Vec3>             normals;
    // Per polygon-vertex UVs of each set, with the set's name.
    std::vector<std::pair<std::string, std::vector<Vec2>>> uv_sets;
    // Per polygon material slot (empty: all slot 0).
    std::vector<int>              materials;
};

class Writer {
public:
    // Global settings: the up / front / coord axes (0 = X, 1 = Y, 2 = Z) with
    // signs, and centimetres per file unit (UnitScaleFactor).
    Writer& axes(int up, int up_sign, int front, int front_sign, int coord, int coord_sign);
    Writer& unit_scale_factor(double centimetres);

    std::int64_t geometry(std::string_view name, const Geometry& g);
    // type: "Mesh", "LimbNode", "Null". Rotation in degrees (XYZ order).
    std::int64_t model(std::string_view name, std::string_view type, Vec3 translation = {0, 0, 0},
                       Vec3 rotation = {0, 0, 0}, Vec3 scale = {1, 1, 1});
    // A LimbNode attribute for a bone model.
    std::int64_t bone_attribute(std::int64_t bone_model);
    std::int64_t material(std::string_view name, std::string_view shading_model,
                          const std::vector<Prop>& props);
    // A file texture; `content` non-empty embeds the bytes (Video Content).
    std::int64_t texture(std::string_view name, std::string_view file_name,
                         std::string_view relative_name, std::span<const std::uint8_t> content = {});
    std::int64_t skin(std::int64_t geometry_id);
    // TransformLink = the bone's world matrix at bind; Transform = inverse
    // (TransformLink) * the mesh's world matrix at bind, as the FBX SDK writes
    // it (column-major 4x4 each).
    std::int64_t cluster(std::int64_t skin_id, std::int64_t bone_model, std::span<const int> indexes,
                         std::span<const double> weights, const std::array<double, 16>& transform,
                         const std::array<double, 16>& transform_link);
    // An animation stack + base layer; returns the layer id.
    std::int64_t anim_stack(std::string_view name, double seconds);
    // A linear curve on one channel ('X', 'Y', 'Z') of a model's
    // "Lcl Translation" / "Lcl Rotation" / "Lcl Scaling" in `layer`. The
    // curve node's other channels default to 0 (1 for scaling), so animate
    // only properties whose rest value is that.
    void curve(std::int64_t layer, std::int64_t model, std::string_view property, char channel,
               std::span<const double> seconds, std::span<const double> values);

    void connect(std::int64_t child, std::int64_t parent);            // C: "OO"
    void connect_property(std::int64_t child, std::int64_t parent,    // C: "OP"
                          std::string_view property);

    [[nodiscard]] std::string text() const;

private:
    std::int64_t next() { return next_id_++; }

    std::int64_t next_id_ = 1000;
    int          up_ = 1, up_sign_ = 1, front_ = 2, front_sign_ = 1, coord_ = 0, coord_sign_ = 1;
    double       unit_cm_ = 100.0; // metres by default
    std::string  objects_;
    std::string  connections_;
    // Curve nodes already created: (layer, model, property) -> id.
    struct CurveNode {
        std::int64_t layer, model, id;
        std::string  property;
    };
    std::vector<CurveNode> curve_nodes_;
};

// Column-major translation matrix.
[[nodiscard]] std::array<double, 16> translation(Vec3 t);
[[nodiscard]] std::array<double, 16> identity();

} // namespace test_fbx
