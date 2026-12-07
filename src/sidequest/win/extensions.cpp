#include "sidequest/win/extensions.h"

#include <windows.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace sidequest::win {
namespace {

bool same_path(const std::wstring& a, const std::wstring& b) {
    return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL;  // ignore case
}

bool contains(const std::vector<std::wstring>& ids, const std::wstring& id) {
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

std::string to_utf8(const std::wstring& text) {
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0,
                                         nullptr, nullptr);
    std::string out(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

std::wstring from_utf8(const std::string& text) {
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(size, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size);
    return out;
}

}  // namespace

std::vector<std::wstring> extension_folders(const std::wstring& dir) {
    namespace fs = std::filesystem;
    std::vector<std::wstring> folders;
    std::error_code error;  // the overloads taking an error_code never throw
    for (const auto& entry : fs::directory_iterator(dir, error)) {
        if (entry.is_directory(error) && fs::is_regular_file(entry.path() / L"manifest.json", error)) {
            folders.push_back(entry.path().wstring());
        }
    }
    std::sort(folders.begin(), folders.end());
    return folders;
}

ExtensionPlan plan_extensions(const std::vector<std::wstring>& folders, const std::vector<AddedExtension>& record,
                              const std::vector<std::wstring>& installed_ids) {
    ExtensionPlan plan;
    for (const std::wstring& folder : folders) {
        const auto it = std::find_if(record.begin(), record.end(), [&](const AddedExtension& e) {
            return same_path(e.folder, folder) && contains(installed_ids, e.id);
        });
        if (it != record.end()) {
            plan.keep.push_back(*it);
        } else {
            plan.add.push_back(folder);
        }
    }
    for (const AddedExtension& e : record) {
        const bool folder_still_there =
            std::any_of(folders.begin(), folders.end(), [&](const std::wstring& f) { return same_path(f, e.folder); });
        if (!folder_still_there && contains(installed_ids, e.id) && !contains(plan.remove, e.id)) {
            plan.remove.push_back(e.id);
        }
    }
    return plan;
}

std::vector<AddedExtension> read_extension_record(const std::wstring& path) {
    std::vector<AddedExtension> record;
    std::ifstream file(path, std::ios::binary);
    std::string line;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t tab = line.find('\t');
        if (tab == std::string::npos || tab == 0 || tab + 1 == line.size()) continue;
        record.push_back({from_utf8(line.substr(0, tab)), from_utf8(line.substr(tab + 1))});
    }
    return record;
}

bool write_extension_record(const std::wstring& path, const std::vector<AddedExtension>& record) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    for (const AddedExtension& e : record) file << to_utf8(e.id) << '\t' << to_utf8(e.folder) << '\n';
    return static_cast<bool>(file);
}

}  // namespace sidequest::win
