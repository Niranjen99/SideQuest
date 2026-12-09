#include "sidequest/hotkey.h"

#include <gtest/gtest.h>

using namespace sidequest;

TEST(Hotkey, ParsesModifiersAndKey) {
    EXPECT_EQ(parse_hotkey("Ctrl+Alt+Space"), (Hotkey{kModCtrl | kModAlt, 0x20}));
    EXPECT_EQ(parse_hotkey("Shift+Win+F5"), (Hotkey{kModShift | kModWin, 0x74}));
    EXPECT_EQ(parse_hotkey("Ctrl+H"), (Hotkey{kModCtrl, 'H'}));
    EXPECT_EQ(parse_hotkey("Alt+7"), (Hotkey{kModAlt, '7'}));
    EXPECT_EQ(parse_hotkey("Ctrl+Numpad3"), (Hotkey{kModCtrl, 0x63}));
    EXPECT_EQ(parse_hotkey("Ctrl+NumpadPlus"), (Hotkey{kModCtrl, 0x6B}));
    EXPECT_EQ(parse_hotkey("F24"), (Hotkey{0, 0x87}));
}

TEST(Hotkey, CaseAndSpacesDontMatter) {
    EXPECT_EQ(parse_hotkey(" control + alt + left "), (Hotkey{kModCtrl | kModAlt, 0x25}));
    EXPECT_EQ(parse_hotkey("CTRL+ALT+PAGEDOWN"), (Hotkey{kModCtrl | kModAlt, 0x22}));
}

TEST(Hotkey, EmptyTextMeansNoHotkey) {
    const auto none = parse_hotkey("");
    ASSERT_TRUE(none);
    EXPECT_TRUE(none->empty());
    EXPECT_EQ(format_hotkey(Hotkey{}), "");
}

TEST(Hotkey, RejectsBadText) {
    EXPECT_FALSE(parse_hotkey("Ctrl+Alt"));        // no key
    EXPECT_FALSE(parse_hotkey("Ctrl+"));           // trailing plus
    EXPECT_FALSE(parse_hotkey("Ctrl++A"));         // empty part
    EXPECT_FALSE(parse_hotkey("A+Ctrl"));          // key before a modifier
    EXPECT_FALSE(parse_hotkey("Ctrl+Banana"));     // unknown key
    EXPECT_FALSE(parse_hotkey("Hyper+A"));         // unknown modifier
    EXPECT_FALSE(parse_hotkey("Ctrl+F25"));        // F-keys end at F24
}

TEST(Hotkey, FormatUsesFixedModifierOrder) {
    EXPECT_EQ(format_hotkey(Hotkey{kModWin | kModShift | kModAlt | kModCtrl, 'X'}), "Ctrl+Alt+Shift+Win+X");
    EXPECT_EQ(format_hotkey(Hotkey{kModCtrl | kModAlt, 0x27}), "Ctrl+Alt+Right");
}

TEST(Hotkey, FormatThenParseGivesTheSameHotkey) {
    for (unsigned key = 1; key <= 0xFE; ++key) {
        if (key_name(key).empty()) continue;
        const Hotkey hotkey{kModCtrl | kModShift, key};
        EXPECT_EQ(parse_hotkey(format_hotkey(hotkey)), hotkey) << format_hotkey(hotkey);
    }
}

TEST(Hotkey, Check) {
    EXPECT_EQ(check_hotkey(Hotkey{kModCtrl, 'A'}), HotkeyProblem::None);
    EXPECT_EQ(check_hotkey(Hotkey{0, 'A'}), HotkeyProblem::NeedsModifier);  // would steal the letter A
    EXPECT_EQ(check_hotkey(Hotkey{0, 0x20}), HotkeyProblem::NeedsModifier);
    EXPECT_EQ(check_hotkey(Hotkey{0, 0x7B}), HotkeyProblem::None);          // F12 alone is fine
    EXPECT_EQ(check_hotkey(Hotkey{kModCtrl, 0xBA}), HotkeyProblem::UnsupportedKey);  // ; (layout-dependent)
    EXPECT_EQ(check_hotkey(Hotkey{}), HotkeyProblem::None);                  // no hotkey
}

TEST(Hotkey, MouseSideButtons) {
    EXPECT_EQ(parse_hotkey("Mouse Back"), (Hotkey{0, kMouseBack}));
    EXPECT_EQ(parse_hotkey("ctrl + mouse forward"), (Hotkey{kModCtrl, kMouseForward}));
    EXPECT_EQ(format_hotkey(Hotkey{kModAlt, kMouseBack}), "Alt+Mouse Back");
    // Alone is fine: SideQuest only listens to the button, the game still gets the click.
    EXPECT_EQ(check_hotkey(Hotkey{0, kMouseBack}), HotkeyProblem::None);
    EXPECT_EQ(check_hotkey(Hotkey{0, kMouseForward}), HotkeyProblem::None);
    EXPECT_TRUE(is_mouse_button(kMouseBack));
    EXPECT_FALSE(is_mouse_button(0x01));  // the left button can't be a hotkey
    EXPECT_TRUE(key_name(0x01).empty());
    EXPECT_FALSE(parse_hotkey("Mouse Left"));
}
