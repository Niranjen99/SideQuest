#include "sidequest/win/single_instance.h"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace sidequest::win {
namespace {

std::wstring exe_path() {
    std::vector<wchar_t> path(MAX_PATH);
    for (;;) {
        const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (length < path.size()) return std::wstring(path.data(), length);
        path.resize(path.size() * 2);
    }
}

// The exe path of the process that owns a window, or "" if Windows won't say.
std::wstring exe_of_window(HWND window) {
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return L"";
    std::vector<wchar_t> path(32768);
    DWORD length = static_cast<DWORD>(path.size());
    std::wstring result;
    if (QueryFullProcessImageNameW(process, 0, path.data(), &length)) result.assign(path.data(), length);
    CloseHandle(process);
    return result;
}

// A window property (a named value stored on the window, readable from other processes) carrying
// a hash of the instance key. Properties hold a HANDLE-sized number, so a hash, not the text.
constexpr wchar_t kKeyProperty[] = L"SideQuest.InstanceKey";

HANDLE key_hash(const std::wstring& key) {
    std::uint32_t hash = 2166136261u;  // FNV-1a, 32 bit: enough to tell a few copies apart
    for (const wchar_t c : key) {
        hash = (hash ^ static_cast<std::uint32_t>(c)) * 16777619u;
    }
    return reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(hash | 1u));  // never 0 (= "no property")
}

struct Search {
    std::wstring exe;
    HANDLE hash = nullptr;
    HWND found = nullptr;
};

}  // namespace

SingleInstance::SingleInstance(const std::wstring& data_dir) {
    // A backslash in a mutex name means a namespace ("Local\..."), so the paths' are replaced.
    // Upper case: Windows paths aren't case-sensitive.
    key_ = exe_path() + L"|" + data_dir;
    std::replace(key_.begin(), key_.end(), L'\\', L'/');
    CharUpperBuffW(key_.data(), static_cast<DWORD>(key_.size()));
    mutex_ = CreateMutexW(nullptr, FALSE, (L"Local\\SideQuest:" + key_).c_str());
    // The mutex existed already: another copy of this exe holds it.
    first_ = !(mutex_ && GetLastError() == ERROR_ALREADY_EXISTS);
}

SingleInstance::~SingleInstance() {
    if (mutex_) CloseHandle(mutex_);
}

void SingleInstance::mark(HWND overlay) const {
    SetPropW(overlay, kKeyProperty, key_hash(key_));
}

bool SingleInstance::hand_over(const std::wstring& url) const {
    Search search{exe_path(), key_hash(key_)};
    EnumWindows(
        [](HWND window, LPARAM param) -> BOOL {
            auto* s = reinterpret_cast<Search*>(param);
            wchar_t name[64]{};
            GetClassNameW(window, name, 64);
            if (std::wstring_view(name) == L"SideQuest.Overlay" && GetPropW(window, kKeyProperty) == s->hash &&
                CompareStringOrdinal(exe_of_window(window).c_str(), -1, s->exe.c_str(), -1, TRUE) == CSTR_EQUAL) {
                s->found = window;
                return FALSE;  // stop
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&search));
    if (!search.found) return false;
    // WM_COPYDATA copies the bytes into the other process for the duration of the call.
    // An empty url still arrives (zero bytes) and means "just show yourself".
    COPYDATASTRUCT data{};
    data.dwData = kOpenUrl;
    data.cbData = static_cast<DWORD>(url.size() * sizeof(wchar_t));
    data.lpData = const_cast<wchar_t*>(url.data());
    DWORD_PTR result = 0;
    return SendMessageTimeoutW(search.found, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&data), SMTO_ABORTIFHUNG,
                               3000, &result) != 0;
}

}  // namespace sidequest::win
