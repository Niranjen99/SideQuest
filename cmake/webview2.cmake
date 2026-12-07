# WebView2 SDK (Microsoft.Web.WebView2 NuGet package): WebView2.h and the static loader library.
#
# The package is pinned by URL and SHA-256, so every build uses exactly these files. The hash is of
# the package downloaded from nuget.org on 2026-12-07. A .nupkg is a zip file; DOWNLOAD_NAME gives it
# a .zip name so CMake knows how to extract it.
#
# WebView2LoaderStatic.lib is linked into sidequest.exe, so no WebView2Loader.dll has to ship next
# to it. The browser itself (the WebView2 Runtime) comes with Windows 11.
include(FetchContent)

FetchContent_Declare(
  webview2
  URL "https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/1.0.4370.26/microsoft.web.webview2.1.0.4370.26.nupkg"
  URL_HASH SHA256=1c0dacac84b70109b3fd42f90c53a0ba942abc3a87590d7a4e0ccd86e4a06cf4
  DOWNLOAD_NAME webview2.zip
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(webview2)

add_library(webview2 INTERFACE)
# SYSTEM: compiler warnings inside Microsoft's headers don't fail our /W4 /WX build.
target_include_directories(webview2 SYSTEM INTERFACE "${webview2_SOURCE_DIR}/build/native/include")
target_link_libraries(webview2 INTERFACE "${webview2_SOURCE_DIR}/build/native/x64/WebView2LoaderStatic.lib")
