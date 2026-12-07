#include "sidequest/win/theme.h"

#include <dwmapi.h>

#include <cwchar>

namespace sidequest::win {
namespace {

// The value #135 takes. 1 = "AllowDark": dark when the system is dark, light otherwise.
enum class PreferredAppMode : int { Default = 0, AllowDark = 1 };

using SetPreferredAppModeFn = PreferredAppMode(WINAPI*)(PreferredAppMode);
using FlushMenuThemesFn = void(WINAPI*)();

HMODULE uxtheme() {
    // LOAD_LIBRARY_SEARCH_SYSTEM32: only the real one from System32. It is loaded in every GUI
    // process anyway, so this costs nothing; it is never freed.
    static HMODULE module = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return module;
}

// GetProcAddress by number: MAKEINTRESOURCEA turns the number into the "name" pointer, the
// documented way to find an export that has no name. The result must be cast to the function's
// real type before calling; the types above match the known signatures.
template <typename Fn>
Fn by_ordinal(int ordinal) {
    if (HMODULE module = uxtheme()) {
        return reinterpret_cast<Fn>(GetProcAddress(module, MAKEINTRESOURCEA(ordinal)));
    }
    return nullptr;
}

}  // namespace

bool apps_use_dark_theme() {
    // Where the Settings app stores the choice: 0 = dark, 1 = light. Missing = light.
    DWORD light = 1;
    DWORD bytes = sizeof light;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &bytes);
    return light == 0;
}

Palette palette(bool dark) {
    if (dark) {
        return Palette{RGB(24, 24, 27), RGB(228, 228, 231), RGB(161, 161, 170), RGB(39, 39, 42),
                       RGB(96, 165, 250), RGB(251, 146, 60)};
    }
    return Palette{RGB(243, 243, 243), RGB(24, 24, 27), RGB(82, 82, 91), RGB(255, 255, 255),
                   RGB(37, 99, 235), RGB(194, 65, 12)};
}

void follow_system_theme_for_menus() {
    if (const auto set_mode = by_ordinal<SetPreferredAppModeFn>(135)) {
        set_mode(PreferredAppMode::AllowDark);
        refresh_menu_theme();
    }
}

void refresh_menu_theme() {
    if (const auto flush = by_ordinal<FlushMenuThemesFn>(136)) {
        flush();
    }
}

bool is_theme_change(LPARAM lparam) {
    // lParam points at a string naming the changed area; the theme's is "ImmersiveColorSet".
    const auto* area = reinterpret_cast<const wchar_t*>(lparam);
    return area != nullptr && std::wcscmp(area, L"ImmersiveColorSet") == 0;
}

void set_dark_title_bar(HWND window, bool dark) {
    const BOOL value = dark ? TRUE : FALSE;
    DwmSetWindowAttribute(window, DWMWA_USE_IMMERSIVE_DARK_MODE, &value, sizeof value);
}

}  // namespace sidequest::win
