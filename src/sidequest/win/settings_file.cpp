#include "sidequest/win/settings_file.h"

#include <windows.h>
#include <shlobj.h>

#include <fstream>
#include <iterator>
#include <sstream>

namespace sidequest::win {

std::wstring settings_path() {
    PWSTR local = nullptr;
    std::wstring path;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local))) {
        path = std::wstring(local) + L"\\SideQuest\\settings.json";
    }
    CoTaskMemFree(local);
    return path;
}

Settings load_settings(const std::wstring& path) {
    // MSVC's file streams accept wide (UTF-16) paths, so folder names in any language work.
    std::ifstream file(path, std::ios::binary);
    if (!file) return Settings{};
    std::ostringstream text;
    text << file.rdbuf();
    return settings_from_json(text.str());
}

bool save_settings(const std::wstring& path, const Settings& settings) {
    if (path.empty()) return false;
    const size_t slash = path.find_last_of(L'\\');
    if (slash != std::wstring::npos) {
        SHCreateDirectoryExW(nullptr, path.substr(0, slash).c_str(), nullptr);  // fine if it exists
    }
    const std::wstring temp = path + L".tmp";
    {
        std::ofstream file(temp, std::ios::binary | std::ios::trunc);
        if (!file) return false;
        file << settings_to_json(settings);
        if (!file.flush()) return false;
    }  // closed here, before the rename
    return MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

}  // namespace sidequest::win
