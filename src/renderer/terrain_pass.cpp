#include "engine/renderer/terrain_pass.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "engine/terrain/edits.hpp"
#include "engine/terrain/generator.hpp"

namespace engine::renderer {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

// Mirrors PushConstants in terrain.slang (192 bytes).
struct TerrainDrawPush {
    glm::mat4  view_proj{1.0F};      // jittered, camera-relative
    glm::mat4  prev_view_proj{1.0F}; // last frame, unjittered, camera-relative
    glm::vec4  camera{0.0F};         // xyz camera world position, w snowline m
    glm::vec4  shade{0.0F};          // x rock slope (n.y), y radians per pixel
    glm::vec4  motion{0.0F};         // xy this frame's jitter (NDC)
    glm::uvec4 draw{0U};             // x view, y bucket
};
static_assert(sizeof(TerrainDrawPush) == 192, "must match terrain.slang PushConstants");

constexpr VkShaderStageFlags kStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
constexpr float k_rock_slope = 0.72F;

} // namespace

std::expected<TerrainPass, core::Error>
TerrainPass::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                    rhi::PipelineCache& cache, const rhi::TransferContext& transfer,
                    const std::string& cooked_shader_dir) {
    TerrainPass out;
    out.device_ = &device;
    out.allocator_ = &allocator;

    out.db_fns_ = rhi::DescriptorBufferFunctions::load(device.handle());
    if (!out.db_fns_.valid()) return fail("terrain pass: descriptor buffer functions unavailable");

    using rhi::DescriptorBinding;
    // terrain.slang's bindings: heightmap, clamp sampler, edit paint (G19),
    // attributes, material constants, the three layer arrays, wrap sampler.
    const std::array<DescriptorBinding, 9> bindings{{
        {0, 0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, kStages},
        {0, 1, VK_DESCRIPTOR_TYPE_SAMPLER, 1, kStages},
        {0, 2, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, kStages},
        {0, 3, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, kStages},
        {0, 4, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, kStages},
        {0, 5, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, kStages},
        {0, 6, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, kStages},
        {0, 7, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, kStages},
        {0, 8, VK_DESCRIPTOR_TYPE_SAMPLER, 1, kStages},
    }};
    auto layout = rhi::DescriptorSetLayout::create(device, out.db_fns_, bindings);
    if (!layout) return std::unexpected(layout.error());
    out.layout_ = std::move(*layout);

    auto sampler = rhi::create_sampler(device.handle(), rhi::SamplerAddress::clamp_to_edge);
    if (!sampler) return std::unexpected(sampler.error());
    out.sampler_ = std::move(*sampler);

    const std::uint32_t unpainted = terrain::paint_default_texel;
    auto paint = rhi::upload_device_image(allocator, transfer, &unpainted, sizeof(unpainted), {1, 1},
                                          VK_FORMAT_R8G8B8A8_UNORM);
    if (!paint) return std::unexpected(paint.error());
    out.default_paint_ = std::move(*paint);
    auto paint_view = rhi::create_image_view(device.handle(), out.default_paint_.handle(),
                                             VK_FORMAT_R8G8B8A8_UNORM);
    if (!paint_view) return std::unexpected(paint_view.error());
    out.default_paint_view_ = std::move(*paint_view);

    auto cdlod = TerrainCdlod::create(device, allocator, cache, transfer, cooked_shader_dir);
    if (!cdlod) return std::unexpected(cdlod.error());
    out.cdlod_ = std::move(*cdlod);
    out.lod_levels_ = terrain::cdlod_levels(out.lod_config_);

    if (auto p = out.create_pipelines(cache, cooked_shader_dir); !p) {
        return std::unexpected(p.error());
    }
    if (auto shadow = out.create_shadow_pipeline(cache, cooked_shader_dir); !shadow) {
        return std::unexpected(shadow.error());
    }

    if (auto material = out.create_material_resources(transfer); !material) {
        return std::unexpected(material.error());
    }
    // Curvature / flow attributes are optional: without them every tile reads
    // flat, dry ground.
    if (auto baker = TerrainAttributeBaker::create(device, allocator, cache, cooked_shader_dir);
        baker) {
        out.attributes_ = std::move(*baker);
    } else {
        std::fprintf(stderr, "[terrain] attribute bake unavailable (%s)\n",
                     baker.error().message.c_str());
    }
    // The far bucket's set 0: no tile, a 1x1 heightmap (its descriptor is
    // written once the pass sits where it stays, see prepare_frame).
    const float zero = 0.0F;
    auto far_image = rhi::upload_device_image(allocator, transfer, &zero, sizeof(zero), {1, 1},
                                              VK_FORMAT_R32_SFLOAT);
    if (!far_image) return std::unexpected(far_image.error());
    out.far_image_ = std::move(*far_image);
    auto far_view = rhi::create_image_view(device.handle(), out.far_image_.handle(),
                                           VK_FORMAT_R32_SFLOAT);
    if (!far_view) return std::unexpected(far_view.error());
    out.far_view_ = std::move(*far_view);

    // GPU synthesis is optional: without it tiles generate on the CPU.
    if (auto gpu = GpuTileSource::create(device, allocator, cache, cooked_shader_dir); gpu) {
        out.gpu_tiles_ = std::move(*gpu);
    } else {
        std::fprintf(stderr,
                     "[terrain] GPU synthesis unavailable (%s); tiles generate on the CPU\n",
                     gpu.error().message.c_str());
    }
    return out;
}

