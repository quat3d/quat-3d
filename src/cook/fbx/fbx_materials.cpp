// FBX materials -> glTF metallic-roughness (#338).
//
// ufbx reads every shading model the file may use into one set of PBR maps
// (ufbx_material::pbr): Stingray PBS (Maya ShaderFX), 3ds Max Physical and
// PBR materials, Arnold / OSL standard surface, the 3ds Max glTF material.
// Those map directly; what glTF stores differently is converted:
//   * separate metalness / roughness (or glossiness) maps are packed into one
//     metallic-roughness texture (G = roughness, B = metalness), glossiness
//     inverted;
//   * an opacity map that is not the base colour's own alpha is packed into
//     the base colour's alpha channel;
//   * specular / glossiness materials keep their glossiness as roughness and
//     get metallic 0 (the specular colour is dropped).
// Legacy Lambert and Phong are approximated: diffuse becomes base colour,
// metallic is 0, Lambert is fully rough, and Phong's specular exponent n
// becomes a GGX roughness through the Blinn-Phong / Beckmann correspondence
// alpha = sqrt(2 / (n + 2)) (Walter et al., "Microfacet Models for
// Refraction through Rough Surfaces", EGSR 2007, eq. 30), perceptual
// roughness = sqrt(alpha). Every approximation is reported.

#include <algorithm>
#include <cmath>

#include <ufbx.h>

#include "cook/fbx/internal.hpp"

