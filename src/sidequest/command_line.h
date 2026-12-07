#pragma once

#include <string>
#include <vector>

namespace sidequest {

// What sidequest.exe was started with:
//
//     sidequest.exe [--data <folder>] [<YouTube link>]
//
// --data: keep settings, the browser profile (sign-in) and extensions in <folder> instead of
// %LOCALAPPDATA%\SideQuest. A copy started with its own folder is fully separate: own sign-in,
// own extensions, and it can run next to the normal one.
struct CommandLine {
    std::wstring data_dir;  // empty: the default folder
    std::wstring url;       // watch-page URL, empty if no YouTube link was given
};

// args: the arguments after the program name. Anything not understood is ignored, so a stray
// argument never stops the app from starting.
CommandLine parse_command_line(const std::vector<std::wstring>& args);

}  // namespace sidequest
