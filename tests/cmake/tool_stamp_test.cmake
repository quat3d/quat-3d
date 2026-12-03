# tool_stamp (#213): a build step that depends on a tool's stamp
# (cmake/QuatToolStamp.cmake) runs again when the tool's bytes or its
# libraries change, even when their timestamps say otherwise, and an
# unchanged tool rebuilds nothing although the stamp step runs every build.
# The shader cook commands (cmake/CompileShaders.cmake, Quat3dGame.cmake)
# depend on slangc's and spirv-val's stamps this way.
#   cmake -DROOT=<repo> -DWORK=<scratch dir> -DGENERATOR=<generator>
#         [-DMAKE_PROGRAM=<make program>] -P tool_stamp_test.cmake
cmake_minimum_required(VERSION 3.22)
foreach(required ROOT WORK GENERATOR)
    if(NOT ${required})
        message(FATAL_ERROR "tool_stamp: -D${required}= is required")
    endif()
endforeach()
file(REMOVE_RECURSE "${WORK}")
set(src "${WORK}/src")
set(bin "${WORK}/build")
set(tool_dir "${WORK}/tool/bin")
file(MAKE_DIRECTORY "${src}" "${tool_dir}" "${WORK}/tool/lib")

# The "compiler" is only fingerprinted, never run, so any file will do; a
# second stamp runs a real program's version query (cmake --version).
file(WRITE "${tool_dir}/fake-compiler" "compiler v1\n")
file(WRITE "${WORK}/tool/lib/libfake.so" "library v1\n")
file(WRITE "${src}/in.txt" "source\n")
file(WRITE "${src}/cook.cmake" "file(APPEND \"\${LOG}\" \"cook\\n\")\n")
file(WRITE "${src}/CMakeLists.txt" "
cmake_minimum_required(VERSION 3.22)
project(tool_stamp_fixture LANGUAGES NONE)
include(\"${ROOT}/cmake/QuatToolStamp.cmake\")
quat_tool_stamp(fake_stamp fake \"${tool_dir}/fake-compiler\" LIBRARIES ../lib/*.so)
quat_tool_stamp(cmake_stamp cmake \"\${CMAKE_COMMAND}\" VERSION_ARGS --version)
# A second request reuses the step.
quat_tool_stamp(fake_again fake \"${tool_dir}/fake-compiler\")
if(NOT fake_again STREQUAL fake_stamp)
    message(FATAL_ERROR \"a second quat_tool_stamp(fake) gave another stamp\")
endif()
add_custom_command(
    OUTPUT \"\${CMAKE_BINARY_DIR}/out.txt\"
    COMMAND \${CMAKE_COMMAND} -DLOG=\${CMAKE_BINARY_DIR}/cook.log -P \${CMAKE_SOURCE_DIR}/cook.cmake
    COMMAND \${CMAKE_COMMAND} -E touch \${CMAKE_BINARY_DIR}/out.txt
    DEPENDS \${CMAKE_SOURCE_DIR}/in.txt \${fake_stamp} \${cmake_stamp}
    VERBATIM)
add_custom_target(cooked ALL DEPENDS \"\${CMAKE_BINARY_DIR}/out.txt\")
add_dependencies(cooked \${fake_stamp_TARGET} \${cmake_stamp_TARGET})
")

set(make_program)
if(MAKE_PROGRAM)
    set(make_program "-DCMAKE_MAKE_PROGRAM=${MAKE_PROGRAM}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -S "${src}" -B "${bin}" -G "${GENERATOR}" ${make_program}
    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE out)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "tool_stamp: configuring the fixture failed (${rc}):\n${out}")
endif()

# Builds the fixture and checks how many times the cook step has run.
function(build_expecting cooks why)
    execute_process(COMMAND "${CMAKE_COMMAND}" --build "${bin}"
        RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE out)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "tool_stamp: building the fixture failed (${rc}):\n${out}")
    endif()
    set(count 0)
    if(EXISTS "${bin}/cook.log")
        file(STRINGS "${bin}/cook.log" lines)
        list(LENGTH lines count)
    endif()
    if(NOT count EQUAL cooks)
        message(FATAL_ERROR "tool_stamp: ${why}: the cook ran ${count} times, expected ${cooks}\n${out}")
    endif()
endfunction()

build_expecting(1 "first build")
file(READ "${bin}/tool-stamps/fake.stamp" stamp)
if(NOT stamp MATCHES "sha256 [0-9a-f]+\nlibrary libfake.so [0-9a-f]+\n")
    message(FATAL_ERROR "tool_stamp: the stamp lacks the tool's or the library's hash:\n${stamp}")
endif()
file(READ "${bin}/tool-stamps/cmake.stamp" stamp)
if(NOT stamp MATCHES "version cmake version ")
    message(FATAL_ERROR "tool_stamp: the stamp lacks the version output:\n${stamp}")
endif()
build_expecting(1 "an unchanged tool")

# A new compiler whose file is older than what it cooked (an unpacked
# archive keeps its timestamps): touching the output after the swap makes
# the executable's timestamp alone say "up to date".
file(WRITE "${tool_dir}/fake-compiler" "compiler v2\n")
execute_process(COMMAND "${CMAKE_COMMAND}" -E touch "${bin}/out.txt")
build_expecting(2 "a changed tool")
build_expecting(2 "the changed tool, built again")

file(WRITE "${WORK}/tool/lib/libfake.so" "library v2\n")
execute_process(COMMAND "${CMAKE_COMMAND}" -E touch "${bin}/out.txt")
build_expecting(3 "a changed tool library")
