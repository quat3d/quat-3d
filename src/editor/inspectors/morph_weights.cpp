// Inspector section: Morph Weights (#302; ROADMAP S9: one file per component).
// Registered by the generated inspectors.cpp; see inspectors/inspect.hpp.

#include <string>

#include "inspect.hpp"

namespace engine::editor {

template <>
struct ComponentInspector<scene::MorphWeights> {
    static constexpr const char* title = "Morph Weights";
    static constexpr const char* codec = "morph_weights";
    static constexpr const char* icon = icon::sliders_horizontal;
    static constexpr bool property_grid = true;
    static void draw(entt::registry& /*registry*/, entt::entity /*entity*/,
                     scene::MorphWeights& morph) {
        if (morph.weights.empty()) {
            ui::prop_value("Targets", "none");
            return;
        }
        for (std::size_t t = 0; t < morph.weights.size(); ++t) {
            const std::string label = "Target " + std::to_string(t);
            (void)ui::prop_float(label.c_str(), morph.weights[t],
                                 {.speed = 0.01F, .min = -1.0F, .max = 1.0F, .format = "%.3f"},
                                 {.reset = 0.0F, .tooltip = "0 = the base shape, 1 = the full target"});
        }
        hint("A clip with weights channels on the model's Animator overwrites these each frame.");
    }
};

void register_morph_weights_inspector(InspectorRegistry& registry) {
    registry.add({.name = "morph_weights",
                  .order = 1050,
                  .after = {"mesh_renderer"},
                  .icon = icon::sliders_horizontal,
                  .draw = [](panels::InspectorState& state, entt::registry& r, entt::entity e) {
            inspect<scene::MorphWeights>(state, r, e, true);
        }});
}

} // namespace engine::editor
