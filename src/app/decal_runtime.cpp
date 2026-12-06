// Decal wiring — see decal_runtime.hpp.

#include "app/decal_runtime.hpp"

#include <cstdio>
#include <utility>

#include <entt/entity/registry.hpp>

#include "engine/core/photometric_units.hpp"
#include "engine/core/profile.hpp"
#include "engine/rhi/device.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/decal.hpp"

namespace quat::app {

namespace {

namespace r = engine::renderer;
namespace sc = engine::scene;

// A Decal's look without its texture slots (decal_look below adds them).
[[nodiscard]] r::DecalLook decal_look(const sc::Decal& d) {
    r::DecalLook look;
    look.color = d.color;
    look.roughness = d.roughness;
    look.metallic = d.metallic;
    look.normal_strength = d.normal_strength;
    look.emissive = d.emissive_nits / engine::core::photometry::k_nits_per_unit;
    look.channels = d.channels & r::decal_channel_mask;
    look.angle_fade_start_deg = d.angle_fade_start;
    look.angle_fade_end_deg = d.angle_fade_end;
    look.edge_fade = d.edge_fade;
    look.fade_distance = d.fade_distance;
    look.fade_length = d.fade_length;
    return look;
}

} // namespace

DecalRuntime::DecalRuntime(const engine::rhi::Device& device,
                           engine::rhi::GpuAllocator& allocator,
                           engine::rhi::PipelineCache& cache,
                           const engine::rhi::TransferContext& transfer, std::string shader_dir,
                           std::uint32_t frames_in_flight,
                           const std::filesystem::path& project_root,
                           const std::filesystem::path& engine_root)
    : device_(device), allocator_(allocator), cache_(cache), transfer_(transfer),
      shader_dir_(std::move(shader_dir)), passes_(frames_in_flight), project_root_(project_root),
      engine_root_(engine_root) {}

void DecalRuntime::add_to_graph(engine::rhi::RenderGraph& graph, std::uint32_t slot,
                                const entt::registry& registry,
                                engine::renderer::GBufferTargets& gbuffer, VkExtent2D extent,
                                const glm::mat4& view_proj, const glm::mat4& inv_view_proj,
                                const glm::vec3& camera) {
    QUAT_ZONE_C("decals", engine::core::ProfileCategory::system);
    drawn_ = 0;
    skipped_ = 0;
    // The texture cache's clock ticks every frame, whether or not a decal
    // draws, so idle textures age (and live decals' textures are kept below).
    if (textures_) {
        (void)textures_->poll();
        textures_->begin_frame();
    }
    // Hidden (own or inherited, E8.4b) decals project nothing.
    const auto view = registry.view<const sc::Transform, const sc::Decal>(entt::exclude<sc::Hidden>);
    if (view.begin() == view.end() || failed_ || slot >= passes_.size()) {
        gpu_cache_.end_frame(); // drops the records of decals that are gone
        return;
    }

    // The scene's decals, culled by distance and frustum and ordered for
    // drawing. Their GPU records are rebuilt only when their transform or
    // look changed (the matrix inverse per decal per frame was the cost).
    candidates_.clear();
    entities_.clear();
    for (const auto [e, t, d] : view.each()) {
        const auto key = static_cast<std::uint32_t>(entt::to_integral(e));
        const r::DecalGpu* gpu = gpu_cache_.get(key, t.world, decal_look(d));
        if (gpu == nullptr) continue; // a degenerate box covers nothing
        candidates_.push_back({*gpu, d.sort_order, key});
        entities_.push_back(e);
    }
    // A live decal owns its textures even while the frustum culls it: they
    // are never idle-evicted, so it does not pop in when it comes back.
    if (textures_) {
        for (const auto [e, d] : registry.view<const sc::Decal>().each()) {
            textures_->keep_alive(d.albedo, d.normal_map, d.orm);
        }
    }
    gpu_cache_.end_frame();
    const r::DecalView decal_view{view_proj, glm::vec2(static_cast<float>(extent.width),
                                                       static_cast<float>(extent.height))};
    // The cap keeps the nearest *visible* decals, so the frustum test has to
    // run here on the CPU, before the GPU cull sees the survivors.
    const std::vector<std::uint32_t> order =
        r::select_decals(candidates_, camera, r::decal_max_count, &decal_view);
    if (order.empty()) return;

    // First use: the texture cache and this slot's pass.
    if (!textures_) {
        textures_.emplace(allocator_, transfer_);
        textures_->set_roots(project_root_, engine_root_);
        if (evict_after_) textures_->set_evict_after_frames(*evict_after_);
        textures_->begin_frame();
#ifdef ENGINE_EDITOR
        textures_->set_hot_reload(true); // edited textures reload while the editor is open
#endif
    }
    std::optional<r::DecalPass>& pass = passes_[slot];
    if (!pass) {
        auto created = r::DecalPass::create(device_, allocator_, cache_, transfer_, shader_dir_);
        if (!created) {
            std::fprintf(stderr, "[warn] decals unavailable: %s\n", created.error().message.c_str());
            failed_ = true;
            return;
        }
        pass.emplace(std::move(*created));
    }

    // Texture slots for the selected decals only, in draw order. A decal
    // whose textures are not all ready is skipped: drawn without its albedo's
    // alpha it would cover its whole box with the flat tint. A failed load
    // is reported once by the texture cache.
    list_.clear();
    for (const std::uint32_t i : order) {
        const sc::Decal& d = registry.get<sc::Decal>(entities_[i]);
        const auto slots = textures_->slots(d.albedo, d.normal_map, d.orm);
        if (!slots) {
            ++skipped_;
            continue;
        }
        r::DecalGpu g = candidates_[i].gpu;
        g.textures.x = slots->x;
        g.textures.y = slots->y;
        g.textures.z = slots->z;
        list_.push_back(g);
    }
    if (textures_->overflowed() && !warned_overflow_) {
        std::fprintf(stderr,
                     "[warn] decals: more than %u textures in view; the decals past them are not "
                     "drawn\n",
                     r::decal_max_textures);
        warned_overflow_ = true;
    }
    if (list_.empty()) return;
    const r::DecalPassInputs in{.decals = list_,
                                .textures = textures_->views(),
                                .view_proj = view_proj,
                                .inv_view_proj = inv_view_proj,
                                .camera = camera,
                                .extent = extent};
    auto declared = pass->add_to_graph(graph, gbuffer, in);
    if (!declared) {
        std::fprintf(stderr, "[warn] decal pass: %s\n", declared.error().message.c_str());
        return;
    }
    drawn_ = static_cast<std::uint32_t>(list_.size());
}

engine::renderer::ClusteredDecals
DecalRuntime::add_cluster_cull(engine::rhi::RenderGraph& graph, std::uint32_t slot,
                               const engine::renderer::ClusteredLights& lights) {
    if (drawn_ == 0 || slot >= passes_.size() || !passes_[slot]) return {};
    auto clustered = passes_[slot]->add_cluster_cull(graph, lights);
    if (!clustered) {
        std::fprintf(stderr, "[warn] decal clusters: %s\n", clustered.error().message.c_str());
        return {};
    }
    return *clustered;
}

} // namespace quat::app
