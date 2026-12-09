#pragma once

// Keyboard shortcuts as text ("Ctrl+Alt+Space") and back. Pure, no Windows headers, unit-tested.
// The numbers are Windows' own: modifier bits as RegisterHotKey's MOD_* flags, keys as virtual-key
// codes (VK_*), so the Windows code can pass them straight through.

#include <optional>
#include <string>
#include <string_view>

namespace sidequest {

inline constexpr unsigned kModAlt = 0x1;    // MOD_ALT
inline constexpr unsigned kModCtrl = 0x2;   // MOD_CONTROL
inline constexpr unsigned kModShift = 0x4;  // MOD_SHIFT
inline constexpr unsigned kModWin = 0x8;    // MOD_WIN

// The mouse's side buttons have virtual-key codes too, so they fit in a Hotkey like any key. Windows'
// RegisterHotKey doesn't accept them, so the app catches them another way (it checks them on a timer).
inline constexpr unsigned kMouseBack = 0x05;     // VK_XBUTTON1
inline constexpr unsigned kMouseForward = 0x06;  // VK_XBUTTON2

inline bool is_mouse_button(unsigned key) { return key == kMouseBack || key == kMouseForward; }

struct Hotkey {
    unsigned modifiers = 0;  // kMod* bits
    unsigned key = 0;        // virtual-key code; 0 = no hotkey

    bool empty() const { return key == 0; }
    bool operator==(const Hotkey&) const = default;
};

// The key's name as used in hotkey text ("A", "7", "F5", "Space", "Left", "Numpad3", "Mouse Back"), or empty
// if SideQuest doesn't offer that key.
std::string key_name(unsigned key);

// "Ctrl+Alt+Space" -> Hotkey. Case and spaces around '+' don't matter. An empty string is a valid
// "no hotkey". Nothing for unknown names or a missing key.
std::optional<Hotkey> parse_hotkey(std::string_view text);

// Hotkey -> "Ctrl+Alt+Space" (modifiers always in the order Ctrl, Alt, Shift, Win). Empty for none.
std::string format_hotkey(const Hotkey& hotkey);

enum class HotkeyProblem { None, UnsupportedKey, NeedsModifier };

// Whether a hotkey may be used. Keys other than F1-F24 need at least one modifier: a plain letter
// as a global hotkey would stop that letter working in every other program, including the game.
// The mouse's side buttons don't: SideQuest only listens to them, the game still gets the click.
HotkeyProblem check_hotkey(const Hotkey& hotkey);

}  // namespace sidequest
