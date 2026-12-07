# engine_tests — GoogleTest suite (ROADMAP S3).
#
# Layout: tests/<module>/*_test.cpp for test cases, tests/support/ for shared
# helpers (ASSERT_OK for std::expected, the surface-less GPU context),
# tests/legacy/ for the run_*_self_test() wrappers being migrated.
# GPU suites are named Gpu*; CTest runs CPU and GPU suites as separate tests
# so a missing device never hides CPU failures.

find_package(GTest CONFIG REQUIRED)

file(GLOB_RECURSE ENGINE_TEST_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp)

# GameBoot (P4) and the module method installer (G17.1) are graphics-free
# application-layer logic: compiled in directly.
add_executable(engine_tests
    test_main.cpp
    support/alloc_probe.cpp
    support/box_path_tracer.cpp # CPU ground truth of the GI tests (#413)
    support/fbx_writer.cpp # ASCII FBX fixtures (#338)
    support/gpu_context.cpp
    support/test_watchdog.cpp      # per-test watchdog (#361)
    support/thread_dump_common.cpp # its thread dump (thread_dump.hpp)
    support/thread_dump_posix.cpp  # one file per platform
    support/thread_dump_windows.cpp
    ${PROJECT_SOURCE_DIR}/src/app/game_boot.cpp
    ${PROJECT_SOURCE_DIR}/src/app/fly_camera_events.cpp # mouse-look routing (#235), SDL events only
    ${PROJECT_SOURCE_DIR}/src/app/app_config.cpp
    ${PROJECT_SOURCE_DIR}/src/app/present_mode.cpp # S11.3 present-mode selection
    ${PROJECT_SOURCE_DIR}/src/app/debug_overlays.cpp # debug overlay toggles and collection (#277)
    ${PROJECT_SOURCE_DIR}/src/app/model_reload.cpp # asset.reload keys (#514)
    ${PROJECT_SOURCE_DIR}/src/app/module_methods.cpp # G17.1 (app layer, remote-only)
    ${PROJECT_SOURCE_DIR}/src/app/pick_requests.cpp # render.pick's queue and deadline (#333)
    ${PROJECT_SOURCE_DIR}/src/app/frame_recorder.cpp # view.record: the recording state machine (#545)
    ${PROJECT_SOURCE_DIR}/src/app/screenshot_capture.cpp # which frame a screenshot is taken from (#510)
    ${ENGINE_TEST_SOURCES})
# SDL3: the fly-look tests (#235) build SDL events and run the camera's event
# handling, without SDL_Init (calls on a null window fail harmlessly).
target_link_libraries(engine_tests PRIVATE SDL3::SDL3)
target_link_libraries(engine_tests PRIVATE
    engine_flags engine_editor_build engine_core engine_input engine_rhi engine_asset engine_asset_db engine_scene
    engine_renderer engine_physics engine_animation engine_terrain engine_nav engine_net
    engine_remote engine_remote_world engine_audio engine_weather engine_water engine_geometry engine_sim engine_script engine_cook
    engine_gltf_io game_world # gltf_io.hpp internals (fastgltf)
    engine_project engine_pack engine_prefab engine_game
    quat_asset_gen
    GTest::gtest)
# Full libktx in this program (engine_cook encodes; the tests decode ASTC
# references through it): engine_asset then links KTX::ktx instead of
# KTX::ktx_read, see the root CMakeLists. The tests also call libktx directly.
set_target_properties(engine_tests PROPERTIES QUAT_KTX_FULL ON)
if(WIN32)
    # The watchdog's thread dump walks stacks with dbghelp (#361). /DEBUG at
    # link time only writes a PDB with the public symbols, so its stacks carry
    # function names without compiling the Release objects with debug info;
    # /OPT:REF,ICF keep the optimisations /DEBUG would otherwise turn off.
    target_link_libraries(engine_tests PRIVATE dbghelp)
    if(MSVC)
        target_link_options(engine_tests PRIVATE /DEBUG /OPT:REF /OPT:ICF)
    endif()
endif()
target_include_directories(engine_tests SYSTEM PRIVATE
    $<TARGET_PROPERTY:KTX::ktx,INTERFACE_INCLUDE_DIRECTORIES>)
target_compile_definitions(engine_tests PRIVATE
    $<TARGET_PROPERTY:KTX::ktx,INTERFACE_COMPILE_DEFINITIONS>)
