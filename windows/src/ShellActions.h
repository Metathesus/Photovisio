#pragma once
#include "Common.h"
#include <shellapi.h>
#include <shlobj.h>
#include <vector>

namespace Files {
struct Undo;
enum Action { Copy = 101, Cut, Paste, Rename, Recycle, Reveal, Permanent, Drag };
bool transfer(HWND owner, const std::vector<std::wstring>& paths, const std::wstring& directory, bool move, Undo &undo);
void perform(HWND owner, Action action, const std::wstring &directory, const std::vector<std::wstring> &paths,
             const std::wstring &name = {}, Undo *undo = nullptr);
std::wstring choose(HWND owner);
ComPtr<IDropTarget> target(HWND owner, const std::wstring &directory);
bool paste(HWND owner, IDataObject *data, const std::wstring &directory, Undo *undo);
} // namespace Files
