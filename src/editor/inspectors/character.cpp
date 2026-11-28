// Inspector entry: Character controller (ROADMAP S9: one file per component).
// Registered by the generated inspectors.cpp; see inspectors/inspect.hpp.
// The Inspector draws no section for it: this only declares its icon (the
// Add Component list shows it).

#include "inspect.hpp"

namespace engine::editor {

void register_character_inspector(InspectorRegistry& registry) {
    registry.add({.name = "character", .order = 2700, .codec = "character", .icon = icon::person_standing});
}

} // namespace engine::editor
