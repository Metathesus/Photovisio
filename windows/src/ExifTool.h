#pragma once
#include <windows.h>
#include <string>
#include <vector>

namespace ExifTool {
struct Command {
    std::wstring name, args;
    bool operator==(const Command &) const = default;
};
struct Config {
    std::wstring exe;
    std::vector<Command> commands;
    bool available() const;
};
Config load();
Config load(const std::wstring &ini);
bool save(const std::wstring &ini, const Config &config);
struct Result {
    DWORD code;
    std::wstring output;
};
Result run(const std::wstring &exe, const std::wstring &arguments, const std::vector<std::wstring> &files);
void configure(HWND owner, const std::wstring &path = {});
struct Menu {
    Config config;
    std::vector<std::wstring> files;
    bool ranCommand = false;
    void append(HMENU parent, std::vector<std::wstring> selection, int basicCommand, Config current = load());
    bool handle(HWND owner, int id);
};
} // namespace ExifTool
