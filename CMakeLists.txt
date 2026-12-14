cmake_minimum_required(VERSION 3.20)

project(XROverlay LANGUAGES CXX)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "XROverlay requires a Windows x64 toolchain")
endif()

option(XROVERLAY_BUILD_TESTS "Build the XROverlay test suite" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(MSVC)
    string(REPLACE "/O2" "/O1" CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE}")
    string(APPEND CMAKE_CXX_FLAGS_RELEASE " /Gy /Gw")
    string(APPEND CMAKE_EXE_LINKER_FLAGS_RELEASE " /OPT:REF /OPT:ICF")
endif()

set(OPENVR_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/openvr")
set(OPENVR_COMMIT "89a78f2224fae83a99334ee87609be92daed17f1")
set(OPENVR_FILES
    "headers/openvr.h|8a60c7fca0541b5819da9b0ecdbaec9cb99a471887b652b62f034b96746b5fa9"
)

foreach(entry IN LISTS OPENVR_FILES)
    string(REPLACE "|" ";" parts "${entry}")
    list(GET parts 0 rel)
    list(GET parts 1 hash)
    if(NOT EXISTS "${OPENVR_DIR}/${rel}")
        message(STATUS "Fetching OpenVR ${rel} @ ${OPENVR_COMMIT}")
        file(DOWNLOAD
            "https://raw.githubusercontent.com/ValveSoftware/openvr/${OPENVR_COMMIT}/${rel}"
            "${OPENVR_DIR}/${rel}"
            EXPECTED_HASH SHA256=${hash}
            TLS_VERIFY ON
            STATUS status)
        list(GET status 0 code)
        if(NOT code EQUAL 0)
            file(REMOVE "${OPENVR_DIR}/${rel}")
            message(FATAL_ERROR "Failed to fetch OpenVR ${rel}: ${status}")
        endif()
    endif()
endforeach()

add_library(openvr_api INTERFACE)
target_include_directories(openvr_api INTERFACE "${OPENVR_DIR}/headers")
target_compile_definitions(openvr_api INTERFACE OPENVR_BUILD_STATIC)

add_library(xroverlay_options INTERFACE)
target_compile_definitions(xroverlay_options INTERFACE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)
if(MSVC)
    target_compile_options(xroverlay_options INTERFACE /W4 /WX /permissive- /utf-8 /Zc:__cplusplus)
    target_link_options(xroverlay_options INTERFACE /WX
        $<$<CONFIG:Debug>:/NODEFAULTLIB:libucrtd.lib ucrtd.lib>
        $<$<NOT:$<CONFIG:Debug>>:/NODEFAULTLIB:libucrt.lib ucrt.lib>)
endif()

add_library(xroverlay_core STATIC
    src/app/app_command_line.cpp
    src/core/core_assets.cpp
    src/core/core_openvr_runtime.cpp
    src/core/core_d3d_context.cpp
    src/core/core_interaction.cpp
    src/core/core_laser_pointer.cpp
    src/core/core_cursor_texture.cpp
    src/core/core_render_target.cpp
    src/desktop/desktop_capture.cpp
    src/desktop/desktop_input.cpp
    src/keyboard/keyboard_controller.cpp
    src/keyboard/keyboard_model.cpp
    src/keyboard/keyboard_key_sound.cpp
    src/keyboard/keyboard_system_keyboard.cpp
    src/panels/panels_config.cpp
    src/ui/ui_localization.cpp
    src/ui/ui_theme_library.cpp
    src/ui/ui_theme_overrides.cpp
    src/media/media_controller.cpp
    src/notify/notify_json.cpp
    src/notify/notify_notification.cpp
    src/notify/notify_notification_server.cpp
    src/notify/notify_toast_queue.cpp
    src/core/core_tracked_devices.cpp
    src/lang/lang_lexer.cpp
    src/lang/lang_parser.cpp
    src/preview/preview_window.cpp
    src/ui/ui_builder.cpp
    src/ui/ui_file_watcher.cpp
    src/ui/ui_format.cpp
    src/ui/ui_layout.cpp
    src/ui/ui_document.cpp
    src/ui/ui_host.cpp
    src/ui/ui_renderer.cpp
)
target_include_directories(xroverlay_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(xroverlay_core PUBLIC openvr_api)
target_link_libraries(xroverlay_core
    PUBLIC d3d11 dxgi
    PRIVATE xroverlay_options d2d1 dwrite d3dcompiler ws2_32 windowsapp shell32 ole32 winmm
)

file(GLOB_RECURSE XROVERLAY_ASSET_FILES CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/assets/*")
list(FILTER XROVERLAY_ASSET_FILES EXCLUDE REGEX "^assets/branding/")
list(SORT XROVERLAY_ASSET_FILES)
set(XROVERLAY_ASSET_INDEX "${CMAKE_BINARY_DIR}/embedded/assets.txt")
set(XROVERLAY_ASSET_RC "${CMAKE_BINARY_DIR}/embedded/assets.rc")
set(asset_id 101)
set(asset_index "")
set(asset_rc "100 RCDATA \"${XROVERLAY_ASSET_INDEX}\"\n")
set(asset_deps "${XROVERLAY_ASSET_INDEX}")
foreach(rel IN LISTS XROVERLAY_ASSET_FILES)
    string(APPEND asset_index "${asset_id}|${rel}\n")
    string(APPEND asset_rc "${asset_id} RCDATA \"${CMAKE_CURRENT_SOURCE_DIR}/${rel}\"\n")
    list(APPEND asset_deps "${CMAKE_CURRENT_SOURCE_DIR}/${rel}")
    math(EXPR asset_id "${asset_id} + 1")
endforeach()
file(CONFIGURE OUTPUT "${XROVERLAY_ASSET_INDEX}" CONTENT "${asset_index}" @ONLY NEWLINE_STYLE UNIX)
file(CONFIGURE OUTPUT "${XROVERLAY_ASSET_RC}" CONTENT "${asset_rc}" @ONLY)
set_source_files_properties("${XROVERLAY_ASSET_RC}" PROPERTIES OBJECT_DEPENDS "${asset_deps}")

add_executable(XROverlay
    src/app_main.cpp
    src/core/core_overlay_manager.cpp
    src/core/core_toast_overlay.cpp
    src/core/core_vr_panel.cpp
    src/app.rc
    "${XROVERLAY_ASSET_RC}"
)
target_compile_definitions(XROverlay PRIVATE $<$<CONFIG:Debug>:XROVERLAY_SOURCE_DIR=L"${CMAKE_CURRENT_SOURCE_DIR}">)
target_link_libraries(XROverlay PRIVATE xroverlay_options xroverlay_core openvr_api)

if(XROVERLAY_BUILD_TESTS)
    enable_testing()

    add_executable(XROverlayTests
        tests/test_main.cpp
        tests/test_support.cpp
        tests/test_math.cpp
        tests/test_logic.cpp
        tests/test_render.cpp
        tests/test_preview.cpp
        tests/test_openvr.cpp
        tests/test_lang.cpp
        tests/test_layout.cpp
        tests/test_ui.cpp
        tests/test_laser.cpp
        tests/test_notify.cpp
        tests/test_panel.cpp
        tests/test_keyboard.cpp
        tests/test_theme.cpp
        tests/test_embed.cpp
    )
    target_compile_definitions(XROverlayTests PRIVATE
        XROVERLAY_PREVIEW_PNG=L"${CMAKE_BINARY_DIR}/test_preview.png"
        XROVERLAY_SOURCE_DIR=L"${CMAKE_CURRENT_SOURCE_DIR}"
        XROVERLAY_EXE=L"$<TARGET_FILE:XROverlay>")
    add_dependencies(XROverlayTests XROverlay)
    target_link_libraries(XROverlayTests PRIVATE xroverlay_options xroverlay_core openvr_api windowscodecs ole32 ws2_32)

    foreach(suite IN ITEMS math cli interaction laser notify toast media tabs i18n panels desktop keyboard theme embed devices render preview openvr lang layout ui uirender host)
        add_test(NAME ${suite} COMMAND XROverlayTests ${suite})
    endforeach()

    find_program(XROVERLAY_POWERSHELL NAMES powershell pwsh)
    if(XROVERLAY_POWERSHELL)
        add_test(NAME null_driver_script
            COMMAND "${XROVERLAY_POWERSHELL}" -NoProfile -NonInteractive -ExecutionPolicy Bypass
                    -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/ToggleNullDriver.Tests.ps1"
                    -Script "${CMAKE_CURRENT_SOURCE_DIR}/scripts/toggle_null_driver.ps1")
    endif()
endif()
