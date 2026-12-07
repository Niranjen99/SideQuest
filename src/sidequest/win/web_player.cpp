#include "sidequest/win/web_player.h"

#include <WebView2EnvironmentOptions.h>
#include <wrl.h>

#include <cstdio>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;

namespace sidequest::win {
namespace {

// Runs in every page before YouTube's own scripts. On a watch page it makes YouTube's player fill
// the whole browser area and hides the rest of the page, so the overlay shows only the video with
// YouTube's own controls (play, volume, time, the quality menu). Other pages (home, search, sign-in)
// look normal, so you can browse.
//
// Why a stylesheet and not the Fullscreen API: on WebView2 158 (tested 2026-12-07)
// requestFullscreen() kept failing with "not granted", even after real input sent through the
// DevTools protocol; it worked once and could not be reproduced. The stylesheet always works.
//
// Why adoptedStyleSheets: YouTube's security policy blocks <style> tags and innerHTML from other
// scripts, but a stylesheet built with new CSSStyleSheet() and adopted by the document is allowed.
// The sheet is switched on (sheet.disabled = false) only on /watch pages. It can't be a class on
// <html>: this script runs before <html> exists. YouTube is a single-page app: moving between videos
// fires yt-navigate-finish instead of loading a new document, so the sheet is updated then too.
constexpr wchar_t kFillPlayerScript[] = LR"JS(
(() => {
  if (window.top !== window) return;
  const sheet = new CSSStyleSheet();
  sheet.replaceSync(`
    html, body { overflow: hidden !important; }
    #masthead-container, tp-yt-app-drawer, ytd-mini-guide-renderer { display: none !important; }
    #movie_player {
      position: fixed !important; inset: 0 !important; width: 100vw !important;
      height: 100vh !important; z-index: 2147483647 !important; background: #000 !important;
    }
    #movie_player .ytp-fullscreen-button { display: none !important; }
  `);
  document.adoptedStyleSheets = [...document.adoptedStyleSheets, sheet];

  const update = () => {
    sheet.disabled = location.pathname !== '/watch';
    // Tell the player its size may have changed (now and once it has finished building itself).
    window.dispatchEvent(new Event('resize'));
    setTimeout(() => window.dispatchEvent(new Event('resize')), 1000);
  };
  update();
  document.addEventListener('yt-navigate-finish', update);
  window.addEventListener('popstate', update);
})();
)JS";

// Mouse and keyboard reports from the page. The browser child window takes all mouse input over
// the video, so the app can't see the mouse there itself.
//
// 'keyboard': the overlay normally never becomes the active window (so the game keeps the
// keyboard), which also means nobody can type in it. When a text field (search box, comment box,
// sign-in form) is pressed, the app lets the overlay take the keyboard for a while.
// composedPath()[0] is the real element clicked, even inside shadow DOM. Capture phase (true) so a
// page handler that stops the event can't hide it from us.
//
// 'hover': the mouse moved over the page, so the app shows its bar. At most every 250 ms.
constexpr wchar_t kInputScript[] = LR"JS(
(() => {
  if (window.top !== window) return;
  const isTextField = (el) => el instanceof Element && (
    el.matches('textarea, [contenteditable=""], [contenteditable="true"]') ||
    (el.matches('input') && !['button', 'checkbox', 'radio', 'range', 'submit', 'image', 'file', 'color', 'reset'].includes(el.type)));
  document.addEventListener('pointerdown', (e) => {
    if (isTextField(e.composedPath()[0])) window.chrome.webview.postMessage('keyboard');
  }, true);
  let lastHover = 0;
  document.addEventListener('pointermove', () => {
    const now = Date.now();
    if (now - lastHover < 250) return;
    lastHover = now;
    window.chrome.webview.postMessage('hover');
  }, true);
})();
)JS";

