#pragma once

#include <windows.h>

namespace sidequest::win {

// Colours for SideQuest's own drawing, light or dark like Windows' app theme.
struct Palette {
    COLORREF background;  // frame, bar, windows
    COLORREF text;
    COLORREF dim_text;    // secondary text
    COLORREF control;     // hotkey boxes
    COLORREF accent;      // a box waiting for keys
    COLORREF warning;     // problems with a hotkey
};

bool apps_use_dark_theme();
Palette palette(bool dark);

// Popup menus follow the system theme (dark menus in dark mode). This uses two functions uxtheme.dll
// exports only by number (#135 SetPreferredAppMode, #136 FlushMenuThemes): undocumented, but
// stable since Windows 10 1903 and used by many apps. If they're missing, menus just stay light.
void follow_system_theme_for_menus();
void refresh_menu_theme();

// True if a WM_SETTINGCHANGE message is about the light/dark theme.
bool is_theme_change(LPARAM lparam);

// Dark or light title bar for a normal window (documented DWM attribute, Windows 11 / 10 20H1+).
void set_dark_title_bar(HWND window, bool dark);

}  // namespace sidequest::win
