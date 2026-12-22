// Optional desktop smoke test. Only operate on the dialogs created by this thread.
#include "Ui.h"
#include "ExifTool.h"
#include "FileTypes.h"
#include <commctrl.h>
#include <cstdio>

namespace {
int expected = 0;
bool passed = false;
BOOL CALLBACK visit(HWND window, LPARAM) {
    if (!IsWindowVisible(window)) return TRUE;
    HWND control = GetDlgItem(window, expected);
    if (!control) return TRUE;
    if (expected == 402) {
        passed = GetDlgItemInt(window, 402, nullptr, FALSE) == 3;
        SetDlgItemInt(window, 402, 17, FALSE);
    } else if (expected == 442) {
        SendMessageW(window, WM_COMMAND, 446, 0);
        SendMessageW(window, WM_COMMAND, 443, 0);
        passed = ListView_GetItemCount(control) > 0 && ListView_GetCheckState(control, 0);
    } else if (expected == 412) {
        passed = SendMessageW(control, LB_GETCOUNT, 0, 0) == 2;
        SendMessageW(window, WM_COMMAND, 413, 0);
        SetDlgItemTextW(window, 421, L"Vérifier la date");
        SetDlgItemTextW(window, 422, L"-DateTimeOriginal");
    }
    PostMessageW(window, WM_COMMAND, expected == 442 ? IDCANCEL : IDOK, 0);
    return FALSE;
}
void CALLBACK tick(HWND, UINT, UINT_PTR timer, DWORD) {
    if (!EnumThreadWindows(GetCurrentThreadId(), visit, 0)) KillTimer(nullptr, timer);
}
void ready(int id) {
    passed = false;
    expected = id;
    SetTimer(nullptr, 0, 150, tick);
}
LRESULT CALLBACK menuProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (Ui::menuMessage(msg, lp)) {
        if (msg == WM_DRAWITEM) passed = true;
        return TRUE;
    }
    if (msg == WM_TIMER) {
        EndMenu();
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
} // namespace
bool checkDialogs(const std::wstring &directory) {
    INITCOMMONCONTROLSEX init{sizeof(init), ICC_LISTVIEW_CLASSES};
    InitCommonControlsEx(&init);
    ready(402);
    bool ok = Ui::interval(nullptr, 3) == 17 && passed;
    std::printf("%s custom slideshow dialog\n", ok ? "OK" : "FAIL");
    ready(442);
    FileTypes::choose(nullptr);
    ok &= passed;
    std::printf("%s extension selection dialog (cancel)\n", passed ? "OK" : "FAIL");
    ready(412);
    auto path = directory + L"\\dialog-test.ini";
    ExifTool::configure(nullptr, path);
    auto commands = ExifTool::load(path).commands;
    passed &= commands.size() == 3 && commands.back().name == L"Vérifier la date";
    ok &= passed;
    std::printf("%s ExifTool editor, add and reload\n", passed ? "OK" : "FAIL");
    WNDCLASSW cls{};
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpfnWndProc = menuProc;
    cls.lpszClassName = L"PhotovisioTestMenu";
    RegisterClassW(&cls);
    HWND owner = CreateWindowW(cls.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, cls.hInstance, nullptr);
    if (!owner) return false;
    HMENU menu = CreatePopupMenu(), child = CreatePopupMenu();
    AppendMenuW(menu, MF_CHECKED, 1, L"Test\tCtrl+M");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(child, MF_STRING, 2, L"Infos du fichier");
    AppendMenuW(menu, MF_POPUP, UINT_PTR(child), L"ExifTool");
    passed = !Ui::dark();
    SetTimer(owner, 1, 200, nullptr);
    Ui::popup(owner, menu, 60, 60);
    DestroyMenu(menu);
    DestroyWindow(owner);
    std::printf("%s popup menu, dark=%d\n", passed ? "OK" : "FAIL", int(Ui::dark()));
    return ok && passed;
}