if(ENGINE_EDITOR)
    # imgui: the ImGui pass test builds its draw data in a private context.
    target_link_libraries(engine_tests PRIVATE engine_editor imgui::imgui)
endif()
target_include_directories(engine_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/src
    ${ENGINE_PUBLIC_INCLUDE})
# Image round trips (stb_image) in the screenshot tests; SYSTEM so MSVC /W4
# does not warn inside stb.
target_include_directories(engine_tests SYSTEM PRIVATE ${Stb_INCLUDE_DIR})
# White-box script VM tests (tests/script/vm_test.cpp) include engine_script's
# private headers, which use sol2 and Lua.
target_link_libraries(engine_tests PRIVATE sol2::sol2 ${LUA_LIBRARIES})
target_include_directories(engine_tests SYSTEM PRIVATE ${LUA_INCLUDE_DIR})
target_compile_definitions(engine_tests PRIVATE SOL_NO_EXCEPTIONS=1 SOL_ALL_SAFETIES_ON=1)
target_compile_definitions(engine_tests PRIVATE
    QUAT_COOKED_SHADER_DIR="${PROJECT_SOURCE_DIR}/cooked/shaders"
    QUAT_SHADER_SOURCE_DIR="${PROJECT_SOURCE_DIR}/assets/shaders"
    # Shipped / vendored assets: the G7 demo scripts, editor fonts, icon table.
    QUAT_PROJECT_ROOT="${PROJECT_SOURCE_DIR}"
    # The built cooker, for the CLI tests (tests/cook/quat_cook_cli_test.cpp).
    QUAT_COOK_EXE="$<TARGET_FILE:quat-cook>")
add_dependencies(engine_tests shaders quat-cook)

# The geometry tests compare generated meshes with golden hashes that must
# hold on every platform; like every test they compile without floating-point
# contraction (engine_flags, root CMakeLists.txt, #101).

add_test(NAME engine_tests_cpu COMMAND engine_tests "--gtest_filter=-Gpu*")
add_test(NAME engine_tests_gpu COMMAND engine_tests "--gtest_filter=Gpu*" --require-gpu)
set_tests_properties(engine_tests_gpu PROPERTIES LABELS gpu)

# GPU smoke subset (label gpu-smoke): what pull-request CI runs on lavapipe
# instead of the whole GPU suite, which the merge queue and master pushes
# still run (docs/DEVELOPMENT.md, "CI"). One or two suites per area, kept
# small: device creation, memory and descriptor buffers; the validation
# layer's message path; the render graph's barriers and transient pool; then
# a suite per pass family: compute skinning, cascaded shadows, the GBuffer,
# deferred lighting, the sky, forward particles, bloom, tonemapping, the
# ImGui overlay, terrain, GPU instance culling, a material shader and the
# whole deferred scene. CI runs it with QUAT_VALIDATION=1, so a validation
# error in any of them fails. A suite added here must stay cheap on lavapipe.
set(ENGINE_GPU_SMOKE_SUITES
    GpuDevicePresent GpuRhi GpuAllocator GpuDescriptorBuffer
    GpuDeviceDebugMessages
    GpuRenderGraph GpuTransientPool
    GpuSkinning GpuCsm GpuGBuffer GpuGBufferVaryings GpuImageViewUsage GpuLighting GpuAtmosphere GpuParticleDraw
    GpuBloom GpuTonemap GpuImGuiPass GpuTerrainPass GpuInstanceCull
    GpuMaterialShader GpuRenderScene GpuWetGBuffer
    GpuSceneIoManifest) # load_scene's asset-manifest wiring (#667); cheap, so PR CI runs it
if(NOT ENGINE_EDITOR)
    list(REMOVE_ITEM ENGINE_GPU_SMOKE_SUITES GpuImGuiPass) # the ImGui pass is editor-only
endif()
# A renamed or removed suite would silently drop out of the filter, so
# configure checks that each one is a TEST / TEST_F suite (a TEST_P suite's
# tests are named <Instantiation>/<Suite>.<Test>, which "<Suite>.*" never
# matches), and engine_tests_gpu_smoke_matches checks at test time that
# every pattern selects at least one test of the built binary.
set(engine_gpu_suites_found "")
foreach(src IN LISTS ENGINE_TEST_SOURCES)
    file(STRINGS "${src}" gpu_test_lines REGEX "^TEST(_F)?\\(Gpu[A-Za-z0-9_]*,")
    foreach(line IN LISTS gpu_test_lines)
        string(REGEX REPLACE "^TEST(_F)?\\((Gpu[A-Za-z0-9_]*),.*" "\\2" suite "${line}")
        list(APPEND engine_gpu_suites_found "${suite}")
    endforeach()
