// The decals' control surface — see include/engine/scene/decal_api.hpp.

#include "engine/scene/decal_api.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include <entt/entity/registry.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <nlohmann/json.hpp>

#include "engine/core/json_fields.hpp"
#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/decal.hpp"
#include "engine/scene/scene.hpp"

namespace engine::scene {

namespace {

using json = nlohmann::json;
using core::JsonFields;

constexpr float k_max_coord = 1.0e6F;
constexpr float k_min_size = 0.01F;
constexpr float k_max_size = 1000.0F;
constexpr float k_min_depth = 0.001F;
constexpr std::size_t k_max_name = 256;
constexpr std::int64_t k_default_limit = 256;
constexpr std::int64_t k_max_limit = 4096;
constexpr float k_default_radius = 10.0F;
// Below this |normal.y| a surface counts as a wall (the texture's top faces up).
constexpr float k_wall_y = 0.7F;

constexpr std::array<std::string_view, 6> k_placement_keys{"position", "normal", "size",
                                                           "depth", "rotation_deg", "name"};

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

[[nodiscard]] json vec3_json(const glm::vec3& v) { return json::array({v.x, v.y, v.z}); }

// The box axes (unit) of a placement with no size: x along the texture's
// width, y the normal, z toward the texture's bottom edge.
struct Axes {
    glm::vec3 x;
    glm::vec3 y;
    glm::vec3 z;
};
[[nodiscard]] Axes placement_axes(glm::vec3 normal, float rotation_deg) {
    const float len = glm::length(normal);
    const glm::vec3 n = len > 1e-6F && std::isfinite(len) ? normal / len : glm::vec3(0, 1, 0);
    glm::vec3 x;
    glm::vec3 z;
    if (std::abs(n.y) < k_wall_y) {
        z = -glm::normalize(glm::vec3(0, 1, 0) - n * n.y); // the image's top faces up
        x = glm::cross(n, z);
    } else {
        x = glm::normalize(glm::vec3(1, 0, 0) - n * n.x);
        z = glm::cross(x, n);
    }
    const float a = glm::radians(rotation_deg);
    const glm::vec3 xr = x * std::cos(a) + z * std::sin(a);
    const glm::vec3 zr = z * std::cos(a) - x * std::sin(a);
    return {xr, n, zr};
}

struct Split {
    json placement = json::object();
    json decal = json::object();
};
[[nodiscard]] Split split(const json& params) {
    Split out;
    for (const auto& [key, value] : params.items()) {
        const bool placement =
            std::find(k_placement_keys.begin(), k_placement_keys.end(), key) != k_placement_keys.end();
        (placement ? out.placement : out.decal)[key] = value;
    }
    return out;
}

// Reads the placement fields present in `f` over `p`.
void read_placement(JsonFields& f, DecalPlacement& p) {
    f.vec3("position", p.position);
    if (glm::any(glm::greaterThan(glm::abs(p.position), glm::vec3(k_max_coord)))) {
        f.fail("position", "expected coordinates within +-1e6 m");
    }
    glm::vec3 normal = p.normal;
    f.vec3("normal", normal);
    if (!(glm::length(normal) > 1e-6F)) {
        f.fail("normal", "expected a non-zero direction");
    } else {
        p.normal = glm::normalize(normal);
    }
    f.known({"size"});
    if (const json* s = f.raw("size"); s != nullptr && !s->is_null()) {
        glm::vec2 size{};
        float uniform = 0.0F;
        if (JsonFields::read_float(*s, uniform)) size = glm::vec2(uniform);
        else if (!JsonFields::read_vec2(*s, size)) size = glm::vec2(-1.0F);
        if (size.x < k_min_size || size.y < k_min_size || size.x > k_max_size ||
            size.y > k_max_size) {
            f.fail("size", "expected [width, height] (or one number) in [0.01, 1000] m");
        } else {
            p.size = size;
        }
    }
    f.number("depth", p.depth, k_min_depth, k_max_size)
        .number("rotation_deg", p.rotation_deg, -360.0F, 360.0F);
}

[[nodiscard]] bool texture_extension(const std::filesystem::path& p) {
    std::string ext = core::path_to_generic_utf8(p.extension());
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".ktx2";
}

// With a project root: every texture the decal fields name is an image file
// the renderer finds (the project's, else the engine's built-in one).
[[nodiscard]] std::expected<void, core::Error> check_textures(const json& decal,
                                                              const DecalTextureRoots& roots) {
    if (roots.project.empty()) return {};
    for (const char* key : {"albedo", "normal_map", "orm"}) {
        const auto it = decal.find(key);
        if (it == decal.end() || !it->is_string() || it->get_ref<const std::string&>().empty()) {
            continue;
        }
        const std::string& path = it->get_ref<const std::string&>();
        auto where = core::find_file_in_roots(roots.project, roots.engine, path);
        if (!where) {
            return fail(std::string(key) + ": " + (where.error().message == "no such file in the project"
                                                       ? "no file '" + path + "' in the project"
                                                       : where.error().message));
        }
        if (!texture_extension(where->file)) {
            return fail(std::string(key) + ": '" + path + "' is not a .png, .jpg or .ktx2 image");
        }
    }
    return {};
}

// Validates the decal fields against `base` without touching the scene.
[[nodiscard]] std::expected<void, core::Error> check_decal(const json& decal, const Decal& base) {
    entt::registry scratch;
    const entt::entity e = scratch.create();
    scratch.emplace<Decal>(e, base);
    return apply_component(scratch, e, "decal", decal, true);
}

[[nodiscard]] json matrix_json(const glm::mat4& m) {
    json out = json::array();
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) out.push_back(m[c][r]);
    }
    return out;
}

