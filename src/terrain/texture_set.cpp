// Terrain layer texture sets: names, folders and source maps (see
// engine/terrain/texture_set.hpp).

#include "engine/terrain/texture_set.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <span>
#include <system_error>

#include <nlohmann/json.hpp>

#include "engine/core/confined_file.hpp"
#include "engine/core/json_fields.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/terrain/material.hpp"

namespace engine::terrain {

namespace {

namespace fs = std::filesystem;

[[nodiscard]] std::unexpected<core::Error> fail(std::string_view label, std::string what) {
    return std::unexpected(core::Error{"terrain set '" + std::string(label) + "': " + std::move(what)});
}

[[nodiscard]] std::string builtin_list() {
    std::string s;
    for (const std::string_view n : texture_set_names) {
        s += (s.empty() ? "\"" : ", \"") + std::string(n) + "\"";
    }
    return s;
}

[[nodiscard]] bool name_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
           c == '-' || c == '.';
}

[[nodiscard]] char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

// Lower-case alphanumeric tokens of a file stem: "Rock023_1K-JPG_NormalGL"
// -> rock023, 1k, jpg, normalgl.
[[nodiscard]] std::vector<std::string> tokens(std::string_view stem) {
    std::vector<std::string> out;
    std::string cur;
    for (const char c : stem) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
            cur.push_back(lower(c));
        } else if (!cur.empty()) {
            out.push_back(std::move(cur));
            cur.clear();
        }
    }
    if (!cur.empty()) out.push_back(std::move(cur));
    return out;
}

enum class Role : std::uint8_t {
    normal_gl, normal_dx, normal, arm, height, occlusion, roughness, albedo, unused, none
};

struct Pattern {
    Role                            role;
    std::array<std::string_view, 2> words;
    std::size_t                     count;
};

// Matched against the end of a stem; the first pattern that matches wins, so
// longer runs come first ("rough_ao" before "ao", "nor_gl" before "nor").
constexpr Pattern k_patterns[] = {
    {Role::unused, {"rough", "ao"}, 2}, // Poly Haven's combined map: not used
    {Role::normal_gl, {"nor", "gl"}, 2},     {Role::normal_gl, {"normal", "gl"}, 2},
    {Role::normal_gl, {"nrm", "gl"}, 2},     {Role::normal_gl, {"normal", "opengl"}, 2},
    {Role::normal_dx, {"nor", "dx"}, 2},     {Role::normal_dx, {"normal", "dx"}, 2},
    {Role::normal_dx, {"nrm", "dx"}, 2},     {Role::normal_dx, {"normal", "directx"}, 2},
    {Role::occlusion, {"ambient", "occlusion"}, 2},
    {Role::albedo, {"base", "color"}, 2},
    {Role::normal_gl, {"normalgl", ""}, 1},  {Role::normal_gl, {"norgl", ""}, 1},
    {Role::normal_dx, {"normaldx", ""}, 1},  {Role::normal_dx, {"nordx", ""}, 1},
    {Role::normal, {"normal", ""}, 1},       {Role::normal, {"nor", ""}, 1},
    {Role::normal, {"nrm", ""}, 1},          {Role::normal, {"norm", ""}, 1},
    {Role::arm, {"arm", ""}, 1},             {Role::height, {"displacement", ""}, 1},
    {Role::height, {"disp", ""}, 1},         {Role::height, {"height", ""}, 1},
    {Role::height, {"heightmap", ""}, 1},    {Role::occlusion, {"ambientocclusion", ""}, 1},
    {Role::occlusion, {"ao", ""}, 1},        {Role::occlusion, {"occlusion", ""}, 1},
    {Role::roughness, {"roughness", ""}, 1}, {Role::roughness, {"rough", ""}, 1},
    {Role::albedo, {"albedo", ""}, 1},       {Role::albedo, {"basecolor", ""}, 1},
    {Role::albedo, {"color", ""}, 1},        {Role::albedo, {"colour", ""}, 1},
    {Role::albedo, {"col", ""}, 1},          {Role::albedo, {"diffuse", ""}, 1},
    {Role::albedo, {"diff", ""}, 1},
};