namespace engine::cook::fbx_detail {

namespace {

[[nodiscard]] std::string to_string(const ufbx_string& s) { return {s.data, s.length}; }

} // namespace

std::string_view material_model_name(int shader_type) {
    const auto t = static_cast<ufbx_shader_type>(shader_type);
    switch (t) {
    case UFBX_SHADER_FBX_LAMBERT: return "Lambert";
    case UFBX_SHADER_FBX_PHONG: return "Phong";
    case UFBX_SHADER_OSL_STANDARD_SURFACE: return "OSL Standard Surface";
    case UFBX_SHADER_ARNOLD_STANDARD_SURFACE: return "Arnold Standard Surface";
    case UFBX_SHADER_3DS_MAX_PHYSICAL_MATERIAL: return "3ds Max Physical";
    case UFBX_SHADER_3DS_MAX_PBR_METAL_ROUGH: return "3ds Max PBR (metal/rough)";
    case UFBX_SHADER_3DS_MAX_PBR_SPEC_GLOSS: return "3ds Max PBR (spec/gloss)";
    case UFBX_SHADER_GLTF_MATERIAL: return "3ds Max glTF";
    case UFBX_SHADER_OPENPBR_MATERIAL: return "OpenPBR";
    case UFBX_SHADER_SHADERFX_GRAPH: return "Stingray PBS";
    case UFBX_SHADER_BLENDER_PHONG: return "Blender Principled (via Phong)";
    case UFBX_SHADER_WAVEFRONT_MTL: return "Wavefront MTL";
    default: return "unknown";
    }
}

namespace {

[[nodiscard]] std::string_view model_name(ufbx_shader_type t) { return material_model_name(t); }

[[nodiscard]] bool is_physical(ufbx_shader_type t) {
    switch (t) {
    case UFBX_SHADER_OSL_STANDARD_SURFACE:
    case UFBX_SHADER_ARNOLD_STANDARD_SURFACE:
    case UFBX_SHADER_3DS_MAX_PHYSICAL_MATERIAL:
    case UFBX_SHADER_3DS_MAX_PBR_METAL_ROUGH:
    case UFBX_SHADER_3DS_MAX_PBR_SPEC_GLOSS:
    case UFBX_SHADER_GLTF_MATERIAL:
    case UFBX_SHADER_OPENPBR_MATERIAL:
    case UFBX_SHADER_SHADERFX_GRAPH:
    case UFBX_SHADER_BLENDER_PHONG: return true;
    default: return false;
    }
}

// The map's texture when it is connected and enabled.
[[nodiscard]] const ufbx_texture* tex(const ufbx_material_map& m) {
    return m.texture != nullptr && m.texture_enabled && !m.feature_disabled ? m.texture : nullptr;
}

[[nodiscard]] float real_or(const ufbx_material_map& m, float fallback) {
    return m.has_value ? static_cast<float>(m.value_real) : fallback;
}

[[nodiscard]] float clamp01(double v) { return static_cast<float>(std::clamp(v, 0.0, 1.0)); }

// GGX perceptual roughness for a Blinn-Phong specular exponent (see top).
[[nodiscard]] float roughness_from_exponent(double n) {
    const double alpha = std::sqrt(2.0 / (std::max(n, 0.0) + 2.0));
    return clamp01(std::sqrt(alpha));
}

// What the converter decided, before textures become glTF objects.
struct Plan {
    std::array<float, 3> base{1, 1, 1};
    float                opacity = 1.0F;
    float                metallic = 0.0F;
    float                roughness = 0.5F;
    std::array<float, 3> emissive{0, 0, 0};
    float                transmission = 0.0F;
    const ufbx_texture*  base_tex = nullptr;
    const ufbx_texture*  opacity_tex = nullptr;
    const ufbx_texture*  metal_tex = nullptr;
    const ufbx_texture*  rough_tex = nullptr;
    bool                 rough_is_gloss = false;
    const ufbx_texture*  normal_tex = nullptr;
    const ufbx_texture*  emissive_tex = nullptr;
    const ufbx_texture*  occlusion_tex = nullptr;
    bool                 double_sided = false;
    std::vector<std::string> notes;
};

void plan_physical(const ufbx_material& m, Plan& p) {
    const ufbx_material_pbr_maps& pbr = m.pbr;
    const float base_factor = real_or(pbr.base_factor, 1.0F);
    p.base_tex = tex(pbr.base_color);
    for (int i = 0; i < 3; ++i) {
        const double c = p.base_tex != nullptr ? 1.0 : pbr.base_color.value_vec4.v[i];
        p.base[static_cast<std::size_t>(i)] = clamp01(c * base_factor);
    }
    p.metallic = clamp01(real_or(pbr.metalness, 0.0F));
    p.metal_tex = tex(pbr.metalness);
    if (m.features.roughness_as_glossiness.enabled) {
        p.roughness = clamp01(1.0 - real_or(pbr.glossiness, 0.5F));
        p.rough_tex = tex(pbr.glossiness);
        p.rough_is_gloss = p.rough_tex != nullptr;
    } else {
        p.roughness = clamp01(real_or(pbr.roughness, 0.5F));
        p.rough_tex = tex(pbr.roughness);
    }
    if (m.shader_type == UFBX_SHADER_3DS_MAX_PBR_SPEC_GLOSS) {
        p.metallic = 0.0F;
        p.metal_tex = nullptr;
        p.notes.push_back("specular/glossiness converted to metallic-roughness: glossiness kept as "
                          "inverted roughness, metallic 0, specular colour dropped");
    }
    const float emission_factor = real_or(pbr.emission_factor, 1.0F);
    p.emissive_tex = tex(pbr.emission_color);
    for (int i = 0; i < 3; ++i) {
        p.emissive[static_cast<std::size_t>(i)] =
            static_cast<float>(std::max(0.0, pbr.emission_color.value_vec4.v[i] * emission_factor));
    }
    if (pbr.opacity.has_value) p.opacity = clamp01(pbr.opacity.value_vec4.v[0]);
    p.opacity_tex = tex(pbr.opacity);
    p.normal_tex = tex(pbr.normal_map);
    p.occlusion_tex = tex(pbr.ambient_occlusion);
    if (m.features.transmission.enabled && pbr.transmission_factor.has_value) {
        p.transmission = clamp01(pbr.transmission_factor.value_real);
    }
    if (m.features.coat.enabled && real_or(pbr.coat_factor, 0.0F) > 0.0F) {
        p.notes.push_back("clear coat dropped");
    }
    if (m.features.sheen.enabled && real_or(pbr.sheen_factor, 0.0F) > 0.0F) {
        p.notes.push_back("sheen dropped");
    }
    if (real_or(pbr.subsurface_factor, 0.0F) > 0.0F) p.notes.push_back("subsurface scattering dropped");
    p.double_sided = m.features.double_sided.enabled;
}

void plan_legacy(const ufbx_material& m, Plan& p) {
    const ufbx_material_fbx_maps& f = m.fbx;
    const float diffuse_factor = real_or(f.diffuse_factor, 1.0F);
    p.base_tex = tex(f.diffuse_color);
    for (int i = 0; i < 3; ++i) {
        const double c = p.base_tex != nullptr ? 1.0 : f.diffuse_color.value_vec4.v[i];
        p.base[static_cast<std::size_t>(i)] = clamp01(c * diffuse_factor);
    }
    p.metallic = 0.0F;
    if (m.shader_type == UFBX_SHADER_FBX_PHONG) {
        const double n = f.specular_exponent.has_value ? f.specular_exponent.value_real : 20.0;
        p.roughness = roughness_from_exponent(n);
        p.notes.push_back("Phong approximated: roughness " + std::to_string(p.roughness).substr(0, 4) +
                          " from specular exponent " + std::to_string(static_cast<int>(std::lround(n))) +
                          ", metallic 0, specular colour dropped");
        if (tex(f.specular_exponent) != nullptr || tex(f.specular_color) != nullptr ||
            tex(f.specular_factor) != nullptr) {
            p.notes.push_back("specular / shininess maps dropped (no metallic-roughness equivalent)");
        }
    } else {
        p.roughness = 1.0F;
        p.notes.push_back(std::string(model_name(m.shader_type)) +
                          " approximated: diffuse as base colour, roughness 1, metallic 0");
    }
    const float emission_factor = real_or(f.emission_factor, 1.0F);
    p.emissive_tex = tex(f.emission_color);
    for (int i = 0; i < 3; ++i) {
        p.emissive[static_cast<std::size_t>(i)] =
            static_cast<float>(std::max(0.0, f.emission_color.value_vec4.v[i] * emission_factor));
    }
    // Opacity: the "Opacity" property when written, else 1 - transparency.
    if (const ufbx_prop* op = ufbx_find_prop(&m.props, "Opacity"); op != nullptr) {
        p.opacity = clamp01(op->value_real);
    } else if (f.transparency_factor.has_value && f.transparency_color.has_value) {
        const ufbx_vec4& c = f.transparency_color.value_vec4;
        const double t = f.transparency_factor.value_real * (c.x + c.y + c.z) / 3.0;
        p.opacity = clamp01(1.0 - t);
    }
    p.opacity_tex = tex(f.transparency_color) != nullptr ? tex(f.transparency_color)
                                                          : tex(f.transparency_factor);
    p.normal_tex = tex(f.normal_map);
    if (p.normal_tex == nullptr && tex(f.bump) != nullptr) {
        p.notes.push_back("bump (height) map dropped: glTF needs a normal map");
    }
    if (tex(f.reflection_color) != nullptr || tex(f.reflection_factor) != nullptr) {
        p.notes.push_back("reflection map dropped");
    }
}

// One channel of a decoded image at (x, y) of a w x h target, nearest
// sample (inputs of different sizes are resampled to the largest).
[[nodiscard]] std::uint8_t sample(const Pixels& img, std::uint32_t x, std::uint32_t y,
                                  std::uint32_t w, std::uint32_t h, int channel) {
    const std::uint64_t sx = std::uint64_t{x} * img.width / w;
    const std::uint64_t sy = std::uint64_t{y} * img.height / h;
    return img.rgba[(static_cast<std::size_t>(sy) * img.width + static_cast<std::size_t>(sx)) * 4 +
                    static_cast<std::size_t>(channel)];
}

class Builder {
public:
    Builder(MaterialContext& ctx, std::string material) : ctx_(ctx), material_(std::move(material)) {}

