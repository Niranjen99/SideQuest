#include "sidequest/win/overlay_window.h"
#include "sidequest/win/settings_file.h"
#include "sidequest/win/single_instance.h"
#include "sidequest/youtube_link.h"

#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <windows.h>

#include <exception>
#include <string>

namespace {

// %LOCALAPPDATA%\SideQuest\WebView2: the browser profile (YouTube sign-in, cache). WebView2
// creates the folders itself.
std::wstring profile_folder() {
    PWSTR local = nullptr;
    std::wstring path;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local))) {
        path = std::wstring(local) + L"\\SideQuest\\WebView2";
    }
    CoTaskMemFree(local);
    return path;
}

// sidequest.exe <YouTube link>: opens that video. Anything else opens YouTube's home page.
std::wstring start_url_from_command_line() {
    int argc = 0;
    PWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring url;
    if (argv && argc >= 2) {
        if (const auto link = sidequest::parse_youtube_link(argv[1])) {
            url = sidequest::watch_url(*link);
        }
    }
    LocalFree(argv);
    return url;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    // WebView2 is a COM component and needs a single-threaded apartment on the UI thread.
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        MessageBoxW(nullptr, L"Could not initialise COM.", L"SideQuest", MB_OK | MB_ICONERROR);
        return 1;
    }
    const std::wstring url = start_url_from_command_line();
    sidequest::win::SingleInstance single;
    if (!single.first()) {
        // Already running: pass the link on (or just show it) and leave.
        single.hand_over(url);
        CoUninitialize();
        return 0;
    }
    int exit_code = 1;
    try {
        // Without a link SideQuest starts in the tray; with one, it shows and plays it at once.
        sidequest::win::OverlayWindow overlay(instance, profile_folder(), url, sidequest::win::settings_path(),
                                              /*start_hidden=*/url.empty());

        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        exit_code = static_cast<int>(msg.wParam);
    } catch (const std::exception& e) {
        MessageBoxA(nullptr, e.what(), "SideQuest", MB_OK | MB_ICONERROR);
    }
    CoUninitialize();
    return exit_code;
}