[[nodiscard]] glm::mat4 parent_world(const entt::registry& r, entt::entity e) {
    if (const Parent* p = r.try_get<Parent>(e); p != nullptr && r.valid(p->entity)) {
        if (const Transform* t = r.try_get<Transform>(p->entity)) return t->world;
    }
    return glm::mat4(1.0F);
}

// Writes `world` as `e`'s transform (through the codec, so the change log
// sees it) and its world matrix (the next tick propagates it anyway).
[[nodiscard]] std::expected<void, core::Error> set_world(entt::registry& r, entt::entity e,
                                                         const glm::mat4& world) {
    const glm::mat4 parent = parent_world(r, e);
    if (std::abs(glm::determinant(glm::mat3(parent))) < 1e-12F) {
        return fail("the decal's parent has a zero scale");
    }
    const glm::mat4 local = glm::inverse(parent) * world;
    if (auto ok = apply_component(r, e, "transform", matrix_json(local), true); !ok) return ok;
    r.get<Transform>(e).world = world;
    return {};
}

} // namespace

glm::mat4 decal_placement_matrix(const DecalPlacement& p) {
    const Axes a = placement_axes(p.normal, p.rotation_deg);
    glm::mat4 m(1.0F);
    m[0] = glm::vec4(a.x * p.size.x, 0.0F);
    m[1] = glm::vec4(a.y * p.depth, 0.0F);
    m[2] = glm::vec4(a.z * p.size.y, 0.0F);
    m[3] = glm::vec4(p.position, 1.0F);
    return m;
}

DecalPlacement decal_placement_of(const glm::mat4& world) {
    DecalPlacement p;
    p.position = glm::vec3(world[3]);
    const glm::vec3 x(world[0]);
    const glm::vec3 y(world[1]);
    const glm::vec3 z(world[2]);
    p.size = {glm::length(x), glm::length(z)};
    p.depth = glm::length(y);
    if (p.depth > 0.0F) p.normal = y / p.depth;
    if (p.size.x > 0.0F) {
        const Axes rest = placement_axes(p.normal, 0.0F);
        const glm::vec3 xn = x / p.size.x;
        p.rotation_deg = glm::degrees(
            std::atan2(glm::dot(glm::cross(rest.x, xn), p.normal), glm::dot(rest.x, xn)));
        // atan2's sign follows the right-hand rule about the normal; the
        // placement turns x toward z, which is the other way round.
        p.rotation_deg = -p.rotation_deg;
        if (std::abs(p.rotation_deg) < 1e-4F) p.rotation_deg = 0.0F;
    }
    return p;
}

std::expected<entt::entity, core::Error> place_decal(Scene& scene, const json& params,
                                                     const DecalTextureRoots& texture_roots) {
    if (!params.is_object()) return fail("expected an object");
    const Split parts = split(params);
    JsonFields f(parts.placement, "", true);
    if (!f.has("position")) f.fail("position", "required: the decal's centre on the surface");
    DecalPlacement placement;
    read_placement(f, placement);
    std::string name = "decal";
    f.string("name", name, k_max_name);
    if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
    if (auto ok = check_textures(parts.decal, texture_roots); !ok) return std::unexpected(ok.error());
    if (auto ok = check_decal(parts.decal, Decal{}); !ok) return std::unexpected(ok.error());

    entt::registry& r = scene.registry();
    const entt::entity e = scene.create_entity(name.empty() ? "decal" : name);
    if (auto ok = set_world(r, e, decal_placement_matrix(placement)); !ok) {
        r.destroy(e);
        return std::unexpected(ok.error());
    }
    if (auto ok = apply_component(r, e, "decal", parts.decal, true); !ok) {
        r.destroy(e);
        return std::unexpected(ok.error());
    }
    return e;
}

