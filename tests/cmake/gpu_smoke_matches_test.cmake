# Every suite in ENGINE_GPU_SMOKE_SUITES (tests/CMakeLists.txt) must select
# at least one test of the built engine_tests: a suite compiled out, renamed
# or parameterised would otherwise make the pull-request GPU smoke run
# quietly smaller. Lists tests only; needs no GPU.
#
#   cmake -DEXE=<engine_tests> -DSUITES=<Suite,Suite,...> -P gpu_smoke_matches_test.cmake
cmake_minimum_required(VERSION 3.22)
if(NOT EXE OR NOT SUITES)
    message(FATAL_ERROR "usage: -DEXE=<engine_tests> -DSUITES=<comma-separated suites>")
endif()
string(REPLACE "," ";" suites "${SUITES}")
set(empty "")
foreach(suite IN LISTS suites)
    execute_process(COMMAND "${EXE}" --gtest_list_tests "--gtest_filter=${suite}.*"
                    OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "${EXE} --gtest_list_tests failed (${rc}): ${err}")
    endif()
    # gtest lists "Suite." then one indented line per test.
    if(NOT out MATCHES "\n  [A-Za-z0-9_]")
        list(APPEND empty "${suite}")
    endif()
endforeach()
if(empty)
    message(FATAL_ERROR "GPU smoke suites that select no test: ${empty} "
                        "(compiled out, renamed, or TEST_P; fix ENGINE_GPU_SMOKE_SUITES)")
endif()
list(LENGTH suites n)
message(STATUS "all ${n} GPU smoke suites select tests")
