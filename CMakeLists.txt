# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2027, Charles McDonald
cmake_minimum_required(VERSION 3.16)
cmake_policy(SET CMP0091 NEW)
project(WeatherUnderground VERSION 1.1.0 LANGUAGES CXX)

# Link the C and C++ runtime into the program on MSVC so the Windows archive
# needs no extra DLLs.
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Compiler warning flags. MSVC uses /W3 and /utf-8, GCC and Clang use -Wall -Wextra.
# Source files hold UTF-8 text (for example the degree sign).
function(wu_warning_flags target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W3 /utf-8)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()
endfunction()

# All compiled programs for every system go into bin/<system> at the project
# root: bin/windows, bin/linux or bin/macos.
if(WIN32)
    set(WEATHERUNDERGROUND_PLATFORM "windows")
elseif(APPLE)
    set(WEATHERUNDERGROUND_PLATFORM "macos")
else()
    set(WEATHERUNDERGROUND_PLATFORM "linux")
endif()
set(WEATHERUNDERGROUND_BIN_DIR "${CMAKE_SOURCE_DIR}/bin/${WEATHERUNDERGROUND_PLATFORM}")

set(WEATHERUNDERGROUND_CORE
    src/app.cpp
    src/canvas.cpp
    src/json.cpp
    src/settings.cpp
    src/weather_api.cpp
)

if(WIN32)
    enable_language(RC)
    # Copy the icon next to a small resource script in the build folder so the
    # resource compiler does not need to handle spaces in the source path.
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/resources/weatherunderground.ico" "${CMAKE_BINARY_DIR}/weatherunderground.ico" COPYONLY)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/resources/weatherunderground.rc" "${CMAKE_BINARY_DIR}/weatherunderground.rc" COPYONLY)
    add_executable(WeatherUnderground WIN32
        ${WEATHERUNDERGROUND_CORE}
        src/platform_win32.cpp
        src/net_win32.cpp
        "${CMAKE_BINARY_DIR}/weatherunderground.rc"
    )
    wu_warning_flags(WeatherUnderground)
    if(MINGW)
        target_link_options(WeatherUnderground PRIVATE -municode)
    endif()
    target_link_libraries(WeatherUnderground PRIVATE winhttp shell32 ole32 user32 gdi32)
elseif(APPLE)
    enable_language(OBJCXX)
    set(WEATHERUNDERGROUND_ICNS "${CMAKE_CURRENT_SOURCE_DIR}/resources/weatherunderground.icns")
    set_source_files_properties(${WEATHERUNDERGROUND_ICNS} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
    add_executable(WeatherUnderground MACOSX_BUNDLE
        ${WEATHERUNDERGROUND_CORE}
        src/platform_macos.mm
        ${WEATHERUNDERGROUND_ICNS}
    )
    set_target_properties(WeatherUnderground PROPERTIES
        MACOSX_BUNDLE_ICON_FILE "weatherunderground.icns"
        MACOSX_BUNDLE_BUNDLE_NAME "WeatherUnderground"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.weatherunderground.app"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "1.1"
        OUTPUT_NAME "WeatherUnderground"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in"
        OBJCXX_STANDARD 17
        OBJCXX_STANDARD_REQUIRED ON
    )
    wu_warning_flags(WeatherUnderground)
    set_source_files_properties(src/platform_macos.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_link_libraries(WeatherUnderground PRIVATE "-framework Cocoa" "-framework Foundation" "-framework CoreGraphics")
else()
    find_package(X11 REQUIRED)
    find_package(CURL REQUIRED)
    add_executable(WeatherUnderground
        ${WEATHERUNDERGROUND_CORE}
        src/platform_linux.cpp
    )
    wu_warning_flags(WeatherUnderground)
    target_include_directories(WeatherUnderground PRIVATE ${X11_INCLUDE_DIR})
    target_link_libraries(WeatherUnderground PRIVATE ${X11_LIBRARIES} CURL::libcurl)
endif()

# Put every compiled program in bin/<system> at the project root.
set_target_properties(WeatherUnderground PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${WEATHERUNDERGROUND_BIN_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${WEATHERUNDERGROUND_BIN_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${WEATHERUNDERGROUND_BIN_DIR}"
)

# ---------------------------------------------------------------------------
# Tests (do not change the app). WeatherParseTests runs the JSON reader and the
# weather parsers on saved replies in tests/samples. WeatherLiveCheck asks the
# real Weather Underground page and API endpoints and needs network access.
# ---------------------------------------------------------------------------
option(WEATHERUNDERGROUND_TESTS "Build the parser tests and the live endpoint check" ON)
if(WEATHERUNDERGROUND_TESTS)
    enable_testing()

    add_executable(WeatherParseTests
        src/json.cpp
        src/weather_api.cpp
        tests/test_parse.cpp
        tests/mock_http.cpp
    )
    target_include_directories(WeatherParseTests PRIVATE src tests)
    wu_warning_flags(WeatherParseTests)
    target_compile_definitions(WeatherParseTests PRIVATE
        "WU_SAMPLE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/samples\"")
    set_target_properties(WeatherParseTests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${WEATHERUNDERGROUND_BIN_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${WEATHERUNDERGROUND_BIN_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${WEATHERUNDERGROUND_BIN_DIR}"
    )

    add_executable(WeatherLiveCheck
        src/json.cpp
        src/weather_api.cpp
        tests/test_live.cpp
    )
    target_include_directories(WeatherLiveCheck PRIVATE src tests)
    wu_warning_flags(WeatherLiveCheck)
    if(WIN32)
        target_sources(WeatherLiveCheck PRIVATE src/net_win32.cpp)
        target_link_libraries(WeatherLiveCheck PRIVATE winhttp shell32 ole32)
    elseif(APPLE)
        target_sources(WeatherLiveCheck PRIVATE tests/live_http_nsurl.mm)
        set_source_files_properties(tests/live_http_nsurl.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
        target_link_libraries(WeatherLiveCheck PRIVATE "-framework Foundation")
    else()
        target_sources(WeatherLiveCheck PRIVATE tests/live_http_curl.cpp)
        target_link_libraries(WeatherLiveCheck PRIVATE CURL::libcurl)
    endif()
    set_target_properties(WeatherLiveCheck PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${WEATHERUNDERGROUND_BIN_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${WEATHERUNDERGROUND_BIN_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${WEATHERUNDERGROUND_BIN_DIR}"
    )

    add_test(NAME parse_samples COMMAND WeatherParseTests "${CMAKE_CURRENT_SOURCE_DIR}/tests/samples")
    add_test(NAME live_endpoints COMMAND WeatherLiveCheck)
    set_tests_properties(live_endpoints PROPERTIES LABELS live)
endif()
