cmake_minimum_required(VERSION 3.25)

project(SideQuest VERSION 0.4.0 LANGUAGES CXX)

if(NOT WIN32 OR NOT MSVC)
  message(FATAL_ERROR "SideQuest is a Windows application and is built with MSVC.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(SIDEQUEST_WERROR "Treat compiler warnings as errors" ON)
option(SIDEQUEST_SANITIZE "Build with AddressSanitizer" OFF)
option(SIDEQUEST_BUILD_TESTS "Build the unit tests" ON)

# The C++ runtime is linked into the exe (/MT), so sidequest.exe runs on a PC without the
# "Visual C++ Redistributable" installed. Applies to every target, GoogleTest included. The ASan
# build keeps the DLL runtime (/MD), which AddressSanitizer is built around.
if(NOT SIDEQUEST_SANITIZE)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

if(SIDEQUEST_SANITIZE)
  # Every target, GoogleTest included: MSVC refuses to link ASan and non-ASan code together.
  add_compile_options(/fsanitize=address /Zi)
  # Debug builds turn on /RTC1 (run-time checks), which cannot be combined with ASan.
  string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
endif()

# Settings shared by every target in this project (but not by GoogleTest).
add_library(sidequest_options INTERFACE)
target_compile_options(sidequest_options INTERFACE
  /W4            # high warning level
  /permissive-   # standard-conforming C++ only
  /utf-8         # source files and string literals are UTF-8
  /Zc:__cplusplus
)
target_compile_definitions(sidequest_options INTERFACE
  UNICODE _UNICODE      # Windows API: use the wide-character (UTF-16) functions
  WIN32_LEAN_AND_MEAN   # leave rarely used parts out of <windows.h>
  NOMINMAX              # stop <windows.h> from defining min() and max() macros
)
if(SIDEQUEST_WERROR)
  target_compile_options(sidequest_options INTERFACE /WX)
endif()

include(cmake/webview2.cmake)
include(cmake/nlohmann_json.cmake)

# Everything except the entry point lives in this library, so the tests can link against it.
add_library(sidequest_core
  src/sidequest/geometry.cpp
  src/sidequest/youtube_link.cpp
  src/sidequest/command_line.cpp
  src/sidequest/player_snapshot.cpp
  src/sidequest/win/extensions.cpp
  src/sidequest/hotkey.cpp
  src/sidequest/settings.cpp
  src/sidequest/win/theme.cpp
  src/sidequest/win/settings_file.cpp
  src/sidequest/win/hover_bar.cpp
  src/sidequest/win/settings_window.cpp
  src/sidequest/win/tray_icon.cpp
  src/sidequest/win/autostart.cpp
  src/sidequest/win/single_instance.cpp
  src/sidequest/win/web_player.cpp
  src/sidequest/win/overlay_window.cpp
)
target_include_directories(sidequest_core PUBLIC src)
# ole32: COM (WebView2). shell32: command line, known folders. dwmapi: corners, border colour.
# advapi32: registry (theme). uxtheme: dark buttons.
target_link_libraries(sidequest_core PUBLIC sidequest_options webview2 user32 gdi32 ole32 shell32 dwmapi advapi32 uxtheme)
target_link_libraries(sidequest_core PRIVATE nlohmann_json::nlohmann_json)
# The version from project() above, shown in the Settings window (one place to change it).
target_compile_definitions(sidequest_core PRIVATE SIDEQUEST_VERSION="${PROJECT_VERSION}")

# The exe's resources: icon and version info. configure_file fills in the version and the icon's
# full path (forward slashes, which the resource compiler accepts).
set(SIDEQUEST_ICON "${CMAKE_SOURCE_DIR}/assets/sidequest.ico")
configure_file(src/sidequest.rc.in "${CMAKE_BINARY_DIR}/sidequest.rc" @ONLY)

# WIN32: a GUI program (entry point wWinMain, no console window). CMake compiles the .rc with the
# resource compiler and embeds the .manifest.
add_executable(sidequest WIN32 src/main.cpp "${CMAKE_BINARY_DIR}/sidequest.rc" src/sidequest.manifest)
target_link_libraries(sidequest PRIVATE sidequest_core)

if(SIDEQUEST_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
