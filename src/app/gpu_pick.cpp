// render.pick over GPU-sourced draws — see gpu_pick.hpp.

#include "app/gpu_pick.hpp"

#include "engine/renderer/pick.hpp"

namespace quat::app {

namespace r = engine::renderer;

std::optional<BiomePickHit> resolve_gpu_pick(std::uint32_t id, std::size_t owners, const GpuPickTable& table) {
    if (id == 0 || id == r::pick_id_terrain || table.chunk_records == 0) return std::nullopt;
    const std::uint64_t index = std::uint64_t{id} - 1U;
    if (index < owners) return std::nullopt;
    const std::uint64_t record = index - owners;
    const std::uint64_t chunk = record / table.chunk_records;
    if (chunk >= table.chunks.size() || !table.chunks[chunk].used) return std::nullopt;
    const GpuPickChunk& c = table.chunks[chunk];
    BiomePickHit hit;
    hit.recipe = c.recipe;
    hit.name = c.recipe < table.recipe_names.size() ? table.recipe_names[c.recipe] : std::string();
    hit.block = c.block;
    hit.part = c.part;
    hit.placement = static_cast<std::uint32_t>(std::uint64_t{c.chunk} * table.chunk_records + record % table.chunk_records);
    return hit;
}

} // namespace quat::app
