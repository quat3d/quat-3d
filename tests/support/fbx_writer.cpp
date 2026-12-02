#include "support/fbx_writer.hpp"

#include <cstdio>
#include <type_traits>

namespace test_fbx {

namespace {

constexpr double k_ticks_per_second = 46186158000.0;

std::string num(double v) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.10g", v);
    return buf;
}

template <typename T>
std::string array(std::string_view key, const std::vector<T>& values) {
    std::string out = "\t\t" + std::string(key) + ": *" + std::to_string(values.size()) + " {\n\t\t\ta: ";
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i > 0) out += ',';
        if constexpr (std::is_floating_point_v<T>) {
            out += num(values[i]);
        } else {
            out += std::to_string(values[i]);
        }
    }
    return out + "\n\t\t}\n";
}

std::string base64(std::span<const std::uint8_t> data) {
    static constexpr char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (std::size_t i = 0; i < data.size(); i += 3) {
        const std::uint32_t a = data[i];
        const std::uint32_t b = i + 1 < data.size() ? data[i + 1] : 0;
        const std::uint32_t c = i + 2 < data.size() ? data[i + 2] : 0;
        const std::uint32_t n = (a << 16) | (b << 8) | c;
        out += tbl[(n >> 18) & 63];
        out += tbl[(n >> 12) & 63];
        out += i + 1 < data.size() ? tbl[(n >> 6) & 63] : '=';
        out += i + 2 < data.size() ? tbl[n & 63] : '=';
    }
    return out;
}

std::string prop_line(const Prop& p) {
    std::string out = "\t\t\tP: \"" + p.name + "\", \"" + p.type + "\", \"\", \"A\"";
    if (!p.text.empty() || p.values.empty()) return out + ", \"" + p.text + "\"\n";
    for (const double v : p.values) out += "," + num(v);
    return out + "\n";
}

} // namespace

Writer& Writer::axes(int up, int up_sign, int front, int front_sign, int coord, int coord_sign) {
    up_ = up;
    up_sign_ = up_sign;
    front_ = front;
    front_sign_ = front_sign;
    coord_ = coord;
    coord_sign_ = coord_sign;
    return *this;
}

Writer& Writer::unit_scale_factor(double centimetres) {
    unit_cm_ = centimetres;
    return *this;
}

std::int64_t Writer::geometry(std::string_view name, const Geometry& g) {
    const std::int64_t id = next();
    std::vector<double> pos;
    for (const Vec3& p : g.positions) pos.insert(pos.end(), p.begin(), p.end());
    std::vector<int> pvi;
    for (const auto& poly : g.polygons) {
        for (std::size_t i = 0; i < poly.size(); ++i) {
            pvi.push_back(i + 1 == poly.size() ? -poly[i] - 1 : poly[i]); // last index negated
        }
    }
    objects_ += "\tGeometry: " + std::to_string(id) + ", \"Geometry::" + std::string(name) + "\", \"Mesh\" {\n";
    objects_ += array("Vertices", pos) + array("PolygonVertexIndex", pvi) + "\t\tGeometryVersion: 124\n";
    std::string layer = "\t\tLayer: 0 {\n\t\t\tVersion: 100\n";
    if (!g.normals.empty()) {
        std::vector<double> n;
        for (const Vec3& v : g.normals) n.insert(n.end(), v.begin(), v.end());
        objects_ += "\t\tLayerElementNormal: 0 {\n\t\t\tVersion: 101\n\t\t\tName: \"\"\n"
                    "\t\t\tMappingInformationType: \"ByPolygonVertex\"\n"
                    "\t\t\tReferenceInformationType: \"Direct\"\n" +
                    array("Normals", n) + "\t\t}\n";
        layer += "\t\t\tLayerElement:  {\n\t\t\t\tType: \"LayerElementNormal\"\n\t\t\t\tTypedIndex: 0\n\t\t\t}\n";
    }
    for (std::size_t s = 0; s < g.uv_sets.size(); ++s) {
        std::vector<double> uv;
        for (const Vec2& v : g.uv_sets[s].second) uv.insert(uv.end(), v.begin(), v.end());
        objects_ += "\t\tLayerElementUV: " + std::to_string(s) + " {\n\t\t\tVersion: 101\n\t\t\tName: \"" +
                    g.uv_sets[s].first +
                    "\"\n\t\t\tMappingInformationType: \"ByPolygonVertex\"\n"
                    "\t\t\tReferenceInformationType: \"Direct\"\n" +
                    array("UV", uv) + "\t\t}\n";
    }
    if (!g.uv_sets.empty()) {
        layer += "\t\t\tLayerElement:  {\n\t\t\t\tType: \"LayerElementUV\"\n\t\t\t\tTypedIndex: 0\n\t\t\t}\n";
    }
    std::vector<int> mats = g.materials;
    if (mats.empty()) mats.assign(g.polygons.size(), 0);
    objects_ += "\t\tLayerElementMaterial: 0 {\n\t\t\tVersion: 101\n\t\t\tName: \"\"\n"
                "\t\t\tMappingInformationType: \"ByPolygon\"\n"
                "\t\t\tReferenceInformationType: \"IndexToDirect\"\n" +
                array("Materials", mats) + "\t\t}\n";
    layer += "\t\t\tLayerElement:  {\n\t\t\t\tType: \"LayerElementMaterial\"\n\t\t\t\tTypedIndex: 0\n\t\t\t}\n";
    objects_ += layer + "\t\t}\n";
    // Further UV sets live on their own layers.
    for (std::size_t s = 1; s < g.uv_sets.size(); ++s) {
        objects_ += "\t\tLayer: " + std::to_string(s) +
                    " {\n\t\t\tVersion: 100\n\t\t\tLayerElement:  {\n\t\t\t\tType: \"LayerElementUV\"\n"
                    "\t\t\t\tTypedIndex: " + std::to_string(s) + "\n\t\t\t}\n\t\t}\n";
    }
    objects_ += "\t}\n";
    return id;
}