// Words after the role word that say nothing about the map: a resolution
// ("1k", "2048"), a format ("jpg" from ambientCG's "1K-JPG") or a number.
[[nodiscard]] bool trailing_word(std::string_view t) {
    if (t == "jpg" || t == "jpeg" || t == "png" || t == "exr" || t == "tif" || t == "tiff") {
        return true;
    }
    std::size_t digits = 0;
    while (digits < t.size() && t[digits] >= '0' && t[digits] <= '9') ++digits;
    return digits > 0 && (digits == t.size() || (digits + 1 == t.size() && t.back() == 'k'));
}

// The role of an image by the word(s) at the end of its stem, after any
// trailing words, so words of the asset's own name do not count:
// "rock_face_03_nor_gl_1k" -> normal_gl, "rough_concrete_diff_1k" -> albedo,
// "Rock023_1K-JPG_Color" -> albedo, "x_rough_ao_1k" -> unused.
[[nodiscard]] Role role_of(std::string_view stem) {
    std::vector<std::string> t = tokens(stem);
    while (!t.empty() && trailing_word(t.back())) t.pop_back();
    for (const Pattern& p : k_patterns) {
        if (t.size() < p.count) continue;
        if (std::equal(p.words.begin(), p.words.begin() + static_cast<std::ptrdiff_t>(p.count),
                       t.end() - static_cast<std::ptrdiff_t>(p.count))) {
            return p.role;
        }
    }
    return Role::none;
}

[[nodiscard]] bool is_image(const fs::path& p) {
    std::string ext = core::path_to_utf8(p.extension());
    for (char& c : ext) c = lower(c);
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg";
}

// True when `dir` holds images named like an albedo and a normal map (a
// fresh asset_import, not cooked yet); looks at no more than 64 entries.
[[nodiscard]] bool looks_like_set(const fs::path& dir) {
    std::error_code ec;
    bool albedo = false;
    bool normal = false;
    std::size_t seen = 0;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end && seen < 64; it.increment(ec), ++seen) {
        if (!is_image(it->path()) || !it->is_regular_file(ec)) continue;
        const Role r = role_of(core::path_to_utf8(it->path().stem()));
        albedo = albedo || r == Role::albedo;
        normal = normal || r == Role::normal || r == Role::normal_gl || r == Role::normal_dx;
    }
    return albedo && normal;
}

// One map slot: what terrain_set.json "maps" may name, and the roles found
// by name that fill it.
struct Slot {
    std::string_view       key;
    std::string_view       hint; // names that are recognised, for errors
    fs::path TextureSetSources::*field;
};

constexpr Slot k_slots[] = {
    {"albedo", "*_albedo, *_basecolor, *_color, *_diffuse or *_diff",
     &TextureSetSources::albedo},
    {"normal", "*_normal, *_normalgl, *_nor_gl, *_normaldx or *_nor_dx",
     &TextureSetSources::normal},
    {"arm", "*_arm", &TextureSetSources::arm},
    {"roughness", "*_roughness or *_rough", &TextureSetSources::roughness},
    {"ao", "*_ao, *_ambientocclusion or *_occlusion", &TextureSetSources::occlusion},
    {"height", "*_height, *_displacement or *_disp", &TextureSetSources::height},
};

// True when `file` (in `folder`) is a link whose target lies outside the
// folder (canonical paths; a link to a sibling file is fine).
[[nodiscard]] bool links_out(const fs::path& folder, const fs::path& file) {
    std::error_code ec;
    const bool link = fs::is_symlink(fs::symlink_status(file, ec));
    if (ec || !link) return false;
    const fs::path dir = fs::canonical(folder, ec);
    if (ec) return true;
    const fs::path target = fs::canonical(file, ec);
    if (ec) return true;
    return target.parent_path() != dir;
}

