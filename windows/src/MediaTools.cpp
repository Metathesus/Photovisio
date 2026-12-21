#include "MediaTools.h"
#include "Decoder.h"
#include "Language.h"
#include "Settings.h"
#include "Video.h"
#include <commdlg.h>
#include <dwmapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <uxtheme.h>
#include <algorithm>
#include <iterator>

namespace MediaTools {
using namespace std;
namespace {
constexpr int formats = 3100, manage = 3101, windowsPicker = 3102, firstEditor = 3110;
constexpr wchar_t section[] = L"ExternalEditors";
constexpr int formatsDialog = 301, editorsDialog = 302;
enum Control { List = 321, Add, Remove, Up, Down, Name = 328, ScopeBox, Path = 331, Browse };

wstring iniPath() { return dataFile(L"Photovisio.ini"); }

bool executable(const wstring& path) {
    return path.size() > 4 && !PathIsRelativeW(path.c_str()) &&
           path.find_first_of(L"\"|\r\n\t") == wstring::npos &&
           _wcsicmp(path.c_str() + path.size() - 4, L".exe") == 0;
}

bool valid(const Editor& e) {
    return !e.name.empty() && e.name.size() <= 80 && e.name.find_first_of(L"|\t\r\n") == wstring::npos &&
           e.name.find_first_not_of(L' ') != wstring::npos && executable(e.path);
}

vector<Editor> defaults() {
    // Older Paint is in System32. Recent Windows versions use an app execution alias.
    wchar_t path[32768];
    for (auto spec : {L"%SystemRoot%\\System32\\mspaint.exe", L"%LOCALAPPDATA%\\Microsoft\\WindowsApps\\mspaint.exe"}) {
        DWORD n = ExpandEnvironmentStringsW(spec, path, DWORD(size(path)));
        if (n && n <= size(path) && GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES)
            return {{L"Paint", path, Scope::Photos}};
    }
    return {};
}

const wchar_t* scopeText(Scope scope) {
    if (scope == Scope::Photos) return tr(L"Photos", L"Photos");
    if (scope == Scope::Videos) return tr(L"Vidéos", L"Videos");
    return tr(L"Photos et vidéos", L"Photos and videos");
}

wstring extensionText(vector<wstring> types) {
    sort(types.begin(), types.end());
    wstring result;
    for (const auto& ext : types) {
        if (!result.empty()) result += L"   ";
        result += L"." + ext;
    }
    return result;
}

void fillFormats(HWND dlg) {
    SetWindowTextW(dlg, tr(L"Formats pris en charge", L"Supported formats"));
    const auto images = imageExtensions();
    const auto videos = Video::available() ? Video::extensions() : vector<wstring>{};
    auto fill = [&](int id, const wchar_t* title, const vector<wstring>& types, const wchar_t* empty) {
        wstring heading = wstring(title) + L" (" + to_wstring(types.size()) + L")";
        SetDlgItemTextW(dlg, id, heading.c_str());
        SetDlgItemTextW(dlg, id + 1, types.empty() ? empty : extensionText(types).c_str());
    };
    fill(310, tr(L"Images · décodeurs Windows", L"Images · Windows decoders"), images,
         tr(L"Aucun décodeur détecté.", L"No decoder detected."));
    fill(312, tr(L"Vidéos · libmpv", L"Videos · libmpv"), videos,
         tr(L"libmpv-2.dll est absente du dossier de Photovisio.", L"libmpv-2.dll is missing from the Photovisio folder."));
    SetDlgItemTextW(dlg, 314, tr(L"Extensions reconnues sur ce PC. La lecture dépend du codec utilisé dans chaque fichier.",
                                 L"Extensions recognized on this PC. Playback depends on each file’s codec."));
    SetDlgItemTextW(dlg, IDOK, tr(L"Fermer", L"Close"));
}

wstring pickProgram(HWND owner) {
    wchar_t path[32768]{};
    OPENFILENAMEW dialog{sizeof(dialog)};
    dialog.hwndOwner = owner;
    dialog.lpstrTitle = tr(L"Choisir un éditeur", L"Choose an editor");
    dialog.lpstrFilter = tr(L"Applications (*.exe)\0*.exe\0", L"Applications (*.exe)\0*.exe\0");
    dialog.lpstrFile = path;
    dialog.nMaxFile = DWORD(size(path));
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    return GetOpenFileNameW(&dialog) ? path : L"";
}

struct Dialog {
    HWND dlg{};
    vector<Editor> editors;
    int index = -1;
    bool updating = false;
    bool dark = false;
    HBRUSH panel = nullptr, field = nullptr;
    ~Dialog() {
        if (panel) DeleteObject(panel);
        if (field) DeleteObject(field);
    }

