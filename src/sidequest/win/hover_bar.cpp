#include "sidequest/win/hover_bar.h"

#include <dwmapi.h>
#include <windowsx.h>

#include <stdexcept>

namespace sidequest::win {
namespace {

constexpr wchar_t kClassName[] = L"SideQuest.Bar";
constexpr int kButtonWidth = 34;          // at 100% display scaling
constexpr BYTE kBackgroundAlpha = 190;    // about 3/4: the page shows through, text stays readable
constexpr BYTE kHotAlpha = 220;           // the button under the mouse
// Segoe MDL2 Assets ships with Windows 10 and 11; these are its Back, Home and ChromeMinimize glyphs.
constexpr wchar_t kIconFont[] = L"Segoe MDL2 Assets";
constexpr const wchar_t* kGlyphs[HoverBar::kButtonCount] = {L"", L"", L""};

void register_class(HINSTANCE instance, WNDPROC proc) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = proc;
    wc.hInstance = instance;
    wc.hCursor = nullptr;  // WM_SETCURSOR picks: arrow over a button, "move" elsewhere
    wc.lpszClassName = kClassName;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        throw std::runtime_error("RegisterClassExW (bar) failed");
    }
}

// a and b mixed: weight 0 = a, 255 = b.
COLORREF mix(COLORREF a, COLORREF b, int weight) {
    auto channel = [&](int ca, int cb) { return static_cast<BYTE>((ca * (255 - weight) + cb * weight) / 255); };
    return RGB(channel(GetRValue(a), GetRValue(b)), channel(GetGValue(a), GetGValue(b)),
               channel(GetBValue(a), GetBValue(b)));
}

// A 32-bit DIB pixel (blue, green, red, alpha in memory) has the colour c, alpha ignored.
bool same_rgb(DWORD pixel, COLORREF c) {
    const DWORD rgb = (DWORD{GetRValue(c)} << 16) | (DWORD{GetGValue(c)} << 8) | DWORD{GetBValue(c)};
    return (pixel & 0x00FFFFFF) == rgb;
}

HFONT make_font(int height, const wchar_t* face) {
    // ANTIALIASED (grey) not CLEARTYPE: ClearType's coloured edges assume an opaque background.
    return CreateFontW(-height, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
}

}  // namespace

HoverBar::HoverBar(HINSTANCE instance, HWND owner) : owner_(owner) {
    register_class(instance, &HoverBar::window_proc);
    // WS_EX_LAYERED for per-pixel alpha. Owner = the overlay (not a parent: an owned window is a
    // separate top-level window, so it can sit above the browser child).
    CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED, kClassName, L"", WS_POPUP,
                    0, 0, 10, 10, owner, nullptr, instance, this);
    if (!hwnd_) {
        throw std::runtime_error("CreateWindowExW (bar) failed");
    }
    const int square = DWMWCP_DONOTROUND;  // it sits inside the overlay's rounded corners
    DwmSetWindowAttribute(hwnd_, DWMWA_WINDOW_CORNER_PREFERENCE, &square, sizeof square);
    render();
}

HoverBar::~HoverBar() {
    if (hwnd_) DestroyWindow(hwnd_);
}