std::expected<void, core::Error> TerrainPass::set_tile(const glm::ivec2& coord,
                                                       const terrain::Heightmap& map,
                                                       const rhi::TransferContext& transfer) {
    if (device_ == nullptr) return fail("terrain pass: not created");
    if (!map.valid()) return fail("terrain pass: invalid heightmap");

    Tile tile;
    std::optional<rhi::GpuImage> synthesised;
    std::optional<rhi::GpuImage> fields;
    if (map.gpu_tile != 0 && gpu_tiles_) {
        fields = gpu_tiles_->take_fields(map.gpu_tile);
        synthesised = gpu_tiles_->take_image(map.gpu_tile);
    }
    if (fields) {
        tile.fields = std::move(*fields);
    } else if (map.fields.valid()) { // a vista tile generated on the CPU
        auto image = rhi::upload_device_image(
            *allocator_, transfer, map.fields.texels.data(),
            map.fields.texels.size() * sizeof(std::uint16_t), {map.resolution, map.resolution},
            VK_FORMAT_R16G16B16A16_UNORM);
        if (!image) return std::unexpected(image.error());
        tile.fields = std::move(*image);
    }
    if (synthesised) {
        tile.image = std::move(*synthesised); // the GPU already wrote these heights
    } else {
        auto image = rhi::upload_device_image(
            *allocator_, transfer, map.heights.data(), map.heights.size() * sizeof(float),
            {map.resolution, map.resolution}, VK_FORMAT_R32_SFLOAT);
        if (!image) return std::unexpected(image.error());
        tile.image = std::move(*image);
    }
    auto view = rhi::create_image_view(device_->handle(), tile.image.handle(),
                                       VK_FORMAT_R32_SFLOAT);
    if (!view) return std::unexpected(view.error());
    tile.view = std::move(*view);

    // Edit paint: the GPU's when it painted the synthesised tile, else the
    // CPU's, else the shared unpainted texel.
    std::optional<rhi::GpuImage> painted;
    if (synthesised && gpu_tiles_) painted = gpu_tiles_->take_paint_image(map.gpu_tile);
    if (!painted && map.paint.size() == map.heights.size()) {
        auto image = rhi::upload_device_image(
            *allocator_, transfer, map.paint.data(), map.paint.size() * sizeof(std::uint32_t),
            {map.resolution, map.resolution}, VK_FORMAT_R8G8B8A8_UNORM);
        if (!image) return std::unexpected(image.error());
        painted = std::move(*image);
    }
    if (painted) {
        tile.paint = std::move(*painted);
        auto pv = rhi::create_image_view(device_->handle(), tile.paint.handle(),
                                         VK_FORMAT_R8G8B8A8_UNORM);
        if (!pv) return std::unexpected(pv.error());
        tile.paint_view = std::move(*pv);
    }
    tile.resolution = map.resolution;
    tile.tile_size_m = map.tile_size_m;
    tile.min_height = map.min_height;
    tile.max_height = map.max_height;

    // Curvature / flow for the material, baked by the next frame's graph.
    if (attributes_.valid() && map.resolution <= TerrainAttributeBaker::max_resolution) {
        auto attr = attributes_.schedule(
            neighbourhood(coord, tile.view.handle(), map.resolution, map.tile_size_m),
            map.resolution, map.metres_per_texel(), terrain_flow_sweeps);
        if (attr) {
            tile.attributes = std::move(attr->image);
            tile.attributes_view = std::move(attr->view);
        } else {
            std::fprintf(stderr, "[terrain] attributes: %s\n", attr.error().message.c_str());
        }
    }

    auto db = make_tile_descriptor(tile);
    if (!db) return std::unexpected(db.error());
    tile.descriptor = std::move(*db);

    // The tile's height page on the CDLOD lattice (tile c spans [c Q, (c+1) Q)).
    if (map.tile_size_m != lod_config_.tile_size_m || map.resolution != lod_config_.tile_resolution) {
        lod_config_.tile_size_m = map.tile_size_m;
        lod_config_.tile_resolution = map.resolution;
        lod_levels_ = terrain::cdlod_levels(lod_config_);
    }
    tile.presence = far_drawn() ? 0.0F : 1.0F;
    if (auto it = tiles_.find(coord); it != tiles_.end()) {
        tile.presence = it->second.presence; // a replaced tile (an edit) does not fade again
        // The tile it replaces stays drawn until the new page is ready; when
        // one is already waiting, the unready middle one goes.
        if (it->second.page && !replaced_.contains(coord)) {
            replaced_.emplace(coord, std::move(it->second));
        } else {
            retire_tile(std::move(it->second)); // outlive in-flight frames
        }
        tiles_.erase(it);
    }
    // A tile still fading out at this coordinate comes back.
    for (auto it = fading_.begin(); it != fading_.end(); ++it) {
        if (it->first != coord) continue;
        tile.presence = it->second.presence;
        retire_tile(std::move(it->second));
        fading_.erase(it);
        break;
    }
    tile.page = cdlod_.acquire_page(tile.view.handle(), coord * lod_levels_.quads_per_tile,
                                    lod_levels_.tile_texel_step, map.resolution);
    if (!tile.page) {
        std::fprintf(stderr, "[terrain] no free height page for tile (%d,%d)\n", coord.x, coord.y);
    }
    tiles_.emplace(coord, std::move(tile));
    rebake_neighbours(coord);
    return {};
}

