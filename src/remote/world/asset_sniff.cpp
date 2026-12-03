#include "asset_sniff.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/core/confined_file.hpp"
#include "engine/core/utf8_path.hpp"

namespace engine::remote::world {

namespace {

namespace fs = std::filesystem;
using Json = nlohmann::json;

// Reads up to `max_bytes` from `in` (already positioned).
[[nodiscard]] std::string read_prefix(core::ConfinedFile& in, std::size_t max_bytes) {
    std::string out(max_bytes, '\0');
    std::size_t got = 0;
    while (got < max_bytes) {
        auto n = in.read(std::as_writable_bytes(std::span<char>(out.data() + got, max_bytes - got)));
        if (!n || *n == 0) break;
        got += *n;
    }
    out.resize(got);
    return out;
}

// SAX handler that watches the top level of a JSON document and stops
// (returns false) as soon as its question is answered. `depth` counts the
// open containers: top-level keys arrive at depth 1, the elements of a
// top-level array at depth 2.
class TopLevelSniffer final : public nlohmann::json_sax<Json> {
public:
    enum class Mode : std::uint8_t { scene, gltf };
    explicit TopLevelSniffer(Mode mode) : mode_(mode) {}

    bool complete = false;      // the whole document was seen
    bool scene_settled = false; // the `entities` value was seen
    bool scene = false;
    std::size_t meshes = 0;
    std::size_t animations = 0;
    bool meshes_closed = false;
    bool animations_closed = false;

    bool null() override { return value(false, false); }
    bool boolean(bool /*v*/) override { return value(false, false); }
    bool number_integer(number_integer_t /*v*/) override { return value(false, false); }
    bool number_unsigned(number_unsigned_t /*v*/) override { return value(false, false); }
    bool number_float(number_float_t /*v*/, const string_t& /*s*/) override { return value(false, false); }
    bool string(string_t& /*v*/) override { return value(false, false); }
    bool binary(binary_t& /*v*/) override { return value(false, false); }
    bool start_object(std::size_t /*n*/) override {
        const bool go_on = value(false, true);
        ++depth_;
        return go_on;
    }
    bool start_array(std::size_t /*n*/) override {
        const bool go_on = value(true, true);
        ++depth_;
        return go_on;
    }
    bool key(string_t& k) override {
        if (depth_ == 1) key_ = k;
        return true;
    }
    bool end_object() override {
        --depth_;
        if (depth_ == 0) complete = true;
        return true;
    }
    bool end_array() override {
        --depth_;
        if (depth_ == 1 && counting_ != nullptr) {
            (counting_ == &meshes ? meshes_closed : animations_closed) = true;
            counting_ = nullptr;
            if (meshes_closed && animations_closed) return false; // both known: stop
        }
        return true;
    }
    bool parse_error(std::size_t /*pos*/, const std::string& /*token*/,
                     const nlohmann::detail::exception& /*ex*/) override {
        return false; // a truncated prefix ends here
    }

private:
    // A value (or the start of a container) at the current depth.
    bool value(bool opens_array, bool opens_container) {
        if (depth_ == 0) {
            if (opens_container && !opens_array) return true; // the top-level object
            complete = true; // not an object: neither a scene nor glTF
            return false;
        }
        if (depth_ == 1) {
            if (mode_ == Mode::scene && key_ == "entities") {
                scene = opens_array;
                scene_settled = true;
                return false;
            }
            if (mode_ == Mode::gltf && opens_array && (key_ == "meshes" || key_ == "animations")) {
                counting_ = key_ == "meshes" ? &meshes : &animations;
            }
            return true;
        }
        if (depth_ == 2 && counting_ != nullptr) ++*counting_;
        return true;
    }

