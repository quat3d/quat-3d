# desktop_install (#236): `cmake --install --component desktop` lays the
# editor out as a desktop application with the quat-3d icon.
#   cmake -DBUILD=<build dir> -DPREFIX=<scratch> -DCONFIG=<config> -DSOURCE_DIR=<repo>
#         [-DPYTHON=<python3>] -P desktop_install_test.cmake
cmake_policy(VERSION 3.22)
foreach(var BUILD PREFIX SOURCE_DIR)
    if(NOT ${var})
        message(FATAL_ERROR "desktop_install_test.cmake: -D${var}=... is required")
    endif()
endforeach()
if(NOT CONFIG)
    set(CONFIG Release)
endif()

file(REMOVE_RECURSE "${PREFIX}")
execute_process(COMMAND "${CMAKE_COMMAND}" --install "${BUILD}" --prefix "${PREFIX}"
                        --config "${CONFIG}" --component desktop
    RESULT_VARIABLE result OUTPUT_QUIET)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "cmake --install --component desktop failed")
endif()

function(require path)
    if(NOT EXISTS "${PREFIX}/${path}")
        message(FATAL_ERROR "the desktop install lacks ${path}")
    endif()
endfunction()

if(APPLE)
    set(contents quat-3d.app/Contents)
    require(${contents}/MacOS/quat-3d)
    require(${contents}/Info.plist)
    require(${contents}/Resources/AppIcon.icns)
    file(READ "${PREFIX}/${contents}/Resources/AppIcon.icns" magic LIMIT 4)
    if(NOT magic STREQUAL "icns")
        message(FATAL_ERROR "AppIcon.icns is not an icns file")
    endif()
    file(READ "${PREFIX}/${contents}/Info.plist" plist)
    foreach(entry
            "<key>CFBundleIconFile</key>\n    <string>AppIcon</string>"
            "<key>CFBundleIdentifier</key>\n    <string>dev.quat3d.editor</string>"
            "<key>CFBundleExecutable</key>\n    <string>quat-3d</string>"
            "<key>CFBundleName</key>\n    <string>quat-3d</string>"
            "<key>NSHighResolutionCapable</key>\n    <true/>")
        string(FIND "${plist}" "${entry}" at)
        if(at EQUAL -1)
            message(FATAL_ERROR "Info.plist lacks: ${entry}")
        endif()
    endforeach()
    string(FIND "${plist}" "@" at)
    if(NOT at EQUAL -1)
        message(FATAL_ERROR "Info.plist has an unfilled @PLACEHOLDER@")
    endif()
elseif(WIN32)
    require(bin/quat-3d.exe)
    if(PYTHON)
        execute_process(COMMAND "${PYTHON}" -I "${SOURCE_DIR}/scripts/check-exe-icon.py"
                                "${PREFIX}/bin/quat-3d.exe"
            RESULT_VARIABLE result)
        if(NOT result EQUAL 0)
            message(FATAL_ERROR "bin/quat-3d.exe has no icon resource")
        endif()
    endif()
else()
    require(bin/quat-3d)
    require(share/applications/quat-3d.desktop)
    require(share/icons/hicolor/scalable/apps/quat-3d.svg)
    foreach(size 16 24 32 48 64 128 256 512 1024)
        require(share/icons/hicolor/${size}x${size}/apps/quat-3d.png)
    endforeach()
    file(STRINGS "${PREFIX}/share/applications/quat-3d.desktop" lines)
    foreach(line "[Desktop Entry]" "Type=Application" "Name=quat-3d" "Exec=quat-3d" "Icon=quat-3d")
        list(FIND lines "${line}" at)
        if(at EQUAL -1)
            message(FATAL_ERROR "quat-3d.desktop lacks the line ${line}")
        endif()
    endforeach()
endif()
message(STATUS "desktop install in ${PREFIX} is complete")
