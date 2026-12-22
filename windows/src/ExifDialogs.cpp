#include "ExifTool.h"
#include "Ui.h"
#include "Language.h"
#include "Settings.h"
#include <commdlg.h>
#include <shlwapi.h>
#include <future>
#include <algorithm>

namespace ExifTool {
using namespace std;
namespace {
constexpr int info = 5100, settings = 5101, first = 5110;
wstring ini() { return dataFile(L"ExifTool.ini"); }

struct Editor : Ui::Dialog {
    wstring path;
    Config config;
    explicit Editor(const wstring &configPath) : path(configPath), config(load(path)) {}
    int index = -1;
    void read() {
        if (index < 0) return;
        auto args = text(422);
        replace(args.begin(), args.end(), L'\r', L' ');
        replace(args.begin(), args.end(), L'\n', L' ');
        config.commands[index] = {text(421), move(args)};
    }
    void select(int next) {
        auto list = GetDlgItem(h, 412);
        SendMessageW(list, LB_RESETCONTENT, 0, 0);
        for (auto &cmd : config.commands)
            SendMessageW(list, LB_ADDSTRING, 0, LPARAM(cmd.name.c_str()));
        index = config.commands.empty() ? -1 : clamp(next, 0, int(config.commands.size()) - 1);
        SendMessageW(list, LB_SETCURSEL, index, 0);
        for (int id : {414, 421, 422})
            EnableWindow(GetDlgItem(h, id), index >= 0);
        EnableWindow(GetDlgItem(h, 415), index > 0);
        EnableWindow(GetDlgItem(h, 416), index >= 0 && index + 1 < int(config.commands.size()));
        label(421, index < 0 ? L"" : config.commands[index].name.c_str());
        label(422, index < 0 ? L"" : config.commands[index].args.c_str());
    }
    void start(HWND hwnd) {
        init(hwnd);
        SetWindowTextW(h, tr(L"Commandes ExifTool", L"ExifTool commands"));
        label(409, tr(L"Emplacement d’exiftool.exe", L"Path to exiftool.exe"));
        label(410, config.exe.c_str());
        label(411, tr(L"Parcourir…", L"Browse…"));
        label(413, tr(L"Ajouter", L"Add"));
        label(414, tr(L"Retirer", L"Remove"));
        label(415, tr(L"Monter", L"Move up"));
        label(416, tr(L"Descendre", L"Move down"));
        label(417, tr(L"Nom dans le menu", L"Menu name"));
        label(418, tr(L"Arguments ExifTool", L"ExifTool arguments"));
        label(419, tr(L"Les fichiers sélectionnés sont ajoutés automatiquement. Saisissez seulement les arguments, "
                      L"sans exiftool.exe. Utilisez des guillemets pour les valeurs avec espaces.",
                      L"Selected files are appended automatically. Enter arguments only, without exiftool.exe. Quote "
                      L"values containing spaces."));
        label(IDOK, tr(L"Enregistrer", L"Save"));
        label(IDCANCEL, tr(L"Annuler", L"Cancel"));
        SendDlgItemMessageW(h, 421, EM_SETLIMITTEXT, 100, 0);
        SendDlgItemMessageW(h, 422, EM_SETLIMITTEXT, 8192, 0);
        select(0);
    }
    void command(int id, int event) {
        if (id == IDCANCEL) {
            EndDialog(h, 0);
            return;
        }
        if (id == 411) {
            wchar_t chosen[32768]{};
            OPENFILENAMEW dialog{sizeof(dialog)};
            dialog.hwndOwner = h;
            dialog.lpstrFilter = L"ExifTool (*.exe)\0*.exe\0";
            dialog.lpstrFile = chosen;
            dialog.nMaxFile = DWORD(size(chosen));
            dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
            if (GetOpenFileNameW(&dialog)) label(410, chosen);
            return;
        }
        if (id == 412 && event == LBN_SELCHANGE) {
            read();
            select(int(SendDlgItemMessageW(h, 412, LB_GETCURSEL, 0, 0)));
        } else if (id == 413) {
            read();
            config.commands.push_back({tr(L"Nouvelle commande", L"New command"), L""});
            select(int(config.commands.size()) - 1);
            SetFocus(GetDlgItem(h, 421));
            SendDlgItemMessageW(h, 421, EM_SETSEL, 0, -1);
        } else if (id == 414 && index >= 0) {
            config.commands.erase(config.commands.begin() + index);
            select(index);
        } else if ((id == 415 || id == 416) && index >= 0) {
            int target = index + (id == 415 ? -1 : 1);
            if (target < 0 || target >= int(config.commands.size())) return;
            read();
            swap(config.commands[index], config.commands[target]);
            select(target);
        } else if (id == IDOK) {
            read();
            config.exe = text(410);
            if (!save(path, config)) {
                MessageBoxW(
                    h,
                    tr(L"Vérifiez le chemin de l’exécutable, les noms et les arguments de chaque commande. Les noms ne "
                       L"peuvent pas contenir |. Les options interactives ne sont pas prises en charge.",
                       L"Check the executable path, names and arguments. Names cannot contain |. Interactive options "
                       L"are unsupported."),
                    L"ExifTool", MB_ICONWARNING);
                return;
            }
            EndDialog(h, IDOK);
        }
    }
};

INT_PTR CALLBACK editProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    auto state = reinterpret_cast<Editor *>(GetWindowLongPtrW(h, DWLP_USER));
    if (m == WM_INITDIALOG) {
        SetWindowLongPtrW(h, DWLP_USER, lp);
        reinterpret_cast<Editor *>(lp)->start(h);
        return TRUE;
    }
    if (!state) return FALSE;
    if (m == WM_COMMAND) {
        state->command(LOWORD(wp), HIWORD(wp));
        return TRUE;
    }
    return state->colors(m, wp, lp);
}

struct Job : Ui::Dialog {
    wstring exe, title, arguments;
    vector<wstring> files;
    future<Result> pending;
    bool running = true;
    void start(HWND hwnd) {
        init(hwnd);
        SetWindowTextW(h, (L"ExifTool — " + title).c_str());
        label(430, tr(L"Traitement en cours…", L"Processing…"));
        label(IDOK, tr(L"Fermer", L"Close"));
        EnableWindow(GetDlgItem(h, IDOK), FALSE);
        EnableMenuItem(GetSystemMenu(h, FALSE), SC_CLOSE, MF_BYCOMMAND | MF_GRAYED);
        pending = async(launch::async, [this] { return run(exe, arguments, files); });
        SetTimer(h, 1, 100, nullptr);
    }
    void tick() {
        if (!running || pending.wait_for(chrono::seconds(0)) != future_status::ready) return;
        KillTimer(h, 1);
        running = false;
        auto result = pending.get();
        wstring heading =
            result.code ? tr(L"À vérifier. Code de sortie ", L"Check results. Exit code ") + to_wstring(result.code)
                        : tr(L"Terminé", L"Completed");
        heading += L"   •   " + to_wstring(files.size()) + tr(L" fichier(s) sélectionné(s)", L" selected file(s)");
        label(430, heading.c_str());
        wstring output;
        for (auto ch : result.output) {
            if (ch == L'\r') continue;
            if (ch == L'\n') output += L'\r';
            output += ch ? ch : L' ';
        }
        label(431, output.c_str());
        EnableWindow(GetDlgItem(h, IDOK), TRUE);
        EnableMenuItem(GetSystemMenu(h, FALSE), SC_CLOSE, MF_BYCOMMAND | MF_ENABLED);
        SetFocus(GetDlgItem(h, IDOK));
    }
};

INT_PTR CALLBACK resultProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    auto job = reinterpret_cast<Job *>(GetWindowLongPtrW(h, DWLP_USER));
    if (m == WM_INITDIALOG) {
        SetWindowLongPtrW(h, DWLP_USER, lp);
        reinterpret_cast<Job *>(lp)->start(h);
        return TRUE;
    }
    if (!job) return FALSE;
    if (m == WM_TIMER) {
        job->tick();
        return TRUE;
    }
    if (m == WM_CLOSE || (m == WM_COMMAND && (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL))) {
        if (!job->running) EndDialog(h, IDOK);
        return TRUE;
    }
    return job->colors(m, wp, lp);
}
} // namespace