    void note(std::string text) { notes_.push_back(std::move(text)); }
    [[nodiscard]] std::vector<std::string>& notes() { return notes_; }

    // The source of `t`, or nullopt (noted) when unusable.
    const TextureSource* source(const ufbx_texture* t) {
        if (t == nullptr) return nullptr;
        auto s = ctx_.textures.resolve(*t);
        if (!s) {
            note(s.error() + "; the map is dropped");
            return nullptr;
        }
        return *s;
    }

    std::optional<Pixels> decode(const TextureSource& s) {
        auto px = decode_image(s.bytes, ctx_.max_side, ctx_.max_pixels);
        if (!px) {
            note("texture '" + s.label + "' (" + s.format + "): " + px.error().message +
                 "; the map is dropped");
            return std::nullopt;
        }
        return std::move(*px);
    }

    // A glTF texture sampling `t` as it is (reused across materials).
    std::optional<std::size_t> plain(const ufbx_texture* t) {
        if (t == nullptr) return std::nullopt;
        if (const auto hit = ctx_.plain.find(t->typed_id); hit != ctx_.plain.end()) return hit->second;
        const TextureSource* s = source(t);
        if (s == nullptr) return std::nullopt;
        std::optional<std::size_t> image;
        if (s->uri) {
            fastgltf::Image img;
            img.data = fastgltf::sources::URI{0, fastgltf::URI(*s->uri),
                                              s->format == "png" ? fastgltf::MimeType::PNG
                                                                 : fastgltf::MimeType::JPEG};
            img.name = s->label;
            ctx_.asset.images.push_back(std::move(img));
            image = ctx_.asset.images.size() - 1;
        } else if (s->format == "png" || s->format == "jpeg") {
            image = ctx_.glb.add_image(s->bytes,
                                       s->format == "png" ? fastgltf::MimeType::PNG : fastgltf::MimeType::JPEG,
                                       s->label);
        } else if (s->format == "tga" || s->format == "bmp" || s->format == "psd") {
            auto px = decode(*s);
            if (!px) return std::nullopt;
            auto png = encode_png(*px);
            if (!png) return std::nullopt;
            image = ctx_.glb.add_image(*png, fastgltf::MimeType::PNG, s->label);
            note("texture '" + s->label + "' converted from " + s->format + " to PNG");
        } else {
            note("texture '" + s->label + "' is " + s->format +
                 ", which the engine does not load; convert it to PNG (the map is dropped)");
            return std::nullopt;
        }
        const std::size_t index = add_texture(*image, *t, s->label);
        ctx_.plain[t->typed_id] = index;
        return index;
    }

