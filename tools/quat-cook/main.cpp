// quat-cook: offline glTF cooker (KTX2/Basis textures, meshoptimizer meshes).
// Usage is documented in docs/DEVELOPMENT.md ("Cooking assets").

#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "engine/cook/fbx_import.hpp"
#include "engine/cook/gltf_cooker.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/cook/terrain_layer.hpp"
#include "engine/cook/terrain_set.hpp"
#include "engine/terrain/texture_set.hpp"

namespace {

constexpr std::string_view k_usage =
    "usage: quat-cook <input.gltf|glb> <output.gltf|glb> [options]\n"
    "  --color-codec etc1s|uastc    codec for non-normal textures (default etc1s)\n"
    "  --normal-codec etc1s|uastc   codec for normal maps (default uastc)\n"
    "  --normal-layout xy|rgb       normal map storage (default xy -> BC5)\n"
    "  --etc1s-quality N            1..255 (default 128)\n"
    "  --uastc-level N              0..4 (default 2)\n"
    "  --uastc-rdo Q                UASTC RDO quality scalar, 0 = off (default 1.0)\n"
    "  --zstd N                     UASTC Zstd level, 0 = off (default 18)\n"
    "  --no-mips  --no-textures\n"
    "  --no-optimize  --no-quantize  --no-compress\n"
    "  --asset-root <dir>           external files the input names must lie in <dir>\n"
    "                               (default: the game project holding the input,\n"
    "                               found by its game.json, else the input's folder)\n"
    "  --position-bits N            1..24 (default 16)\n"
    "  --normal-bits 8|16           (default 8)\n"
    "  --threads N                  encoder threads (default: all cores)\n"
    "  --simplify R                 keep about R (0..1) of each mesh's triangles (default 1)\n"
    "  --simplify-error E           simplifier error bound, relative to the model size\n"
    "                               (default 0.01)\n"
    "  --lods N                     levels of detail per mesh, LOD 0 included, 1..4 (default 1)\n"
    "  --lod-ratio R1,R2,R3         triangle share of levels 1.. (default 0.5,0.25,0.125)\n"
    "  --lod-error E1,E2,E3         error bound of levels 1.., relative to the model size\n"
    "                               (default 0.005,0.01,0.02)\n"
    "  --blend-to-mask C            BLEND materials become MASK with alpha cutoff C\n"
    "\n"
    "usage: quat-cook --terrain-layer <output-dir> --albedo <img> --normal <img>\n"
    "                 [--arm <img> | --roughness <img> --ao <img>] [--height <img>]\n"
    "                 [--normal-dx] [--size N] [--threads N]\n"
    "                 [--albedo-luminance Y] [--max-saturation S]\n"
    "  terrain layer texture set: albedo.ktx2, normal.ktx2, packed.ktx2 (N x N,\n"
    "  power of two, default 1024); --normal-dx for DirectX-convention normal maps;\n"
    "  --albedo-luminance scales the albedo to mean linear luminance Y (0..1),\n"
    "  --max-saturation caps its mean colour's saturation (0..1)\n"
    "usage: quat-cook --terrain-set <folder> [--out <dir>] [--threads N]\n"
    "  a project terrain texture set: finds the folder's albedo / normal / ARM /\n"
    "  roughness / AO / height maps by name (or terrain_set.json \"maps\") and cooks\n"
    "  them like --terrain-layer, with terrain_set.json's size and calibration,\n"
    "  into the folder (or --out), with a cook-stamp when cooked in place\n"
    "usage: quat-cook --terrain-set <folder> --check\n"
    "  prints the set's state (cooked, stale, uncooked, missing); exits 0 when\n"
    "  cooked, 1 when it needs a cook, 2 when there is no such folder\n"
    "usage: quat-cook --terrain-layer-version   prints the terrain layer cook version\n"
    "usage: quat-cook --fbx <input.fbx> <output.glb> [--report <file.json>]\n"
    "                 [--texture-root <dir>] [--max-memory <MiB>]\n"
    "  converts an FBX file to a binary glTF (metres, +Y up); the report (meshes,\n"
    "  skins, clips, materials, every approximation) is printed as JSON, or\n"
    "  written to --report; textures are looked up under --texture-root\n"
    "  (default: the FBX file's folder); --max-memory caps the parser's memory\n"
    "  (default 2048 MiB)\n"
    "usage: quat-cook --fbx-inspect <input.fbx> [--max-memory <MiB>]\n"
    "  prints the report without converting\n";

[[nodiscard]] bool parse_codec(std::string_view s, engine::cook::BasisCodec& out) {
    if (s == "etc1s") out = engine::cook::BasisCodec::etc1s;
    else if (s == "uastc") out = engine::cook::BasisCodec::uastc;
    else return false;
    return true;
}

[[nodiscard]] bool parse_number(const char* s, double& out) {
    char* end = nullptr;
    out = std::strtod(s, &end);
    return end != s && *end == '\0';
}

// "a,b,c" -> levels 1.. of `out` (at most out.size() - 1 values in [lo, hi]).
[[nodiscard]] bool parse_levels(std::string_view s, std::array<float, engine::cook::max_lod_levels>& out,
                                double lo, double hi) {
    std::size_t level = 1;
    while (!s.empty()) {
        const std::size_t comma = s.find(',');
        const std::string item(s.substr(0, comma));
        double v = 0;
        if (level >= out.size() || !parse_number(item.c_str(), v) || v < lo || v > hi) return false;
        out[level++] = static_cast<float>(v);
        s = comma == std::string_view::npos ? std::string_view{} : s.substr(comma + 1);
    }
    return level > 1;
}

[[nodiscard]] int usage_error(std::string_view what) {
    std::fprintf(stderr, "quat-cook: %.*s\n%.*s", static_cast<int>(what.size()), what.data(),
                 static_cast<int>(k_usage.size()), k_usage.data());
    return 2;
}

// quat-cook --terrain-layer <out-dir> ... (R26.2).
[[nodiscard]] int cook_terrain_layer_cli(int argc, char** argv) {
    if (argc < 3) return usage_error("missing output directory");
    engine::cook::TerrainLayerSources src;
    engine::cook::TerrainLayerCookOptions o;
    for (int i = 3; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--normal-dx") {
            src.normal_opengl = false;
            continue;
        }
        if (i + 1 >= argc) return usage_error("missing value: " + std::string(arg));
        const char* value = argv[++i];
        double n = 0;
        if (arg == "--albedo") src.albedo = value;
        else if (arg == "--normal") src.normal = value;
        else if (arg == "--arm") src.arm = value;
        else if (arg == "--roughness") src.roughness = value;
        else if (arg == "--ao") src.occlusion = value;
        else if (arg == "--height") src.height = value;
        else if (!parse_number(value, n) || n < 0) return usage_error("bad number for " + std::string(arg));
        else if (arg == "--size") o.size = static_cast<std::uint32_t>(n);
        else if (arg == "--threads") o.textures.threads = static_cast<std::uint32_t>(n);
        else if (arg == "--albedo-luminance") o.albedo.luminance = static_cast<float>(n);
        else if (arg == "--max-saturation") o.albedo.max_saturation = static_cast<float>(n);
        else return usage_error("unknown option: " + std::string(arg));
    }
    const auto start = std::chrono::steady_clock::now();
    auto stats = engine::cook::cook_terrain_layer(src, argv[2], o);
    if (!stats) {
        std::fprintf(stderr, "%s\n", stats.error().message.c_str());
        return 1;
    }
    const double secs =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("terrain layer -> %s in %.1fs\n  total   %llu -> %llu bytes\n", argv[2], secs,
                static_cast<unsigned long long>(stats->input_bytes),
                static_cast<unsigned long long>(stats->output_bytes));
    return 0;
}

