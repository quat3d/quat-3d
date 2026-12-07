# ---------------------------------------------------------------------------
# engine_script — Lua gameplay scripting (G7): one sandboxed Lua 5.4 state
# per play session with per-call instruction / memory limits, the Script
# component's runtime, hot reload, and the engine API scripts call (entities,
# components through the codec, physics, input, audio, navigation). Lua and
# sol2 are implementation details (PRIVATE); the public headers are Lua-free.
# sol2 runs without exceptions (the engine builds with -fno-exceptions) and
# with every safety check on.
# ---------------------------------------------------------------------------
add_library(engine_script STATIC
    lua_vm.cpp
    lua_bind.cpp
    lua_json.cpp
    script_api_modules.cpp
    script_source.cpp
    script_runtime.cpp
    script_debug.cpp
    script_breakpoints.cpp
    script_files.cpp
    script_camera.cpp)
target_link_libraries(engine_script PUBLIC engine_flags engine_core engine_input engine_scene engine_physics)
target_link_libraries(engine_script PRIVATE engine_asset_db engine_prefab)
target_link_libraries(engine_script PRIVATE sol2::sol2 quat3d_deps::lua)
# SYSTEM: the vcpkg include directory holds every dependency's headers.
target_include_directories(engine_script SYSTEM PRIVATE ${LUA_INCLUDE_DIR})
target_include_directories(engine_script PUBLIC ${ENGINE_PUBLIC_INCLUDE})
target_compile_definitions(engine_script PRIVATE SOL_NO_EXCEPTIONS=1 SOL_ALL_SAFETIES_ON=1)
# The Lua API groups (ROADMAP S9.7): one file per group in api/, each defining
# engine::script::detail::register_<file stem>(LuaVm&, ApiContext&). The
# group table is generated from the directory: a new group is a new file.
target_include_directories(engine_script PRIVATE ${PROJECT_SOURCE_DIR}/src)
quat_generate_registration(engine_script
    DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/api
    PATTERN   "*.cpp"
    TEMPLATE  ${CMAKE_CURRENT_SOURCE_DIR}/script_api_groups.cpp.in
    OUTPUT    ${CMAKE_CURRENT_BINARY_DIR}/generated/script_api_groups.cpp
    DECLARE   "void register_@NAME@(LuaVm& vm, ApiContext& ctx)"
    CALL      "        groups.push_back(ApiGroup{\"@NAME@\", &register_@NAME@})"
    INCLUDE_DIRECTORIES ${PROJECT_SOURCE_DIR}/src)
