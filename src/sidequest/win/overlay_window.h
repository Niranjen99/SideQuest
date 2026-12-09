#pragma once

#include "sidequest/settings.h"
#include "sidequest/win/settings_window.h"
#include "sidequest/win/hover_bar.h"
#include "sidequest/win/theme.h"
#include "sidequest/win/tray_icon.h"
#include "sidequest/win/web_player.h"

#include <windows.h>

#include <array>
#include <memory>
#include <optional>
#include <string>

namespace sidequest::win {

// The floating overlay: a borderless window that stays on top of other windows (games included),
// never takes keyboard focus away from the game, and resizes from its edges while the video keeps
// a 16:9 shape. The video (WebPlayer) fills it edge to edge; while the mouse is over it, a thin
// frame grows around the outside (to resize by) and a bar (HoverBar) slides in over the top. Global hotkeys, opacity, corners and click-through are
// handled here, and the settings are saved to settings_path.
class OverlayWindow {
public:
    // Creates the window and the tray icon. start_url may be empty (YouTube's home page).
    // start_hidden: only the tray icon shows, and the browser isn't started until the overlay is
    // first shown (it uses hundreds of MB). Throws std::runtime_error if Windows refuses.
    // data_dir holds settings.json, the browser profile (WebView2\) and Extensions\.
    OverlayWindow(HINSTANCE instance, const std::wstring& data_dir, const std::wstring& start_url,
                  bool start_hidden);
    ~OverlayWindow();

    OverlayWindow(const OverlayWindow&) = delete;
    OverlayWindow& operator=(const OverlayWindow&) = delete;

    HWND hwnd() const { return hwnd_; }

private:
    static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);

    void layout();
    void place_bar();
    void paint();
    void apply_theme();
    void apply_look();  // opacity, click-through, corners
    void save();

    void show_bar();
    void show_frame();
    void hide_frame();
    RECT video_rect() const;  // screen rectangle of the video, without the frame
    void update_bar();  // hides the bar once the mouse has left and no message is showing
    void show_status(const std::wstring& text);
    std::wstring bar_text() const;

    void register_hotkeys();
    void unregister_hotkeys();
    bool listen_to_mouse(bool on);  // checks the mouse's side buttons ~60 times a second while on
    void check_mouse_buttons();
    void do_action(Action action);
    void change_opacity(int step);
    std::wstring with_hotkey(const wchar_t* label, Action action) const;

    void show_menu(POINT screen_point);
    void open_settings_window();
    void play_clipboard_link();
    void open_url(const std::wstring& url);
    void ensure_player();  // starts the browser the first time it is needed
    void arm_free_timer();
    void try_free_player();
    void show_tray_menu();
    void set_typing(bool typing);
    void set_hidden(bool hidden);
    void set_click_through(bool on);
    int scaled(int pixels_at_100_percent) const;

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HWINEVENTHOOK foreground_hook_ = nullptr;  // tells us when another window becomes active
    UINT dpi_ = 96;                            // 96 = 100% display scaling

    std::wstring settings_path_;
    Settings settings_;

    std::wstring profile_dir_;
    std::wstring extensions_dir_;
    std::wstring pending_url_;  // opened when the browser starts
    // Set while the browser is closed to free memory: the video to reopen ("" = YouTube's home page).
    std::optional<std::wstring> resume_url_;
    std::wstring freeing_url_;
    std::unique_ptr<WebPlayer> player_;  // nullptr until the overlay is first shown
    std::unique_ptr<TrayIcon> tray_;
    UINT taskbar_created_ = 0;  // the message Explorer broadcasts when it (re)starts
    std::unique_ptr<HoverBar> bar_;
    std::unique_ptr<SettingsWindow> settings_window_;

    std::array<bool, kActionCount> registered_{};  // which hotkeys Windows accepted
    bool hotkeys_paused_ = false;                  // while the Hotkeys window records keys
    bool mouse_listening_ = false;                 // the side-button timer runs (a side button is a hotkey)
    std::array<bool, 2> side_down_{};              // Mouse Back / Forward held at the last check

    std::wstring title_;   // the page's title, shown in the bar
    std::wstring status_;  // a short message shown in the bar instead of the title
    ULONGLONG status_until_ = 0;
    bool moving_ = false;  // inside Windows' move/resize loop
    bool frame_shown_ = false;  // the window is grown by the frame on each side

    // False (normal): the overlay never becomes the active window, so the game keeps the keyboard.
    // True while the user types in a text field of the page; ends when another window is activated.
    bool typing_ = false;
    bool hidden_ = false;
    bool click_through_ = false;  // not saved: SideQuest always starts clickable

    bool dark_ = true;
    Palette palette_ = palette(true);
};

}  // namespace sidequest::win