[[nodiscard]] std::expected<void, core::Error> check_source(std::string_view label,
                                                            std::string_view key,
                                                            const fs::path& folder,
                                                            const fs::path& file) {
    std::error_code ec;
    if (links_out(folder, file)) {
        return fail(label, std::string(key) + " map '" + core::path_to_utf8(file.filename()) +
                               "' is a link outside the set's folder");
    }
    if (!fs::is_regular_file(file, ec)) {
        return fail(label, std::string(key) + " map '" + core::path_to_utf8(file.filename()) +
                               "' is not a file");
    }
    if (!is_image(file)) {
        return fail(label, std::string(key) + " map '" + core::path_to_utf8(file.filename()) +
                               "' is not a .png or .jpg");
    }
    const std::uintmax_t bytes = fs::file_size(file, ec);
    if (ec) return fail(label, "cannot read the size of '" + core::path_to_utf8(file.filename()) + "'");
    if (bytes > max_texture_set_source_bytes) {
        return fail(label, std::string(key) + " map '" + core::path_to_utf8(file.filename()) + "' is " +
                               std::to_string(bytes) + " bytes, over the limit of " +
                               std::to_string(max_texture_set_source_bytes));
    }
    return {};
}

struct Config {
    std::uint32_t                size = default_texture_set_size;
    float                        albedo_luminance = 0.0F;
    float                        max_saturation = 1.0F;
    std::optional<bool>          normal_opengl;
    std::array<std::string, std::size(k_slots)> maps{};
};

enum class NormalConvention : std::uint8_t { opengl, directx };
constexpr core::EnumName<NormalConvention> k_conventions[] = {{"opengl", NormalConvention::opengl},
                                                              {"directx", NormalConvention::directx}};

// The folder of a confined set location, for directory listings (which open
// nothing; #431 tracks a confined directory iterator).
[[nodiscard]] fs::path folder_of(const core::ConfinedRoot& set) {
    return set.base.empty() ? set.root : set.root / core::path_from_utf8(set.base);
}

// `name` in the set's folder, read through the confined walk (#434): a link
// may point at a sibling, never out of the folder, and a folder swapped for a
// link mid-read is refused rather than followed.
[[nodiscard]] std::expected<std::string, core::ConfinedError>
read_set_file(const core::ConfinedRoot& set, std::string_view name) {
    auto bytes = core::read_confined(set, name, max_texture_set_config_bytes);
    if (!bytes) return std::unexpected(bytes.error());
    return std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size());
}

[[nodiscard]] std::expected<Config, core::Error> read_config(const core::ConfinedRoot& set,
                                                             std::string_view label) {
    Config c;
    auto read = read_set_file(set, texture_set_config_file);
    if (!read) {
        using Kind = core::ConfinedError::Kind;
        switch (read.error().kind) {
            case Kind::not_found: return c;
            case Kind::escapes:
                // The walk refuses the folder (or one above it) being a link
                // before it reaches the file, so tell the two apart.
                if (read.error().base) {
                    return fail(label, "the set's folder, or a folder above it, is a link, which is not followed");
                }
                return fail(label, std::string(texture_set_config_file) +
                                       " is a link outside the set's folder");
            case Kind::too_large:
                return fail(label, std::string(texture_set_config_file) + " is over " +
                                       std::to_string(max_texture_set_config_bytes) + " bytes");
            default:
                return fail(label, std::string(texture_set_config_file) +
                                       " is unreadable: " + read.error().message);
        }
    }
    const std::string& text = *read;
    const nlohmann::json doc = nlohmann::json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (doc.is_discarded()) return fail(label, std::string(texture_set_config_file) + ": not valid JSON");
    core::JsonFields f(doc, std::string(texture_set_config_file));
    f.integer("size", c.size, min_texture_set_size, max_texture_set_size);
    f.number("albedo_luminance", c.albedo_luminance, 0.0F, 1.0F);
    f.number("max_saturation", c.max_saturation, 0.0F, 1.0F);
    NormalConvention conv = NormalConvention::opengl;
    if (f.has("normal")) {
        f.enumeration("normal", conv, k_conventions);
        c.normal_opengl = conv == NormalConvention::opengl;
    }
    // Free-form notes (licence, source) are allowed and ignored.
    std::string ignored;
    f.string("description", ignored, 4096);
    if (const nlohmann::json* maps = f.raw("maps"); maps != nullptr && !maps->is_null()) {
        core::JsonFields m(*maps, std::string(texture_set_config_file) + ".maps");
        for (std::size_t i = 0; i < std::size(k_slots); ++i) {
            m.string(k_slots[i].key, c.maps[i], 128);
            const std::string& name = c.maps[i];
            if (!name.empty() && (name.find_first_of("/\\") != std::string::npos ||
                                  name == "." || name == ".." ||
                                  !std::all_of(name.begin(), name.end(), [](char ch) {
                                      return name_char(ch) || ch == ' ';
                                  }))) {
                m.fail(k_slots[i].key, "expected a file name in the set's folder");
            }
        }
        if (auto ok = m.finish(); !ok) return fail(label, ok.error().message);
    }
    if (auto ok = f.finish(); !ok) return fail(label, ok.error().message);
    if ((c.size & (c.size - 1)) != 0) {
        return fail(label, std::string(texture_set_config_file) + ".size: " +
                               std::to_string(c.size) + " is not a power of two");
    }
    return c;
}

} // namespace

