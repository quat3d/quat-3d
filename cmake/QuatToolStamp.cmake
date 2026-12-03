# QuatToolStamp.cmake — rebuild what a tool made when the tool changes (#213).
#
# A custom command lists its inputs in DEPENDS, but not the program it runs:
# swap slangc for another build (a version bump, a different install, a
# local setup) and the cooked SPIR-V from the old compiler stays "up to date",
# is tested and shipped. Depending on the executable's path is not enough
# either: an unpacked release archive keeps the archive's (old) timestamps,
# and Slang's compiler lives in libslang next to slangc.
#
# quat_tool_stamp(<out_var> <name> <executable>
#                 [VERSION_ARGS <args>...] [LIBRARIES <glob>...])
#   Sets <out_var> to a stamp file for a custom command's DEPENDS, and
#   <out_var>_TARGET to the target that writes it, which the custom
#   command's own target must depend on (add_dependencies). Every
#   build re-runs a cheap step that writes the tool's fingerprint (SHA-256
#   of the executable and of every file the LIBRARIES globs match, plus the
#   output of `<executable> <VERSION_ARGS>`) into the stamp, and replaces the
#   stamp only when that fingerprint differs. A changed tool therefore
#   rebuilds everything that depends on the stamp, and an unchanged one
#   rebuilds nothing (the stamp keeps its timestamp; Ninja restats it as a
#   byproduct). Relative LIBRARIES globs are relative to the executable's
#   real directory. One stamp per name in the build: asking again for the
#   same name and executable returns the same stamp.
#
# Script mode (what the build step runs):
#   cmake -DTOOL=<exe> -DSTAMP=<file> [-DVERSION_ARGS=<a|b|...>]
#         [-DLIBRARIES=<glob|glob|...>] -P QuatToolStamp.cmake
#   ('|' separates the items: a ';' would split the custom command's argument.)
#
# Installed with the SDK: Quat3dGame.cmake stamps the SDK's slangc the same
# way for a game's material shaders.

if(CMAKE_SCRIPT_MODE_FILE STREQUAL CMAKE_CURRENT_LIST_FILE)
    cmake_minimum_required(VERSION 3.22)
    if(NOT TOOL OR NOT STAMP)
        message(FATAL_ERROR "QuatToolStamp: TOOL and STAMP are required")
    endif()
    if(NOT EXISTS "${TOOL}")
        message(FATAL_ERROR "QuatToolStamp: ${TOOL} does not exist")
    endif()
    string(REPLACE "|" ";" VERSION_ARGS "${VERSION_ARGS}")
    string(REPLACE "|" ";" LIBRARIES "${LIBRARIES}")
    file(REAL_PATH "${TOOL}" tool_real)
    get_filename_component(tool_dir "${tool_real}" DIRECTORY)
    file(SHA256 "${tool_real}" tool_hash)
    set(fingerprint "tool ${TOOL}\nsha256 ${tool_hash}\n")
    set(libraries)
    foreach(pattern IN LISTS LIBRARIES)
        if(NOT IS_ABSOLUTE "${pattern}")
            set(pattern "${tool_dir}/${pattern}")
        endif()
        file(GLOB matches LIST_DIRECTORIES false "${pattern}")
        list(APPEND libraries ${matches})
    endforeach()
    list(REMOVE_DUPLICATES libraries)
    list(SORT libraries)
    foreach(library IN LISTS libraries)
        file(SHA256 "${library}" library_hash)
        get_filename_component(library_name "${library}" NAME)
        string(APPEND fingerprint "library ${library_name} ${library_hash}\n")
    endforeach()
    if(VERSION_ARGS)
        execute_process(COMMAND "${TOOL}" ${VERSION_ARGS}
            RESULT_VARIABLE version_rc OUTPUT_VARIABLE version_out ERROR_VARIABLE version_out)
        if(NOT version_rc EQUAL 0)
            message(FATAL_ERROR "QuatToolStamp: '${TOOL} ${VERSION_ARGS}' failed (${version_rc}): "
                "${version_out}")
        endif()
        string(STRIP "${version_out}" version_out)
        string(APPEND fingerprint "version ${version_out}\n")
    endif()
    # Written next to the stamp, then copied only if different, so an
    # unchanged tool leaves the stamp's timestamp alone.
    file(WRITE "${STAMP}.new" "${fingerprint}")
    file(COPY_FILE "${STAMP}.new" "${STAMP}" ONLY_IF_DIFFERENT)
    file(REMOVE "${STAMP}.new")
    return()