std::int64_t Writer::model(std::string_view name, std::string_view type, Vec3 t, Vec3 r, Vec3 s) {
    const std::int64_t id = next();
    const auto v3 = [](Vec3 v) { return num(v[0]) + "," + num(v[1]) + "," + num(v[2]); };
    objects_ += "\tModel: " + std::to_string(id) + ", \"Model::" + std::string(name) + "\", \"" +
                std::string(type) + "\" {\n\t\tVersion: 232\n\t\tProperties70:  {\n" +
                "\t\t\tP: \"Lcl Translation\", \"Lcl Translation\", \"\", \"A\"," + v3(t) + "\n" +
                "\t\t\tP: \"Lcl Rotation\", \"Lcl Rotation\", \"\", \"A\"," + v3(r) + "\n" +
                "\t\t\tP: \"Lcl Scaling\", \"Lcl Scaling\", \"\", \"A\"," + v3(s) + "\n\t\t}\n\t}\n";
    return id;
}

std::int64_t Writer::bone_attribute(std::int64_t bone_model) {
    const std::int64_t id = next();
    objects_ += "\tNodeAttribute: " + std::to_string(id) +
                ", \"NodeAttribute::\", \"LimbNode\" {\n\t\tTypeFlags: \"Skeleton\"\n\t}\n";
    connect(id, bone_model);
    return id;
}

std::int64_t Writer::material(std::string_view name, std::string_view shading_model, const std::vector<Prop>& props) {
    const std::int64_t id = next();
    objects_ += "\tMaterial: " + std::to_string(id) + ", \"Material::" + std::string(name) +
                "\", \"\" {\n\t\tVersion: 102\n\t\tShadingModel: \"" + std::string(shading_model) +
                "\"\n\t\tMultiLayer: 0\n\t\tProperties70:  {\n";
    for (const Prop& p : props) objects_ += prop_line(p);
    objects_ += "\t\t}\n\t}\n";
    return id;
}

std::int64_t Writer::texture(std::string_view name, std::string_view file_name, std::string_view relative_name,
                             std::span<const std::uint8_t> content) {
    const std::int64_t id = next();
    const std::string files = "\t\tFileName: \"" + std::string(file_name) + "\"\n\t\tRelativeFilename: \"" +
                              std::string(relative_name) + "\"\n";
    objects_ += "\tTexture: " + std::to_string(id) + ", \"Texture::" + std::string(name) +
                "\", \"\" {\n\t\tType: \"TextureVideoClip\"\n\t\tVersion: 202\n\t\tTextureName: \"Texture::" +
                std::string(name) + "\"\n" + files + "\t}\n";
    if (!content.empty()) {
        const std::int64_t video = next();
        objects_ += "\tVideo: " + std::to_string(video) + ", \"Video::" + std::string(name) +
                    "\", \"Clip\" {\n\t\tType: \"Clip\"\n" + files + "\t\tContent: , \"" + base64(content) +
                    "\"\n\t}\n";
        connect(video, id);
    }
    return id;
}

std::int64_t Writer::skin(std::int64_t geometry_id) {
    const std::int64_t id = next();
    objects_ += "\tDeformer: " + std::to_string(id) +
                ", \"Deformer::Skin\", \"Skin\" {\n\t\tVersion: 101\n\t\tLink_DeformAcuracy: 50\n\t}\n";
    connect(id, geometry_id);
    return id;
}

std::int64_t Writer::cluster(std::int64_t skin_id, std::int64_t bone_model, std::span<const int> indexes,
                             std::span<const double> weights, const std::array<double, 16>& transform,
                             const std::array<double, 16>& transform_link) {
    const std::int64_t id = next();
    objects_ += "\tDeformer: " + std::to_string(id) + ", \"SubDeformer::Cluster\", \"Cluster\" {\n\t\tVersion: 100\n" +
                array("Indexes", std::vector<int>(indexes.begin(), indexes.end())) +
                array("Weights", std::vector<double>(weights.begin(), weights.end())) +
                array("Transform", std::vector<double>(transform.begin(), transform.end())) +
                array("TransformLink", std::vector<double>(transform_link.begin(), transform_link.end())) + "\t}\n";
    connect(id, skin_id);
    connect(bone_model, id);
    return id;
}

