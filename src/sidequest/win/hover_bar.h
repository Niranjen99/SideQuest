#pragma once

#include "sidequest/win/theme.h"

#include <windows.h>

#include <string>

namespace sidequest::win {

// The bar that slides in over the top of the video while the mouse is over the overlay. Drag it to
// move the overlay; right-click it for the menu.
//
// It has to be its own small window: the video is a browser child window that covers the overlay
// and takes every mouse event over it, so nothing the overlay draws itself could appear on top.
// It is an "owned" window of the overlay, which Windows always keeps above its owner (so it is
// topmost with it) and hides when the owner is minimised.
class HoverBar {
public:
    // owner gets kMenuMessage (wParam 0, lParam = screen point) when the bar is right-clicked.
    static constexpr UINT kMenuMessage = WM_APP + 1;

    HoverBar(HINSTANCE instance, HWND owner);
    ~HoverBar();

    HoverBar(const HoverBar&) = delete;
    HoverBar& operator=(const HoverBar&) = delete;

    void place(const RECT& screen_rect);  // where it sits (screen coordinates)
    void show();
    void hide();
    bool visible() const { return visible_; }

    void set_text(const std::wstring& text);
    void set_alpha(BYTE alpha);  // 255 = opaque, follows the overlay's opacity
    void set_click_through(bool on);  // the mouse passes through, like the overlay's
    void set_theme(const Palette& palette, UINT dpi);

private:
    static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);
    void paint();

    HWND hwnd_ = nullptr;
    HWND owner_ = nullptr;
    bool visible_ = false;
    std::wstring text_;
    Palette palette_ = palette(true);
    UINT dpi_ = 96;
};

}  // namespace sidequest::win
