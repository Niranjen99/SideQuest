#include "sidequest/command_line.h"
#include "sidequest/win/extensions.h"

#include <gtest/gtest.h>

#include <windows.h>

#include <filesystem>
#include <fstream>

using namespace sidequest;

TEST(CommandLine, Nothing) {
    const CommandLine c = parse_command_line({});
    EXPECT_TRUE(c.data_dir.empty());
    EXPECT_TRUE(c.url.empty());
}

TEST(CommandLine, LinkOnly) {
    const CommandLine c = parse_command_line({L"https://youtu.be/aqz-KE-bpKQ?t=90"});
    EXPECT_EQ(c.url, L"https://www.youtube.com/watch?v=aqz-KE-bpKQ&t=90s");
    EXPECT_TRUE(c.data_dir.empty());
}

TEST(CommandLine, DataFolderAndLinkInAnyOrder) {
    const CommandLine a = parse_command_line({L"--data", L"D:\\SQ Test", L"https://youtu.be/aqz-KE-bpKQ"});
    const CommandLine b = parse_command_line({L"https://youtu.be/aqz-KE-bpKQ", L"--data", L"D:\\SQ Test"});
    EXPECT_EQ(a.data_dir, L"D:\\SQ Test");
    EXPECT_EQ(a.url, L"https://www.youtube.com/watch?v=aqz-KE-bpKQ");
    EXPECT_EQ(b.data_dir, a.data_dir);
    EXPECT_EQ(b.url, a.url);
}

TEST(CommandLine, TrailingSlashIsDropped) {
    EXPECT_EQ(parse_command_line({L"--data", L"D:\\Test\\"}).data_dir, L"D:\\Test");
    EXPECT_EQ(parse_command_line({L"--data", L"D:\\"}).data_dir, L"D:\\");  // a drive root keeps it
}

TEST(CommandLine, OddInputIsIgnored) {
    EXPECT_TRUE(parse_command_line({L"--data"}).data_dir.empty());  // no folder after it
    const CommandLine c = parse_command_line({L"--verbose", L"not a link", L"https://example.com/watch?v=aqz-KE-bpKQ"});
    EXPECT_TRUE(c.url.empty());
    EXPECT_TRUE(c.data_dir.empty());
}

TEST(ExtensionFolders, OnlyFoldersWithAManifest) {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / ("sidequest_ext_" + std::to_string(GetCurrentProcessId()));
    fs::remove_all(root);
    fs::create_directories(root / L"b-blocker");
    fs::create_directories(root / L"a-other");
    fs::create_directories(root / L"no-manifest");
    std::ofstream(root / L"b-blocker" / L"manifest.json") << "{}";
    std::ofstream(root / L"a-other" / L"manifest.json") << "{}";
    std::ofstream(root / L"loose-file.json") << "{}";

    const auto found = win::extension_folders(root.wstring());
    ASSERT_EQ(found.size(), 2u);
    EXPECT_EQ(fs::path(found[0]).filename(), L"a-other");  // sorted
    EXPECT_EQ(fs::path(found[1]).filename(), L"b-blocker");

    fs::remove_all(root);
    EXPECT_TRUE(win::extension_folders(root.wstring()).empty());  // missing folder: nothing, no error
}


using win::AddedExtension;
using win::plan_extensions;

// Raw strings (LR"(...)"), so the backslashes in the paths need no escaping.
TEST(ExtensionPlan, FirstStartAddsEveryFolder) {
    const auto plan = plan_extensions({LR"(D:\Ext\ublock)"}, {}, {L"builtin1", L"builtin2"});
    EXPECT_EQ(plan.add, std::vector<std::wstring>{LR"(D:\Ext\ublock)"});
    EXPECT_TRUE(plan.keep.empty());
    EXPECT_TRUE(plan.remove.empty());  // WebView2's own extensions are left alone
}

TEST(ExtensionPlan, AlreadyInstalledIsKeptNotAddedAgain) {
    const std::vector<AddedExtension> record{{L"abc", LR"(D:\Ext\ublock)"}};
    const auto plan = plan_extensions({LR"(d:\ext\UBLOCK)"}, record, {L"builtin1", L"abc"});  // case differs
    EXPECT_TRUE(plan.add.empty());
    EXPECT_EQ(plan.keep, record);
    EXPECT_TRUE(plan.remove.empty());
}

TEST(ExtensionPlan, RecordedButGoneFromProfileIsAddedAgain) {
    const auto plan = plan_extensions({LR"(D:\Ext\ublock)"}, {{L"abc", LR"(D:\Ext\ublock)"}}, {L"builtin1"});
    EXPECT_EQ(plan.add, std::vector<std::wstring>{LR"(D:\Ext\ublock)"});
    EXPECT_TRUE(plan.keep.empty());
}

TEST(ExtensionPlan, DeletedFolderIsRemovedOnlyIfWeAddedIt) {
    const std::vector<AddedExtension> record{{L"abc", LR"(D:\Ext\ublock)"}, {L"old", LR"(D:\Ext\gone-already)"}};
    const auto plan = plan_extensions({}, record, {L"builtin1", L"abc"});
    EXPECT_EQ(plan.remove, std::vector<std::wstring>{L"abc"});  // "old" isn't installed any more
    EXPECT_TRUE(plan.add.empty());
}

TEST(ExtensionRecord, RoundTripAndBrokenLines) {
    namespace fs = std::filesystem;
    const fs::path file = fs::temp_directory_path() / ("sidequest_record_" + std::to_string(GetCurrentProcessId()));
    // The second folder name is "été": non-ASCII must survive the UTF-8 round trip.
    const std::vector<AddedExtension> record{{L"abc", LR"(D:\Ext\ublock)"},
                                             {L"def", std::wstring(LR"(D:\Ext\)") + L"\u00e9t\u00e9"}};
    ASSERT_TRUE(win::write_extension_record(file.wstring(), record));
    EXPECT_EQ(win::read_extension_record(file.wstring()), record);

    std::ofstream(file, std::ios::app) << "no tab here\n\tno id\nno folder\t\n";
    EXPECT_EQ(win::read_extension_record(file.wstring()), record);
    fs::remove(file);
    EXPECT_TRUE(win::read_extension_record(file.wstring()).empty());
}