endforeach()
foreach(suite IN LISTS ENGINE_GPU_SMOKE_SUITES)
    if(NOT suite IN_LIST engine_gpu_suites_found)
        message(FATAL_ERROR "ENGINE_GPU_SMOKE_SUITES names ${suite}, but no tests/**/*_test.cpp "
                            "defines a TEST(${suite}, ...) or TEST_F(${suite}, ...) (TEST_P suites "
                            "need their instantiation prefix and are not supported)")
    endif()
endforeach()
list(JOIN ENGINE_GPU_SMOKE_SUITES "," engine_gpu_smoke_suite_arg)
add_test(NAME engine_tests_gpu_smoke_matches
    COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:engine_tests>
            "-DSUITES=${engine_gpu_smoke_suite_arg}"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/gpu_smoke_matches_test.cmake)
list(TRANSFORM ENGINE_GPU_SMOKE_SUITES APPEND ".*")
list(JOIN ENGINE_GPU_SMOKE_SUITES ":" engine_gpu_smoke_filter)
add_test(NAME engine_tests_gpu_smoke
    COMMAND engine_tests "--gtest_filter=${engine_gpu_smoke_filter}" --require-gpu)
set_tests_properties(engine_tests_gpu_smoke PROPERTIES LABELS gpu-smoke)

# Binary-content checks on the executables. GCC/Clang: the symbol table via
# nm. MSVC: release executables carry no COFF symbols (dumpbin /symbols lists
# nothing), so the checked executables write linker maps (root CMakeLists) and
# the checks read those.
#  - game, quat-player-shipping: link the read-only libktx, no Basis / ASTC
#    encoder code.
#  - quat-player-shipping: contains no remote-control code (P4).
if(MSVC)
    add_test(NAME game_has_no_texture_encoder
        COMMAND ${CMAKE_COMMAND} -DMAP=$<TARGET_FILE_DIR:game>/game.map
                -P ${PROJECT_SOURCE_DIR}/cmake/CheckNoTextureEncoder.cmake)
    add_test(NAME quat_player_shipping_has_no_texture_encoder
        COMMAND ${CMAKE_COMMAND}
                -DMAP=$<TARGET_FILE_DIR:quat-player-shipping>/quat-player-shipping.map
                -P ${PROJECT_SOURCE_DIR}/cmake/CheckNoTextureEncoder.cmake)
    add_test(NAME quat_player_shipping_has_no_remote
        COMMAND ${CMAKE_COMMAND}
                -DMAP=$<TARGET_FILE_DIR:quat-player-shipping>/quat-player-shipping.map
                -P ${PROJECT_SOURCE_DIR}/cmake/CheckNoRemoteControl.cmake)
elseif(CMAKE_NM)
    add_test(NAME game_has_no_texture_encoder
        COMMAND ${CMAKE_COMMAND} -DNM=${CMAKE_NM} -DBINARY=$<TARGET_FILE:game>
                -P ${PROJECT_SOURCE_DIR}/cmake/CheckNoTextureEncoder.cmake)
    add_test(NAME quat_player_shipping_has_no_texture_encoder
        COMMAND ${CMAKE_COMMAND} -DNM=${CMAKE_NM} -DBINARY=$<TARGET_FILE:quat-player-shipping>
                -P ${PROJECT_SOURCE_DIR}/cmake/CheckNoTextureEncoder.cmake)
    add_test(NAME quat_player_shipping_has_no_remote
        COMMAND ${CMAKE_COMMAND} -DNM=${CMAKE_NM} -DBINARY=$<TARGET_FILE:quat-player-shipping>
                -P ${PROJECT_SOURCE_DIR}/cmake/CheckNoRemoteControl.cmake)
else()
    message(WARNING "binary-content checks (no texture encoder, no remote control): no nm found; not registered")
endif()

# Registration tables (S9): a file dropped into a registration directory is
# registered without editing a list.
add_test(NAME registration_generator
    COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR}
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/registration_generator
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/registration_generator_test.cmake)

# Cook rules re-run when the tool they run changes (#213): a fixture project
# built twice with the generator of this build, around a changed "compiler".
set(tool_stamp_make_program)
if(CMAKE_MAKE_PROGRAM)
    set(tool_stamp_make_program -DMAKE_PROGRAM=${CMAKE_MAKE_PROGRAM})
