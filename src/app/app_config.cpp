#include "app/app_config.hpp"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "app/capture_settle.hpp"
#include "engine/core/env.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/renderer/post_settings.hpp"

namespace quat::app {

namespace {

// QUAT_SCREENSHOT_SEQUENCE: parsed against QUAT_SCREENSHOT and QUAT_MAX_FRAMES;
// the run is bounded by the sequence's last frame.
void apply_screenshot_sequence(AppConfig& config) {
    const char* range = std::getenv("QUAT_SCREENSHOT_SEQUENCE");
    if (range == nullptr) return;
    if (!config.screenshot_path) {
        config.config_error =
            "QUAT_SCREENSHOT_SEQUENCE needs QUAT_SCREENSHOT=<dir>/frame_%05d.ppm (the file-name "
            "pattern) as well";
        return;
    }
    auto sequence = CaptureSequence::parse(range, *config.screenshot_path);
    if (!sequence) {
        config.config_error = sequence.error().message;
        return;
    }
    // Fail now, not after rendering up to 3600 frames that cannot be written.
    std::error_code ec;
    if (!sequence->directory().empty() && !std::filesystem::is_directory(sequence->directory(), ec)) {
        config.config_error = std::format(
            "QUAT_SCREENSHOT='{}': the directory '{}' does not exist; create it first (the "
            "engine does not)",
            engine::core::path_to_utf8(*config.screenshot_path),
            engine::core::path_to_utf8(sequence->directory()));
        return;
    }
    const std::uint64_t frames = sequence->last() + 1;
    if (config.max_frames != 0 && config.max_frames != frames) {
        config.config_error = std::format(
            "QUAT_MAX_FRAMES={} conflicts with QUAT_SCREENSHOT_SEQUENCE={}: the run ends after the "
            "last frame, so it needs {} (or leave QUAT_MAX_FRAMES unset)",
            config.max_frames, range, frames);
        return;
    }
    config.max_frames = frames;
    config.screenshot_sequence = std::move(*sequence);
}

} // namespace

AppConfig app_config_from_environment() {
    AppConfig config;
    // QUAT_MAX_FRAMES, when set, auto-quits after that many presented frames.
    // Used for headless smoke tests so clean teardown can be verified.
    if (const char* env = std::getenv("QUAT_MAX_FRAMES"); env != nullptr) {
        config.max_frames = std::strtoull(env, nullptr, 10);
    }
    // QUAT_SCREENSHOT, combined with QUAT_MAX_FRAMES, writes the final presented
    // frame to the given path as binary PPM — headless visual verification.
    // Read as a path (UTF-16 environment on Windows), not via std::getenv.
    config.screenshot_path = engine::core::env_path("QUAT_SCREENSHOT");
    // QUAT_SCREENSHOT_SEQUENCE=<first>:<last> turns QUAT_SCREENSHOT into a
    // pattern (out/frame_%05d.ppm) and writes every frame of the range; the
    // run ends after the last (capture_sequence.hpp). Strict: a bad request
    // stops the run (config_error) rather than capture something else.
    apply_screenshot_sequence(config);
    // A bounded run is a capture or a smoke test: fixed 1/60 s frames make it
    // reproducible. QUAT_FIXED_DT overrides (0 = measured frame time).
    if (config.max_frames != 0) config.fixed_dt = 1.0F / 60.0F;
    if (const char* env = std::getenv("QUAT_FIXED_DT"); env != nullptr) {
        char*       end = nullptr;
        const float dt = std::strtof(env, &end);
        if (end == env || *end != '\0' || !(dt >= 0.0F) || dt > 1.0F) {
            std::fprintf(stderr, "[app] QUAT_FIXED_DT='%s': expected seconds in [0, 1]; ignored\n",
                         env);
        } else if (dt == 0.0F) {
            config.fixed_dt.reset();
        } else {
            config.fixed_dt = dt;
        }
    }
    // A capture shows the settled exposure, not the adaptation in progress.
    config.settle_exposure = config.max_frames != 0;
    if (const char* env = std::getenv("QUAT_SETTLE_EXPOSURE"); env != nullptr) {
        const std::string_view v{env};
        if (v == "1") {
            config.settle_exposure = true;
        } else if (v == "0") {
            config.settle_exposure = false;
        } else {
            std::fprintf(stderr, "[app] QUAT_SETTLE_EXPOSURE='%s': expected 0 or 1; ignored\n",
                         env);
        }
    }
    // A capture waits for the asynchronous work it would show (terrain tiles,
    // the vista, texture sets, flipbooks): capture_settle.hpp. Only bounded
    // runs capture, so others never wait.
    config.settle_timeout_s = config.max_frames != 0
                                  ? settle_timeout_from_env(std::getenv("QUAT_SETTLE_TIMEOUT_S"))
                                  : 0.0;
    // QUAT_NO_UI=1 disables the editor shell (deterministic headless renders).
    config.editor_ui = !engine::core::env_flag("QUAT_NO_UI");
    // QUAT_HEADLESS=1: render without a window surface (present_mode.hpp).
    config.headless = engine::core::env_flag("QUAT_HEADLESS");
    // QUAT_FREE_CAMERA=1: debug free-fly view over a game's own camera.
    config.debug_free_camera = engine::core::env_flag("QUAT_FREE_CAMERA");
    // QUAT_WINDOW_SIZE=<w>x<h> sets the initial window size (e.g. 1600x900 for
    // editor screenshots); malformed or out-of-range values keep the default.
    if (const char* env = std::getenv("QUAT_WINDOW_SIZE"); env != nullptr) {
        int w = 0;
        int h = 0;
        if (std::sscanf(env, "%dx%d", &w, &h) == 2 && w >= 320 && h >= 240 && w <= 16384 &&
            h <= 16384) {
            config.window_width = w;
            config.window_height = h;
        }
    }
    config.pipeline_cache_persist = engine::core::env_flag("QUAT_PIPELINE_CACHE", true);
    config.pipeline_cache_dir = engine::core::env_path("QUAT_PIPELINE_CACHE_DIR");
    if (config.pipeline_cache_dir && !config.pipeline_cache_dir->is_absolute()) {
        // A relative directory would follow the working directory from run
        // to run: refuse it rather than scatter caches (or write into a
        // project tree).
        std::fprintf(stderr,
                     "[app] QUAT_PIPELINE_CACHE_DIR='%s': expected an absolute directory; "
                     "the pipeline cache is not kept on disk this run\n",
                     engine::core::path_to_utf8(*config.pipeline_cache_dir).c_str());
        config.pipeline_cache_dir.reset();
        config.pipeline_cache_persist = false;
    }
    if (const char* env = std::getenv("QUAT_GPU_TIMEOUT_MS"); env != nullptr) {
        config.gpu_timeout_ns = parse_gpu_timeout_ms(env);
        if (!config.gpu_timeout_ns) {
            std::fprintf(stderr,
                         "[warn] QUAT_GPU_TIMEOUT_MS=%s ignored: expected milliseconds from "
                         "100 to 3600000\n",
                         env);
        }
    }
    if (const char* env = std::getenv("QUAT_TONEMAP"); env != nullptr && *env != '\0') {
        config.tonemap_override = parse_tonemap_override(env);
        if (!config.tonemap_override) {
            std::fprintf(stderr,
                         "[warn] QUAT_TONEMAP=%s ignored: expected aces, agx or neutral\n", env);
        }
    }
    return config;
}

std::optional<int> parse_tonemap_override(const char* text) {
    if (text == nullptr) return std::nullopt;
    std::string v{text};
    for (char& c : v) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (v == "aces") return static_cast<int>(engine::renderer::TonemapOperator::aces);
    if (v == "agx") return static_cast<int>(engine::renderer::TonemapOperator::agx);
    if (v == "neutral" || v == "pbr_neutral") {
        return static_cast<int>(engine::renderer::TonemapOperator::pbr_neutral);
    }
    return std::nullopt;
}

std::optional<std::uint64_t> parse_gpu_timeout_ms(const char* text) {
    constexpr std::uint64_t k_min_ms = 100;
    constexpr std::uint64_t k_max_ms = 3'600'000;
    if (text == nullptr || *text == '\0') return std::nullopt;
    std::uint64_t ms = 0;
    for (const char* c = text; *c != '\0'; ++c) {
        if (*c < '0' || *c > '9') return std::nullopt;
        ms = ms * 10 + static_cast<std::uint64_t>(*c - '0');
        if (ms > k_max_ms) return std::nullopt;
    }
    if (ms < k_min_ms) return std::nullopt;
    return ms * 1'000'000ULL;
}

} // namespace quat::app
