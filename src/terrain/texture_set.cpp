// Terrain layer texture sets: names, folders and source maps (see
// engine/terrain/texture_set.hpp).

#include "engine/terrain/texture_set.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <span>
#include <system_error>

#include <nlohmann/json.hpp>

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

[[nodiscard]] bool contains_run(const std::vector<std::string>& t,
                                std::span<const std::string_view> run) {
    if (run.empty() || t.size() < run.size()) return false;
    for (std::size_t i = 0; i + run.size() <= t.size(); ++i) {
        if (std::equal(run.begin(), run.end(), t.begin() + static_cast<std::ptrdiff_t>(i))) return true;
    }
    return false;
}

enum class Role : std::uint8_t { normal_gl, normal_dx, normal, arm, height, occlusion, roughness, albedo, none };

struct Pattern {
    Role                          role;
    std::array<std::string_view, 2> words;
    std::size_t                   count;
};

// Most specific first: a file takes the first role it matches.
constexpr Pattern k_patterns[] = {
    {Role::normal_gl, {"normalgl", ""}, 1},      {Role::normal_gl, {"nor", "gl"}, 2},
    {Role::normal_gl, {"normal", "gl"}, 2},      {Role::normal_gl, {"nrm", "gl"}, 2},
    {Role::normal_gl, {"norgl", ""}, 1},         {Role::normal_dx, {"normaldx", ""}, 1},
    {Role::normal_dx, {"nor", "dx"}, 2},         {Role::normal_dx, {"normal", "dx"}, 2},
    {Role::normal_dx, {"nrm", "dx"}, 2},         {Role::normal_dx, {"nordx", ""}, 1},
    {Role::normal, {"normal", ""}, 1},           {Role::normal, {"nor", ""}, 1},
    {Role::normal, {"nrm", ""}, 1},              {Role::normal, {"norm", ""}, 1},
    {Role::arm, {"arm", ""}, 1},                 {Role::height, {"displacement", ""}, 1},
    {Role::height, {"disp", ""}, 1},             {Role::height, {"height", ""}, 1},
    {Role::height, {"heightmap", ""}, 1},        {Role::occlusion, {"ambientocclusion", ""}, 1},
    {Role::occlusion, {"ambient", "occlusion"}, 2}, {Role::occlusion, {"ao", ""}, 1},
    {Role::occlusion, {"occlusion", ""}, 1},     {Role::roughness, {"roughness", ""}, 1},
    {Role::roughness, {"rough", ""}, 1},         {Role::albedo, {"albedo", ""}, 1},
    {Role::albedo, {"basecolor", ""}, 1},        {Role::albedo, {"base", "color"}, 2},
    {Role::albedo, {"color", ""}, 1},            {Role::albedo, {"colour", ""}, 1},
    {Role::albedo, {"col", ""}, 1},              {Role::albedo, {"diffuse", ""}, 1},
    {Role::albedo, {"diff", ""}, 1},
};

[[nodiscard]] Role role_of(std::string_view stem) {
    const std::vector<std::string> t = tokens(stem);
    for (const Pattern& p : k_patterns) {
        if (contains_run(t, std::span<const std::string_view>(p.words.data(), p.count))) return p.role;
    }
    return Role::none;
}

[[nodiscard]] bool is_image(const fs::path& p) {
    std::string ext = core::path_to_utf8(p.extension());
    for (char& c : ext) c = lower(c);
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg";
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

[[nodiscard]] std::expected<void, core::Error> check_source(std::string_view label,
                                                            std::string_view key,
                                                            const fs::path& file) {
    std::error_code ec;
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

[[nodiscard]] std::expected<Config, core::Error> read_config(const fs::path& file,
                                                             std::string_view label) {
    Config c;
    std::error_code ec;
    if (!fs::exists(file, ec)) return c;
    const std::uintmax_t bytes = fs::file_size(file, ec);
    if (ec || bytes > max_texture_set_config_bytes) {
        return fail(label, std::string(texture_set_config_file) + " is over " +
                               std::to_string(max_texture_set_config_bytes) + " bytes or unreadable");
    }
    std::ifstream in(file, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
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

[[nodiscard]] bool newer(const fs::path& a, fs::file_time_type than) {
    std::error_code ec;
    const fs::file_time_type t = fs::last_write_time(a, ec);
    return !ec && t > than;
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
    std::error_code ec;
    if (!fs::is_directory(folder, ec)) return fail(label, "no such folder in the project");
    auto config = read_config(folder / std::string(texture_set_config_file), label);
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
        if (auto ok = check_source(label, slot.key, p); !ok) return std::unexpected(ok.error());
        s.inputs.push_back(p);
    }
    const fs::path cfg = folder / std::string(texture_set_config_file);
    if (fs::exists(cfg, ec)) s.inputs.push_back(cfg);
    return s;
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
    std::error_code ec;
    if (!fs::is_directory(folder, ec)) return TextureSetState::missing;
    fs::file_time_type oldest = fs::file_time_type::max();
    for (const std::string_view f : texture_set_cooked_files) {
        const fs::path p = folder / std::string(f);
        if (!fs::is_regular_file(p, ec)) return TextureSetState::uncooked;
        oldest = std::min(oldest, fs::last_write_time(p, ec));
        if (ec) return TextureSetState::uncooked;
    }
    // Sources only matter where they exist (built-in sets ship cooked only).
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        const fs::path& p = it->path();
        if (!it->is_regular_file(ec)) continue;
        if ((is_image(p) || p.filename() == std::string(texture_set_config_file)) && newer(p, oldest)) {
            return TextureSetState::stale;
        }
    }
    return TextureSetState::cooked;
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
        if (!has_config && !has_cooked) continue;
        const std::string rel = core::path_to_generic_utf8(dir.lexically_relative(project_root));
        if (validate_texture_set_name(rel)) out.push_back(rel);
        if (out.size() >= limit) break;
    }
    std::sort(out.begin(), out.end());
    return out;
}

} // namespace engine::terrain