void TerrainPass::retire_tile(Tile&& tile) {
    attributes_.cancel(tile.attributes.handle()); // a pending bake must not write it
    if (tile.page) cdlod_.release_page(*tile.page);
    tile.page.reset();
    retired_.emplace_back(3, std::move(tile));
}

bool TerrainPass::far_drawn() const {
    return lod_config_.far_field &&
           std::ranges::any_of(far_, [](const std::optional<FarLevel>& f) { return f.has_value(); });
}

bool TerrainPass::fading() const {
    if (!fading_.empty()) return true;
    for (const auto& [coord, tile] : tiles_) {
        if (tile.presence < 1.0F) return true;
    }
    return false;
}

void TerrainPass::tick(float dt_s) {
    // Destroy retired tiles once every frame that could have referenced them
    // has left the GPU.
    std::erase_if(retired_, [](auto& r) { return --r.first <= 0; });
    std::erase_if(retired_far_, [](auto& r) { return --r.first <= 0; });
    if (cdlod_.valid()) cdlod_.begin_frame();
    // Replaced tiles and far levels go once their replacement is drawable.
    for (auto it = replaced_.begin(); it != replaced_.end();) {
        const auto now = tiles_.find(it->first);
        if (now == tiles_.end() || !now->second.page || cdlod_.page_ready(*now->second.page)) {
            retire_tile(std::move(it->second));
            it = replaced_.erase(it);
        } else {
            ++it;
        }
    }
    for (std::size_t i = 0; i < far_previous_.size(); ++i) {
        if (far_previous_[i] && (i >= far_.size() || !far_[i] || cdlod_.page_ready(far_[i]->page))) {
            retire_far(std::move(*far_previous_[i]));
            far_previous_[i].reset();
        }
    }
    // Stream fades: new tiles fade in, removed ones out (then retire).
    const float step = std::max(dt_s, 0.0F) / terrain_fade_seconds;
    const bool blend = far_drawn();
    for (auto& [coord, tile] : tiles_) {
        tile.presence = blend ? std::min(tile.presence + step, 1.0F) : 1.0F;
    }
    for (auto it = fading_.begin(); it != fading_.end();) {
        it->second.presence -= step;
        if (!blend || it->second.presence <= 0.0F) {
            retire_tile(std::move(it->second));
            it = fading_.erase(it);
        } else {
            ++it;
        }
    }
    std::erase_if(retired_buffers_, [](auto& b) { return --b.first <= 0; });
    std::erase_if(retired_descriptors_, [](auto& d) { return --d.first <= 0; });
    attributes_.tick();
    // New texture arrays: new views and slices.
    if (textures_ && textures_->poll()) refresh_material(true);
    if (gpu_tiles_) gpu_tiles_->tick();
}

