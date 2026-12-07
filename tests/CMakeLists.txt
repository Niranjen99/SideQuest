include(FetchContent)

# GoogleTest is downloaded at configure time and used only by the tests.
FetchContent_Declare(
  googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG v1.17.0
  GIT_SHALLOW TRUE
)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
# Use the same C runtime as our code: the DLL one (/MD) in the ASan build. Otherwise
# CMAKE_MSVC_RUNTIME_LIBRARY (top-level CMakeLists.txt) sets it for every target.
set(gtest_force_shared_crt ${SIDEQUEST_SANITIZE} CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(sidequest_tests
  test_geometry.cpp
  test_youtube_link.cpp
  test_hotkey.cpp
  test_settings.cpp
  test_settings_file.cpp
  test_single_instance.cpp
  test_startup.cpp
  test_player_snapshot.cpp
)
target_link_libraries(sidequest_tests PRIVATE sidequest_core GTest::gtest_main)

include(GoogleTest)
# PRE_TEST: list the tests when ctest runs, not while building.
gtest_discover_tests(sidequest_tests DISCOVERY_MODE PRE_TEST)
