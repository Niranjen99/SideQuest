#include "sidequest/win/overlay_window.h"

#include "sidequest/geometry.h"
#include "sidequest/win/autostart.h"
#include "sidequest/win/settings_file.h"
#include "sidequest/win/single_instance.h"
#include "sidequest/youtube_link.h"

#include <dwmapi.h>
#include <shellapi.h>  // ShellExecuteW
#include <windowsx.h>  // GET_X_LPARAM, GET_Y_LPARAM

#include <algorithm>
#include <stdexcept>

namespace sidequest::win {
namespace {

constexpr wchar_t kClassName[] = L"SideQuest.Overlay";

// Sizes in pixels at 100% display scaling; scaled() converts them for the current monitor.
constexpr int kVideoWidth = 480;  // first size of the video: 480 x 270 = 16:9
constexpr int kMinVideoWidth = 240;
constexpr int kBarHeight = 28;    // the hover bar over the top of the video
constexpr int kFrame = 6;         // the frame that grows around the video on hover: grab it to resize
constexpr int kScreenMargin = 24;

constexpr int kRatioW = 16;
constexpr int kRatioH = 9;

constexpr UINT_PTR kRaiseTimer = 2;
constexpr UINT kRaiseAgainMs = 300;
constexpr UINT_PTR kBarTimer = 3;
constexpr UINT kBarCheckMs = 200;  // only runs while the bar is showing
constexpr ULONGLONG kStatusMs = 1500;
constexpr UINT_PTR kSaveTimer = 4;
constexpr UINT kSaveDelayMs = 1000;  // opacity hotkeys repeat while held: save once, after the last
constexpr int kOpacityHotkeyStep = 10;

constexpr UINT kSettingsClosedMessage = WM_APP + 2;
constexpr UINT kTrayMessage = WM_APP + 3;
constexpr UINT kFreePlayerMessage = WM_APP + 4;
constexpr UINT_PTR kFreeTimer = 5;  // runs only while hidden
constexpr UINT_PTR kMouseTimer = 6;  // runs only while a mouse side button is a hotkey
constexpr UINT kMouseCheckMs = 16;   // about one frame at 60 fps; Windows rounds to its ~15.6 ms tick
constexpr wchar_t kAutostartName[] = L"SideQuest";

enum MenuId : UINT {
    kMenuPlayClipboard = 1, kMenuTogglePlay, kMenuBack, kMenuForward,
    kMenuClickThrough, kMenuSettings, kMenuExit,
    kMenuCorners = 200,  // + Corners value
};

// Hotkeys that may repeat while held (seek, volume); the others fire once per press.
bool repeats(Action action) {
    return action == Action::SeekBack || action == Action::SeekForward || action == Action::VolumeUp ||
           action == Action::VolumeDown || action == Action::OpacityUp || action == Action::OpacityDown;
}

Rect to_rect(const RECT& r) { return Rect{r.left, r.top, r.right, r.bottom}; }
RECT to_win(const Rect& r) { return RECT{r.left, r.top, r.right, r.bottom}; }
std::wstring widen(const std::string& s) { return std::wstring(s.begin(), s.end()); }  // ASCII only

// WM_NCHITTEST answer for each zone: tells Windows to start a move or a resize when the user
// presses the mouse button there.
LRESULT to_hit_code(Zone zone) {
    switch (zone) {
        case Zone::Left: return HTLEFT;
        case Zone::Right: return HTRIGHT;
        case Zone::Top: return HTTOP;
        case Zone::Bottom: return HTBOTTOM;
        case Zone::TopLeft: return HTTOPLEFT;
        case Zone::TopRight: return HTTOPRIGHT;
        case Zone::BottomLeft: return HTBOTTOMLEFT;
        case Zone::BottomRight: return HTBOTTOMRIGHT;
        case Zone::Move: break;
    }
    return HTCAPTION;  // behaves like a title bar: drag to move
}

// WM_SIZING says which edge is being dragged with a WMSZ_ value.
Zone from_sizing_edge(WPARAM edge) {
    switch (edge) {
        case WMSZ_LEFT: return Zone::Left;
        case WMSZ_RIGHT: return Zone::Right;
        case WMSZ_TOP: return Zone::Top;
        case WMSZ_BOTTOM: return Zone::Bottom;
        case WMSZ_TOPLEFT: return Zone::TopLeft;
        case WMSZ_TOPRIGHT: return Zone::TopRight;
        case WMSZ_BOTTOMLEFT: return Zone::BottomLeft;
        case WMSZ_BOTTOMRIGHT: return Zone::BottomRight;
        default: return Zone::Move;
    }
}

void register_class(HINSTANCE instance, WNDPROC proc) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    // Repaint the whole window after every resize. Without this Windows only repaints the newly
    // uncovered strip, and anything drawn for the old size stays behind.
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClassName;
    // No background brush: WM_PAINT fills the window itself.
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        throw std::runtime_error("RegisterClassExW failed");
    }
}

