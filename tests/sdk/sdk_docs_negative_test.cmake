# sdk_docs_check_detects_drift (#189): CheckSdkDocs.cmake fails on docs and a
# header list that disagree (docs/sdk.md in both directions, the §3.4 table
# missing a stable header), and names each header.
#   cmake -DCHECK=<CheckSdkDocs.cmake> -DFIXTURE=<sdk_docs_fixture dir> -P sdk_docs_negative_test.cmake
execute_process(
    COMMAND "${CMAKE_COMMAND}" -DROOT=${FIXTURE} -DDOC=${FIXTURE}/sdk.md -DDESIGN=${FIXTURE}/design.md
            -DHEADERS=${FIXTURE}/headers.cmake
            -P "${CHECK}"
    RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(result EQUAL 0)
    message(FATAL_ERROR "sdk_docs_check passed on the drifted fixture:\n${out}${err}")
endif()
foreach(expected
        "engine/fixture/undocumented.hpp is installed as Stable API but missing"
        "lists engine/fixture/documented_only.hpp as Stable API"
        "engine/fixture/undocumented.hpp is stable API but missing from the §3.4 table"
        "sdk_docs_check: 3 problem(s)")
    string(FIND "${err}" "${expected}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "sdk_docs_check's error lacks '${expected}':\n${err}")
    endif()
endforeach()
message(STATUS "sdk_docs_check refuses the drifted fixture")
