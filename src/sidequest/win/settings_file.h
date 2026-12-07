#pragma once

#include "sidequest/settings.h"

#include <string>

namespace sidequest::win {

// %LOCALAPPDATA%\SideQuest: settings.json, the browser profile (WebView2\) and Extensions\.
// Empty if Windows can't say where that is.
std::wstring default_data_folder();

// A missing or unreadable file gives the defaults.
Settings load_settings(const std::wstring& path);

// Writes a temporary file and then replaces the old one in one step, so a crash or power cut
// halfway through leaves the old file, never a half-written one. Creates the folder if needed.
bool save_settings(const std::wstring& path, const Settings& settings);

}  // namespace sidequest::win
