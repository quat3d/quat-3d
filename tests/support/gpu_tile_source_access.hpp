#pragma once

// GpuTileSource's test hook (its friend), shared by the tile-source tests.
// Defined in tests/ only, so production builds carry no fault-injection
// switch.

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "engine/renderer/terrain_gpu_tiles.hpp"

namespace engine::renderer {

// Issue #78: fails every pending tile exactly as a failed synthesis job does
// (the GPU job stops, the tile is regenerated on a CPU worker), through the
// source's own fallback, without a fault-injection switch in the engine.
struct GpuTileSourceTestAccess {
    // Collects finished jobs and delivers them; the first `tamper` edited
    // ones with one edited texel changed by 1 mm, as a driver that does not
    // reproduce the CPU reference would. Returns how many were delivered.
    static int deliver(GpuTileSource& src, int& tamper) {
        int delivered = 0;
        for (TerrainSynthPass::Result& r : src.synth_.collect()) {
            terrain::Heightmap& m = r.heights;
            for (std::size_t i = 0; tamper > 0 && i < m.heights.size() && !m.base_heights.empty();
                 ++i) {
                if (m.heights[i] != m.base_heights[i]) {
                    m.heights[i] += 0.001F;
                    --tamper;
                    break;
                }
            }
            src.deliver(std::move(r));
            ++delivered;
        }
        return delivered;
    }
    // The guard's logic on a device that starts with GPU edits off (MoltenVK).
    static void enable_gpu_edits(GpuTileSource& src) { src.gpu_edits_enabled_ = true; }
    // tick(), with the vista exactness probe's GPU tile (#425) changed by
    // 1 mm in one texel before the source sees it, as a driver that does
    // not reproduce the CPU reference would.
    static void tick_with_inexact_vista_probe(GpuTileSource& src) {
        for (TerrainVistaSynth::Result& r : src.vista_.collect()) {
            if (r.id == src.vista_probe_id_ && !r.heights.heights.empty()) {
                r.heights.heights[r.heights.heights.size() / 2] += 0.001F;
            }
            src.deliver(std::move(r));
        }
        src.tick();
    }
    [[nodiscard]] static bool vista_verified(const GpuTileSource& src) {
        return src.vista_check_ == GpuTileSource::VistaCheck::exact;
    }
    [[nodiscard]] static bool vista_probing(const GpuTileSource& src) {
        return src.vista_check_ == GpuTileSource::VistaCheck::probing;
    }
    static void fail_pending(GpuTileSource& src) {
        std::vector<std::uint64_t> ids;
        for (const auto& [id, pending] : src.pending_) ids.push_back(id);
        for (const std::uint64_t id : ids) {
            src.synth_.cancel(id);
            src.fall_back_to_cpu(id);
        }
    }
};

} // namespace engine::renderer
