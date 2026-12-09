# SideQuest

A small floating YouTube player for Windows that stays on top of your game, so you can watch videos while you play.

> Phases 1 to 7 (window, YouTube player, hotkeys and looks, tray app, release, browser extensions, memory saving) are done; game testing and FPS benchmarks come next.
> SideQuest is not affiliated with YouTube or Google.

## Download

Get the zip from the [latest release](https://github.com/Niranjen99/SideQuest/releases/latest), unzip it anywhere and run `sidequest.exe`. It starts in the system tray: click the tray icon or press **Ctrl+Alt+H** to show the player.

Needs Windows 10 or 11 (64-bit) and the Microsoft Edge WebView2 Runtime, which Windows 11 already includes.

## Tech stack

- C++20, Win32 API, MSVC, CMake (presets + Ninja)
- WebView2 (the Microsoft Edge engine, built into Windows 11) for YouTube playback
- nlohmann/json for the settings file
- GoogleTest, GitHub Actions CI (Debug and AddressSanitizer builds)

## Build and run

Needs Visual Studio 2022 or 2026 with the "Desktop development with C++" workload (it includes CMake and Ninja), and the WebView2 Runtime (already on Windows 11).

Open **x64 Native Tools Command Prompt for VS**, then:

```cmd
cd /d D:\Projects\SideQuest
cmake --preset release
cmake --build --preset release
ctest --preset release
build\release\sidequest.exe
```

SideQuest starts in the system tray: click its icon (or press Ctrl+Alt+H) to show the player. To open a video straight away instead:

```cmd
build\release\sidequest.exe https://youtu.be/aqz-KE-bpKQ
```

Presets: `debug`, `release`, `asan` (Debug with AddressSanitizer).

## Using it

- **Tray icon:** left-click shows or hides the player. Right-click: Show/Hide, Play link from clipboard, Click-through, Settings…, Open extensions folder, **Start with Windows**, Exit. Starting SideQuest again (for example with a link) passes the link to the copy that is already running.

- **Move:** point at the overlay and a see-through bar slides in over the top of the video; drag it.
- **Resize:** while the mouse is over the overlay a thin frame appears around the video; drag it at any edge or corner. The video stays 16:9. The place and size are remembered.
- **Play a video:** copy a YouTube link (watch, youtu.be, Shorts, live, with or without a start time), right-click the bar or frame and choose **Play link from clipboard**.
- **Controls:** YouTube's own controls appear when you hover over the video, including the ⚙ menu for quality and speed. The right-click menu also has Play / pause, Rewind and Forward (10 seconds by default; set each one in Settings → **Rewind by** / **Forward by**, 1 to 600 seconds, e.g. 5 back and 15 ahead).
- **Back, home, hide:** the buttons on the right of the bar. **Back** returns to the previous page (for example from a video to your search results), **Home** opens YouTube's home page, and **—** hides the player to the tray (the sound keeps playing).
- **Typing:** click into a text field (search, comments, sign-in) and the overlay takes the keyboard. Click back into your game and it goes back to never taking focus.
- **Sign in:** without a video open the overlay shows YouTube's home page, where you can sign in. The sign-in is kept in `%LOCALAPPDATA%\SideQuest\WebView2`.
- **Hotkeys** (work while the game has focus; change them under right-click → **Settings…**):

  | Action | Default |
  | --- | --- |
  | Play / pause | Ctrl+Alt+Space |
  | Rewind / forward (10 s each, adjustable) | Ctrl+Alt+Left / Right |
  | Volume up / down | Ctrl+Alt+Up / Down |
  | Mute / unmute | Ctrl+Alt+M |
  | Opacity up / down (10% steps) | Ctrl+Alt+PageUp / PageDown |
  | Hide / show | Ctrl+Alt+H |
  | Click-through on / off | Ctrl+Alt+T |
  | Open / close Settings | Ctrl+Alt+S |
  | Page back (like the bar's ← button) | Ctrl+Alt+B |
  | YouTube home | Ctrl+Alt+Home |

  Any action can also go on a **mouse side button** (Mouse Back / Mouse Forward, alone or with Ctrl/Alt/Shift): click its box in Settings and press the side button. SideQuest only listens; the game still gets the click.

- **Looks:** right-click → **Settings…** has an opacity slider (20–100%, changes live; arrow keys and the mouse wheel work too). Right-click → **Corners**: round, small round or square. Colours follow Windows' light or dark mode.
- **Click-through:** the mouse goes straight to the game, and the overlay turns a little more see-through. Turn it off with its hotkey.
- **Settings file:** `%LOCALAPPDATA%\SideQuest\settings.json`.
- **Memory:** while the player is hidden and nothing is playing, SideQuest closes the browser after a set time (Settings → **Free memory after**, default 600 seconds, 0 = never) and gives its memory back. Show it again and the same video reopens at the same second, paused. Music playing with the player hidden is never interrupted.
- **Browser extensions:** put an unpacked Chromium extension (a folder with a `manifest.json`) into `%LOCALAPPDATA%\SideQuest\Extensions\` (tray → **Open extensions folder**) and restart SideQuest. For example uBlock Origin Lite: download the `edge.zip` from its [releases](https://github.com/uBlockOrigin/uBOL-home/releases) and unzip it into a subfolder. Delete the folder to remove it. No extension is included with SideQuest. Note that blocking YouTube's ads is against YouTube's Terms of Service.
- **A separate copy:** `sidequest.exe --data "D:\SomeFolder"` keeps settings, sign-in and extensions in that folder instead, and can run next to the normal copy (for example one signed in, one not).
- **Exit:** right-click the bar or the tray icon and choose **Exit SideQuest**.

## Engineering decisions

- **Never steals focus from the game.** The window has `WS_EX_NOACTIVATE` and answers `WM_MOUSEACTIVATE` with `MA_NOACTIVATE`, so starting it, dragging it or resizing it leaves keyboard focus in the game.
- **Typing without giving up the rule above.** Windows only sends key presses to the active window, so a page script reports presses on text fields (`pointerdown` in the capture phase, `composedPath()[0]` to see through shadow DOM). Only then does the overlay drop `WS_EX_NOACTIVATE`, come to the front and focus the browser. On `WM_ACTIVATE`/`WA_INACTIVE` (you clicked the game) the style goes back. Clicking the video or its controls never takes focus.
- **Always on top, out of the way.** `WS_EX_TOPMOST` keeps it above borderless and windowed games. `WS_EX_TOOLWINDOW` keeps it off the taskbar and out of Alt+Tab.
- **Borderless but resizable.** `WS_THICKFRAME` gives Windows' own resize behaviour, and `WM_NCCALCSIZE` hides the frame. `WM_NCHITTEST` decides which parts are resize edges and which part is the drag bar.
- **The video keeps 16:9 while resizing.** `WM_SIZING` corrects the rectangle as you drag. The bar and frame are left out of the ratio, and the side opposite the one you drag stays still.
- **YouTube's real watch page, not the embed player.** Many videos refuse to play embedded (errors 150/153). The watch page plays everything, keeps the sign-in (and Premium), and brings YouTube's own quality menu.
- **The video fills the overlay with a stylesheet, not the Fullscreen API.** In WebView2 158, `requestFullscreen()` kept failing with "not granted", even after real input sent through the DevTools protocol. A script injected at page start adds a stylesheet that pins YouTube's player to the whole page on `/watch` pages. YouTube's security policy blocks `<style>` tags from other scripts, but a constructed stylesheet (`new CSSStyleSheet()` + `document.adoptedStyleSheets`) is allowed. YouTube changes videos without reloading the page, so the sheet is switched on its `yt-navigate-finish` event.
- **Just the video, with a frame only on hover.** The browser window takes all mouse input over the video, so resizing needs a strip the overlay itself owns. Instead of a permanent black frame, the window grows outward by 6 px on every side while the mouse is over it, and the video is moved inward by the same amount: on screen the video doesn't move or change size, so nothing jumps and the page doesn't re-layout. The saved size is the video's, without the frame.
- **Lives in the tray; the browser starts on first use.** With "Start with Windows" SideQuest mostly waits in the tray, so the WebView2 browser (about 700 MB with YouTube loaded) is only created the first time the player is shown. Measured: 1.8 MB private memory and no browser processes while waiting in the tray. After that, Hide keeps the browser alive so sound continues, until the memory saver below closes it.
- **Freeing memory while hidden, without cutting off music.** A timer runs only while the player is hidden. When it fires, a page script answers `<state> <seconds> <video id> <playlist>`; playing or buffering means someone is listening, so the timer is simply armed again. Otherwise SideQuest remembers the video and closes the browser (`ICoreWebView2Controller::Close` ends all its processes). The answer is parsed by a pure, unit-tested function that also rebuilds the resume link through the same validation as pasted links, so nothing from the page reaches a URL unchecked. Only the id and playlist are sent, not `location.href`, to avoid JSON escaping. The player is deleted from a posted message, never from inside its own callback. YouTube links can't say "start paused", so after reopening, a script pauses the video the moment the real video (not an ad) starts. Measured (5 s setting, debug build): 8 browser processes using 736 MB went to 0, SideQuest itself 2.8 MB; showing it again took about 3 s and came back on the same video and second, paused.
- **One copy per exe and data folder.** A named mutex (its name contains the exe's path and the `--data` folder, so a development build or a separate copy can run next to the normal one) detects a second start. The second copy finds the first one's window, which carries a hash of that key as a window property (`SetPropW`), sends it the link with `WM_COPYDATA` and exits (measured: 34 ms).
- **Browser extensions, loaded before the first page.** WebView2 can load unpacked extensions (`AreBrowserExtensionsEnabled`, `ICoreWebView2Profile7::AddBrowserExtension`); the first page is opened only once they are in, so a blocker already works on it. WebView2 remembers extensions in the profile but can't say which folder each came from, so SideQuest keeps a small record (`installed.txt`, id and folder) and a pure, unit-tested `plan_extensions()` decides what to add, keep and remove. Two bugs the live tests found shaped it: adding an installed extension again reloads it, so it wasn't ready for the first page (ads came back after a restart); and WebView2 has two built-in extensions, which a naive "remove what isn't in the folder" deleted. Now installed ones are kept, and only extensions SideQuest added are ever removed. Measured on a fresh signed-out profile with uBlock Origin Lite: YouTube planned 0 ads per video (1–2 without it).
- **Start with Windows without admin rights:** a value under `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`. The tray icon comes back by itself when Explorer restarts (the `TaskbarCreated` message).
- **The bar is a separate window.** The browser is a child window that covers the overlay and takes every mouse event over the video, so nothing the overlay paints can appear on top of it. The bar is an *owned* popup window (always above its owner, topmost with it, never activated). A page script reports mouse movement (`pointermove`, at most every 250 ms), and a 200 ms cursor check runs only while the bar is showing, to hide it again. Dragging the bar releases its mouse capture and sends the overlay `WM_NCLBUTTONDOWN`/`HTCAPTION`, so Windows runs its normal move loop for the overlay. The bar's background is see-through so YouTube's search box shows below it, while the text and buttons stay solid: GDI can't draw with alpha, so the bar is drawn opaque into a 32-bit bitmap, each pixel then gets its alpha by colour (background about 75%, text and icons 100%), and `UpdateLayeredWindow` shows it with the overlay's opacity on top.
- **Mouse side buttons by checking, not by listening to every mouse report.** `RegisterHotKey` only takes keyboard keys. Raw Input (`RIDEV_INPUTSINK`) would work while the game has focus, but it has no "buttons only" filter: it wakes SideQuest for every mouse report, movement included. A low-level mouse hook is worse, because every mouse event on the system would pass through SideQuest before reaching the game. So while a side button is assigned, a ~16 ms timer reads the two buttons with `GetAsyncKeyState` and fires on "up last time, down now". Measured with `QueryProcessCycleTime` (release, 1000 injected mouse moves a second): Raw Input cost about 70 million CPU cycles a second while the mouse moved (about 2% of a core); the timer costs about 3.2 million (0.09% of a core) whether the mouse moves or not, and 0 when no side button is assigned.
- **Global hotkeys with `RegisterHotKey`, not a keyboard hook.** Windows delivers `WM_HOTKEY` whichever window is active, with no code running inside the game and nothing an anti-cheat would object to. Toggles use `MOD_NOREPEAT`; seek and volume repeat while held. When Windows refuses a combination (another app owns it), the Settings window says so. Hide and Click-through can always be undone from the tray icon.
- **Recording a new hotkey.** Registered hotkeys are swallowed by Windows before any window sees the keys, so they are unregistered while a box is recording and registered again afterwards (also when the window loses focus, so they can't stay off). Letters and digits need a modifier, so a hotkey can't steal a key from the game.
- **Owned windows must be raised with their owner.** The foreground hook re-raises the overlay above games that are topmost too. That call first used `SWP_NOOWNERZORDER`, which left the bar behind the game (measured order: overlay > game > bar), so dragging by the bar only sometimes worked. Without the flag the order is bar > overlay > game.
- **Opacity and click-through.** `WS_EX_LAYERED` + `SetLayeredWindowAttributes`, tested first to work with WebView2's GPU-drawn video and with rounded corners. At 100% the style is removed, so normal use has no extra composition cost. Click-through adds `WS_EX_TRANSPARENT`.
- **No white frame.** With a hidden frame, Windows' default `WM_NCPAINT`/`WM_NCACTIVATE` still drew the classic frame once the window had been active. Measured edge pixels went from 24,24,27 to 255,255,255; handling both messages fixes it.
- **Settings that survive a crash.** The JSON is written to a temporary file and moved over the old one (`MoveFileExW`), so a crash mid-save leaves the previous file. Reading is tolerant: each bad or missing value falls back to its default on its own, and a saved position on an unplugged monitor is ignored.
- **Link parsing is a pure, tested function.** It accepts watch, youtu.be, Shorts, live, embed and mobile links plus start times (`t=1m30s`), and rejects lookalike hosts such as `youtube.com.evil.example`.
- **Pinned, statically linked dependency.** The WebView2 SDK is downloaded at build time, pinned by SHA-256, and its loader is linked into the exe, so there is no extra DLL to ship. The C++ runtime is linked statically too (`/MT`).
- **Sharp on scaled displays.** The app is per-monitor DPI aware (PerMonitorV2) and rescales itself on `WM_DPICHANGED`.

## Measured (release build, Windows 11, 12 logical cores)

| What | Result |
| --- | --- |
| Exe size | 746 KB (WebView2 loader, JSON library and icon included, C++ runtime linked in) |
| Window only, idle (phase 1) | 0 ms CPU over 30 s, 1.2 MB private memory |
| Waiting in the tray, browser not started | 1.8 MB private memory, 11.6 MB working set, 0 browser processes |
| Playing a 60 fps video at 480p, 480 × 270 overlay | 2.3% of the CPU (28% of one core), ~1% GPU |
| Memory while playing (SideQuest + 8 WebView2 processes) | 998 MB working set, 697 MB private |
| Hidden and paused, after the memory saver ran (debug build) | 0 browser processes, 2.8 MB private; back on the same video in ~3 s |
| Focus | starting SideQuest left the active window active |
| Mouse side-button hotkey, CPU cost (Ryzen 5 3600) | ~3.2 M cycles/s (0.09% of a core), same with the mouse moving; Raw Input was ~70 M while moving |

## Roadmap

1. Floating window: on top, drag, resize, no focus stealing ✅
2. WebView2 player: YouTube watch page filling the window, links from the clipboard, play/pause/seek ✅
3. Global hotkeys (adjustable), click-through mode, opacity, rounded corners, hover bar, light/dark theme, saved settings ✅
4. Tray app: icon, tray menu, start with Windows, starts hidden, one copy at a time ✅
5. Release: a ready-to-run zip on GitHub Releases, built by CI from a version tag ✅
6. Browser extensions from a folder, separate copies with `--data` ✅
7. Memory saver while hidden, Back / YouTube home in the menu ✅
8. Back / Home / Hide buttons on a see-through bar, mouse side buttons as hotkeys, compact Settings ✅
9. Game testing (Genshin Impact: display modes, hotkeys while the game has focus)
10. Benchmark: game FPS with and without the overlay (PresentMon scripts are in `bench/`); memory reduction

## License

MIT, see [LICENSE](LICENSE). Third-party notices are in [THIRD_PARTY.md](THIRD_PARTY.md).