std::int64_t Writer::anim_stack(std::string_view name, double seconds) {
    const std::int64_t stack = next();
    const std::int64_t layer = next();
    const auto ticks = std::to_string(static_cast<std::int64_t>(seconds * k_ticks_per_second));
    objects_ += "\tAnimationStack: " + std::to_string(stack) + ", \"AnimStack::" + std::string(name) +
                "\", \"\" {\n\t\tProperties70:  {\n\t\t\tP: \"LocalStart\", \"KTime\", \"Time\", \"\",0\n"
                "\t\t\tP: \"LocalStop\", \"KTime\", \"Time\", \"\"," + ticks +
                "\n\t\t\tP: \"ReferenceStart\", \"KTime\", \"Time\", \"\",0\n"
                "\t\t\tP: \"ReferenceStop\", \"KTime\", \"Time\", \"\"," + ticks + "\n\t\t}\n\t}\n";
    objects_ += "\tAnimationLayer: " + std::to_string(layer) + ", \"AnimLayer::BaseLayer\", \"\" {\n\t}\n";
    connect(layer, stack);
    return layer;
}

void Writer::curve(std::int64_t layer, std::int64_t model, std::string_view property, char channel,
                   std::span<const double> seconds, std::span<const double> values) {
    std::int64_t node = 0;
    for (const CurveNode& c : curve_nodes_) {
        if (c.layer == layer && c.model == model && c.property == property) node = c.id;
    }
    if (node == 0) {
        node = next();
        const std::string d = property == "Lcl Scaling" ? "1" : "0";
        const std::string short_name = property == "Lcl Translation" ? "T" : property == "Lcl Rotation" ? "R" : "S";
        objects_ += "\tAnimationCurveNode: " + std::to_string(node) + ", \"AnimCurveNode::" + short_name +
                    "\", \"\" {\n\t\tProperties70:  {\n" + "\t\t\tP: \"d|X\", \"Number\", \"\", \"A\"," + d +
                    "\n\t\t\tP: \"d|Y\", \"Number\", \"\", \"A\"," + d + "\n\t\t\tP: \"d|Z\", \"Number\", \"\", \"A\"," +
                    d + "\n\t\t}\n\t}\n";
        curve_nodes_.push_back({layer, model, node, std::string(property)});
        connect(node, layer);
        connect_property(node, model, property);
    }
    const std::int64_t id = next();
    std::vector<std::int64_t> times;
    for (const double s : seconds) times.push_back(static_cast<std::int64_t>(s * k_ticks_per_second));
    objects_ += "\tAnimationCurve: " + std::to_string(id) + ", \"AnimCurve::\", \"\" {\n\t\tDefault: 0\n\t\tKeyVer: 4009\n" +
                array("KeyTime", times) + array("KeyValueFloat", std::vector<double>(values.begin(), values.end())) +
                // One shared attribute: linear interpolation for every key.
                "\t\tKeyAttrFlags: *1 {\n\t\t\ta: 260\n\t\t}\n"
                "\t\tKeyAttrDataFloat: *4 {\n\t\t\ta: 0,0,0,0\n\t\t}\n"
                "\t\tKeyAttrRefCount: *1 {\n\t\t\ta: " + std::to_string(times.size()) + "\n\t\t}\n\t}\n";
    connect_property(id, node, std::string("d|") + channel);
}

void Writer::connect(std::int64_t child, std::int64_t parent) {
    connections_ += "\tC: \"OO\"," + std::to_string(child) + "," + std::to_string(parent) + "\n";
}

void Writer::connect_property(std::int64_t child, std::int64_t parent, std::string_view property) {
    connections_ += "\tC: \"OP\"," + std::to_string(child) + "," + std::to_string(parent) + ", \"" +
                    std::string(property) + "\"\n";
}

std::string Writer::text() const {
    const auto i = [](const char* name, int v) {
        return "\t\tP: \"" + std::string(name) + "\", \"int\", \"Integer\", \"\"," + std::to_string(v) + "\n";
    };
    return "; FBX 7.4.0 project file\nFBXHeaderExtension:  {\n\tFBXHeaderVersion: 1003\n\tFBXVersion: 7400\n"
           "\tCreator: \"quat-3d tests\"\n}\nGlobalSettings:  {\n\tVersion: 1000\n\tProperties70:  {\n" +
           i("UpAxis", up_) + i("UpAxisSign", up_sign_) + i("FrontAxis", front_) + i("FrontAxisSign", front_sign_) +
           i("CoordAxis", coord_) + i("CoordAxisSign", coord_sign_) +
           "\t\tP: \"UnitScaleFactor\", \"double\", \"Number\", \"\"," + num(unit_cm_) + "\n" +
           "\t\tP: \"TimeMode\", \"enum\", \"\", \"\",6\n\t}\n}\nObjects:  {\n" + objects_ + "}\nConnections:  {\n" +
           connections_ + "}\n";
}

std::array<double, 16> identity() { return {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; }

std::array<double, 16> translation(Vec3 t) {
    auto m = identity();
    m[12] = t[0];
    m[13] = t[1];
    m[14] = t[2];
    return m;
}

} // namespace test_fbx