std::wstring read_clipboard_text(HWND owner) {
    std::wstring text;
    if (!OpenClipboard(owner)) return text;
    if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
        // The clipboard hands out a movable memory block: lock it to get a pointer, unlock after.
        if (const auto* chars = static_cast<const wchar_t*>(GlobalLock(data))) {
            text = chars;
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    return text;
}

// The overlay window, for the WinEvent callback below (Windows gives that callback no "user data"
// pointer, and there is only ever one overlay).
HWND g_overlay = nullptr;

// Puts the overlay at the top of the "always on top" group without activating it. Games such as
// Genshin Impact mark their own window topmost too; among topmost windows the one raised last is
// in front, so each time the game becomes active it covers the overlay unless we raise it again.
// No SWP_NOOWNERZORDER: the owned windows (the hover bar) must come up too. With that flag the bar
// stayed behind the game (measured: overlay > game > bar), so dragging by the bar only sometimes
// worked.
void raise_to_top(HWND hwnd) {
    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

// Called by Windows (through our message loop) whenever any window becomes the foreground window.
void CALLBACK on_foreground_changed(HWINEVENTHOOK, DWORD, HWND hwnd, LONG, LONG, DWORD, DWORD) {
    if (!g_overlay || hwnd == g_overlay || !IsWindowVisible(g_overlay)) return;
    raise_to_top(g_overlay);
    // Some games raise themselves again just after becoming active: check once more shortly after.
    SetTimer(g_overlay, kRaiseTimer, kRaiseAgainMs, nullptr);
}

}  // namespace

OverlayWindow::OverlayWindow(HINSTANCE instance, const std::wstring& data_dir, const std::wstring& start_url,
                             bool start_hidden)
    : instance_(instance), settings_path_(data_dir + L"\\settings.json"), profile_dir_(data_dir + L"\\WebView2"),
      extensions_dir_(data_dir + L"\\Extensions"), pending_url_(start_url), hidden_(start_hidden) {
    // Made up front so "Open extensions folder" always has somewhere to open.
    CreateDirectoryW(data_dir.c_str(), nullptr);
    CreateDirectoryW(extensions_dir_.c_str(), nullptr);
    settings_ = load_settings(settings_path_);
    follow_system_theme_for_menus();
    register_class(instance, &OverlayWindow::window_proc);

    // WS_EX_TOPMOST: above normal windows, including borderless-fullscreen games.
    // WS_EX_TOOLWINDOW: no taskbar button and not in Alt+Tab.
    // WS_EX_NOACTIVATE: clicking the overlay doesn't take keyboard focus from the game.
    // WS_THICKFRAME is what lets Windows resize the window; WM_NCCALCSIZE hides the frame itself.
    // WS_CLIPCHILDREN: our painting skips the area the browser (a child window) covers.
    constexpr DWORD ex_style = WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    constexpr DWORD style = WS_POPUP | WS_THICKFRAME | WS_CLIPCHILDREN;

    // The saved place, if it is still on a monitor (one may have been unplugged since). Creating
    // the window right there, instead of moving it later, means it starts with that monitor's
    // scaling and no size change.
    std::optional<Rect> saved = settings_.window;
    if (saved) {
        const RECT r = to_win(*saved);
        if (!MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) saved.reset();
    }
    const Rect start = saved.value_or(Rect{0, 0, kVideoWidth, kVideoWidth});
    CreateWindowExW(ex_style, kClassName, L"SideQuest", style, start.left, start.top, start.width(),
                    start.height(), nullptr, nullptr, instance, this);
    if (!hwnd_) {
        throw std::runtime_error("CreateWindowExW failed");
    }
    dpi_ = GetDpiForWindow(hwnd_);

    if (!saved) {
        // First start (or the saved monitor is gone): bottom-right corner of the main screen. The
        // size depends on that monitor's scaling, known only now that the window exists.
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTOPRIMARY), &mi);
        const int width = scaled(kVideoWidth);
        const int height = scaled(kVideoWidth) * kRatioH / kRatioW;
        const Rect r = default_placement(to_rect(mi.rcWork), width, height, scaled(kScreenMargin));
        SetWindowPos(hwnd_, nullptr, r.left, r.top, r.width(), r.height(), SWP_NOZORDER | SWP_NOACTIVATE);
    }

    bar_ = std::make_unique<HoverBar>(instance, hwnd_);
    apply_theme();
    apply_look();

    register_hotkeys();
    tray_ = std::make_unique<TrayIcon>(hwnd_, kTrayMessage);
    tray_->show();
    taskbar_created_ = RegisterWindowMessageW(L"TaskbarCreated");

    if (!start_hidden) {
        ensure_player();
        ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
        show_status(L"SideQuest");  // shows the bar briefly, so you know where it is
    }

    // Event-driven, no polling: Windows calls on_foreground_changed when the active window changes
    // in any process. WINEVENT_OUTOFCONTEXT: the call arrives through our own message loop, so no
    // code is injected into other processes (important with game anti-cheat).
    g_overlay = hwnd_;
    foreground_hook_ = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                       on_foreground_changed, 0, 0, WINEVENT_OUTOFCONTEXT);
}

