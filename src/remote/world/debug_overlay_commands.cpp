// debug.overlays and debug.shapes (issue #277): the debug overlays the
// renderer draws over the frame (collider wireframes, the navmesh, skeleton
// bones, patrol routes), toggled remotely, and the same geometry as data.
// render.screenshot's `overlays` list is parsed here too (overlay_list).

#include <array>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "engine/nav/navmesh.hpp"
#include "engine/scene/debug_lines.hpp"
#include "engine/scene/scene.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

constexpr std::array<std::string_view, 4> k_overlay_names{"colliders", "navmesh", "joints",
                                                          "routes"};
constexpr std::size_t k_default_shapes = 1000;
constexpr std::size_t k_max_shapes = 20000;

[[nodiscard]] std::string overlay_names() {
    std::string out;
    for (const std::string_view n : k_overlay_names) {
        out += (out.empty() ? "" : ", ") + std::string(n);
    }
    return out;
}

[[nodiscard]] Json overlays_json(const scene::DebugOverlays& o) {
    return Json{{"colliders", o.colliders}, {"static_bodies", o.static_bodies},
                {"dynamic_bodies", o.dynamic_bodies}, {"sensors", o.sensors},
                {"navmesh", o.navmesh}, {"joints", o.joints}, {"routes", o.routes}};
}

[[nodiscard]] std::string rgba_hex(std::uint32_t rgba) {
    char buf[10];
    std::snprintf(buf, sizeof buf, "#%02X%02X%02X%02X", rgba & 0xFFU, (rgba >> 8U) & 0xFFU,
                  (rgba >> 16U) & 0xFFU, rgba >> 24U);
    return buf;
}

[[nodiscard]] const char* kind_name(scene::DebugShapeKind k) {
    switch (k) {
    case scene::DebugShapeKind::collider: return "collider";
    case scene::DebugShapeKind::navmesh: return "navmesh";
    case scene::DebugShapeKind::joint: return "joint";
    case scene::DebugShapeKind::route: return "route";
    }
    return "collider";
}

// debug.overlays {colliders?, static_bodies?, dynamic_bodies?, sensors?,
// navmesh?, joints?, routes?}: sets the given toggles, returns them all.
RpcResult overlays(Context& ctx, const Json& params) {
    scene::DebugOverlays* o = ctx.services.debug_overlays ? ctx.services.debug_overlays() : nullptr;
    if (o == nullptr) return unavailable("debug overlays (rendering)");
    scene::DebugOverlays next = *o;
    core::JsonFields f(params, "");
    f.boolean("colliders", next.colliders)
        .boolean("static_bodies", next.static_bodies)
        .boolean("dynamic_bodies", next.dynamic_bodies)
        .boolean("sensors", next.sensors)
        .boolean("navmesh", next.navmesh)
        .boolean("joints", next.joints)
        .boolean("routes", next.routes);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    *o = next;
    return overlays_json(*o);
}

// debug.shapes {entity?, kinds?, max?}: the overlay geometry as world-space
// segments, whatever the toggles say.
RpcResult shapes(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    const Json* entity = f.raw("entity");
    const Json* kinds = f.raw("kinds");
    std::size_t max = k_default_shapes;
    f.integer("max", max, 1, static_cast<std::int64_t>(k_max_shapes));
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());

    scene::DebugOverlays wanted;
    if (kinds != nullptr && !kinds->is_null()) {
        auto list = overlay_list(*kinds, "kinds");
        if (!list) return std::unexpected(list.error());
        wanted = *list;
    } else {
        wanted.colliders = wanted.navmesh = wanted.joints = wanted.routes = true;
    }
    const entt::registry& r = ctx.scene->registry();
    scene::DebugLineInput in;
    in.max_segments = max;
    if (entity != nullptr && !entity->is_null()) {
        auto e = resolve_entity(r, *entity, "entity");
        if (!e) return std::unexpected(e.error());
        in.only = *e;
    }
    const nav::NavMesh* mesh = ctx.services.navmesh ? ctx.services.navmesh() : nullptr;
    if (mesh != nullptr && mesh->valid()) in.nav_edges = mesh->debug_edges();

    const scene::DebugLines lines = scene::collect_debug_lines(r, wanted, in);
    Json segments = Json::array();
    for (const scene::DebugSegment& s : lines.segments) {
        Json seg{{"a", vec3_json(s.a)},
                 {"b", vec3_json(s.b)},
                 {"kind", kind_name(s.kind)},
                 {"color", rgba_hex(s.rgba)}};
        if (s.entity != 0xFFFFFFFFU) seg["entity"] = s.entity;
        segments.push_back(std::move(seg));
    }
    return Json{{"segments", std::move(segments)},
                {"count", lines.segments.size()},
                {"truncated", lines.truncated}};
}

} // namespace

std::expected<scene::DebugOverlays, RpcError> overlay_list(const Json& names,
                                                           std::string_view field) {
    const std::string key(field);
    if (!names.is_array() || names.size() > 16) {
        return bad_params(key + ": expected an array of overlay names (" + overlay_names() + ")");
    }
    scene::DebugOverlays out; // every overlay off, every collider kind on
    for (std::size_t i = 0; i < names.size(); ++i) {
        const Json& n = names[i];
        const std::string_view name =
            n.is_string() ? std::string_view(n.get_ref<const std::string&>()) : std::string_view{};
        if (name == "colliders") {
            out.colliders = true;
        } else if (name == "navmesh") {
            out.navmesh = true;
        } else if (name == "joints") {
            out.joints = true;
        } else if (name == "routes") {
            out.routes = true;
        } else {
            return bad_params(key + "[" + std::to_string(i) + "]: unknown overlay " +
                              n.dump(-1, ' ', false, Json::error_handler_t::replace) +
                              " (known: " + overlay_names() + ")");
        }
    }
    return out;
}

void register_debug_overlay_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("debug.overlays",
                      "Debug overlays drawn over the frame (and in render.screenshot): "
                      "{colliders?, static_bodies?, dynamic_bodies?, sensors?, navmesh?, "
                      "joints?, routes?} (booleans; omitted keep their value) -> all of them.",
                      [ctx](const Json& p) { return overlays(*ctx, p); });
    server.add_method("debug.shapes",
                      "Overlay geometry as world-space segments: {entity?, kinds?: [colliders | "
                      "navmesh | joints | routes] (default all), max?=1000 (<= 20000)} -> "
                      "{segments: [{a, b, kind, color, entity?}], count, truncated}.",
                      [ctx](const Json& p) { return shapes(*ctx, p); });
}

} // namespace engine::remote::world