void TerrainPass::remove_tile(const glm::ivec2& coord) {
    if (auto it = tiles_.find(coord); it != tiles_.end()) {
        if (far_drawn() && it->second.page) {
            fading_.emplace_back(coord, std::move(it->second));
        } else {
            retire_tile(std::move(it->second));
        }
        tiles_.erase(it);
    }
}

void TerrainPass::set_lod(const terrain::CdlodConfig& config) {
    terrain::CdlodConfig c = config;
    // The lattice follows the tiles actually loaded.
    c.tile_size_m = lod_config_.tile_size_m;
    c.tile_resolution = lod_config_.tile_resolution;
    if (c.lod_distance_ratio == lod_config_.lod_distance_ratio &&
        c.morph_start == lod_config_.morph_start &&
        c.view_distance_m == lod_config_.view_distance_m && c.far_field == lod_config_.far_field) {
        return;
    }
    lod_config_ = c;
    lod_levels_ = terrain::cdlod_levels(lod_config_);
}

std::expected<void, core::Error>
TerrainPass::set_far_level(std::uint32_t index, const terrain::FarFieldStreamer::Level& level,
                           const rhi::TransferContext& transfer) {
    const terrain::Heightmap& map = level.map;
    if (device_ == nullptr) return fail("terrain pass: not created");
    if (!map.valid()) return fail("terrain pass: invalid far-field level");
    if (index >= 4) return fail("terrain pass: far-field level index out of range");
    FarLevel far;
    auto image = rhi::upload_device_image(*allocator_, transfer, map.heights.data(),
                                          map.heights.size() * sizeof(float),
                                          {map.resolution, map.resolution}, VK_FORMAT_R32_SFLOAT);
    if (!image) return std::unexpected(image.error());
    far.image = std::move(*image);
    auto view = rhi::create_image_view(device_->handle(), far.image.handle(), VK_FORMAT_R32_SFLOAT);
    if (!view) return std::unexpected(view.error());
    far.view = std::move(*view);
    const auto page = cdlod_.acquire_page(far.view.handle(), level.placement.origin,
                                          static_cast<float>(level.placement.step),
                                          map.resolution);
    if (!page) return fail("terrain pass: no free height page for a far-field level");
    far.page = *page;
    if (far_.size() <= index) far_.resize(index + 1);
    if (far_previous_.size() <= index) far_previous_.resize(index + 1);
    if (far_[index]) {
        // Drawn until the new level is ready (an unready middle one goes).
        if (!far_previous_[index]) {
            far_previous_[index] = std::move(far_[index]);
        } else {
            retire_far(std::move(*far_[index]));
        }
    }
    far_[index] = std::move(far);
    return {};
}

void TerrainPass::retire_far(FarLevel&& level) {
    cdlod_.release_page(level.page);
    retired_far_.emplace_back(3, std::move(level));
}

void TerrainPass::clear_far_levels() {
    for (auto* levels : {&far_, &far_previous_}) {
        for (std::optional<FarLevel>& f : *levels) {
            if (f) retire_far(std::move(*f));
        }
        levels->clear();
    }
}