// #movie_player is YouTube's player element; it carries the player's own methods
// (getPlayerState, playVideo, pauseVideo, seekTo, getCurrentTime, getVolume, setVolume).
// State 1 = playing. Each script returns what happened, for the message in the bar
// (null when there is no player, for example on the home page).
const wchar_t* script_for(PlayerCommand command) {
    switch (command) {
        case PlayerCommand::TogglePlay:
            return L"(() => { const p = document.getElementById('movie_player');"
                   L" if (!p || !p.getPlayerState) return null;"
                   L" if (p.getPlayerState() === 1) { p.pauseVideo(); return 'Paused'; }"
                   L" p.playVideo(); return 'Playing'; })()";
        case PlayerCommand::SeekBack:
            return L"(() => { const p = document.getElementById('movie_player');"
                   L" if (!p || !p.seekTo) return null;"
                   L" p.seekTo(Math.max(0, p.getCurrentTime() - 10), true); return '− 10 s'; })()";
        case PlayerCommand::SeekForward:
            return L"(() => { const p = document.getElementById('movie_player');"
                   L" if (!p || !p.seekTo) return null;"
                   L" p.seekTo(p.getCurrentTime() + 10, true); return '+ 10 s'; })()";
        case PlayerCommand::ToggleMute:
            return L"(() => { const p = document.getElementById('movie_player');"
                   L" if (!p || !p.isMuted) return null;"
                   L" if (p.isMuted()) { p.unMute(); return 'Sound on'; }"
                   L" p.mute(); return 'Muted'; })()";
        case PlayerCommand::VolumeUp:
        case PlayerCommand::VolumeDown:
            break;
    }
    return nullptr;
}

// Volume in steps of 10. Raising the volume also unmutes, as you'd expect from a volume key.
std::wstring volume_script(int step) {
    return L"(() => { const p = document.getElementById('movie_player');"
           L" if (!p || !p.setVolume) return null;"
           L" const v = Math.max(0, Math.min(100, Math.round(p.getVolume() / 10) * 10 + (" +
           std::to_wstring(step) +
           L")));"
           L" p.setVolume(v); if (v > 0 && p.isMuted()) p.unMute();"
           L" return 'Volume ' + v + '%'; })()";
}

// Strings that WebView2 hands out are allocated with CoTaskMemAlloc; this copies and frees one.
std::wstring take_string(LPWSTR s) {
    std::wstring result = s ? s : L"";
    CoTaskMemFree(s);
    return result;
}

}  // namespace

WebPlayer::WebPlayer(HWND parent, const std::wstring& profile_dir, Callbacks callbacks)
    : parent_(parent), callbacks_(std::move(callbacks)) {
    // Same switch CastDesk needs: let videos start without a click inside the page.
    auto options = Make<CoreWebView2EnvironmentOptions>();
    options->put_AdditionalBrowserArguments(L"--autoplay-policy=no-user-gesture-required");

    // Asynchronous: the lambda runs later, from our message loop, once the browser has started.
    // Capturing "this" is safe because the callbacks only run while the message loop runs, and the
    // window that owns this object lives until the loop ends.
    const HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
        nullptr, profile_dir.c_str(), options.Get(),
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [this](HRESULT result, ICoreWebView2Environment* env) { return on_environment(result, env); })
            .Get());
    if (FAILED(hr)) {
        report(L"WebView2 runtime not found", hr);
    }
}

WebPlayer::~WebPlayer() {
    if (controller_) {
        controller_->Close();  // shuts the browser processes down
    }
}

HRESULT WebPlayer::on_environment(HRESULT result, ICoreWebView2Environment* environment) {
    if (FAILED(result) || !environment) {
        report(L"Could not start WebView2", result);
        return S_OK;
    }
    environment->CreateCoreWebView2Controller(
        parent_, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                     [this](HRESULT r, ICoreWebView2Controller* c) { return on_controller(r, c); })
                     .Get());
    return S_OK;
}