endif()
add_test(NAME tool_stamp
    COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR}
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/tool_stamp
            "-DGENERATOR=${CMAKE_GENERATOR}" ${tool_stamp_make_program}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/tool_stamp_test.cmake)

# The cook-time SPIR-V gate (#136) rejects VUID-StandaloneSpirv-None-10684 and
# accepts the fixed module; runs the real quat_spirv_validate_command.
if(ENGINE_VALIDATE_SHADERS)
    get_filename_component(spirv_tools_dir "${SPIRV_VAL_EXECUTABLE}" DIRECTORY)
    find_program(SPIRV_AS_EXECUTABLE spirv-as HINTS ${spirv_tools_dir} REQUIRED)
    add_test(NAME spirv_val_gate
        COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR}
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/spirv_val_gate
                -DSLANGC_EXECUTABLE=${SLANGC_EXECUTABLE}
                -DSPIRV_VAL_EXECUTABLE=${SPIRV_VAL_EXECUTABLE}
                -DSPIRV_AS_EXECUTABLE=${SPIRV_AS_EXECUTABLE}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/spirv_val_gate_test.cmake)
endif()

# The always-on cook check (#630, the spirv_check tool) refuses a file that
# is not SPIR-V, naming it. (It accepts every cooked module: the build runs it
# after each slangc call.) PASS_REGULAR_EXPRESSION, not WILL_FAIL: a tool that
# could not start must not pass.
add_test(NAME spirv_check_refuses_a_text_file
    COMMAND spirv_check ${PROJECT_SOURCE_DIR}/CMakeLists.txt)
set_tests_properties(spirv_check_refuses_a_text_file PROPERTIES
    PASS_REGULAR_EXPRESSION "spirv_check: .*SPIR-V.*CMakeLists.txt")