bool is_builtin_texture_set(std::string_view name) {
    return std::ranges::find(texture_set_names, name) != texture_set_names.end();
}

bool is_project_texture_set(std::string_view name) { return name.find('/') != std::string_view::npos; }

std::expected<void, core::Error> validate_texture_set_name(std::string_view name) {
    const auto bad = [&](std::string why) -> std::expected<void, core::Error> {
        return std::unexpected(core::Error{
            "\"" + std::string(name.substr(0, max_texture_set_path)) + "\" " + std::move(why) +
            "; expected a built-in set (" + builtin_list() +
            ") or a project texture-set folder such as \"assets/textures/my_rock\""});
    };
    if (is_builtin_texture_set(name)) return {};
    if (!is_project_texture_set(name)) return bad("is not a built-in texture set");
    if (name.size() > max_texture_set_path) {
        return bad("is longer than " + std::to_string(max_texture_set_path) + " bytes");
    }
    if (!name.starts_with("assets/")) return bad("is not a folder under assets/");
    std::size_t start = 0;
    int parts = 0;
    while (start <= name.size()) {
        const std::size_t slash = name.find('/', start);
        const std::string_view part =
            name.substr(start, slash == std::string_view::npos ? std::string_view::npos : slash - start);
        if (part.empty() || part == "." || part == "..") {
            return bad("has an empty, '.' or '..' path component");
        }
        if (!std::all_of(part.begin(), part.end(), name_char)) {
            return bad("may only use letters, digits, '_', '-' and '.' in folder names");
        }
        ++parts;
        if (slash == std::string_view::npos) break;
        start = slash + 1;
    }
    if (parts < 2) return bad("names no folder under assets/");
    return {};
}

std::filesystem::path texture_set_folder(std::string_view name) {
    if (is_builtin_texture_set(name)) {
        return core::path_from_utf8(std::string(builtin_texture_sets_dir)) /
               core::path_from_utf8(std::string(name));
    }
    return core::path_from_utf8(std::string(name));
}

std::expected<TextureSetSources, core::Error>
find_texture_set_sources(const std::filesystem::path& folder, std::string_view label) {
    return find_texture_set_sources(core::ConfinedRoot{folder, {}}, label);
}

