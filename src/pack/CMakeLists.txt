# ---------------------------------------------------------------------------
# engine_pack + quat-pack — game packaging (ROADMAP P4): collects the files a
# game references (through the scene codec, glTF and Lua scanners), cooks
# them with quat-cook when available, stages the data root with a manifest,
# and drives scripts/package-release.sh for the per-OS layout. Tool-side only:
# never linked into the game or the player.
# ---------------------------------------------------------------------------
add_library(engine_pack STATIC
    digest.cpp
    lua_refs.cpp
    gltf_refs.cpp
    dependencies.cpp
    import_licence.cpp
    stage.cpp
    pack_cli.cpp
    assets_cli.cpp)
target_link_libraries(engine_pack PUBLIC engine_flags engine_core engine_project engine_scene engine_prefab engine_terrain)
target_link_libraries(engine_pack PRIVATE OpenSSL::Crypto)
target_include_directories(engine_pack PUBLIC ${ENGINE_PUBLIC_INCLUDE})
# The engine runtime data every package carries (#260), from the one list in
# cmake/Quat3dRuntimeData.cmake (engine::pack::engine_runtime_data()).
include(${PROJECT_SOURCE_DIR}/cmake/Quat3dRuntimeData.cmake)
list(JOIN QUAT3D_RUNTIME_DATA "|" quat3d_runtime_data_joined)
set_property(SOURCE stage.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    QUAT_ENGINE_RUNTIME_DATA="${quat3d_runtime_data_joined}")

# quat-assets: migrate a project to asset GUIDs, find an asset's referrers
# (ROADMAP E2.3); a thin entry point over engine::pack::run_assets_cli.
add_executable(quat-assets ${PROJECT_SOURCE_DIR}/tools/quat-assets/main.cpp)
target_link_libraries(quat-assets PRIVATE engine_flags engine_pack)
set_target_properties(quat-assets PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR})

add_executable(quat-pack ${PROJECT_SOURCE_DIR}/tools/quat-pack/main.cpp)
target_link_libraries(quat-pack PRIVATE engine_flags engine_pack)
set_target_properties(quat-pack PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR})
target_compile_definitions(quat-pack PRIVATE QUAT_VERSION="${PROJECT_VERSION}")
# Development builds find the cooked shaders and the layout scripts in the
# source tree; packaged builds take --shaders / --engine-root.
if(NOT ENGINE_PACKAGE_BUILD)
    target_compile_definitions(quat-pack PRIVATE
        QUAT_BUILD_TREE_ROOT="${PROJECT_SOURCE_DIR}"
        QUAT_BUILD_TREE_SHADER_DIR="${PROJECT_SOURCE_DIR}/cooked/shaders")
endif()
