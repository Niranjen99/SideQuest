#include "sidequest/win/single_instance.h"

#include <gtest/gtest.h>

using sidequest::win::SingleInstance;

TEST(SingleInstance, SecondCopyOfTheSameExeIsNotFirst) {
    SingleInstance first;
    ASSERT_TRUE(first.first());
    SingleInstance second;  // same exe path, so the same mutex name
    EXPECT_FALSE(second.first());
}

TEST(SingleInstance, FreeAgainAfterTheFirstEnds) {
    { SingleInstance gone; }
    SingleInstance again;
    EXPECT_TRUE(again.first());
}
