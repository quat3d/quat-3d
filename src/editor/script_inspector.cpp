#include "script_inspector.hpp"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include <entt/entity/registry.hpp>
#include <imgui.h>

#include "engine/scene/components.hpp"
#include "engine/scene/script_component.hpp"
#include "engine/script/script_runtime.hpp"
#include "engine/script/script_source.hpp"
#include "ui/fonts.hpp"
#include "ui/icons.hpp"
#include "ui/theme.hpp"
#include "ui/widgets.hpp"

namespace engine::editor {

namespace {

[[nodiscard]] const script::ScriptStatus* find_status(const script::ScriptRuntime* scripts,
                                                      const std::string& path) {
    if (scripts == nullptr) return nullptr;
    for (const script::ScriptStatus& s : scripts->statuses()) {
        if (s.path == path) return &s;
    }
    return nullptr;
}

// The file row (typed, committed on Enter or focus loss when valid), a picker
// listing assets/scripts/, and the path's error under them.
void draw_path(scene::Script& sc, script::ScriptRuntime* scripts) {
    std::string entered = sc.path;
    if (ui::prop_text("File", entered,
                      {.reset = std::string{},
                       .tooltip = "The Lua file under assets/scripts/ this entity runs"},
                      /*commit_on_enter=*/true) &&
        scene::validate_script_path(entered)) {
        sc.path = entered;
    }
    if (!sc.path.empty()) {
        if (auto ok = scene::validate_script_path(sc.path); !ok) {
            ui::prop_note(ok.error().message.c_str(), ui::tokens().error);
        }
    }
    if (scripts == nullptr) return;
    ui::prop_begin("Pick", "Choose one of the files under assets/scripts/", false, false);
    ImGui::SetNextItemWidth(-1.0F);
    if (ImGui::BeginCombo("##pick", "Choose a script...")) {
        for (const std::string& path : script::list_scripts(scripts->scripts_root())) {
            if (ImGui::Selectable(path.c_str(), path == sc.path)) sc.path = path;
        }
        ImGui::EndCombo();
    }
    (void)ui::prop_end(false, false);
}

void draw_status(const script::ScriptRuntime* scripts, const std::string& path) {
    const script::ScriptStatus* s = find_status(scripts, path);
    if (s == nullptr) return;
    if (s->state == script::ScriptStatus::State::error) {
        ui::prop_note(s->message.c_str(), ui::tokens().error);
    } else if (scripts->running()) {
        char line[64];
        std::snprintf(line, sizeof(line), "Running (%u instance%s)", s->instances,
                      s->instances == 1 ? "" : "s");
        ui::prop_note(line, ui::tokens().success);
    }
}

// The value row for one property: `def` is the script's declared default (the
// reset arrow's target). True when the user edited the value.
bool edit_value(const std::string& name, scene::ScriptProperty& p, const scene::ScriptProperty& def) {
    const char* label = name.c_str();
    switch (p.type) {
    case scene::ScriptValueType::number: {
        const bool modified = p.number != def.number;
        ui::prop_begin(label, nullptr, true, modified);
        ImGui::SetNextItemWidth(-1.0F);
        const bool edited = ImGui::DragScalar("##v", ImGuiDataType_Double, &p.number, 0.05F);
        const bool reset = ui::prop_end(true, modified);
        if (reset) p.number = def.number;
        return edited || reset;
    }
    case scene::ScriptValueType::boolean:
        return ui::prop_bool(label, p.boolean, {.reset = def.boolean});
    case scene::ScriptValueType::string:
        return ui::prop_text(label, p.text, {.reset = def.text});
    case scene::ScriptValueType::vec3:
        return ui::prop_vec3(label, p.vec, {.speed = 0.05F, .format = "%.2f"}, {.reset = def.vec});
    }
    return false;
}

// Whether `a` and `b` hold the same value (types match).
[[nodiscard]] bool same_value(const scene::ScriptProperty& a, const scene::ScriptProperty& b) {
    if (a.type != b.type) return false;
    switch (a.type) {
    case scene::ScriptValueType::number: return a.number == b.number;
    case scene::ScriptValueType::boolean: return a.boolean == b.boolean;
    case scene::ScriptValueType::string: return a.text == b.text;
    case scene::ScriptValueType::vec3: return a.vec == b.vec;
    }
    return false;
}

void draw_properties(scene::Script& sc, script::ScriptRuntime* scripts) {
    std::vector<scene::ScriptProperty> declared;
    if (scripts != nullptr && !sc.path.empty()) {
        if (auto d = scripts->declared_properties(sc.path); d) {
            declared = std::move(*d);
        } else {
            ui::prop_note(("Properties unavailable: " + d.error().message).c_str());
        }
    }
    const bool any_overrides = !sc.properties.empty();
    if (!declared.empty() || any_overrides) ui::prop_separator("Properties");
    // Declared properties: the override when there is one, else the default.
    // A value edited back to the default drops its override.
    for (const scene::ScriptProperty& def : declared) {
        ImGui::PushID(def.name.c_str());
        auto it = std::ranges::find(sc.properties, def.name, &scene::ScriptProperty::name);
        const bool overridden = it != sc.properties.end() && it->type == def.type;
        scene::ScriptProperty value = overridden ? *it : def;
        if (edit_value(def.name, value, def)) {
            const bool is_default = same_value(value, def);
            if (it != sc.properties.end()) {
                if (is_default) {
                    sc.properties.erase(it);
                } else {
                    *it = value;
                }
            } else if (!is_default) {
                sc.properties.push_back(value);
            }
            ++sc.revision;
        }
        ImGui::PopID();
    }
    // Overrides the script no longer declares.
    for (auto it = sc.properties.begin(); it != sc.properties.end();) {
        const bool known = std::ranges::any_of(declared, [&](const auto& d) {
            return d.name == it->name && d.type == it->type;
        });
        if (known || declared.empty()) {
            ++it;
            continue;
        }
        ImGui::PushID(it->name.c_str());
        ui::prop_begin(it->name.c_str(), "The script no longer declares this property", false, false);
        const bool drop = ui::button(ui::label(icon::trash_2, "Remove").c_str(), ui::ButtonKind::ghost);
        (void)ui::prop_end(false, false);
        ImGui::PopID();
        if (drop) {
            it = sc.properties.erase(it);
            ++sc.revision;
        } else {
            ++it;
        }
    }
    // Without a description (no runtime, or a broken script) the overrides
    // stay editable as they are.
    if (declared.empty()) {
        for (scene::ScriptProperty& p : sc.properties) {
            ImGui::PushID(p.name.c_str());
            if (edit_value(p.name, p, p)) ++sc.revision;
            ImGui::PopID();
        }
    }
}

} // namespace

void draw_script_fields(scene::Script& sc, script::ScriptRuntime* scripts) {
    ImGui::PushID("script");
    draw_path(sc, scripts);
    (void)ui::prop_bool("Enabled", sc.enabled, {.reset = true,
                                                .tooltip = "Off: the script does not run"});
    draw_status(scripts, sc.path);
    draw_properties(sc, scripts);
    ImGui::PopID();
}

namespace {

[[nodiscard]] ui::Rgba status_color(script::ScriptStatus::State s) {
    return s == script::ScriptStatus::State::error ? ui::tokens().error : ui::tokens().success;
}

} // namespace

void draw_script_status(const script::ScriptRuntime* scripts) {
    if (scripts == nullptr) return;
    const std::vector<script::ScriptStatus>& all = scripts->statuses();
    std::size_t errors = 0;
    for (const script::ScriptStatus& s : all) errors += s.state == script::ScriptStatus::State::error;
    char header[96];
    std::snprintf(header, sizeof(header), "Scripts  %zu  (%zu error%s%s)###scripts", all.size(),
                  errors, errors == 1 ? "" : "s", scripts->running() ? ", running" : "");
    if (errors > 0) ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    if (!ui::section_header(header, false)) return;
    ui::FontScope mono(ui::FontRole::mono);
    for (const script::ScriptStatus& s : all) {
        ImGui::PushID(s.path.c_str());
        const bool failed = s.state == script::ScriptStatus::State::error;
        ui::text_colored(status_color(s.state), failed ? "error " : "ok    ");
        ImGui::SameLine();
        ImGui::Text("%s  (%u running, %u stopped, x%u reloads)", s.path.c_str(), s.instances,
                    s.failed, s.reloads);
        if (!s.message.empty()) {
            if (failed) ImGui::SetNextItemOpen(true, ImGuiCond_Once);
            if (ImGui::TreeNode("error")) {
                ImGui::PushTextWrapPos(0.0F);
                ui::text_colored(ui::tokens().error, s.message);
                ImGui::PopTextWrapPos();
                if (ui::button(ui::label(icon::copy, "Copy").c_str())) {
                    ImGui::SetClipboardText(s.message.c_str());
                }
                ImGui::TreePop();
            }
        }
        ImGui::PopID();
    }
}

} // namespace engine::editor
