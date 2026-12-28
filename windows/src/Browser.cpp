// The Photovisio browser owns a single persistent viewer, created on demand.
#include "Browser.h"
#include "Version.h"
#include "ParameterStore.h"
#include "Network.h"
#include "Catalog.h"
#include "FileCommands.h"
#include <numeric>
#include <random>
#include <array>
#include "Viewer.h"
#include "Language.h"
#include "About.h"
#include "MediaTools.h"
#include "Displays.h"
#include "Ui.h"
#include "ExifTool.h"
#include "ShellActions.h"
#include "Thumbnails.h"
#include "AdjustmentsDialog.h"
#include "FileTypes.h"
#include <commctrl.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <shlwapi.h>
#include <algorithm>
#include <deque>
#include <set>
#include <map>
#include <atomic>
#include <thread>
#include <mutex>
#include <utility>
#include <unordered_map>
#include <string_view>

namespace {
using namespace std;
constexpr UINT ready = WM_APP + 50;
constexpr UINT refresh = WM_APP + 51;
enum Command {
    Back = 1,
    Forward,
    Parent,
    Favorite,
    Sort,
    Options,
    Smaller,
    Larger,
    Choose,
    HomeFolder,
    Names,
    French,
    English,
    Descending,
    Refresh,
    Associations,
    Open,
    Unpin,
    SetHome,
    Grid,
    DetailsView,
    FilterMenu,
    ShowMedia,
    ShowPhotos,
    ShowVideos,
    ShowAll,
    Duplicates,
    ClearSearch,
    NewFolder,
    SortName = 30,
    SortModified,
    SortCreated,
    SortSize,
    SortResolution,
    Undo,
    Metadata,
    BatchRename,
    ShowSearch,
    Sidebar,
    LastFolder,
    AddHost,
    More,
    About,
    Interval,
    ExifOptions,
    NextSlideFolder, CopyPath, RevealDir, Props
};

wstring clean(wstring path) {
    replace(path.begin(), path.end(), L'/', L'\\');
    while (path.size() > 3 && path.back() == L'\\')
        path.pop_back();
    if (path.size() == 2 && path[1] == L':')
        path += L'\\';
    return path;
}
wstring parent(const wstring &path) {
    if (Network::container(path))
        return Network::root;
    if (Network::share(path))
        return Network::server(path);
    if (PathIsRootW(path.c_str()))
        return path;
    return clean(Navigator::folderOf(path));
}
wstring leaf(const wstring &path) {
    return path.substr(path.find_last_of(L"\\/") + 1);
}
wstring content(HWND edit) {
    wstring s(GetWindowTextLengthW(edit) + 1, 0);
    s.resize(GetWindowTextW(edit, s.data(), int(s.size())));
    return s;
}
wstring pictures() {
    PWSTR p = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Pictures, KF_FLAG_DONT_VERIFY, nullptr, &p)))
        return L"C:\\";
    wstring result(p);
    CoTaskMemFree(p);
    return result;
}
struct Preferences {
    wstring ini = dataFile(L"Photovisio.ini");
    wstring get(const wstring &key, const wstring &fallback = L"") const {
        wchar_t value[32768];
        GetPrivateProfileStringW(L"Explorer", key.c_str(), fallback.c_str(), value, 32768, ini.c_str());
        return value;
    }
    int number(const wchar_t *key, int fallback) const {
        return GetPrivateProfileIntW(L"Explorer", key, fallback, ini.c_str());
    }
    void put(const wstring &key, const wstring &value) {
        WritePrivateProfileStringW(L"Explorer", key.c_str(), value.c_str(), ini.c_str());
    }
};

// Only the UI thread touches controls. A blocked network read cannot delay window teardown.
struct Inbox {
    HWND window{};
    mutex guard;
    atomic<unsigned> generation{0}, watcher{0}, jobs{0}, discovery{0};
    deque<function<void()>> callbacks;
    void post(function<void()> result) {
        lock_guard lock(guard);
        if (!window)
            return;
        callbacks.push_back(move(result));
        PostMessageW(window, ready, 0, 0);
    }
    void drain() {
        deque<function<void()>> work;
        {
            lock_guard lock(guard);
            work.swap(callbacks);
        }
        for (auto &f : work)
            f();
    }
};
void CALLBACK runTask(PTP_CALLBACK_INSTANCE, void *context) {
    unique_ptr<function<void()>> task(static_cast<function<void()> *>(context));
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    (*task)();
    if (SUCCEEDED(hr))
        CoUninitialize();
}
void background(function<void()> task) {
    auto work = new function<void()>(move(task));
    if (!TrySubmitThreadpoolCallback(runTask, work, nullptr)) {
        thread([work] { runTask(nullptr, work); }).detach();
    }
}