    void theme() {
        DWORD light = 1, length = sizeof(light);
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &length);
        dark = !light;
        if (!dark) return;
        BOOL enabled = TRUE;
        DwmSetWindowAttribute(dlg, 20, &enabled, sizeof(enabled));
        panel = CreateSolidBrush(RGB(32, 34, 39));
        field = CreateSolidBrush(RGB(43, 46, 53));
        EnumChildWindows(dlg, [](HWND child, LPARAM) -> BOOL {
            SetWindowTheme(child, L"DarkMode_Explorer", nullptr);
            return TRUE;
        }, 0);
    }

    void label(int id, const wchar_t* value) { SetDlgItemTextW(dlg, id, value); }

    void initEditors() {
        SetWindowTextW(dlg, tr(L"Gérer les éditeurs", L"Manage editors"));
        label(320, tr(L"Applications du menu « Ouvrir avec »", L"Applications in the Open with menu"));
        label(Add, tr(L"Ajouter…", L"Add…"));
        label(Remove, tr(L"Retirer", L"Remove"));
        label(Up, tr(L"Monter", L"Move up"));
        label(Down, tr(L"Descendre", L"Move down"));
        label(326, tr(L"Nom dans le menu", L"Menu name"));
        label(327, tr(L"Afficher pour", L"Show for"));
        label(330, tr(L"Application (.exe)", L"Application (.exe)"));
        label(Browse, tr(L"Parcourir…", L"Browse…"));
        label(333, tr(L"L’éditeur ouvre le fichier original. Enregistrer dans l’éditeur peut modifier ce fichier.",
                      L"The editor opens the original file. Saving in the editor may change it."));
        label(IDOK, tr(L"Enregistrer", L"Save"));
        label(IDCANCEL, tr(L"Annuler", L"Cancel"));
        SendDlgItemMessageW(dlg, Name, EM_SETLIMITTEXT, 80, 0);
        for (auto scope : {Scope::Photos, Scope::Videos, Scope::Both})
            SendDlgItemMessageW(dlg, ScopeBox, CB_ADDSTRING, 0, LPARAM(scopeText(scope)));
        editors = loadEditors(iniPath());
        refresh(0);
    }

    void refresh(int selected) {
        updating = true;
        index = min(selected, int(editors.size()) - 1);
        SendDlgItemMessageW(dlg, List, LB_RESETCONTENT, 0, 0);
        for (const auto& e : editors) {
            wstring text = e.name + L"    ·    " + scopeText(e.scope);
            SendDlgItemMessageW(dlg, List, LB_ADDSTRING, 0, LPARAM(text.c_str()));
        }
        SendDlgItemMessageW(dlg, List, LB_SETCURSEL, index, 0);
        for (auto id : {Remove, Name, ScopeBox, Path, Browse}) EnableWindow(GetDlgItem(dlg, id), index >= 0);
        EnableWindow(GetDlgItem(dlg, Up), index > 0);
        EnableWindow(GetDlgItem(dlg, Down), index >= 0 && index + 1 < int(editors.size()));
        label(Name, index >= 0 ? editors[index].name.c_str() : L"");
        label(Path, index >= 0 ? editors[index].path.c_str() : L"");
        SendDlgItemMessageW(dlg, ScopeBox, CB_SETCURSEL, index >= 0 ? int(editors[index].scope) : -1, 0);
        updating = false;
    }

    void warning(const wchar_t* message) {
        MessageBoxW(dlg, message, L"Photovisio", MB_ICONWARNING | MB_OK);
    }