// quat-cook --terrain-set <folder> ... (#295).
[[nodiscard]] int cook_terrain_set_cli(int argc, char** argv) {
    if (argc < 3) return usage_error("missing texture-set folder");
    engine::cook::TerrainSetCookOptions o;
    // --check: print the set's state; exit 0 when cooked, 1 when it needs a
    // cook (uncooked or stale), 2 when there is no such folder.
    if (argc == 4 && std::string_view(argv[3]) == "--check") {
        const auto state = engine::terrain::texture_set_state(argv[2]);
        std::printf("%s\n", std::string(engine::terrain::to_string(state)).c_str());
        if (state == engine::terrain::TextureSetState::missing) return 2;
        return state == engine::terrain::TextureSetState::cooked ? 0 : 1;
    }
    for (int i = 3; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (i + 1 >= argc) return usage_error("missing value: " + std::string(arg));
        const char* value = argv[++i];
        double n = 0;
        if (arg == "--out") o.out_dir = value;
        else if (arg != "--threads") return usage_error("unknown option: " + std::string(arg));
        else if (!parse_number(value, n) || n < 0) return usage_error("bad number for --threads");
        else o.threads = static_cast<std::uint32_t>(n);
    }
    const auto start = std::chrono::steady_clock::now();
    auto stats = engine::cook::cook_terrain_set(argv[2], argv[2], o);
    if (!stats) {
        std::fprintf(stderr, "%s\n", stats.error().message.c_str());
        return 1;
    }
    const double secs =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("terrain set %s in %.1fs\n  total   %llu -> %llu bytes\n", argv[2], secs,
                static_cast<unsigned long long>(stats->input_bytes),
                static_cast<unsigned long long>(stats->output_bytes));
    return 0;
}

