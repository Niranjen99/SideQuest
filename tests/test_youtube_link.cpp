#include "sidequest/youtube_link.h"

#include <gtest/gtest.h>

using sidequest::parse_start_time;
using sidequest::parse_youtube_link;
using sidequest::watch_url;
using sidequest::YouTubeLink;

namespace {
constexpr wchar_t kId[] = L"dQw4w9WgXcQ";

std::wstring id_of(std::wstring_view text) {
    const auto link = parse_youtube_link(text);
    return link ? link->video_id : L"<none>";
}
}  // namespace

TEST(ParseYouTubeLink, CommonForms) {
    EXPECT_EQ(id_of(L"https://www.youtube.com/watch?v=dQw4w9WgXcQ"), kId);
    EXPECT_EQ(id_of(L"https://youtube.com/watch?v=dQw4w9WgXcQ"), kId);
    EXPECT_EQ(id_of(L"http://www.youtube.com/watch?v=dQw4w9WgXcQ"), kId);
    EXPECT_EQ(id_of(L"www.youtube.com/watch?v=dQw4w9WgXcQ"), kId);
    EXPECT_EQ(id_of(L"https://m.youtube.com/watch?v=dQw4w9WgXcQ"), kId);
    EXPECT_EQ(id_of(L"https://music.youtube.com/watch?v=dQw4w9WgXcQ"), kId);
    EXPECT_EQ(id_of(L"https://youtu.be/dQw4w9WgXcQ"), kId);
    EXPECT_EQ(id_of(L"https://www.youtube.com/shorts/dQw4w9WgXcQ"), kId);
    EXPECT_EQ(id_of(L"https://www.youtube.com/live/dQw4w9WgXcQ?feature=share"), kId);
    EXPECT_EQ(id_of(L"https://www.youtube.com/embed/dQw4w9WgXcQ"), kId);
    EXPECT_EQ(id_of(L"https://www.youtube-nocookie.com/embed/dQw4w9WgXcQ"), kId);
}

TEST(ParseYouTubeLink, VideoParameterAnywhereInQuery) {
    EXPECT_EQ(id_of(L"https://www.youtube.com/watch?feature=share&v=dQw4w9WgXcQ&ab_channel=X"), kId);
}

TEST(ParseYouTubeLink, BareIdAndSurroundingSpaces) {
    EXPECT_EQ(id_of(L"dQw4w9WgXcQ"), kId);
    EXPECT_EQ(id_of(L"  https://youtu.be/dQw4w9WgXcQ \r\n"), kId);
}

TEST(ParseYouTubeLink, HostIsCaseInsensitive) {
    EXPECT_EQ(id_of(L"HTTPS://WWW.YOUTUBE.COM/watch?v=dQw4w9WgXcQ"), kId);
}

TEST(ParseYouTubeLink, StartTimeAndPlaylist) {
    const auto link = parse_youtube_link(L"https://youtu.be/dQw4w9WgXcQ?si=abc&t=1m30s");
    ASSERT_TRUE(link);
    EXPECT_EQ(link->start_seconds, 90);

    const auto in_list = parse_youtube_link(
        L"https://www.youtube.com/watch?v=dQw4w9WgXcQ&list=PLx0sYbCqOb8TBPRdmBHs5Iftvv9TPboYG&index=2");
    ASSERT_TRUE(in_list);
    EXPECT_EQ(in_list->playlist, L"PLx0sYbCqOb8TBPRdmBHs5Iftvv9TPboYG");

    const auto embed = parse_youtube_link(L"https://www.youtube.com/embed/dQw4w9WgXcQ?start=42");
    ASSERT_TRUE(embed);
    EXPECT_EQ(embed->start_seconds, 42);
}

TEST(ParseYouTubeLink, FragmentIsIgnored) {
    const auto link = parse_youtube_link(L"https://www.youtube.com/watch?v=dQw4w9WgXcQ&t=5#comments");
    ASSERT_TRUE(link);
    EXPECT_EQ(link->start_seconds, 5);
}

TEST(ParseYouTubeLink, RejectsOtherText) {
    EXPECT_FALSE(parse_youtube_link(L""));
    EXPECT_FALSE(parse_youtube_link(L"hello world"));
    EXPECT_FALSE(parse_youtube_link(L"https://www.youtube.com/"));
    EXPECT_FALSE(parse_youtube_link(L"https://www.youtube.com/watch?v=short"));
    EXPECT_FALSE(parse_youtube_link(L"https://www.youtube.com/watch?v=dQw4w9WgXcQQ"));  // 12 characters
    EXPECT_FALSE(parse_youtube_link(L"https://www.youtube.com/@SomeChannel"));
    EXPECT_FALSE(parse_youtube_link(L"https://notyoutube.com/watch?v=dQw4w9WgXcQ"));
    EXPECT_FALSE(parse_youtube_link(L"https://youtube.com.evil.example/watch?v=dQw4w9WgXcQ"));
    EXPECT_FALSE(parse_youtube_link(L"https://vimeo.com/dQw4w9WgXcQ"));
    EXPECT_FALSE(parse_youtube_link(L"dQw4w9WgX!Q"));
}

TEST(ParseStartTime, Formats) {
    EXPECT_EQ(parse_start_time(L"90"), 90);
    EXPECT_EQ(parse_start_time(L"90s"), 90);
    EXPECT_EQ(parse_start_time(L"1m30s"), 90);
    EXPECT_EQ(parse_start_time(L"1h2m3s"), 3723);
    EXPECT_EQ(parse_start_time(L"2m"), 120);
    EXPECT_EQ(parse_start_time(L"0"), 0);
}

TEST(ParseStartTime, Rejects) {
    EXPECT_FALSE(parse_start_time(L""));
    EXPECT_FALSE(parse_start_time(L"abc"));
    EXPECT_FALSE(parse_start_time(L"1m30"));   // trailing number after a unit is ambiguous
    EXPECT_FALSE(parse_start_time(L"m30s"));   // unit with no number
    EXPECT_FALSE(parse_start_time(L"-5"));
    EXPECT_FALSE(parse_start_time(L"99999999999"));  // overflow
}

TEST(WatchUrl, BuildsNormalWatchPage) {
    EXPECT_EQ(watch_url(YouTubeLink{kId, {}, 0}), L"https://www.youtube.com/watch?v=dQw4w9WgXcQ");
    EXPECT_EQ(watch_url(YouTubeLink{kId, L"PL123", 90}),
              L"https://www.youtube.com/watch?v=dQw4w9WgXcQ&list=PL123&t=90s");
}

TEST(WatchUrl, ShortsLinkOpensAsNormalVideo) {
    const auto link = parse_youtube_link(L"https://www.youtube.com/shorts/dQw4w9WgXcQ");
    ASSERT_TRUE(link);
    EXPECT_EQ(watch_url(*link), L"https://www.youtube.com/watch?v=dQw4w9WgXcQ");
}
