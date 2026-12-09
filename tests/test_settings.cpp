#include "sidequest/settings.h"

#include <gtest/gtest.h>

using namespace sidequest;

TEST(Settings, DefaultsForEmptyOrBrokenText) {
    EXPECT_EQ(settings_from_json(""), Settings{});
    EXPECT_EQ(settings_from_json("{ not json"), Settings{});
    EXPECT_EQ(settings_from_json("[1, 2, 3]"), Settings{});
    EXPECT_EQ(settings_from_json("{}"), Settings{});
}

TEST(Settings, RoundTrip) {
    Settings s;
    s.window = Rect{-1500, 40, -1000, 340};
    s.opacity = 75;
    s.corners = Corners::Small;
    s.hotkeys[0] = Hotkey{kModShift, 0x7A};  // Shift+F11
    s.hotkeys[3] = Hotkey{};                 // volume up: none
    EXPECT_EQ(settings_from_json(settings_to_json(s)), s);
}

TEST(Settings, FileLooksLikeThis) {
    Settings s;
    s.window = Rect{100, 200, 592, 504};
    EXPECT_EQ(settings_to_json(s),
              "{\n"
              "  \"window\": {\n"
              "    \"x\": 100,\n"
              "    \"y\": 200,\n"
              "    \"width\": 492,\n"
              "    \"height\": 304\n"
              "  },\n"
              "  \"opacity\": 100,\n"
              "  \"corners\": \"round\",\n"
              "  \"free_memory_after_seconds\": 600,\n"
              "  \"rewind_seconds\": 10,\n"
              "  \"forward_seconds\": 10,\n"
              "  \"hotkeys\": {\n"
              "    \"play_pause\": \"Ctrl+Alt+Space\",\n"
              "    \"back_10s\": \"Ctrl+Alt+Left\",\n"
              "    \"forward_10s\": \"Ctrl+Alt+Right\",\n"
              "    \"volume_up\": \"Ctrl+Alt+Up\",\n"
              "    \"volume_down\": \"Ctrl+Alt+Down\",\n"
              "    \"mute\": \"Ctrl+Alt+M\",\n"
              "    \"opacity_up\": \"Ctrl+Alt+PageUp\",\n"
              "    \"opacity_down\": \"Ctrl+Alt+PageDown\",\n"
              "    \"show_hide\": \"Ctrl+Alt+H\",\n"
              "    \"click_through\": \"Ctrl+Alt+T\",\n"
              "    \"settings\": \"Ctrl+Alt+S\",\n"
              "    \"page_back\": \"Ctrl+Alt+B\",\n"
              "    \"youtube_home\": \"Ctrl+Alt+Home\"\n"
              "  }\n"
              "}\n");
}

TEST(Settings, BadValuesFallBackOneByOne) {
    const Settings s = settings_from_json(R"({
        "window": {"x": 10, "y": 10, "width": 5, "height": 300},
        "opacity": "loud",
        "corners": "hexagon",
        "hotkeys": {"play_pause": "Ctrl+Banana", "back_10s": "A", "show_hide": "Ctrl+Shift+F9", "volume_up": 7}
    })");
    EXPECT_FALSE(s.window);  // too narrow
    EXPECT_EQ(s.opacity, 100);
    EXPECT_EQ(s.corners, Corners::Round);
    const Hotkeys defaults = default_hotkeys();
    EXPECT_EQ(s.hotkeys[0], defaults[0]);  // unknown key name
    EXPECT_EQ(s.hotkeys[1], defaults[1]);  // a letter without a modifier is refused
    EXPECT_EQ(s.hotkeys[3], defaults[3]);  // not a string
    EXPECT_EQ(s.hotkeys[static_cast<int>(Action::ToggleVisible)], (Hotkey{kModCtrl | kModShift, 0x78}));  // the good value is used
}

TEST(Settings, OpacityIsClamped) {
    EXPECT_EQ(settings_from_json(R"({"opacity": 5})").opacity, kMinOpacity);
    EXPECT_EQ(settings_from_json(R"({"opacity": 250})").opacity, 100);
    EXPECT_EQ(settings_from_json(R"({"opacity": 60})").opacity, 60);
}

TEST(Settings, FreeMemoryDelayIsClamped) {
    EXPECT_EQ(settings_from_json(R"({"free_memory_after_seconds": -5})").free_memory_after_s, 0);
    EXPECT_EQ(settings_from_json(R"({"free_memory_after_seconds": 500000})").free_memory_after_s,
              kMaxFreeMemoryAfterS);
    EXPECT_EQ(settings_from_json(R"({"free_memory_after_seconds": "soon"})").free_memory_after_s,
              kDefaultFreeMemoryAfterS);
    EXPECT_EQ(settings_from_json(R"({"free_memory_after_seconds": 30})").free_memory_after_s, 30);
    EXPECT_EQ(settings_from_json(R"({})").free_memory_after_s, kDefaultFreeMemoryAfterS);
}