void HoverBar::place(const RECT& r) {
    const SIZE size{r.right - r.left, r.bottom - r.top};
    pos_ = POINT{r.left, r.top};
    if (size.cx != size_.cx || size.cy != size_.cy) {
        size_ = size;
        render();  // also moves it
    } else {
        SetWindowPos(hwnd_, nullptr, r.left, r.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

void HoverBar::show() {
    if (visible_) return;
    visible_ = true;
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
}

void HoverBar::hide() {
    if (!visible_) return;
    visible_ = false;
    hot_ = kNone;  // the mouse may be somewhere else when it comes back
    ShowWindow(hwnd_, SW_HIDE);
    render();
}

void HoverBar::set_text(const std::wstring& text) {
    if (text == text_) return;
    text_ = text;
    render();
}

void HoverBar::set_back_enabled(bool enabled) {
    if (enabled == back_enabled_) return;
    back_enabled_ = enabled;
    render();
}

void HoverBar::set_alpha(BYTE alpha) {
    if (alpha == alpha_) return;
    alpha_ = alpha;
    render();
}

void HoverBar::set_click_through(bool on) {
    LONG_PTR ex = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
    ex = on ? (ex | WS_EX_TRANSPARENT) : (ex & ~WS_EX_TRANSPARENT);
    SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, ex);
}

void HoverBar::set_theme(const Palette& p, UINT dpi) {
    palette_ = p;
    dpi_ = dpi;
    render();
}

RECT HoverBar::button_rect(int button) const {
    const int w = MulDiv(kButtonWidth, static_cast<int>(dpi_), 96);
    const int right = size_.cx - (kButtonCount - 1 - button) * w;  // Back, Home, Hide from left to right
    return RECT{right - w, 0, right, size_.cy};
}

int HoverBar::button_at(POINT p) const {
    for (int b = 0; b < kButtonCount; ++b) {
        const RECT r = button_rect(b);
        if (PtInRect(&r, p)) return b;
    }
    return kNone;
}

void HoverBar::set_hot(int button) {
    if (button == hot_) return;
    hot_ = button;
    render();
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

        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                POINT p{};
                GetCursorPos(&p);
                ScreenToClient(hwnd_, &p);
                SetCursor(LoadCursorW(nullptr, button_at(p) == kNone ? IDC_SIZEALL : IDC_ARROW));
                return TRUE;
            }
            break;

        case WM_MOUSEMOVE: {
            if (!tracking_) {
                TRACKMOUSEEVENT tme{sizeof tme, TME_LEAVE, hwnd_, 0};
                tracking_ = TrackMouseEvent(&tme) != FALSE;
            }
            set_hot(button_at(POINT{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}));
            return 0;
        }

        case WM_MOUSELEAVE:
            tracking_ = false;
            set_hot(kNone);
            return 0;

        case WM_LBUTTONDOWN: {
            const POINT client{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            const int button = button_at(client);
            if (button != kNone) {
                // A click counts on release over the same button, like a normal button.
                if (button == kBack && !back_enabled_) return 0;
                pressed_ = button;
                SetCapture(hwnd_);
                return 0;
            }
            // Start moving the OVERLAY, not the bar: release our mouse capture and tell the overlay
            // "the user pressed on your title bar". Windows then runs its normal move loop for the
            // overlay, and the overlay moves the bar along in WM_MOVE.
            POINT p = client;
            ClientToScreen(hwnd_, &p);
            ReleaseCapture();
            SendMessageW(owner_, WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(p.x, p.y));
            return 0;
        }

        case WM_LBUTTONUP:
            if (pressed_ != kNone) {
                const int pressed = pressed_;
                pressed_ = kNone;
                ReleaseCapture();
                if (button_at(POINT{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}) == pressed) {
                    PostMessageW(owner_, kButtonMessage, static_cast<WPARAM>(pressed), 0);
                }
            }
            return 0;

        case WM_CAPTURECHANGED:
            pressed_ = kNone;
            return 0;

        case WM_RBUTTONUP: {
            POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ClientToScreen(hwnd_, &p);
            PostMessageW(owner_, kMenuMessage, 0, MAKELPARAM(p.x, p.y));
            return 0;
        }

        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}

// GDI can't draw with alpha, so: draw everything opaque into a 32-bit bitmap, then give each pixel
// its alpha by colour (background = see-through, hot button = less so, everything else = text or
// icon, solid), premultiply as UpdateLayeredWindow wants, and apply the overlay's opacity on top.
void HoverBar::render() {
    if (!hwnd_ || size_.cx <= 0 || size_.cy <= 0) return;

    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = size_.cx;
    bi.bmiHeader.biHeight = -size_.cy;  // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dc || !bitmap) {
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
        ReleaseDC(nullptr, screen);
        return;
    }
    HGDIOBJ old_bitmap = SelectObject(dc, bitmap);

    const RECT client{0, 0, size_.cx, size_.cy};
    const COLORREF hot_colour = mix(palette_.background, palette_.text, 64);
    HBRUSH background = CreateSolidBrush(palette_.background);
    FillRect(dc, &client, background);
    DeleteObject(background);
    if (hot_ != kNone && !(hot_ == kBack && !back_enabled_)) {
        const RECT r = button_rect(hot_);
        HBRUSH hot = CreateSolidBrush(hot_colour);
        FillRect(dc, &r, hot);
        DeleteObject(hot);
    }
    SetBkMode(dc, TRANSPARENT);

    // The title, ending with "..." before the buttons.
    HFONT font = make_font(MulDiv(12, static_cast<int>(dpi_), 96), L"Segoe UI");
    HGDIOBJ old_font = SelectObject(dc, font);
    SetTextColor(dc, palette_.text);
    const int pad = MulDiv(10, static_cast<int>(dpi_), 96);
    RECT text_rect{pad, 0, button_rect(0).left - pad / 2, size_.cy};
    DrawTextW(dc, text_.c_str(), -1, &text_rect, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);

    HFONT icons = make_font(MulDiv(11, static_cast<int>(dpi_), 96), kIconFont);
    SelectObject(dc, icons);
    for (int b = 0; b < kButtonCount; ++b) {
        RECT r = button_rect(b);
        SetTextColor(dc, b == kBack && !back_enabled_ ? mix(palette_.background, palette_.dim_text, 170)
                                                      : palette_.text);
        DrawTextW(dc, kGlyphs[b], -1, &r, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
    }
    SelectObject(dc, old_font);
    DeleteObject(font);
    DeleteObject(icons);
    GdiFlush();  // finish drawing before touching the bits

    auto* pixel = static_cast<DWORD*>(bits);
    for (LONG i = 0, n = size_.cx * size_.cy; i < n; ++i) {
        const DWORD c = pixel[i];
        const DWORD a = same_rgb(c, palette_.background) ? kBackgroundAlpha : same_rgb(c, hot_colour) ? kHotAlpha : 255;
        const DWORD r = ((c >> 16) & 0xFF) * a / 255, g = ((c >> 8) & 0xFF) * a / 255, bl = (c & 0xFF) * a / 255;
        pixel[i] = (a << 24) | (r << 16) | (g << 8) | bl;
    }

    POINT origin{0, 0};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, alpha_, AC_SRC_ALPHA};
    UpdateLayeredWindow(hwnd_, screen, &pos_, &size_, dc, &origin, 0, &blend, ULW_ALPHA);

    SelectObject(dc, old_bitmap);
    DeleteObject(bitmap);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
}

}  // namespace sidequest::win
