#include "sidequest/win/settings_window.h"

#include "sidequest/win/resources.h"

#include <uxtheme.h>  // SetWindowTheme
#include <windowsx.h>

#include <algorithm>
#include <iterator>  // std::size
#include <stdexcept>

namespace sidequest::win {
namespace {

constexpr wchar_t kClassName[] = L"SideQuest.Settings";
constexpr wchar_t kBoxClassName[] = L"SideQuest.HotkeyBox";
constexpr wchar_t kSliderClassName[] = L"SideQuest.Slider";
constexpr int kResetId = 100;
constexpr int kCloseId = 101;
constexpr int kMemoryId = 102;
constexpr int kSeekId = 103;  // and 104: the Rewind and Forward step boxes

// Layout in pixels at 100% scaling. Two columns, each "label | box"; the General row has opacity on
// the left and free memory on the right, the hotkeys fill both columns.
constexpr int kClientWidth = 680;
constexpr int kMargin = 18;
constexpr int kColumnGap = 24;
constexpr int kColumnWidth = (kClientWidth - 2 * kMargin - kColumnGap) / 2;
constexpr int kBoxWidth = 160;
constexpr int kBoxHeight = 28;
constexpr int kHeadingHeight = 28;
constexpr int kGeneralHeight = 48;
constexpr int kIntroHeight = 36;
constexpr int kSectionGap = 12;
constexpr int kRowHeight = 36;
constexpr int kStatusHeight = 26;  // one line under the hotkeys: the current problem or hint
constexpr int kGeneralTop = kMargin + kHeadingHeight;                    // opacity | free memory
constexpr int kHotkeysTop = kGeneralTop + kGeneralHeight + kSectionGap;  // the "Hotkeys" heading
constexpr int kMemoryEditWidth = 80;
constexpr int kRowsTop = kHotkeysTop + kHeadingHeight + kIntroHeight;    // the first hotkey row
constexpr int kOpacityStep = 5;  // arrow keys and the mouse wheel
constexpr int kButtonWidth = 130;
constexpr int kButtonHeight = 30;

// Which action sits where: the player on the left, page and window on the right.
constexpr Action kLeftColumn[] = {Action::TogglePlay, Action::SeekBack, Action::SeekForward,
                                  Action::VolumeUp, Action::VolumeDown, Action::ToggleMute};
constexpr Action kRightColumn[] = {Action::PageBack, Action::YouTubeHome, Action::ToggleVisible,
                                   Action::OpacityUp, Action::OpacityDown, Action::ToggleClickThrough,
                                   Action::ToggleSettings};
// Under the player hotkeys, two more rows in the left column: the Rewind and Forward steps.
constexpr int kSeekRow = static_cast<int>(std::size(kLeftColumn));
constexpr int kRows = std::size(kRightColumn) > std::size(kLeftColumn) + 2 ? static_cast<int>(std::size(kRightColumn))
                                                                           : kSeekRow + 2;
static_assert(std::size(kLeftColumn) + std::size(kRightColumn) == kActionCount, "every action has a place");
constexpr int kButtonsTop = kRowsTop + kRows * kRowHeight + kStatusHeight + 8;
constexpr int kClientHeight = kButtonsTop + kButtonHeight + kMargin;

int column_left(int column) { return kMargin + column * (kColumnWidth + kColumnGap); }
int box_left(int column) { return column_left(column) + kColumnWidth - kBoxWidth; }

// Column and row of an action's hotkey box.
POINT slot_of(int action) {
    for (int r = 0; r < static_cast<int>(std::size(kLeftColumn)); ++r) {
        if (static_cast<int>(kLeftColumn[r]) == action) return POINT{0, r};
    }
    for (int r = 0; r < static_cast<int>(std::size(kRightColumn)); ++r) {
        if (static_cast<int>(kRightColumn[r]) == action) return POINT{1, r};
    }
    return POINT{0, 0};
}

std::wstring widen(const std::string& s) { return std::wstring(s.begin(), s.end()); }  // ASCII only

bool is_modifier_key(unsigned key) {
    switch (key) {
        case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT:
        case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
        case VK_MENU: case VK_LMENU: case VK_RMENU:
        case VK_LWIN: case VK_RWIN:
            return true;
        default:
            return false;
    }
}

// Which modifiers are held right now (GetKeyState: the high bit is set while a key is down).
unsigned held_modifiers() {
    unsigned mods = 0;
    if (GetKeyState(VK_CONTROL) < 0) mods |= kModCtrl;
    if (GetKeyState(VK_MENU) < 0) mods |= kModAlt;
    if (GetKeyState(VK_SHIFT) < 0) mods |= kModShift;
    if (GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0) mods |= kModWin;
    return mods;
}

void register_classes(HINSTANCE instance, WNDPROC window_proc, WNDPROC box_proc, WNDPROC slider_proc) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = window_proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClassName;
    // The app icon in the title bar and Alt+Tab (null in the unit tests, where there is none).
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(kAppIconId));
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        throw std::runtime_error("RegisterClassExW (settings) failed");
    }
    WNDCLASSEXW box{};
    box.cbSize = sizeof(box);
    box.lpfnWndProc = box_proc;
    box.hInstance = instance;
    box.hCursor = LoadCursorW(nullptr, IDC_HAND);
    box.lpszClassName = kBoxClassName;
    if (!RegisterClassExW(&box) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        throw std::runtime_error("RegisterClassExW (hotkey box) failed");
    }
    WNDCLASSEXW slider{};
    slider.cbSize = sizeof(slider);
    slider.style = CS_HREDRAW | CS_VREDRAW;
    slider.lpfnWndProc = slider_proc;
    slider.hInstance = instance;
    slider.hCursor = LoadCursorW(nullptr, IDC_HAND);
    slider.lpszClassName = kSliderClassName;
    if (!RegisterClassExW(&slider) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        throw std::runtime_error("RegisterClassExW (slider) failed");
    }
}

}  // namespace