void configure(HWND owner, const wstring &path) {
    Editor state(path.empty() ? ini() : path);
    DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(410), owner, editProc, LPARAM(&state));
}
void Menu::append(HMENU parent, vector<wstring> selection, int basicCommand, Config current) {
    if (selection.empty()) return;
    const bool basic = basicCommand && selection.size() == 1;
    const bool external = current.available();
    if (!basic && !external) return;
    files = move(selection);
    config = move(current);
    HMENU child = CreatePopupMenu();
    if (basic)
        AppendMenuW(child, MF_STRING, basicCommand, tr(L"Métadonnées de base\tAlt+Entrée", L"Basic metadata\tAlt+Enter"));
    if (external) {
        AppendMenuW(child, MF_STRING, info, tr(L"Métadonnées complètes", L"Full metadata"));
        if (!config.commands.empty()) AppendMenuW(child, MF_SEPARATOR, 0, nullptr);
        int command = first;
        for (auto &cmd : config.commands) {
            wstring name;
            for (auto c : cmd.name) {
                if (c == L'&') name += c;
                name += c;
            }
            AppendMenuW(child, MF_STRING, command++, name.c_str());
        }
        AppendMenuW(child, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(child, MF_STRING, settings, tr(L"Gérer les commandes…", L"Manage commands…"));
    }
    AppendMenuW(parent, MF_POPUP, UINT_PTR(child), L"EXIF");
}
bool Menu::handle(HWND owner, int id) {
    if (files.empty()) return false;
    if (id == settings) {
        configure(owner);
        return true;
    }
    if (id != info && (id < first || size_t(id - first) >= config.commands.size())) return false;
    if (!config.available()) {
        MessageBoxW(owner, tr(L"Choisissez exiftool.exe dans les réglages.", L"Select exiftool.exe in settings."),
                    L"ExifTool", MB_ICONINFORMATION);
        configure(owner);
        return true;
    }
    Job job;
    job.exe = config.exe;
    job.files = files;
    if (id == info) {
        job.title = tr(L"Métadonnées complètes", L"Full metadata");
        job.arguments = L"-G1 -a -s";
    } else {
        const auto &cmd = config.commands[id - first];
        job.title = cmd.name;
        job.arguments = cmd.args;
        wstring prompt = cmd.name + L"\n\n" + cmd.args + L"\n\n" + to_wstring(files.size()) +
                         tr(L" fichier(s) sélectionné(s)", L" selected file(s)");
        for (size_t i = 0; i < min<size_t>(3, files.size()); ++i)
            prompt += L"\n" + wstring(PathFindFileNameW(files[i].c_str()));
        if (files.size() > 3) prompt += L"\n…";
        prompt += tr(L"\n\nCette commande peut modifier les fichiers. L’exécuter ?",
                     L"\n\nThis command may modify files. Run it?");
        if (MessageBoxW(owner, prompt.c_str(), L"ExifTool", MB_YESNO | MB_DEFBUTTON1 | MB_ICONQUESTION) != IDYES)
            return true;
        ranCommand = true;
    }
    DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(430), owner, resultProc, LPARAM(&job));
    return true;
}
} // namespace ExifTool
