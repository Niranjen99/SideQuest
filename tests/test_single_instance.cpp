#include "sidequest/win/single_instance.h"

#include <gtest/gtest.h>

using sidequest::win::SingleInstance;

TEST(SingleInstance, SecondCopyWithTheSameFolderIsNotFirst) {
    SingleInstance first(L"C:\\SideQuestTest\\A");
    ASSERT_TRUE(first.first());
    SingleInstance second(L"c:\\sidequesttest\\a");  // same exe and folder (case doesn't matter)
    EXPECT_FALSE(second.first());
}

TEST(SingleInstance, OtherDataFolderRunsSideBySide) {
    SingleInstance normal(L"C:\\SideQuestTest\\A");
    SingleInstance test_copy(L"C:\\SideQuestTest\\B");  // started with --data
    EXPECT_TRUE(normal.first());
    EXPECT_TRUE(test_copy.first());
}

TEST(SingleInstance, FreeAgainAfterTheFirstEnds) {
    { SingleInstance gone(L"C:\\SideQuestTest\\A"); }
    SingleInstance again(L"C:\\SideQuestTest\\A");
    EXPECT_TRUE(again.first());
}
