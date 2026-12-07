#include "sidequest/win/overlay_window.h"
#include "sidequest/win/settings_file.h"
#include "sidequest/win/single_instance.h"
#include "sidequest/command_line.h"

#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <windows.h>

#include <exception>
#include <string>
#include <vector>

namespace {

// The arguments after the program name.
std::vector<std::wstring> arguments() {
    int argc = 0;
    PWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::wstring> args;
    for (int i = 1; argv && i < argc; ++i) args.emplace_back(argv[i]);
    LocalFree(argv);
    return args;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    // WebView2 is a COM component and needs a single-threaded apartment on the UI thread.
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        MessageBoxW(nullptr, L"Could not initialise COM.", L"SideQuest", MB_OK | MB_ICONERROR);
        return 1;
    }
    const sidequest::CommandLine command = sidequest::parse_command_line(arguments());
    const std::wstring& url = command.url;
    const std::wstring data_dir = command.data_dir.empty() ? sidequest::win::default_data_folder() : command.data_dir;
    sidequest::win::SingleInstance single(data_dir);
    if (!single.first()) {
        // Already running: pass the link on (or just show it) and leave.
        single.hand_over(url);
        CoUninitialize();
        return 0;
    }
    int exit_code = 1;
    try {
        // Without a link SideQuest starts in the tray; with one, it shows and plays it at once.
        sidequest::win::OverlayWindow overlay(instance, data_dir, url, /*start_hidden=*/url.empty());
        single.mark(overlay.hwnd());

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
