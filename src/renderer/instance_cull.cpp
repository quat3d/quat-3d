// CPU reference of the per-view instance cull — see
// include/engine/renderer/instance_cull.hpp. instance_cull.slang mirrors
// these functions operation for operation.

#include "engine/renderer/instance_cull.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

namespace engine::renderer {

std::array<glm::vec4, 6> cull_frustum_planes(const glm::mat4& view_proj) {
    // Gribb & Hartmann 2001: the rows of the clip matrix give the planes;
    // Vulkan's [0, 1] depth makes the near plane row 2 alone.
    const glm::mat4 m = glm::transpose(view_proj);
    std::array<glm::vec4, 6> planes{m[3] + m[0], m[3] - m[0], m[3] + m[1],
                                    m[3] - m[1], m[2],        m[3] - m[2]};
    for (glm::vec4& p : planes) {
        const float len = glm::length(glm::vec3(p));
        if (len > 0.0F) p /= len;
    }
    return planes;
}

CullViewGpu camera_cull_view(const glm::mat4& view_proj) {
    CullViewGpu v;
    v.planes = cull_frustum_planes(view_proj);
    v.kind = static_cast<std::uint32_t>(CullViewKind::planes);
    // Clip y = P11 * view y (plus jitter, a multiple of the w row): the
    // length of the matrix's y row is P11, the view rotation being
    // orthonormal. A w row without xyz is an orthographic projection.
    const glm::mat4 m = glm::transpose(view_proj);
    const float p11 = glm::length(glm::vec3(m[1]));
    const bool ortho = glm::length(glm::vec3(m[3])) < 1e-6F;
    v.lod_scale = std::isfinite(p11) ? (ortho ? -p11 : p11) : 0.0F;
    return v;
}

CullViewGpu cascade_cull_view(std::uint32_t cascade, float min_caster_texels,
                              float reference_height) {
    CullViewGpu v;
    v.kind = static_cast<std::uint32_t>(CullViewKind::cascade);
    v.cascade = cascade;
    v.min_caster_texels = std::max(min_caster_texels, 0.0F);
    v.lod_scale = reference_height > 0.0F && std::isfinite(reference_height)
                      ? 1.0F / reference_height
                      : 0.0F;
    return v;
}

CullViewGpu keep_all_cull_view() {
    CullViewGpu v;
    v.kind = static_cast<std::uint32_t>(CullViewKind::all);
    return v;
}

CullReceiver cull_receiver(const glm::mat4& view, const glm::mat4& projection,
                           float margin_texels) {
    CullReceiver r;
    r.margin_texels = margin_texels;
    const std::array<glm::vec4, 6> planes = cull_frustum_planes(projection * view);
    for (std::size_t i = 0; i < r.sides.size(); ++i) r.sides[i] = planes[i];
    // View depth = -z of view space (the cascades split along it).
    r.depth = -glm::vec4(view[0][2], view[1][2], view[2][2], view[3][2]);
    return r;
}

ResolvedCullView resolve_cull_view(const CullViewGpu& view, const GpuCascades& cascades,
                                   const CullReceiver* receiver) {
    ResolvedCullView out;
    switch (static_cast<CullViewKind>(view.kind)) {
    case CullViewKind::planes:
        out.planes = view.planes;
        out.lod_scale = view.lod_scale;
        break;
    case CullViewKind::cascade: {
        const std::uint32_t c = std::min(view.cascade, max_cascades - 1);
        out.planes = cull_frustum_planes(cascades.view_proj[c]);
        out.near_extrude = std::max(cascades.limits.y, 0.0F);
        out.texel_world = cascades.texel_world[static_cast<glm::length_t>(c)];
        out.min_caster_texels = view.min_caster_texels;
        out.shadow = true;
        out.lod_scale = view.lod_scale;
        out.lod_cascade = true;
        if (receiver != nullptr) {
            // The cascade shades [start, split_far[c]], where its start
            // reaches back into the previous cascade's blend band.
            const auto ci = static_cast<glm::length_t>(c);
            const float prev_start = c >= 2 ? cascades.split_far[ci - 2] : cascades.params.y;
            float start = c == 0 ? cascades.params.y : cascades.split_far[ci - 1];
            if (c > 0) start -= cascades.params.z * (start - prev_start);
            out.has_receiver = true;
            out.receiver = *receiver;
            out.slice = {start, cascades.split_far[ci]};
            out.away = glm::vec3(out.planes[4]); // depth grows away from the sun
            out.sweep = cascades.depth_range[ci] + out.near_extrude;
            out.margin = receiver->margin_texels * out.texel_world;
        }
        break;
    }
    default:
        out.keep_all = true;
        break;
    }
    return out;
}

glm::vec4 world_sphere(const glm::mat4& model, const glm::vec4& local) {
    const glm::vec3 centre(model * glm::vec4(glm::vec3(local), 1.0F));
    const float s2 = std::max({glm::dot(glm::vec3(model[0]), glm::vec3(model[0])),
                               glm::dot(glm::vec3(model[1]), glm::vec3(model[1])),
                               glm::dot(glm::vec3(model[2]), glm::vec3(model[2]))});
    return {centre, local.w * std::sqrt(s2)};
}

bool cull_accepts(const ResolvedCullView& view, const CullDrawGpu& draw, const glm::vec4& sphere,
                  const glm::vec3& camera) {
    if (view.keep_all || (draw.flags & cull_draw_never_cull) != 0) return true;
    const glm::vec3 c(sphere);
    const float r = sphere.w;
    for (std::size_t i = 0; i < view.planes.size(); ++i) {
        const glm::vec4& p = view.planes[i];
        const float slack = i == 4 ? view.near_extrude : 0.0F;
        if (glm::dot(glm::vec3(p), c) + p.w < -(r + slack)) return false;
    }
    if (view.has_receiver) {
        // The caster's sphere swept away from the sun across the cascade
        // must reach the camera slice the cascade shades (a segment-swept
        // sphere against each plane of a convex volume: conservative).
        const glm::vec3 b = c + view.away * view.sweep;
        const float slack = r + view.margin;
        for (const glm::vec4& p : view.receiver.sides) {
            const float da = glm::dot(glm::vec3(p), c) + p.w;
            const float db = glm::dot(glm::vec3(p), b) + p.w;
            if (std::max(da, db) < -slack) return false;
        }
        const glm::vec4& f = view.receiver.depth;
        const float za = glm::dot(glm::vec3(f), c) + f.w;
        const float zb = glm::dot(glm::vec3(f), b) + f.w;
        if (std::max(za, zb) < view.slice.x - slack) return false;
        if (std::min(za, zb) > view.slice.y + slack) return false;
    }
    if (view.shadow) {
        // Projected size: a caster narrower than the threshold in texels.
        if (view.texel_world > 0.0F && view.min_caster_texels > 0.0F &&
            2.0F * r < view.min_caster_texels * view.texel_world) {
            return false;
        }
        if (draw.shadow_distance > 0.0F && glm::length(c - camera) - r > draw.shadow_distance) {
            return false;
        }
    }
    return true;
}

float cull_lod_size(const ResolvedCullView& view, const glm::vec4& sphere,
                    const glm::vec3& camera) {
    constexpr float k_lod0 = std::numeric_limits<float>::max();
    const float r = sphere.w;
    if (view.lod_cascade) {
        if (view.texel_world <= 0.0F || view.lod_scale <= 0.0F) return k_lod0;
        return 2.0F * r / view.texel_world * view.lod_scale;
    }
    if (view.lod_scale < 0.0F) return r * -view.lod_scale;
    if (view.lod_scale == 0.0F) return k_lod0;
    const float d = glm::length(glm::vec3(sphere) - camera);
    return r * view.lod_scale / std::max(d, 1e-6F);
}

float shadow_fade_band(float shadow_distance) {
    return std::min(shadow_distance, std::max(shadow_fade_min_band,
                                              shadow_fade_fraction * shadow_distance));
}

float cull_shadow_fade(const ResolvedCullView& view, const CullDrawGpu& draw,
                       const glm::vec4& sphere, const glm::vec3& camera) {
    if (!view.shadow || draw.shadow_distance <= 0.0F || (draw.flags & cull_draw_never_cull) != 0) {
        return 1.0F;
    }
    const float edge = glm::length(glm::vec3(sphere) - camera) - sphere.w;
    const float band = shadow_fade_band(draw.shadow_distance);
    const float share = std::clamp((draw.shadow_distance - edge) / band, 0.0F, 1.0F);
    if (share >= 1.0F) return 1.0F;
    // As the kernel packs it (instance_cull.slang pack_entry / entry_fade).
    const auto q = static_cast<std::uint32_t>(std::lround(share * static_cast<float>(lod_fade_full)));
    return q >= lod_fade_full ? 1.0F
                              : static_cast<float>(q) / static_cast<float>(lod_fade_full);
}

std::uint32_t cull_fade_step(const CullViewGpu& view, const LodSettings& settings) {
    return static_cast<CullViewKind>(view.kind) == CullViewKind::planes
               ? lod_fade_step(static_cast<std::uint32_t>(std::max(settings.crossfade_frames, 0)))
               : lod_fade_step(0);
}

void set_cull_lod_params(CullParamsGpu& params, const CullLodInput& lod, std::uint32_t slots) {
    const LodSettings s = lod.settings.sanitized();
    const std::array<float, 3> t = s.thresholds();
    params.lod_thresholds = {t[0], t[1], t[2], 0.0F};
    const float bias = std::isfinite(lod.shadow_bias) ? std::clamp(lod.shadow_bias, -8.0F, 8.0F)
                                                      : 0.0F;
    params.lod_params = {s.hysteresis, bias, 0.0F, 0.0F};
    params.lod_info = {slots, lod.frame,
                       lod_fade_step(static_cast<std::uint32_t>(std::max(s.crossfade_frames, 0))),
                       s.enabled ? 1U : 0U};
}

void append_cull_chunks(std::uint32_t draw_index, std::uint32_t first_instance,
                        std::uint32_t instance_count, std::span<const InstanceRun> runs,
                        std::vector<CullChunkGpu>& out) {
    if (runs.empty()) {
        for (std::uint32_t k = 0; k < instance_count; k += cull_chunk_size) {
            out.push_back({draw_index, k, first_instance + k, std::min(cull_chunk_size, instance_count - k)});
        }
        return;
    }
    std::uint32_t local = 0;
    for (const InstanceRun& run : runs) {
        for (std::uint32_t k = 0; k < run.count; k += cull_chunk_size) {
            const std::uint32_t live = std::min(cull_chunk_size, run.count - k);
            out.push_back({draw_index, local, run.first + k, live});
            local += live;
        }
    }
}

std::vector<std::vector<CullBuckets>>
reference_cull(std::span<const CullViewGpu> views, const GpuCascades& cascades,
               std::span<const CullDrawGpu> draws, std::span<const InstanceData> instances,
               const glm::vec3& camera, const CullReceiver* receiver, const CullLodInput& lod,
               std::span<std::uint32_t> history, std::uint32_t slots,
               std::span<const CullChunkGpu> chunks, std::span<const InstanceData> gpu_instances) {
    std::vector<CullChunkGpu> contiguous;
    if (chunks.empty()) {
        for (std::size_t d = 0; d < draws.size(); ++d) {
            append_cull_chunks(static_cast<std::uint32_t>(d), draws[d].first_instance, draws[d].instance_count,
                               {}, contiguous);
        }
        chunks = contiguous;
    }
    const LodSettings settings = lod.settings.sanitized();
    const std::array<float, 3> thresholds = settings.thresholds();
    const float shadow_bias =
        std::isfinite(lod.shadow_bias) ? std::clamp(lod.shadow_bias, -8.0F, 8.0F) : 0.0F;
    std::vector<std::vector<CullBuckets>> out(views.size());
    for (std::size_t v = 0; v < views.size(); ++v) {
        const ResolvedCullView view = resolve_cull_view(views[v], cascades, receiver);
        const std::uint32_t fade_step = cull_fade_step(views[v], settings);
        const float view_bias = view.shadow ? shadow_bias : 0.0F;
        out[v].resize(draws.size());
        for (const CullChunkGpu& chunk : chunks) {
            if (chunk.draw >= draws.size()) continue;
            const CullDrawGpu& draw = draws[chunk.draw];
            CullBuckets& buckets = out[v][chunk.draw];
            const std::span<const InstanceData> source =
                draw.source == cull_source_gpu ? gpu_instances : instances;
            for (std::uint32_t t = 0; t < chunk.live; ++t) {
                const std::uint32_t i = chunk.source_first + t;
                if (i >= source.size()) break;
                const InstanceData& inst = source[i];
                const glm::vec4 sphere = world_sphere(inst.model, draw.local_sphere);
                if (!cull_accepts(view, draw, sphere, camera)) continue;
                const float shadow_fade = cull_shadow_fade(view, draw, sphere, camera);
                // A solid entry of `lod`, or a fading one past the caster
                // distance's fade band start.
                const auto put = [&](std::uint32_t lod) {
                    if (shadow_fade < 1.0F) {
                        buckets[fading_bucket(lod)].push_back({i, shadow_fade});
                    } else {
                        buckets[solid_bucket(lod)].push_back({i, 1.0F});
                    }
                };
                if (view.keep_all || (draw.flags & cull_draw_never_cull) != 0 ||
                    draw.lod_count <= 1 || !settings.enabled) {
                    put(0);
                    continue;
                }
                const float size = cull_lod_size(view, sphere, camera) *
                                   std::exp2(-(draw.lod_bias + view_bias));
                // History key: slot + 1 and tag (instance_lod.hpp set_lod_key).
                const auto slot1 = static_cast<std::uint32_t>(inst.normal[2].w);
                const bool keyed = slot1 > 0 && slot1 <= slots && !history.empty();
                const std::size_t at = std::size_t{v} * slots + (slot1 - 1U);
                const std::uint32_t tag =
                    keyed ? static_cast<std::uint32_t>(inst.normal[1].w) : 0U;
                const std::uint32_t word = keyed && at < history.size() ? history[at] : 0U;
                const LodStep step =
                    lod_step(size, word, tag, lod.frame, draw.lod_count,
                             thresholds, settings.hysteresis, fade_step);
                if (keyed && at < history.size()) history[at] = step.word;
                if (shadow_fade < 1.0F && step.count == 1) {
                    put(step.entries[0].bucket % max_instance_lods);
                    continue;
                }
                for (std::uint32_t e = 0; e < step.count; ++e) {
                    buckets[step.entries[e].bucket].push_back({i, step.entries[e].fade});
                }
            }
        }
    }
    return out;
}

std::vector<std::vector<std::vector<std::uint32_t>>>
reference_visible(const std::vector<std::vector<CullBuckets>>& buckets) {
    std::vector<std::vector<std::vector<std::uint32_t>>> out(buckets.size());
    for (std::size_t v = 0; v < buckets.size(); ++v) {
        out[v].resize(buckets[v].size());
        for (std::size_t d = 0; d < buckets[v].size(); ++d) {
            std::vector<std::uint32_t>& ids = out[v][d];
            for (const std::vector<CullEntry>& b : buckets[v][d]) {
                for (const CullEntry& e : b) ids.push_back(e.index);
            }
            std::sort(ids.begin(), ids.end());
            ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
        }
    }
    return out;
}

} // namespace engine::renderer