struct DropTarget final : IDropTarget {
    Files::Undo *undo = nullptr;
    HWND window{};
    function<wstring(POINTL)> folder;
    function<void(DWORD)> feedback;
    function<void()> finish;
    ComPtr<IDropTarget> target;
    ComPtr<IDataObject> data;
    wstring dest;
    ULONG refs = 1;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **p) override {
        if (!p)
            return E_POINTER;
        *p = nullptr;
        if (id != IID_IUnknown && id != IID_IDropTarget)
            return E_NOINTERFACE;
        *p = static_cast<IDropTarget *>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { return --refs; }
    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject *source, DWORD keys, POINTL p, DWORD *effect) override {
        data = source;
        return DragOver(keys, p, effect);
    }
    HRESULT STDMETHODCALLTYPE DragOver(DWORD keys, POINTL p, DWORD *effect) override {
        auto path = folder(p);
        if (path.empty()) {
            if (target)
                target->DragLeave();
            target.reset();
            dest.clear();
            *effect = DROPEFFECT_NONE;
            feedback(*effect);
            return S_OK;
        }
        bool entering = path != dest;
        if (path != dest) {
            if (target)
                target->DragLeave();
            dest = path;
            target = path.empty() ? ComPtr<IDropTarget>{} : Files::target(window, path);
        }
        HRESULT hr = S_OK;
        if (target)
            hr = entering ? target->DragEnter(data.get(), keys, p, effect) : target->DragOver(keys, p, effect);
        else
            *effect = DROPEFFECT_NONE;
        feedback(*effect);
        return hr;
    }
    HRESULT STDMETHODCALLTYPE DragLeave() override {
        if (target)
            target->DragLeave();
        target.reset();
        data.reset();
        dest.clear();
        finish();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Drop(IDataObject *source, DWORD keys, POINTL p, DWORD *effect) override {
        HRESULT hr = S_OK;
        if (target && folder(p) == dest)
            hr = undo->drop(target.get(), source, keys, p, effect, dest);
        else {
            if (target)
                target->DragLeave();
            *effect = DROPEFFECT_NONE;
        }
        finish();
        target.reset();
        data.reset();
        dest.clear();
        PostMessageW(window, refresh, 0, 0);
        return hr;
    }
};

struct Browser {
    HINSTANCE instance;
    Viewer viewer;
    Preferences prefs;
    HWND win{}, tree{}, pinnedTree{}, address{}, rename{};
    HFONT font{}, bold{}, icons{};
    HBRUSH field{};
    int dpi = 96, width = 0, height = 0, split = 225, top = 0, bottom = 0, left = 0, cols = 1, cell = 1, row = 1,
        offset = 0;
    int side = 184, focus = -1, anchor = -1, pressed = -1, hover = -1, hot = 0;
    POINT pressPoint{};
    bool rightPress=false;
    int lastClickedItem = -1;
    bool names = true, loading = false, dragging = false, descending = false, dark = false, syncing = false;
    COLORREF bg{}, panel{}, fg{}, muted{}, line{}, accent{}, highlight{}, over{}, input{};
    map<int, RECT> buttons;
    wstring path, home, error, renamePath;
    vector<wstring> favorites, history;
    int position = -1, hotCrumb = -1;
    SortOrder order = SortOrder::Name, listedOrder = SortOrder::Name;
    bool listedDesc = false;
    vector<Entry> items;
    int folders = 0, videos = 0;
    set<int> selection;
    map<int, Preview> previews;
    set<int> pending;
    map<HTREEITEM, wstring> nodes;
    map<HTREEITEM, wstring> bookmarks;
    HTREEITEM pins{}, drives{}, network{};
    map<wstring, wstring> knownHosts, driveNames;
    set<wstring> remoteDrives;
    set<HTREEITEM> networkJobs;
    wstring networkNote, lastFolder;
    bool lastStartup = false, sidebar = true, editingAddress = false, searchOpen = false, remote = false;
    RECT addressBox{}, searchBox{};
    vector<pair<RECT, wstring>> crumbs;
    struct FolderState {
        int offset;
        wstring selected;
        bool details;
        SortOrder order;
        bool descending, byResolution;
    };
    map<wstring, FolderState> locations;
    unsigned treeVersion = 0;
    shared_ptr<Inbox> inbox = make_shared<Inbox>();
    DropTarget drop;
    Files::Undo undo;
    HWND search{}, horizontal{}, tip{};
    bool details = false, sortResolution = false, resolving = false, reordering = false, rubber = false;
    bool refreshPending = false, scanning = false, duplicatesOnly = false;
    bool showMax = false, deferSelection = false;
    WPARAM pressModifiers = 0;
    int xScroll = 0, headerY = 0, statusY = 0, resizing = -1, resizeBase = 0, others = 0;
    int dropIndex = -1, startScroll = 0;
    DWORD lastTyping = 0;
    ULONGLONG expandAt = 0;
    DWORD dragEffect = 0;
    RECT marquee{};
    POINT dragPoint{};
    HWND hoverTree{};
    HTREEITEM hoverNode{};
    wstring typed, query, tooltip, dragPin, highlightPath;
    array<int, 5> widths{320, 110, 174, 174, 148};
    Catalog::Filter filter = Catalog::Filter::Media;
    vector<Entry> catalog;
    Catalog::Info info;
    Catalog::Matches matches;
    set<int> metaPending, originalSelection;
    bool watching = false;
    unsigned scanId = 0;
    int sortedIndex() const {
        if (sortResolution)
            return 4;
        switch (order) {
        case SortOrder::Name:
            return 0;
        case SortOrder::Size:
            return 1;
        case SortOrder::Created:
            return 2;
        case SortOrder::Modified:
            return 3;
        default:
            return -1;
        }
    }
    const wchar_t *column(int i) const {
        const wchar_t *labels[] = {tr(L"Nom", L"Name"), tr(L"Taille", L"Size"),
                                   tr(L"Date de création", L"Date created"),
                                   tr(L"Date de modification", L"Date modified"), tr(L"Dimensions", L"Dimensions")};
        return labels[i];
    }
    const wchar_t *filterName(int i) const {
        const wchar_t *labels[] = {tr(L"Photos et vidéos", L"Photos and videos"), L"Photos", tr(L"Vidéos", L"Videos"),
                                   tr(L"Tous les fichiers", L"All files")};
        return labels[i];
    }
    int columnX(int i) const {
        int x = left - xScroll;
        for (int j = 0; j < i; ++j)
            x += px(widths[j]);
        return x;
    }
    int divider(POINT p) const {
        if (!details || p.y < headerY || p.y >= top)
            return -1;
        for (int c = 0; c < 5; ++c)
            if (abs(p.x - columnX(c + 1)) < px(5))
                return c;
        return -1;
    }

