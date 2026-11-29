# Desktop identity of the engine's executables (#236). One icon source,
# assets/branding/quat-3d.svg, rendered by scripts/gen-branding-icons.py into
# assets/branding/png/quat-3d-<size>.png and assets/branding/quat-3d.ico.
#
#  - Windows: the .ico is embedded through a .rc resource in `game` (the
#    editor), `quat-player` and `quat-player-shipping`: Explorer, the taskbar
#    and Alt-Tab show it.
#  - `cmake --install` of an editor build that is not a package build (the
#    installed editor still finds its data in this source tree) installs the
#    editor as a desktop application, install component `desktop` (excluded
#    from a plain `cmake --install`, which makes an SDK prefix:
#    `cmake --install <build> --component desktop`):
#      Linux    bin/quat-3d, share/applications/quat-3d.desktop and
#               share/icons/hicolor/<size>x<size>/apps/quat-3d.png (+ scalable SVG)
#      macOS    quat-3d.app: Contents/MacOS/quat-3d, Contents/Info.plist
#               (CFBundleIconFile, CFBundleIdentifier dev.quat3d.editor,
#               NSHighResolutionCapable) and Contents/Resources/AppIcon.icns
#      Windows  bin/quat-3d.exe (icon embedded) with its DLLs
#  - Release archives get the same from scripts/package-release.sh.
# The runtime window icon (src/app/application.cpp) defaults to the same PNGs.
# Included from src/app/CMakeLists.txt once the executables exist.

set(QUAT_BRANDING_DIR ${PROJECT_SOURCE_DIR}/assets/branding)
set(QUAT_ICON_SIZES 16 24 32 48 64 128 256 512 1024)

if(WIN32)
    set(QUAT_ICON_ICO ${QUAT_BRANDING_DIR}/quat-3d.ico)
    set(quat_icon_rc ${PROJECT_BINARY_DIR}/packaging/quat-3d.rc)
    configure_file(${PROJECT_SOURCE_DIR}/packaging/windows/quat-3d.rc.in ${quat_icon_rc} @ONLY)
    # The resource compiler does not report the .ico as a dependency.
    set_source_files_properties(${quat_icon_rc} PROPERTIES OBJECT_DEPENDS ${QUAT_ICON_ICO})
    foreach(app_target game quat-player quat-player-shipping)
        target_sources(${app_target} PRIVATE ${quat_icon_rc})
    endforeach()
endif()

if(NOT ENGINE_EDITOR OR ENGINE_PACKAGE_BUILD)
    return()
endif()

if(APPLE)
    set(quat_app_contents quat-3d.app/Contents)
    # Info.plist from the template the release packaging fills in.
    file(READ ${PROJECT_SOURCE_DIR}/packaging/macos/Info.plist.in quat_plist)
    set(quat_minos "${CMAKE_OSX_DEPLOYMENT_TARGET}")
    if(NOT quat_minos)
        set(quat_minos 14.0)
    endif()
    foreach(pair "@VERSION@=${PROJECT_VERSION}" "@MINOS@=${quat_minos}" "@NAME@=quat-3d"
                 "@DISPLAY_NAME@=quat-3d" "@EXECUTABLE@=quat-3d" "@BUNDLE_ID@=dev.quat3d.editor")
        string(FIND "${pair}" "=" eq)
        string(SUBSTRING "${pair}" 0 ${eq} key)
        math(EXPR eq "${eq} + 1")
        string(SUBSTRING "${pair}" ${eq} -1 value)
        string(REPLACE "${key}" "${value}" quat_plist "${quat_plist}")
    endforeach()
    string(REPLACE "@ICON_ENTRY@\n"
        "    <key>CFBundleIconFile</key>\n    <string>AppIcon</string>\n"
        quat_plist "${quat_plist}")
    file(CONFIGURE OUTPUT ${PROJECT_BINARY_DIR}/packaging/Info.plist CONTENT "${quat_plist}" @ONLY)

    set(quat_icns ${PROJECT_BINARY_DIR}/packaging/AppIcon.icns)
    set(quat_icon_pngs)
    foreach(size IN LISTS QUAT_ICON_SIZES)
        list(APPEND quat_icon_pngs ${QUAT_BRANDING_DIR}/png/quat-3d-${size}.png)
    endforeach()
    add_custom_command(OUTPUT ${quat_icns}
        COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/make-icns.sh
                ${QUAT_BRANDING_DIR}/png ${quat_icns}
        DEPENDS ${quat_icon_pngs} ${PROJECT_SOURCE_DIR}/scripts/make-icns.sh
        COMMENT "AppIcon.icns from assets/branding/png"
        VERBATIM)
    add_custom_target(quat_app_icon ALL DEPENDS ${quat_icns})

    install(PROGRAMS $<TARGET_FILE:game> DESTINATION ${quat_app_contents}/MacOS
        RENAME quat-3d COMPONENT desktop EXCLUDE_FROM_ALL)
    install(FILES ${PROJECT_BINARY_DIR}/packaging/Info.plist
        DESTINATION ${quat_app_contents} COMPONENT desktop EXCLUDE_FROM_ALL)
    install(FILES ${quat_icns} DESTINATION ${quat_app_contents}/Resources COMPONENT desktop EXCLUDE_FROM_ALL)
elseif(WIN32)
    install(PROGRAMS $<TARGET_FILE:game> DESTINATION bin RENAME quat-3d.exe COMPONENT desktop EXCLUDE_FROM_ALL)
    install(FILES $<TARGET_RUNTIME_DLLS:game> DESTINATION bin COMPONENT desktop EXCLUDE_FROM_ALL)
else()
    install(PROGRAMS $<TARGET_FILE:game> DESTINATION bin RENAME quat-3d COMPONENT desktop EXCLUDE_FROM_ALL)
    set(EXEC quat-3d)
    configure_file(${PROJECT_SOURCE_DIR}/packaging/linux/quat-3d.desktop.in
        ${PROJECT_BINARY_DIR}/packaging/quat-3d.desktop @ONLY)
    install(FILES ${PROJECT_BINARY_DIR}/packaging/quat-3d.desktop
        DESTINATION share/applications COMPONENT desktop EXCLUDE_FROM_ALL)
    foreach(size IN LISTS QUAT_ICON_SIZES)
        install(FILES ${QUAT_BRANDING_DIR}/png/quat-3d-${size}.png
            DESTINATION share/icons/hicolor/${size}x${size}/apps
            RENAME quat-3d.png COMPONENT desktop EXCLUDE_FROM_ALL)
    endforeach()
    install(FILES ${QUAT_BRANDING_DIR}/quat-3d.svg
        DESTINATION share/icons/hicolor/scalable/apps COMPONENT desktop EXCLUDE_FROM_ALL)
endif()