HRESULT WebPlayer::on_controller(HRESULT result, ICoreWebView2Controller* controller) {
    if (FAILED(result) || !controller) {
        report(L"Could not create the browser", result);
        return S_OK;
    }
    controller_ = controller;  // ComPtr assignment calls AddRef: we keep it
    controller_->get_CoreWebView2(&view_);

    // Dark while a page loads, instead of a white flash.
    ComPtr<ICoreWebView2Controller2> controller2;
    if (SUCCEEDED(controller_.As(&controller2))) {
        controller2->put_DefaultBackgroundColor(COREWEBVIEW2_COLOR{255, 24, 24, 27});
    }
    controller_->put_Bounds(bounds_);

    ComPtr<ICoreWebView2Settings> settings;
    view_->get_Settings(&settings);
    settings->put_IsStatusBarEnabled(FALSE);
    settings->put_IsZoomControlEnabled(FALSE);
    settings->put_AreDefaultContextMenusEnabled(FALSE);
#ifdef NDEBUG
    settings->put_AreDevToolsEnabled(FALSE);
#endif

    view_->AddScriptToExecuteOnDocumentCreated(kFillPlayerScript, nullptr);
    view_->AddScriptToExecuteOnDocumentCreated(kInputScript, nullptr);

    view_->add_WebMessageReceived(
        Callback<ICoreWebView2WebMessageReceivedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) {
                LPWSTR raw = nullptr;
                if (FAILED(args->TryGetWebMessageAsString(&raw))) return S_OK;
                const std::wstring message = take_string(raw);
                if (message == L"keyboard" && callbacks_.keyboard_wanted) {
                    callbacks_.keyboard_wanted();
                } else if (message == L"hover" && callbacks_.hovered) {
                    callbacks_.hovered();
                }
                return S_OK;
            })
            .Get(),
        nullptr);

    view_->add_DocumentTitleChanged(
        Callback<ICoreWebView2DocumentTitleChangedEventHandler>([this](ICoreWebView2* sender, IUnknown*) {
            LPWSTR title = nullptr;
            sender->get_DocumentTitle(&title);
            if (callbacks_.title_changed) callbacks_.title_changed(take_string(title));
            return S_OK;
        }).Get(),
        nullptr);

    // Links that would open a new window (target="_blank") open here instead.
    view_->add_NewWindowRequested(
        Callback<ICoreWebView2NewWindowRequestedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) {
                LPWSTR uri = nullptr;
                args->get_Uri(&uri);
                args->put_Handled(TRUE);
                view_->Navigate(take_string(uri).c_str());
                return S_OK;
            })
            .Get(),
        nullptr);

    view_->Navigate(pending_url_.empty() ? L"https://www.youtube.com/" : pending_url_.c_str());
    pending_url_.clear();
    return S_OK;
}

void WebPlayer::set_bounds(const RECT& bounds) {
    bounds_ = bounds;
    if (controller_) {
        controller_->put_Bounds(bounds_);
    }
}

void WebPlayer::open(const std::wstring& url) {
    if (view_) {
        view_->Navigate(url.c_str());
    } else {
        pending_url_ = url;
    }
}

void WebPlayer::take_focus() {
    if (controller_) {
        controller_->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    }
}

void WebPlayer::set_visible(bool visible) {
    // A hidden browser tells the page it is hidden: YouTube keeps the sound going but the browser
    // stops drawing video frames, which saves GPU work.
    if (controller_) {
        controller_->put_IsVisible(visible ? TRUE : FALSE);
    }
}

void WebPlayer::run(PlayerCommand command, std::function<void(const std::wstring&)> done) {
    if (!view_) return;
    std::wstring script;
    if (command == PlayerCommand::VolumeUp) {
        script = volume_script(10);
    } else if (command == PlayerCommand::VolumeDown) {
        script = volume_script(-10);
    } else {
        script = script_for(command);
    }
    // The script's return value comes back as JSON text: a string arrives with its quotes
    // ("\"Paused\""), and null as "null". Strip the quotes; our strings contain no escapes.
    view_->ExecuteScript(
        script.c_str(),
        Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
            [done = std::move(done)](HRESULT hr, LPCWSTR json) {
                if (!done || FAILED(hr) || !json) return S_OK;
                std::wstring result = json;
                if (result.size() >= 2 && result.front() == L'"' && result.back() == L'"') {
                    done(result.substr(1, result.size() - 2));
                }
                return S_OK;
            })
            .Get());
}

void WebPlayer::report(const std::wstring& what, HRESULT hr) {
    if (!callbacks_.error) return;
    wchar_t code[16];
    swprintf_s(code, L"0x%08lX", static_cast<unsigned long>(hr));
    callbacks_.error(what + L" (" + code + L")");
}

}  // namespace sidequest::win