# The CI capture guards (#166) reject the frames they were written for:
# scripts/check_capture.py against synthetic copies of the reported night
# and twilight renders.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME check_capture_guards
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_capture_test.py)
    # Two game processes over loopback (#507): a host and a client driven
    # through their remote endpoints. A Python driver rather than a GoogleTest:
    # it starts the real `game` twice (startup path and frame loop included),
    # which engine_tests cannot link, and the standard library gives it
    # processes, sockets and JSON on every OS. Skips (77) without a Vulkan
    # device or a display unless QUAT_REQUIRE_GPU=1; its self-test checks the
    # driver itself without a game.
    add_test(NAME net_two_process_e2e
        COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/scripts/net_two_process_e2e.py
                --game $<TARGET_FILE:game> --source-dir ${PROJECT_SOURCE_DIR})
    set_tests_properties(net_two_process_e2e PROPERTIES
        SKIP_RETURN_CODE 77 TIMEOUT 900 LABELS e2e)
    add_test(NAME net_two_process_e2e_self_test
        COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/scripts/net_two_process_e2e.py
                --self-test)
    # A partial re-run finds the artifacts of the jobs it didn't re-run
    # (ci.yml: producer-named downloads, each shard's newest attempt).
    add_test(NAME ci_rerun_artifacts
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/ci_rerun_artifacts_test.py)
    set_tests_properties(ci_rerun_artifacts PROPERTIES SKIP_RETURN_CODE 77)
    add_test(NAME ci_shard_attempts_self_test
        COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/scripts/ci_shard_attempts.py --self-test)
    # Look targets (S10): the schema tests always run; the metric and bless
    # tests need scripts/requirements-looks.txt and skip without it (CI's
    # look-target step runs them with QUAT_LOOKS_REQUIRE_DEPS=1).
    add_test(NAME look_targets
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/look_targets_test.py)
    # Cook stamps record the quat-cook binary, so a model or terrain set cooked
    # by another cooker build is cooked again (#376).
    add_test(NAME fetch_polyhaven_stamps
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/fetch_polyhaven_test.py)
    # The real-GPU runner's cost guard, argument rules and artifact choice
    # (tools/modal/gpu_guard.py); no network, no Modal client.
    add_test(NAME modal_gpu_guard
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/modal_gpu_guard_test.py)
    # CI's real-GPU job: Modal or the lavapipe fallback, and the daily
    # pacing cap (tools/modal/ci_policy.py, gpu_guard.py); no network.
    add_test(NAME modal_ci_policy
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/modal_ci_policy_test.py)
    # ci_gpu.py's failure paths: an error that quotes the credentials reaches
    # neither the log, the summary nor the annotation (#565).
    add_test(NAME modal_ci_gpu
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/modal_ci_gpu_test.py)
    # Who may start a Modal run: lease admission over the app list, the
    # token-bucket pacing, per-app reconciliation, deadlines (admission.py).
    add_test(NAME modal_admission
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/modal_admission_test.py)
    # No workflow lets anyone without write access spend Modal credit
    # (scripts/check-modal-ci.py; the changes job runs it too).
    add_test(NAME modal_ci_isolation
        COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/scripts/check-modal-ci.py
                --root ${PROJECT_SOURCE_DIR})
    add_test(NAME modal_ci_isolation_self_test
        COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/scripts/check-modal-ci.py --self-test)
    # The PPM comparison of CI's determinism and headless checks (S11.3).
    add_test(NAME compare_ppm
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/compare_ppm_test.py)
    # scripts/check-compile.sh compiles each file with its own target's
    # include directories, so a path the target can't resolve fails (#241).
    add_test(NAME check_compile_include_paths
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_compile_test.py)
    # CI's Modal screenshot job: path=modal or the lavapipe fallback for each
    # outcome (L4 ok, budget or pacing cap, Modal error, failed scene).
    add_test(NAME modal_ci_screenshots
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/modal_ci_screenshots_test.py)
    # One scene as a video on the GPU (tools/modal/frame_sequence.py, #455):
    # the scene environment, the ffmpeg encode on fake frames, the CLI against
    # the real cost guard, the shared launch path and the ffmpeg image layer.
    add_test(NAME modal_frame_sequence
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/modal_frame_sequence_test.py)
    # Which screenshot jobs run per MODAL_SCREENSHOTS setting and Modal
    # outcome: ci.yml's real conditions (S11.5 phase B).
    add_test(NAME ci_modal_screenshots_flow
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/ci_modal_screenshots_flow_test.py)
    # Without PyYAML the test can't read ci.yml: reported as skipped.
    set_tests_properties(ci_modal_screenshots_flow PROPERTIES SKIP_RETURN_CODE 77)
    # GPU vs lavapipe screenshot sets, scene by scene (S11.5 phase B).
    # Which renderer drew a screenshot set (look targets and publishing are
    # per renderer: tests/looks/<renderer>/).
    add_test(NAME renderer_id_self_test
        COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/scripts/renderer_id.py --self-test)
    add_test(NAME compare_png_sets_self_test
        COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/scripts/compare_png_sets.py --self-test)
    # ci.yml's Windows jobs: the GPU suite's shards, the required check
    # names and the aggregate job that needs every shard.
    add_test(NAME ci_windows_shards
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/ci_windows_shards_test.py)
    set_tests_properties(ci_windows_shards PROPERTIES SKIP_RETURN_CODE 77) # no PyYAML off CI
    # ci.yml's quat-mcp job off Linux (#520): macOS and Windows, gated on `rust`.
    add_test(NAME ci_rust_platforms
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/ci_rust_platforms_test.py)
    set_tests_properties(ci_rust_platforms PROPERTIES SKIP_RETURN_CODE 77) # no PyYAML off CI
    # Expensive cache restores go through the retrying wrapper (#465): a
    # rate-limited restore reads as a miss.
    add_test(NAME ci_cache_restore_retry
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/ci_cache_restore_retry_test.py)
    set_tests_properties(ci_cache_restore_retry PROPERTIES SKIP_RETURN_CODE 77) # no PyYAML off CI
    # No apt-get in CI without a time limit; a hanging mirror falls back (#470).
    add_test(NAME ci_apt_timeouts
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/ci_apt_timeouts_test.py)
    set_tests_properties(ci_apt_timeouts PROPERTIES SKIP_RETURN_CODE 77) # no PyYAML off CI
    # The CI screenshot rows (scripts/screenshots/*.json, #369): every row
    # file is valid and scripts/screenshot_rows.py selects as documented.
    # Discovers every tests/scripts/screenshot_rows*_test.py, so a test
    # file can be added or deleted without touching this list.
    add_test(NAME screenshot_rows
        COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/scripts
                -p "screenshot_rows*_test.py")
else()
    message(WARNING "check_capture_guards: no Python 3 interpreter; not registered")
endif()

