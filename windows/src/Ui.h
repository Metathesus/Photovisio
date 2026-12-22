#pragma once
#include <windows.h>
#include <string>

namespace Ui {
bool dark();
int popup(HWND owner, HMENU menu, int x, int y, UINT extra = 0);
bool menuMessage(UINT msg, LPARAM lp);

struct Dialog {
    HWND h{};
    bool night = false;
    void init(HWND hwnd);
    INT_PTR colors(UINT msg, WPARAM wp, LPARAM lp) const;
    void label(int id, const wchar_t *text) const { SetDlgItemTextW(h, id, text); }
    std::wstring text(int id) const;
};
int interval(HWND owner, int current);
} // namespace Ui