    // A new PNG image built from pixels, as a texture.
    std::optional<std::size_t> packed(const Pixels& px, const ufbx_texture& like, std::string name) {
        auto png = encode_png(px);
        if (!png) {
            note(png.error().message);
            return std::nullopt;
        }
        const std::size_t image = ctx_.glb.add_image(*png, fastgltf::MimeType::PNG, name);
        return add_texture(image, like, std::move(name));
    }

private:
    std::size_t add_texture(std::size_t image, const ufbx_texture& t, std::string name) {
        const bool clamp = t.wrap_u == UFBX_WRAP_CLAMP || t.wrap_v == UFBX_WRAP_CLAMP;
        std::optional<std::size_t>& slot = clamp ? ctx_.sampler_clamp : ctx_.sampler_repeat;
        if (!slot) {
            fastgltf::Sampler s;
            s.magFilter = fastgltf::Filter::Linear;
            s.minFilter = fastgltf::Filter::LinearMipMapLinear;
            s.wrapS = t.wrap_u == UFBX_WRAP_CLAMP ? fastgltf::Wrap::ClampToEdge : fastgltf::Wrap::Repeat;
            s.wrapT = t.wrap_v == UFBX_WRAP_CLAMP ? fastgltf::Wrap::ClampToEdge : fastgltf::Wrap::Repeat;
            ctx_.asset.samplers.push_back(std::move(s));
            slot = ctx_.asset.samplers.size() - 1;
        }
        if (t.has_uv_transform) {
            note("texture '" + to_string(t.name) + "': its UV transform is not converted");
        }
        fastgltf::Texture tx;
        tx.imageIndex = image;
        tx.samplerIndex = *slot;
        tx.name = std::move(name);
        ctx_.asset.textures.push_back(std::move(tx));
        return ctx_.asset.textures.size() - 1;
    }