    Mode         mode_;
    int          depth_ = 0;
    std::string  key_;
    std::size_t* counting_ = nullptr;
};

void sax(const std::string& text, TopLevelSniffer& sniffer) {
    (void)Json::sax_parse(text.begin(), text.end(), &sniffer);
}

[[nodiscard]] std::string lower_extension(const fs::path& p) {
    std::string ext = core::path_to_utf8(p.extension());
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

// The JSON of a glTF file: a .gltf's prefix, or the prefix of a .glb's JSON
// chunk (binary glTF 2.0: 12-byte header, then an 8-byte chunk header).
[[nodiscard]] std::optional<std::string> gltf_json_prefix(const fs::path& root, std::string_view relative,
                                                          std::size_t max_bytes, std::size_t& bytes_read) {
    auto in = core::open_confined(root, relative);
    if (!in) return std::nullopt;
    if (lower_extension(core::path_from_utf8(relative)) != ".glb") {
        std::string text = read_prefix(*in, max_bytes);
        bytes_read += text.size();
        return text;
    }
    const std::string head = read_prefix(*in, 20);
    if (head.size() != 20) return std::nullopt;
    bytes_read += head.size();
    const auto u32 = [&head](std::size_t at) {
        std::uint32_t v = 0;
        std::memcpy(&v, head.data() + at, sizeof(v)); // little-endian on every target
        return v;
    };
    constexpr std::uint32_t k_magic = 0x46546C67U; // "glTF"
    constexpr std::uint32_t k_json = 0x4E4F534AU;  // "JSON"
    if (u32(0) != k_magic || u32(16) != k_json) return std::nullopt;
    std::string text = read_prefix(*in, std::min<std::size_t>(u32(12), max_bytes));
    bytes_read += text.size();
    return text;
}

} // namespace

std::optional<bool> sniff_scene_json(const fs::path& root, std::string_view relative, std::size_t max_bytes,
                                     std::size_t& bytes_read) {
    auto in = core::open_confined(root, relative);
    if (!in) return std::nullopt;
    const std::string text = read_prefix(*in, max_bytes);
    bytes_read += text.size();
    TopLevelSniffer sniffer(TopLevelSniffer::Mode::scene);
    sax(text, sniffer);
    if (sniffer.scene_settled) return sniffer.scene;
    if (sniffer.complete) return false; // the whole document, no `entities`
    return std::nullopt;
}

std::optional<GltfCounts> sniff_gltf(const fs::path& root, std::string_view relative, std::size_t max_bytes,
                                     std::size_t& bytes_read) {
    const std::optional<std::string> text = gltf_json_prefix(root, relative, max_bytes, bytes_read);
    if (!text) return std::nullopt;
    TopLevelSniffer sniffer(TopLevelSniffer::Mode::gltf);
    sax(*text, sniffer);
    if (!sniffer.complete && !(sniffer.meshes_closed && sniffer.animations_closed)) return std::nullopt;
    return GltfCounts{sniffer.meshes, sniffer.animations};
}

// Rolling dynamic programming over (pattern position, text position):
// O(pattern x text), no backtracking blow-up. `**/` is one token that
// matches zero or more whole folders.
bool glob_match(std::string_view pattern, std::string_view text) {
    const std::size_t n = text.size();
    std::vector<char> prev(n + 1, 0);
    std::vector<char> cur(n + 1, 0);
    std::vector<char> star(n + 1, 0);
    prev[0] = 1;
    std::size_t i = 0;
    while (i < pattern.size()) {
        const char p = pattern[i];
        if (p == '*') {
            const bool deep = i + 1 < pattern.size() && pattern[i + 1] == '*';
            // star[j]: the star consumed text[..j) after prev matched a prefix.
            star[0] = prev[0];
            for (std::size_t j = 1; j <= n; ++j) {
                star[j] = static_cast<char>(prev[j] || (star[j - 1] && (deep || text[j - 1] != '/')));
            }
            if (deep && i + 2 < pattern.size() && pattern[i + 2] == '/') {
                // "**/": the star then a '/', or no folder at all.
                cur[0] = prev[0];
                for (std::size_t j = 1; j <= n; ++j) {
                    cur[j] = static_cast<char>((star[j - 1] && text[j - 1] == '/') || prev[j]);
                }
                i += 3;
            } else {
                cur = star;
                i += deep ? 2 : 1;
            }
        } else {
            cur[0] = 0;
            for (std::size_t j = 1; j <= n; ++j) {
                const char c = text[j - 1];
                cur[j] = static_cast<char>(prev[j - 1] && (p == '?' ? c != '/' : c == p));
            }
            ++i;
        }
        std::swap(prev, cur);
    }
    return prev[n] != 0;
}

} // namespace engine::remote::world
