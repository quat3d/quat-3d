#include "asset_import_panel.hpp"

#include <array>

#include <imgui.h>

#include "engine/asset_db/asset_db_api.hpp"
#include "engine/asset_db/cook_jobs.hpp"
#include "engine/core/utf8_path.hpp"
#include "ui/fonts.hpp"
#include "ui/icons.hpp"
#include "ui/metrics.hpp"
#include "ui/toasts.hpp"
#include "ui/widgets.hpp"

namespace engine::editor {

namespace {

using asset_db::AssetType;
using nlohmann::json;

constexpr auto k_refresh = std::chrono::seconds(2);

[[nodiscard]] std::string leaf(const std::string& rel) { return core::path_to_utf8(core::path_from_utf8(rel).filename()); }

// Reads asset.info for `rel` into the state (settings, overrides, cook state).
void fetch(const AssetBrowserOps& ops, AssetImportState& s, const std::string& rel) {
    s.path = rel;
    s.error.clear();
    s.fetched = std::chrono::steady_clock::now();
    if (ops.db == nullptr) {
        s.error = "no asset database";
        return;
    }
    if (auto ok = asset_db::refresh(*ops.db); !ok) {
        s.error = ok.error().message;
        return;
    }
    auto info = asset_db::asset_info(*ops.db, json{{"path", rel}});
    if (!info) {
        s.error = info.error().message;
        return;
    }
    s.info = std::move(*info);
    s.stored = s.info.value("import", json::object());
    s.draft = std::monostate{};
    if (!s.info.value("managed", false)) return;
    const AssetType type{asset::asset_kind_from_extension(core::path_from_utf8(rel)), false};
    const json&     settings = s.info.contains("settings") ? s.info["settings"] : json::object();
    switch (type.kind) {
    case asset::AssetKind::texture:
        if (auto v = asset_db::parse_texture_import(s.stored)) s.draft = *v;
        break;
    case asset::AssetKind::model:
    case asset::AssetKind::animation:
        if (auto v = asset_db::parse_model_import(s.stored)) s.draft = *v;
        break;
    case asset::AssetKind::hdri:
        if (auto v = asset_db::parse_hdri_import(s.stored)) s.draft = *v;
        break;
    case asset::AssetKind::audio:
        if (auto v = asset_db::parse_audio_import(s.stored)) s.draft = *v;
        break;
    default: break;
    }
    (void)settings;
}

} // namespace

// The undoable step: the overrides before and after.
std::unique_ptr<core::Command> make_import_command(const AssetBrowserOps& ops, const std::string& rel, const json& before,
                                                   const json& after) {
    const auto db = ops.db;
    const auto set = [db, rel](const json& value) -> std::expected<void, core::Error> {
        if (auto ok = asset_db::refresh(*db); !ok) return std::unexpected(core::Error{ok.error().message});
        auto r = asset_db::asset_set_import(*db, json{{"path", rel}, {"import", value}});
        if (!r) return std::unexpected(core::Error{r.error().message});
        return {};
    };
    return std::make_unique<core::LambdaCommand>("Import settings " + leaf(rel), [set, after] { return set(after); },
                                                 [set, before] { return set(before); });
}

namespace {

template <typename T>
[[nodiscard]] json to_overrides(AssetType type, const T& v) {
    auto c = asset_db::canonical_import(type, asset_db::import_to_json(v));
    return c ? *c : json::object();
}

// One row set per kind. Each returns true when a widget changed the draft.
bool texture_rows(asset_db::TextureImport& t) {
    using asset_db::TextureImport;
    const TextureImport d;
    bool                c = false;
    static constexpr std::array<ui::EnumItem, 3> spaces = {{{0, "srgb", "Colour: sampled as sRGB"}, {1, "linear", "Data: ORM, masks, heights"}, {2, "normal", "Tangent-space normal map"}}};
    static constexpr std::array<ui::EnumItem, 2> layouts = {{{0, "xy", "X in RGB, Y in alpha (BC5)"}, {1, "rgb", "Plain RGB, readable by other viewers"}}};
    static constexpr std::array<ui::EnumItem, 2> codecs = {{{0, "etc1s", "Small, lossy"}, {1, "uastc", "Larger, higher quality"}}};
    c |= ui::prop_enum("Colour space", t.color_space, spaces, {.reset = d.color_space});
    c |= ui::prop_enum("Normal layout", t.normal_layout, layouts, {.reset = d.normal_layout});
    c |= ui::prop_bool("Mip maps", t.mips, {.reset = d.mips});
    c |= ui::prop_int("Max size", t.max_size, {.speed = 16.0F, .min = 4, .max = 16384}, {.reset = d.max_size, .tooltip = "Larger images are scaled down at cook"});
    c |= ui::prop_enum("Codec", t.codec, codecs, {.reset = d.codec});
    return c;
}

bool model_rows(asset_db::ModelImport& m) {
    using asset_db::ModelImport;
    const ModelImport d;
    bool              c = false;
    static constexpr std::array<ui::EnumItem, 2> axes = {{{0, "y", "Y up (glTF)"}, {1, "z", "Z up: turned upright at cook"}}};
    static constexpr std::array<ui::EnumItem, 3> colliders = {{{0, "none", nullptr}, {1, "convex", "A convex hull per mesh"}, {2, "mesh", "The triangle mesh (static only)"}}};
    c |= ui::prop_float("Scale", m.scale, {.speed = 0.01F, .min = 0.0001F, .max = 10000.0F, .format = "%.4g"}, {.reset = d.scale, .tooltip = "Uniform scale applied at cook"});
    c |= ui::prop_enum("Up axis", m.up_axis, axes, {.reset = d.up_axis});
    c |= ui::prop_float("Simplify", m.simplify, {.speed = 0.005F, .min = 0.01F, .max = 1.0F, .format = "%.2f"}, {.reset = d.simplify, .tooltip = "Triangle share kept (1 = all)"});
    c |= ui::prop_int("Levels of detail", m.lods, {.speed = 0.1F, .min = 1, .max = 4}, {.reset = d.lods, .tooltip = "Level 0 included"});
    if (m.lods > 1) {
        for (int i = 1; i < m.lods; ++i) {
            const std::string label = "LOD " + std::to_string(i) + " ratio";
            c |= ui::prop_float(label.c_str(), m.lod_ratio[static_cast<std::size_t>(i - 1)], {.speed = 0.005F, .min = 0.01F, .max = 1.0F, .format = "%.3f"},
                                {.reset = d.lod_ratio[static_cast<std::size_t>(i - 1)], .tooltip = "Triangle share of this level"});
        }
    }
    bool mask = m.blend_to_mask.has_value();
    if (ui::prop_bool("Blend to mask", mask, {.reset = false, .tooltip = "BLEND materials become alpha-tested MASK (foliage)"})) {
        m.blend_to_mask = mask ? std::optional<float>(0.5F) : std::nullopt;
        c = true;
    }
    if (m.blend_to_mask) c |= ui::prop_float("Alpha cutoff", *m.blend_to_mask, {.speed = 0.01F, .min = 0.0F, .max = 1.0F, .format = "%.2f"}, {.reset = 0.5F});
    c |= ui::prop_enum("Colliders", m.colliders, colliders, {.reset = d.colliders, .tooltip = "Stored for the spawn; the cook ignores it"});
    return c;
}

bool hdri_rows(asset_db::HdriImport& h) {
    const asset_db::HdriImport d;
    bool                       c = false;
    c |= ui::prop_int("Max width", h.max_width, {.speed = 16.0F, .min = 0, .max = 32768}, {.reset = d.max_width, .tooltip = "0 keeps the source width; otherwise 64 to 32768"});
    if (h.max_width != 0 && h.max_width < 64) h.max_width = 64;
    c |= ui::prop_bool("Extract sun", h.extract_sun, {.reset = d.extract_sun});
    return c;
}

bool audio_rows(asset_db::AudioImport& a) {
    const asset_db::AudioImport d;
    bool                        c = false;
    static constexpr std::array<ui::EnumItem, 3> streams = {{{0, "auto", "By length"}, {1, "always", "Stream from disk"}, {2, "never", "Decode to memory"}}};
    c |= ui::prop_enum("Stream", a.stream, streams, {.reset = d.stream});
    c |= ui::prop_bool("Loop", a.loop, {.reset = d.loop});
    c |= ui::prop_float("Gain", a.gain_db, {.speed = 0.1F, .min = -60.0F, .max = 24.0F, .format = "%.1f dB"}, {.reset = d.gain_db});
    return c;
}

} // namespace

bool draw_asset_import(const AssetBrowserOps& ops, AssetImportState& s, const std::string& rel) {
    const AssetType type{asset::asset_kind_from_extension(core::path_from_utf8(rel)), false};
    if (!asset_db::has_import_settings(type)) return false;
    const auto now = std::chrono::steady_clock::now();
    if (s.path != rel || (!s.editing && now - s.fetched > k_refresh)) fetch(ops, s, rel);
    const ui::Theme& t = ui::tokens();

    ImGui::AlignTextToFramePadding();
    ui::text_colored(t.accent_text, ui::ic(icon::settings_2));
    ImGui::SameLine();
    ImGui::TextUnformatted(("Import  " + leaf(rel)).c_str());
    if (!s.error.empty()) {
        ui::text_colored(t.error, s.error);
        return true;
    }
    if (!s.info.value("managed", false)) {
        ui::text_secondary("This file has no .meta yet, so no import settings. Give it one with asset_mint.");
        return true;
    }
    if (std::holds_alternative<std::monostate>(s.draft)) {
        ui::text_colored(t.error, "The .meta's import settings are not valid; fix the file.");
        return true;
    }

    // The cooked file of a model: its state, a stale badge, Reimport.
    const bool        is_model = s.info.contains("cook");
    const std::string cook = s.info.value("cook", "");
    json              job = s.job.empty() ? json(nullptr) : asset_db::CookJobs::instance().status(s.job);
    const bool        running = job.is_object() && job.value("state", "") == "running";
    if (job.is_object() && !running && job.value("state", "") == "done") s.fetched = {}; // re-read the cook state
    if (is_model) {
        ImGui::AlignTextToFramePadding();
        if (running) {
            ui::text_colored(t.info, "Cooking...");
        } else if (cook == "stale") {
            ui::text_colored(t.warning, ui::label(icon::triangle_alert, "Stale cook").c_str());
        } else if (cook == "cooked") {
            ui::text_colored(t.success, "Cooked");
        } else {
            ui::text_secondary("Not cooked");
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(running || !ops.available());
        if (ui::button(ui::label(icon::refresh_cw, "Reimport").c_str(), ui::ButtonKind::secondary)) {
            auto r = asset_db::asset_set_import(*ops.db, json{{"path", rel}, {"import", s.stored}, {"recook", true}});
            if (!r) {
                ui::notify(ui::ToastKind::error, r.error().message, 8.0F);
            } else if (r->contains("job")) {
                s.job = (*r)["job"].value("id", "");
            } else {
                ui::notify(ui::ToastKind::warning, "Not cooked: " + r->value("recook_error", std::string("quat-cook is not available")), 8.0F);
            }
        }
        ImGui::EndDisabled();
        if (running) ImGui::SameLine(), ui::text_secondary(job.value("path", ""));
        if (job.is_object() && job.value("state", "") == "failed") ui::text_colored(t.error, "Re-cook failed: " + job.value("error", std::string()));
    }

    bool changed = false;
    if (ui::begin_property_grid("asset-import")) {
        ImGui::BeginDisabled(!ops.available());
        std::visit(
            [&](auto& v) {
                using V = std::decay_t<decltype(v)>;
                if constexpr (std::is_same_v<V, asset_db::TextureImport>) changed = texture_rows(v);
                else if constexpr (std::is_same_v<V, asset_db::ModelImport>) changed = model_rows(v);
                else if constexpr (std::is_same_v<V, asset_db::HdriImport>) changed = hdri_rows(v);
                else if constexpr (std::is_same_v<V, asset_db::AudioImport>) changed = audio_rows(v);
            },
            s.draft);
        ImGui::EndDisabled();
        ui::end_property_grid();
    }
    if (changed) s.editing = true;
    // Commit when the widget is released (a drag is one step, not one write per frame).
    if (s.editing && !ImGui::IsAnyItemActive()) {
        s.editing = false;
        const json after = std::visit(
            [&](const auto& v) -> json {
                using V = std::decay_t<decltype(v)>;
                if constexpr (std::is_same_v<V, std::monostate>) return json::object();
                else return to_overrides(type, v);
            },
            s.draft);
        if (after != s.stored && ops.available()) {
            if (auto ok = ops.undo->execute(make_import_command(ops, rel, s.stored, after)); !ok) {
                ui::notify(ui::ToastKind::error, ok.error().message, 8.0F);
            }
            s.fetched = {}; // read it back (settings, stale)
        }
    }
    return true;
}

} // namespace engine::editor
