# sdk_consumer_runtime_data (#260): the engine's runtime data (the star
# catalogue and the rest of QUAT3D_RUNTIME_DATA) is in the dev build's data
# root, and the SDK's quat-pack stages it into the game's package data.
#   cmake -DPACK=<quat-pack> -DPROJECT=<game dir> -DOUT=<scratch dir>
#         -DDEV_DATA=<exe dir> -DFILES=<a|b|...> -P runtime_data.cmake
cmake_policy(VERSION 3.22)
foreach(var PACK PROJECT OUT DEV_DATA FILES)
    if(NOT ${var})
        message(FATAL_ERROR "runtime_data.cmake: -D${var}=... is required")
    endif()
endforeach()

string(REPLACE "|" ";" FILES "${FILES}")
foreach(file IN LISTS FILES)
    if(NOT EXISTS "${DEV_DATA}/${file}")
        message(FATAL_ERROR "quat_add_game did not copy the engine runtime data ${file} into ${DEV_DATA}")
    endif()
endforeach()

file(REMOVE_RECURSE "${OUT}")
execute_process(COMMAND "${PACK}" "${PROJECT}" --out "${OUT}" --stage-only --cook off
    OUTPUT_VARIABLE log ERROR_VARIABLE log RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "quat-pack --stage-only failed (${result}):\n${log}")
endif()
string(REGEX MATCH "\\[pack\\] folder ([^\r\n]+)" _ "${log}")
set(staged "${CMAKE_MATCH_1}")
if(NOT staged OR NOT IS_DIRECTORY "${staged}")
    message(FATAL_ERROR "quat-pack did not report its staged folder:\n${log}")
endif()
file(READ "${staged}/manifest.json" manifest)
foreach(file IN LISTS FILES)
    if(NOT EXISTS "${staged}/${file}")
        message(FATAL_ERROR "the package data lacks the engine runtime data ${file}:\n${log}")
    endif()
    string(FIND "${manifest}" "\"${file}\"" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "manifest.json does not list ${file}")
    endif()
endforeach()
message(STATUS "engine runtime data in the dev build and the package: ${FILES}")
