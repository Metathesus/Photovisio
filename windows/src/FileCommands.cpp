#include "FileCommands.h"
#include "ShellActions.h"
#include "Language.h"
#include "Thumbnails.h"
#include <shlobj.h>
#include <shlwapi.h>
#include <algorithm>
#include <set>
#include <cstdio>

namespace Files {
using namespace std;
namespace {
bool valid(const wstring &s) {
    return !s.empty() && s.back() != L'.' && s.back() != L' ' && s.find_first_of(L"\\/:*?\"<>|") == wstring::npos &&
           none_of(s.begin(), s.end(), [](wchar_t c) { return c < 32; });
}
void failure(HWND h) {
    MessageBoxW(h,
                tr(L"Opération impossible. Vérifiez les noms, les droits et les conflits de fichiers.",
                   L"Cannot complete the operation. Check names, permissions and existing files."),
                L"Photovisio", MB_ICONWARNING);
}
struct Prompt {
    vector<wstring> paths;
    Plan result;
    wstring source;
};
INT_PTR CALLBACK dialog(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    auto state = reinterpret_cast<Prompt *>(GetWindowLongPtrW(h, DWLP_USER));
    if (m == WM_INITDIALOG) {
        state = reinterpret_cast<Prompt *>(lp);
        SetWindowLongPtrW(h, DWLP_USER, lp);
        bool batch = state->paths.size() > 1;
        SetWindowTextW(h, batch ? tr(L"Renommer en lot", L"Batch rename") : tr(L"Nouveau dossier", L"New folder"));
        SetDlgItemTextW(h, 202,
                        batch ? tr(L"Préfixe suivi d’un numéro • extensions conservées",
                                   L"Prefix followed by a number • extensions preserved")
                              : tr(L"Nom du dossier", L"Folder name"));
        SetDlgItemTextW(h, 204, tr(L"Aperçu", L"Preview"));
        SetDlgItemTextW(h, IDCANCEL, tr(L"Annuler", L"Cancel"));
        SetDlgItemTextW(h, IDOK, batch ? tr(L"Renommer", L"Rename") : tr(L"Créer", L"Create"));
        SendDlgItemMessageW(h, 203, EM_SETLIMITTEXT, 220, 0);
        SetDlgItemTextW(h, 203, batch ? L"Photo" : tr(L"Nouveau dossier", L"New folder"));
        if (!state->source.empty()) {
            SetWindowTextW(h,tr(L"Renommer le dossier",L"Rename folder"));
            SetDlgItemTextW(h, IDOK,tr(L"Renommer",L"Rename"));
            SetDlgItemTextW(h, 203,PathFindFileNameW(state->source.c_str()));
        }
        SendDlgItemMessageW(h, 203, EM_SETSEL, 0, -1);
        return TRUE;
    }
    if (!state || m != WM_COMMAND)
        return FALSE;
    if (LOWORD(wp) == 203 && HIWORD(wp) == EN_CHANGE) {
        wchar_t value[256]{};
        GetDlgItemTextW(h, 203, value, 256);
        state->result.clear();
        if (valid(value)) {
            if (state->paths.size() > 1)
                state->result = numbered(state->paths, value);
            else
                state->result.emplace_back(state->source, childPath(state->paths[0], value));
        }
        auto list = GetDlgItem(h, 205);
        SendMessageW(list, WM_SETREDRAW, FALSE, 0);
        SendMessageW(list, LB_RESETCONTENT, 0, 0);
        SendMessageW(list, LB_SETHORIZONTALEXTENT, 2000, 0);
        for (auto &[from, to] : state->result) {
            wstring line =
                from.empty() ? to
                             : wstring(PathFindFileNameW(from.c_str())) + L"   →   " + PathFindFileNameW(to.c_str());
            SendMessageW(list, LB_ADDSTRING, 0, LPARAM(line.c_str()));
        }
        SendMessageW(list, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(list, nullptr, TRUE);
        EnableWindow(GetDlgItem(h, IDOK), !state->result.empty());
        return TRUE;
    }
    if (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL) {
        EndDialog(h, LOWORD(wp));
        return TRUE;
    }
    return FALSE;
}
bool shellUndo(HWND window, const wstring &directory) {
    ComPtr<IShellItem> dir;
    ComPtr<IShellFolder> folder;
    ComPtr<IContextMenu> menu;
    if (FAILED(SHCreateItemFromParsingName(directory.c_str(), nullptr, IID_IShellItem,
                                           reinterpret_cast<void **>(dir.put()))) ||
        FAILED(
            dir->BindToHandler(nullptr, BHID_SFObject, IID_IShellFolder, reinterpret_cast<void **>(folder.put()))) ||
        FAILED(folder->CreateViewObject(window, IID_IContextMenu, reinterpret_cast<void **>(menu.put()))))
        return false;
    HMENU h = CreatePopupMenu();
    menu->QueryContextMenu(h, 0, 1, 0x7fff, CMF_NORMAL);
    bool ok = false;
    for (int i = 0; i < GetMenuItemCount(h); ++i) {
        UINT id = GetMenuItemID(h, i);
        wchar_t verb[128]{}, label[256]{};
        if (!id || id > 0x7fff || (GetMenuState(h, id, MF_BYCOMMAND) & (MF_DISABLED | MF_GRAYED)))
            continue;
        if (FAILED(menu->GetCommandString(id - 1, GCS_VERBW, nullptr, reinterpret_cast<char *>(verb), 128)) ||
            _wcsicmp(verb, L"undo"))
            continue;
        GetMenuStringW(h, id, label, 256, MF_BYCOMMAND);
        wstring msg = tr(L"Annulation Windows partagée avec l’Explorateur. Continuer ?\n\n",
                         L"Windows undo is shared with Explorer. Continue?\n\n");
        if (MessageBoxW(window, (msg + label).c_str(), L"Photovisio", MB_YESNO | MB_DEFBUTTON2) == IDYES) {
            CMINVOKECOMMANDINFO cmd{sizeof(cmd)};
            cmd.hwnd = window;
            cmd.lpVerb = MAKEINTRESOURCEA(id - 1);
            cmd.nShow = SW_SHOWNORMAL;
            ok = SUCCEEDED(menu->InvokeCommand(&cmd));
        } else
            ok = true;
        break;
    }
    DestroyMenu(h);
    return ok;
}
} // namespace
Plan numbered(const vector<wstring> &paths, const wstring &prefix) {
    Plan result;
    if (!valid(prefix))
        return result;
    for (auto &path : paths) {
        wchar_t number[32];
        swprintf_s(number, L"_%03zu", result.size() + 1);
        auto file = PathFindFileNameW(path.c_str());
        wstring name = prefix + number + PathFindExtensionW(file);
        result.emplace_back(path, path.substr(0, file - path.c_str()) + name);
    }
    return result;
}
Plan promptNames(HWND window, const vector<wstring> &paths) {
    if (paths.empty())
        return {};
    Prompt state{paths};
    if (DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(201), window, dialog, LPARAM(&state)) == IDOK)
        return state.result;
    return {};
}
bool applyNames(const Plan &plan) {
    // No replacement. Preflight every target and roll back completed steps on a late failure.
    set<wstring> targets;
    for (auto &[src, dst] : plan) {
        if (!valid(PathFindFileNameW(dst.c_str())) || !targets.insert(lowercase(dst)).second ||
            GetFileAttributesW(src.c_str()) == INVALID_FILE_ATTRIBUTES ||
            (!samePath(src, dst) && GetFileAttributesW(dst.c_str()) != INVALID_FILE_ATTRIBUTES))
            return false;
    }
    for (size_t i = 0; i < plan.size(); ++i) {
        auto &[from, to] = plan[i];
        if (from == to || MoveFileW(from.c_str(), to.c_str()))
            continue;
        while (i > 0) {
            auto &[a, b] = plan[--i];
            if (a != b)
                MoveFileW(b.c_str(), a.c_str());
        }
        return false;
    }
    return true;
}
namespace {
using Stamp = array<DWORD, 9>;
Stamp stamp(const wstring &path) {
    BY_HANDLE_FILE_INFORMATION b{};
    auto h = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                         nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return {};
    bool ok = GetFileInformationByHandle(h, &b);
    CloseHandle(h);
    if (!ok || (b.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
        return {};
    return {b.dwVolumeSerialNumber,
            b.nFileIndexHigh,
            b.nFileIndexLow,
            b.ftCreationTime.dwHighDateTime,
            b.ftCreationTime.dwLowDateTime,
            b.ftLastWriteTime.dwHighDateTime,
            b.ftLastWriteTime.dwLowDateTime,
            b.nFileSizeHigh,
            b.nFileSizeLow};
}
Plan destinations(IDataObject *source, const wstring &directory) {
    FORMATETC type{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    STGMEDIUM medium{};
    Plan plan;
    if (FAILED(source->GetData(&type, &medium)))
        return plan;
    HDROP files = HDROP(medium.hGlobal);
    UINT count = DragQueryFileW(files, UINT_MAX, nullptr, 0);
    for (UINT i = 0; i < count && count <= 512; ++i) {
        wchar_t original[32768];
        if (!DragQueryFileW(files, i, original, 32768)) {
            plan.clear();
            break;
        }
        auto dest = childPath(directory, PathFindFileNameW(original));
        if (GetFileAttributesW(dest.c_str()) != INVALID_FILE_ATTRIBUTES || GetLastError() != ERROR_FILE_NOT_FOUND) {
            plan.clear();
            break;
        }
        plan.emplace_back(original, dest);
    }
    ReleaseStgMedium(&medium);
    return plan;
}
} // namespace
HRESULT Undo::drop(IDropTarget *target, IDataObject *data, DWORD keys, POINTL pt, DWORD *effect,
                   const wstring &directory) {
    // Let Explorer resolve collisions, access rights and modifier keys. Only record unambiguous transfers.
    Plan plan = destinations(data, directory);
    vector<Stamp> before;
    for (auto &[src, dst] : plan)
        before.push_back(stamp(src));
    auto hr = target->Drop(data, keys, pt, effect);
    if (FAILED(hr))
        return hr;
    useShell();
    if (plan.empty())
        return hr;
    bool moved = GetFileAttributesW(plan[0].first.c_str()) == INVALID_FILE_ATTRIBUTES;
    for (size_t i = 0; i < plan.size(); ++i) {
        auto &[src, dst] = plan[i];
        auto now = stamp(dst);
        if (now == Stamp{} || before[i] == Stamp{})
            return hr;
        if (moved) {
            if (before[i] != now || GetFileAttributesW(src.c_str()) != INVALID_FILE_ATTRIBUTES)
                return hr;
        } else if ((GetFileAttributesW(dst.c_str()) & FILE_ATTRIBUTE_DIRECTORY) || before[i] != stamp(src) ||
                   !equal(now.begin() + 5, now.end(), before[i].begin() + 5))
            return hr;
    }
    remember(plan);
    copies = !moved;
    if (copies)
        originalStamps = std::move(before);
    return hr;
}
void Undo::rememberFolder(const wstring &path) {
    *this = {};
    created = path;
    stamps.push_back(stamp(path));
}
void Undo::remember(Plan plan) {
    *this = {};
    for (auto &[src, dst] : plan)
        if (src != dst) {
            changes.emplace_back(dst, src);
            stamps.push_back(stamp(dst));
        }
}
void Undo::useShell() {
    *this = {};
    shell = true;
}
bool Undo::run(HWND window, const wstring &directory) {
    if (shell) {
        if (!shellUndo(window, directory)) {
            MessageBoxW(window,
                        tr(L"Windows ne propose pas cette annulation ici. Vérifiez dans l’Explorateur Windows.",
                           L"Windows does not offer undo here. Check File Explorer."),
                        L"Photovisio", MB_ICONINFORMATION);
            return false;
        }
    } else if (!changes.empty()) {
        vector<wstring> files;
        for (size_t i = 0; i < changes.size(); ++i) {
            auto &[current, original] = changes[i];
            if (stamps[i] == Stamp{} || stamps[i] != stamp(current) ||
                (copies && (originalStamps[i] != stamp(original) ||
                            (GetFileAttributesW(current.c_str()) & FILE_ATTRIBUTE_DIRECTORY)))) {
                MessageBoxW(window,
                            tr(L"Le fichier a changé. Annulation interrompue.", L"File changed. Undo stopped."),
                            L"Photovisio", MB_ICONWARNING);
                return false;
            }
            files.push_back(current);
        }
        if (copies) {
            auto msg = wstring(tr(L"Annuler la copie de ces fichiers ?\n", L"Undo copying these files?\n"));
            for (auto &file : files)
                if (msg.size() < 650)
                    msg += L"\n" + file;
            if (MessageBoxW(window, msg.c_str(), L"Photovisio", MB_YESNO | MB_DEFBUTTON2) != IDYES)
                return false;
            perform(window, Recycle, directory, files);
        } else if (!applyNames(changes)) {
            failure(window);
            return false;
        }
    } else if (!created.empty()) {
        if (stamps.empty() || stamps.front() == Stamp{} || stamps.front() != stamp(created)) {
            MessageBoxW(window, tr(L"Le dossier a changé. Annulation interrompue.", L"Folder changed. Undo stopped."),
                        L"Photovisio", MB_ICONWARNING);
            return false;
        }
        if (MessageBoxW(
                window,
                (wstring(tr(L"Retirer ce dossier vide ?\n", L"Remove this empty folder?\n")) + created).c_str(),
                L"Photovisio", MB_YESNO | MB_DEFBUTTON2) != IDYES)
            return false;
        if (!RemoveDirectoryW(created.c_str())) {
            failure(window);
            return false;
        }
    } else {
        MessageBeep(MB_OK);
        return false;
    }
    *this = {};
    return true;
}
Plan folderRename(HWND window,const wstring &dir) {
    Prompt state{{Navigator::folderOf(dir)}, {}, dir};
    if (DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(201),window,dialog,LPARAM(&state))==IDOK)
        return state.result;
    return {};
}
wstring newFolder(HWND window, const wstring &dir) {
    auto plan = promptNames(window, {dir});
    if (plan.empty())
        return {};
    auto name = plan[0].second;
    if (!CreateDirectoryW(name.c_str(), nullptr)) {
        failure(window);
        return {};
    }
    return name;
}
} // namespace Files