std::expected<void, core::Error> edit_decal(Scene& scene, entt::entity e, const json& params,
                                            const DecalTextureRoots& texture_roots) {
    entt::registry& r = scene.registry();
    if (!r.valid(e) || !r.all_of<Decal, Transform>(e)) return fail("the entity has no decal");
    if (!params.is_object()) return fail("expected an object");
    const Split parts = split(params);
    JsonFields f(parts.placement, "", true);
    DecalPlacement placement = decal_placement_of(r.get<Transform>(e).world);
    read_placement(f, placement);
    if (f.has("name")) f.fail("name", "rename with scene.set (the name component)");
    if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
    if (auto ok = check_textures(parts.decal, texture_roots); !ok) return std::unexpected(ok.error());
    if (auto ok = check_decal(parts.decal, r.get<Decal>(e)); !ok) return std::unexpected(ok.error());
    if (!parts.placement.empty()) {
        if (auto ok = set_world(r, e, decal_placement_matrix(placement)); !ok) return ok;
    }
    if (!parts.decal.empty()) return apply_component(r, e, "decal", parts.decal, true);
    return {};
}

json decal_report(const entt::registry& registry, entt::entity e) {
    json out = json::object();
    if (!registry.valid(e) || !registry.all_of<Decal, Transform>(e)) return out;
    const DecalPlacement p = decal_placement_of(registry.get<Transform>(e).world);
    const Name* name = registry.try_get<Name>(e);
    out["name"] = name != nullptr ? name->value : std::string();
    out["position"] = vec3_json(p.position);
    out["normal"] = vec3_json(p.normal);
    out["size"] = json::array({p.size.x, p.size.y});
    out["depth"] = p.depth;
    out["rotation_deg"] = p.rotation_deg;
    const json all = encode_components(registry, e);
    out["decal"] = all.contains("decal") ? all["decal"] : json::object();
    return out;
}

std::expected<std::vector<entt::entity>, core::Error>
query_decals(const entt::registry& registry, const json& params, std::size_t* total) {
    // JsonFields keeps a reference: both arms must outlive it (a ternary with
    // a temporary arm would yield a temporary copy of `params`).
    static const json k_no_filter = json::object();
    JsonFields f(params.is_null() ? k_no_filter : params, "", true);
    glm::vec3 at(0.0F);
    glm::vec3 near(0.0F);
    float radius = k_default_radius;
    std::int64_t limit = k_default_limit;
    const bool by_point = f.has("at");
    const bool by_range = f.has("near");
    f.vec3("at", at).vec3("near", near).number("radius", radius, 0.0F, k_max_coord);
    f.integer("limit", limit, 1, k_max_limit);
    if (by_point && by_range) f.fail("at", "give either at or near, not both");
    if (f.has("radius") && !by_range) f.fail("radius", "only with near");
    if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());

    struct Hit {
        std::int32_t order;
        entt::entity e;
    };
    std::vector<Hit> hits;
    for (const auto [e, t, d] : registry.view<const Transform, const Decal>().each()) {
        if (by_point || by_range) {
            if (std::abs(glm::determinant(glm::mat3(t.world))) < 1e-12F) continue;
            const glm::mat4 inv = glm::inverse(t.world);
            const glm::vec3 q = glm::vec3(inv * glm::vec4(by_point ? at : near, 1.0F));
            if (by_point && glm::any(glm::greaterThan(glm::abs(q), glm::vec3(0.5F + 1e-4F)))) continue;
            if (by_range) {
                const glm::vec3 nearest =
                    glm::vec3(t.world * glm::vec4(glm::clamp(q, glm::vec3(-0.5F), glm::vec3(0.5F)), 1.0F));
                if (glm::length(nearest - near) > radius) continue;
            }
        }
        hits.push_back({d.sort_order, e});
    }
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) {
        return a.order != b.order ? a.order < b.order : entt::to_integral(a.e) < entt::to_integral(b.e);
    });
    if (total != nullptr) *total = hits.size();
    std::vector<entt::entity> out;
    for (std::size_t i = 0; i < hits.size() && i < static_cast<std::size_t>(limit); ++i) {
        out.push_back(hits[i].e);
    }
    return out;
}

} // namespace engine::scene
