#pragma once

#include <windows.h>
#include <shellapi.h>  // NOTIFYICONDATAW (left out of windows.h by WIN32_LEAN_AND_MEAN)

namespace sidequest::win {

// The icon in the notification area (system tray). Clicks on it arrive at `owner` as
// `callback_message`, with the mouse message (e.g. WM_RBUTTONUP) in lParam.
class TrayIcon {
public:
    TrayIcon(HWND owner, UINT callback_message);
    ~TrayIcon();

    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;

    // Adds the icon. Called again after Explorer restarts (the "TaskbarCreated" message), because
    // the new taskbar doesn't know about icons from before.
    bool show();

    // The state the menu shows: the first item says "Hide" or "Show", the others are ticked.
    struct MenuState {
        bool visible = false;
        bool click_through = false;
        bool autostart = false;
    };

    // Shows the right-click menu at the mouse position and returns the chosen command id, or 0
    // if the menu was dismissed.
    UINT show_menu(const MenuState& state);

    static constexpr UINT kShowHide = 1;
    static constexpr UINT kPlayClipboard = 2;
    static constexpr UINT kClickThrough = 3;
    static constexpr UINT kSettings = 4;
    static constexpr UINT kAutostart = 5;
    static constexpr UINT kExtensions = 7;
    static constexpr UINT kExit = 6;

private:
    NOTIFYICONDATAW data_{};
    HICON icon_ = nullptr;  // owned: destroyed with the tray icon
    bool shown_ = false;
};

}  // namespace sidequest::win