// quat-cook --fbx <in> <out> [--report <json>] [--texture-root <dir>] (#338),
// quat-cook --fbx-inspect <in> [--max-memory <MiB>].
[[nodiscard]] int fbx_cli(int argc, char** argv) {
    const bool inspect = std::string_view(argv[1]) == "--fbx-inspect";
    if (argc < (inspect ? 3 : 4)) return usage_error("missing input or output");
    engine::cook::FbxConvertOptions o;
    const char* report_path = nullptr;
    for (int i = inspect ? 3 : 4; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (i + 1 >= argc) return usage_error("missing value: " + std::string(arg));
        if (arg == "--report" && !inspect) {
            report_path = argv[++i];
        } else if (arg == "--texture-root") {
            o.texture_root = argv[++i];
        } else if (arg == "--max-memory") {
            double mib = 0;
            if (!parse_number(argv[++i], mib) || mib < 16 || mib > 65536) {
                return usage_error("--max-memory takes MiB between 16 and 65536");
            }
            o.limits.max_parser_bytes = static_cast<std::uint64_t>(mib) << 20;
        } else {
            return usage_error("unknown option: " + std::string(arg));
        }
    }
    auto report = inspect ? engine::cook::inspect_fbx(argv[2], o) : engine::cook::convert_fbx(argv[2], argv[3], o);
    if (!report) {
        std::fprintf(stderr, "%s\n", report.error().message.c_str());
        return 1;
    }
    const std::string json = engine::cook::fbx_report_json(*report);
    if (report_path == nullptr) {
        std::printf("%s\n", json.c_str());
        return 0;
    }
    std::ofstream out(std::filesystem::path(report_path), std::ios::binary);
    out << json << '\n';
    if (!out.good()) {
        std::fprintf(stderr, "quat-cook: cannot write %s\n", report_path);
        return 1;
    }
    std::printf("%s -> %s (%zu meshes, %zu skins, %zu clips, %zu notes)\n", argv[2], argv[3],
                report->meshes.size(), report->skins.size(), report->clips.size(), report->notes.size());
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--terrain-layer-version") {
        std::printf("%d\n", engine::cook::terrain_layer_cook_version);
        return 0;
    }
    if (argc >= 2 && (std::string_view(argv[1]) == "--fbx" || std::string_view(argv[1]) == "--fbx-inspect")) {
        return fbx_cli(argc, argv);
    }
    if (argc >= 2 && std::string_view(argv[1]) == "--terrain-layer") {
        return cook_terrain_layer_cli(argc, argv);
    }
    if (argc >= 2 && std::string_view(argv[1]) == "--terrain-set") {
        return cook_terrain_set_cli(argc, argv);
    }
    if (argc < 3) return usage_error("missing input or output");
    engine::cook::CookOptions o;
    for (int i = 3; i < argc; ++i) {
        const std::string_view arg = argv[i];
        const bool has_value = i + 1 < argc;
        double n = 0;
        if (arg == "--no-mips") {
            o.textures.mipmaps = false;
        } else if (arg == "--no-textures") {
            o.textures.enabled = false;
        } else if (arg == "--no-optimize") {
            o.meshes.optimize = false;
        } else if (arg == "--no-quantize") {
            o.meshes.quantize = false;
        } else if (arg == "--no-compress") {
            o.meshes.compress = false;
        } else if (arg == "--asset-root" && has_value) {
            o.asset_root = engine::core::path_from_utf8(argv[++i]);
        } else if (!has_value) {
            return usage_error("unknown option or missing value: " + std::string(arg));
        } else if (arg == "--color-codec" || arg == "--normal-codec") {
            auto& codec = arg == "--color-codec" ? o.textures.color_codec : o.textures.normal_codec;
            if (!parse_codec(argv[++i], codec)) return usage_error("bad codec");
        } else if (arg == "--normal-layout") {
            const std::string_view v = argv[++i];
            if (v != "xy" && v != "rgb") return usage_error("bad normal layout");
            o.textures.normal_xy_layout = v == "xy";
        } else if (arg == "--lod-ratio") {
            if (!parse_levels(argv[++i], o.meshes.lod_ratio, 1e-6, 1.0)) {
                return usage_error("--lod-ratio expects up to 3 comma-separated ratios in (0, 1]");
            }
        } else if (arg == "--lod-error") {
            if (!parse_levels(argv[++i], o.meshes.lod_error, 0.0, 1.0)) {
                return usage_error("--lod-error expects up to 3 comma-separated values in [0, 1]");
            }
        } else if (!parse_number(argv[++i], n) || n < 0) {
            return usage_error("bad number for " + std::string(arg));
        } else if (arg == "--etc1s-quality") {
            o.textures.etc1s_quality = static_cast<std::uint32_t>(n);
        } else if (arg == "--uastc-level") {
            o.textures.uastc_level = static_cast<std::uint32_t>(n);
        } else if (arg == "--uastc-rdo") {
            o.textures.uastc_rdo = static_cast<float>(n);
        } else if (arg == "--zstd") {
            o.textures.zstd_level = static_cast<std::uint32_t>(n);
        } else if (arg == "--threads") {
            o.textures.threads = static_cast<std::uint32_t>(n);
        } else if (arg == "--position-bits") {
            o.meshes.position_bits = static_cast<int>(n);
        } else if (arg == "--normal-bits") {
            o.meshes.normal_bits = static_cast<int>(n);
        } else if (arg == "--simplify") {
            if (n <= 0 || n > 1) return usage_error("--simplify expects a ratio in (0, 1]");
            o.meshes.simplify_ratio = static_cast<float>(n);
        } else if (arg == "--simplify-error") {
            if (n > 1) return usage_error("--simplify-error expects a value in [0, 1]");
            o.meshes.simplify_error = static_cast<float>(n);
        } else if (arg == "--lods") {
            if (n < 1 || n > static_cast<double>(engine::cook::max_lod_levels) ||
                n != static_cast<double>(static_cast<int>(n))) {
                return usage_error("--lods expects a whole number in [1, 4]");
            }
            o.meshes.lod_count = static_cast<std::size_t>(n);
        } else if (arg == "--blend-to-mask") {
            if (n > 1) return usage_error("--blend-to-mask expects a cutoff in [0, 1]");
            o.materials.blend_to_mask_cutoff = static_cast<float>(n);
        } else {
            return usage_error("unknown option: " + std::string(arg));
        }
    }

    const auto start = std::chrono::steady_clock::now();
    auto stats = engine::cook::cook_gltf(argv[1], argv[2], o);
    if (!stats) {
        std::fprintf(stderr, "%s\n", stats.error().message.c_str());
        return 1;
    }
    const double secs =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("%s -> %s in %.1fs\n"
                "  total   %llu -> %llu bytes\n"
                "  images  %u encoded, %llu -> %llu bytes\n"
                "  meshes  %u primitives cooked (%u skipped), %llu -> %llu bytes, "
                "%llu -> %llu triangles\n",
                argv[1], argv[2], secs, static_cast<unsigned long long>(stats->input_bytes),
                static_cast<unsigned long long>(stats->output_bytes), stats->images_encoded,
                static_cast<unsigned long long>(stats->image_bytes_before),
                static_cast<unsigned long long>(stats->image_bytes_after), stats->primitives_cooked,
                stats->primitives_skipped, static_cast<unsigned long long>(stats->mesh_bytes_before),
                static_cast<unsigned long long>(stats->mesh_bytes_after),
                static_cast<unsigned long long>(stats->triangles_before),
                static_cast<unsigned long long>(stats->triangles_after));
    if (o.meshes.lod_count > 1) {
        std::printf("  lods   ");
        for (std::size_t l = 0; l < o.meshes.lod_count; ++l) {
            std::printf(" %llu", static_cast<unsigned long long>(stats->lod_triangles[l]));
        }
        std::printf(" triangles\n");
    }
    return 0;
}
