#include "sidequest/settings.h"

#include <nlohmann/json.hpp>

#include <algorithm>

namespace sidequest {
namespace {

using nlohmann::json;

constexpr int kMaxWindowSize = 20000;
constexpr int kMinWindowSize = 50;

// Reads an integer member, or nothing if it is missing or not a whole number.
std::optional<int> get_int(const json& object, const char* name) {
    const auto it = object.find(name);
    if (it == object.end() || !it->is_number_integer()) return std::nullopt;
    const auto value = it->get<long long>();
    if (value < -1'000'000 || value > 1'000'000) return std::nullopt;
    return static_cast<int>(value);
}

std::optional<Rect> read_window(const json& root) {
    const auto it = root.find("window");
    if (it == root.end() || !it->is_object()) return std::nullopt;
    const auto x = get_int(*it, "x");
    const auto y = get_int(*it, "y");
    const auto w = get_int(*it, "width");
    const auto h = get_int(*it, "height");
    if (!x || !y || !w || !h) return std::nullopt;
    if (*w < kMinWindowSize || *h < kMinWindowSize || *w > kMaxWindowSize || *h > kMaxWindowSize) {
        return std::nullopt;
    }
    return Rect{*x, *y, *x + *w, *y + *h};
}

const char* corners_id(Corners corners) {
    switch (corners) {
        case Corners::Round: return "round";
        case Corners::Small: return "small";
        case Corners::Square: return "square";
    }
    return "round";
}

}  // namespace

const char* action_id(Action action) {
    switch (action) {
        case Action::TogglePlay: return "play_pause";
        case Action::SeekBack: return "back_10s";
        case Action::SeekForward: return "forward_10s";
        case Action::VolumeUp: return "volume_up";
        case Action::VolumeDown: return "volume_down";
        case Action::ToggleMute: return "mute";
        case Action::OpacityUp: return "opacity_up";
        case Action::OpacityDown: return "opacity_down";
        case Action::ToggleVisible: return "show_hide";
        case Action::ToggleClickThrough: return "click_through";
        case Action::ToggleSettings: return "settings";
        case Action::PageBack: return "page_back";
        case Action::YouTubeHome: return "youtube_home";
    }
    return "";
}

std::wstring action_label(Action action, int rewind_seconds, int forward_seconds) {
    switch (action) {
        case Action::TogglePlay: return L"Play / pause";
        case Action::SeekBack: return L"Rewind " + std::to_wstring(rewind_seconds) + L" s";
        case Action::SeekForward: return L"Forward " + std::to_wstring(forward_seconds) + L" s";
        case Action::VolumeUp: return L"Volume up";
        case Action::VolumeDown: return L"Volume down";
        case Action::ToggleMute: return L"Mute / unmute";
        case Action::OpacityUp: return L"More opaque";
        case Action::OpacityDown: return L"More see-through";
        case Action::ToggleVisible: return L"Show / hide";
        case Action::ToggleClickThrough: return L"Click-through on / off";
        case Action::ToggleSettings: return L"Open / close settings";
        case Action::PageBack: return L"Page back";
        case Action::YouTubeHome: return L"YouTube home";
    }
    return L"";
}

Hotkeys default_hotkeys() {
    constexpr unsigned ctrl_alt = kModCtrl | kModAlt;
    return Hotkeys{
        Hotkey{ctrl_alt, 0x20},  // Space
        Hotkey{ctrl_alt, 0x25},  // Left
        Hotkey{ctrl_alt, 0x27},  // Right
        Hotkey{ctrl_alt, 0x26},  // Up
        Hotkey{ctrl_alt, 0x28},  // Down
        Hotkey{ctrl_alt, 'M'},
        Hotkey{ctrl_alt, 0x21},  // PageUp
        Hotkey{ctrl_alt, 0x22},  // PageDown
        Hotkey{ctrl_alt, 'H'},
        Hotkey{ctrl_alt, 'T'},
        Hotkey{ctrl_alt, 'S'},
        Hotkey{ctrl_alt, 'B'},
        Hotkey{ctrl_alt, 0x24},  // Home
    };
}

Settings settings_from_json(std::string_view text) {
    Settings settings;
    // allow_exceptions = false: broken JSON gives a "discarded" value instead of throwing.
    const json root = json::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object()) return settings;

    settings.window = read_window(root);

    if (const auto opacity = get_int(root, "opacity")) {
        settings.opacity = std::clamp(*opacity, kMinOpacity, 100);
    }

    if (const auto seconds = get_int(root, "free_memory_after_seconds")) {
        settings.free_memory_after_s = std::clamp(*seconds, 0, kMaxFreeMemoryAfterS);
    }

    if (const auto seconds = get_int(root, "rewind_seconds")) {
        settings.rewind_seconds = std::clamp(*seconds, kMinSeekSeconds, kMaxSeekSeconds);
    }
    if (const auto seconds = get_int(root, "forward_seconds")) {
        settings.forward_seconds = std::clamp(*seconds, kMinSeekSeconds, kMaxSeekSeconds);
    }

    if (const auto it = root.find("corners"); it != root.end() && it->is_string()) {
        const auto& value = it->get_ref<const std::string&>();
        for (Corners c : {Corners::Round, Corners::Small, Corners::Square}) {
            if (value == corners_id(c)) settings.corners = c;
        }
    }

    if (const auto it = root.find("hotkeys"); it != root.end() && it->is_object()) {
        for (int i = 0; i < kActionCount; ++i) {
            const auto entry = it->find(action_id(static_cast<Action>(i)));
            if (entry == it->end() || !entry->is_string()) continue;  // keep the default
            const auto hotkey = parse_hotkey(entry->get_ref<const std::string&>());
            if (hotkey && check_hotkey(*hotkey) == HotkeyProblem::None) {
                settings.hotkeys[i] = *hotkey;
            }
        }
    }
    return settings;
}

std::string settings_to_json(const Settings& settings) {
    // ordered_json keeps the members in the order written here, so the file reads naturally.
    nlohmann::ordered_json root;
    if (settings.window) {
        const Rect& r = *settings.window;
        root["window"] = {{"x", r.left}, {"y", r.top}, {"width", r.width()}, {"height", r.height()}};
    }
    root["opacity"] = settings.opacity;
    root["corners"] = corners_id(settings.corners);
    root["free_memory_after_seconds"] = settings.free_memory_after_s;
    root["rewind_seconds"] = settings.rewind_seconds;
    root["forward_seconds"] = settings.forward_seconds;
    nlohmann::ordered_json hotkeys = nlohmann::ordered_json::object();
    for (int i = 0; i < kActionCount; ++i) {
        hotkeys[action_id(static_cast<Action>(i))] = format_hotkey(settings.hotkeys[i]);
    }
    root["hotkeys"] = hotkeys;
    return root.dump(2) + "\n";
}

int conflicting_action(const Hotkeys& hotkeys, int index) {
    if (hotkeys[index].empty()) return -1;
    for (int i = 0; i < kActionCount; ++i) {
        if (i != index && hotkeys[i] == hotkeys[index]) return i;
    }
    return -1;
}

int action_for_mouse_button(const Hotkeys& hotkeys, unsigned button, unsigned modifiers) {
    if (!is_mouse_button(button)) return -1;
    for (int i = 0; i < kActionCount; ++i) {
        if (hotkeys[i] == Hotkey{modifiers, button}) return i;
    }
    return -1;
}

bool uses_mouse_buttons(const Hotkeys& hotkeys) {
    for (const Hotkey& h : hotkeys) {
        if (is_mouse_button(h.key)) return true;
    }
    return false;
}

}  // namespace sidequest
