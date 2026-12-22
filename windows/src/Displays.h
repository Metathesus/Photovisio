#pragma once
#include <windows.h>
#include <string>
#include <vector>

namespace Displays {
struct Screen {
    HMONITOR handle;
    std::wstring id, label;
    bool primary;
};
using Screens = std::vector<Screen>;

HMONITOR choose(const Screens& screens, const std::wstring& preference, HMONITOR automatic);
HMONITOR next(const Screens& screens, HMONITOR current);
HMONITOR preferred(HMONITOR automatic);
HMONITOR next(HWND viewer);

class Menu {
public:
    void append(HMENU parent);
    bool select(HWND owner, int command) const;
private:
    std::vector<std::wstring> values_;
};
} // namespace Displays