OverlayWindow::~OverlayWindow() {
    if (foreground_hook_) {
        UnhookWinEvent(foreground_hook_);
    }
    g_overlay = nullptr;
    settings_window_.reset();
    player_.reset();  // close the browser before its parent window goes
    bar_.reset();
    if (hwnd_) {
        DestroyWindow(hwnd_);
    }
}

int OverlayWindow::scaled(int pixels) const {
    return MulDiv(pixels, static_cast<int>(dpi_), 96);
}

LRESULT CALLBACK OverlayWindow::window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    // The first message that carries our "this" pointer (from CreateWindowExW's last argument).
    // Store it in the window so later messages can find the C++ object.
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<OverlayWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }

    auto* self = reinterpret_cast<OverlayWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) {
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    if (msg == WM_NCDESTROY) {
        // Last message: the window is gone, so the object must stop pointing at it.
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        self->hwnd_ = nullptr;
        g_overlay = nullptr;  // the foreground hook must not touch a destroyed window
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    return self->handle(msg, wp, lp);
}

LRESULT OverlayWindow::handle(UINT msg, WPARAM wp, LPARAM lp) {
    // Explorer restarted (crash, or an update): the new taskbar has no icons, so add ours again.
    // Not a case label: the message number is only known at run time.
    if (msg == taskbar_created_ && taskbar_created_ != 0) {
        tray_->show();
        return 0;
    }
    switch (msg) {
        case WM_NCCALCSIZE:
            // The whole window is client area: no visible frame or title bar.
            if (wp) return 0;
            break;

        // Even with no frame (see WM_NCCALCSIZE), Windows' default handling of these two draws the
        // classic resizable frame over the edges of the window: a light grey and white border that
        // appeared once the overlay had been active (typing, the menu) and stayed. Measured:
        // edge pixels 24,24,27 before activation, 227,227,227 / 255,255,255 after.
        case WM_NCPAINT:
            return 0;  // there is no non-client area to paint
        case WM_NCACTIVATE:
            // lParam -1: update the active state but don't repaint the non-client area.
            return DefWindowProcW(hwnd_, msg, wp, -1);

        case WM_NCHITTEST: {
            // Only the frame reaches here (and the inside while the browser is still starting).
            POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(hwnd_, &p);
            RECT client{};
            GetClientRect(hwnd_, &client);
            return to_hit_code(hit_test(p.x, p.y, client.right, client.bottom, scaled(kFrame)));
        }

        case WM_NCMOUSEMOVE:  // the mouse is on the frame
            show_bar();
            break;

        case WM_SIZING: {
            // Sent many times while the user drags an edge: correct the rectangle so the video
            // stays 16:9. The frame (shown while resizing) is left out of the ratio.
            auto* r = reinterpret_cast<RECT*>(lp);
            const int frame = frame_shown_ ? scaled(kFrame) : 0;
            const Size chrome{2 * frame, 2 * frame};
            *r = to_win(keep_aspect(to_rect(*r), from_sizing_edge(wp), kRatioW, kRatioH,
                                    scaled(kMinVideoWidth) + chrome.width, chrome));
            return TRUE;
        }

        case WM_GETMINMAXINFO: {
            auto* info = reinterpret_cast<MINMAXINFO*>(lp);
            const int frame = frame_shown_ ? scaled(kFrame) : 0;
            info->ptMinTrackSize = POINT{scaled(kMinVideoWidth) + 2 * frame,
                                         scaled(kMinVideoWidth) * kRatioH / kRatioW + 2 * frame};
            return 0;
        }

        case WM_SIZE:
            layout();
            return 0;

        case WM_MOVE:
            place_bar();
            return 0;

        case WM_ENTERSIZEMOVE:
            moving_ = true;
            return 0;

        case WM_EXITSIZEMOVE:
            moving_ = false;
            save();  // remember the new place and size
            return 0;

        case WM_DPICHANGED: {
            // Dragged onto a monitor with different scaling: use the size Windows suggests.
            dpi_ = HIWORD(wp);
            bar_->set_theme(palette_, dpi_);
            const auto* r = reinterpret_cast<const RECT*>(lp);
            SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }

        case WM_MOUSEACTIVATE:
            // A click on the overlay must not take focus from the game, unless the user is typing
            // in the page (then clicks inside should keep it active).
            return typing_ ? MA_ACTIVATE : MA_NOACTIVATE;

        case WM_ACTIVATE:
            // Another window (the game) became active: back to never taking focus.
            if (LOWORD(wp) == WA_INACTIVE && typing_) {
                set_typing(false);
            }
            break;

        case WM_NCRBUTTONUP:
            // The frame counts as non-client area, so a right-click there arrives as a "non-client"
            // click, and Windows' default handling never sends WM_CONTEXTMENU: open the menu here.
            show_menu(POINT{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
            return 0;

        case HoverBar::kMenuMessage:  // right-click on the bar
            show_menu(POINT{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
            return 0;

        case HoverBar::kButtonMessage:  // Back, YouTube home or Hide on the bar
            switch (static_cast<int>(wp)) {
                case HoverBar::kBack:
                    if (player_) player_->go_back();
                    break;
                case HoverBar::kHome: open_url(L"https://www.youtube.com/"); break;
                case HoverBar::kHide: set_hidden(true); break;
                default: break;
            }
            return 0;

        case WM_HOTKEY:
            if (wp >= 1 && wp <= kActionCount) {
                do_action(static_cast<Action>(wp - 1));
            }
            return 0;


        case kTrayMessage:
            // lParam is the mouse message on the tray icon.
            if (lp == WM_LBUTTONUP) {
                set_hidden(!hidden_);
            } else if (lp == WM_RBUTTONUP) {
                show_tray_menu();
            }
            return 0;

        case WM_COPYDATA: {
            // A second copy of SideQuest was started: show, and open its link if it had one.
            const auto* data = reinterpret_cast<const COPYDATASTRUCT*>(lp);
            if (data->dwData != SingleInstance::kOpenUrl) break;
            const std::wstring url(static_cast<const wchar_t*>(data->lpData), data->cbData / sizeof(wchar_t));
            set_hidden(false);
            if (!url.empty()) open_url(url);
            return TRUE;
        }

        case kFreePlayerMessage:
            // Posted, not done inside the page's answer: the player isn't deleted from its own callback.
            if (hidden_ && player_) {
                player_.reset();  // closes the browser processes
                resume_url_ = freeing_url_;
            }
            return 0;

        case kSettingsClosedMessage:
            // Deleted here, after the window's own messages have finished, not inside them.
            settings_window_.reset();
            return 0;

        case WM_SETTINGCHANGE:
            if (is_theme_change(lp)) apply_theme();
            break;

        case WM_TIMER:
            if (wp == kMouseTimer) {
                check_mouse_buttons();
            } else if (wp == kRaiseTimer) {
                KillTimer(hwnd_, kRaiseTimer);
                raise_to_top(hwnd_);
            } else if (wp == kBarTimer) {
                update_bar();
            } else if (wp == kSaveTimer) {
                KillTimer(hwnd_, kSaveTimer);
                save();
            } else if (wp == kFreeTimer) {
                KillTimer(hwnd_, kFreeTimer);
                try_free_player();
            }
            return 0;

        case WM_ERASEBKGND:
            return 1;  // WM_PAINT covers everything; skipping the erase avoids flicker

        case WM_PAINT:
            paint();
            return 0;

        case WM_DESTROY:
            save();
            unregister_hotkeys();
            PostQuitMessage(0);
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}

void OverlayWindow::layout() {
    if (player_) {
        RECT client{};
        GetClientRect(hwnd_, &client);
        const int frame = frame_shown_ ? scaled(kFrame) : 0;
        player_->set_bounds(RECT{frame, frame, client.right - frame, client.bottom - frame});
    }
    place_bar();
}

// The bar covers the top of the video, inside the frame (so the top edge can still be dragged to
// resize). It is a separate window, so it is positioned in screen coordinates.
void OverlayWindow::place_bar() {
    if (!bar_) return;
    const RECT v = video_rect();
    bar_->place(RECT{v.left, v.top, v.right, v.top + scaled(kBarHeight)});
}

RECT OverlayWindow::video_rect() const {
    RECT r{};
    GetWindowRect(hwnd_, &r);
    if (frame_shown_) InflateRect(&r, -scaled(kFrame), -scaled(kFrame));
    return r;
}

// The frame appears only while the mouse is over the overlay, by growing the WINDOW outward by the
// frame width on every side while the video keeps its place and size on screen. The video never
// moves or changes size, so nothing jumps and the page doesn't re-layout; there is just a thin
// frame to grab around it. The cursor check shrinks it back once the mouse has left.
void OverlayWindow::show_frame() {
    if (frame_shown_ || hidden_ || click_through_) return;
    frame_shown_ = true;  // first, so WM_SIZE (inside SetWindowPos) lays the video out inset
    RECT r{};
    GetWindowRect(hwnd_, &r);
    const int f = scaled(kFrame);
    SetWindowPos(hwnd_, nullptr, r.left - f, r.top - f, r.right - r.left + 2 * f, r.bottom - r.top + 2 * f,
                 SWP_NOZORDER | SWP_NOACTIVATE);
}

void OverlayWindow::hide_frame() {
    if (!frame_shown_) return;
    const RECT v = video_rect();
    frame_shown_ = false;
    SetWindowPos(hwnd_, nullptr, v.left, v.top, v.right - v.left, v.bottom - v.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

void OverlayWindow::paint() {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(hwnd_, &ps);
    // The frame. WS_CLIPCHILDREN keeps this from painting over the browser.
    RECT client{};
    GetClientRect(hwnd_, &client);
    HBRUSH background = CreateSolidBrush(palette_.background);
    FillRect(dc, &client, background);
    DeleteObject(background);
    EndPaint(hwnd_, &ps);
}

void OverlayWindow::apply_theme() {
    dark_ = apps_use_dark_theme();
    palette_ = palette(dark_);
    refresh_menu_theme();
    if (bar_) bar_->set_theme(palette_, dpi_);
    if (settings_window_) settings_window_->apply_theme();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

// Opacity needs a "layered" window (WS_EX_LAYERED + SetLayeredWindowAttributes); tested on
// 2026-12-07 that WebView2's video turns see-through with it, and that rounded corners still work.
// At 100% the style is removed again, so normal use has no extra composition work.
// Click-through adds WS_EX_TRANSPARENT: the mouse then goes to whatever is under the overlay. It is
// also shown a bit more see-through (3/4 of the chosen opacity), so you can tell it is on.
void OverlayWindow::apply_look() {
    const int percent = click_through_ ? settings_.opacity * 3 / 4 : settings_.opacity;
    const BYTE alpha = static_cast<BYTE>(MulDiv(percent, 255, 100));
    const bool layered = alpha < 255 || click_through_;

    LONG_PTR ex = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
    const LONG_PTR before = ex;
    ex = layered ? (ex | WS_EX_LAYERED) : (ex & ~WS_EX_LAYERED);
    ex = click_through_ ? (ex | WS_EX_TRANSPARENT) : (ex & ~WS_EX_TRANSPARENT);
    SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, ex);
    if (layered) {
        SetLayeredWindowAttributes(hwnd_, 0, alpha, LWA_ALPHA);
    } else if (before & WS_EX_LAYERED) {
        // Leaving layered mode: Windows asks for a full repaint (documented for WS_EX_LAYERED).
        RedrawWindow(hwnd_, nullptr, nullptr, RDW_ERASE | RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
    }
    bar_->set_alpha(alpha);
    bar_->set_click_through(click_through_);

    DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_ROUND;
    if (settings_.corners == Corners::Small) corner = DWMWCP_ROUNDSMALL;
    if (settings_.corners == Corners::Square) corner = DWMWCP_DONOTROUND;
    DwmSetWindowAttribute(hwnd_, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
    // No coloured outline from Windows 11 ("Show accent colour on title bars and borders").
    const COLORREF no_border = DWMWA_COLOR_NONE;
    DwmSetWindowAttribute(hwnd_, DWMWA_BORDER_COLOR, &no_border, sizeof no_border);
}

void OverlayWindow::save() {
    if (!hwnd_) return;
    if (!IsIconic(hwnd_)) {
        settings_.window = to_rect(video_rect());  // without the hover frame
    }
    save_settings(settings_path_, settings_);
}

// ---- the hover bar ----

void OverlayWindow::show_bar() {
    if (hidden_ || click_through_) return;
    show_frame();
    bar_->set_text(bar_text());
    bar_->set_back_enabled(player_ && player_->can_go_back());
    bar_->show();
    SetTimer(hwnd_, kBarTimer, kBarCheckMs, nullptr);
}

void OverlayWindow::update_bar() {
    const ULONGLONG now = GetTickCount64();
    if (!status_.empty() && now >= status_until_) {
        status_.clear();
        bar_->set_text(bar_text());
    }
    POINT cursor{};
    RECT r{};
    GetCursorPos(&cursor);
    GetWindowRect(hwnd_, &r);
    const bool mouse_over = PtInRect(&r, cursor) && !click_through_;
    if (!mouse_over && !moving_) hide_frame();
    if (mouse_over || moving_ || now < status_until_) return;
    bar_->hide();
    KillTimer(hwnd_, kBarTimer);  // nothing runs again until the mouse comes back
}

void OverlayWindow::show_status(const std::wstring& text) {
    if (hidden_) return;
    status_ = text;
    status_until_ = GetTickCount64() + kStatusMs;
    bar_->set_text(text);
    bar_->show();
    SetTimer(hwnd_, kBarTimer, kBarCheckMs, nullptr);
}

std::wstring OverlayWindow::bar_text() const {
    if (!status_.empty()) return status_;
    return title_.empty() ? L"SideQuest" : title_;
}

// ---- hotkeys ----

// Global hotkeys: Windows delivers WM_HOTKEY to us whichever window is active, the game included.
// The ID is the action's index + 1. Toggles get MOD_NOREPEAT (one action per press, however long
// the key is held); seek and volume repeat while held.
//
// The mouse's side buttons can't be registered that way, so for them the overlay checks the buttons
// itself (listen_to_mouse), and only while at least one hotkey uses a side button.
void OverlayWindow::register_hotkeys() {
    unregister_hotkeys();
    const bool mouse = uses_mouse_buttons(settings_.hotkeys) && listen_to_mouse(true);
    for (int i = 0; i < kActionCount; ++i) {
        const Hotkey& h = settings_.hotkeys[i];
        if (is_mouse_button(h.key)) {
            registered_[i] = mouse;
            continue;
        }
        const UINT flags = h.modifiers | (repeats(static_cast<Action>(i)) ? 0 : MOD_NOREPEAT);
        registered_[i] = !h.empty() && RegisterHotKey(hwnd_, i + 1, flags, h.key);
    }
}

void OverlayWindow::unregister_hotkeys() {
    for (int i = 0; i < kActionCount; ++i) {
        UnregisterHotKey(hwnd_, i + 1);
    }
    listen_to_mouse(false);
}

// Why a timer and not Raw Input: Raw Input (RIDEV_INPUTSINK) has no "buttons only" filter, so it
// wakes SideQuest for every mouse report, movement included. Measured (release, 1000 moves a second,
// Ryzen 5 3600): ~70 million CPU cycles a second, about 2% of a core, and gaming mice send up to 8000.
// A low-level mouse hook is worse: every mouse event on the system would pass through SideQuest
// before reaching the game. Checking the two buttons with GetAsyncKeyState every ~16 ms measured
// ~3.2 million cycles a second (about 0.09% of a core) whatever the mouse does, adds at most one
// frame of delay, and like Raw Input it only looks: the game still gets every click.
bool OverlayWindow::listen_to_mouse(bool on) {
    if (on == mouse_listening_) return true;
    if (on) {
        if (!SetTimer(hwnd_, kMouseTimer, kMouseCheckMs, nullptr)) return false;
        // A button already held when listening starts (just recorded in Settings) isn't a press.
        side_down_ = {GetAsyncKeyState(VK_XBUTTON1) < 0, GetAsyncKeyState(VK_XBUTTON2) < 0};
    } else {
        KillTimer(hwnd_, kMouseTimer);
    }
    mouse_listening_ = on;
    return true;
}

// A press is "up at the last check, down now". The keyboard belongs to the game, so this thread's
// own key state (GetKeyState) isn't updated; GetAsyncKeyState is the real state right now.
void OverlayWindow::check_mouse_buttons() {
    const unsigned buttons[2] = {kMouseBack, kMouseForward};
    for (int i = 0; i < 2; ++i) {
        const bool down = GetAsyncKeyState(static_cast<int>(buttons[i])) < 0;
        const bool pressed = down && !side_down_[i];
        side_down_[i] = down;
        if (!pressed) continue;
        unsigned mods = 0;
        if (GetAsyncKeyState(VK_CONTROL) < 0) mods |= kModCtrl;
        if (GetAsyncKeyState(VK_MENU) < 0) mods |= kModAlt;
        if (GetAsyncKeyState(VK_SHIFT) < 0) mods |= kModShift;
        if (GetAsyncKeyState(VK_LWIN) < 0 || GetAsyncKeyState(VK_RWIN) < 0) mods |= kModWin;
        const int action = action_for_mouse_button(settings_.hotkeys, buttons[i], mods);
        if (action >= 0) do_action(static_cast<Action>(action));
    }
}

void OverlayWindow::do_action(Action action) {
    const auto report = [this](const std::wstring& what) { show_status(what); };
    switch (action) {
        case Action::TogglePlay: if (player_) player_->run(PlayerCommand::TogglePlay, report); break;
        case Action::SeekBack: if (player_) player_->seek(-settings_.rewind_seconds, report); break;
        case Action::SeekForward: if (player_) player_->seek(settings_.forward_seconds, report); break;
        case Action::VolumeUp: if (player_) player_->run(PlayerCommand::VolumeUp, report); break;
        case Action::VolumeDown: if (player_) player_->run(PlayerCommand::VolumeDown, report); break;
        case Action::ToggleMute: if (player_) player_->run(PlayerCommand::ToggleMute, report); break;
        case Action::OpacityUp: change_opacity(kOpacityHotkeyStep); break;
        case Action::OpacityDown: change_opacity(-kOpacityHotkeyStep); break;
        case Action::ToggleVisible: set_hidden(!hidden_); break;
        case Action::ToggleClickThrough: set_click_through(!click_through_); break;
        case Action::PageBack:
            // Same as the bar's Back button. Nothing to do while the browser is closed (memory saver).
            if (player_ && player_->can_go_back()) {
                player_->go_back();
            } else {
                show_status(L"No page to go back to");
            }
            break;
        case Action::YouTubeHome:
            if (player_) player_->open(L"https://www.youtube.com/");
            break;
        case Action::ToggleSettings:
            // Open it, or close it if it is already open, so the same keys take you back to the game.
            if (settings_window_) {
                DestroyWindow(settings_window_->hwnd());  // its 'closed' callback cleans up
            } else {
                open_settings_window();
            }
            break;
    }
}

// "Play / pause\tCtrl+Alt+Space": the text after the tab is shown right-aligned in the menu.
std::wstring OverlayWindow::with_hotkey(const wchar_t* label, Action action) const {
    const int i = static_cast<int>(action);
    std::wstring text = label;
    if (registered_[i]) text += L"\t" + widen(format_hotkey(settings_.hotkeys[i]));
    return text;
}

void OverlayWindow::change_opacity(int step) {
    settings_.opacity = std::clamp(settings_.opacity + step, kMinOpacity, 100);
    apply_look();
    show_status(L"Opacity " + std::to_wstring(settings_.opacity) + L"%");
    if (settings_window_) settings_window_->show_opacity(settings_.opacity);
    SetTimer(hwnd_, kSaveTimer, kSaveDelayMs, nullptr);  // restarts on every repeat
}

void OverlayWindow::open_settings_window() {
    if (settings_window_) {
        settings_window_->bring_to_front();
        return;
    }
    SettingsWindow::Callbacks callbacks;
    callbacks.changed = [this](const Hotkeys& hotkeys) {
        settings_.hotkeys = hotkeys;
        save();
        if (!hotkeys_paused_) register_hotkeys();
    };
    callbacks.capturing = [this](bool capturing) {
        hotkeys_paused_ = capturing;
        if (capturing) {
            unregister_hotkeys();
        } else {
            register_hotkeys();
        }
    };
    callbacks.working = [this] { return registered_; };
    callbacks.opacity_changed = [this](int percent, bool final) {
        settings_.opacity = percent;
        apply_look();
        if (final) save();  // once per drag, not for every pixel
    };
    callbacks.free_memory_changed = [this](int seconds) {
        settings_.free_memory_after_s = seconds;
        SetTimer(hwnd_, kSaveTimer, kSaveDelayMs, nullptr);  // typing "600" saves once
        arm_free_timer();
    };
    callbacks.seek_changed = [this](int rewind, int forward) {
        settings_.rewind_seconds = rewind;
        settings_.forward_seconds = forward;
        SetTimer(hwnd_, kSaveTimer, kSaveDelayMs, nullptr);
    };
    callbacks.closed = [this] {
        if (hotkeys_paused_) {
            hotkeys_paused_ = false;
            register_hotkeys();
        }
        PostMessageW(hwnd_, kSettingsClosedMessage, 0, 0);
    };
    settings_window_ = std::make_unique<SettingsWindow>(instance_, hwnd_, settings_.hotkeys, settings_.opacity,
                                                        settings_.free_memory_after_s, settings_.rewind_seconds, settings_.forward_seconds,
                                                        std::move(callbacks));
}

// ---- modes ----

// Typing needs the overlay to be the active window, because Windows sends key presses only to the
// active window. So while typing, WS_EX_NOACTIVATE is removed and the overlay is brought to the
// front with the browser focused. When the user clicks back into the game, the overlay gets
// WA_INACTIVE and the style is put back.
void OverlayWindow::set_typing(bool typing) {
    if (typing == typing_) return;
    typing_ = typing;
    LONG_PTR ex_style = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
    ex_style = typing ? (ex_style & ~WS_EX_NOACTIVATE) : (ex_style | WS_EX_NOACTIVATE);
    SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, ex_style);
    if (typing && player_) {
        SetForegroundWindow(hwnd_);
        player_->take_focus();
    }
}

// Hidden: the window and bar disappear and the browser stops drawing; the sound keeps playing.
void OverlayWindow::set_hidden(bool hidden) {
    if (hidden == hidden_) return;
    hidden_ = hidden;
    if (hidden) {
        hide_frame();
        bar_->hide();
        ShowWindow(hwnd_, SW_HIDE);
        if (player_) player_->set_visible(false);
        arm_free_timer();
    } else {
        KillTimer(hwnd_, kFreeTimer);
        ensure_player();
        player_->set_visible(true);
        ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
        raise_to_top(hwnd_);
    }
}

void OverlayWindow::set_click_through(bool on) {
    if (on) hide_frame();
    click_through_ = on;
    apply_look();
    if (on) {
        const int i = static_cast<int>(Action::ToggleClickThrough);
        show_status(L"Click-through on: " + widen(format_hotkey(settings_.hotkeys[i])) + L" turns it off");
    } else {
        show_status(L"Click-through off");
    }
}

// ---- menu ----

void OverlayWindow::play_clipboard_link() {
    const auto link = parse_youtube_link(read_clipboard_text(hwnd_));
    if (!link) {
        show_status(L"No YouTube link on the clipboard");
        return;
    }
    set_hidden(false);
    open_url(watch_url(*link));
}

void OverlayWindow::open_url(const std::wstring& url) {
    if (player_) {
        player_->open(url);
    } else {
        pending_url_ = url;  // ensure_player opens it
        ensure_player();
    }
}

// The browser starts the first time the overlay is shown, not at program start: with "Start with
// Windows" SideQuest mostly sits in the tray, and a running WebView2 costs hundreds of MB.
void OverlayWindow::ensure_player() {
    if (player_) return;
    WebPlayer::Callbacks callbacks;
    callbacks.title_changed = [this](const std::wstring& title) {
        title_ = title;
        bar_->set_text(bar_text());
        // A new title means a new page, so Back may have become possible.
        bar_->set_back_enabled(player_ && player_->can_go_back());
    };
    callbacks.error = [this](const std::wstring& error) {
        title_ = error;
        show_status(error);
    };
    callbacks.keyboard_wanted = [this] { set_typing(true); };
    callbacks.hovered = [this] { show_bar(); };
    callbacks.extensions_loaded = [this](const std::vector<std::wstring>& names,
                                         const std::vector<std::wstring>& failed) {
        std::wstring text = failed.empty() ? L"Extensions: " : L"Some extensions failed. Loaded: ";
        for (size_t i = 0; i < names.size(); ++i) text += (i ? L", " : L"") + names[i];
        if (names.empty()) text += L"none";
        show_status(text);
    };
    player_ = std::make_unique<WebPlayer>(hwnd_, profile_dir_, extensions_dir_, std::move(callbacks));
    if (!pending_url_.empty()) {
        player_->open(pending_url_);  // a new link wins over the video from before
    } else if (resume_url_) {
        // The browser was closed to free memory: the same video at the same second, paused as it was.
        if (!resume_url_->empty()) player_->open(*resume_url_, /*paused=*/true);
    }
    pending_url_.clear();
    resume_url_.reset();
    layout();
}

void OverlayWindow::arm_free_timer() {
    KillTimer(hwnd_, kFreeTimer);
    if (hidden_ && player_ && settings_.free_memory_after_s > 0) {
        SetTimer(hwnd_, kFreeTimer, static_cast<UINT>(settings_.free_memory_after_s) * 1000u, nullptr);
    }
}

// Hidden long enough: close the browser, unless something is playing (Hide is also how you listen
// with the player out of sight). Then ask again after the same time.
void OverlayWindow::try_free_player() {
    if (!hidden_ || !player_) return;
    player_->get_snapshot([this](std::optional<PlayerSnapshot> snapshot) {
        if (!hidden_ || !player_) return;  // shown again while the page was answering
        if (snapshot && is_playing(*snapshot)) {
            arm_free_timer();
            return;
        }
        freeing_url_ = snapshot ? resume_url(*snapshot) : L"";
        PostMessageW(hwnd_, kFreePlayerMessage, 0, 0);
    });
}

void OverlayWindow::show_tray_menu() {
    TrayIcon::MenuState state;
    state.visible = !hidden_;
    state.click_through = click_through_;
    state.autostart = autostart_command(kAutostartName).has_value();
    switch (tray_->show_menu(state)) {
        case TrayIcon::kShowHide: set_hidden(!hidden_); break;
        case TrayIcon::kPlayClipboard: play_clipboard_link(); break;
        case TrayIcon::kClickThrough: set_click_through(!click_through_); break;
        case TrayIcon::kSettings: open_settings_window(); break;
        case TrayIcon::kExtensions:
            ShellExecuteW(nullptr, L"open", extensions_dir_.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case TrayIcon::kAutostart:
            if (!set_autostart(kAutostartName, own_command_line(), !state.autostart)) {
                MessageBoxW(nullptr, L"Windows didn't let SideQuest change the startup setting.", L"SideQuest",
                            MB_OK | MB_ICONWARNING);
            }
            break;
        case TrayIcon::kExit: DestroyWindow(hwnd_); break;
        default: break;
    }
}

void OverlayWindow::show_menu(POINT screen_point) {
    HMENU corners = CreatePopupMenu();
    const wchar_t* corner_names[] = {L"Round", L"Small round", L"Square"};
    for (int i = 0; i < 3; ++i) {
        const UINT checked = static_cast<int>(settings_.corners) == i ? MF_CHECKED : MF_UNCHECKED;
        AppendMenuW(corners, MF_STRING | checked, kMenuCorners + i, corner_names[i]);
    }

    // Click-through can always be undone from the tray icon, even without its hotkey. Back, YouTube
    // home and Hide are buttons on the bar.

    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, kMenuPlayClipboard, L"Play link from clipboard");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuTogglePlay, with_hotkey(L"Play / pause", Action::TogglePlay).c_str());
    AppendMenuW(menu, MF_STRING, kMenuBack, with_hotkey(action_label(Action::SeekBack, settings_.rewind_seconds, settings_.forward_seconds).c_str(), Action::SeekBack).c_str());
    AppendMenuW(menu, MF_STRING, kMenuForward, with_hotkey(action_label(Action::SeekForward, settings_.rewind_seconds, settings_.forward_seconds).c_str(), Action::SeekForward).c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(corners), L"Corners");
    AppendMenuW(menu, MF_STRING, kMenuClickThrough,
                with_hotkey(L"Click-through", Action::ToggleClickThrough).c_str());
    AppendMenuW(menu, MF_STRING, kMenuSettings, with_hotkey(L"Settings…", Action::ToggleSettings).c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuExit, L"Exit SideQuest");

    // Windows only closes a popup menu on an outside click if its owner is the foreground window.
    // Taking focus here is fine: the user just right-clicked the overlay on purpose.
    SetForegroundWindow(hwnd_);
    const UINT command = static_cast<UINT>(TrackPopupMenu(
        menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, screen_point.x, screen_point.y, 0,
        hwnd_, nullptr));
    DestroyMenu(menu);  // destroys the submenus too

    if (command >= kMenuCorners && command < kMenuCorners + 3) {
        settings_.corners = static_cast<Corners>(command - kMenuCorners);
        apply_look();
        save();
        return;
    }
    switch (command) {
        case kMenuPlayClipboard: play_clipboard_link(); break;
        case kMenuTogglePlay: do_action(Action::TogglePlay); break;
        case kMenuBack: do_action(Action::SeekBack); break;
        case kMenuForward: do_action(Action::SeekForward); break;
        case kMenuClickThrough: set_click_through(true); break;
        case kMenuSettings: open_settings_window(); break;
        case kMenuExit: DestroyWindow(hwnd_); break;
        default: break;
    }
}

}  // namespace sidequest::win