    MaterialContext&         ctx_;
    std::string              material_;
    std::vector<std::string> notes_;
};

[[nodiscard]] bool same_source(Builder& b, const ufbx_texture* x, const ufbx_texture* y) {
    if (x == nullptr || y == nullptr) return false;
    if (x == y) return true;
    const TextureSource* sx = b.source(x);
    const TextureSource* sy = b.source(y);
    return sx != nullptr && sy != nullptr && sx->bytes == sy->bytes;
}

// Base colour, with an opacity map packed into alpha when it is a separate image.
void build_base(Builder& b, const Plan& p, fastgltf::Material& out) {
    if (p.opacity_tex == nullptr || same_source(b, p.opacity_tex, p.base_tex)) {
        if (auto t = b.plain(p.base_tex)) out.pbrData.baseColorTexture = fastgltf::TextureInfo{*t, 0, {}};
        if (p.opacity_tex != nullptr) out.alphaMode = fastgltf::AlphaMode::Blend;
        return;
    }
    const TextureSource* os = b.source(p.opacity_tex);
    std::optional<Pixels> opacity = os != nullptr ? b.decode(*os) : std::nullopt;
    const TextureSource* bs = b.source(p.base_tex);
    std::optional<Pixels> base = bs != nullptr ? b.decode(*bs) : std::nullopt;
    if (!opacity) {
        if (auto t = b.plain(p.base_tex)) out.pbrData.baseColorTexture = fastgltf::TextureInfo{*t, 0, {}};
        return;
    }
    const std::uint32_t w = std::max(opacity->width, base ? base->width : 0U);
    const std::uint32_t h = std::max(opacity->height, base ? base->height : 0U);
    Pixels px{w, h, std::vector<std::uint8_t>(std::size_t{w} * h * 4, 255)};
    for (std::uint32_t y = 0; y < h; ++y) {
        for (std::uint32_t x = 0; x < w; ++x) {
            std::uint8_t* o = &px.rgba[(std::size_t{y} * w + x) * 4];
            if (base) {
                for (int c = 0; c < 3; ++c) o[c] = sample(*base, x, y, w, h, c);
            }
            o[3] = sample(*opacity, x, y, w, h, 0);
        }
    }
    if (auto t = b.packed(px, *p.opacity_tex, "base_color_opacity")) {
        out.pbrData.baseColorTexture = fastgltf::TextureInfo{*t, 0, {}};
        out.alphaMode = fastgltf::AlphaMode::Blend;
        b.note("opacity map packed into the base colour alpha");
    }
}

// Metallic-roughness: one texture as is when both maps are the same image
// (already glTF-packed), else the maps packed into G / B.
void build_metal_rough(Builder& b, const Plan& p, fastgltf::Material& out) {
    if (p.metal_tex == nullptr && p.rough_tex == nullptr) return;
    if (!p.rough_is_gloss && same_source(b, p.metal_tex, p.rough_tex)) {
        if (auto t = b.plain(p.rough_tex)) {
            out.pbrData.metallicRoughnessTexture = fastgltf::TextureInfo{*t, 0, {}};
            out.pbrData.metallicFactor = 1.0F;
            out.pbrData.roughnessFactor = 1.0F;
            b.note("metalness and roughness share one image; read as glTF-packed (G roughness, B metalness)");
        }
        return;
    }
    std::optional<Pixels> metal;
    std::optional<Pixels> rough;
    if (const TextureSource* s = b.source(p.metal_tex)) metal = b.decode(*s);
    if (const TextureSource* s = b.source(p.rough_tex)) rough = b.decode(*s);
    if (!metal && !rough) return;
    const std::uint32_t w = std::max(metal ? metal->width : 0U, rough ? rough->width : 0U);
    const std::uint32_t h = std::max(metal ? metal->height : 0U, rough ? rough->height : 0U);
    const auto metal_const = static_cast<std::uint8_t>(std::lround(p.metallic * 255.0F));
    const auto rough_const = static_cast<std::uint8_t>(std::lround(p.roughness * 255.0F));
    Pixels px{w, h, std::vector<std::uint8_t>(std::size_t{w} * h * 4, 255)};
    for (std::uint32_t y = 0; y < h; ++y) {
        for (std::uint32_t x = 0; x < w; ++x) {
            std::uint8_t* o = &px.rgba[(std::size_t{y} * w + x) * 4];
            std::uint8_t r = rough ? sample(*rough, x, y, w, h, 0) : rough_const;
            if (rough && p.rough_is_gloss) r = static_cast<std::uint8_t>(255 - r);
            o[1] = r;
            o[2] = metal ? sample(*metal, x, y, w, h, 0) : metal_const;
        }
    }
    const ufbx_texture& like = p.rough_tex != nullptr ? *p.rough_tex : *p.metal_tex;
    if (auto t = b.packed(px, like, "metallic_roughness")) {
        out.pbrData.metallicRoughnessTexture = fastgltf::TextureInfo{*t, 0, {}};
        out.pbrData.metallicFactor = 1.0F;
        out.pbrData.roughnessFactor = 1.0F;
        b.note(std::string(p.rough_is_gloss ? "glossiness (inverted)" : "roughness") +
               (metal ? " and metalness" : "") + " packed into one metallic-roughness texture");
    }
}

} // namespace

std::size_t convert_material(const ufbx_material& m, MaterialContext& ctx) {
    Plan p;
    const bool physical = is_physical(m.shader_type);
    if (physical) {
        plan_physical(m, p);
    } else {
        plan_legacy(m, p);
    }
    const std::string name = to_string(m.name);
    Builder b(ctx, name);
    for (std::string& n : p.notes) b.note(std::move(n));

    fastgltf::Material out;
    out.name = name;
    out.pbrData.baseColorFactor = {p.base[0], p.base[1], p.base[2], p.opacity};
    out.pbrData.metallicFactor = p.metallic;
    out.pbrData.roughnessFactor = p.roughness;
    out.doubleSided = p.double_sided;
    if (p.opacity < 1.0F) out.alphaMode = fastgltf::AlphaMode::Blend;
    build_base(b, p, out);
    build_metal_rough(b, p, out);
    if (auto t = b.plain(p.normal_tex)) {
        fastgltf::NormalTextureInfo n;
        n.textureIndex = *t;
        out.normalTexture = std::move(n);
    }
    if (auto t = b.plain(p.occlusion_tex)) {
        fastgltf::OcclusionTextureInfo o;
        o.textureIndex = *t;
        out.occlusionTexture = std::move(o);
    }
    if (auto t = b.plain(p.emissive_tex)) {
        out.emissiveTexture = fastgltf::TextureInfo{*t, 0, {}};
        if (p.emissive == std::array<float, 3>{0, 0, 0}) p.emissive = {1, 1, 1};
    }
    const float peak = std::max({p.emissive[0], p.emissive[1], p.emissive[2]});
    const float strength = peak > 1.0F ? peak : 1.0F; // KHR_materials_emissive_strength
    out.emissiveFactor = {p.emissive[0] / strength, p.emissive[1] / strength, p.emissive[2] / strength};
    out.emissiveStrength = strength;
    if (p.transmission > 0.0F) {
        auto t = std::make_unique<fastgltf::MaterialTransmission>();
        t->transmissionFactor = p.transmission;
        out.transmission = std::move(t);
    }
    if (out.alphaMode == fastgltf::AlphaMode::Blend) {
        b.note("alpha blended (opacity below 1 or an opacity map); cook with --blend-to-mask for "
               "cut-out foliage");
    }

    FbxMaterialInfo info;
    info.name = name;
    info.model = model_name(m.shader_type);
    info.approximated = !physical || m.shader_type == UFBX_SHADER_3DS_MAX_PBR_SPEC_GLOSS;
    ctx.report.materials.push_back(std::move(info));
    for (const std::string& n : b.notes()) {
        ctx.report.notes.push_back("material '" + name + "': " + n);
    }
    ctx.asset.materials.push_back(std::move(out));
    return ctx.asset.materials.size() - 1;
}

} // namespace engine::cook::fbx_detail
