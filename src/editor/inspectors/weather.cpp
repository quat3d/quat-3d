// Inspector entry: Weather (ROADMAP S9: one file per component).
// Registered by the generated inspectors.cpp; see inspectors/inspect.hpp.
// The weather is scene-level state edited in its tuning panel, not an
// Inspector section: this only declares its icon (the Add Component list
// shows it).

#include "inspect.hpp"

namespace engine::editor {

void register_weather_inspector(InspectorRegistry& registry) {
    registry.add({.name = "weather", .order = 2900, .icon = icon::cloud});
}

} // namespace engine::editor
