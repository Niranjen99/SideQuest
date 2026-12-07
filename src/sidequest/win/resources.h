#pragma once

#include <windows.h>

namespace sidequest::win {

// The app icon in sidequest.rc.in.
inline constexpr int kAppIconId = 1;

// The app icon at a given size (the .ico holds 16 to 256 px; Windows picks the closest and
// scales). nullptr where the resource doesn't exist, as in the unit tests (it belongs to
// sidequest.exe). Not shared (no LR_SHARED): the caller destroys it with DestroyIcon.
inline HICON load_app_icon(int size) {
    return static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(kAppIconId), IMAGE_ICON,
                                         size, size, LR_DEFAULTCOLOR));
}

}  // namespace sidequest::win
