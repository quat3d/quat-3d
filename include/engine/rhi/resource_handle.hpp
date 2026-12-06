#pragma once

// rhi::ResourceHandle on its own, for headers that carry a graph resource
// without declaring passes (render_graph.hpp is the graph itself).

#include <cstdint>

namespace engine::rhi {

// Opaque handle into a RenderGraph's resource table. Returned by import_image /
// create_transient_image and handed to PassBuilder::reads / writes.
struct ResourceHandle {
    std::uint32_t index = UINT32_MAX;
    [[nodiscard]] bool valid() const { return index != UINT32_MAX; }
};

} // namespace engine::rhi