endif()

include_guard(GLOBAL)
set(_QUAT_TOOL_STAMP_SCRIPT "${CMAKE_CURRENT_LIST_FILE}")

function(quat_tool_stamp out_var name executable)
    cmake_parse_arguments(PARSE_ARGV 3 arg "" "" "VERSION_ARGS;LIBRARIES")
    if(arg_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "quat_tool_stamp(${name}): unknown arguments ${arg_UNPARSED_ARGUMENTS}")
    endif()
    if(NOT name MATCHES "^[A-Za-z0-9_]+$")
        message(FATAL_ERROR "quat_tool_stamp: '${name}' must be letters, digits and '_'")
    endif()
    set(stamp "${CMAKE_BINARY_DIR}/tool-stamps/${name}.stamp")
    set(target quat_tool_stamp_${name})
    set(${out_var} "${stamp}" PARENT_SCOPE)
    set(${out_var}_TARGET ${target} PARENT_SCOPE)
    get_property(defined GLOBAL PROPERTY _QUAT_TOOL_STAMP_${name})
    if(defined)
        if(NOT defined STREQUAL "${executable}")
            message(FATAL_ERROR "quat_tool_stamp(${name}): already stamps '${defined}', "
                "not '${executable}'")
        endif()
        return()
    endif()
    set_property(GLOBAL PROPERTY _QUAT_TOOL_STAMP_${name} "${executable}")
    # A custom target is out of date on every build, so the fingerprint is
    # taken every time; the stamp is its byproduct, which Ninja restats after
    # the step: when the script left it untouched, nothing that depends on it
    # runs. The consumer adds the target as a dependency of its own target
    # (<out_var>_TARGET), which orders the step first for every generator.
    list(JOIN arg_VERSION_ARGS "|" version_args)
    list(JOIN arg_LIBRARIES "|" libraries)
    add_custom_target(${target}
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/tool-stamps"
        COMMAND ${CMAKE_COMMAND} "-DTOOL=${executable}" "-DSTAMP=${stamp}"
                "-DVERSION_ARGS=${version_args}" "-DLIBRARIES=${libraries}"
                -P "${_QUAT_TOOL_STAMP_SCRIPT}"
        BYPRODUCTS "${stamp}"
        COMMENT "Fingerprinting ${name} (${executable})"
        VERBATIM)
endfunction()

# quat_slangc_stamp(<out_var> <slangc>): quat_tool_stamp for Slang's compiler.
# The compiler itself is libslang (plus the GLSL modules it loads), next to
# slangc in Slang's release layout: bin/slangc + lib/ on Linux and macOS,
# everything in bin/ on Windows. slang-llvm (CPU targets only, ~100 MB) is
# never loaded for SPIR-V and is not hashed.
function(quat_slangc_stamp out_var slangc)
    quat_tool_stamp(stamp slangc "${slangc}" VERSION_ARGS -v
        LIBRARIES ../lib/libslang.* ../lib/libslang-glslang* ../lib/libslang-glsl-module*
                  slang.dll slang-glslang*.dll slang-glsl-module*.dll)
    set(${out_var} "${stamp}" PARENT_SCOPE)
    set(${out_var}_TARGET "${stamp_TARGET}" PARENT_SCOPE)
endfunction()
