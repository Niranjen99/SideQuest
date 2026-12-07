#pragma once

#include <string>
#include <vector>

namespace sidequest::win {

// The unpacked browser extensions in `dir`: every direct subfolder that has a manifest.json,
// sorted by name. A missing folder gives an empty list.
std::vector<std::wstring> extension_folders(const std::wstring& dir);

// An extension SideQuest added to the browser profile, and the folder it came from. WebView2
// remembers installed extensions itself but can't say which folder each one came from, so
// SideQuest keeps this record (Extensions\installed.txt).
struct AddedExtension {
    std::wstring id;
    std::wstring folder;
    bool operator==(const AddedExtension&) const = default;
};

// What to do at start, worked out from the folders now present, the record from last time and the
// ids the profile has installed:
//   add:    folders not installed yet (new, or the profile lost it)
//   keep:   already installed from a folder that is still there; adding again would reload it, and
//           it would not be ready for the first page
//   remove: ids SideQuest added whose folder is gone. Extensions SideQuest didn't add (WebView2
//           ships a couple of its own) are never touched.
struct ExtensionPlan {
    std::vector<std::wstring> add;
    std::vector<AddedExtension> keep;
    std::vector<std::wstring> remove;
};
ExtensionPlan plan_extensions(const std::vector<std::wstring>& folders, const std::vector<AddedExtension>& record,
                              const std::vector<std::wstring>& installed_ids);

// installed.txt: one "id<TAB>folder" line per extension, UTF-8. Missing or broken lines are skipped.
std::vector<AddedExtension> read_extension_record(const std::wstring& path);
bool write_extension_record(const std::wstring& path, const std::vector<AddedExtension>& record);

}  // namespace sidequest::win
