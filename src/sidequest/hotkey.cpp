#include "sidequest/hotkey.h"

#include <array>
#include <cctype>
#include <vector>

namespace sidequest {
namespace {

struct NamedKey {
    unsigned key;
    const char* name;
};

// Keys with names that aren't simply a letter, digit or F-number.
constexpr std::array kNamedKeys{
    NamedKey{0x20, "Space"},    NamedKey{0x21, "PageUp"}, NamedKey{0x22, "PageDown"},
    NamedKey{0x23, "End"},      NamedKey{0x24, "Home"},   NamedKey{0x25, "Left"},
    NamedKey{0x26, "Up"},       NamedKey{0x27, "Right"},  NamedKey{0x28, "Down"},
    NamedKey{0x2D, "Insert"},   NamedKey{0x2E, "Delete"}, NamedKey{0x6B, "NumpadPlus"},
    NamedKey{0x6D, "NumpadMinus"}, NamedKey{kMouseBack, "Mouse Back"}, NamedKey{kMouseForward, "Mouse Forward"},
};

bool equals_ci(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

std::string_view trim(std::string_view s) {
    while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
    while (!s.empty() && s.back() == ' ') s.remove_suffix(1);
    return s;
}

std::optional<unsigned> key_from_name(std::string_view name) {
    for (unsigned key = 0x01; key <= 0xFE; ++key) {
        const std::string n = key_name(key);
        if (!n.empty() && equals_ci(n, name)) return key;
    }
    return std::nullopt;
}

}  // namespace

std::string key_name(unsigned key) {
    if (key >= 'A' && key <= 'Z') return std::string(1, static_cast<char>(key));
    if (key >= '0' && key <= '9') return std::string(1, static_cast<char>(key));
    if (key >= 0x70 && key <= 0x87) return "F" + std::to_string(key - 0x70 + 1);       // F1-F24
    if (key >= 0x60 && key <= 0x69) return "Numpad" + std::to_string(key - 0x60);      // Numpad0-9
    for (const NamedKey& named : kNamedKeys) {
        if (named.key == key) return named.name;
    }
    return {};
}

std::optional<Hotkey> parse_hotkey(std::string_view text) {
    text = trim(text);
    if (text.empty()) return Hotkey{};

    std::vector<std::string_view> parts;
    while (true) {
        const size_t plus = text.find('+');
        parts.push_back(trim(text.substr(0, plus)));
        if (plus == std::string_view::npos) break;
        text.remove_prefix(plus + 1);
    }

    Hotkey hotkey;
    for (size_t i = 0; i < parts.size(); ++i) {
        const std::string_view part = parts[i];
        if (part.empty()) return std::nullopt;  // "Ctrl++A" or "Ctrl+"
        const bool last = i + 1 == parts.size();
        if (equals_ci(part, "Ctrl") || equals_ci(part, "Control")) {
            hotkey.modifiers |= kModCtrl;
        } else if (equals_ci(part, "Alt")) {
            hotkey.modifiers |= kModAlt;
        } else if (equals_ci(part, "Shift")) {
            hotkey.modifiers |= kModShift;
        } else if (equals_ci(part, "Win")) {
            hotkey.modifiers |= kModWin;
        } else if (last) {
            const auto key = key_from_name(part);
            if (!key) return std::nullopt;
            hotkey.key = *key;
        } else {
            return std::nullopt;  // a key name before the end: "A+Ctrl"
        }
    }
    if (hotkey.key == 0) return std::nullopt;  // only modifiers
    return hotkey;
}

std::string format_hotkey(const Hotkey& hotkey) {
    if (hotkey.empty()) return {};
    std::string text;
    if (hotkey.modifiers & kModCtrl) text += "Ctrl+";
    if (hotkey.modifiers & kModAlt) text += "Alt+";
    if (hotkey.modifiers & kModShift) text += "Shift+";
    if (hotkey.modifiers & kModWin) text += "Win+";
    return text + key_name(hotkey.key);
}

HotkeyProblem check_hotkey(const Hotkey& hotkey) {
    if (hotkey.empty()) return HotkeyProblem::None;  // "no hotkey" is always allowed
    if (key_name(hotkey.key).empty()) return HotkeyProblem::UnsupportedKey;
    const bool function_key = hotkey.key >= 0x70 && hotkey.key <= 0x87;
    if (hotkey.modifiers == 0 && !function_key && !is_mouse_button(hotkey.key)) return HotkeyProblem::NeedsModifier;
    return HotkeyProblem::None;
}

}  // namespace sidequest
