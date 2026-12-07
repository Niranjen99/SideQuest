#include "sidequest/youtube_link.h"

#include <array>

namespace sidequest {
namespace {

bool is_id_char(wchar_t c) {
    return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') ||
           c == L'-' || c == L'_';
}

bool is_video_id(std::wstring_view s) {
    if (s.size() != 11) return false;
    for (wchar_t c : s) {
        if (!is_id_char(c)) return false;
    }
    return true;
}

bool is_playlist_id(std::wstring_view s) {
    if (s.empty() || s.size() > 64) return false;
    for (wchar_t c : s) {
        if (!is_id_char(c)) return false;
    }
    return true;
}

bool starts_with_ci(std::wstring_view s, std::wstring_view prefix) {
    if (s.size() < prefix.size()) return false;
    for (size_t i = 0; i < prefix.size(); ++i) {
        wchar_t c = s[i];
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
        if (c != prefix[i]) return false;
    }
    return true;
}

std::wstring_view trim(std::wstring_view s) {
    constexpr std::wstring_view space = L" \t\r\n";
    const size_t first = s.find_first_not_of(space);
    if (first == std::wstring_view::npos) return {};
    const size_t last = s.find_last_not_of(space);
    return s.substr(first, last - first + 1);
}

// Value of key in a query string "a=1&b=2" (no URL decoding: YouTube's values never need it).
std::wstring_view query_value(std::wstring_view query, std::wstring_view key) {
    while (!query.empty()) {
        const size_t amp = query.find(L'&');
        const std::wstring_view pair = query.substr(0, amp);
        const size_t eq = pair.find(L'=');
        if (eq != std::wstring_view::npos && pair.substr(0, eq) == key) {
            return pair.substr(eq + 1);
        }
        if (amp == std::wstring_view::npos) break;
        query.remove_prefix(amp + 1);
    }
    return {};
}

// First path segment after prefix, up to the next / ? or #.
std::wstring_view segment_after(std::wstring_view path, std::wstring_view prefix) {
    if (!starts_with_ci(path, prefix)) return {};
    path.remove_prefix(prefix.size());
    return path.substr(0, path.find_first_of(L"/?#"));
}

}  // namespace

std::optional<int> parse_start_time(std::wstring_view text) {
    if (text.empty()) return std::nullopt;

    long long total = 0;
    long long number = 0;
    bool have_digits = false;
    bool used_unit = false;
    for (wchar_t c : text) {
        if (c >= L'0' && c <= L'9') {
            number = number * 10 + (c - L'0');
            if (number > 1'000'000'000) return std::nullopt;  // nonsense, and avoids overflow
            have_digits = true;
            continue;
        }
        if (!have_digits) return std::nullopt;  // a unit with no number before it
        switch (c) {
            case L'h': total += number * 3600; break;
            case L'm': total += number * 60; break;
            case L's': total += number; break;
            default: return std::nullopt;
        }
        number = 0;
        have_digits = false;
        used_unit = true;
    }
    if (have_digits) {
        // Trailing digits without a unit: plain seconds ("90"), but not after other units ("1m30").
        if (used_unit) return std::nullopt;
        total = number;
    }
    if (total > 1'000'000'000) return std::nullopt;
    return static_cast<int>(total);
}

std::optional<YouTubeLink> parse_youtube_link(std::wstring_view text) {
    text = trim(text);
    if (is_video_id(text)) {
        return YouTubeLink{std::wstring(text), {}, 0};
    }

    if (starts_with_ci(text, L"https://")) {
        text.remove_prefix(8);
    } else if (starts_with_ci(text, L"http://")) {
        text.remove_prefix(7);
    }

    const size_t slash = text.find(L'/');
    if (slash == std::wstring_view::npos) return std::nullopt;
    std::wstring_view host = text.substr(0, slash);
    std::wstring_view rest = text.substr(slash);  // "/watch?v=..." etc.

    for (std::wstring_view sub : {L"www.", L"m.", L"music."}) {
        if (starts_with_ci(host, sub)) {
            host.remove_prefix(sub.size());
            break;
        }
    }
    const bool short_host = starts_with_ci(host, L"youtu.be") && host.size() == 8;
    const bool long_host = (starts_with_ci(host, L"youtube.com") && host.size() == 11) ||
                           (starts_with_ci(host, L"youtube-nocookie.com") && host.size() == 20);
    if (!short_host && !long_host) return std::nullopt;

    const size_t qmark = rest.find(L'?');
    std::wstring_view path = rest.substr(0, qmark);
    std::wstring_view query = qmark == std::wstring_view::npos ? std::wstring_view{} : rest.substr(qmark + 1);
    query = query.substr(0, query.find(L'#'));

    std::wstring_view id;
    if (short_host) {
        id = segment_after(path, L"/");
    } else if (starts_with_ci(path, L"/watch")) {
        id = query_value(query, L"v");
    } else {
        constexpr std::array prefixes{L"/shorts/", L"/live/", L"/embed/", L"/v/"};
        for (const wchar_t* prefix : prefixes) {
            id = segment_after(path, prefix);
            if (!id.empty()) break;
        }
    }
    if (!is_video_id(id)) return std::nullopt;

    YouTubeLink link{std::wstring(id), {}, 0};
    if (const std::wstring_view list = query_value(query, L"list"); is_playlist_id(list)) {
        link.playlist = std::wstring(list);
    }
    std::wstring_view t = query_value(query, L"t");
    if (t.empty()) t = query_value(query, L"start");
    if (const auto seconds = parse_start_time(t)) {
        link.start_seconds = *seconds;
    }
    return link;
}

std::wstring watch_url(const YouTubeLink& link) {
    std::wstring url = L"https://www.youtube.com/watch?v=" + link.video_id;
    if (!link.playlist.empty()) {
        url += L"&list=" + link.playlist;
    }
    if (link.start_seconds > 0) {
        url += L"&t=" + std::to_wstring(link.start_seconds) + L"s";
    }
    return url;
}

}  // namespace sidequest
