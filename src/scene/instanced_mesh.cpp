// InstancedMesh collection — see include/engine/scene/instanced_mesh.hpp.
// (GPU-side resolution lives in instanced_mesh_resolve.cpp, so this file
// stays device-free and unit-testable.)

#include "engine/scene/instanced_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include <entt/entity/registry.hpp>
#include <glm/gtc/quaternion.hpp>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/material_foliage.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/instance_lod.hpp"
#include "fnv_hash.hpp"

namespace engine::scene {

namespace {

using Planes = std::array<glm::vec4, 6>;

// Gribb-Hartmann planes of a view-projection with Vulkan [0, 1] depth,
// normalised so plane distances are in world units (needed for spheres).
// Planes point inward.
[[nodiscard]] Planes frustum_planes(const glm::mat4& view_proj) {
    const glm::mat4 m = glm::transpose(view_proj);
    Planes planes{m[3] + m[0], m[3] - m[0], m[3] + m[1], m[3] - m[1], m[2], m[3] - m[2]};
    for (glm::vec4& p : planes) {
        const float len = glm::length(glm::vec3(p));
        if (len > 0.0F) p /= len;
    }
    return planes;
}

[[nodiscard]] bool sphere_visible(const Planes& planes, const glm::vec3& centre, float radius) {
    for (const glm::vec4& p : planes) {
        if (glm::dot(glm::vec3(p), centre) + p.w < -radius) return false;
    }
    return true;
}

[[nodiscard]] bool is_transparent(const asset::MaterialAsset* material) {
    return material != nullptr &&
           (material->params.flags & (asset::material_blend | asset::material_transmission)) != 0;
}

[[nodiscard]] const asset::MeshAsset* mesh_of(const InstancedMeshPart& part) {
    return part.mesh.valid() ? &*part.mesh : nullptr;
}

[[nodiscard]] const asset::MaterialAsset* material_of(const InstancedMeshPart& part) {
    return part.material.valid() ? &*part.material : nullptr;
}

// Calls emit(model, placement, index) for every placement of the entity
// whose world bounding sphere intersects the frustum (model = world *
// placement, index = the placement's position in `mesh.instances`).
// `pad` (instance-frame units) grows the sphere: how far the wind moves the
// model (R14.2).
template <typename Emit>
void for_each_visible(const Planes& planes, const Transform& transform, const InstancedMesh& mesh,
                      const InstancedMeshParts& parts, Emit&& emit, float pad = 0.0F) {
    const glm::vec4 local_centre(glm::vec3(parts.bounds), 1.0F);
    const float radius = parts.bounds.w + pad;
    for (std::size_t index = 0; index < mesh.instances.size(); ++index) {
        const glm::mat4 placement = instance_matrix(mesh.instances[index]);
        const glm::mat4 model = transform.world * placement;
        const glm::vec3 centre(model * local_centre);
        const float max_scale2 = std::max({glm::dot(glm::vec3(model[0]), glm::vec3(model[0])),
                                           glm::dot(glm::vec3(model[1]), glm::vec3(model[1])),
                                           glm::dot(glm::vec3(model[2]), glm::vec3(model[2]))});
        if (!sphere_visible(planes, centre, radius * std::sqrt(max_scale2))) continue;
        emit(model, placement, index);
    }
}

} // namespace

glm::mat4 instance_matrix(const InstanceTransform& instance) {
    glm::mat4 m = glm::mat4_cast(instance.rotation);
    m[0] *= instance.scale.x;
    m[1] *= instance.scale.y;
    m[2] *= instance.scale.z;
    m[3] = glm::vec4(instance.position, 1.0F);
    return m;
}

std::uint64_t instanced_mesh_source_hash(const InstancedMesh& mesh) {
    Fnv64 h;
    h.str(mesh.gltf_path);
    if (mesh.gltf_path.empty()) {
        const Primitive& p = mesh.primitive;
        h.u32(static_cast<std::uint32_t>(p.shape));
        for (int i = 0; i < 4; ++i) h.f32(p.color[i]);
        h.f32(p.metallic);
        h.f32(p.roughness);
        for (int i = 0; i < 3; ++i) h.f32(p.emissive_nits[i]);
        h.str(p.shader);
        for (const glm::vec4& v : p.shader_params) {
            for (int i = 0; i < 4; ++i) h.f32(v[i]);
        }
    } else {
        h.str(mesh.gltf_node);
    }
    return h.nonzero();
}

glm::vec4 instanced_parts_bounds(std::span<const InstancedMeshPart> parts) {
    const asset::Aabb box = instanced_parts_box(parts);
    if (box.min == box.max) return glm::vec4(0.0F);
    return {(box.min + box.max) * 0.5F, glm::length(box.max - box.min) * 0.5F};
}

asset::Aabb instanced_parts_box(std::span<const InstancedMeshPart> parts) {
    glm::vec3 lo(std::numeric_limits<float>::max());
    glm::vec3 hi(std::numeric_limits<float>::lowest());
    bool any = false;
    for (const InstancedMeshPart& part : parts) {
        const asset::MeshAsset* mesh = mesh_of(part);
        if (mesh == nullptr) continue;
        const asset::Aabb& b = mesh->bounds;
        for (int corner = 0; corner < 8; ++corner) {
            const glm::vec3 p((corner & 1) != 0 ? b.max.x : b.min.x,
                              (corner & 2) != 0 ? b.max.y : b.min.y,
                              (corner & 4) != 0 ? b.max.z : b.min.z);
            const glm::vec3 q(part.local * glm::vec4(p, 1.0F));
            lo = glm::min(lo, q);
            hi = glm::max(hi, q);
            any = true;
        }
    }
    if (!any) return {};
    return {lo, hi};
}

std::vector<renderer::FoliageWindDraw>
instanced_parts_wind(std::span<const InstancedMeshPart> parts,
                     const renderer::FoliageWindTuning& tuning, float wind_scale) {
    std::vector<renderer::FoliageWindDraw> out(parts.size());
    // The model bends with its first foliage material's settings, and its
    // detail waves run at that material's rate for every part, so bark and
    // leaves move together.
    const asset::MaterialAsset* model_material = nullptr;
    for (const InstancedMeshPart& part : parts) {
        const asset::MaterialAsset* m = material_of(part);
        if (m != nullptr && asset::material_is_foliage(*m)) {
            model_material = m;
            break;
        }
    }
    if (model_material == nullptr) return out;
    const renderer::FoliageWindSettings model =
        renderer::tuned(asset::foliage_wind_settings(model_material->params), tuning, wind_scale);
    const asset::Aabb box = instanced_parts_box(parts);
    for (std::size_t i = 0; i < parts.size(); ++i) {
        const asset::MaterialAsset* m = material_of(parts[i]);
        renderer::FoliageWindSettings s = model;
        s.flutter = 0.0F;
        if (m != nullptr && asset::material_is_foliage(*m)) {
            s.flutter =
                renderer::tuned(asset::foliage_wind_settings(m->params), tuning, wind_scale).flutter;
        }
        out[i] = renderer::make_foliage_wind_part(s, box, parts[i].local);
    }
    return out;
}

bool instanced_meshes_need_resolve(const entt::registry& registry) {
    for (auto [e, mesh] : registry.view<const InstancedMesh>().each()) {
        const auto* parts = registry.try_get<InstancedMeshParts>(e);
        if (parts == nullptr || parts->resolved != instanced_mesh_source_hash(mesh)) return true;
    }
    return false;
}

std::size_t append_instanced_draws(const entt::registry& registry,
                                   const glm::mat4& cull_view_proj, InstancedPass pass,
                                   renderer::InstancedDrawList& out,
                                   renderer::MotionHistory* motion,
                                   renderer::LodSlots* lod_slots,
                                   const renderer::FoliageWindTuning* wind) {
    struct Bucket {
        const asset::MeshAsset*              mesh = nullptr;
        const asset::MaterialAsset*          material = nullptr;
        float                                shadow_distance = 0.0F; // shadow pass only
        float                                lod_bias = 0.0F;
        renderer::FoliageWindDraw            wind{}; // R14.2
        std::vector<renderer::InstanceData>  instances;
        std::vector<renderer::InstanceMotion> motion;
        std::vector<renderer::PickOwner>      owners;
    };
    std::vector<Bucket> buckets;
    std::vector<int>    part_bucket; // per part of the current entity; -1 = not drawn here
    std::vector<renderer::FoliageWindDraw> part_wind; // per part of the current entity
    const Planes planes = frustum_planes(cull_view_proj);
    const bool with_motion = out.motion.size() == out.instances.size();
    const bool with_owners = out.with_owners && out.owners.size() == out.instances.size();

    for (auto [e, transform, mesh, parts] :
         registry.view<const Transform, const InstancedMesh, const InstancedMeshParts>(
                 entt::exclude<Hidden>)
             .each()) {
        if (mesh.instances.empty() || parts.parts.empty()) continue;
        if (pass == InstancedPass::shadow && !mesh.cast_shadows) continue;
        // Entities with different caster distances never share a shadow draw
        // (the GPU cull reads the distance per draw).
        const float shadow_distance =
            pass == InstancedPass::shadow ? std::max(mesh.shadow_distance, 0.0F) : 0.0F;
        // Likewise for the level-of-detail bias (R9.4.2).
        const float lod_bias = std::isfinite(mesh.lod_bias) ? mesh.lod_bias : 0.0F;

        // R14.2: how each part bends in the wind (entities differing in it
        // never share a draw), and how far the model can move.
        part_wind.assign(parts.parts.size(), renderer::FoliageWindDraw{});
        float wind_pad = 0.0F;
        if (wind != nullptr) {
            part_wind = instanced_parts_wind(parts.parts, *wind, mesh.wind_scale);
            for (const renderer::FoliageWindDraw& w : part_wind) {
                wind_pad = std::max(wind_pad, renderer::foliage_wind_reach(w));
            }
        }

        // Map this entity's parts to shared (mesh, material) buckets once.
        part_bucket.assign(parts.parts.size(), -1);
        bool any = false;
        for (std::size_t i = 0; i < parts.parts.size(); ++i) {
            const asset::MeshAsset* m = mesh_of(parts.parts[i]);
            const asset::MaterialAsset* mat = material_of(parts.parts[i]);
            if (m == nullptr || is_transparent(mat)) continue;
            const renderer::FoliageWindDraw& w = part_wind[i];
            auto it = std::find_if(buckets.begin(), buckets.end(), [&](const Bucket& b) {
                return b.mesh == m && b.material == mat && b.shadow_distance == shadow_distance &&
                       b.lod_bias == lod_bias && b.wind == w;
            });
            if (it == buckets.end()) {
                buckets.push_back(Bucket{m, mat, shadow_distance, lod_bias, w, {}, {}, {}});
                it = buckets.end() - 1;
            }
            part_bucket[i] = static_cast<int>(it - buckets.begin());
            any = true;
        }
        if (!any) continue;

        // Recorded before culling, so an entity entering the view still has
        // last frame's transform.
        const glm::mat4 prev_world =
            motion != nullptr
                ? motion->advance(static_cast<std::uint64_t>(entt::to_integral(e)), transform.world)
                : transform.world;
        // R9.4.2: one stable LOD history slot per (placement, part), whether
        // or not the placement is visible this frame (both passes ask for the
        // same range; the camera list and the casters' differ).
        const std::size_t part_count = parts.parts.size();
        const renderer::LodSlots::Range lod_range =
            lod_slots != nullptr && mesh.instances.size() <= renderer::max_lod_slots / part_count
                ? lod_slots->range(static_cast<std::uint64_t>(entt::to_integral(e)),
                                   static_cast<std::uint32_t>(mesh.instances.size() * part_count))
                : renderer::LodSlots::Range{};
        for_each_visible(planes, transform, mesh, parts, [&](const glm::mat4& model,
                                                             const glm::mat4& placement,
                                                             std::size_t index) {
            for (std::size_t i = 0; i < part_count; ++i) {
                if (part_bucket[i] < 0) continue;
                Bucket& b = buckets[static_cast<std::size_t>(part_bucket[i])];
                renderer::InstanceData data = renderer::make_instance_data(model * parts.parts[i].local);
                if (lod_range.tag != 0) {
                    renderer::set_lod_key(
                        data, lod_range.base + static_cast<std::uint32_t>(index * part_count + i),
                        lod_range.tag);
                }
                b.instances.push_back(data);
                if (with_motion) {
                    b.motion.push_back(renderer::make_instance_motion(prev_world * placement *
                                                                      parts.parts[i].local));
                }
                if (with_owners) {
                    // render.pick reports the entity and the placement.
                    b.owners.push_back({entt::to_integral(e), static_cast<std::uint32_t>(index)});
                }
            }
        }, wind_pad);
    }

    std::size_t appended = 0;
    for (Bucket& b : buckets) {
        if (b.instances.empty()) continue;
        renderer::InstancedDraw draw;
        draw.mesh = b.mesh;
        draw.material = b.material;
        draw.shadow_distance = b.shadow_distance;
        draw.lod_bias = b.lod_bias;
        if (b.wind.moves()) {
            draw.wind = b.wind;
            draw.bounds = renderer::foliage_wind_bounds(b.mesh->bounds, b.wind);
        }
        draw.first_instance = static_cast<std::uint32_t>(out.instances.size());
        draw.instance_count = static_cast<std::uint32_t>(b.instances.size());
        out.instances.insert(out.instances.end(), b.instances.begin(), b.instances.end());
        out.motion.insert(out.motion.end(), b.motion.begin(), b.motion.end());
        out.owners.insert(out.owners.end(), b.owners.begin(), b.owners.end());
        out.draws.push_back(draw);
        appended += b.instances.size();
    }
    return appended;
}

std::size_t append_instanced_transparent_items(const entt::registry& registry,
                                               const glm::mat4& cull_view_proj,
                                               std::vector<renderer::DrawItem>& out) {
    const std::size_t before = out.size();
    const Planes planes = frustum_planes(cull_view_proj);
    for (auto [e, transform, mesh, parts] :
         registry.view<const Transform, const InstancedMesh, const InstancedMeshParts>(
                 entt::exclude<Hidden>)
             .each()) {
        const bool any = std::any_of(parts.parts.begin(), parts.parts.end(), [](const auto& p) {
            return mesh_of(p) != nullptr && is_transparent(material_of(p));
        });
        if (!any || mesh.instances.empty()) continue;
        for_each_visible(planes, transform, mesh, parts,
                         [&](const glm::mat4& model, const glm::mat4& /*placement*/,
                             std::size_t /*index*/) {
            for (const InstancedMeshPart& part : parts.parts) {
                const asset::MaterialAsset* mat = material_of(part);
                if (mesh_of(part) == nullptr || !is_transparent(mat)) continue;
                renderer::DrawItem item;
                item.mesh = mesh_of(part);
                item.material = mat;
                item.model = model * part.local;
                out.push_back(item);
            }
        });
    }
    return out.size() - before;
}

FrameDrawLists build_frame_draw_lists(const entt::registry& registry,
                                      std::span<const renderer::DrawItem> opaque_items,
                                      std::span<const renderer::DrawItem> shadow_items,
                                      const glm::mat4& camera_view_proj,
                                      const glm::mat4& shadow_cull_view_proj,
                                      renderer::MotionHistory* opaque_motion,
                                      renderer::LodSlots* lod_slots, bool pick_owners,
                                      const renderer::FoliageWindTuning* wind) {
    FrameDrawLists lists{renderer::batch_draws(opaque_items, pick_owners), renderer::batch_draws(shadow_items)};
    append_instanced_draws(registry, shadow_cull_view_proj, InstancedPass::shadow, lists.shadow,
                           nullptr, lod_slots, wind);
    append_instanced_draws(registry, camera_view_proj, InstancedPass::opaque, lists.opaque,
                           opaque_motion, lod_slots, wind);
    return lists;
}

std::size_t frame_draw_count(const FrameDrawLists& lists, std::size_t transparent_items) {
    return lists.opaque.draws.size() + lists.shadow.draws.size() + transparent_items;
}

FrameDrawStats frame_draw_stats(const FrameDrawLists& lists,
                                std::span<const renderer::DrawItem> transparent,
                                bool with_shadows) {
    FrameDrawStats stats;
    const auto add = [&stats](const renderer::InstancedDrawList& list) {
        for (const renderer::InstancedDraw& d : list.draws) {
            ++stats.draws;
            stats.instances += d.instance_count;
            if (d.mesh != nullptr) {
                stats.triangles += std::uint64_t{d.instance_count} * (d.mesh->index_count / 3);
            }
        }
    };
    add(lists.opaque);
    if (with_shadows) add(lists.shadow);
    for (const renderer::DrawItem& item : transparent) {
        if (item.mesh == nullptr) continue;
        ++stats.draws;
        ++stats.instances;
        stats.triangles += item.mesh->index_count / 3;
    }
    return stats;
}

} // namespace engine::scene
