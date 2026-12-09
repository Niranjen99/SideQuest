#pragma once

#include <windows.h>
// COM basics (the "interface" keyword, IUnknown). WIN32_LEAN_AND_MEAN leaves them out of
// windows.h, and WebView2.h needs them first.
#include <objbase.h>

#include <WebView2.h>

#include "sidequest/player_snapshot.h"

#include <wrl/client.h>

#include <functional>
#include <string>
#include <vector>

namespace sidequest::win {

enum class PlayerCommand { TogglePlay, VolumeUp, VolumeDown, ToggleMute };

// YouTube in a WebView2 (the Edge engine) inside a parent window. WebView2 starts up
// asynchronously: open() and run() can be called straight away and take effect once it is ready.
class WebPlayer {
public:
    struct Callbacks {
        std::function<void(const std::wstring&)> title_changed;  // the page's title
        std::function<void(const std::wstring&)> error;          // something went wrong
        std::function<void()> keyboard_wanted;                    // a text field in the page was pressed
        std::function<void()> hovered;                            // the mouse moved over the page
        // Once at start, when the Extensions folder held any: the names loaded, the folders that failed.
        std::function<void(const std::vector<std::wstring>&, const std::vector<std::wstring>&)> extensions_loaded;
    };

    // profile_dir: where WebView2 keeps cookies (the YouTube sign-in), cache and settings.
    // extensions_dir: unpacked browser extensions, one per subfolder (see extensions.h).
    WebPlayer(HWND parent, const std::wstring& profile_dir, const std::wstring& extensions_dir,
              Callbacks callbacks);
    ~WebPlayer();

    WebPlayer(const WebPlayer&) = delete;
    WebPlayer& operator=(const WebPlayer&) = delete;

    // Where the browser sits inside the parent window (client coordinates).
    void set_bounds(const RECT& bounds);
    // paused: pause the video once it starts (reopening after memory was freed).
    void open(const std::wstring& url, bool paused = false);
    // The page before this one (YouTube changes pages with history.pushState, so its own page
    // changes count too: from a video back to the search results).
    bool can_go_back() const;
    void go_back();
    // Reads where the player is (nullopt if there is no answer, e.g. no player on the page).
    void get_snapshot(std::function<void(std::optional<PlayerSnapshot>)> done);
    // done (optional) gets a short description of what happened ("Paused", "Volume 60%"); it is
    // not called when there is no video player on the page.
    void run(PlayerCommand command, std::function<void(const std::wstring&)> done = {});
    // Jumps delta_seconds in the video (negative = back); done as for run().
    void seek(int delta_seconds, std::function<void(const std::wstring&)> done = {});
    void set_visible(bool visible);
    // Gives the browser keyboard focus inside the (now active) parent window.
    void take_focus();

private:
    HRESULT on_environment(HRESULT result, ICoreWebView2Environment* environment);
    HRESULT on_controller(HRESULT result, ICoreWebView2Controller* controller);
    void report(const std::wstring& what, HRESULT hr);
    void run_script(const std::wstring& script, std::function<void(const std::wstring&)> done);
    void sync_extensions();
    void navigate_first_page();

    HWND parent_;
    std::wstring extensions_dir_;
    Callbacks callbacks_;
    bool ready_ = false;
    bool pause_on_load_ = false;  // open(url, paused = true): pause once the next page plays  // extensions loaded and the first page requested
    RECT bounds_{};
    std::wstring pending_url_;  // opened once the browser is ready

    // ComPtr: a smart pointer for COM objects. It calls Release() when it goes away, like
    // unique_ptr calls delete, so WebView2 objects can't leak.
    Microsoft::WRL::ComPtr<ICoreWebView2Controller> controller_;
    Microsoft::WRL::ComPtr<ICoreWebView2> view_;
};

}  // namespace sidequest::win
