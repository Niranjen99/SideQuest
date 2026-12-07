#include "sidequest/player_snapshot.h"

#include <gtest/gtest.h>

using namespace sidequest;

TEST(PlayerSnapshot, ParsesAWatchPage) {
    const auto s = parse_player_snapshot(L"2 754 aqz-KE-bpKQ PLx0sYbCqOb8TBPRdmBHs5Iftvv9TPboYG");
    ASSERT_TRUE(s);
    EXPECT_EQ(s->state, 2);
    EXPECT_EQ(s->seconds, 754);
    EXPECT_EQ(s->video_id, L"aqz-KE-bpKQ");
    EXPECT_EQ(s->playlist, L"PLx0sYbCqOb8TBPRdmBHs5Iftvv9TPboYG");
}

TEST(PlayerSnapshot, DashMeansNone) {
    const auto s = parse_player_snapshot(L"-1 0 - -");  // home page
    ASSERT_TRUE(s);
    EXPECT_TRUE(s->video_id.empty());
    EXPECT_TRUE(s->playlist.empty());
    EXPECT_EQ(resume_url(*s), L"");
}

TEST(PlayerSnapshot, RejectsOddAnswers) {
    EXPECT_FALSE(parse_player_snapshot(L""));
    EXPECT_FALSE(parse_player_snapshot(L"null"));
    EXPECT_FALSE(parse_player_snapshot(L"1 30 aqz-KE-bpKQ"));           // field missing
    EXPECT_FALSE(parse_player_snapshot(L"1 30 aqz-KE-bpKQ - extra"));   // field too many
    EXPECT_FALSE(parse_player_snapshot(L"9 30 aqz-KE-bpKQ -"));         // no such state
    EXPECT_FALSE(parse_player_snapshot(L"1 -5 aqz-KE-bpKQ -"));         // negative time
}

TEST(PlayerSnapshot, PlayingMeansPlayingOrBuffering) {
    for (int state : {-1, 0, 1, 2, 3, 5}) {
        EXPECT_EQ(is_playing(PlayerSnapshot{state, 0, L"aqz-KE-bpKQ", L""}), state == 1 || state == 3) << state;
    }
}

TEST(PlayerSnapshot, ResumeUrlKeepsVideoTimeAndPlaylist) {
    EXPECT_EQ(resume_url({2, 754, L"aqz-KE-bpKQ", L""}), L"https://www.youtube.com/watch?v=aqz-KE-bpKQ&t=754s");
    EXPECT_EQ(resume_url({2, 0, L"aqz-KE-bpKQ", L"PL123"}), L"https://www.youtube.com/watch?v=aqz-KE-bpKQ&list=PL123");
}

TEST(PlayerSnapshot, ResumeUrlRejectsBadIds) {
    EXPECT_EQ(resume_url({2, 10, L"not-an-id", L""}), L"");
    EXPECT_EQ(resume_url({2, 10, L"aqz-KE-bpK&", L""}), L"");
    // A strange playlist is dropped, the video still resumes.
    EXPECT_EQ(resume_url({2, 10, L"aqz-KE-bpKQ", L"PL&evil=1"}), L"https://www.youtube.com/watch?v=aqz-KE-bpKQ&t=10s");
}
