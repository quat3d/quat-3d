#include "engine/asset_db/import_settings.hpp"

#include <array>
#include <charconv>
#include <cstdlib>
#include <string_view>
#include <vector>

#include "engine/core/json_fields.hpp"

namespace engine::asset_db {

namespace {

using core::EnumName;
using core::JsonFields;
using nlohmann::json;

constexpr EnumName<TextureColorSpace> k_color_spaces[] = {
    {"srgb", TextureColorSpace::srgb}, {"linear", TextureColorSpace::linear}, {"normal", TextureColorSpace::normal}};
constexpr EnumName<NormalLayout> k_layouts[] = {{"xy", NormalLayout::xy}, {"rgb", NormalLayout::rgb}};
constexpr EnumName<TextureCodec> k_codecs[] = {{"etc1s", TextureCodec::etc1s}, {"uastc", TextureCodec::uastc}};
constexpr EnumName<UpAxis> k_up_axes[] = {{"y", UpAxis::y}, {"z", UpAxis::z}};
constexpr EnumName<ColliderMode> k_colliders[] = {
    {"none", ColliderMode::none}, {"convex", ColliderMode::convex}, {"mesh", ColliderMode::mesh}};
constexpr EnumName<AudioStream> k_streams[] = {
    {"auto", AudioStream::automatic}, {"always", AudioStream::always}, {"never", AudioStream::never}};

template <typename E, std::size_t N>
[[nodiscard]] std::string_view name_of(const EnumName<E> (&names)[N], E value) {
    for (const auto& n : names) {
        if (n.value == value) return n.name;
    }
    return names[0].name;
}

constexpr std::int32_t k_max_texture_size = 16384;
constexpr std::int32_t k_max_hdri_width = 32768;

[[nodiscard]] std::expected<void, core::Error> expect_object(const json& import) {
    if (!import.is_object()) return std::unexpected(core::Error{"meta.import: expected an object"});
    return {};
}

// A float as the shortest decimal that reads back to it (0.01F is 0.01, not
// 0.009999999776...), so a stored override stays readable in the meta.
[[nodiscard]] json num(float f) {
    std::array<char, 32> buf{};
    const auto           r = std::to_chars(buf.data(), buf.data() + buf.size(), f);
    return json(std::strtod(std::string(buf.data(), r.ptr).c_str(), nullptr));
}

// The full settings of each kind as JSON: the one place key names live for
// output (canonical overrides, effective values, the schema's defaults).
[[nodiscard]] json full_json(const TextureImport& t) {
    return json{{"color_space", name_of(k_color_spaces, t.color_space)},
                {"normal_layout", name_of(k_layouts, t.normal_layout)},
                {"mips", t.mips},
                {"max_size", t.max_size},
                {"codec", name_of(k_codecs, t.codec)}};
}

[[nodiscard]] json full_json(const ModelImport& m) {
    return json{{"scale", num(m.scale)},
                {"up_axis", name_of(k_up_axes, m.up_axis)},
                {"simplify", num(m.simplify)},
                {"lods", m.lods},
                {"lod_ratio", json::array({num(m.lod_ratio[0]), num(m.lod_ratio[1]), num(m.lod_ratio[2])})},
                {"blend_to_mask", m.blend_to_mask ? num(*m.blend_to_mask) : json("off")},
                {"colliders", name_of(k_colliders, m.colliders)}};
}

[[nodiscard]] json full_json(const HdriImport& h) {
    return json{{"max_width", h.max_width}, {"extract_sun", h.extract_sun}};
}

[[nodiscard]] json full_json(const AudioImport& a) {
    return json{{"stream", name_of(k_streams, a.stream)}, {"loop", a.loop}, {"gain_db", num(a.gain_db)}};
}

// Keys whose value differs from the default.
[[nodiscard]] json overrides(const json& full, const json& defaults) {
    json out = json::object();
    for (const auto& [key, value] : full.items()) {
        if (value != defaults.at(key)) out[key] = value;
    }
    return out;
}

enum class Schema : std::uint8_t { none, texture, model, hdri, audio };

[[nodiscard]] Schema schema_of(AssetType type) {
    if (type.folder) return Schema::none;
    using asset::AssetKind;
    switch (type.kind) {
    case AssetKind::texture: return Schema::texture;
    case AssetKind::model:
    case AssetKind::animation: return Schema::model;
    case AssetKind::hdri: return Schema::hdri;
    case AssetKind::audio: return Schema::audio;
    default: return Schema::none;
    }
}

} // namespace

std::expected<TextureImport, core::Error> parse_texture_import(const json& import) {
    if (auto ok = expect_object(import); !ok) return std::unexpected(ok.error());
    TextureImport out;
    JsonFields    f(import, "meta.import");
    f.enumeration("color_space", out.color_space, k_color_spaces)
        .enumeration("normal_layout", out.normal_layout, k_layouts)
        .boolean("mips", out.mips)
        .integer("max_size", out.max_size, 4, k_max_texture_size)
        .enumeration("codec", out.codec, k_codecs);
    if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
    return out;
}

std::expected<ModelImport, core::Error> parse_model_import(const json& import) {
    if (auto ok = expect_object(import); !ok) return std::unexpected(ok.error());
    ModelImport out;
    JsonFields  f(import, "meta.import");
    f.number("scale", out.scale, 1.0e-6F, 1.0e6F)
        .enumeration("up_axis", out.up_axis, k_up_axes)
        .number("simplify", out.simplify, 1.0e-6F, 1.0F)
        .integer("lods", out.lods, 1, 4)
        .enumeration("colliders", out.colliders, k_colliders);
    std::vector<float> ratios;
    f.numbers("lod_ratio", ratios, 1, 3, 1.0e-6, 1.0, "expected 1 to 3 ratios in (0, 1], for levels 1 to 3");
    for (std::size_t i = 0; i < ratios.size(); ++i) out.lod_ratio[i] = ratios[i];
    // A cutoff in [0, 1], or "off" (the default) spelled out.
    f.known({"blend_to_mask"});
    if (const json* v = f.raw("blend_to_mask")) {
        float cutoff = 0.0F;
        if (v->is_string() && v->get_ref<const std::string&>() == "off") {
            out.blend_to_mask.reset();
        } else if (JsonFields::read_float(*v, cutoff) && cutoff >= 0.0F && cutoff <= 1.0F) {
            out.blend_to_mask = cutoff;
        } else if (!v->is_null()) {
            f.fail("blend_to_mask", "expected \"off\" or an alpha cutoff in [0, 1]");
        }
    }
    if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
    return out;
}

std::expected<HdriImport, core::Error> parse_hdri_import(const json& import) {
    if (auto ok = expect_object(import); !ok) return std::unexpected(ok.error());
    HdriImport out;
    JsonFields f(import, "meta.import");
    f.integer("max_width", out.max_width, 0, k_max_hdri_width).boolean("extract_sun", out.extract_sun);
    if (out.max_width != 0 && out.max_width < 64) f.fail("max_width", "expected 0 (no limit) or an integer in [64, 32768]");
    if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
    return out;
}

std::expected<AudioImport, core::Error> parse_audio_import(const json& import) {
    if (auto ok = expect_object(import); !ok) return std::unexpected(ok.error());
    AudioImport out;
    JsonFields  f(import, "meta.import");
    f.enumeration("stream", out.stream, k_streams).boolean("loop", out.loop).number("gain_db", out.gain_db, -60.0F, 24.0F);
    if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
    return out;
}

json import_to_json(const TextureImport& v) { return full_json(v); }
json import_to_json(const ModelImport& v) { return full_json(v); }
json import_to_json(const HdriImport& v) { return full_json(v); }
json import_to_json(const AudioImport& v) { return full_json(v); }

bool has_import_settings(AssetType type) { return schema_of(type) != Schema::none; }

std::expected<void, core::Error> validate_import(AssetType type, const json& import) {
    switch (schema_of(type)) {
    case Schema::texture: return parse_texture_import(import).transform([](const TextureImport&) {});
    case Schema::model: return parse_model_import(import).transform([](const ModelImport&) {});
    case Schema::hdri: return parse_hdri_import(import).transform([](const HdriImport&) {});
    case Schema::audio: return parse_audio_import(import).transform([](const AudioImport&) {});
    case Schema::none: break;
    }
    if (auto ok = expect_object(import); !ok) return ok;
    if (!import.empty()) {
        return std::unexpected(core::Error{"meta.import: a " + type_name(type) +
                                           " has no import settings yet (expected an empty object); first key '" +
                                           import.begin().key() + "'"});
    }
    return {};
}

std::expected<json, core::Error> canonical_import(AssetType type, const json& import) {
    switch (schema_of(type)) {
    case Schema::texture: {
        auto v = parse_texture_import(import);
        if (!v) return std::unexpected(v.error());
        return overrides(full_json(*v), full_json(TextureImport{}));
    }
    case Schema::model: {
        auto v = parse_model_import(import);
        if (!v) return std::unexpected(v.error());
        return overrides(full_json(*v), full_json(ModelImport{}));
    }
    case Schema::hdri: {
        auto v = parse_hdri_import(import);
        if (!v) return std::unexpected(v.error());
        return overrides(full_json(*v), full_json(HdriImport{}));
    }
    case Schema::audio: {
        auto v = parse_audio_import(import);
        if (!v) return std::unexpected(v.error());
        return overrides(full_json(*v), full_json(AudioImport{}));
    }
    case Schema::none: break;
    }
    if (auto ok = validate_import(type, import); !ok) return std::unexpected(ok.error());
    return json::object();
}

json effective_import(AssetType type, const json& import) {
    switch (schema_of(type)) {
    case Schema::texture: return full_json(parse_texture_import(import).value_or(TextureImport{}));
    case Schema::model: return full_json(parse_model_import(import).value_or(ModelImport{}));
    case Schema::hdri: return full_json(parse_hdri_import(import).value_or(HdriImport{}));
    case Schema::audio: return full_json(parse_audio_import(import).value_or(AudioImport{}));
    case Schema::none: break;
    }
    return nullptr;
}

json import_schema(AssetType type) {
    struct Allowed {
        std::string_view key;
        std::string_view allowed;
    };
    static constexpr Allowed texture[] = {{"color_space", "\"srgb\" | \"linear\" | \"normal\""},
                                          {"normal_layout", "\"xy\" | \"rgb\""},
                                          {"mips", "true | false"},
                                          {"max_size", "integer 4..16384"},
                                          {"codec", "\"etc1s\" | \"uastc\""}};
    static constexpr Allowed model[] = {{"scale", "number > 0"},
                                        {"up_axis", "\"y\" | \"z\""},
                                        {"simplify", "number in (0, 1]: triangle share kept"},
                                        {"lods", "integer 1..4: levels of detail, level 0 included"},
                                        {"lod_ratio", "1 to 3 numbers in (0, 1]: triangle share of levels 1..3"},
                                        {"blend_to_mask", "\"off\" | alpha cutoff in [0, 1]"},
                                        {"colliders", "\"none\" | \"convex\" | \"mesh\""}};
    static constexpr Allowed hdri[] = {{"max_width", "0 (no limit) or integer 64..32768"}, {"extract_sun", "true | false"}};
    static constexpr Allowed audio[] = {{"stream", "\"auto\" | \"always\" | \"never\""},
                                        {"loop", "true | false"},
                                        {"gain_db", "number -60..24"}};
    const auto build = [](const json& defaults, const auto& allowed) {
        json out = json::object();
        for (const Allowed& a : allowed) out[std::string(a.key)] = {{"default", defaults.at(std::string(a.key))}, {"allowed", a.allowed}};
        return out;
    };
    switch (schema_of(type)) {
    case Schema::texture: return build(full_json(TextureImport{}), texture);
    case Schema::model: return build(full_json(ModelImport{}), model);
    case Schema::hdri: return build(full_json(HdriImport{}), hdri);
    case Schema::audio: return build(full_json(AudioImport{}), audio);
    case Schema::none: break;
    }
    return nullptr;
}

} // namespace engine::asset_db