SettingsWindow::SettingsWindow(HINSTANCE instance, HWND owner, const Hotkeys& current, int opacity,
                               int free_memory_after_s, int rewind_seconds, int forward_seconds,
                               Callbacks callbacks)
    : owner_(owner), hotkeys_(current), callbacks_(std::move(callbacks)), opacity_(opacity),
      free_memory_after_s_(free_memory_after_s), seek_seconds_{rewind_seconds, forward_seconds} {
    register_classes(instance, &SettingsWindow::window_proc, &SettingsWindow::box_proc,
                     &SettingsWindow::slider_proc);

    CreateWindowExW(0, kClassName, L"SideQuest settings", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
                    CW_USEDEFAULT, CW_USEDEFAULT, 100, 100, owner, nullptr, instance, this);
    if (!hwnd_) {
        throw std::runtime_error("CreateWindowExW (settings) failed");
    }
    dpi_ = GetDpiForWindow(hwnd_);
    make_fonts();
    create_children();
    apply_theme();

    // Size: the client area we want, plus whatever the title bar and borders take at this DPI.
    RECT r{0, 0, scaled(kClientWidth), scaled(kClientHeight)};
    AdjustWindowRectExForDpi(&r, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, FALSE, 0, dpi_);
    // Centred on the monitor the overlay is on.
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTOPRIMARY), &mi);
    const int w = r.right - r.left;
    const int h = r.bottom - r.top;
    SetWindowPos(hwnd_, nullptr, (mi.rcWork.left + mi.rcWork.right - w) / 2,
                 (mi.rcWork.top + mi.rcWork.bottom - h) / 2, w, h, SWP_NOZORDER);
    layout();
    refresh();
    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
}

SettingsWindow::~SettingsWindow() {
    if (hwnd_) DestroyWindow(hwnd_);
    if (background_brush_) DeleteObject(background_brush_);
    if (control_brush_) DeleteObject(control_brush_);
    if (font_) DeleteObject(font_);
    if (small_font_) DeleteObject(small_font_);
    if (heading_font_) DeleteObject(heading_font_);
}

void SettingsWindow::bring_to_front() {
    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
}