std::expected<TextureSetSources, core::Error>
find_texture_set_sources(const core::ConfinedRoot& set, std::string_view label) {
    const fs::path folder = folder_of(set);
    std::error_code ec;
    if (!fs::is_directory(folder, ec)) return fail(label, "no such folder in the project");
    auto config = read_config(set, label);
    if (!config) return std::unexpected(config.error());

    // By name: every image in the folder (not its sub-folders).
    std::vector<std::vector<fs::path>> found(static_cast<std::size_t>(Role::none));
    std::size_t images = 0;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec) || !is_image(it->path())) continue;
        if (++images > 64) return fail(label, "more than 64 images in the folder");
        const Role r = role_of(core::path_to_utf8(it->path().stem()));
        if (r != Role::none) found[static_cast<std::size_t>(r)].push_back(it->path());
    }
    if (ec) return fail(label, "cannot list the folder (" + ec.message() + ")");
    for (auto& list : found) std::sort(list.begin(), list.end());

    TextureSetSources s;
    s.size = config->size;
    s.albedo_luminance = config->albedo_luminance;
    s.max_saturation = config->max_saturation;
    const auto pick = [&](std::string_view key, std::initializer_list<Role> roles,
                          fs::path& out) -> std::expected<Role, core::Error> {
        for (const Role r : roles) {
            const auto& list = found[static_cast<std::size_t>(r)];
            if (list.size() > 1) {
                return fail(label, "several images look like the " + std::string(key) + " map ('" +
                                       core::path_to_utf8(list[0].filename()) + "', '" +
                                       core::path_to_utf8(list[1].filename()) +
                                       "'); name one in " + std::string(texture_set_config_file) +
                                       " \"maps\": {\"" + std::string(key) + "\": ...}");
            }
            if (list.size() == 1) {
                out = list[0];
                return r;
            }
        }
        return Role::none;
    };
    for (std::size_t i = 0; i < std::size(k_slots); ++i) {
        const Slot& slot = k_slots[i];
        fs::path& out = s.*slot.field;
        if (!config->maps[i].empty()) {
            out = folder / core::path_from_utf8(config->maps[i]);
            if (slot.key == "normal" && !config->normal_opengl) {
                const Role r = role_of(core::path_to_utf8(out.stem()));
                s.normal_opengl = r != Role::normal_dx;
            }
            continue;
        }
        // An ARM map carries roughness and occlusion: separate maps (often
        // ambiguous, e.g. Poly Haven's _ao_ beside _rough_ao_) are not used.
        if ((slot.key == "roughness" || slot.key == "ao") && !s.arm.empty()) continue;
        std::expected<Role, core::Error> r = Role::none;
        if (slot.key == "normal") {
            r = pick(slot.key, {Role::normal_gl, Role::normal}, out);
            if (r && *r == Role::none) r = pick(slot.key, {Role::normal_dx}, out);
            if (r && *r == Role::normal_dx) s.normal_opengl = false;
        } else {
            Role role = Role::none;
            if (slot.key == "albedo") role = Role::albedo;
            if (slot.key == "arm") role = Role::arm;
            if (slot.key == "roughness") role = Role::roughness;
            if (slot.key == "ao") role = Role::occlusion;
            if (slot.key == "height") role = Role::height;
            r = pick(slot.key, {role}, out);
        }
        if (!r) return std::unexpected(r.error());
    }
    if (config->normal_opengl) s.normal_opengl = *config->normal_opengl;
    for (const Slot& slot : k_slots) {
        const fs::path& p = s.*slot.field;
        if (p.empty()) {
            if (slot.key == "albedo" || slot.key == "normal") {
                return fail(label, "no " + std::string(slot.key) + " map (a .png or .jpg named " +
                                       std::string(slot.hint) + ", or named in " +
                                       std::string(texture_set_config_file) + " \"maps\")");
            }
            continue;
        }
        if (auto ok = check_source(label, slot.key, folder, p); !ok) return std::unexpected(ok.error());
        s.inputs.push_back(p);
    }
    const fs::path cfg = folder / std::string(texture_set_config_file);
    if (fs::exists(cfg, ec)) s.inputs.push_back(cfg);
    return s;
}

std::string texture_set_stamp(const TextureSetSources& sources) {
    std::string out = "quat terrain set\ncook_version " + std::to_string(terrain_layer_cook_version) +
                      "\nsize " + std::to_string(sources.size) + "\nalbedo_luminance " +
                      std::to_string(sources.albedo_luminance) + "\nmax_saturation " +
                      std::to_string(sources.max_saturation) + "\nnormal " +
                      (sources.normal_opengl ? "opengl" : "directx") + "\n";
    const auto file_line = [&](std::string_view key, const fs::path& p) {
        std::error_code ec;
        const std::uintmax_t bytes = fs::file_size(p, ec);
        const auto time = fs::last_write_time(p, ec);
        out += std::string(key) + " " + core::path_to_utf8(p.filename()) + " " +
               std::to_string(ec ? 0 : bytes) + " " +
               std::to_string(ec ? 0 : static_cast<long long>(time.time_since_epoch().count())) + "\n";
    };
    for (const Slot& slot : k_slots) {
        const fs::path& p = sources.*slot.field;
        if (!p.empty()) file_line(slot.key, p);
    }
    for (const fs::path& p : sources.inputs) {
        if (p.filename() == std::string(texture_set_config_file)) file_line("config", p);
    }
    return out;
}

