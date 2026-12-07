#pragma once

// Where scene JSON names an asset (private to src/scene): the one table the
// migration and the referrer search share. A field the codec reads through
// detail::asset_ref_field (component_json_internal.hpp) belongs here too, so
// the migration rewrites it.

#include <cstddef>
#include <expected>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace engine::scene {

// The table. `path` is a position in a scene document as keys and array indices
// ("entities", "3", "audio_source", "clip"); the answer is the folder the field's
// path is relative to ("" for the project root, "assets/scripts/" for scripts), or
// nullopt when the position names no asset.
[[nodiscard]] std::optional<std::string_view> asset_ref_prefix(std::span<const std::string> path);

struct AssetRefSite {
    std::string             where;  // "entities[3] 'Player' audio_source.clip" / "environment.hdri"
    std::string_view        prefix; // folder the field's path is relative to
    nlohmann::ordered_json* slot = nullptr; // the field's value: a string or an object
};

// Visits every non-empty string or object reference slot of a parsed scene.
void for_each_asset_ref(nlohmann::ordered_json& scene, const std::function<void(AssetRefSite&)>& visit);

// A scene file's text, scanned for what the migration edits in place (so the
// file keeps its formatting): the byte spans of the reference slots and of the
// `version` number. Structural JSON only; values are not interpreted.
struct AssetRefSpan {
    std::string      where;
    std::string_view prefix;
    std::size_t      begin = 0; // [begin, end) of the value's text
    std::size_t      end = 0;
};
struct SceneTextScan {
    std::vector<AssetRefSpan>                  refs; // in file order
    std::optional<std::pair<std::size_t, std::size_t>> version; // the number's span
    std::size_t                                root_open = 0; // offset just after the root `{`
};

// Fails (with a reason) for text that is not a JSON object with an "entities"
// array, or nests deeper than a scene can.
[[nodiscard]] std::expected<SceneTextScan, std::string> scan_scene_text(std::string_view text);

} // namespace engine::scene
