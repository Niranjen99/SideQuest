#pragma once

#include <windows.h>

#include <string>

namespace sidequest::win {

// One SideQuest per exe file. Started a second time (by hand while it already runs from "Start
// with Windows", or by opening a link), the new copy hands its link to the running one and exits:
// two copies would mean two tray icons and the second one's hotkeys all refused.
//
// "Per exe file and data folder" (both go into the mutex name), so a development build, or a copy
// started with --data <folder>, can run next to the normal one.
class SingleInstance {
public:
    explicit SingleInstance(const std::wstring& data_dir);
    ~SingleInstance();

    SingleInstance(const SingleInstance&) = delete;
    SingleInstance& operator=(const SingleInstance&) = delete;

    bool first() const { return first_; }

    // Asks the running copy to show itself and, if url isn't empty, to open it (WM_COPYDATA to
    // its overlay window). False if that window can't be found.
    bool hand_over(const std::wstring& url) const;

    // Labels our overlay window, so hand_over() finds this copy's and not another folder's.
    void mark(HWND overlay) const;

    // The WM_COPYDATA id the overlay checks, so it ignores data from anything else.
    static constexpr ULONG_PTR kOpenUrl = 0x5351;  // "SQ"

private:
    HANDLE mutex_ = nullptr;
    bool first_ = true;
    std::wstring key_;  // exe path + data folder, upper case
};

}  // namespace sidequest::win
