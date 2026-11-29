// Codec component `dynamic_mesh`: Runtime-generated mesh (ROADMAP R23.2): an id
// in the dynamic mesh store, an optional generator spec, a flat material and
// an optional static mesh collider.
// Registered by the generated engine_components.cpp (ROADMAP S9); see
// include/engine/scene/component_registry.hpp and src/scene/codec/README.md.

#include <cstddef>
#include <expected>
#include <string>
#include <string_view>
#include <utility>

#include "engine/core/json_fields.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/dynamic_mesh.hpp"
#include "scene/component_json_internal.hpp"

namespace engine::scene::codec {

namespace {

using namespace detail;
using core::JsonFields;

constexpr core::EnumName<DynamicCollider> k_dynamic_colliders[] = {
    {"none", DynamicCollider::none},
    {"mesh", DynamicCollider::mesh},
};

// Generator specs are checked when they run (geometry_spec.cpp); here only
// their size is bounded.
constexpr std::size_t k_max_generator_bytes = std::size_t{1} << 20;

// The flat material: primitive's fields without its shape (colour, metallic,
// roughness, emissive_nits, shader, shader_params).
[[nodiscard]] json material_json(const Primitive& p) {
    json j = primitive_fields_json(p);
    j.erase("shape");
    return j;
}

void read_material(JsonFields& f, Primitive& p) {
    const PrimitiveShape shape = p.shape;
    read_primitive_fields(f, p);
    p.shape = shape; // a material has no shape
}

[[nodiscard]] json encode(const DynamicMesh& m) {
    json j = {{"mesh", m.mesh},
              {"material", material_json(m.material)},
              {"collider", m.collider == DynamicCollider::mesh ? "mesh" : "none"}};
    if (!m.generator.is_null()) {
        j["generator"] = m.generator;
    }
    return j;
}

void decode(JsonFields& f, DynamicMesh& m) {
    const std::string before = m.mesh;
    f.string("mesh", m.mesh, 128);
    if (m.mesh != before && !valid_dynamic_mesh_id(m.mesh)) {
        f.fail("mesh", "expected 1-128 printable ASCII characters without spaces");
    }
    if (const json* g = f.raw("generator")) {
        if (g->is_null()) {
            m.generator = nullptr;
        } else if (!g->is_object()) {
            f.fail("generator", "expected a generator spec object (see docs/geometry.md) or null");
        } else if (g->dump(-1, ' ', false, json::error_handler_t::replace).size() > k_max_generator_bytes) {
            f.fail("generator", "is larger than 1 MiB");
        } else {
            m.generator = *g;
        }
    }
    if (const json* mat = f.raw("material")) {
        JsonFields mf(*mat, "dynamic_mesh.material", f.strict());
        read_material(mf, m.material);
        if (auto done = mf.finish(); !done) {
            f.fail("material", done.error().message); // names the nested field
        }
    }
    f.enumeration("collider", m.collider, k_dynamic_colliders);
}

} // namespace

std::expected<void, core::Error> register_dynamic_mesh(ComponentRegistry& registry) {
    // Between primitive (200) and material (300): like a primitive it builds
    // the MeshRenderer that a material overrides (material lists it in after).
    ComponentCodec codec{.name = "dynamic_mesh",
                         .summary = "Runtime-generated mesh: an id in the dynamic mesh store, an optional "
                                    "generator spec (roof, sweep, extrude, stone), a flat material and an "
                                    "optional static mesh collider",
                         .addable = true,
                         .writable = true,
                         .order = 250,
                         .after = {"transform"}};
    codec.encode = [](const entt::registry& r, entt::entity e, const EncodeOptions& /*options*/) {
        return encode(r.get<DynamicMesh>(e));
    };
    codec.apply = [](entt::registry& r, entt::entity e, const json& v, bool strict)
        -> std::expected<void, core::Error> {
        if (r.all_of<Primitive>(e)) {
            return std::unexpected(core::Error{
                "dynamic_mesh: the entity has a primitive; remove it first (both would build its MeshRenderer)"});
        }
        auto merged = merge<DynamicMesh>(r, e, v, "dynamic_mesh", strict, decode);
        if (merged) {
            // Rebuild the MeshRenderer and the body from the (possibly new) mesh.
            if (auto* rt = r.try_get<DynamicMeshRuntime>(e)) {
                rt->resolved_version = 0;
                rt->resolved_material = 0;
                rt->collider_version = 0;
            }
        }
        return merged;
    };
    codec.remove = [](entt::registry& r, entt::entity e) {
        if (r.remove<DynamicMesh>(e) == 0) return false;
        r.remove<MeshRenderer>(e); // it drew the dynamic mesh
        // Its body (if any) has no DynamicMesh now: physics_system removes it.
        r.remove<DynamicMeshRuntime>(e);
        return true;
    };
    ComponentCodec typed = typed_codec<DynamicMesh>(std::move(codec));
    // The resolved mesh goes with it. A duplicate resolves its own: it must
    // not share the source's collider body.
    add_copy_hooks<DynamicMeshRuntime>(
        typed, {.duplicate = [](DynamicMeshRuntime& rt) { rt = DynamicMeshRuntime{}; }});
    return registry.add(std::move(typed));
}

} // namespace engine::scene::codec
