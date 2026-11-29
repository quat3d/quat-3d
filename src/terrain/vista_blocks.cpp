// Vista erosion blocks on the CPU (ROADMAP R27.1): the refined base over a
// block centred on a tile corner, grid erosion over it, and the cache that
// shares each block between the tiles around it.

#include "vista_blocks.hpp"

#include <algorithm>
#include <cstddef>
#include <future>
#include <mutex>
#include <utility>
#include <vector>

#include "noise.hpp"
#include "parallel_rows.hpp"
#include "vista_eval.hpp"

namespace engine::terrain::detail {

namespace {

struct Entry {
    TerrainParams                                           params{};
    std::shared_ptr<const WorldMap>                         world;
    glm::ivec2                                              centre{0, 0};
    std::shared_future<std::shared_ptr<const ErosionBlock>> block;
    std::size_t                                             bytes = 0;
};

// Enough for a 3x3 window of 513² tiles ((3 + 1)² blocks of 705², 4 MB
// each) or about nine 1025² blocks.
constexpr std::size_t k_cache_bytes = 160ULL << 20U;

std::mutex& cache_mutex() {
    static std::mutex m;
    return m;
}
std::vector<Entry>& cache() {
    static std::vector<Entry> entries; // most recently used last
    return entries;
}

[[nodiscard]] bool same_block(const Entry& e, const TerrainParams& params,
                              const std::shared_ptr<const WorldMap>& world, glm::ivec2 centre) {
    return e.world == world && e.centre == centre && same_shape(e.params, params) &&
           e.params.resolution == params.resolution && e.params.tile_size_m == params.tile_size_m;
}

void trim() {
    std::vector<Entry>& c = cache();
    std::size_t total = 0;
    for (const Entry& e : c) total += e.bytes;
    while (total > k_cache_bytes && c.size() > 4) { // keep at least one tile's blocks
        total -= c.front().bytes;
        c.erase(c.begin());
    }
}

[[nodiscard]] std::shared_ptr<const ErosionBlock>
build(const TerrainParams& params, const WorldMap& world, glm::ivec2 centre,
      const std::atomic<bool>* cancel) {
    const VistaBlockLayout layout = vista_block_layout(params.resolution);
    auto block = std::make_shared<ErosionBlock>();
    block->layout = layout;
    block->centre = centre;
    block->eroded = vista_block_base(params, world, centre, layout);
    if (cancel != nullptr && cancel->load(std::memory_order_relaxed)) return nullptr;
    const float cell = params.tile_size_m / static_cast<float>(layout.tile_resolution - 1);
    if (params.grid.iterations > 0 &&
        !erode_grid(block->eroded, layout.block_resolution, cell, params.grid, cancel,
                    &block->water)) {
        return nullptr;
    }
    if (block->water.size() != block->eroded.size()) block->water.assign(block->eroded.size(), 0.0F);
    return block;
}

} // namespace

std::vector<float> vista_block_base(const TerrainParams& params, const WorldMap& world,
                                    glm::ivec2 centre, const VistaBlockLayout& layout) {
    const GradientNoise noise(noise_permutation(params.seed));
    const VistaShape shape = vista_shape(params, world);
    const std::uint32_t n = layout.block_resolution;
    std::vector<float> base(static_cast<std::size_t>(n) * n);
    parallel_rows(n, [&](std::uint32_t z) {
        for (std::uint32_t x = 0; x < n; ++x) {
            const glm::ivec2 g = centre + glm::ivec2(static_cast<std::int32_t>(x) - layout.half,
                                                     static_cast<std::int32_t>(z) - layout.half);
            base[static_cast<std::size_t>(z) * n + x] = vista_height(noise, shape, world, g).height;
        }
    });
    return base;
}

std::shared_ptr<const ErosionBlock> vista_block(const TerrainParams& params,
                                                const std::shared_ptr<const WorldMap>& world,
                                                glm::ivec2 centre, const std::atomic<bool>* cancel) {
    for (;;) {
        std::shared_future<std::shared_ptr<const ErosionBlock>> pending;
        std::promise<std::shared_ptr<const ErosionBlock>> mine;
        bool builds = false;
        {
            const std::lock_guard lock(cache_mutex());
            std::vector<Entry>& c = cache();
            const auto it = std::find_if(c.begin(), c.end(), [&](const Entry& e) {
                return same_block(e, params, world, centre);
            });
            if (it != c.end()) {
                std::rotate(it, it + 1, c.end());
                pending = c.back().block;
            } else {
                pending = mine.get_future().share();
                const VistaBlockLayout l = vista_block_layout(params.resolution);
                const std::size_t texels = static_cast<std::size_t>(l.block_resolution) * l.block_resolution;
                c.push_back(Entry{params, world, centre, pending, texels * 2 * sizeof(float)});
                trim();
                builds = true;
            }
        }
        if (builds) {
            std::shared_ptr<const ErosionBlock> result = build(params, *world, centre, cancel);
            if (!result) {
                const std::lock_guard lock(cache_mutex());
                std::erase_if(cache(), [&](const Entry& e) {
                    return same_block(e, params, world, centre);
                });
            }
            mine.set_value(result);
            return result;
        }
        std::shared_ptr<const ErosionBlock> result = pending.get();
        if (result) return result;
        if (cancel != nullptr && cancel->load(std::memory_order_relaxed)) return nullptr;
    }
}

void clear_vista_block_cache() {
    const std::lock_guard lock(cache_mutex());
    cache().clear();
}

} // namespace engine::terrain::detail
