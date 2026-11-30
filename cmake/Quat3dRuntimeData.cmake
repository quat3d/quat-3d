# The engine's runtime data (#260): files under a data root's assets/ that the
# engine itself loads at runtime, whatever the game is. A player without them
# runs, but loses the feature (no star field at night, no thunder), so every
# data root a game runs from carries them:
#   - the engine SDK installs them into share/quat3d (its data root,
#     cmake/Quat3dInstall.cmake);
#   - quat_add_game() copies them next to a game's dev executables
#     (cmake/Quat3dGame.cmake);
#   - quat-pack stages them into every game package (engine::pack,
#     src/pack/stage.cpp, which gets this list as a compile definition).
# The engine's own release archives ship the whole assets/ tree.
#
# Paths are relative to the engine source root and to a data root. A file's
# licence or provenance record ships with it (assets/sky/README.md for the
# catalogue; thunder.wav is synthesised by scripts/gen-thunder.py and is the
# engine's own, MIT). Add a file here when the engine starts loading it at
# runtime: the runtime_data_coverage test (scripts/check-runtime-data.py)
# fails when src/app or src/renderer loads an engine asset that is not here.
# tests/pack/stage_test.cpp and the sdk_install test check the list.

# No include_guard(): this only sets a variable, and a variable is scoped to
# the directory (or function) that includes the file. A GLOBAL guard let
# src/pack's include win and left QUAT3D_RUNTIME_DATA empty in the top-level
# Quat3dInstall.cmake and in quat_add_game(), so nothing was installed.

set(QUAT3D_RUNTIME_DATA
    assets/sky/bright_stars.qsc          # R22.2.1 star field (Yale BSC5, cooked)
    assets/sky/README.md                 # its source and licence record
    assets/audio/weather/thunder.wav     # R13.2 lightning thunder
    assets/branding/png/quat-3d-256.png) # #236 default window icon (no game icon)
