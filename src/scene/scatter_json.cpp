// JSON forms of the R9.5 scatter data. See scatter_json.hpp.

#include "scatter_json.hpp"

#include "engine/scene/scatter_edit.hpp"

#include <cmath>
#include <string>
#include <utility>

namespace engine::scene::detail {

constexpr core::EnumName<ScatterStrokeOp> k_ops[] = {{"add", ScatterStrokeOp::add},
                                                     {"erase", ScatterStrokeOp::erase}};

namespace {

using json = nlohmann::json;
using core::EnumName;
using core::JsonFields;

constexpr EnumName<ScatterCurvePattern> k_patterns[] = {{"regular", ScatterCurvePattern::regular},
                                                        {"poisson", ScatterCurvePattern::poisson}};
constexpr EnumName<ScatterAlign> k_aligns[] = {
    {"up", ScatterAlign::up}, {"tangent", ScatterAlign::tangent}, {"frame", ScatterAlign::frame}};
constexpr EnumName<ScatterMaskKind> k_mask_kinds[] = {{"curve", ScatterMaskKind::curve},
                                                      {"polygon", ScatterMaskKind::polygon},
                                                      {"box", ScatterMaskKind::box},
                                                      {"sphere", ScatterMaskKind::sphere},
                                                      {"paint", ScatterMaskKind::paint}};
constexpr EnumName<ScatterMaskMode> k_mask_modes[] = {{"exclude", ScatterMaskMode::exclude},
                                                      {"include", ScatterMaskMode::include}};
// G19.1's PaintChannel names, in its order.
constexpr EnumName<std::uint32_t> k_channels[] = {{"dirt", 0U}, {"gravel", 1U}, {"soil", 2U}, {"grass", 3U}};

constexpr float k_max_coord = 1.0e6F;
constexpr float k_max_len = 1.0e4F;

template <typename E, std::size_t N>
[[nodiscard]] std::string name_of(const EnumName<E> (&names)[N], E value) {
    for (const auto& n : names) {
        if (n.value == value) return std::string(n.name);
    }
    return "unknown";
}

[[nodiscard]] json v2(const glm::vec2& v) { return json::array({v.x, v.y}); }
[[nodiscard]] json v3(const glm::vec3& v) { return json::array({v.x, v.y, v.z}); }

[[nodiscard]] bool read_vec2(const json& v, glm::vec2& out, float limit) {
    if (!v.is_array() || v.size() != 2) return false;
    glm::vec2 p{};
    if (!JsonFields::read_float(v[0], p.x) || !JsonFields::read_float(v[1], p.y)) return false;
    if (std::abs(p.x) > limit || std::abs(p.y) > limit) return false;
    out = p;
    return true;
}

void vec2_field(JsonFields& f, std::string_view key, glm::vec2& out, float limit) {
    f.known({key});
    const json* v = f.raw(key);
    if (v == nullptr) return;
    if (!read_vec2(*v, out, limit)) {
        f.fail(key, "expected [x, z] (finite, within " + std::to_string(static_cast<long long>(limit)) + ")");
    }
}

// A [lo, hi] pair within [lo_limit, hi_limit], lo <= hi.
void range_field(JsonFields& f, std::string_view key, glm::vec2& out, float lo_limit, float hi_limit) {
    f.known({key});
    const json* v = f.raw(key);
    if (v == nullptr) return;
    glm::vec2 r{};
    if (v->is_array() && v->size() == 2 && JsonFields::read_float((*v)[0], r.x) &&
        JsonFields::read_float((*v)[1], r.y) && r.x <= r.y && r.x >= lo_limit && r.y <= hi_limit) {
        out = r;
    } else {
        f.fail(key, "expected [min, max] with " + std::to_string(lo_limit) + " <= min <= max <= " +
                        std::to_string(hi_limit));
    }
}

// Records "a.b[2].c: why" from a nested decoder as that path on `f`.
void fail_with_path(JsonFields& f, std::string_view fallback_key, const std::string& message) {
    const auto colon = message.find(": ");
    if (colon == std::string::npos) {
        f.fail(fallback_key, message);
    } else {
        f.fail(message.substr(0, colon), message.substr(colon + 2));
    }
}

// Runs `body` on the object parent[key] (absent / null: nothing).
template <typename Body>
void nested_object(JsonFields& parent, std::string_view key, Body&& body) {
    parent.known({key});
    const json* v = parent.raw(key);
    if (v == nullptr || v->is_null()) return;
    JsonFields sub(*v, std::string(key), parent.strict());
    body(sub);
    if (auto ok = sub.finish(); !ok) fail_with_path(parent, key, ok.error().message);
}

// Runs `body(JsonFields&, T&)` on every element of the array parent[key] and
// replaces `out` when all decode.
template <typename T, typename Body>
void nested_list(JsonFields& parent, std::string_view key, std::size_t max, std::vector<T>& out, Body&& body) {
    parent.known({key});
    const json* v = parent.raw(key);
    if (v == nullptr) return;
    if (!v->is_array() || v->size() > max) {
        parent.fail(key, "expected an array of at most " + std::to_string(max) + " objects");
        return;
    }
    std::vector<T> list;
    list.reserve(v->size());
    for (std::size_t i = 0; i < v->size(); ++i) {
        T item{};
        JsonFields sub((*v)[i], std::string(key) + "[" + std::to_string(i) + "]", parent.strict());
        body(sub, item);
        if (auto ok = sub.finish(); !ok) {
            fail_with_path(parent, key, ok.error().message);
            return;
        }
        list.push_back(std::move(item));
    }
    out = std::move(list);
}

void curve_ref_fields(JsonFields& f, ScatterCurveRef& r) {
    f.integer("network", r.network, 0, 0xFFFFFFFFLL).integer("spline", r.spline, 0, 0xFFFFFFFFLL);
}

} // namespace

json encode_scatter_curve(const ScatterCurve& c) {
    json bands = json::array();
    for (const ScatterBand& b : c.bands) {
        bands.push_back({{"across", v2(b.across)},
                         {"relative", b.relative},
                         {"spacing_scale", b.spacing_scale},
                         {"phase", b.phase}});
    }
    return {{"network", c.source.network},
            {"spline", c.source.spline},
            {"pattern", name_of(k_patterns, c.pattern)},
            {"spacing", c.spacing},
            {"min_spacing", c.min_spacing},
            {"jitter", c.jitter},
            {"phase", c.phase},
            {"fit_to_ends", c.fit_to_ends},
            {"start_margin", c.start_margin},
            {"end_margin", c.end_margin},
            {"bands", std::move(bands)},
            {"align", name_of(k_aligns, c.align)},
            {"yaw_jitter", c.yaw_jitter_deg},
            {"skip_tags", c.skip_tags}};
}

void decode_scatter_curve(JsonFields& parent, std::string_view key, ScatterCurve& out) {
    ScatterCurve c = out;
    nested_object(parent, key, [&](JsonFields& f) {
        curve_ref_fields(f, c.source);
        f.enumeration("pattern", c.pattern, k_patterns);
        f.number("spacing", c.spacing, 0.01F, k_max_len)
            .number("min_spacing", c.min_spacing, 0.0F, k_max_len)
            .number("jitter", c.jitter, 0.0F, 1.0F)
            .number("phase", c.phase, -k_max_coord, k_max_coord)
            .boolean("fit_to_ends", c.fit_to_ends)
            .number("start_margin", c.start_margin, 0.0F, k_max_coord)
            .number("end_margin", c.end_margin, 0.0F, k_max_coord);
        nested_list(f, "bands", k_scatter_max_bands, c.bands, [](JsonFields& b, ScatterBand& band) {
            vec2_field(b, "across", band.across, k_max_len);
            if (band.across.x > band.across.y) b.fail("across", "expected [min, max] with min <= max");
            b.boolean("relative", band.relative)
                .number("spacing_scale", band.spacing_scale, 0.01F, 100.0F)
                .number("phase", band.phase, -k_max_coord, k_max_coord);
        });
        f.enumeration("align", c.align, k_aligns);
        f.number("yaw_jitter", c.yaw_jitter_deg, 0.0F, 180.0F).integer("skip_tags", c.skip_tags, 0, 0xFFFFFFFFLL);
        if (f.ok() && c.min_spacing > c.spacing) f.fail("min_spacing", "must not exceed spacing");
    });
    if (parent.ok()) out = std::move(c);
}

json encode_scatter_surface(const ScatterSurface& s) {
    return {{"mesh", s.mesh}, {"density", s.density}, {"min_spacing", s.min_spacing}, {"normal", v2(s.normal_deg)}};
}

void decode_scatter_surface(JsonFields& parent, std::string_view key, ScatterSurface& out) {
    ScatterSurface s = out;
    nested_object(parent, key, [&](JsonFields& f) {
        f.string("mesh", s.mesh, 128)
            .number("density", s.density, 0.0F, 1000.0F)
            .number("min_spacing", s.min_spacing, 0.0F, k_max_len);
        range_field(f, "normal", s.normal_deg, 0.0F, 180.0F);
        if (f.ok() && s.mesh.empty()) f.fail("mesh", "required: \"primitive:<shape>\" or a dynamic mesh id");
    });
    if (parent.ok()) out = std::move(s);
}

json encode_scatter_mask(const ScatterMask& m) {
    json out = {{"kind", name_of(k_mask_kinds, m.kind)}, {"mode", name_of(k_mask_modes, m.mode)}};
    switch (m.kind) {
    case ScatterMaskKind::curve:
        out["network"] = m.curve.network;
        out["spline"] = m.curve.spline;
        out["distance"] = m.distance;
        out["width_factor"] = m.width_factor;
        break;
    case ScatterMaskKind::polygon: {
        json ring = json::array();
        for (const glm::vec2& p : m.polygon) ring.push_back(v2(p));
        out["polygon"] = std::move(ring);
        out["distance"] = m.distance;
        break;
    }
    case ScatterMaskKind::box:
        out["centre"] = v3(m.centre);
        out["half_extents"] = v3(m.half_extents);
        out["yaw"] = m.yaw_deg;
        break;
    case ScatterMaskKind::sphere:
        out["centre"] = v3(m.centre);
        out["radius"] = m.radius;
        break;
    case ScatterMaskKind::paint:
        out["channel"] = name_of(k_channels, m.channel);
        out["range"] = v2(m.range);
        break;
    }
    return out;
}

void decode_scatter_mask_fields(JsonFields& f, ScatterMask& m) {
    f.enumeration("kind", m.kind, k_mask_kinds).enumeration("mode", m.mode, k_mask_modes);
    curve_ref_fields(f, m.curve);
    f.number("distance", m.distance, 0.0F, k_max_len).number("width_factor", m.width_factor, -100.0F, 100.0F);
    f.known({"polygon"});
    if (const json* ring = f.raw("polygon"); ring != nullptr) {
        if (!ring->is_array() || ring->size() > k_scatter_max_polygon_points) {
            f.fail("polygon", "expected an array of at most " + std::to_string(k_scatter_max_polygon_points) +
                                  " [x, z] points");
        } else {
            std::vector<glm::vec2> pts(ring->size());
            for (std::size_t i = 0; i < ring->size(); ++i) {
                if (!read_vec2((*ring)[i], pts[i], k_max_coord)) {
                    f.fail("polygon[" + std::to_string(i) + "]", "expected [x, z] (finite, within 1e6)");
                    break;
                }
            }
            m.polygon = std::move(pts);
        }
    }
    f.vec3("centre", m.centre).vec3("half_extents", m.half_extents);
    f.number("yaw", m.yaw_deg, -360.0F, 360.0F).number("radius", m.radius, 0.0F, k_max_len);
    f.enumeration("channel", m.channel, k_channels);
    range_field(f, "range", m.range, 0.0F, 1.0F);
    if (!f.ok()) return;
    if (glm::any(glm::greaterThan(glm::abs(m.centre), glm::vec3(k_max_coord)))) f.fail("centre", "within 1e6");
    if (glm::any(glm::lessThan(m.half_extents, glm::vec3(0.0F))) ||
        glm::any(glm::greaterThan(m.half_extents, glm::vec3(k_max_len)))) {
        f.fail("half_extents", "expected [x, y, z] in [0, 10000]");
    }
    if (m.kind == ScatterMaskKind::polygon && m.polygon.size() < 3) f.fail("polygon", "needs at least 3 points");
}

void decode_scatter_masks(JsonFields& parent, std::string_view key, std::vector<ScatterMask>& out) {
    nested_list(parent, key, k_scatter_max_masks, out, decode_scatter_mask_fields);
}

json encode_scatter_stroke(const ScatterStroke& s) {
    json out = {{"op", name_of(k_ops, s.op)}, {"centre", v2(s.centre)}, {"radius", s.radius}, {"seed", s.seed}};
    if (s.op == ScatterStrokeOp::add) {
        out["density"] = s.density;
    } else {
        out["strength"] = s.strength;
    }
    return out;
}

void decode_scatter_stroke_fields(JsonFields& f, ScatterStroke& s) {
    f.enumeration("op", s.op, k_ops);
    vec2_field(f, "centre", s.centre, k_max_coord);
    f.number("radius", s.radius, 0.001F, k_scatter_max_stroke_radius)
        .number("density", s.density, 0.0F, 100.0F)
        .number("strength", s.strength, 0.0F, 1.0F)
        .integer("seed", s.seed, 0, 0xFFFFFFFFLL);
}

void decode_scatter_strokes(JsonFields& parent, std::string_view key, std::vector<ScatterStroke>& out) {
    nested_list(parent, key, k_scatter_max_strokes, out, decode_scatter_stroke_fields);
}

} // namespace engine::scene::detail

namespace engine::scene {

void read_stroke_options(core::JsonFields& f, ScatterStroke& s, bool& has_seed) {
    has_seed = f.has("seed");
    f.enumeration("op", s.op, detail::k_ops);
    f.number("radius", s.radius, 0.001F, k_scatter_max_stroke_radius)
        .number("density", s.density, 0.0F, 100.0F)
        .number("strength", s.strength, 0.0F, 1.0F)
        .integer("seed", s.seed, 1, 0xFFFFFFFFLL);
}

} // namespace engine::scene
