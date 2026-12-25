#pragma once

#include <windows.h>
#include <string>
#include <unordered_set>
#include <vector>

namespace MediaTools {
enum class Scope { Photos, Videos, Both };
struct Editor {
    std::wstring name, path;
    Scope scope = Scope::Photos;
    bool accepts(bool video) const {
        return scope == Scope::Both || scope == (video ? Scope::Videos : Scope::Photos);
    }
    bool operator==(const Editor&) const = default;
};

std::vector<Editor> loadEditors(const std::wstring& ini);
bool saveEditors(const std::wstring& ini, const std::vector<Editor>& editors);
std::vector<std::wstring> imageExtensions();
std::unordered_set<std::wstring> extensions(bool pictures = true, bool videos = true);
bool launch(const Editor& editor, const std::wstring& path);

// Keep the file and commands together even if a refresh runs inside TrackPopupMenu.
class Menu {
public:
    void addSettings(HMENU parent) const;
    void addOpenWith(HMENU parent, const std::wstring& file, bool video, bool allowManage = true);
    bool handle(HWND owner, int command) const;
private:
    std::wstring file_;
    std::vector<Editor> choices_;
};
} // namespace MediaTools
