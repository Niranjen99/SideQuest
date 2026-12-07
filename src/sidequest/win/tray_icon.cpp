#include "sidequest/win/tray_icon.h"

#include "sidequest/win/resources.h"

#include <cwchar>
#include <memory>
#include <type_traits>

namespace sidequest::win {
namespace {

// HMENU is a pointer type (HMENU__*), so std::unique_ptr can own one if it is told how to free
// it: the element type is what HMENU points to, the deleter is DestroyMenu.
using UniqueMenu = std::unique_ptr<std::remove_pointer_t<HMENU>, decltype(&::DestroyMenu)>;

}  // namespace

TrayIcon::TrayIcon(HWND owner, UINT callback_message) {
    data_.cbSize = sizeof data_;
    data_.hWnd = owner;
    data_.uID = 1;
    data_.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    data_.uCallbackMessage = callback_message;
    // The small-icon size for this screen (16 px at 100%, 24 at 150%...).
    icon_ = load_app_icon(GetSystemMetrics(SM_CXSMICON));
    data_.hIcon = icon_ ? icon_ : LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy_s(data_.szTip, L"SideQuest");
}

TrayIcon::~TrayIcon() {
    if (shown_) {
        Shell_NotifyIconW(NIM_DELETE, &data_);
    }
    if (icon_) {
        DestroyIcon(icon_);
    }
}

bool TrayIcon::show() {
    shown_ = Shell_NotifyIconW(NIM_ADD, &data_) != FALSE;
    return shown_;
}

UINT TrayIcon::show_menu(const MenuState& state) {
    UniqueMenu menu(CreatePopupMenu(), &::DestroyMenu);
    if (!menu) return 0;
    const auto tick = [](bool on) { return on ? MF_CHECKED : MF_UNCHECKED; };
    AppendMenuW(menu.get(), MF_STRING, kShowHide, state.visible ? L"Hide" : L"Show");
    SetMenuDefaultItem(menu.get(), kShowHide, FALSE);  // bold: what a left click does
    AppendMenuW(menu.get(), MF_STRING, kPlayClipboard, L"Play link from clipboard");
    AppendMenuW(menu.get(), MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu.get(), MF_STRING | tick(state.click_through), kClickThrough, L"Click-through");
    AppendMenuW(menu.get(), MF_STRING, kSettings, L"Settings…");
    AppendMenuW(menu.get(), MF_STRING, kExtensions, L"Open extensions folder");
    AppendMenuW(menu.get(), MF_STRING | tick(state.autostart), kAutostart, L"Start with Windows");
    AppendMenuW(menu.get(), MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu.get(), MF_STRING, kExit, L"Exit SideQuest");

    POINT cursor{};
    GetCursorPos(&cursor);
    // Both calls around TrackPopupMenu are required by its documentation: without the first, the
    // menu doesn't close when you click elsewhere; the second makes the next click work.
    SetForegroundWindow(data_.hWnd);
    const auto chosen = static_cast<UINT>(TrackPopupMenu(menu.get(), TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY,
                                                         cursor.x, cursor.y, 0, data_.hWnd, nullptr));
    PostMessageW(data_.hWnd, WM_NULL, 0, 0);
    return chosen;
}

}  // namespace sidequest::win
