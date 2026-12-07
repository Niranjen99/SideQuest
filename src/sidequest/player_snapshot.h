#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace sidequest {

// Where the player was, read from the page before the browser is closed to free memory, so the
// same video can be reopened at the same second later.
struct PlayerSnapshot {
    int state = -1;          // YouTube's getPlayerState(): -1 unstarted, 0 ended, 1 playing, 2 paused, 3 buffering
    int seconds = 0;         // current time, whole seconds
    std::wstring video_id;   // empty when the page isn't a watch page
    std::wstring playlist;   // empty if none

    bool operator==(const PlayerSnapshot&) const = default;
};

// The page script answers "<state> <seconds> <video id or -> <playlist or ->". Anything else
// (a page without a player, a changed YouTube) gives nullopt.
std::optional<PlayerSnapshot> parse_player_snapshot(std::wstring_view text);

// Playing or buffering: sound is (about to be) coming out, so the browser must stay.
bool is_playing(const PlayerSnapshot& snapshot);

// The watch URL that reopens the video at the same second, or "" if there is no valid video.
std::wstring resume_url(const PlayerSnapshot& snapshot);

}  // namespace sidequest