std::expected<void, core::Error> write_texture_set_stamp(const std::filesystem::path& folder,
                                                         const TextureSetSources& sources) {
    // Written beside and renamed over: a link at the stamp's path is
    // replaced, never written through.
    const fs::path path = folder / std::string(texture_set_stamp_file);
    const fs::path tmp = folder / (std::string(texture_set_stamp_file) + ".tmp");
    std::error_code ec;
    fs::remove(tmp, ec);
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << texture_set_stamp(sources);
        if (!out) {
            return std::unexpected(core::Error{"cannot write " + core::path_to_utf8(tmp)});
        }
    }
    fs::rename(tmp, path, ec);
    if (ec) {
        fs::remove(tmp, ec);
        return std::unexpected(core::Error{"cannot write " + core::path_to_utf8(path)});
    }
    return {};
}

bool has_cooked_texture_set(const std::filesystem::path& folder) {
    std::error_code ec;
    for (const std::string_view f : texture_set_cooked_files) {
        if (!fs::is_regular_file(folder / std::string(f), ec)) return false;
    }
    return true;
}

std::string_view to_string(TextureSetState state) {
    switch (state) {
        case TextureSetState::missing: return "missing";
        case TextureSetState::uncooked: return "uncooked";
        case TextureSetState::stale: return "stale";
        case TextureSetState::cooked: return "cooked";
    }
    return "missing";
}

TextureSetState texture_set_state(const std::filesystem::path& folder) {
    return texture_set_state(core::ConfinedRoot{folder, {}});
}

TextureSetState texture_set_state(const core::ConfinedRoot& set) {
    const fs::path folder = folder_of(set);
    std::error_code ec;
    if (!fs::is_directory(folder, ec)) return TextureSetState::missing;
    if (!has_cooked_texture_set(folder)) return TextureSetState::uncooked;
    // Sources only matter where they exist: built-in and packaged sets, and
    // project sets whose images are not checked in (gitignored, a downloaded
    // release), hold the cooked files and at most a terrain_set.json. Only
    // source images make a set re-cookable.
    bool sources = false;
    for (fs::directory_iterator it(folder, ec), end; !sources && !ec && it != end; it.increment(ec)) {
        sources = it->is_regular_file(ec) && is_image(it->path());
    }
    if (!sources) return TextureSetState::cooked;
    // Sources that no longer resolve (a map removed or made ambiguous) are
    // stale: a re-cook reports the precise error.
    auto found = find_texture_set_sources(set, core::path_to_utf8(folder.filename()));
    if (!found) return TextureSetState::stale;
    // Unreadable, missing, too large or linked out of the folder: stale.
    const auto recorded = read_set_file(set, texture_set_stamp_file);
    return recorded && *recorded == texture_set_stamp(*found) ? TextureSetState::cooked
                                                               : TextureSetState::stale;
}

std::vector<std::string> find_project_texture_sets(const std::filesystem::path& project_root,
                                                   std::size_t limit) {
    std::vector<std::string> out;
    std::error_code ec;
    const fs::path assets = project_root / "assets";
    if (!fs::is_directory(assets, ec)) return out;
    const fs::path builtin = project_root / core::path_from_utf8(std::string(builtin_texture_sets_dir));
    fs::recursive_directory_iterator it(assets, fs::directory_options::none, ec);
    for (const fs::recursive_directory_iterator end; !ec && it != end; it.increment(ec)) {
        if (!it->is_directory(ec)) continue;
        const std::string name = core::path_to_utf8(it->path().filename());
        if ((!name.empty() && name.front() == '.') || it->path() == builtin || it.depth() > 6) {
            it.disable_recursion_pending();
            continue;
        }
        const fs::path& dir = it->path();
        const bool has_config = fs::is_regular_file(dir / std::string(texture_set_config_file), ec);
        const bool has_cooked = fs::is_regular_file(dir / std::string(texture_set_cooked_files[0]), ec);
        if (!has_config && !has_cooked && !looks_like_set(dir)) continue;
        const std::string rel = core::path_to_generic_utf8(dir.lexically_relative(project_root));
        if (validate_texture_set_name(rel)) out.push_back(rel);
        if (out.size() >= limit) break;
    }
    std::sort(out.begin(), out.end());
    return out;
}

} // namespace engine::terrain
