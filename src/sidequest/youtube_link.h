#pragma once

// Understanding YouTube links. Pure functions, no Windows headers, unit-tested.

#include <optional>
#include <string>
#include <string_view>

namespace sidequest {

struct YouTubeLink {
    std::wstring video_id;   // always 11 characters: A-Z a-z 0-9 - _
    std::wstring playlist;   // the list= value, or empty
    int start_seconds = 0;   // from t= or start=, 0 if none

    bool operator==(const YouTubeLink&) const = default;
};

// Accepts the link forms people copy: youtube.com/watch?v=ID, youtu.be/ID, /shorts/ID, /live/ID,
// /embed/ID, m. and music. hosts, with or without https://, and a bare 11-character video ID.
// Returns nothing if the text is not a YouTube video link.
std::optional<YouTubeLink> parse_youtube_link(std::wstring_view text);

// "90", "90s", "1m30s", "1h2m3s" -> seconds. Nothing if the format is wrong.
std::optional<int> parse_start_time(std::wstring_view text);

// The normal watch page for a link: https://www.youtube.com/watch?v=ID[&list=...][&t=Ns].
// Shorts and live links open as normal videos this way, which suits a small player.
std::wstring watch_url(const YouTubeLink& link);

}  // namespace sidequest
