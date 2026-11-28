// Inspector entry: Network replication (ROADMAP S9: one file per component).
// Registered by the generated inspectors.cpp; see inspectors/inspect.hpp.
// The Inspector draws no section for it: this only declares its icon (the
// Add Component list shows it).

#include "inspect.hpp"

namespace engine::editor {

void register_net_replicated_inspector(InspectorRegistry& registry) {
    registry.add({.name = "net_replicated", .order = 2800, .codec = "net_replicated", .icon = icon::network});
}

} // namespace engine::editor
