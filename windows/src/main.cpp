// Photovisio, Windows fork of Glance v0.6.34 (GPLv3).
#include "Browser.h"
#include <ole2.h>
#include <shellapi.h>
#include <commctrl.h>

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    if (FAILED(OleInitialize(nullptr)))
        return 1;
    INITCOMMONCONTROLSEX init{sizeof(init), ICC_TREEVIEW_CLASSES | ICC_BAR_CLASSES | ICC_LISTVIEW_CLASSES};
    InitCommonControlsEx(&init);
    int argc = 0;
    std::vector<std::wstring> paths;
    if (auto args = CommandLineToArgvW(GetCommandLineW(), &argc)) {
        for (int i = 1; i < argc; ++i) {
            wchar_t path[32768];
            DWORD n = GetFullPathNameW(args[i], DWORD(std::size(path)), path, nullptr);
            if (n && n < std::size(path))
                paths.emplace_back(path, n);
        }
        LocalFree(args);
    }
    int result = runPhotovisio(instance, paths);
    OleUninitialize();
    return result;
}
