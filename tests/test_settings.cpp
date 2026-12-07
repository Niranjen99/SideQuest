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
              "    \"settings\": \"Ctrl+Alt+S\"\n"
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
