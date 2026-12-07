#include "sidequest/win/settings_file.h"

#include <gtest/gtest.h>

#include <windows.h>

#include <filesystem>
#include <fstream>

using namespace sidequest;

namespace {

// A fresh folder under %TEMP% for each test, deleted afterwards.
class SettingsFileTest : public ::testing::Test {
protected:
    void SetUp() override {
        folder_ = std::filesystem::temp_directory_path() /
                  ("sidequest_test_" + std::to_string(GetCurrentProcessId()) + "_" +
                   ::testing::UnitTest::GetInstance()->current_test_info()->name());
        std::filesystem::remove_all(folder_);
    }
    void TearDown() override { std::filesystem::remove_all(folder_); }

    std::wstring path() const { return (folder_ / L"nested" / L"settings.json").wstring(); }

    std::filesystem::path folder_;
};

}  // namespace

TEST_F(SettingsFileTest, MissingFileGivesDefaults) {
    EXPECT_EQ(win::load_settings(path()), Settings{});
}

TEST_F(SettingsFileTest, SaveCreatesFolderAndLoadsBack) {
    Settings s;
    s.opacity = 50;
    s.window = Rect{1, 2, 401, 302};
    ASSERT_TRUE(win::save_settings(path(), s));
    EXPECT_EQ(win::load_settings(path()), s);
    EXPECT_FALSE(std::filesystem::exists(path() + L".tmp"));  // the temporary file was renamed
}

TEST_F(SettingsFileTest, SaveReplacesExistingFile) {
    Settings s;
    s.opacity = 50;
    ASSERT_TRUE(win::save_settings(path(), s));
    s.opacity = 90;
    ASSERT_TRUE(win::save_settings(path(), s));
    EXPECT_EQ(win::load_settings(path()).opacity, 90);
}

TEST_F(SettingsFileTest, BrokenFileGivesDefaults) {
    std::filesystem::create_directories(std::filesystem::path(path()).parent_path());
    std::ofstream(path()) << "{ \"opacity\": ";
    EXPECT_EQ(win::load_settings(path()), Settings{});
}