    explicit Browser(HINSTANCE inst) : instance(inst), viewer(inst) {
        french = prefs.number(L"French", french) != 0;
        details = prefs.number(L"Details", 0) != 0;
        for (int i = 0; i < 5; ++i)
            widths[i] = clamp(prefs.number((L"Column" + to_wstring(i)).c_str(), widths[i]), 76, 1200);
        filter = Catalog::Filter(clamp(prefs.number(L"Filter", 0), 0, 3));
        names = prefs.number(L"Names", 1) != 0;
        side = clamp(prefs.number(L"Tile", 184), 96, 320);
        split = clamp(prefs.number(L"Tree", 225), 130, 600);
        home = clean(prefs.get(L"Home", pictures()));
        sidebar = prefs.number(L"Sidebar", 1) != 0;
        lastStartup = prefs.number(L"LastStartup", 0) != 0;
        lastFolder = clean(prefs.get(L"LastFolder", home));
        for (int i = 0; i < clamp(prefs.number(L"Hosts", 0), 0, 64); ++i) {
            auto host = Network::server(prefs.get(L"Host" + to_wstring(i)));
            if (!host.empty())
                knownHosts[lowercase(host)] = host;
        }
        for (int i = 0; i < clamp(prefs.number(L"Pins", 0), 0, 1000); ++i) {
            auto f = prefs.get(L"Pin" + to_wstring(i));
            if (!f.empty())
                favorites.push_back(f);
        }
        auto s = Settings::load();
        order = s.sortOrder;
        descending = s.descending;
        viewer.appendSendMenu = [this](HMENU m,auto &dirs){ appendSendMenu(m,dirs); };
        viewer.sendMedia = [this](HWND owner,const auto &files,auto dir,bool moving){
            return sendMedia(owner,files,dir,moving);
        };
        viewer.onReturn = [this](auto current, auto sort, bool desc) {
            if (order != sort || descending != desc)
                sortResolution = false;
            order = sort;
            descending = desc;
            auto next = current.empty() ? path : parent(current);
            if (next.empty())
                next = home;
            show(next, current);
        };
    }
    ~Browser() {
        if (IsWindow(win))
            DestroyWindow(win);
        if (IsWindow(viewer.window()))
            DestroyWindow(viewer.window());
        for (HGDIOBJ obj : {HGDIOBJ(font), HGDIOBJ(bold), HGDIOBJ(icons), HGDIOBJ(field)})
            if (obj)
                DeleteObject(obj);
    }
    int px(int v) const { return MulDiv(v, dpi, 96); }
    int count() const { return int(items.size()); }
    bool pinned(const wstring &dir) const {
        return any_of(favorites.begin(), favorites.end(), [&](auto &f) { return samePath(f, dir); });
    }
    void toggle(const wstring &dir) {
        if (dir.empty())
            return;
        if (pinned(dir))
            erase_if(favorites, [&](auto &f) { return samePath(f, dir); });
        else
            favorites.push_back(dir);
        savePins();
    }
    void savePins() {
        int n = 0;
        for (auto &f : favorites)
            prefs.put(L"Pin" + to_wstring(n++), f);
        prefs.put(L"Pin" + to_wstring(n), L"");
        prefs.put(L"Pins", to_wstring(n));
        rebuildTree();
        repaint();
    }
    void repaint() { InvalidateRect(win, nullptr, FALSE); }
    void theme() {
        dark = Ui::dark();
        BOOL flag = dark;
        DwmSetWindowAttribute(win, 20, &flag, sizeof(flag));
        bg = dark ? RGB(24, 25, 29) : RGB(255, 255, 255);
        panel = dark ? RGB(32, 34, 39) : RGB(244, 246, 249);
        line = dark ? RGB(57, 60, 67) : RGB(222, 226, 233);
        fg = dark ? RGB(238, 240, 244) : RGB(30, 36, 47);
        muted = dark ? RGB(171, 179, 191) : RGB(88, 98, 116);
        accent = dark ? RGB(116, 204, 255) : RGB(0, 98, 177);
        highlight = dark ? RGB(36, 67, 92) : RGB(218, 237, 254);
        over = dark ? RGB(49, 52, 60) : RGB(231, 236, 243);
        input = dark ? RGB(43, 46, 53) : RGB(255, 255, 255);
        if (field)
            DeleteObject(field);
        field = CreateSolidBrush(input);
        SetWindowTheme(tree, dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
        SetWindowTheme(pinnedTree, dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
        TreeView_SetBkColor(pinnedTree, panel);
        TreeView_SetTextColor(pinnedTree, fg);
        TreeView_SetBkColor(tree, panel);
        TreeView_SetTextColor(tree, fg);
        RedrawWindow(win, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
    }
    void fonts() {
        dpi = GetDpiForWindow(win);
        auto make = [&](HFONT &f, int h, int weight, const wchar_t *face) {
            if (f)
                DeleteObject(f);
            f = CreateFontW(-px(h), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
        };
        make(font, 13, 400, L"Segoe UI");
        make(bold, 13, 600, L"Segoe UI");
        make(icons, 14, 400, L"Segoe MDL2 Assets");
        for (auto h : {tree, pinnedTree, address, rename, search})
            SendMessageW(h, WM_SETFONT, WPARAM(font), TRUE);
        TreeView_SetItemHeight(tree, px(22));
        TreeView_SetIndent(tree, px(12));
        TreeView_SetItemHeight(pinnedTree, px(22));
        TreeView_SetIndent(pinnedTree, px(16));
    }

#include "BrowserTree.inc"
#include "BrowserCatalog.inc"
#include "BrowserView.inc"
    // Keep the grid still between the two clicks, even on a partially visible row.
    void selectUnderPointer(int i) {
        focus = anchor = i;
        selection = {i};
        repaint();
    }

    void select(int i, bool ctrl = false, bool shift = false) {
        if (!ctrl)
            selection.clear();
        if (i >= 0 && i < count()) {
            if (shift && anchor >= 0) {
                for (int j = min(i, anchor); j <= max(i, anchor); j++)
                    selection.insert(j);
            } else {
                if (ctrl && selection.contains(i))
                    selection.erase(i);
                else
                    selection.insert(i);
                anchor = i;
            }
            focus = i;
            ensure(i);
        } else {
            focus = anchor = -1;
            repaint();
        }
    }
    void cancelRename() {
        renamePath.clear();
        ShowWindow(rename, SW_HIDE);
    }
    void renameItems(const Files::Plan &plan) {
        if (Files::applyNames(plan)) {
            undo.remember(plan);
            openFolder(path, plan.front().second);
        } else {
            MessageBoxW(win,
                        tr(L"Renommage interrompu. Vérifiez les noms, les conflits et les droits d’accès.",
                           L"Rename stopped. Check names, collisions and access rights."),
                        L"Photovisio", MB_ICONWARNING);
            openFolder(path);
        }
    }
    void editAddress(bool addComputer = false) {
        editingAddress = true;
        layout();
        SetWindowTextW(address, addComputer ? Network::root : path.c_str());
        SetFocus(address);
        SendMessageW(address, EM_SETSEL, addComputer ? 2 : 0, -1);
    }
#include "FolderActions.inc"
#include "PreferencePages.inc"
#include "BrowserCommands.inc"
    static LRESULT CALLBACK proc(HWND hwnd, UINT m, WPARAM wp, LPARAM lp) {
        if (m == WM_NCCREATE) {
            auto *self = static_cast<Browser *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
            self->win = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, LONG_PTR(self));
        }
        auto self = reinterpret_cast<Browser *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        return self ? self->handle(m, wp, lp) : DefWindowProcW(hwnd, m, wp, lp);
    }
#include "BrowserDrag.inc"
    void savePlacement() {
        WINDOWPLACEMENT wp{sizeof(wp)};
        if (!GetWindowPlacement(win, &wp))
            return;
        auto &r = wp.rcNormalPosition;
        prefs.put(L"X", to_wstring(r.left));
        prefs.put(L"Y", to_wstring(r.top));
        prefs.put(L"W", to_wstring(r.right - r.left));
        prefs.put(L"H", to_wstring(r.bottom - r.top));
        prefs.put(L"Max", to_wstring(wp.showCmd == SW_SHOWMAXIMIZED || (wp.flags & WPF_RESTORETOMAXIMIZED) != 0));
    }
    void setHint() { SendMessageW(search, EM_SETCUEBANNER, TRUE, LPARAM(tr(L"Filtrer par nom", L"Filter by name"))); }
    wstring tipText() {
        switch (hot) {
        case Sidebar:
            return tr(L"Arborescence (F9)", L"Navigation pane (F9)");
        case ShowSearch:
            return tr(L"Filtrer par nom (Ctrl+F)", L"Filter by name (Ctrl+F)");
        case FilterMenu:
            return filterName(int(filter));
        case Sort:
            return tr(L"Trier par", L"Sort by");
        case Back:
            return tr(L"Précédent", L"Back");
        case Forward:
            return tr(L"Suivant", L"Forward");
        case Parent:
            return tr(L"Dossier parent", L"Parent folder");
        case More:
            return tr(L"Outils et paramètres", L"Tools and settings");
        case ClearSearch:
            return tr(L"Fermer la recherche", L"Close search");
        case Smaller:
            return tr(L"Réduire les miniatures", L"Smaller thumbnails");
        case Larger:
            return tr(L"Agrandir les miniatures", L"Larger thumbnails");
        }
        if (hot == Favorite)
            return pinned(path) ? tr(L"Retirer des favoris", L"Remove from favorites")
                                : tr(L"Ajouter aux favoris", L"Add to favorites");
        if (hot == Grid)
            return tr(L"Miniatures", L"Thumbnails");
        if (hot == DetailsView)
            return tr(L"Détails", L"Details");
        if (hot == Duplicates)
            return tr(L"Fermer les doublons", L"Close duplicate search");
        if (hot == Choose)
            return tr(L"Ouvrir un dossier", L"Open folder");
        if (hot == Options)
            return tr(L"Paramètres", L"Settings");
        if (hover < 0 || hover >= count())
            return {};
        auto &e = items[hover];
        auto &f = e.file;
        wstring s = leaf(f.path);
        if (!e.folder)
            s += L"\n" + Catalog::size(f.size);
        s += wstring(L"\n") + column(2) + L"   " + Catalog::date(f.created) + L"\n" + column(3) + L"   " +
             Catalog::date(f.modified);
        if (info.contains(f.path)) {
            auto &data = info.at(f.path);
            if (data.width)
                s += L"\n" + data.resolution();
            if (data.seconds)
                s += L"   •   " + data.duration();
            if (!data.exif.empty())
                s += L"\n" + data.exif;
        }
        return s;
    }
    void bandSelection(POINT p) {
        int y = pressPoint.y + startScroll - offset;
        marquee = {min<int>(p.x, pressPoint.x), min<int>(p.y, y), max<int>(p.x, pressPoint.x), max<int>(p.y, y)};
        selection = originalSelection;
        int first = max(0, (int(marquee.top) - top + offset - px(10)) / row) * cols;
        for (int i = first; i < count(); ++i) {
            auto r = rect(i);
            RECT common{};
            if (r.top >= marquee.bottom)
                break;
            if (IntersectRect(&common, &r, &marquee))
                selection.insert(i);
        }
        focus = anchor = selection.empty() ? -1 : *selection.begin();
        repaint();
    }
    LRESULT handle(UINT m, WPARAM wp, LPARAM lp) {
        if (Ui::menuMessage(m, lp)) return TRUE;
        POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        switch (m) {
        case WM_CREATE: {
            inbox->window = win;
            tree = CreateWindowExW(0, WC_TREEVIEWW, nullptr,
                                   WS_CHILD | WS_VISIBLE | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS |
                                       TVS_FULLROWSELECT | TVS_NOHSCROLL,
                                   0, 0, 0, 0, win, nullptr, instance, nullptr);
            pinnedTree =
                CreateWindowExW(0, WC_TREEVIEWW, nullptr, WS_CHILD | WS_VISIBLE | TVS_FULLROWSELECT | TVS_NOHSCROLL,
                                0, 0, 0, 0, win, nullptr, instance, nullptr);
            address = CreateWindowExW(0, L"EDIT", nullptr, WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 0, 0, win,
                                      nullptr, instance, nullptr);
            rename = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", nullptr, WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, win,
                                     nullptr, instance, nullptr);
            search = CreateWindowExW(0, L"EDIT", nullptr, WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 0, 0, win,
                                     nullptr, instance, nullptr);
            horizontal = CreateWindowExW(0, L"SCROLLBAR", nullptr, WS_CHILD | SBS_HORZ, 0, 0, 0, 0, win, nullptr,
                                         instance, nullptr);
            tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, 0,
                                  0, 0, 0, win, nullptr, instance, nullptr);
            TOOLINFOW tool{sizeof(tool)};
            tool.hwnd = win;
            tool.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
            tool.uId = UINT_PTR(win);
            tool.lpszText = LPSTR_TEXTCALLBACKW;
            SendMessageW(tip, TTM_ADDTOOLW, 0, LPARAM(&tool));
            SendMessageW(tip, TTM_SETMAXTIPWIDTH, 0, 540);
            SendMessageW(tip, TTM_SETDELAYTIME, TTDT_INITIAL, 650);
            setHint();
            fonts();
            theme();
            rebuildTree();
            drop.window = win;
            drop.undo = &undo;

            drop.folder = [this](POINTL screen) {
                POINT p{screen.x, screen.y};
                ScreenToClient(win, &p);
                dragPoint = p;
                SetTimer(win, 3, 80, nullptr);
                return dropDestination(p);
            };
            drop.feedback = [this](DWORD effect) {
                dragEffect = effect;
                repaint();
            };
            drop.finish = [this] { clearDrag(); };
            for (auto h : {win, tree, pinnedTree})
                RegisterDragDrop(h, &drop);
            return 0;
        }
        case WM_COMMAND:
            if (HWND(lp) == address && HIWORD(wp) == EN_KILLFOCUS) {
                editingAddress = false;
                ShowWindow(address, SW_HIDE);
                repaint();
            }
            if (HWND(lp) == search && HIWORD(wp) == EN_CHANGE)
                SetTimer(win, 2, 160, nullptr);
            if (HWND(lp) == rename && HIWORD(wp) == EN_KILLFOCUS)
                cancelRename();
            break;
        case WM_NOTIFY: {
            auto h = reinterpret_cast<NMHDR *>(lp);
            if (h->hwndFrom == tip && h->code == TTN_GETDISPINFOW) {
                tooltip = tipText();
                reinterpret_cast<NMTTDISPINFOW *>(lp)->lpszText = tooltip.data();
                return 0;
            }
            if (h->hwndFrom == pinnedTree) {
                if (h->code == TVN_BEGINDRAGW) {
                    auto id = reinterpret_cast<NMTREEVIEWW *>(lp)->itemNew.hItem;
                    if (bookmarks.contains(id)) {
                        dragPin = bookmarks.at(id);
                        reordering = true;
                        SetCapture(win);
                        SetTimer(win, 3, 80, nullptr);
                    }
                    return 0;
                }
                if (h->code == TVN_SELCHANGEDW && !syncing) {
                    auto id = reinterpret_cast<NMTREEVIEWW *>(lp)->itemNew.hItem;
                    if (bookmarks.contains(id)) {
                        openFolder(bookmarks.at(id));
                        TreeView_SelectItem(pinnedTree, nullptr);
                    }
                } else if (h->code == NM_RCLICK) {
                    POINT cursor;
                    GetCursorPos(&cursor);
                    auto dir = treePath(cursor);
                    if (!dir.empty())
                        menu(Favorite, cursor, dir);
                    return TRUE;
                } else if (h->code == TVN_ITEMEXPANDINGW &&
                           reinterpret_cast<NMTREEVIEWW *>(lp)->action == TVE_COLLAPSE)
                    return TRUE;
                return 0;
            }
            if (h->hwndFrom != tree)
                break;
            auto n = reinterpret_cast<NMTREEVIEWW *>(lp);
            if (h->code == TVN_DELETEITEMW) {
                nodes.erase(n->itemOld.hItem);
                return 0;
            }
            if (h->code == TVN_BEGINDRAGW && nodes.contains(n->itemNew.hItem)) {
                auto dir = nodes.at(n->itemNew.hItem);
                if (!Network::container(dir) && !Network::share(dir) && parent(dir) != dir) {
                    undo.useShell();
                    Files::perform(win, Files::Drag, parent(dir), {dir});
                    PostMessageW(win, refresh, 0, 0);
                }
                return 0;
            }
            if (h->code == TVN_ITEMEXPANDINGW && n->action == TVE_EXPAND)
                expand(n->itemNew.hItem);
            if (h->code == TVN_SELCHANGEDW && !syncing && nodes.contains(n->itemNew.hItem)) {
                openFolder(nodes.at(n->itemNew.hItem));
                SetFocus(tree);
            }
            if (h->code == NM_RCLICK) {
                POINT cursor;
                GetCursorPos(&cursor);
                auto dir = treePath(cursor);
                if (Network::container(dir))
                    menu(More, cursor);
                else if (!dir.empty())
                    treeMenu(cursor, dir);
                return TRUE;
            }
            break;
        }
        case WM_CTLCOLOREDIT:
            SetTextColor(HDC(wp), fg);
            SetBkColor(HDC(wp), input);
            return LRESULT(field);
        case WM_SETTINGCHANGE:
            if (tree)
                theme();
            return 0;
        case WM_DPICHANGED: {
            auto r = reinterpret_cast<RECT *>(lp);
            fonts();
            SetWindowPos(win, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER);
            layout();
            return 0;
        }
        case WM_GETMINMAXINFO:
            reinterpret_cast<MINMAXINFO *>(lp)->ptMinTrackSize = {px(664), px(350)};
            return 0;
        case WM_SIZE:
            if (tree && wp != SIZE_MINIMIZED)
                layout();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            paint();
            return 0;
        case WM_CLOSE: {
            savePlacement();
            DestroyWindow(win);
            return 0;
        }
        case WM_SYSKEYDOWN:
            if (wp == VK_RETURN) {
                action(Metadata);
                return 0;
            }
            break;
        case WM_CHAR: {
            if (wp < 33 || GetKeyState(VK_CONTROL) < 0 || !count())
                break;
            auto time = GetTickCount();
            if (time - lastTyping > 1000)
                typed.clear();
            lastTyping = time;
            typed += wchar_t(wp);
            int start = max(0, focus + (typed.size() == 1));
            for (int j = 0; j < count(); j++) {
                int i = (start + j) % count();
                if (lowercase(leaf(items[i].file.path)).starts_with(lowercase(typed))) {
                    select(i);
                    break;
                }
            }
            return 0;
        }
        case WM_HSCROLL: {
            if (HWND(lp) != horizontal)
                break;
            SCROLLINFO si{sizeof(si), SIF_TRACKPOS};
            GetScrollInfo(horizontal, SB_CTL, &si);
            switch (LOWORD(wp)) {
            case SB_LINELEFT:
                xScroll -= px(24);
                break;
            case SB_LINERIGHT:
                xScroll += px(24);
                break;
            case SB_PAGELEFT:
                xScroll -= width - left;
                break;
            case SB_PAGERIGHT:
                xScroll += width - left;
                break;
            case SB_THUMBTRACK:
            case SB_THUMBPOSITION:
                xScroll = si.nTrackPos;
                break;
            }
            layout();
            return 0;
        }
        case WM_VSCROLL: {
            SCROLLINFO si{sizeof(si), SIF_TRACKPOS};
            GetScrollInfo(win, SB_VERT, &si);
            switch (LOWORD(wp)) {
            case SB_LINEUP:
                scroll(offset - px(50));
                break;
            case SB_LINEDOWN:
                scroll(offset + px(50));
                break;
            case SB_PAGEUP:
                scroll(offset - bottom + top);
                break;
            case SB_PAGEDOWN:
                scroll(offset + bottom - top);
                break;
            case SB_THUMBTRACK:
            case SB_THUMBPOSITION:
                scroll(si.nTrackPos);
                break;
            }
            return 0;
        }
        case WM_MOUSEWHEEL:
            if (GetFocus() == rename)
                cancelRename();
            if (details && wp & MK_CONTROL) {
                action(Grid);
                return 0;
            }
            if (wp & MK_CONTROL)
                action(GET_WHEEL_DELTA_WPARAM(wp) > 0 ? Larger : Smaller);
            else
                scroll(offset - MulDiv(GET_WHEEL_DELTA_WPARAM(wp), row / 2, WHEEL_DELTA));
            return 0;
        case WM_XBUTTONUP:
            action(GET_XBUTTON_WPARAM(wp) == XBUTTON1 ? Back : Forward);
            return TRUE;
        case WM_LBUTTONDBLCLK:
        case WM_LBUTTONDOWN: {
            int previous = std::exchange(lastClickedItem, -1);
            SetFocus(win);
            for (auto &[id, r] : buttons)
                if (PtInRect(&r, p)) {
                    action(id);
                    return 0;
                }
            if (PtInRect(&addressBox, p)) {
                for (auto &[r, dir] : crumbs)
                    if (PtInRect(&r, p)) {
                        if (samePath(dir, path))
                            editAddress();
                        else
                            openFolder(dir);
                        return 0;
                    }
                editAddress();
                return 0;
            }
            if (details && p.y >= headerY && p.y < top && p.x >= left) {
                resizing = divider(p);
                if (resizing >= 0) {
                    resizeBase = widths[resizing];
                    pressPoint = p;
                    SetCapture(win);
                    return 0;
                }
                int commands[] = {SortName, SortSize, SortCreated, SortModified, SortResolution};
                for (int c = 0; c < 5; c++)
                    if (p.x < columnX(c + 1)) {
                        if (c == sortedIndex())
                            action(Descending);
                        else {
                            descending = false;
                            action(commands[c]);
                        }
                        break;
                    }
                return 0;
            }
            if (sidebar && abs(p.x - left) < px(5) && p.y > headerY && p.y < bottom) {
                dragging = true;
                SetCapture(win);
                return 0;
            }
            int i = hit(p);
            bool modify = wp & (MK_CONTROL | MK_SHIFT);
            if (i < 0 && p.x >= left && p.y >= top && p.y < bottom) {
                if (!modify)
                    select(-1);
                originalSelection = selection;
                pressPoint = p;
                startScroll = offset;
                marquee = {};
                rubber = true;
                SetCapture(win);
                return 0;
            }
            // Windows detects the double-click on the grid, not on individual thumbnails.
            if (m == WM_LBUTTONDBLCLK && !modify && i >= 0 && i == previous) {
                open(i);
                return 0;
            }
            if (i >= 0) {
                // Preserve an existing selection for Ctrl/Shift drags until a click is confirmed.
                pressModifiers = wp & (MK_CONTROL | MK_SHIFT);
                deferSelection = selection.contains(i);
                if (!deferSelection) {
                    if (modify)
                        select(i, wp & MK_CONTROL, wp & MK_SHIFT);
                    else
                        selectUnderPointer(i);
                }
                pressed = i;
                pressPoint = p;
                SetCapture(win);
            }
            return 0;
        }
        case WM_RBUTTONDOWN: {
            int i=hit(p);
            if (i<0) break;
            SetFocus(win);
            if (!selection.contains(i)) selectUnderPointer(i);
            rightPress=true;
            pressed=i;
            pressPoint=p;
            SetCapture(win);
            return 0;
        }
        case WM_RBUTTONUP:
            if (rightPress && GetCapture()==win) ReleaseCapture();
            break;
        case WM_MOUSEMOVE: {
            if (reordering) {
                dragPoint = p;
                dropDestination(p);
                SetCursor(LoadCursorW(nullptr, hoverTree == pinnedTree && hoverNode ? IDC_SIZEALL : IDC_NO));
                return 0;
            }
            if (rubber) {
                bandSelection(p);
                return 0;
            }
            if (resizing >= 0) {
                widths[resizing] = clamp(resizeBase + MulDiv(p.x - pressPoint.x, 96, dpi), 76, 1200);
                layout();
                SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
                return 0;
            }
            if (divider(p) >= 0)
                SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
            if (dragging) {
                split = clamp(MulDiv(p.x, 96, dpi), 130, 600);
                layout();
                return 0;
            }
            if (pressed >= 0 && (wp & (rightPress ? MK_RBUTTON : MK_LBUTTON)) &&
                (abs(p.x - pressPoint.x) > px(5) || abs(p.y - pressPoint.y) > px(5))) {
                pressed = -1;
                ReleaseCapture();
                action(Files::Drag);
                return 0;
            }
            if (sidebar && abs(p.x - left) < px(5) && p.y > top && p.y < bottom)
                SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
            int nextCrumb = -1;
            for (size_t j = 0; j < crumbs.size(); ++j)
                if (PtInRect(&crumbs[j].first, p))
                    nextCrumb = int(j);
            if (nextCrumb >= 0)
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
            if (nextCrumb != hotCrumb) {
                hotCrumb = nextCrumb;
                repaint();
            }
            int button = 0;
            for (auto &[id, r] : buttons)
                if (PtInRect(&r, p))
                    button = id;
            int i = hit(p);
            if (i != hover || hot != button) {
                SendMessageW(tip, TTM_POP, 0, 0);
                hover = i;
                hot = button;
                if (i >= 0 && !details)
                    SetTimer(win, 4, 270, nullptr);
                repaint();
                TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, win};
                TrackMouseEvent(&t);
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            hotCrumb = -1;
            hover = -1;
            hot = 0;
            repaint();
            return 0;
        case WM_CAPTURECHANGED:
            rightPress=false;
            if (reordering) {
                reordering = false;
                clearDrag();
            }
            if (rubber) {
                rubber = false;
                originalSelection.clear();
                repaint();
            }
            if (resizing >= 0) {
                prefs.put(L"Column" + to_wstring(resizing), to_wstring(widths[resizing]));
                resizing = -1;
            }
            pressed = -1;
            dragging = false;
            return 0;
        case WM_LBUTTONUP: {
            if (reordering) {
                movePin();
                return 0;
            }
            int i = pressed;
            if (dragging)
                prefs.put(L"Tree", to_wstring(split));
            if (GetCapture() == win)
                ReleaseCapture();
            if (i >= 0 && i == hit(p)) {
                lastClickedItem = pressModifiers ? -1 : i;
                if (pressModifiers && deferSelection)
                    select(i, pressModifiers & MK_CONTROL, pressModifiers & MK_SHIFT);
                else if (!pressModifiers && (selection.size() != 1 || !selection.contains(i)))
                    selectUnderPointer(i);
            }
            return 0;
        }
        case WM_CONTEXTMENU: {
            if (HWND(wp) != win)
                break;
            POINT client = p;
            ScreenToClient(win, &client);
            int i = hit(client);
            if (i < 0 || !selection.contains(i))
                select(i);
            menu(0, p, i >= 0 && items[i].folder ? items[i].file.path : L"");
            return 0;
        }
        case ready:
            inbox->drain();
            return 0;
        case refresh:
            refreshPending = true;
            SetTimer(win, 1, 400, nullptr);
            return 0;
        case WM_TIMER:
            if (wp == 5) {
                KillTimer(win, 5);
                networkNote.clear();
                repaint();
                return 0;
            }
            if (wp == 3) {
                dragTimer();
                return 0;
            }
            if (wp == 4) {
                KillTimer(win, 4);
                if (metaPending.size() < 2)
                    metadata(hover);
                return 0;
            }
            if (wp == 2) {
                KillTimer(win, 2);
                query = content(search);
                offset = 0;
                if (scanning)
                    cancelAnalysis();
                if (!loading)
                    reloadView();
                return 0;
            }
            if (wp != 1)
                break;
            if (!IsWindowVisible(win)) {
                KillTimer(win, 1);
                refreshPending = true;
                return 0;
            }
            if (loading || GetCapture() || !renamePath.empty() || !IsWindowEnabled(win) || !highlightPath.empty())
                return 0;
            KillTimer(win, 1);
            openFolder(path, {}, false, true);
            return 0;
        case WM_DESTROY: {
            for (auto h : {win, tree, pinnedTree})
                RevokeDragDrop(h);
            ++inbox->watcher;
            ++inbox->discovery;
            ++inbox->jobs;
            ++inbox->generation;
            {
                lock_guard lock(inbox->guard);
                inbox->window = nullptr;
                inbox->callbacks.clear();
            }
            PostQuitMessage(0);
            return 0;
        }
        }
        return DefWindowProcW(win, m, wp, lp);
    }
};
} // namespace

int runPhotovisio(HINSTANCE instance, const std::vector<std::wstring> &paths) {
    POINT launchPoint{};
    if (!paths.empty()) GetCursorPos(&launchPoint);
    Browser app(instance);
    if (paths.empty())
        app.show(app.lastStartup && !app.lastFolder.empty() ? app.lastFolder : app.home);
    else if (paths.size() == 1 && PathIsDirectoryW(paths.front().c_str()))
        app.show(paths.front());
    else if (Navigator::extensionOf(paths.front()) == L"pdf")
        app.show(parent(paths.front()));
    else {
        if (!app.viewer.create())
            return 1;
        app.viewer.beginViewing(MonitorFromPoint(launchPoint, MONITOR_DEFAULTTONEAREST));
        app.viewer.open(paths);
        app.viewer.show();
    }
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (AdjustmentsDialog::handleMessage(&message) || app.key(message))
            continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return int(message.wParam);
}
