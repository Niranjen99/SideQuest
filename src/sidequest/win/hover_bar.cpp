#include "sidequest/win/hover_bar.h"

#include <dwmapi.h>
#include <windowsx.h>

#include <stdexcept>

namespace sidequest::win {
namespace {

constexpr wchar_t kClassName[] = L"SideQuest.Bar";

void register_class(HINSTANCE instance, WNDPROC proc) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_SIZEALL);  // says "drag me"
    wc.lpszClassName = kClassName;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        throw std::runtime_error("RegisterClassExW (bar) failed");
    }
}

}  // namespace

HoverBar::HoverBar(HINSTANCE instance, HWND owner) : owner_(owner) {
    register_class(instance, &HoverBar::window_proc);
    // WS_EX_LAYERED so it can follow the overlay's opacity. Owner = the overlay (not a parent: an
    // owned window is a separate top-level window, so it can sit above the browser child).
    CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED, kClassName, L"", WS_POPUP,
                    0, 0, 10, 10, owner, nullptr, instance, this);
    if (!hwnd_) {
        throw std::runtime_error("CreateWindowExW (bar) failed");
    }
    SetLayeredWindowAttributes(hwnd_, 0, 255, LWA_ALPHA);
    const int square = DWMWCP_DONOTROUND;  // it sits inside the overlay's rounded corners
    DwmSetWindowAttribute(hwnd_, DWMWA_WINDOW_CORNER_PREFERENCE, &square, sizeof square);
}

HoverBar::~HoverBar() {
    if (hwnd_) DestroyWindow(hwnd_);
}

void HoverBar::place(const RECT& r) {
    SetWindowPos(hwnd_, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                 SWP_NOZORDER | SWP_NOACTIVATE);
}

void HoverBar::show() {
    if (visible_) return;
    visible_ = true;
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
}

void HoverBar::hide() {
    if (!visible_) return;
    visible_ = false;
    ShowWindow(hwnd_, SW_HIDE);
}

void HoverBar::set_text(const std::wstring& text) {
    if (text == text_) return;
    text_ = text;
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void HoverBar::set_alpha(BYTE alpha) {
    SetLayeredWindowAttributes(hwnd_, 0, alpha, LWA_ALPHA);
}

void HoverBar::set_click_through(bool on) {
    LONG_PTR ex = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
    ex = on ? (ex | WS_EX_TRANSPARENT) : (ex & ~WS_EX_TRANSPARENT);
    SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, ex);
}

void HoverBar::set_theme(const Palette& p, UINT dpi) {
    palette_ = p;
    dpi_ = dpi;
    InvalidateRect(hwnd_, nullptr, FALSE);
}

LRESULT CALLBACK HoverBar::window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<HoverBar*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<HoverBar*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
    if (msg == WM_NCDESTROY) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        self->hwnd_ = nullptr;
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    return self->handle(msg, wp, lp);
}

LRESULT HoverBar::handle(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;  // never take focus from the game

        case WM_LBUTTONDOWN: {
            // Start moving the OVERLAY, not the bar: release our mouse capture and tell the overlay
            // "the user pressed on your title bar". Windows then runs its normal move loop for the
            // overlay, and the overlay moves the bar along in WM_MOVE.
            POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ClientToScreen(hwnd_, &p);
            ReleaseCapture();
            SendMessageW(owner_, WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(p.x, p.y));
            return 0;
        }

        case WM_RBUTTONUP: {
            POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ClientToScreen(hwnd_, &p);
            PostMessageW(owner_, kMenuMessage, 0, MAKELPARAM(p.x, p.y));
            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT:
            paint();
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}

void HoverBar::paint() {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(hwnd_, &ps);
    RECT client{};
    GetClientRect(hwnd_, &client);
    HBRUSH background = CreateSolidBrush(palette_.background);
    FillRect(dc, &client, background);
    DeleteObject(background);

    HFONT font = CreateFontW(-MulDiv(12, static_cast<int>(dpi_), 96), 0, 0, 0, FW_NORMAL, FALSE, FALSE,
                             FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HGDIOBJ old_font = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, palette_.text);
    const int pad = MulDiv(10, static_cast<int>(dpi_), 96);
    RECT text_rect{pad, 0, client.right - pad, client.bottom};
    DrawTextW(dc, text_.c_str(), -1, &text_rect, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(dc, old_font);
    DeleteObject(font);
    EndPaint(hwnd_, &ps);
}

}  // namespace sidequest::win
