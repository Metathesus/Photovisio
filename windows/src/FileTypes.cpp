#include "FileTypes.h"
#include "MediaTools.h"
#include "Video.h"
#include "Language.h"
#include "Ui.h"
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <algorithm>
#include <cwctype>

namespace FileTypes {
using namespace std;
namespace {
const wstring classes = L"Software\\Classes\\";
const wstring caps = L"Software\\Photovisio\\Capabilities";
const wstring mappings = caps + L"\\FileAssociations";
constexpr auto apps = L"Software\\RegisteredApplications";

LSTATUS put(HKEY root, const wstring &path, const wchar_t *name, const wstring &value) {
    HKEY key{};
    auto status = RegCreateKeyExW(root, path.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (status) return status;
    status = RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE *>(value.c_str()),
                            DWORD((value.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    return status;
}
LSTATUS removeValue(HKEY root, const wstring &path, const wchar_t *name) {
    auto status = RegDeleteKeyValueW(root, path.c_str(), name);
    return status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND ? ERROR_SUCCESS : status;
}
bool valid(const wstring &ext) {
    return !ext.empty() && ext.size() <= 64 && all_of(ext.begin(), ext.end(), [](wchar_t ch) {
        return iswalnum(ch) || ch == L'-' || ch == L'_' || ch == L'+';
    });
}
struct Dialog : Ui::Dialog {
    vector<Type> types;
    HWND list{};
    void start(HWND hwnd) {
        init(hwnd);
        SetWindowTextW(h, tr(L"Applications par défaut", L"Default apps"));
        label(441, tr(L"Cochez les extensions à proposer pour Photovisio. Dans les paramètres Windows, confirmez "
                      L"ensuite les associations par défaut.",
                      L"Select extensions to register for Photovisio. Confirm your default apps in Windows Settings."));
        label(443, tr(L"Photos", L"Photos"));
        label(444, tr(L"Vidéos", L"Videos"));
        label(445, tr(L"Tout", L"All"));
        label(446, tr(L"Aucun", L"None"));
        label(IDOK, tr(L"Enregistrer et ouvrir Windows", L"Save and open Windows Settings"));
        label(IDCANCEL, tr(L"Annuler", L"Cancel"));
        list = GetDlgItem(h, 442);
        ListView_SetExtendedListViewStyle(list, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
        if (night) {
            ListView_SetBkColor(list, RGB(43, 46, 53));
            ListView_SetTextBkColor(list, RGB(43, 46, 53));
            ListView_SetTextColor(list, RGB(238, 240, 244));
        }
        RECT r{};
        GetClientRect(list, &r);
        for (int i = 0; i < 2; ++i) {
            LVCOLUMNW column{};
            column.mask = LVCF_TEXT | LVCF_WIDTH;
            column.cx = (r.right - GetSystemMetricsForDpi(SM_CXVSCROLL, GetDpiForWindow(h)) - 4) / 2;
            column.pszText = const_cast<wchar_t *>(i ? L"Type" : L"Extension");
            ListView_InsertColumn(list, i, &column);
        }
        auto add = [&](const wstring &ext, bool video) {
            if (!valid(ext)) return;
            int index = int(types.size());
            types.push_back({ext, video, listed(HKEY_CURRENT_USER, ext)});
            wstring text = L"." + ext;
            LVITEMW item{};
            item.mask = LVIF_TEXT;
            item.iItem = index;
            item.pszText = text.data();
            ListView_InsertItem(list, &item);
            ListView_SetItemText(list, index, 1, const_cast<wchar_t *>(video ? tr(L"Vidéo", L"Video") : L"Photo"));
            ListView_SetCheckState(list, index, types.back().selected);
        };
        auto images = MediaTools::imageExtensions();
        for (auto &ext : images)
            add(ext, false);
        if (Video::available()) {
            auto videos = Video::extensions();
            sort(videos.begin(), videos.end());
            for (auto &ext : videos)
                if (!binary_search(images.begin(), images.end(), ext)) add(ext, true);
        }
    }
    void command(int id) {
        if (id == IDCANCEL) {
            EndDialog(h, 0);
            return;
        }
        if (id >= 443 && id <= 446) {
            for (int i = 0; i < int(types.size()); ++i)
                if (id >= 445 || types[i].video == (id == 444)) ListView_SetCheckState(list, i, id != 446);
        } else if (id == IDOK) {
            for (int i = 0; i < int(types.size()); ++i)
                types[i].selected = ListView_GetCheckState(list, i) != 0;
            wstring failed;
            auto status = apply(HKEY_CURRENT_USER, types, failed);
            if (status) {
                wchar_t error[512]{};
                FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, status, 0, error,
                               512, nullptr);
                auto text = failed + L"\n" + to_wstring(status) + L" — " + error;
                MessageBoxW(h, text.c_str(), tr(L"Enregistrement incomplet", L"Incomplete registration"),
                            MB_ICONWARNING);
                return;
            }
            SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
            if (any_of(types.begin(), types.end(), [](auto &t) { return t.selected; })) {
                if (INT_PTR(ShellExecuteW(h, L"open", L"ms-settings:defaultapps?registeredAppUser=Photovisio", nullptr,
                                          nullptr, SW_SHOWNORMAL)) <= 32)
                    ShellExecuteW(h, L"open", L"ms-settings:defaultapps", nullptr, nullptr, SW_SHOWNORMAL);
            }
            EndDialog(h, IDOK);
        }
    }
};
INT_PTR CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    auto d = reinterpret_cast<Dialog *>(GetWindowLongPtrW(h, DWLP_USER));
    if (m == WM_INITDIALOG) {
        SetWindowLongPtrW(h, DWLP_USER, lp);
        reinterpret_cast<Dialog *>(lp)->start(h);
        return TRUE;
    }
    if (!d) return FALSE;
    if (m == WM_COMMAND) {
        d->command(LOWORD(wp));
        return TRUE;
    }
    return d->colors(m, wp, lp);
}
} // namespace

bool listed(HKEY root, const wstring &extension) {
    wchar_t result[128]{};
    DWORD size = sizeof(result);
    return !RegGetValueW(root, mappings.c_str(), (L"." + extension).c_str(), RRF_RT_REG_SZ, nullptr, result, &size) &&
           result == L"Photovisio." + extension;
}

LSTATUS apply(HKEY root, const vector<Type> &types, wstring &failed) {
    wchar_t path[32768]{};
    if (!GetModuleFileNameW(nullptr, path, DWORD(size(path)))) return GetLastError();
    const wstring exe = L"\"" + wstring(path) + L"\"";
    failed = L"Photovisio";
    LSTATUS status = ERROR_SUCCESS;
    auto write = [&](const wstring &key, const wchar_t *name, const wstring &value) {
        if (status == ERROR_SUCCESS) status = put(root, key, name, value);
    };
    write(caps, L"ApplicationName", L"Photovisio");
    write(caps, L"ApplicationDescription", L"Fast photo and video viewer");
    write(caps, L"ApplicationIcon", exe + L",0");
    if (status) return status;
    // Register the selected ProgIDs first. Never remove UserChoice or another application's entries.
    for (auto &t : types) {
        auto ext = L"." + t.extension;
        failed = ext;
        if (!valid(t.extension)) return ERROR_INVALID_NAME;
        if (!t.selected) continue;
        auto id = L"Photovisio" + ext;
        auto key = classes + id;
        wstring upper = t.extension;
        CharUpperBuffW(upper.data(), DWORD(upper.size()));
        auto icon = exe + (t.video ? L",-4" : L",-2");
        write(key, nullptr, upper + (t.video ? L" video" : L" picture"));
        write(key + L"\\DefaultIcon", nullptr, icon);
        write(key, L"TypeOverlay", icon);
        write(key + L"\\shell\\open\\command", nullptr, exe + L" \"%1\"");
        write(key + L"\\Application", L"ApplicationName", L"Photovisio");
        write(key + L"\\Application", L"ApplicationIcon", icon);
        write(key + L"\\Application", L"ApplicationDescription", L"Fast photo and video viewer");
        write(mappings, ext.c_str(), id);
        if (status) return status;
        // The per-extension Open With hint is optional on systems protecting these keys.
        put(root, classes + ext + L"\\OpenWithProgids", id.c_str(), L"");
    }
    failed = L"Photovisio";
    write(apps, L"Photovisio", caps);
    if (status) return status;
    for (auto &t : types) {
        if (t.selected || !listed(root, t.extension)) continue;
        failed = L"." + t.extension;
        status = removeValue(root, mappings, failed.c_str());
        if (status) return status;
        removeValue(root, classes + failed + L"\\OpenWithProgids", (L"Photovisio" + failed).c_str());
        // Retain the ProgID so existing default associations still work.
    }
    failed.clear();
    return ERROR_SUCCESS;
}
void choose(HWND owner) {
    Dialog dlg;
    DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(440), owner, proc, LPARAM(&dlg));
}
} // namespace FileTypes
