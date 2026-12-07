#include "sidequest/win/single_instance.h"

#include <algorithm>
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

struct Search {
    std::wstring exe;
    HWND found = nullptr;
};

}  // namespace

SingleInstance::SingleInstance() {
    // A backslash in a mutex name means a namespace ("Local\..."), so the path's are replaced.
    // Upper case: Windows paths aren't case-sensitive.
    std::wstring key = exe_path();
    std::replace(key.begin(), key.end(), L'\\', L'/');
    CharUpperBuffW(key.data(), static_cast<DWORD>(key.size()));
    mutex_ = CreateMutexW(nullptr, FALSE, (L"Local\\SideQuest:" + key).c_str());
    // The mutex existed already: another copy of this exe holds it.
    first_ = !(mutex_ && GetLastError() == ERROR_ALREADY_EXISTS);
}

SingleInstance::~SingleInstance() {
    if (mutex_) CloseHandle(mutex_);
}

bool SingleInstance::hand_over(const std::wstring& url) const {
    Search search{exe_path()};
    EnumWindows(
        [](HWND window, LPARAM param) -> BOOL {
            auto* s = reinterpret_cast<Search*>(param);
            wchar_t name[64]{};
            GetClassNameW(window, name, 64);
            if (std::wstring_view(name) == L"SideQuest.Overlay" &&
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
