#pragma once
#include "Common.h"
#include <vector>
#include <objidl.h>
#include <array>

namespace Files {
using Plan = std::vector<std::pair<std::wstring, std::wstring>>;
Plan numbered(const std::vector<std::wstring> &paths, const std::wstring &prefix);
Plan promptNames(HWND window, const std::vector<std::wstring> &paths);
bool applyNames(const Plan &plan);
struct Undo {
    Plan changes;
    std::vector<std::array<DWORD, 9>> stamps;
    std::vector<std::array<DWORD, 9>> originalStamps;
    bool copies = false;
    std::wstring created;
    bool shell = false;
    void remember(Plan plan);
    void rememberFolder(const std::wstring &path);
    void useShell();
    HRESULT drop(IDropTarget *target, IDataObject *data, DWORD keys, POINTL pt, DWORD *effect,
                 const std::wstring &destination);
    bool run(HWND window, const std::wstring &directory);
};
std::wstring newFolder(HWND window, const std::wstring &dir);
Plan folderRename(HWND window, const std::wstring &dir);
} // namespace Files