TEST(Settings, SeekStepsDefaultsAndLimits) {
    const Settings old = settings_from_json(R"({})");  // old files keep 10 s both ways
    EXPECT_EQ(old.rewind_seconds, kDefaultSeekSeconds);
    EXPECT_EQ(old.forward_seconds, kDefaultSeekSeconds);
    const Settings mixed = settings_from_json(R"({"rewind_seconds": 5, "forward_seconds": 15})");
    EXPECT_EQ(mixed.rewind_seconds, 5);
    EXPECT_EQ(mixed.forward_seconds, 15);
    EXPECT_EQ(settings_from_json(R"({"rewind_seconds": 0})").rewind_seconds, kMinSeekSeconds);
    EXPECT_EQ(settings_from_json(R"({"forward_seconds": 5000})").forward_seconds, kMaxSeekSeconds);
    EXPECT_EQ(settings_from_json(R"({"forward_seconds": "fast"})").forward_seconds, kDefaultSeekSeconds);
    Settings s;
    s.rewind_seconds = 5;
    s.forward_seconds = 30;
    const Settings back = settings_from_json(settings_to_json(s));
    EXPECT_EQ(back.rewind_seconds, 5);
    EXPECT_EQ(back.forward_seconds, 30);
}

TEST(Settings, SeekLabelsShowEachStep) {
    EXPECT_EQ(action_label(Action::SeekBack, 5, 15), L"Rewind 5 s");
    EXPECT_EQ(action_label(Action::SeekForward, 5, 15), L"Forward 15 s");
    EXPECT_EQ(action_label(Action::TogglePlay, 5, 15), L"Play / pause");
}

TEST(Settings, EmptyHotkeyMeansNone) {
    const Settings s = settings_from_json(R"({"hotkeys": {"click_through": ""}})");
    EXPECT_TRUE(s.hotkeys[static_cast<int>(Action::ToggleClickThrough)].empty());
}

TEST(Settings, UnknownMembersAreIgnored) {
    const Settings s = settings_from_json(R"({"opacity": 90, "future_setting": true})");
    EXPECT_EQ(s.opacity, 90);
}

TEST(Settings, ConflictingAction) {
    Hotkeys h = default_hotkeys();
    EXPECT_EQ(conflicting_action(h, 0), -1);
    h[4] = h[0];
    EXPECT_EQ(conflicting_action(h, 0), 4);
    EXPECT_EQ(conflicting_action(h, 4), 0);
    h[0] = Hotkey{};
    h[4] = Hotkey{};
    EXPECT_EQ(conflicting_action(h, 0), -1);  // two empty hotkeys don't conflict
}

TEST(Settings, DefaultHotkeysAreValidAndDistinct) {
    const Hotkeys h = default_hotkeys();
    for (int i = 0; i < kActionCount; ++i) {
        EXPECT_EQ(check_hotkey(h[i]), HotkeyProblem::None);
        EXPECT_EQ(conflicting_action(h, i), -1);
        EXPECT_STRNE(action_id(static_cast<Action>(i)), "");
    }
}

TEST(Settings, MouseButtonFindsItsAction) {
    Hotkeys h = default_hotkeys();
    EXPECT_FALSE(uses_mouse_buttons(h));  // the defaults are all keys
    EXPECT_EQ(action_for_mouse_button(h, kMouseBack, 0), -1);

    h[static_cast<int>(Action::SeekBack)] = Hotkey{0, kMouseBack};
    h[static_cast<int>(Action::TogglePlay)] = Hotkey{kModCtrl, kMouseBack};
    EXPECT_TRUE(uses_mouse_buttons(h));
    EXPECT_EQ(action_for_mouse_button(h, kMouseBack, 0), static_cast<int>(Action::SeekBack));
    EXPECT_EQ(action_for_mouse_button(h, kMouseBack, kModCtrl), static_cast<int>(Action::TogglePlay));
    EXPECT_EQ(action_for_mouse_button(h, kMouseBack, kModAlt), -1);  // modifiers must match exactly
    EXPECT_EQ(action_for_mouse_button(h, kMouseForward, 0), -1);
    EXPECT_EQ(action_for_mouse_button(h, 0x20, kModCtrl | kModAlt), -1);  // keys aren't looked up here

    const Settings back = settings_from_json(settings_to_json(Settings{.hotkeys = h}));
    EXPECT_EQ(back.hotkeys, h);  // saved as "Mouse Back" / "Ctrl+Mouse Back" and read back
}
