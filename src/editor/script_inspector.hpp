#pragma once

// Editor UI for gameplay scripts (G7). Private editor header: the Script
// component's inspector (inspector.cpp delegates here, keeping that file
// within the size rule) and the Stats panel's "Scripts" section.

#include <entt/entity/fwd.hpp>

namespace engine::scene {
struct Script;
}
namespace engine::script {
class ScriptRuntime;
}

namespace engine::editor {

// The Script component's fields as property-grid rows (the inspector draws the
// section header and opens the grid): the file (typed or picked from
// assets/scripts/), enabled, the runtime status of the file, and the script's
// declared properties with their overrides. `scripts` may be null (no
// runtime: only path / enabled / overrides).
void draw_script_fields(scene::Script& script, script::ScriptRuntime* scripts);
// The Stats panel's "Scripts" section: one row per script file the runtime
// knows: state, instances, reloads and the last error (failed scripts open by
// default, like shaders).
void draw_script_status(const script::ScriptRuntime* scripts);

} // namespace engine::editor
