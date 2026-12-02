// Image decode / encode for the FBX converter (#338). FBX packs ship TGA,
// BMP and PSD textures that the engine does not load; the converter decodes
// them (and PNG / JPEG it has to repack) and stores PNG. stb_image and
// stb_image_write are compiled into this translation unit only, with
// STB_*_STATIC, so this wider format set never reaches the runtime's
// PNG/JPEG-only decoder (src/scene/stb_image_impl.cpp) and no symbol clashes
// with the engine's other stb instances. Bytes are untrusted: the header is
// read first and oversized images are refused before any pixel memory is
// allocated.

#include <algorithm>
#include <climits>
#include <cstring>

#include "cook/fbx/internal.hpp"

#if defined(_MSC_VER)
// stb's STATIC functions this TU does not call: MSVC reports C4505 at the end
// of the translation unit, past any push / pop, so it is off for the file.
#pragma warning(disable : 4505)
#endif
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wshadow"
#elif defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_NO_FAILURE_STRINGS
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_TGA
#define STBI_ONLY_BMP
#define STBI_ONLY_PSD
#define STBI_MAX_DIMENSIONS 16384
#include <stb_image.h>
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include <stb_image_write.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace engine::cook::fbx_detail {

namespace {

[[nodiscard]] bool starts_with(std::span<const std::byte> b, std::initializer_list<unsigned> sig) {
    if (b.size() < sig.size()) return false;
    std::size_t i = 0;
    for (unsigned s : sig) {
        if (std::to_integer<unsigned>(b[i++]) != s) return false;
    }
    return true;
}

} // namespace

std::string_view sniff_image(std::span<const std::byte> b, std::string_view ext) noexcept {
    if (starts_with(b, {0x89, 'P', 'N', 'G'})) return "png";
    if (starts_with(b, {0xFF, 0xD8, 0xFF})) return "jpeg";
    if (starts_with(b, {'B', 'M'})) return "bmp";
    if (starts_with(b, {'8', 'B', 'P', 'S'})) return "psd";
    if (starts_with(b, {'D', 'D', 'S', ' '})) return "dds";
    if (starts_with(b, {'I', 'I', 0x2A, 0x00}) || starts_with(b, {'M', 'M', 0x00, 0x2A})) return "tiff";
    if (starts_with(b, {0x76, 0x2F, 0x31, 0x01})) return "exr";
    if (starts_with(b, {0xAB, 'K', 'T', 'X'})) return "ktx2";
    // TGA has no signature; trust the extension (stb validates the header).
    if (ext == "tga") return "tga";
    return "unknown";
}

std::expected<Pixels, core::Error> decode_image(std::span<const std::byte> encoded,
                                                std::uint32_t max_side, std::uint64_t max_pixels) {
    if (encoded.size() > static_cast<std::size_t>(INT_MAX)) return fail("image too large to decode");
    const auto* data = reinterpret_cast<const stbi_uc*>(encoded.data());
    const int len = static_cast<int>(encoded.size());
    int w = 0;
    int h = 0;
    int comp = 0;
    if (stbi_info_from_memory(data, len, &w, &h, &comp) == 0 || w <= 0 || h <= 0) {
        return fail("unreadable image header");
    }
    const auto uw = static_cast<std::uint32_t>(w);
    const auto uh = static_cast<std::uint32_t>(h);
    if (uw > max_side || uh > max_side ||
        static_cast<std::uint64_t>(uw) * uh > max_pixels) {
        return fail("image of " + std::to_string(w) + " x " + std::to_string(h) +
                    " px is over the limit (" + std::to_string(max_side) + " px per side)");
    }
    stbi_uc* pixels = stbi_load_from_memory(data, len, &w, &h, &comp, STBI_rgb_alpha);
    if (pixels == nullptr) return fail("the image does not decode");
    Pixels out;
    out.width = static_cast<std::uint32_t>(w);
    out.height = static_cast<std::uint32_t>(h);
    out.rgba.assign(pixels, pixels + static_cast<std::size_t>(out.width) * out.height * 4);
    stbi_image_free(pixels);
    return out;
}

std::expected<std::vector<std::byte>, core::Error> encode_png(const Pixels& p) {
    if (p.width == 0 || p.height == 0 || p.rgba.size() != std::size_t{p.width} * p.height * 4) {
        return fail("bad image for PNG encoding");
    }
    std::vector<std::byte> out;
    const int ok = stbi_write_png_to_func(
        [](void* ctx, void* bytes, int size) {
            auto* v = static_cast<std::vector<std::byte>*>(ctx);
            const auto* b = static_cast<const std::byte*>(bytes);
            v->insert(v->end(), b, b + size);
        },
        &out, static_cast<int>(p.width), static_cast<int>(p.height), 4, p.rgba.data(),
        static_cast<int>(p.width * 4));
    if (ok == 0) return fail("PNG encoding failed");
    return out;
}

} // namespace engine::cook::fbx_detail
