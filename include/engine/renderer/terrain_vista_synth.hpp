#pragma once

// TerrainVistaSynth — vista terrain synthesis on the GPU (ROADMAP R27.1;
// docs/terrain-synthesis.md).
//
// Three kinds of work; blocks and compositions are render-graph compute
// passes sliced across frames by a per-frame texel budget
// (set_cell_budget), so streaming never stalls a frame:
//
//   world    the world a tile needs, from terrain::world_map_for on a
//            worker thread — the one CPU stream-power solve every tile of
//            that world shares, GPU or CPU, so the world is identical on
//            every device (docs/terrain-synthesis.md, "Determinism") — then
//            uploaded once.
//   block    an erosion block centred on a tile corner: its refined base
//            (terrain_vista_block.slang), terrain_synth.slang's grid
//            erosion and talus relaxation over it, then the eroded heights
//            and water kept in a GPU-resident block cache shared by the 4
//            tiles around its centre.
//   compose  a tile from its 4 blocks (terrain_vista_compose.slang): the
//            heights -> an R32F image (SHADER_READ_ONLY_OPTIMAL), the field
//            maps -> an RGBA16 UNORM image, both read back into a CPU
//            Heightmap (with TerrainFields) a frame or two later.
//
// The CPU generator (terrain::generate with Synthesis::vista) is the
// reference: the GPU's pre-erosion field is the CPU's bit for bit (det_float,
// #392), eroded tiles agree within the tolerance the GpuTerrainVista tests
// state (from the same world), and GPU tiles share bit-identical edges.
// Requests are served in order; a block or world still needed by a queued
// tile is never evicted.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "engine/core/error.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/terrain/generator.hpp"
#include "engine/terrain/heightmap.hpp"

namespace engine::rhi {
class Device;
class PipelineCache;
}

namespace engine::renderer {

class TerrainVistaSynth {
public:
    // Default budget per frame, in texel-steps (an erosion step or a
    // stream-power step over one texel counts one).
    static constexpr std::uint64_t default_cell_budget = 16ULL * 1025 * 1025;

    [[nodiscard]] static std::expected<TerrainVistaSynth, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir);

    TerrainVistaSynth();
    ~TerrainVistaSynth();
    TerrainVistaSynth(TerrainVistaSynth&&) noexcept;
    TerrainVistaSynth& operator=(TerrainVistaSynth&&) noexcept;
    TerrainVistaSynth(const TerrainVistaSynth&) = delete;
    TerrainVistaSynth& operator=(const TerrainVistaSynth&) = delete;

    [[nodiscard]] bool valid() const { return state_ != nullptr; }

    // True for Synthesis::vista params within the erosion limits whose
    // block fits the device's storage-buffer range.
    [[nodiscard]] bool supports(const terrain::TerrainParams& params) const;

    // Queues the tile params.world_tile. Returns the request id (> 0), or 0
    // when !supports(params).
    [[nodiscard]] std::uint64_t enqueue(const terrain::TerrainParams& params);

    // Drops a request (its blocks stay cached for the neighbours).
    void cancel(std::uint64_t id);

    // Frees retired GPU resources once the frames that used them are done
    // and moves finished CPU steps (world initial state / finishing) along.
    // Call once per frame.
    void tick();

    void set_cell_budget(std::uint64_t cells_per_frame); // 0: everything at once (tests)

    // Records this frame's work. Call at most once per frame.
    [[nodiscard]] std::expected<void, core::Error> add_to_graph(rhi::RenderGraph& graph);

    struct Result {
        std::uint64_t      id = 0;
        glm::ivec2         tile{0, 0};
        rhi::GpuImage      image;   // R32F metres, SHADER_READ_ONLY_OPTIMAL; null on failure
        rhi::GpuImage      fields;  // RGBA16 UNORM (terrain_fields.hpp), SHADER_READ_ONLY_OPTIMAL
        terrain::Heightmap heights; // read back, with fields; !valid() on failure
    };
    [[nodiscard]] std::vector<Result> collect();

    [[nodiscard]] bool idle() const;

    // Blocks in the GPU cache (tests).
    [[nodiscard]] std::size_t cached_blocks() const;

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace engine::renderer
