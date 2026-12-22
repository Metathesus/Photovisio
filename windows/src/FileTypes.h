#pragma once
#include <windows.h>
#include <string>
#include <vector>

namespace FileTypes {
struct Type {
    std::wstring extension;
    bool video, selected;
};
void choose(HWND owner);
// The root is HKCU in the application. Tests use an isolated temporary subkey.
LSTATUS apply(HKEY root, const std::vector<Type> &types, std::wstring &failed);
bool listed(HKEY root, const std::wstring &extension);
} // namespace FileTypes