# Every version string matches CMakeLists.txt's project version (#252):
# vcpkg.json, quat-mcp's Cargo.toml / Cargo.lock / plugin.json, the bundled
# sample games' game.json and the find_package(quat3d X.Y) lines in the docs
# and examples (scripts/check-versions.py; docs/RELEASING.md).
if(Python3_Interpreter_FOUND)
    add_test(NAME version_consistency
        COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/scripts/check-versions.py
                --root ${PROJECT_SOURCE_DIR})
    # The committed morph demo asset is the generator's output (#302).
    add_test(NAME morph_bird_asset_current
        COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/scripts/gen-morph-bird.py --check)
    add_test(NAME version_consistency_self_test
        COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/scripts/check-versions.py --self-test)
    # Every engine asset the player loads (src/app, src/renderer) is in
    # QUAT3D_RUNTIME_DATA, so SDK games and packages carry it (#260).
    add_test(NAME runtime_data_coverage
        COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/scripts/check-runtime-data.py
                --root ${PROJECT_SOURCE_DIR})
    add_test(NAME runtime_data_coverage_self_test
        COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/scripts/check-runtime-data.py --self-test)
    # No commercially licensed import (#338, provenance.json "redistributable":
    # false) and no FBX source is ever committed.
    add_test(NAME commercial_assets_guard
        COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/scripts/check-commercial-assets.py
                --root ${PROJECT_SOURCE_DIR})
    add_test(NAME commercial_assets_guard_self_test
        COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/scripts/check-commercial-assets.py --self-test)
endif()

# The quat-3d icon set (#236): every generated size exists and matches the SVG
# it was rendered from (scripts/gen-branding-icons.py --check).
if(Python3_Interpreter_FOUND)
    add_test(NAME branding_icons
        COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/scripts/gen-branding-icons.py --check)
    # The checker itself, on every OS: a non-ASCII path through a cp1252
    # stdout (Windows CI's pipes) must not crash it.
    add_test(NAME exe_icon_check_self_test
        COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/scripts/check-exe-icon.py --self-test)
    # Windows: the executables embed the icon (packaging/windows/quat-3d.rc.in).
    if(WIN32)
        add_test(NAME exe_icon_resource
            COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/scripts/check-exe-icon.py
                    $<TARGET_FILE:game> $<TARGET_FILE:quat-player>
                    $<TARGET_FILE:quat-player-shipping>)
    endif()
endif()
# The editor's desktop install (#236, cmake/QuatDesktop.cmake): the .app with
# AppIcon.icns, the .desktop entry and hicolor icons, or the .exe with its icon.
if(ENGINE_EDITOR AND NOT ENGINE_PACKAGE_BUILD)
    add_test(NAME desktop_install
        COMMAND ${CMAKE_COMMAND} -DBUILD=${CMAKE_BINARY_DIR}
                -DPREFIX=${CMAKE_CURRENT_BINARY_DIR}/desktop_install -DCONFIG=$<CONFIG>
                -DSOURCE_DIR=${PROJECT_SOURCE_DIR} -DPYTHON=${Python3_EXECUTABLE}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/desktop_install_test.cmake)
endif()

# Game packages carry the engine's LICENSE and THIRD_PARTY_NOTICES.md (#122):
# scripts/package-release.sh with a real player (Linux: the layout under test
# runs ldd / patchelf on it). Skipped (77) without patchelf.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_program(QUAT_BASH_FOR_TESTS bash)
    if(QUAT_BASH_FOR_TESTS)
        add_test(NAME package_licences
            COMMAND ${QUAT_BASH_FOR_TESTS} ${PROJECT_SOURCE_DIR}/tests/pack/package_licences_test.sh
                    ${PROJECT_SOURCE_DIR} ${CMAKE_BINARY_DIR} $<TARGET_FILE:quat-player-shipping>)
        set_tests_properties(package_licences PROPERTIES SKIP_RETURN_CODE 77)
        # The changes job's classification (code, render, rust, macos) of a
        # PR's files; bash 4 (mapfile), so Linux only. CI's changes job runs
        # it too.
        add_test(NAME ci_changes_self_test
            COMMAND ${QUAT_BASH_FOR_TESTS} ${PROJECT_SOURCE_DIR}/scripts/ci-changes.sh --self-test)
    endif()
endif()

# Engine SDK guards: install, self-contained public headers, the SDK
# consumer, refusals, layering (ROADMAP P8).
add_subdirectory(sdk)