std::vector<TerrainHeightTile> TerrainPass::height_tiles(const glm::vec2& centre, float radius,
                                                        const glm::vec3& anchor,
                                                        std::size_t max_tiles) const {
    std::vector<std::pair<float, TerrainHeightTile>> found;
    for (const auto& [coord, tile] : tiles_) {
        const float tsize = tile.tile_size_m;
        // Tile (0,0) is centred on the anchor (as add_to_graph places it).
        const glm::vec2 origin(anchor.x + (static_cast<float>(coord.x) - 0.5F) * tsize,
                               anchor.z + (static_cast<float>(coord.y) - 0.5F) * tsize);
        const glm::vec2 nearest = glm::clamp(centre, origin, origin + tsize);
        const float dist = glm::length(nearest - centre);
        if (dist > radius) continue;
        TerrainHeightTile t;
        t.view = tile.view.handle();
        t.paint = tile_paint_view(tile);
        t.attributes = tile.attributes_view.handle() != VK_NULL_HANDLE
                           ? tile.attributes_view.handle()
                           : default_attributes_view_.handle();
        t.origin_xz = origin;
        t.size_m = tsize;
        t.base_y = anchor.y;
        t.min_height = tile.min_height;
        t.max_height = tile.max_height;
        t.resolution = tile.resolution;
        found.emplace_back(dist, t);
    }
    std::ranges::sort(found, {}, &std::pair<float, TerrainHeightTile>::first);
    std::vector<TerrainHeightTile> out;
    for (const auto& [dist, t] : found) {
        if (out.size() >= max_tiles) break;
        out.push_back(t);
    }
    return out;
}

bool TerrainPass::prepare_frame(const glm::mat4& view_proj, const glm::vec3& camera_pos,
                                const glm::vec3& anchor, const glm::mat4* shadow_cull) {
    buckets_.clear();
    if (!far_descriptor_ready_) {
        // Descriptor buffers keep pointers to this pass's functions and
        // layout, so they are made once the pass is in its final place.
        // The far field shades with the layered material too (set 0 like a
        // tile's: the shared material and texture arrays, default paint and
        // attributes).
        auto db = make_far_descriptor();
        if (!db) return false;
        far_descriptor_ = std::move(*db);
        far_descriptor_ready_ = true;
    }
    cdlod_.pick_builds(); // pages acquired since tick() build this frame too
    std::vector<TerrainCdlod::NearTile> near;
    for (const auto& [coord, tile] : tiles_) {
        if (!tile.page) continue;
        const Tile* drawn = &tile; // the replaced tile until this one's page is ready
        if (const auto old = replaced_.find(coord);
            !cdlod_.page_ready(*tile.page) && old != replaced_.end()) {
            drawn = &old->second;
        }
        near.push_back({coord, *drawn->page, tile.presence});
        buckets_.emplace_back(*drawn->page, &drawn->descriptor);
    }
    for (const auto& [coord, tile] : fading_) {
        if (!tile.page) continue;
        near.push_back({coord, *tile.page, tile.presence});
        buckets_.emplace_back(*tile.page, &tile.descriptor);
    }
    std::vector<std::uint32_t> far_slots;
    if (lod_config_.far_field) {
        for (std::size_t i = 0; i < far_.size(); ++i) {
            if (!far_[i]) continue;
            const bool fallback = !cdlod_.page_ready(far_[i]->page) &&
                                  i < far_previous_.size() && far_previous_[i];
            far_slots.push_back(fallback ? far_previous_[i]->page : far_[i]->page);
        }
    }
    TerrainCdlod::FrameDesc desc;
    desc.levels = lod_levels_;
    desc.near_band = static_cast<float>(lod_levels_.quads_per_tile) * 0.25F;
    desc.far_band_fraction = 0.125F;
    desc.camera = camera_pos;
    desc.anchor = anchor;
    desc.tiles = near;
    desc.far_slots = far_slots;
    desc.view_proj = view_proj;
    if (shadow_cull != nullptr) desc.shadow_cull_view_proj = *shadow_cull;
    if (!cdlod_.prepare(desc)) return false;
    buckets_.emplace_back(cdlod_far_bucket, &far_descriptor_);
    return true;
}

