#pragma once

// What SideQuest remembers between runs, and its JSON form. Pure, unit-tested; the file itself is
// read and written by win/settings_file.

#include "sidequest/geometry.h"
#include "sidequest/hotkey.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace sidequest {

// Things a global hotkey can do.
enum class Action {
    TogglePlay, SeekBack, SeekForward, VolumeUp, VolumeDown, ToggleMute, OpacityUp, OpacityDown, ToggleVisible, ToggleClickThrough,
    ToggleSettings, PageBack, YouTubeHome  // new actions go at the end: the hotkey IDs are index + 1
};
inline constexpr int kActionCount = 13;

using Hotkeys = std::array<Hotkey, kActionCount>;

const char* action_id(Action action);        // the key in settings.json, e.g. "play_pause"
const wchar_t* action_label(Action action);  // for the user, e.g. "Play / pause"

Hotkeys default_hotkeys();

enum class Corners { Round, Small, Square };

inline constexpr int kMinOpacity = 20;  // percent; lower and the overlay is too easy to lose

constexpr int kDefaultFreeMemoryAfterS = 600;
constexpr int kMaxFreeMemoryAfterS = 86400;  // a day

struct Settings {
    std::optional<Rect> window;  // last position and size in screen pixels; none = default place
    int opacity = 100;           // percent, kMinOpacity..100
    Corners corners = Corners::Round;
    // Hidden and not playing for this long: the browser is closed to give its memory back, and
    // the video reopens at the same second when shown. 0 = never.
    int free_memory_after_s = kDefaultFreeMemoryAfterS;
    Hotkeys hotkeys = default_hotkeys();

    bool operator==(const Settings&) const = default;
};

// Reads settings.json text. Never fails: a missing, wrong or broken value falls back to its
// default, so an old or hand-edited file still loads.
Settings settings_from_json(std::string_view json);
std::string settings_to_json(const Settings& settings);

// The index of another action that already uses hotkeys[index], or -1 if none does (or it is empty).
int conflicting_action(const Hotkeys& hotkeys, int index);

// The action whose hotkey is this mouse side button (kMouseBack / kMouseForward) with exactly these
// modifiers held, or -1. Ctrl+Mouse Back doesn't fire plain Mouse Back's action, like keys.
int action_for_mouse_button(const Hotkeys& hotkeys, unsigned button, unsigned modifiers);

// Whether any hotkey is a mouse side button (only then does the app listen to the mouse at all).
bool uses_mouse_buttons(const Hotkeys& hotkeys);

}  // namespace sidequest