void SettingsWindow::make_fonts() {
    if (font_) DeleteObject(font_);
    if (small_font_) DeleteObject(small_font_);
    if (heading_font_) DeleteObject(heading_font_);
    auto make = [this](int size, int weight = FW_NORMAL) {
        return CreateFontW(-scaled(size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                           L"Segoe UI");
    };
    font_ = make(14);
    small_font_ = make(12);
    heading_font_ = make(15, FW_SEMIBOLD);
}

void SettingsWindow::create_children() {
    HINSTANCE instance = reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(hwnd_, GWLP_HINSTANCE));
    for (int i = 0; i < kActionCount; ++i) {
        // The control ID (the HMENU argument for child windows) is the row index.
        boxes_[i] = CreateWindowExW(0, kBoxClassName, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 10, 10,
                                    hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(i)), instance, nullptr);
    }
    slider_ = CreateWindowExW(0, kSliderClassName, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 10, 10, hwnd_,
                              nullptr, instance, nullptr);
    // ES_NUMBER: digits only. (Its starting text sends one EN_CHANGE during creation: see WM_COMMAND.)
    memory_edit_ = CreateWindowExW(0, L"EDIT", std::to_wstring(free_memory_after_s_).c_str(),
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_NUMBER | ES_RIGHT | ES_AUTOHSCROLL,
                                   0, 0, 10, 10, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kMemoryId)),
                                   instance, nullptr);
    SendMessageW(memory_edit_, EM_SETLIMITTEXT, 5, 0);  // up to 99999; the setting caps at a day
    for (int i = 0; i < 2; ++i) {
        seek_edits_[i] = CreateWindowExW(0, L"EDIT", std::to_wstring(seek_seconds_[i]).c_str(),
                                         WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_NUMBER | ES_RIGHT | ES_AUTOHSCROLL,
                                         0, 0, 10, 10, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kSeekId + i)),
                                         instance, nullptr);
        SendMessageW(seek_edits_[i], EM_SETLIMITTEXT, 3, 0);  // up to 999; the setting caps at 600
    }
    reset_button_ = CreateWindowExW(0, L"BUTTON", L"Reset hotkeys", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                    0, 0, 10, 10, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kResetId)), instance, nullptr);
    close_button_ = CreateWindowExW(0, L"BUTTON", L"Close", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10,
                                    10, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCloseId)), instance, nullptr);
}