void TerrainPass::add_to_graph(rhi::RenderGraph& graph, const renderer::GBufferTargets& gbuffer,
                               VkExtent2D extent, const glm::mat4& view_proj,
                               const glm::vec3& camera_pos, const glm::vec3& anchor,
                               float snowline_m, float fov_y, const glm::mat4* shadow_cull) {
    shadow_selected_ = false;
    if (device_ == nullptr) return; // creation failed (logged)
    // GPU tile synthesis records its compute work into this frame (it is
    // independent of the draws below and of the GBuffer).
    if (gpu_tiles_) gpu_tiles_->add_to_graph(graph);
    // Attribute bakes of newly adopted tiles, recorded before the draws that
    // sample them (the bake leaves its images shader-readable).
    if (attributes_.pending()) {
        graph.add_pass("terrain_attributes", rhi::PassType::compute)
            .execute([this](rhi::PassContext& ctx) { attributes_.record(ctx.cmd()); });
    }
    if (tiles_.empty() && !far_drawn()) return;
    if (!prepare_frame(view_proj, camera_pos, anchor, shadow_cull)) return;
    cdlod_.add_select(graph);
    shadow_selected_ = shadow_cull != nullptr;

    const GBufferTargets t = gbuffer;
    const TerrainCdlod::Outputs out = cdlod_.outputs();
    TerrainDrawPush base{};
    base.view_proj = TerrainCdlod::relative(view_proj, camera_pos);
    base.prev_view_proj = TerrainCdlod::relative(t.motion.prev_view_proj, camera_pos);
    base.camera = glm::vec4(camera_pos, snowline_m);
    const float pixel_angle =
        2.0F * std::tan(0.5F * fov_y) / static_cast<float>(std::max(extent.height, 1U));
    base.shade = glm::vec4(k_rock_slope, pixel_angle, 0.0F, 0.0F);
    base.motion = glm::vec4(t.motion.jitter_ndc, 0.0F, 0.0F);
    graph.add_pass("terrain", rhi::PassType::graphics)
        .reads(out.draws, rhi::ResourceUsage::buffer_read_indirect)
        .reads(out.patches, rhi::ResourceUsage::buffer_read_vertex)
        .reads(out.offsets, rhi::ResourceUsage::buffer_read_vertex)
        .writes(t.albedo, rhi::ResourceUsage::color_attachment)
        .writes(t.normal, rhi::ResourceUsage::color_attachment)
        .writes(t.material, rhi::ResourceUsage::color_attachment)
        .writes(t.clearcoat, rhi::ResourceUsage::color_attachment)
        .writes(t.emissive, rhi::ResourceUsage::color_attachment)
        .writes(t.velocity, rhi::ResourceUsage::color_attachment)
        .writes(t.depth, rhi::ResourceUsage::depth_attachment)
        .execute([this, t, extent, base](rhi::PassContext& ctx) {
            const VkCommandBuffer cmd = ctx.cmd();
            const auto color_attachment = [](VkImageView view) {
                VkRenderingAttachmentInfo ai{};
                ai.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
                ai.imageView = view;
                ai.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                ai.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; // over the mesh pass
                ai.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
                return ai;
            };
            const std::array<VkRenderingAttachmentInfo, gbuffer_color_formats.size()> colors{
                color_attachment(ctx.resolve(t.albedo).view),
                color_attachment(ctx.resolve(t.normal).view),
                color_attachment(ctx.resolve(t.material).view),
                color_attachment(ctx.resolve(t.clearcoat).view),
                color_attachment(ctx.resolve(t.emissive).view),
                color_attachment(ctx.resolve(t.velocity).view)};

            VkRenderingAttachmentInfo depth{};
            depth.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
            depth.imageView = ctx.resolve(t.depth).view;
            depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
            depth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
            depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;

            VkRenderingInfo rendering{};
            rendering.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
            rendering.renderArea = {{0, 0}, extent};
            rendering.layerCount = 1;
            rendering.colorAttachmentCount = static_cast<std::uint32_t>(colors.size());
            rendering.pColorAttachments = colors.data();
            rendering.pDepthAttachment = &depth;
            vkCmdBeginRendering(cmd, &rendering);

            VkViewport viewport{};
            viewport.width = static_cast<float>(extent.width);
            viewport.height = static_cast<float>(extent.height);
            viewport.maxDepth = 1.0F;
            vkCmdSetViewport(cmd, 0, 1, &viewport);
            const VkRect2D scissor{{0, 0}, extent};
            vkCmdSetScissor(cmd, 0, 1, &scissor);

            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_.handle());
            for (const auto& [bucket, set] : buckets_) {
                cdlod_.bind(cmd, pipeline_.layout(), *set);
                TerrainDrawPush push = base;
                push.draw = glm::uvec4(cdlod_view_camera, bucket, 0U, 0U);
                vkCmdPushConstants(cmd, pipeline_.layout(), kStages, 0, sizeof(push), &push);
                cdlod_.draw(cmd, cdlod_view_camera, bucket);
            }
            vkCmdEndRendering(cmd);
        });
}

} // namespace engine::renderer
