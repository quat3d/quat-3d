#include "app/app_config.hpp"

#include <cstdio>
#include <cstdlib>
#include <string_view>

#include "engine/core/env.hpp"

namespace quat::app {

AppConfig app_config_from_environment() {
    AppConfig config;
    // QUAT_MAX_FRAMES, when set, auto-quits after that many presented frames.
    // Used for headless smoke tests so clean teardown can be verified.
    if (const char* env = std::getenv("QUAT_MAX_FRAMES"); env != nullptr) {
        config.max_frames = std::strtoull(env, nullptr, 10);
    }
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
    // QUAT_SCREENSHOT, combined with QUAT_MAX_FRAMES, writes the final presented
    // frame to the given path as binary PPM — headless visual verification.
    // Read as a path (UTF-16 environment on Windows), not via std::getenv.
    config.screenshot_path = engine::core::env_path("QUAT_SCREENSHOT");
    // QUAT_NO_UI=1 disables the editor shell (deterministic headless renders).
    config.editor_ui = !engine::core::env_flag("QUAT_NO_UI");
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
    return config;
}

} // namespace quat::app