void SettingsWindow::layout() {
    // General: the slider in the left column's box place, the seconds box in the right column's.
    SetWindowPos(slider_, nullptr, scaled(box_left(0)), scaled(kGeneralTop + (kGeneralHeight - kBoxHeight) / 2),
                 scaled(kBoxWidth), scaled(kBoxHeight), SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(memory_edit_, nullptr, scaled(box_left(1)), scaled(kGeneralTop), scaled(kMemoryEditWidth),
                 scaled(24), SWP_NOZORDER | SWP_NOACTIVATE);
    SendMessageW(memory_edit_, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
    for (int i = 0; i < 2; ++i) {
        SetWindowPos(seek_edits_[i], nullptr, scaled(box_left(0)),
                     scaled(kRowsTop + (kSeekRow + i) * kRowHeight + (kRowHeight - 24) / 2), scaled(kMemoryEditWidth),
                     scaled(24), SWP_NOZORDER | SWP_NOACTIVATE);
        SendMessageW(seek_edits_[i], WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
    }
    for (int i = 0; i < kActionCount; ++i) {
        const POINT slot = slot_of(i);
        const int row_top = scaled(kRowsTop + slot.y * kRowHeight);
        SetWindowPos(boxes_[i], nullptr, scaled(box_left(slot.x)), row_top + scaled((kRowHeight - kBoxHeight) / 2),
                     scaled(kBoxWidth), scaled(kBoxHeight), SWP_NOZORDER | SWP_NOACTIVATE);
    }
    const int buttons_top = scaled(kButtonsTop);
    SetWindowPos(reset_button_, nullptr, scaled(kMargin), buttons_top, scaled(kButtonWidth),
                 scaled(kButtonHeight), SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(close_button_, nullptr, scaled(kClientWidth - kMargin - kButtonWidth), buttons_top,
                 scaled(kButtonWidth), scaled(kButtonHeight), SWP_NOZORDER | SWP_NOACTIVATE);
    SendMessageW(reset_button_, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
    SendMessageW(close_button_, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
}

void SettingsWindow::apply_theme() {
    dark_ = apps_use_dark_theme();
    palette_ = palette(dark_);
    if (background_brush_) DeleteObject(background_brush_);
    background_brush_ = CreateSolidBrush(palette_.background);
    if (control_brush_) DeleteObject(control_brush_);
    control_brush_ = CreateSolidBrush(palette_.control);
    set_dark_title_bar(hwnd_, dark_);
    // The system's own dark style for push buttons (the same name Explorer uses).
    const wchar_t* button_theme = dark_ ? L"DarkMode_Explorer" : nullptr;
    SetWindowTheme(reset_button_, button_theme, nullptr);
    SetWindowTheme(close_button_, button_theme, nullptr);
    InvalidateRect(hwnd_, nullptr, TRUE);
    for (HWND box : boxes_) InvalidateRect(box, nullptr, TRUE);
    InvalidateRect(slider_, nullptr, TRUE);
    InvalidateRect(memory_edit_, nullptr, TRUE);
    for (HWND edit : seek_edits_) InvalidateRect(edit, nullptr, TRUE);
}

void SettingsWindow::refresh() {
    const auto working = callbacks_.working ? callbacks_.working() : std::array<bool, kActionCount>{};
    for (int i = 0; i < kActionCount; ++i) {
        std::wstring& problem = problems_[i];
        problem.clear();
        if (i == capturing_) {
            problem = hint_;
        } else if (const int other = conflicting_action(hotkeys_, i); other >= 0) {
            problem = L"Also used for " + label(other);
        } else if (!hotkeys_[i].empty() && !working[i]) {
            problem = L"Windows refused it: another app may be using it";
        }
        InvalidateRect(boxes_[i], nullptr, FALSE);
    }
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void SettingsWindow::start_capture(int index) {
    if (capturing_ == index) return;
    if (capturing_ >= 0) stop_capture();
    capturing_ = index;
    live_modifiers_ = 0;
    hint_.clear();
    // Global hotkeys are caught by Windows before any window sees the keys, so they must be
    // switched off while recording; otherwise pressing the current combination would trigger it.
    if (callbacks_.capturing) callbacks_.capturing(true);
    refresh();
}

void SettingsWindow::stop_capture() {
    if (capturing_ < 0) return;
    capturing_ = -1;
    hint_.clear();
    if (callbacks_.capturing) callbacks_.capturing(false);
    refresh();
}

void SettingsWindow::on_key(unsigned key) {
    const unsigned mods = held_modifiers();
    if (is_modifier_key(key)) {
        live_modifiers_ = mods;
        InvalidateRect(boxes_[capturing_], nullptr, FALSE);
        return;
    }
    if (mods == 0 && key == VK_ESCAPE) {
        stop_capture();
        SetFocus(hwnd_);
        return;
    }
    if (mods == 0 && (key == VK_BACK || key == VK_DELETE)) {
        commit(Hotkey{});
        return;
    }
    const Hotkey hotkey{mods, key};
    switch (check_hotkey(hotkey)) {
        case HotkeyProblem::UnsupportedKey: hint_ = L"That key can't be used"; refresh(); return;
        case HotkeyProblem::NeedsModifier: hint_ = L"Add Ctrl, Alt, Shift or Win"; refresh(); return;
        case HotkeyProblem::None: break;
    }
    Hotkeys proposed = hotkeys_;
    proposed[capturing_] = hotkey;
    if (const int other = conflicting_action(proposed, capturing_); other >= 0) {
        hint_ = L"Already used for " + label(other);
        refresh();
        return;
    }
    commit(hotkey);
}

void SettingsWindow::commit(const Hotkey& hotkey) {
    hotkeys_[capturing_] = hotkey;
    if (callbacks_.changed) callbacks_.changed(hotkeys_);
    stop_capture();  // switches the hotkeys back on, then refresh() shows which ones work
    SetFocus(hwnd_);
}

LRESULT CALLBACK SettingsWindow::window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<SettingsWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
    if (msg == WM_NCDESTROY) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        self->hwnd_ = nullptr;
        if (self->callbacks_.closed) self->callbacks_.closed();  // the owner deletes us later, not now
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    return self->handle(msg, wp, lp);
}

// The boxes have no object of their own: their parent's object handles them, and the control ID
// says which row a box is.
LRESULT CALLBACK SettingsWindow::box_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* self = reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(GetParent(hwnd), GWLP_USERDATA));
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
    return self->handle_box(GetDlgCtrlID(hwnd), hwnd, msg, wp, lp);
}

LRESULT SettingsWindow::handle(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_COMMAND:
            if (LOWORD(wp) == kResetId) {
                stop_capture();
                hotkeys_ = default_hotkeys();
                if (callbacks_.changed) callbacks_.changed(hotkeys_);
                refresh();
            } else if (LOWORD(wp) == kCloseId) {
                DestroyWindow(hwnd_);
            } else if (LOWORD(wp) == kMemoryId && HIWORD(wp) == EN_CHANGE) {
                // The edit box sends EN_CHANGE once while it is being created, before CreateWindowExW
                // has returned its handle into memory_edit_. Reading memory_edit_ then read nothing,
                // so opening Settings saved 0 ("never"). Skip that one; lParam is the box itself.
                if (!memory_edit_) return 0;
                wchar_t text[16]{};
                GetWindowTextW(reinterpret_cast<HWND>(lp), text, 16);
                // ES_NUMBER allows only digits (pasting can still bring others: wcstol stops there).
                const int seconds = std::clamp(static_cast<int>(wcstol(text, nullptr, 10)), 0, kMaxFreeMemoryAfterS);
                if (seconds != free_memory_after_s_) {
                    free_memory_after_s_ = seconds;
                    if (callbacks_.free_memory_changed) callbacks_.free_memory_changed(seconds);
                }
                InvalidateRect(hwnd_, nullptr, TRUE);  // the "0 = never" note
            } else if (LOWORD(wp) == kSeekId || LOWORD(wp) == kSeekId + 1) {
                const int i = LOWORD(wp) - kSeekId;  // 0 Rewind, 1 Forward
                if (!seek_edits_[i]) return 0;  // the creation-time EN_CHANGE, as above
                if (HIWORD(wp) == EN_CHANGE) {
                    wchar_t text[16]{};
                    GetWindowTextW(reinterpret_cast<HWND>(lp), text, 16);
                    if (text[0] == L'\0') return 0;  // cleared to type a new number: keep the old one
                    const int seconds =
                        std::clamp(static_cast<int>(wcstol(text, nullptr, 10)), kMinSeekSeconds, kMaxSeekSeconds);
                    if (seconds != seek_seconds_[i]) {
                        seek_seconds_[i] = seconds;
                        if (callbacks_.seek_changed) callbacks_.seek_changed(seek_seconds_[0], seek_seconds_[1]);
                    }
                    InvalidateRect(hwnd_, nullptr, TRUE);  // the Rewind / Forward labels show the step
                } else if (HIWORD(wp) == EN_KILLFOCUS) {
                    // Typed 0, 900 or nothing: show the value actually used (1, 600 or the old one).
                    SetWindowTextW(seek_edits_[i], std::to_wstring(seek_seconds_[i]).c_str());
                }
            }
            return 0;

        case WM_CTLCOLOREDIT: {  // the seconds box in the theme's colours
            HDC dc = reinterpret_cast<HDC>(wp);
            SetTextColor(dc, palette_.text);
            SetBkColor(dc, palette_.control);
            return reinterpret_cast<LRESULT>(control_brush_);
        }

        case WM_LBUTTONDOWN:  // a click on empty space ends recording
            stop_capture();
            SetFocus(hwnd_);
            return 0;

        // A mouse side button while recording, with the cursor anywhere over the window.
        // Returning TRUE without DefWindowProc also stops it turning into a "Back" app command.
        case WM_XBUTTONDOWN:
            if (capturing_ >= 0) on_key(GET_XBUTTON_WPARAM(wp) == XBUTTON1 ? kMouseBack : kMouseForward);
            return TRUE;
        case WM_XBUTTONUP:
            return TRUE;

        case WM_CTLCOLORBTN:  // the area around the buttons' rounded corners
            return reinterpret_cast<LRESULT>(background_brush_);

        case WM_ERASEBKGND: {
            RECT r{};
            GetClientRect(hwnd_, &r);
            FillRect(reinterpret_cast<HDC>(wp), &r, background_brush_);
            return 1;
        }

        case WM_PAINT:
            paint();
            return 0;

        case WM_DPICHANGED: {
            dpi_ = HIWORD(wp);
            make_fonts();
            const auto* r = reinterpret_cast<const RECT*>(lp);
            SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            layout();
            InvalidateRect(hwnd_, nullptr, TRUE);
            return 0;
        }

        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) stop_capture();  // never leave hotkeys switched off
            break;

        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}

LRESULT SettingsWindow::handle_box(int index, HWND box, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_LBUTTONDOWN:
            SetFocus(box);
            start_capture(index);
            return 0;

        case WM_KILLFOCUS:
            if (capturing_ == index) stop_capture();
            return 0;

        case WM_GETDLGCODE:
            return DLGC_WANTALLKEYS;

        // WM_SYSKEYDOWN is what Windows sends for keys pressed with Alt (and for F10). Handling it
        // here, without DefWindowProc, also stops Alt+Space from opening the window menu.
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            if (capturing_ == index) on_key(static_cast<unsigned>(wp));
            return 0;

        case WM_KEYUP:
        case WM_SYSKEYUP:
            if (capturing_ == index) {
                live_modifiers_ = held_modifiers();
                InvalidateRect(box, nullptr, FALSE);
            }
            return 0;

        case WM_CHAR:
        case WM_SYSCHAR:
            return 0;

        case WM_XBUTTONDOWN:  // a mouse side button with the cursor over the box
            if (capturing_ == index) on_key(GET_XBUTTON_WPARAM(wp) == XBUTTON1 ? kMouseBack : kMouseForward);
            return TRUE;
        case WM_XBUTTONUP:
            return TRUE;

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT:
            paint_box(index, box);
            return 0;

        default:
            break;
    }
    return DefWindowProcW(box, msg, wp, lp);
}

void SettingsWindow::paint() {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(hwnd_, &ps);
    SetBkMode(dc, TRANSPARENT);
    const int right = scaled(kClientWidth - kMargin);
    auto label_rect = [this](int column, int top, int height) {
        return RECT{scaled(column_left(column)), scaled(top), scaled(box_left(column) - 8), scaled(top + height)};
    };

    HGDIOBJ old_font = SelectObject(dc, heading_font_);
    SetTextColor(dc, palette_.text);
    RECT general{scaled(kMargin), scaled(kMargin), right, scaled(kMargin + kHeadingHeight)};
    DrawTextW(dc, L"General", -1, &general, DT_SINGLELINE | DT_TOP | DT_NOPREFIX);
    RECT hotkeys{scaled(kMargin), scaled(kHotkeysTop), right, scaled(kHotkeysTop + kHeadingHeight)};
    DrawTextW(dc, L"Hotkeys", -1, &hotkeys, DT_SINGLELINE | DT_TOP | DT_NOPREFIX);

    // General, left: opacity. Right: free memory, its note under the label and the seconds box.
    SelectObject(dc, font_);
    const std::wstring opacity = L"Opacity: " + std::to_wstring(opacity_) + L"%";
    RECT opacity_label = label_rect(0, kGeneralTop, kGeneralHeight);
    DrawTextW(dc, opacity.c_str(), -1, &opacity_label, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    RECT memory_label = label_rect(1, kGeneralTop, 24);
    DrawTextW(dc, L"Free memory after", -1, &memory_label, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    RECT unit{scaled(box_left(1) + kMemoryEditWidth + 8), scaled(kGeneralTop), right, scaled(kGeneralTop + 24)};
    DrawTextW(dc, L"seconds", -1, &unit, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    SelectObject(dc, small_font_);
    SetTextColor(dc, palette_.dim_text);
    RECT memory_note{scaled(column_left(1)), scaled(kGeneralTop + 26), right, scaled(kGeneralTop + kGeneralHeight)};
    DrawTextW(dc, free_memory_after_s_ == 0 ? L"Never (0)" : L"while hidden and not playing; 0 = never", -1,
              &memory_note, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);

    RECT intro{scaled(kMargin), scaled(kHotkeysTop + kHeadingHeight), right, scaled(kRowsTop)};
    DrawTextW(dc,
              L"These work while your game has focus. Click a box, then press keys or a mouse "
              L"side button. Backspace removes a hotkey, Esc cancels.",
              -1, &intro, DT_WORDBREAK | DT_NOPREFIX);

    SelectObject(dc, font_);
    SetTextColor(dc, palette_.text);
    std::wstring status;  // the hint while recording, else the first problem
    int more = 0;
    for (int i = 0; i < kActionCount; ++i) {
        const POINT slot = slot_of(i);
        RECT label = label_rect(slot.x, kRowsTop + slot.y * kRowHeight, kRowHeight);
        DrawTextW(dc, this->label(i).c_str(), -1, &label,
                  DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
        if (problems_[i].empty()) continue;
        if (status.empty()) {
            status = i == capturing_ ? problems_[i] : this->label(i) + L": " + problems_[i];
        } else {
            ++more;
        }
    }
    // The step rows under the player hotkeys: "Rewind by [5] seconds", "Forward by [15] seconds".
    const wchar_t* seek_names[] = {L"Rewind by", L"Forward by"};
    for (int s = 0; s < 2; ++s) {
        const int seek_top = kRowsTop + (kSeekRow + s) * kRowHeight;
        RECT seek_label = label_rect(0, seek_top, kRowHeight);
        DrawTextW(dc, seek_names[s], -1, &seek_label, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
        RECT seek_unit{scaled(box_left(0) + kMemoryEditWidth + 8), scaled(seek_top),
                       scaled(column_left(0) + kColumnWidth), scaled(seek_top + kRowHeight)};
        DrawTextW(dc, L"seconds", -1, &seek_unit, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    }
    if (more > 0) status += L" (and " + std::to_wstring(more) + L" more, outlined)";
    // The version between the two buttons at the bottom.
    SelectObject(dc, small_font_);
    SetTextColor(dc, palette_.dim_text);
    RECT version{scaled(kMargin + kButtonWidth), scaled(kButtonsTop), scaled(kClientWidth - kMargin - kButtonWidth),
                 scaled(kButtonsTop + kButtonHeight)};
    DrawTextW(dc, L"SideQuest " TEXT(SIDEQUEST_VERSION), -1, &version, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX);
    if (!status.empty()) {
        SelectObject(dc, small_font_);
        SetTextColor(dc, palette_.warning);
        const int top = kRowsTop + kRows * kRowHeight;
        RECT line{scaled(kMargin), scaled(top), right, scaled(top + kStatusHeight)};
        DrawTextW(dc, status.c_str(), -1, &line, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
    SelectObject(dc, old_font);
    EndPaint(hwnd_, &ps);
}

void SettingsWindow::paint_box(int index, HWND box) {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(box, &ps);
    RECT r{};
    GetClientRect(box, &r);
    FillRect(dc, &r, background_brush_);

    const bool active = capturing_ == index;
    HBRUSH fill = CreateSolidBrush(palette_.control);
    // Accent while recording, warning colour when the hotkey has a problem (said under the grid).
    const bool problem = !active && !problems_[index].empty();
    const COLORREF outline = active ? palette_.accent : problem ? palette_.warning : palette_.dim_text;
    HPEN pen = CreatePen(PS_SOLID, active || problem ? scaled(2) : 1, outline);
    HGDIOBJ old_brush = SelectObject(dc, fill);
    HGDIOBJ old_pen = SelectObject(dc, pen);
    const int radius = scaled(8);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius, radius);
    SelectObject(dc, old_pen);
    SelectObject(dc, old_brush);
    DeleteObject(pen);
    DeleteObject(fill);

    std::wstring text;
    if (active) {
        const std::string held = format_hotkey(Hotkey{live_modifiers_, 'X'});  // "Ctrl+Alt+X"
        text = live_modifiers_ ? widen(held.substr(0, held.size() - 1)) + L"…" : L"Press keys…";
    } else {
        text = hotkeys_[index].empty() ? L"None" : widen(format_hotkey(hotkeys_[index]));
    }
    HGDIOBJ old_font = SelectObject(dc, font_);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, active || !hotkeys_[index].empty() ? palette_.text : palette_.dim_text);
    DrawTextW(dc, text.c_str(), -1, &r, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX);
    SelectObject(dc, old_font);
    EndPaint(box, &ps);
}

// ---- the opacity slider ----

LRESULT CALLBACK SettingsWindow::slider_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* self = reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(GetParent(hwnd), GWLP_USERDATA));
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
    // The first messages (WM_NCCREATE, WM_CREATE) arrive INSIDE CreateWindowExW, before it returns
    // the handle into slider_. Without this line they went to DefWindowProc(nullptr), WM_NCCREATE
    // failed, and Windows silently cancelled the slider (bug found by the user: no slider shown).
    self->slider_ = hwnd;
    return self->handle_slider(msg, wp, lp);
}

LRESULT SettingsWindow::handle_slider(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_LBUTTONDOWN:
            // Capture: keep getting mouse moves while the button is held, even outside the slider.
            SetFocus(slider_);
            SetCapture(slider_);
            dragging_ = true;
            set_opacity_from_x(GET_X_LPARAM(lp), false);
            return 0;

        case WM_MOUSEMOVE:
            if (dragging_) set_opacity_from_x(GET_X_LPARAM(lp), false);
            return 0;

        case WM_LBUTTONUP:
            if (dragging_) {
                dragging_ = false;
                ReleaseCapture();
                set_opacity_from_x(GET_X_LPARAM(lp), true);  // the value to save
            }
            return 0;

        case WM_CAPTURECHANGED:  // capture taken away (Alt+Tab while dragging): keep what we have
            if (dragging_) {
                dragging_ = false;
                set_opacity(opacity_, true);
            }
            return 0;

        case WM_KEYDOWN:
            switch (wp) {
                case VK_LEFT: case VK_DOWN: set_opacity(opacity_ - kOpacityStep, true); break;
                case VK_RIGHT: case VK_UP: set_opacity(opacity_ + kOpacityStep, true); break;
                case VK_HOME: set_opacity(kMinOpacity, true); break;
                case VK_END: set_opacity(100, true); break;
                default: break;
            }
            return 0;

        case WM_MOUSEWHEEL:
            set_opacity(opacity_ + (GET_WHEEL_DELTA_WPARAM(wp) > 0 ? kOpacityStep : -kOpacityStep), true);
            return 0;

        case WM_GETDLGCODE:
            return DLGC_WANTARROWS;

        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            InvalidateRect(slider_, nullptr, FALSE);  // the thumb shows a ring while focused
            return 0;

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT:
            paint_slider();
            return 0;

        default:
            break;
    }
    return DefWindowProcW(slider_, msg, wp, lp);
}

// The track runs between the centres of the thumb at its two ends, so the thumb never sticks out.
void SettingsWindow::set_opacity_from_x(int x, bool final) {
    RECT r{};
    GetClientRect(slider_, &r);
    const int inset = scaled(9);
    const int span = std::max(1, static_cast<int>(r.right) - 2 * inset);
    const int pos = std::clamp(x - inset, 0, span);
    set_opacity(kMinOpacity + (pos * (100 - kMinOpacity) + span / 2) / span, final);
}

void SettingsWindow::show_opacity(int percent) {
    if (dragging_ || percent == opacity_) return;  // the user's own drag wins
    opacity_ = percent;
    InvalidateRect(slider_, nullptr, FALSE);
    RECT label{scaled(kMargin), scaled(kGeneralTop), scaled(box_left(0)), scaled(kGeneralTop + kGeneralHeight)};
    InvalidateRect(hwnd_, &label, TRUE);
}

void SettingsWindow::set_opacity(int percent, bool final) {
    percent = std::clamp(percent, kMinOpacity, 100);
    const bool changed = percent != opacity_;
    opacity_ = percent;
    if (changed) {
        InvalidateRect(slider_, nullptr, FALSE);
        RECT label{scaled(kMargin), scaled(kGeneralTop), scaled(box_left(0)), scaled(kGeneralTop + kGeneralHeight)};
        InvalidateRect(hwnd_, &label, TRUE);
    }
    if ((changed || final) && callbacks_.opacity_changed) callbacks_.opacity_changed(opacity_, final);
}

void SettingsWindow::paint_slider() {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(slider_, &ps);
    RECT r{};
    GetClientRect(slider_, &r);
    // Drawn into a memory bitmap first and copied in one go, so dragging doesn't flicker.
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, r.right, r.bottom);
    HGDIOBJ old_bitmap = SelectObject(mem, bitmap);
    FillRect(mem, &r, background_brush_);

    const int inset = scaled(9);
    const int span = std::max(1, static_cast<int>(r.right) - 2 * inset);
    const int thumb_x = inset + (opacity_ - kMinOpacity) * span / (100 - kMinOpacity);
    const int mid = r.bottom / 2;
    const int track = std::max(2, scaled(4));

    HGDIOBJ old_pen = SelectObject(mem, GetStockObject(NULL_PEN));
    HBRUSH rest = CreateSolidBrush(palette_.dim_text);
    HBRUSH done = CreateSolidBrush(palette_.accent);
    HGDIOBJ old_brush = SelectObject(mem, rest);
    RoundRect(mem, inset, mid - track / 2, inset + span + 1, mid + track / 2 + 1, track, track);
    SelectObject(mem, done);
    RoundRect(mem, inset, mid - track / 2, thumb_x + 1, mid + track / 2 + 1, track, track);

    const int radius = scaled(8);
    const bool focused = GetFocus() == slider_;
    HPEN ring = CreatePen(PS_SOLID, scaled(2), palette_.text);
    if (focused) SelectObject(mem, ring);
    Ellipse(mem, thumb_x - radius, mid - radius, thumb_x + radius + 1, mid + radius + 1);

    SelectObject(mem, old_brush);
    SelectObject(mem, old_pen);
    DeleteObject(ring);
    DeleteObject(done);
    DeleteObject(rest);
    BitBlt(dc, 0, 0, r.right, r.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old_bitmap);
    DeleteObject(bitmap);
    DeleteDC(mem);
    EndPaint(slider_, &ps);
}

}  // namespace sidequest::win
