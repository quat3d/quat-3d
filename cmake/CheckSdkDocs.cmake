# sdk_docs_check (ROADMAP P8, #189): cmake/Quat3dSdkHeaders.cmake is the
# source of truth for the SDK's header sets, and the docs must match it:
#   - docs/sdk.md's "What is stable" table names exactly the headers each set
#     installs (both directions);
#   - every stable header is covered by the §3.4 table of
#     docs/design/cozy-builder.md (one direction: the design also lists
#     headers that later items add).
# A header added to a list without the docs, or documented without being
# installed, fails here, so the documented contract never drifts from what
# ships.
#
#   cmake -DROOT=<source tree> [-DDOC=<md>] [-DDESIGN=<md>] [-DHEADERS=<cmake list file>] -P CheckSdkDocs.cmake
#
# DOC, DESIGN and HEADERS default to ROOT's docs/sdk.md,
# docs/design/cozy-builder.md and cmake/Quat3dSdkHeaders.cmake (the negative
# test passes fixtures). docs/sdk.md's rows are
#   | **Stable API** | `a/{b, c}.hpp` · `d.hpp` |
#   | **Support** ... | ... |
# Backticked items are header paths; `{x, y}` expands to one path per name;
# anything after the closing backtick (a note in parentheses) is ignored.
cmake_minimum_required(VERSION 3.22)

if(NOT DEFINED DOC)
    set(DOC "${ROOT}/docs/sdk.md")
endif()
if(NOT DEFINED DESIGN)
    set(DESIGN "${ROOT}/docs/design/cozy-builder.md")
endif()
if(NOT DEFINED HEADERS)
    set(HEADERS "${ROOT}/cmake/Quat3dSdkHeaders.cmake")
endif()
include("${HEADERS}")

# The header paths in `text`'s backticked items: `{x, y}` expands to one
# path per name; items that are not paths are skipped.
function(item_paths text out_var)
    set(paths)
    string(REGEX MATCHALL "`[^`]+`" items "${text}")
    foreach(item IN LISTS items)
        string(REGEX REPLACE "^`(.*)`$" "\\1" item "${item}")
        if(NOT item MATCHES "^engine/")
            continue()
        endif()
        if(item MATCHES "^([^{]*)\\{([^}]*)\\}(.*)$")
            set(prefix "${CMAKE_MATCH_1}")
            set(suffix "${CMAKE_MATCH_3}")
            string(REPLACE "," ";" names "${CMAKE_MATCH_2}")
            foreach(name IN LISTS names)
                string(STRIP "${name}" name)
                list(APPEND paths "${prefix}${name}${suffix}")
            endforeach()
        else()
            list(APPEND paths "${item}")
        endif()
    endforeach()
    set(${out_var} "${paths}" PARENT_SCOPE)
endfunction()

# The headers a docs/sdk.md table row documents, sorted.
function(documented_headers row_label out_var)
    file(STRINGS "${DOC}" rows ENCODING UTF-8 REGEX "^\\| \\*\\*${row_label}\\*\\*")
    list(LENGTH rows count)
    if(NOT count EQUAL 1)
        message(FATAL_ERROR "sdk_docs_check: ${DOC} needs exactly one '| **${row_label}** |' row (found ${count})")
    endif()
    item_paths("${rows}" paths)
    list(SORT paths)
    set(${out_var} "${paths}" PARENT_SCOPE)
endfunction()

set(problems)
# compare(<row label> <headers the lists install>)
function(compare row_label)
    set(installed ${ARGN})
    list(SORT installed)
    documented_headers("${row_label}" documented)
    foreach(h IN LISTS installed)
        if(NOT h IN_LIST documented)
            list(APPEND problems "${h} is installed as ${row_label} but missing from the ${row_label} row of ${DOC}")
        endif()
    endforeach()
    foreach(h IN LISTS documented)
        if(NOT h IN_LIST installed)
            list(APPEND problems "${DOC} lists ${h} as ${row_label}, but ${HEADERS} does not install it as such")
        endif()
    endforeach()
    set(problems "${problems}" PARENT_SCOPE)
endfunction()

compare("Stable API" ${QUAT3D_SDK_STABLE_HEADERS} ${QUAT3D_SDK_GENERATED_STABLE_HEADERS})
compare("Support" ${QUAT3D_SDK_SUPPORT_HEADERS})

# The §3.4 "Stable API" table: the rows between its heading and the next
# paragraph. An item may end in `*` (a whole directory).
file(STRINGS "${DESIGN}" design_lines ENCODING UTF-8)
set(in_section FALSE)
set(design_items)
foreach(line IN LISTS design_lines)
    if(line MATCHES "^### 3\\.4 ")
        set(in_section TRUE)
    elseif(in_section AND line MATCHES "^#")
        break()
    elseif(in_section AND line MATCHES "^\\| ")
        item_paths("${line}" row_paths)
        list(APPEND design_items ${row_paths})
    endif()
endforeach()
if(NOT design_items)
    list(APPEND problems "${DESIGN}: no header table found under '### 3.4'")
endif()
foreach(h IN LISTS QUAT3D_SDK_STABLE_HEADERS QUAT3D_SDK_GENERATED_STABLE_HEADERS)
    set(covered FALSE)
    foreach(item IN LISTS design_items)
        if(item MATCHES "\\*$")
            string(REGEX REPLACE "\\*$" "" dir "${item}")
            string(FIND "${h}" "${dir}" at)
            if(at EQUAL 0)
                set(covered TRUE)
            endif()
        elseif(h STREQUAL item)
            set(covered TRUE)
        endif()
    endforeach()
    if(NOT covered)
        list(APPEND problems "${h} is stable API but missing from the §3.4 table of ${DESIGN}")
    endif()
endforeach()

if(problems)
    list(LENGTH problems count)
    string(REPLACE ";" "\n  " text "${problems}")
    message(FATAL_ERROR "sdk_docs_check: ${count} problem(s):\n  ${text}")
endif()
message(STATUS "sdk_docs_check: ${DOC} and the §3.4 table of ${DESIGN} match ${HEADERS}")
