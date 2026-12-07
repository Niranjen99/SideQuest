#include "sidequest/player_snapshot.h"

#include "sidequest/youtube_link.h"

#include <algorithm>
#include <sstream>

namespace sidequest {
namespace {

// Playlist ids are letters, digits, - and _ (like video ids, only longer).
bool valid_playlist(const std::wstring& list) {
    return !list.empty() && list.size() <= 64 && std::all_of(list.begin(), list.end(), [](wchar_t c) {
        return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'-' ||
               c == L'_';
    });
}

}  // namespace

std::optional<PlayerSnapshot> parse_player_snapshot(std::wstring_view text) {
    std::wistringstream in{std::wstring(text)};
    PlayerSnapshot s;
    std::wstring id;
    std::wstring list;
    std::wstring extra;
    if (!(in >> s.state >> s.seconds >> id >> list) || (in >> extra)) return std::nullopt;
    if (s.state < -1 || s.state > 5 || s.seconds < 0) return std::nullopt;
    if (id != L"-") s.video_id = id;
    if (list != L"-") s.playlist = list;
    return s;
}

bool is_playing(const PlayerSnapshot& snapshot) {
    return snapshot.state == 1 || snapshot.state == 3;
}

std::wstring resume_url(const PlayerSnapshot& snapshot) {
    // The id goes through the same checks as a pasted link, so nothing odd ends up in the URL.
    auto link = parse_youtube_link(L"https://youtu.be/" + snapshot.video_id);
    if (snapshot.video_id.empty() || !link) return L"";
    link->start_seconds = snapshot.seconds;
    if (valid_playlist(snapshot.playlist)) link->playlist = snapshot.playlist;
    return watch_url(*link);
}

}  // namespace sidequest