    void command(int id, int event) {
        if (updating) return;
        if (id == IDCANCEL) {
            EndDialog(dlg, IDCANCEL);
        } else if (id == IDOK) {
            for (int i = 0; i < int(editors.size()); ++i) {
                if (!valid(editors[i])) {
                    refresh(i);
                    warning(tr(L"Saisissez un nom sans le caractère |.", L"Enter a name without the | character."));
                    SetFocus(GetDlgItem(dlg, Name));
                    return;
                }
            }
            if (saveEditors(iniPath(), editors)) EndDialog(dlg, IDOK);
            else warning(tr(L"Impossible d’enregistrer la liste des éditeurs.", L"Could not save the editor list."));
        } else if (id == Add || (id == Browse && index >= 0)) {
            auto path = pickProgram(dlg);
            if (path.empty()) return;
            if (!executable(path)) {
                warning(tr(L"Choisissez un fichier .exe.", L"Choose an .exe file."));
                return;
            }
            for (int i = 0; i < int(editors.size()); ++i) {
                if (_wcsicmp(editors[i].path.c_str(), path.c_str()) == 0) {
                    refresh(i);
                    return;
                }
            }
            if (id == Add) {
                auto name = path.substr(path.find_last_of(L"\\/") + 1);
                name.resize(min<size_t>(name.size() - 4, 80));
                editors.push_back({name, path});
                refresh(int(editors.size()) - 1);
                SetFocus(GetDlgItem(dlg, Name));
                SendDlgItemMessageW(dlg, Name, EM_SETSEL, 0, -1);
            } else {
                editors[index].path = path;
                refresh(index);
            }
        } else if (id == List && event == LBN_SELCHANGE) {
            refresh(int(SendDlgItemMessageW(dlg, List, LB_GETCURSEL, 0, 0)));
        } else if (index >= 0) {
            if (id == Remove) {
                editors.erase(editors.begin() + index);
                refresh(index);
            } else if (id == Up || id == Down) {
                int target = index + (id == Up ? -1 : 1);
                if (target < 0 || target >= int(editors.size())) return;
                swap(editors[index], editors[target]);
                refresh(target);
            } else if (id == Name && event == EN_CHANGE) {
                wchar_t name[81]{};
                GetDlgItemTextW(dlg, Name, name, int(size(name)));
                editors[index].name = name;
            } else if (id == Name && event == EN_KILLFOCUS) {
                refresh(index);
            } else if (id == ScopeBox && event == CBN_SELCHANGE) {
                int scope = int(SendDlgItemMessageW(dlg, ScopeBox, CB_GETCURSEL, 0, 0));
                if (scope >= 0 && scope <= 2) editors[index].scope = Scope(scope);
                refresh(index);
            }
        }
    }
};

INT_PTR CALLBACK dialogProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    auto state = reinterpret_cast<Dialog*>(GetWindowLongPtrW(dlg, DWLP_USER));
    if (msg == WM_INITDIALOG) {
        state = reinterpret_cast<Dialog*>(lp);
        SetWindowLongPtrW(dlg, DWLP_USER, lp);
        state->dlg = dlg;
        state->theme();
        if (GetDlgItem(dlg, List)) state->initEditors();
        else {
            fillFormats(dlg);
            SetFocus(GetDlgItem(dlg, IDOK));
            return FALSE;
        }
        return TRUE;
    }
    if (!state) return FALSE;
    if (msg == WM_COMMAND) {
        int id = LOWORD(wp);
        if (GetDlgItem(dlg, List)) state->command(id, HIWORD(wp));
        else if (id == IDOK || id == IDCANCEL) EndDialog(dlg, id);
        return TRUE;
    }
    if (state->dark && (msg == WM_CTLCOLORDLG || msg == WM_CTLCOLORSTATIC ||
                        msg == WM_CTLCOLOREDIT || msg == WM_CTLCOLORLISTBOX)) {
        int id = msg == WM_CTLCOLORDLG ? 0 : GetDlgCtrlID(HWND(lp));
        bool input = msg == WM_CTLCOLOREDIT || msg == WM_CTLCOLORLISTBOX ||
                     id == Path || id == 311 || id == 313;
        SetTextColor(HDC(wp), RGB(238, 240, 244));
        SetBkColor(HDC(wp), input ? RGB(43, 46, 53) : RGB(32, 34, 39));
        return INT_PTR(input ? state->field : state->panel);
    }
    return FALSE;
}

void showDialog(HWND owner, int resource) {
    Dialog state;
    DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(resource), owner, dialogProc, LPARAM(&state));
}
} // namespace

vector<wstring> imageExtensions() {
    auto types = Decoder::supportedExtensions();
    erase(types, L"pdf");
    sort(types.begin(), types.end());
    types.erase(unique(types.begin(), types.end()), types.end());
    return types;
}

