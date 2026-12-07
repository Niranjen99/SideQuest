#include "sidequest/command_line.h"

#include "sidequest/youtube_link.h"

namespace sidequest {

CommandLine parse_command_line(const std::vector<std::wstring>& args) {
    CommandLine result;
    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == L"--data") {
            if (i + 1 < args.size()) result.data_dir = args[++i];
            continue;
        }
        if (result.url.empty()) {
            if (const auto link = parse_youtube_link(args[i])) result.url = watch_url(*link);
        }
    }
    // "D:\Test\" and "D:\Test" are the same folder; keep one spelling (the folder name also goes
    // into the single-instance key).
    while (result.data_dir.size() > 3 && (result.data_dir.back() == L'\\' || result.data_dir.back() == L'/')) {
        result.data_dir.pop_back();
    }
    return result;
}

}  // namespace sidequest
