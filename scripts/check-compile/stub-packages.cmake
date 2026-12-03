# Header-only stand-ins for the vcpkg packages, for scripts/check-compile.sh
# (#241). The script configures the real project with this file as
# CMAKE_PROJECT_INCLUDE_BEFORE, so every engine target exists with its real
# include directories, definitions and flags, and compile_commands.json says
# how CMake compiles each translation unit. The packages below are only
# headers from the clones in QUAT_CHECK_DEPS (docs/DEVELOPMENT.md,
# "Compile-checking without vcpkg"); nothing is linked.
#
# A package missing here fails the check's configure with CMake's usual
# "could not find package" error: add a quat_check_stub_* line.

include_guard(GLOBAL)
if(NOT QUAT_CHECK_DEPS)
    message(FATAL_ERROR "stub-packages.cmake: -DQUAT_CHECK_DEPS=<dependency clones> is required")
endif()
set(_quat_check_stubs "${CMAKE_BINARY_DIR}/check-compile-stubs")
set(_d "${QUAT_CHECK_DEPS}")

# The INTERFACE IMPORTED targets the stand-ins define, with the include
# directories among <dirs> that exist (CMake rejects a missing one). Imported
# include directories are system directories, as vcpkg's are.
function(_quat_check_targets_code out_var targets)
    set(dirs)
    foreach(dir IN LISTS ARGN)
        if(IS_DIRECTORY "${dir}")
            list(APPEND dirs "${dir}")
        endif()
    endforeach()
    set(code "")
    foreach(target IN LISTS targets)
        string(APPEND code "if(NOT TARGET ${target})\n"
            "    add_library(${target} INTERFACE IMPORTED)\n"
            "    set_target_properties(${target} PROPERTIES INTERFACE_INCLUDE_DIRECTORIES \"${dirs}\")\n"
            "endif()\n")
    endforeach()
    set(${out_var} "${code}" PARENT_SCOPE)
endfunction()

# A config package <package> defining <targets> (a ;-list) over <dirs>.
function(quat_check_stub_config package targets)
    _quat_check_targets_code(code "${targets}" ${ARGN})
    file(WRITE "${_quat_check_stubs}/${package}/${package}Config.cmake"
        "${code}set(${package}_FOUND TRUE)\n")
    set(${package}_DIR "${_quat_check_stubs}/${package}" CACHE PATH "check-compile stand-in" FORCE)
endfunction()

# A find module Find<package>.cmake: <targets> over <dirs>, plus <extra>
# (code that sets the result variables the project reads).
function(quat_check_stub_module package targets extra)
    _quat_check_targets_code(code "${targets}" ${ARGN})
    file(WRITE "${_quat_check_stubs}/modules/Find${package}.cmake"
        "${code}${extra}\nset(${package}_FOUND TRUE)\n")
endfunction()

quat_check_stub_config(SDL3 SDL3::SDL3 "${_d}/sdl/include")
quat_check_stub_config(VulkanMemoryAllocator GPUOpen::VulkanMemoryAllocator "${_d}/vma/include")
quat_check_stub_config(nlohmann_json nlohmann_json::nlohmann_json "${_d}/json/include")
quat_check_stub_config(glm glm::glm "${_d}/glm")
quat_check_stub_config(fastgltf fastgltf::fastgltf "${_d}/fastgltf/include")
quat_check_stub_config(simdjson simdjson::simdjson "${_d}/simdjson/include")
quat_check_stub_config(Ktx "KTX::ktx;KTX::ktx_read" "${_d}/ktx/include")
quat_check_stub_config(meshoptimizer meshoptimizer::meshoptimizer "${_d}/meshoptimizer/src")
quat_check_stub_config(EnTT EnTT::EnTT "${_d}/entt/src")
quat_check_stub_config(Jolt Jolt::Jolt "${_d}/jolt")
quat_check_stub_config(recastnavigation
    "RecastNavigation::Recast;RecastNavigation::Detour;RecastNavigation::DetourCrowd"
    "${_d}/recast-inc")
quat_check_stub_config(GameNetworkingSockets GameNetworkingSockets::static "${_d}/gns/include")
quat_check_stub_config(sol2 sol2::sol2 "${_d}/sol2/include")
quat_check_stub_config(GTest "GTest::gtest;GTest::gtest_main" "${_d}/googletest/googletest/include")
quat_check_stub_config(Tracy Tracy::TracyClient "${_d}/tracy/public")
quat_check_stub_config(imgui imgui::imgui
    "${_d}/imgui" "${_d}/imgui/backends" "${_d}/imgui/misc/cpp")
quat_check_stub_config(imguizmo imguizmo::imguizmo "${_d}/imguizmo" "${_d}/imguizmo/src")
# vcpkg installs the node editor's headers both flat and under
# imgui-node-editor/; ine-inc/imgui-node-editor is a link to the clone.
quat_check_stub_config(unofficial-imgui-node-editor unofficial::imgui-node-editor::imgui-node-editor
    "${_d}/imgui-node-editor" "${_d}/ine-inc")

# Module-mode packages (vcpkg's FindStb, CMake's FindLua / FindVulkan /
# FindOpenSSL). Vulkan, OpenSSL and Lua headers may also come from the system.
quat_check_stub_module(Stb "" "set(Stb_INCLUDE_DIR \"${_d}/stb\")")
quat_check_stub_module(Lua "" "set(LUA_INCLUDE_DIR \"${_d}/lua\")\nset(LUA_LIBRARIES \"\")")
quat_check_stub_module(Vulkan Vulkan::Vulkan "set(Vulkan_INCLUDE_DIRS \"\")" "${_d}/vulkan/include")
quat_check_stub_module(OpenSSL OpenSSL::Crypto "")
list(PREPEND CMAKE_MODULE_PATH "${_quat_check_stubs}/modules")

# find_path() results and FetchContent sources the project would download.
set(MINIAUDIO_INCLUDE_DIR "${_d}/miniaudio" CACHE PATH "check-compile stand-in" FORCE)
set(EARCUT_INCLUDE_DIR "${_d}/earcut/include" CACHE PATH "check-compile stand-in" FORCE)
set(FETCHCONTENT_SOURCE_DIR_ACL "${_d}/acl" CACHE PATH "check-compile stand-in" FORCE)
set(FETCHCONTENT_SOURCE_DIR_RTM "${_d}/rtm" CACHE PATH "check-compile stand-in" FORCE)