vector<Editor> loadEditors(const wstring& ini) {
    wstring data(32768, L'\0');
    DWORD count = GetPrivateProfileSectionW(section, data.data(), DWORD(data.size()), ini.c_str());
    if (!count) return defaults();
    vector<Editor> result;
    for (size_t pos = 0; pos < count;) {
        wstring row(data.c_str() + pos);
        pos += row.size() + 1;
        size_t marker = row.find(L'=');
        if (marker == wstring::npos || marker + 3 >= row.size() || row[marker + 2] != L'|') continue;
        size_t split = row.find(L'|', marker + 3);
        wchar_t type = row[marker + 1];
        if (split == wstring::npos || type < L'0' || type > L'2') continue;
        Editor e{row.substr(marker + 3, split - marker - 3), row.substr(split + 1), Scope(type - L'0')};
        if (valid(e)) result.push_back(move(e));
    }
    return result;
}

bool saveEditors(const wstring& ini, const vector<Editor>& editors) {
    // The marker distinguishes an intentionally empty list from the initial Paint suggestion.
    wstring data = L"Version=1";
    data += L'\0';
    for (size_t i = 0; i < editors.size(); ++i) {
        const auto& e = editors[i];
        if (!valid(e)) return false;
        data += to_wstring(i) + L"=" + to_wstring(int(e.scope)) + L"|" + e.name + L"|" + e.path;
        data += L'\0';
    }
    return !ini.empty() && data.size() < 32766 && WritePrivateProfileSectionW(section, data.c_str(), ini.c_str());
}

bool launch(const Editor& editor, const wstring& path) {
    // An explicit executable and one quoted file argument. No command interpreter or file association.
    if (!valid(editor) || path.empty() || path.find_first_of(L"\"\r\n") != wstring::npos) return false;
    wstring command = L"\"" + editor.path + L"\" \"" + path + L"\"";
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(editor.path.c_str(), command.data(), nullptr, nullptr, FALSE, 0,
                        nullptr, nullptr, &startup, &process)) return false;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

void Menu::addSettings(HMENU parent) const {
    AppendMenuW(parent, MF_STRING, formats, tr(L"Formats pris en charge…", L"Supported formats…"));
    AppendMenuW(parent, MF_STRING, manage, tr(L"Gérer les éditeurs…", L"Manage editors…"));
}

void Menu::addOpenWith(HMENU parent, const wstring& file, bool video) {
    file_ = file;
    choices_.clear();
    HMENU child = CreatePopupMenu();
    for (const auto& editor : loadEditors(iniPath())) {
        if (!editor.accepts(video)) continue;
        wstring label;
        for (auto c : editor.name) {
            if (c == L'&') label += L'&';
            label += c;
        }
        AppendMenuW(child, MF_STRING, firstEditor + choices_.size(), label.c_str());
        choices_.push_back(editor);
    }
    if (!choices_.empty()) AppendMenuW(child, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(child, MF_STRING, windowsPicker, tr(L"Choisir une autre application…", L"Choose another app…"));
    AppendMenuW(child, MF_STRING, manage, tr(L"Gérer les éditeurs…", L"Manage editors…"));
    AppendMenuW(parent, MF_POPUP, UINT_PTR(child), tr(L"Ouvrir avec", L"Open with"));
}

bool Menu::handle(HWND owner, int command) const {
    if (command == formats || command == manage) {
        showDialog(owner, command == formats ? formatsDialog : editorsDialog);
    } else if (command == windowsPicker && !file_.empty()) {
        OPENASINFO info{file_.c_str(), nullptr, OAIF_EXEC};
        HRESULT result = SHOpenWithDialog(owner, &info);
        if (FAILED(result) && result != HRESULT_FROM_WIN32(ERROR_CANCELLED) && result != E_ABORT)
            MessageBoxW(owner, tr(L"Impossible d’ouvrir le sélecteur Windows.", L"Could not open the Windows app picker."),
                        L"Photovisio", MB_ICONWARNING);
    } else if (command >= firstEditor && size_t(command - firstEditor) < choices_.size()) {
        const auto& e = choices_[command - firstEditor];
        if (!launch(e, file_)) {
            wstring text = tr(L"Impossible de lancer cet éditeur. Vérifiez son chemin dans « Gérer les éditeurs ».",
                              L"Could not start this editor. Check its path in Manage editors.");
            text += L"\n\n" + e.path;
            MessageBoxW(owner, text.c_str(), L"Photovisio", MB_ICONWARNING);
        }
    } else return false;
    return true;
}
} // namespace MediaTools
