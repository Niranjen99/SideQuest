#pragma once

#include "sidequest/settings.h"
#include "sidequest/win/theme.h"

#include <windows.h>

#include <array>
#include <functional>
#include <string>

namespace sidequest::win {

// The "Settings" window: an opacity slider, then one row per action with a box that records a new
// key combination. Changes apply at once. Click a box, press the keys: it is applied and saved. Backspace clears a hotkey, Esc
// cancels. Rows show problems: a combination Windows refused (another app has it), or one that
// needs a modifier.
class SettingsWindow {
public:
    struct Callbacks {
        std::function<void(const Hotkeys&)> changed;               // apply + save the new set
        std::function<void(bool)> capturing;                       // true: let keys reach the box
        std::function<std::array<bool, kActionCount>()> working;   // which hotkeys are registered now
        std::function<void()> closed;                              // the window is gone
        // Live while the slider moves (final = false), then once more with final = true to save.
        std::function<void(int percent, bool final)> opacity_changed;
        std::function<void(int seconds)> free_memory_changed;  // 0 = never
        std::function<void(int rewind, int forward)> seek_changed;  // Rewind / Forward steps in seconds
    };

    SettingsWindow(HINSTANCE instance, HWND owner, const Hotkeys& current, int opacity, int free_memory_after_s,
                   int rewind_seconds, int forward_seconds, Callbacks callbacks);
    ~SettingsWindow();

    SettingsWindow(const SettingsWindow&) = delete;
    SettingsWindow& operator=(const SettingsWindow&) = delete;

    HWND hwnd() const { return hwnd_; }
    void bring_to_front();
    void apply_theme();  // after a light/dark switch
    void show_opacity(int percent);  // opacity changed elsewhere (hotkey): move the slider

private:
    static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK box_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK slider_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT handle_slider(UINT msg, WPARAM wp, LPARAM lp);
    void paint_slider();
    void set_opacity(int percent, bool final);
    void set_opacity_from_x(int x, bool final);
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);
    LRESULT handle_box(int index, HWND box, UINT msg, WPARAM wp, LPARAM lp);

    void create_children();
    void layout();
    void make_fonts();
    void paint();
    void paint_box(int index, HWND box);
    void start_capture(int index);
    void stop_capture();
    void on_key(unsigned key);
    void commit(const Hotkey& hotkey);
    void refresh();
    int scaled(int pixels) const { return MulDiv(pixels, static_cast<int>(dpi_), 96); }

    HWND hwnd_ = nullptr;
    HWND owner_ = nullptr;
    std::array<HWND, kActionCount> boxes_{};
    HWND slider_ = nullptr;
    HWND memory_edit_ = nullptr;  // "free memory after" seconds
    int free_memory_after_s_ = 0;
    std::array<HWND, 2> seek_edits_{};  // [0] Rewind, [1] Forward: their steps in seconds
    std::array<int, 2> seek_seconds_{kDefaultSeekSeconds, kDefaultSeekSeconds};
    std::wstring label(int action) const {
        return action_label(static_cast<Action>(action), seek_seconds_[0], seek_seconds_[1]);
    }
    HBRUSH control_brush_ = nullptr;  // the edit box's background
    int opacity_ = 100;
    bool dragging_ = false;
    HWND reset_button_ = nullptr;
    HWND close_button_ = nullptr;
    Hotkeys hotkeys_;
    Callbacks callbacks_;
    std::array<std::wstring, kActionCount> problems_;  // the box is outlined; the first is shown under the grid

    int capturing_ = -1;        // which box is waiting for keys, or -1
    unsigned live_modifiers_ = 0;  // modifiers held so far while capturing
    std::wstring hint_;         // why the last combination was refused

    bool dark_ = true;
    Palette palette_ = palette(true);
    HBRUSH background_brush_ = nullptr;
    HFONT font_ = nullptr;
    HFONT small_font_ = nullptr;
    HFONT heading_font_ = nullptr;
    UINT dpi_ = 96;
};

}  // namespace sidequest::win
