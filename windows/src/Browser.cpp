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

    HTREEITEM node(HTREEITEM root, wstring title, const wstring &dir, bool expandable = true, HWND control = nullptr,
                   HTREEITEM after = TVI_LAST) {
        TVINSERTSTRUCTW n{};
        n.hParent = root;
        n.hInsertAfter = after;
        n.item.mask = TVIF_TEXT | TVIF_CHILDREN | TVIF_STATE;
        n.item.pszText = title.data();
        n.item.cChildren = expandable;
        n.item.stateMask = TVIS_BOLD;
        n.item.state = dir.empty() ? TVIS_BOLD : 0;
        auto id = TreeView_InsertItem(control ? control : tree, &n);
        if (!dir.empty())
            (control ? bookmarks : nodes)[id] = dir;
        return id;
    }
    void labelDrive(HTREEITEM id, wstring drive) {
        background([this, id, drive, q = inbox, version = treeVersion, fr = french] {
            bool mapped = GetDriveTypeW(drive.c_str()) == DRIVE_REMOTE;
            auto name = Network::driveLabel(drive, fr);
            q->post([this, id, version, drive, mapped, name = move(name)]() mutable {
                if (version != treeVersion || !nodes.contains(id) || nodes.at(id) != drive)
                    return;
                TVITEMW tv{};
                tv.mask = TVIF_TEXT;
                tv.hItem = id;
                tv.pszText = name.data();
                TreeView_SetItem(tree, &tv);
                driveNames[drive] = name;
                if (mapped)
                    remoteDrives.insert(drive);
                else
                    remoteDrives.erase(drive);
                if (path.starts_with(drive))
                    remote = mapped;
                repaint();
            });
        });
    }
    HTREEITEM networkChild(HTREEITEM parentItem, const wstring &dir) {
        for (auto id = TreeView_GetChild(tree, parentItem); id; id = TreeView_GetNextSibling(tree, id))
            if (nodes.contains(id) && samePath(nodes.at(id), dir))
                return id;
        return node(parentItem, leaf(dir), dir, true, nullptr, TVI_SORT);
    }
    void rememberHost(const wstring &dir) {
        auto host = Network::server(dir);
        if (host.empty() || knownHosts.size() >= 64 || !knownHosts.emplace(lowercase(host), host).second)
            return;
        prefs.put(L"Host" + to_wstring(knownHosts.size() - 1), host);
        prefs.put(L"Hosts", to_wstring(knownHosts.size()));
    }
    void fillNetwork(HTREEITEM branch, const vector<Entry> &entries) {
        for (auto &entry : entries)
            networkChild(branch, entry.file.path);
        // The control ignores TVE_EXPAND before its first real child exists.
        if (auto first = TreeView_GetChild(tree, branch)) {
            const bool wasSyncing = exchange(syncing, true);
            TreeView_Expand(tree, branch, TVE_EXPAND);
            if (TreeView_GetSelection(tree) == branch)
                TreeView_EnsureVisible(tree, first);
            syncing = wasSyncing;
        }
    }
    void networkPath() {
        // Insert each known component, including shares omitted by the server.
        // Never delay an explicit UNC path to discover computers or list shares.
        auto id = network;
        for (auto &part : Network::ancestors(path)) {
            if (part == Network::root)
                continue;
            auto child = networkChild(id, part);
            TreeView_Expand(tree, id, TVE_EXPAND);
            id = child;
        }
        TreeView_SelectItem(tree, id);
        TreeView_EnsureVisible(tree, id);
        if (Network::container(path))
            TreeView_Expand(tree, id, TVE_EXPAND);
    }
    void showComputers(const wstring &chosen = {}) {
        if (path != Network::root)
            return;
        catalog.clear();
        for (auto id = TreeView_GetChild(tree, network); id; id = TreeView_GetNextSibling(tree, id))
            if (nodes.contains(id))
                catalog.push_back({{nodes.at(id)}, true});
        error.clear();
        if (catalog.empty())
            error = networkJobs.contains(network) ? tr(L"Recherche sur le réseau…", L"Looking for computers…")
                                                  : tr(L"Aucun PC détecté. Saisissez un nom avec Ctrl+L.",
                                                       L"No computers detected. Enter a name with Ctrl+L.");
        reloadView(chosen);
    }
    void expandNetwork(HTREEITEM id, const wstring &dir) {
        if (syncing || (loading && samePath(dir, path)) || !networkJobs.insert(id).second)
            return;
        repaint();
        background([this, id, dir, q = inbox, version = treeVersion] {
            DWORD err;
            auto cancelled = [&] { return version != q->discovery; };
            auto entries = Network::list(dir, err, cancelled, [&](const wstring &host) {
                q->post([this, version, host] {
                    if (version != treeVersion)
                        return;
                    fillNetwork(network, {{{host}, true}});
                    showComputers();
                });
            });
            q->post([this, id, dir, version, err, entries = move(entries)] {
                if (version != treeVersion)
                    return;
                networkJobs.erase(id);
                if (!nodes.contains(id) || nodes.at(id) != dir)
                    return;
                if (dir == Network::root)
                    showComputers();
                else if (!err)
                    fillNetwork(id, entries);
                if (entries.empty()) {
                    networkNote = dir == Network::root
                                      ? tr(L"Aucun PC détecté. Saisissez un chemin avec Ctrl+L.",
                                           L"No PC found. Enter a path with Ctrl+L.")
                                      : tr(L"Aucun partage visible. Entrez le chemin complet avec Ctrl+L.",
                                           L"No visible shares. Enter a full path with Ctrl+L.");
                    SetTimer(win, 5, 5000, nullptr);
                }
                repaint();
            });
        });
    }
    void rebuildTree() {
        networkJobs.clear();
        syncing = true;
        ++treeVersion;
        inbox->discovery = treeVersion;
        nodes.clear();
        bookmarks.clear();
        TreeView_DeleteAllItems(tree);
        TreeView_DeleteAllItems(pinnedTree);
        pins = node(TVI_ROOT, tr(L"★  Favoris", L"★  Favorites"), L"", !favorites.empty(), pinnedTree);
        for (auto &dir : favorites)
            node(pins, leaf(dir).empty() ? dir : leaf(dir), dir, false, pinnedTree);
        TreeView_Expand(pinnedTree, pins, TVE_EXPAND);
        drives = node(TVI_ROOT, tr(L"Ce PC", L"This PC"), L"");
        node(drives, tr(L"Images", L"Pictures"), pictures());
        DWORD mask = GetLogicalDrives();
        for (int i = 0; i < 26; i++)
            if (mask & (1 << i)) {
                wstring root = L"A:\\";
                root[0] += wchar_t(i);
                auto id = node(drives, driveNames.contains(root) ? driveNames.at(root) : root, root);
                labelDrive(id, root);
            }
        network = node(TVI_ROOT, tr(L"Réseau", L"Network"), Network::root);
        for (auto &[key, host] : knownHosts)
            networkChild(network, host);
        TreeView_Expand(tree, drives, TVE_EXPAND);
        syncing = false;
        if (width)
            layout();
        syncTree();
    }
    void syncTree() {
        if (path.empty())
            return;
        syncing = true;
        if (path == Network::root || !Network::server(path).empty()) {
            networkPath();
            syncing = false;
            return;
        }
        HTREEITEM found = nullptr;
        size_t best = 0;
        for (auto &[id, dir] : nodes) {
            if (samePath(dir, path)) {
                found = id;
                best = dir.size();
                break;
            }
            auto prefix = childPath(dir, L"");
            if (dir.size() > best && path.size() > prefix.size() && samePath(path.substr(0, prefix.size()), prefix)) {
                found = id;
                best = dir.size();
            }
        }
        if (!found) {
            auto root = path;
            while (parent(root) != root && parent(root).size() < root.size())
                root = parent(root);
            found = node(drives, root, root);
            best = root.size();
        }
        TreeView_SelectItem(tree, found);
        TreeView_EnsureVisible(tree, found);
        syncing = false;
        if (best < path.size())
            TreeView_Expand(tree, found, TVE_EXPAND);
    }
    void expand(HTREEITEM id) {
        if (!nodes.contains(id))
            return;
        auto dir = nodes[id];
        if (Network::container(dir)) {
            expandNetwork(id, dir);
            return;
        }
        if (TreeView_GetChild(tree, id) && (!dir.starts_with(Network::root) || syncing))
            return;
        background([this, id, dir, version = treeVersion, q = inbox] {
            DWORD err;
            auto list = listFolder(dir, true, err, [] { return false; });
            sort(list.begin(), list.end(),
                 [](auto &a, auto &b) { return StrCmpLogicalW(a.file.path.c_str(), b.file.path.c_str()) < 0; });
            q->post([this, id, dir, version, err, list = move(list)] {
                if (version != treeVersion || !nodes.contains(id) || nodes.at(id) != dir ||
                    (!dir.starts_with(Network::root) && TreeView_GetChild(tree, id)) || err)
                    return;
                SendMessageW(tree, WM_SETREDRAW, FALSE, 0);
                for (auto &child : list) {
                    if (dir.starts_with(Network::root))
                        networkChild(id, child.file.path);
                    else
                        node(id, leaf(child.file.path), child.file.path);
                }
                TVITEMW item{};
                item.mask = TVIF_CHILDREN;
                item.hItem = id;
                item.cChildren = !list.empty();
                TreeView_SetItem(tree, &item);
                SendMessageW(tree, WM_SETREDRAW, TRUE, 0);
                InvalidateRect(tree, nullptr, TRUE);
                if (!list.empty() && dir.starts_with(Network::root)) {
                    const bool wasSyncing = exchange(syncing, true);
                    TreeView_Expand(tree, id, TVE_EXPAND);
                    syncing = wasSyncing;
                } else if (!list.empty() && !path.starts_with(Network::root))
                    syncTree();
            });
        });
    }

    // Keep expanded subtrees intact when an unrelated sibling is added or removed.
    void updateChildren(const vector<Entry> &list, bool revealShare = false) {
        auto id = TreeView_GetSelection(tree);
        if (!nodes.contains(id) || !samePath(nodes.at(id), path))
            return;
        auto next = TreeView_GetChild(tree, id);
        bool populate = revealShare || next || (TreeView_GetItemState(tree, id, TVIS_EXPANDED) & TVIS_EXPANDED);
        TVITEMW parentItem{};
        parentItem.mask = TVIF_CHILDREN;
        parentItem.hItem = id;
        parentItem.cChildren = !list.empty() && list.front().folder;
        TreeView_SetItem(tree, &parentItem);
        if (!populate)
            return;
        auto removeNext = [&] {
            auto old = next;
            next = TreeView_GetNextSibling(tree, old);
            TreeView_DeleteItem(tree, old);
        };
        HTREEITEM previous = TVI_FIRST;
        for (auto &entry : list) {
            if (!entry.folder)
                break;
            auto &name = entry.file.path;
            while (next && StrCmpLogicalW(nodes.at(next).c_str(), name.c_str()) < 0)
                removeNext();
            if (next && samePath(nodes.at(next), name)) {
                previous = next;
                next = TreeView_GetNextSibling(tree, next);
            } else {
                previous = node(id, leaf(name), name, true, nullptr, previous);
            }
        }
        while (next)
            removeNext();
        if (revealShare && TreeView_GetChild(tree, id)) {
            const bool wasSyncing = exchange(syncing, true);
            TreeView_Expand(tree, id, TVE_EXPAND);
            TreeView_EnsureVisible(tree, TreeView_GetChild(tree, id));
            syncing = wasSyncing;
        }
    }

    void watchFolder() {
        auto id = ++inbox->watcher;
        if (Network::container(path))
            return;
        background([q = inbox, dir = path, id] {
            HANDLE h = FindFirstChangeNotificationW(dir.c_str(), FALSE,
                                                    FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME |
                                                        FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE);
            if (h == INVALID_HANDLE_VALUE)
                return;
            while (id == q->watcher) {
                DWORD r = WaitForSingleObject(h, 400);
                if (r == WAIT_TIMEOUT)
                    continue;
                if (r != WAIT_OBJECT_0)
                    break;
                q->post([q, id] {
                    if (id == q->watcher)
                        PostMessageW(q->window, refresh, 0, 0);
                });
                if (!FindNextChangeNotification(h))
                    break;
            }
            FindCloseChangeNotification(h);
        });
    }
    void cancelAnalysis() {
        ++inbox->jobs;
        scanning = resolving = false;
    }
    void reloadView(wstring chosen = {}, bool reveal = false) {
        set<wstring> selected;
        if (!chosen.empty())
            selected.insert(chosen);
        else {
            for (int i : selection)
                selected.insert(items[i].file.path);
            if (focus >= 0)
                chosen = items[focus].file.path;
        }
        ++inbox->generation;
        pending.clear();
        metaPending.clear();
        previews.clear();
        lastClickedItem = hover = pressed = anchor = focus = -1;
        selection.clear();
        items = Catalog::filter(catalog, filter, query);
        if (duplicatesOnly) {
            erase_if(items, [&](auto &e) { return !matches.group.contains(e.file.path); });
            stable_sort(items.begin(), items.end(), [&](auto &a, auto &b) {
                return matches.group.at(a.file.path) < matches.group.at(b.file.path);
            });
        }
        folders = videos = others = 0;
        for (int i = 0; i < count(); ++i) {
            auto &e = items[i];
            folders += e.folder;
            videos += e.video;
            others += e.other;
            if (selected.contains(e.file.path))
                selection.insert(i);
            if (samePath(chosen, e.file.path))
                focus = anchor = i;
        }
        if (focus < 0 && !selection.empty())
            focus = anchor = *selection.begin();
        layout();
        if (reveal && focus >= 0)
            ensure(focus);
        schedule();
    }
    void openFolder(wstring dir, wstring chosen = {}, bool record = true, bool silent = false) {
        if (dir.empty())
            return;
        dir = clean(dir);
        bool changed = !samePath(path, dir);
        bool restoreResolution = false, returning = false;
        if (changed && !path.empty() && !loading && error.empty()) {
            if (locations.size() >= 256)
                locations.erase(locations.begin());
            locations[lowercase(path)] = {
                offset, focus >= 0 ? items[focus].file.path : L"", details, order, descending, sortResolution};
        }
        if (record && changed) {
            history.resize(position + 1);
            history.push_back(dir);
            ++position;
        }
        if (changed) {
            offset = 0;
            searchOpen = false;
            auto saved = locations.find(lowercase(dir));
            if (saved != locations.end()) {
                auto &state = saved->second;
                returning = chosen.empty() || samePath(state.selected, chosen);
                offset = state.offset;
                if (chosen.empty())
                    chosen = state.selected;
                details = state.details;
                order = state.order;
                descending = state.descending;
                restoreResolution = state.byResolution;
                viewer.setOrder(order, descending);
            }
            info.clear();
            query.clear();
            SetWindowTextW(search, L"");
            KillTimer(win, 2);
        }
        cancelAnalysis();
        duplicatesOnly = false;
        matches = {};
        bool keepResolution = restoreResolution || (sortResolution && !changed);
        sortResolution = false;
        path = dir;
        remote = path.starts_with(Network::root) ||
                 (path.size() >= 3 && path[1] == L':' && remoteDrives.contains(path.substr(0, 3)));
        if (!silent)
            editingAddress = false;
        networkNote.clear();
        listedOrder = order;
        listedDesc = descending;
        refreshPending = false;
        KillTimer(win, 1);
        if (!silent) {
            SetWindowTextW(address, path.c_str());
            SetWindowTextW(win, (L"Photovisio   •   " + path).c_str());
            SetFocus(win);
            cancelRename();
            syncTree();
        }
        if (changed || !watching) {
            watchFolder();
            watching = true;
        }
        if (changed) {
            catalog.clear();
            items.clear();
            selection.clear();
            focus = anchor = -1;
            folders = videos = others = 0;
        }
        lastClickedItem = pressed = hover = -1;
        error.clear();
        loading = true;
        layout();
        pending.clear();
        metaPending.clear();
        if (changed)
            previews.clear();
        ++inbox->generation;
        unsigned request = ++scanId;
        repaint();
        if (dir == Network::root) {
            // Known hosts remain usable while Windows discovers additional computers.
            loading = false;
            expandNetwork(network, dir);
            showComputers(chosen);
            return;
        }
        background([this, q = inbox, dir, request, chosen, sortBy = order, desc = descending,
                    watch = inbox->watcher.load(), silent, keepResolution, returning] {
            DWORD err;
            auto cancelled = [&] { return watch != q->watcher; };
            auto list = Network::container(dir) ? Network::list(dir, err, cancelled)
                                                : listFolder(dir, false, err, cancelled, 0, true);
            if (watch != q->watcher)
                return;
            auto byName = [](const Entry &a, const Entry &b) {
                return StrCmpLogicalW(a.file.path.c_str(), b.file.path.c_str()) < 0;
            };
            auto middle = stable_partition(list.begin(), list.end(), [](auto &e) { return e.folder; });
            stable_sort(list.begin(), middle, byName);
            stable_sort(middle, list.end(), byName);
            if (sortBy == SortOrder::Random) {
                mt19937 rng(random_device{}());
                shuffle(middle, list.end(), rng);
            } else {
                if (sortBy != SortOrder::Name)
                    stable_sort(middle, list.end(), [&](auto &a, auto &b) {
                        auto value = [&](auto &e) {
                            return sortBy == SortOrder::Created    ? e.file.created
                                   : sortBy == SortOrder::Modified ? e.file.modified
                                                                   : e.file.size;
                        };
                        return value(a) < value(b);
                    });
                if (desc)
                    reverse(middle, list.end());
            }
            q->post([this, request, chosen, err, silent, keepResolution, returning, list = move(list)]() mutable {
                if (request != scanId)
                    return;
                loading = false;
                if (err) {
                    watching = false;
                    error = tr(L"Dossier inaccessible. Vérifiez le chemin ou la connexion.",
                               L"Folder unavailable. Check your path or connection.");
                }
                if (Network::container(path)) {
                    auto branch = TreeView_GetSelection(tree);
                    if (nodes.contains(branch) && samePath(nodes.at(branch), path)) {
                        fillNetwork(branch, list);
                        // Include known computers and explicitly opened shares even when discovery is unavailable.
                        list.clear();
                        for (auto id = TreeView_GetChild(tree, branch); id; id = TreeView_GetNextSibling(tree, id))
                            if (nodes.contains(id))
                                list.push_back({{nodes.at(id)}, true});
                    }
                    if (list.empty())
                        error = path == Network::root
                                    ? tr(L"Aucun PC détecté. Utilisez Ctrl+L pour saisir un nom.",
                                         L"No computers detected. Use Ctrl+L to enter a name.")
                                    : tr(L"Aucun partage visible. Saisissez son chemin complet avec Ctrl+L.",
                                         L"No shares visible. Enter a full share path with Ctrl+L.");
                    else
                        error.clear();
                } else if (!err) {
                    updateChildren(list, !silent && Network::share(path));
                    if (lastFolder != path) {
                        lastFolder = path;
                        if (lastStartup)
                            prefs.put(L"LastFolder", path);
                    }
                }
                if (!err || (Network::container(path) && !list.empty()))
                    rememberHost(path);
                if (viewer.window() && !catalog.empty()) {
                    unordered_map<wstring_view, const FileEntry *> fresh;
                    for (auto &e : list)
                        if (!e.folder && !e.other)
                            fresh.emplace(e.file.path, &e.file);
                    for (auto &e : catalog) {
                        if (e.folder || e.other)
                            continue;
                        auto it = fresh.find(e.file.path);
                        if (it == fresh.end() || it->second->modified != e.file.modified ||
                            it->second->created != e.file.created || it->second->size != e.file.size)
                            viewer.invalidateFile(e.file.path);
                    }
                }
                info.clear();
                catalog = move(list);
                reloadView(chosen, !silent && !returning);
                if (keepResolution && !err)
                    sortByResolution();
                if (refreshPending)
                    SetTimer(win, 1, 400, nullptr);
            });
        });
    }
    void metadata(int i, bool showInfo = false) {
        if (i < 0 || i >= count() || items[i].folder || items[i].other)
            return;
        auto &e = items[i];
        if (info.contains(e.file.path)) {
            if (showInfo) {
                auto &d = info.at(e.file.path);
                auto text =
                    leaf(e.file.path) + L"\n" + d.resolution() + L"   " + d.duration() + L"\n\n" +
                    (d.exif.empty() ? tr(L"Aucune donnée EXIF disponible.", L"No EXIF data available.") : d.exif);
                MessageBoxW(win, text.c_str(), L"Photovisio  •  EXIF", MB_OK);
            }
            return;
        }
        if (!showInfo && (metaPending.contains(i) || (remote && (!metaPending.empty() || !pending.empty()))))
            return;
        metaPending.insert(i);
        background([this, q = inbox, g = inbox->generation.load(), item = e, i, showInfo] {
            if (g != q->generation)
                return;
            auto data = Catalog::inspect(item);
            q->post([this, q, g, i, showInfo, data = move(data)]() mutable {
                if (g != q->generation)
                    return;
                metaPending.erase(i);
                info[items[i].file.path] = move(data);
                auto r = rect(i);
                InvalidateRect(win, &r, FALSE);
                if (remote)
                    repaint();
                if (showInfo)
                    metadata(i, true);
                schedule();
            });
        });
    }
    void sortByResolution() {
        if (loading)
            return;
        cancelAnalysis();
        resolving = true;
        repaint();
        auto token = inbox->jobs.load();
        background([this, q = inbox, token, results = info, list = catalog, desc = descending]() mutable {
            for (auto &e : list) {
                if (token != q->jobs)
                    return;
                if (!e.folder && !e.other && !results.contains(e.file.path))
                    results[e.file.path] = Catalog::inspect(e);
            }
            Catalog::orderByDimensions(list, results, desc);
            q->post([this, token, results = move(results), list = move(list)]() mutable {
                if (token != inbox->jobs)
                    return;
                resolving = false;
                sortResolution = true;
                listedDesc = descending;
                info = move(results);
                catalog = move(list);
                reloadView({}, true);
            });
        });
    }
    void findDuplicates() {
        if (scanning || duplicatesOnly) {
            cancelAnalysis();
            duplicatesOnly = false;
            matches = {};
            reloadView();
            return;
        }
        if (loading)
            return;
        cancelAnalysis();
        scanning = true;
        repaint();
        background([this, q = inbox, token = inbox->jobs.load(), list = items] {
            auto results = Catalog::duplicates(list, [&] { return token != q->jobs; });
            q->post([this, token, results = move(results)]() mutable {
                if (token != inbox->jobs)
                    return;
                scanning = false;
                matches = move(results);
                duplicatesOnly = true;
                offset = 0;
                reloadView();
            });
        });
    }
    void show(wstring dir, const wstring &selected = {}) {
        bool reuse = win && !loading && samePath(path, dir) && !selected.empty() && order == listedOrder &&
                     descending == listedDesc;
        if (!win) {
            WNDCLASSEXW wc{sizeof(wc)};
            wc.style = CS_DBLCLKS;
            wc.hInstance = instance;
            wc.lpfnWndProc = proc;
            wc.lpszClassName = L"PhotovisioExplorer";
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
            wc.hIconSm = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                                       GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                                       LR_SHARED));
            RegisterClassExW(&wc);
            if (!CreateWindowExW(0, wc.lpszClassName, L"Photovisio",
                                 WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_VSCROLL, CW_USEDEFAULT, CW_USEDEFAULT,
                                 CW_USEDEFAULT, CW_USEDEFAULT, nullptr, nullptr, instance, this)) {
                PostQuitMessage(1);
                return;
            }
            RECT r{prefs.number(L"X", 0), prefs.number(L"Y", 0), 0, 0};
            int w = prefs.number(L"W", 0), h = prefs.number(L"H", 0);
            r.right = r.left + w;
            r.bottom = r.top + h;
            if (w > 480 && h > 280 && MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) {
                WINDOWPLACEMENT wp{sizeof(wp)};
                GetWindowPlacement(win, &wp);
                wp.rcNormalPosition = r;
                wp.showCmd = SW_HIDE;
                SetWindowPlacement(win, &wp);
            }
            showMax = prefs.number(L"Max", 0) != 0;
        }
        ShowWindow(win, showMax || IsZoomed(win) ? SW_SHOWMAXIMIZED : SW_SHOW);
        showMax = false;
        SetForegroundWindow(win);
        if (!selected.empty() && !samePath(path, dir) && filter != Catalog::Filter::Media &&
            filter != Catalog::Filter::All)
            filter = Catalog::Filter::Media;
        if (reuse && !viewer.folderChanged() && !refreshPending) {
            for (int i = folders; i < count(); i++)
                if (samePath(items[i].file.path, selected)) {
                    SetFocus(win);
                    select(i);
                    schedule();
                    repaint();
                    return;
                }
        }
        openFolder(dir, selected);
    }
    void open(int index) {
        if (index < 0 || index >= count())
            return;
        auto &item = items[index];
        if (item.folder) {
            openFolder(item.file.path);
            return;
        }
        if (item.other) {
            Files::perform(win, Files::Reveal, path, {item.file.path});
            return;
        }
        if (!viewer.window() && !viewer.create())
            return;
        vector<FileEntry> files;
        files.reserve(count() - folders);
        for (int i = folders; i < count(); ++i)
            if (!items[i].other)
                files.push_back(items[i].file);
        ++inbox->generation;
        pending.clear();
        metaPending.clear();
        savePlacement();
        viewer.beginViewing(MonitorFromWindow(win, MONITOR_DEFAULTTONEAREST));
        viewer.browse(move(files), item.file.path, order, descending,
                      filter != Catalog::Filter::Videos, filter != Catalog::Filter::Photos);
        ShowWindow(win, SW_HIDE);
    }
    void layout() {
        RECT client;
        GetClientRect(win, &client);
        width = client.right;
        height = client.bottom;
        headerY = px(38);
        top = headerY + (details ? px(26) : 0);
        statusY = height - px(24);
        bottom = statusY;
        left = !sidebar ? 0 : clamp(px(split), px(125), max(px(125), width - px(310)));
        int barHeight = GetSystemMetricsForDpi(SM_CYHSCROLL, dpi);
        bool showScroll = details && columnX(5) + xScroll > width;
        if (showScroll) {
            bottom -= barHeight;
            MoveWindow(horizontal, left, bottom, width - left, barHeight, TRUE);
            SCROLLINFO si{
                sizeof(si), SIF_RANGE | SIF_PAGE | SIF_POS, 0, columnX(5) + xScroll - left - 1, UINT(width - left),
                xScroll};
            SetScrollInfo(horizontal, SB_CTL, &si, TRUE);
            xScroll = GetScrollPos(horizontal, SB_CTL);
        } else
            xScroll = 0;
        ShowWindow(horizontal, showScroll ? SW_SHOW : SW_HIDE);
        int pinsHeight = min(px(22) * (1 + int(favorites.size())) + px(2), max(px(24), (bottom - top) / 3));
        if (sidebar) {
            MoveWindow(pinnedTree, px(3), headerY + px(3), left - px(6), pinsHeight, TRUE);
            MoveWindow(tree, px(3), headerY + px(8) + pinsHeight, left - px(6),
                       max(0, statusY - headerY - px(10) - pinsHeight), TRUE);
        }
        for (auto control : {tree, pinnedTree})
            ShowWindow(control, sidebar ? SW_SHOWNA : SW_HIDE);
        buttons.clear();
        bool compact = width < px(860);
        int x = px(4);
        for (int id : {Back, Forward, Parent, Choose, Sidebar}) {
            if (compact && (id == Choose || id == Sidebar))
                continue;
            buttons[id] = {x, px(6), x + px(26), px(32)};
            x += px(28);
        }
        int right = width - px(5);
        auto tool = [&](int id, int size = 26) {
            buttons[id] = {right - px(size), px(6), right, px(32)};
            right -= px(size + 2);
        };
        tool(compact ? More : Options);
        tool(DetailsView);
        tool(Grid);
        right -= px(4);
        tool(Sort, compact ? 26 : 62);
        tool(FilterMenu, compact ? 26 : 132);
        if (scanning || duplicatesOnly)
            tool(Duplicates);
        right -= px(3);
        if (searchOpen) {
            int span = clamp(width / 5, px(138), px(250));
            searchBox = {right - span, px(5), right, px(33)};
            buttons[ClearSearch] = {right - px(24), px(7), right - px(2), px(31)};
            MoveWindow(search, searchBox.left + px(8), px(11), span - px(34), px(18), TRUE);
            right = searchBox.left - px(5);
        } else
            tool(ShowSearch);
        ShowWindow(search, searchOpen ? SW_SHOWNA : SW_HIDE);
        addressBox = {x + px(4), px(5), right - px(3), px(33)};
        buttons[Favorite] = {addressBox.right - px(27), px(7), addressBox.right - px(2), px(31)};
        MoveWindow(address, addressBox.left + px(7), px(11), max(1, int(addressBox.right - addressBox.left) - px(36)),
                   px(18), TRUE);
        ShowWindow(address, editingAddress ? SW_SHOWNA : SW_HIDE);
        if (!details) {
            buttons[Smaller] = {width - px(118), bottom + 1, width - px(94), height - 1};
            buttons[Larger] = {width - px(32), bottom + 1, width - px(8), height - 1};
        }
        int room = max(1, width - left - px(20));
        cols = max(1, room / px(side));
        cell = room / cols;
        row = px(side * 3 / 4 + (names ? 42 : 18));
        if (details) {
            cols = 1;
            cell = room;
            row = px(24);
        }
        scroll(offset);
    }
    RECT rect(int i) const {
        if (details) {
            int y = top + i * row - offset;
            return {left, y, width, y + row};
        }
        int x = left + px(10) + (i % cols) * cell, y = top + px(10) + (i / cols) * row - offset;
        return {x + px(3), y + px(3), x + cell - px(3), y + row - px(3)};
    }
    int hit(POINT p) const {
        if (details) {
            if (p.y < top || p.y >= bottom || p.x < left || p.x >= columnX(5))
                return -1;
            int index = (p.y - top + offset) / row;
            return index < count() ? index : -1;
        }
        if (p.y < top || p.y >= bottom || p.x < left + px(10))
            return -1;
        int i = ((p.y - top - px(10) + offset) / row) * cols + (p.x - left - px(10)) / cell;
        if (i < 0 || i >= count())
            return -1;
        auto box = rect(i);
        return PtInRect(&box, p) ? i : -1;
    }
    void scroll(int y) {
        int total = ((count() + cols - 1) / cols) * row + (details ? 0 : px(20));
        int page = max(1, bottom - top);
        if (!loading)
            offset = clamp(y, 0, max(0, total - page));
        SCROLLINFO si{sizeof(si), SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL, 0, total - 1, UINT(page),
                      offset};
        SetScrollInfo(win, SB_VERT, &si, TRUE);
        repaint();
        schedule();
    }
    void ensure(int i) {
        auto r = rect(i);
        if (r.top < top)
            scroll(offset + r.top - top - px(6));
        else if (r.bottom > bottom)
            scroll(offset + r.bottom - bottom + px(6));
        else
            repaint();
    }

    void schedule() {
        if (loading || !count() || !IsWindowVisible(win) || Network::container(path) ||
            (remote && (resolving || scanning || (!details && !metaPending.empty()))))
            return;
        int start = max(0, (offset - px(10)) / row) * cols;
        int end = min(count(), ((offset + bottom - top + (details ? 0 : px(10)) + row - 1) / row) * cols);
        size_t limit = remote ? 1 : 2;
        if (details) {
            for (int i = start; i < end && metaPending.size() < limit; ++i)
                metadata(i);
            return;
        }
        erase_if(previews, [&](auto &p) { return p.first < start - cols || p.first >= end + cols; });
        for (int i = start; i < end && pending.size() < limit; ++i) {
            if ((remote && items[i].folder) || items[i].other || previews.contains(i) || pending.contains(i))
                continue;
            pending.insert(i);
            background([this, q = inbox, gen = inbox->generation.load(), item = items[i], i] {
                auto pixels = thumbnails(item, [&] { return gen != q->generation; });
                if (gen != q->generation)
                    return;
                q->post([this, i, gen, pixels = move(pixels)]() mutable {
                    if (gen != inbox->generation)
                        return;
                    pending.erase(i);
                    previews[i] = move(pixels);
                    auto r = rect(i);
                    InvalidateRect(win, &r, FALSE);
                    if (remote)
                        repaint();
                    schedule();
                });
            });
        }
    }

    void paint() {
        PAINTSTRUCT ps{};
        HDC out = BeginPaint(win, &ps);
        // A decoded thumbnail normally invalidates only one cell, even on a 4K monitor.
        const RECT &area = ps.rcPaint;
        int w = area.right - area.left, h = area.bottom - area.top;
        if (w <= 0 || h <= 0) {
            EndPaint(win, &ps);
            return;
        }
        HDC dc = CreateCompatibleDC(out);
        auto bmp = CreateCompatibleBitmap(out, w, h);
        auto old = SelectObject(dc, bmp);
        SetViewportOrgEx(dc, -area.left, -area.top, nullptr);
        SetBkMode(dc, TRANSPARENT);
        SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, nullptr);
        auto box = [&](RECT r, COLORREF c, int radius = 0) {
            SetDCBrushColor(dc, c);
            auto brush = GetStockObject(DC_BRUSH);
            if (!radius)
                FillRect(dc, &r, HBRUSH(brush));
            else {
                SelectObject(dc, GetStockObject(NULL_PEN));
                SelectObject(dc, brush);
                RoundRect(dc, r.left, r.top, r.right + 1, r.bottom + 1, px(radius), px(radius));
            }
        };
        auto text = [&](RECT r, const wstring &value, COLORREF color, HFONT face, int align = DT_CENTER) {
            SelectObject(dc, face);
            SetTextColor(dc, color);
            DrawTextW(dc, value.c_str(), -1, &r, DT_NOPREFIX | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | align);
        };
        box({0, 0, width, height}, panel);
        box({0, headerY - 1, width, statusY + 1}, line);
        if (sidebar)
            box({0, headerY, left - 1, statusY}, panel);
        box({left, top, width, bottom}, bg);
        auto editFrame = [&](RECT r, bool focused) {
            box(r, focused ? accent : line, 9);
            InflateRect(&r, -1, -1);
            box(r, input, 8);
        };
        editFrame(addressBox, editingAddress);
        if (searchOpen)
            editFrame(searchBox, GetFocus() == search);
        crumbs.clear();
        if (!editingAddress) {
            auto paths = Network::ancestors(path);
            vector<pair<wstring, int>> labels;
            SelectObject(dc, font);
            int room = addressBox.right - addressBox.left - px(60);
            int total = 0;
            for (auto &dir : paths) {
                wstring label = dir == Network::root       ? tr(L"Réseau", L"Network")
                                : driveNames.contains(dir) ? driveNames.at(dir)
                                                           : leaf(dir);
                if (label.empty())
                    label = dir;
                SIZE size{};
                GetTextExtentPoint32W(dc, label.c_str(), int(label.size()), &size);
                labels.emplace_back(label, int(size.cx) + px(12));
                total += labels.back().second + px(10);
            }
            int x = addressBox.left + px(4);
            size_t start = 0;
            while (start + 1 < labels.size() && total > room) {
                total -= labels[start++].second + px(10);
            }
            if (start) {
                text({x, px(5), x + px(20), px(33)}, L"…", muted, font);
                x += px(20);
            }
            for (size_t i = start; i < labels.size(); ++i) {
                auto &[label, w] = labels[i];
                RECT r{x, px(8), min<LONG>(x + w, addressBox.right - px(48)), px(30)};
                if (r.right <= r.left)
                    break;
                crumbs.emplace_back(r, paths[i]);
                if (hotCrumb == int(i - start))
                    box(r, over, 5);
                text(r, label, i + 1 == labels.size() ? fg : muted, font);
                x = r.right;
                if (i + 1 < labels.size()) {
                    text({x, px(6), x + px(10), px(32)}, L"›", muted, bold);
                    x += px(10);
                }
            }
        }
        for (auto [id, r] : buttons) {
            bool active = (id == Grid && !details) || (id == DetailsView && details) || id == Duplicates ||
                          (id == FilterMenu && filter != Catalog::Filter::Media);
            if (active)
                box(r, highlight, 7);
            bool enabled = (id != Back || position > 0) && (id != Forward || position + 1 < int(history.size()));
            if (id == hot && enabled && !active)
                box(r, over, 7);
            const wchar_t *glyph = L"";
            COLORREF c = active ? accent : enabled ? fg : muted;
            switch (id) {
            case ShowSearch:
                glyph = L"\xE721";
                break;
            case Sidebar:
                glyph = L"\xE700";
                break;
            case More:
                glyph = L"\xE712";
                break;
            case FilterMenu:
                if (width >= px(860)) {
                    text(r, wstring(filterName(int(filter))) + L"   ▾", c, font);
                    continue;
                }
                glyph = L"\xE71C";
                break;
            case Duplicates:
                glyph = L"\xE711";
                break;
            case Grid:
                glyph = L"\xE80A";
                break;
            case DetailsView:
                glyph = L"\xE8FD";
                break;
            case ClearSearch:
                glyph = L"\xE711";
                break;
            case Back:
                glyph = L"\xE72B";
                break;
            case Forward:
                glyph = L"\xE72A";
                break;
            case Parent:
                glyph = L"\xE74A";
                break;
            case Choose:
                glyph = L"\xE838";
                break;
            case Options:
                glyph = L"\xE713";
                break;
            case Favorite:
                glyph = pinned(path) ? L"\xE735" : L"\xE734";
                if (pinned(path))
                    c = RGB(223, 156, 22);
                break;
            case Sort:
                if (width >= px(860)) {
                    text({r.left + px(21), r.top, r.right, r.bottom}, tr(L"Tri ▾", L"Sort ▾"), fg, font);
                    r.right = r.left + px(23);
                }
                glyph = L"\xE8CB";
                break;
            case Smaller:
                glyph = L"\xE738";
                break;
            case Larger:
                glyph = L"\xE710";
                break;
            }
            text(r, glyph, c, icons);
        }
        if (!details)
            text({width - px(94), bottom, width - px(32), height}, to_wstring(side) + L" px", muted, font);
        auto number = [](int n, const wchar_t *name) { return to_wstring(n) + L" " + name + (n == 1 ? L"" : L"s"); };
        wstring status = number(folders, tr(L"dossier", L"folder")) + L"     •     " +
                         number(count() - folders - videos - others, L"photo") + L"     •     " +
                         number(videos, tr(L"vidéo", L"video"));
        if (others)
            status += L"   •   " + number(others, tr(L"autre", L"other"));
        if (duplicatesOnly)
            status = number(matches.groups, tr(L"groupe", L"group")) + L"   •   " +
                     number(count(), tr(L"fichier", L"file")) +
                     (matches.skipped ? L"   •   " + to_wstring(matches.skipped) + tr(L" non vérifiés", L" unchecked")
                                      : L"");
        if (selection.size())
            status += L"      |      " + (french ? number(int(selection.size()), L"sélectionné")
                                                 : to_wstring(selection.size()) + L" selected");
        if (selection.size()) {
            uint64_t bytes = 0;
            for (int i : selection)
                bytes += items[i].file.size;
            status += L"   •   " + Catalog::size(bytes);
        }
        if (!networkJobs.empty())
            status = tr(L"Recherche sur le réseau…", L"Looking for network folders…");
        else if (!networkNote.empty())
            status = networkNote;
        else if (remote && !loading && (!pending.empty() || !metaPending.empty()))
            status += tr(L"    •    Chargement…", L"    •    Loading…");
        if (scanning)
            status = tr(L"Comparaison des fichiers…", L"Comparing files…");
        if (resolving)
            status = tr(L"Lecture des dimensions…", L"Reading dimensions…");
        if (dragEffect)
            status = (dragEffect & DROPEFFECT_MOVE ? tr(L"Déplacer vers ", L"Move to ")
                                                   : tr(L"Copier vers ", L"Copy to ")) +
                     highlightPath;
        text({px(17), statusY, width - px(details ? 12 : 148), height},
             loading ? tr(L"Chargement…", L"Loading…") : status, muted, font, DT_LEFT);
        if (details) {
            IntersectClipRect(dc, left, headerY, width, bottom);
            box({left, headerY, width, top - 1}, panel);
            for (int i = 0; i < 5; i++) {
                RECT r{columnX(i) + px(12), headerY, columnX(i + 1) - px(6), top};
                auto title = wstring(column(i)) + (sortedIndex() == i ? (descending ? L"   ▾" : L"   ▴") : L"");
                text(r, title, sortedIndex() == i ? accent : fg, bold, DT_LEFT);
                box({columnX(i + 1) - 1, headerY + px(6), columnX(i + 1), top - px(6)}, line);
            }
        }
        IntersectClipRect(dc, left, top, width, bottom);
        if (!count())
            text({left + px(10), top, width - px(10), bottom},
                 loading         ? tr(L"Chargement…", L"Loading…")
                 : error.empty() ? (duplicatesOnly ? tr(L"Aucun doublon détecté", L"No duplicates found")
                                                   : tr(L"Aucun élément à afficher", L"No matching items"))
                                 : error,
                 muted, font);
        auto image = [&](const Tile &tile, RECT r) {
            double ratio = min(double(r.right - r.left) / tile.width, double(r.bottom - r.top) / tile.height);
            int w = max(1, int(tile.width * ratio)), h = max(1, int(tile.height * ratio));
            BITMAPINFO b{};
            auto &info = b.bmiHeader;
            info.biSize = sizeof(info);
            info.biWidth = tile.width;
            info.biHeight = -tile.height;
            info.biPlanes = 1;
            info.biBitCount = 32;
            StretchDIBits(dc, (r.left + r.right - w) / 2, (r.top + r.bottom - h) / 2, w, h, 0, 0, tile.width,
                          tile.height, tile.bgra.data(), &b, DIB_RGB_COLORS, SRCCOPY);
        };
        for (int i = max(0, (offset - px(10)) / row) * cols; i < count(); ++i) {
            auto r = rect(i);
            if (r.top >= bottom)
                break;
            RECT invalid;
            if (!IntersectRect(&invalid, &r, &ps.rcPaint))
                continue;
            bool selected = selection.contains(i) || dropIndex == i;
            auto &e = items[i];
            wstring label = leaf(e.file.path);
            if (duplicatesOnly)
                label = L"[" + to_wstring(matches.group.at(e.file.path)) + L"]  " + label;
            if (details) {
                if (selected || hover == i)
                    box(r, selected ? highlight : over);
                if (selected)
                    box({left, r.top + px(4), left + px(3), r.bottom - px(4)}, accent, 4);
                auto found = info.find(e.file.path);
                wstring res = e.folder || e.other ? L"" : found == info.end() ? L"…" : found->second.resolution();
                wstring values[] = {label, e.folder ? L"" : Catalog::size(e.file.size), Catalog::date(e.file.created),
                                    Catalog::date(e.file.modified), res};
                text({columnX(0) + px(4), r.top, columnX(0) + px(35), r.bottom},
                     e.folder  ? L"\xE8B7"
                     : e.other ? L"\xE8A5"
                     : e.video ? L"\xE714"
                               : L"\xEB9F",
                     e.folder  ? RGB(223, 163, 50)
                     : e.video ? RGB(165, 129, 223)
                     : e.other ? muted
                               : accent,
                     icons);
                for (int c = 0; c < 5; c++) {
                    RECT area{columnX(c) + px(c ? 12 : 37), r.top, columnX(c + 1) - px(10), r.bottom};
                    text(area, values[c], c ? muted : fg, !c && e.folder ? bold : font, c == 1 ? DT_RIGHT : DT_LEFT);
                }
                continue;
            }
            if (selected || hover == i)
                box(r, selected ? highlight : over, 12);
            if (selected)
                box({r.left, r.top + px(12), r.left + px(3), r.bottom - px(12)}, accent, 3);
            InflateRect(&r, -px(8), -px(7));
            if (names || e.folder || e.other || duplicatesOnly) {
                text({r.left, r.bottom - px(21), r.right, r.bottom}, label, selected ? accent : fg,
                     e.folder ? bold : font);
                r.bottom -= px(26);
            }
            auto it = previews.find(i);
            if (e.other) {
                box(r, panel, 9);
                text(r, L"\xE8A5  " + Navigator::extensionOf(e.file.path), muted, bold);
            } else if (e.folder) {
                box({r.left, r.top, r.left + (r.right - r.left) * 4 / 10, r.top + px(16)}, RGB(223, 162, 52), 9);
                r.top += px(7);
                box(r, RGB(244, 190, 83), 11);
                InflateRect(&r, -px(5), -px(5));
                if (it != previews.end() && it->second.size()) {
                    box(r, RGB(45, 46, 49), 6);
                    int x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2, j = 0;
                    for (auto &tile : it->second) {
                        RECT part = {j % 2 ? x : r.left, j >= 2 ? y : r.top, j % 2 ? r.right : x,
                                     j >= 2 ? r.bottom : y};
                        InflateRect(&part, -1, -1);
                        image(tile, it->second.size() == 1 ? r : part);
                        ++j;
                    }
                }
            } else {
                if (it != previews.end() && !it->second.empty())
                    image(it->second.front(), r);
                else {
                    box(r, panel, 9);
                    text(r, it == previews.end() ? L"…" : Navigator::extensionOf(e.file.path), muted, font);
                }
                if (e.video) {
                    int sec = it == previews.end() || it->second.empty() ? 0 : it->second[0].seconds;
                    wstring label = L"▶";
                    if (sec)
                        label += L"  " + to_wstring(sec / 60) + (sec % 60 < 10 ? L":0" : L":") + to_wstring(sec % 60);
                    RECT tag{r.right - px(sec ? 80 : 26), r.bottom - px(23), r.right, r.bottom};
                    box(tag, RGB(20, 21, 25), 8);
                    text(tag, label, RGB(255, 255, 255), bold);
                }
            }
        }
        if (rubber) {
            SetDCBrushColor(dc, accent);
            FrameRect(dc, &marquee, HBRUSH(GetStockObject(DC_BRUSH)));
        }
        BitBlt(out, area.left, area.top, w, h, dc, area.left, area.top, SRCCOPY);
        SelectObject(dc, old);
        DeleteObject(bmp);
        DeleteDC(dc);
        EndPaint(win, &ps);
    }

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
    void action(int id) {
        auto current = focus >= 0 ? items[focus].file.path : L"";
        if (Network::container(path) &&
            ((id >= Files::Copy && id <= Files::Drag) || id == NewFolder || id == BatchRename))
            return;
        if (id >= Files::Copy && id <= Files::Drag) {
            vector<wstring> files;
            for (int i : selection)
                files.push_back(items[i].file.path);
            if (id == Files::Rename && selection.size() > 1) {
                action(BatchRename);
                return;
            }
            if (id == Files::Rename && selection.size() == 1) {
                int i = *selection.begin();
                ensure(i);
                auto r = rect(i);
                if (details) {
                    xScroll = 0;
                    layout();
                    r.right = min<LONG>(width, columnX(1));
                    r.left += px(30);
                }
                renamePath = files.front();
                auto name = leaf(renamePath);
                SetWindowTextW(rename, name.c_str());
                SetWindowPos(rename, HWND_TOP, r.left, r.bottom - px(23), r.right - r.left, px(23), SWP_SHOWWINDOW);
                SetFocus(rename);
                SendMessageW(rename, EM_SETSEL, 0, items[i].folder ? -1 : name.find_last_of(L'.'));
                return;
            }
            if (id == Files::Rename)
                return;
            if (id == Files::Paste || id == Files::Recycle || id == Files::Drag)
                undo.useShell();
            Files::perform(win, Files::Action(id), path, files, {}, &undo);
            if (id == Files::Recycle || id == Files::Permanent || id == Files::Drag || id == Files::Paste) {
                openFolder(path);
                SetTimer(win, 1, 850, nullptr);
            }
            return;
        }
        switch (id) {
        case Grid:
        case DetailsView: {
            bool next = id == DetailsView;
            if (details == next)
                break;
            int first = max(0, (offset - px(10)) / row) * cols;
            if (focus >= 0) {
                auto r = rect(focus);
                if (r.bottom >= top && r.top < bottom)
                    first = focus;
            }
            details = next;
            prefs.put(L"Details", to_wstring(details));
            ++inbox->generation;
            pending.clear();
            metaPending.clear();
            previews.clear();
            lastClickedItem = hover = -1;
            layout();
            scroll(first / cols * row);
            if (focus == first && first < count())
                ensure(first);
            break;
        }
        case ShowSearch:
            searchOpen = true;
            layout();
            SetFocus(search);
            SendMessageW(search, EM_SETSEL, 0, -1);
            break;
        case Sidebar:
            sidebar = !sidebar;
            prefs.put(L"Sidebar", to_wstring(sidebar));
            SetFocus(win);
            layout();
            if (focus >= 0)
                ensure(focus);
            break;
        case AddHost:
            editAddress(true);
            break;
        case LastFolder:
            lastStartup = !lastStartup;
            prefs.put(L"LastStartup", to_wstring(lastStartup));
            if (lastStartup)
                prefs.put(L"LastFolder", lastFolder);
            break;
        case FilterMenu: {
            POINT pos{buttons[id].left, buttons[id].bottom};
            ClientToScreen(win, &pos);
            menu(id, pos);
            break;
        }
        case ShowMedia:
        case ShowPhotos:
        case ShowVideos:
        case ShowAll:
            filter = Catalog::Filter(id - ShowMedia);
            prefs.put(L"Filter", to_wstring(int(filter)));
            cancelAnalysis();
            duplicatesOnly = false;
            matches = {};
            offset = 0;
            reloadView({}, true);
            break;
        case ClearSearch:
            SetWindowTextW(search, L"");
            SetFocus(win);
            searchOpen = false;
            layout();
            break;
        case Duplicates:
            findDuplicates();
            break;
        case Metadata:
            metadata(focus, true);
            break;
        case NewFolder: {
            auto target = Files::newFolder(win, path);
            if (!target.empty()) {
                undo.rememberFolder(target);
                SetWindowTextW(search, L"");
                KillTimer(win, 2);
                query.clear();
                openFolder(path, target);
            }
            break;
        }
        case Undo:
            if (undo.run(win, path))
                openFolder(path);
            break;
        case BatchRename: {
            vector<wstring> paths;
            for (int i : selection)
                if (!items[i].folder)
                    paths.push_back(items[i].file.path);
            if (paths.size() < 2 || paths.size() != selection.size()) {
                MessageBoxW(win,
                            tr(L"Sélectionnez au moins deux fichiers, sans dossier.",
                               L"Select at least two files without folders."),
                            L"Photovisio", MB_ICONINFORMATION);
                break;
            }
            auto plan = Files::promptNames(win, paths);
            if (!plan.empty())
                renameItems(plan);
            break;
        }
        case SortResolution:
            descending = sortResolution ? !descending : false;
            sortByResolution();
            break;
        case Open:
            open(focus);
            break;
        case Back:
            if (position > 0)
                openFolder(history[--position], {}, false);
            break;
        case Forward:
            if (position + 1 < int(history.size()))
                openFolder(history[++position], {}, false);
            break;
        case Parent:
            openFolder(parent(path), path);
            break;
        case Favorite:
            toggle(path);
            break;
        case Choose:
            openFolder(Files::choose(win));
            break;
        case SetHome:
            if (lastStartup)
                action(LastFolder);
            home = path;
            prefs.put(L"Home", home);
            break;
        case HomeFolder: {
            auto dir = Files::choose(win);
            if (!dir.empty()) {
                if (lastStartup)
                    action(LastFolder);
                home = dir;
                prefs.put(L"Home", home);
                openFolder(home);
            }
            break;
        }
        case Refresh:
            rebuildTree();
            openFolder(path, current);
            break;
        case Names:
            names = !names;
            prefs.put(L"Names", to_wstring(names));
            layout();
            break;
        case Smaller:
        case Larger:
            side = clamp(side + (id == Larger ? 16 : -16), 96, 320);
            prefs.put(L"Tile", to_wstring(side));
            layout();
            if (focus >= 0)
                ensure(focus);
            break;
        case French:
        case English:
            french = id == French;
            prefs.put(L"French", to_wstring(french));
            setHint();
            rebuildTree();
            repaint();
            break;
        case About:
            showPhotovisioAbout(win);
            break;
        case Associations:
            FileTypes::choose(win);
            break;
        case NextSlideFolder:
            viewer.toggleNextFolder();
            break;
        case Interval:
            viewer.setInterval(Ui::interval(win, viewer.interval()));
            break;
        case ExifOptions:
            ExifTool::configure(win);
            break;
        case SortName:
        case SortModified:
        case SortCreated:
        case SortSize:
        case Descending: {
            if (id == Descending && sortResolution) {
                descending = !descending;
                sortByResolution();
                break;
            }
            if (id == Descending)
                descending = !descending;
            else
                order = SortOrder(id - SortName);
            sortResolution = false;
            viewer.setOrder(order, descending);
            auto settings = Settings::load();
            settings.sortOrder = order;
            settings.descending = descending;
            settings.save();
            openFolder(path, {}, false);
            break;
        }
        case Options:
            preferencesWindow();
            break;
        case More:
        case Sort: {
            POINT pos{buttons[id].left, buttons[id].bottom};
            ClientToScreen(win, &pos);
            menu(id, pos);
            break;
        }
        }
    }
    void menu(int kind, POINT pos, wstring dir = {}) {
        HMENU m = CreatePopupMenu();
        MediaTools::Menu tools;
        ExifTool::Menu exif;
        Displays::Menu displays;
        vector<wstring> sendFiles, destinations;
        auto add = [&](int id, const wchar_t *title, bool check = false, bool enabled = true) {
            AppendMenuW(m, MF_STRING | (check ? MF_CHECKED : 0) | (enabled ? 0 : MF_GRAYED), id, title);
        };
        auto sep = [&] { AppendMenuW(m, MF_SEPARATOR, 0, nullptr); };
        if (kind == FilterMenu) {
            for (int i = 0; i < 4; i++)
                add(ShowMedia + i, filterName(i), i == int(filter));
        } else if (kind == More) {
            add(Options,tr(L"Paramètres…",L"Settings…"));
            add(Sidebar, tr(L"Arborescence\tF9", L"Navigation pane\tF9"), sidebar);
            add(Grid, tr(L"Miniatures", L"Thumbnails"), !details);
            add(DetailsView, tr(L"Détails", L"Details"), details);
            add(ShowAll, tr(L"Afficher tous les fichiers", L"Show all files"), filter == Catalog::Filter::All);
            sep();
            add(Duplicates,
                scanning         ? tr(L"Annuler la recherche de doublons", L"Cancel duplicate scan")
                : duplicatesOnly ? tr(L"Fermer les doublons", L"Close duplicate results")
                                 : tr(L"Rechercher les doublons", L"Find duplicates"),
                false, !Network::container(path));
            add(Undo, tr(L"Annuler l’opération\tCtrl+Z", L"Undo operation\tCtrl+Z"));
            sep();
            add(Choose, tr(L"Ouvrir un dossier…\tCtrl+O", L"Open folder…\tCtrl+O"));
            add(AddHost, tr(L"Ajouter un ordinateur au réseau…", L"Add a network computer…"));
            sep();
            add(Refresh, tr(L"Actualiser\tF5", L"Refresh\tF5"));
        } else if (kind == Sort) {
            add(SortName, tr(L"Nom", L"Name"), !sortResolution && order == SortOrder::Name);
            add(SortModified, tr(L"Date de modification", L"Date modified"),
                !sortResolution && order == SortOrder::Modified);
            add(SortCreated, tr(L"Date de création", L"Date created"),
                !sortResolution && order == SortOrder::Created);
            add(SortSize, tr(L"Taille", L"Size"), !sortResolution && order == SortOrder::Size);
            add(SortResolution, column(4), sortResolution);
            sep();
            add(Descending, tr(L"Décroissant", L"Descending"), descending);
        } else {
            if (!dir.empty()) {
                add(Unpin, pinned(dir) ? tr(L"Retirer des favoris", L"Remove from favorites")
                                       : tr(L"Ajouter aux favoris", L"Add to favorites"));
            }
            if (kind != Favorite && Network::container(path)) {
                if (!selection.empty())
                    add(Open, tr(L"Ouvrir", L"Open"));
                add(AddHost, tr(L"Ajouter un ordinateur…", L"Add computer…"));
                add(Refresh, tr(L"Actualiser", L"Refresh"));
            } else if (kind != Favorite) {
                if (selection.size()) {
                    add(Open, tr(L"Ouvrir\tEntrée", L"Open\tEnter"));
                    if (selection.size() == 1) {
                        const auto &item = items[*selection.begin()];
                        if (!item.folder && !item.other)
                            tools.addOpenWith(m, item.file.path, item.video);
                    }
                    vector<wstring> files;
                    for (int i : selection)
                        if (!items[i].folder) files.push_back(items[i].file.path);
                    if (files.size() == selection.size()) {
                        const auto &item = items[*selection.begin()];
                        sendFiles=files;
                        appendSendMenu(m,destinations);
                        exif.append(m, move(files), !item.video && !item.other ? Metadata : 0);
                    }
                    sep();
                    add(Files::Copy, tr(L"Copier\tCtrl+C", L"Copy\tCtrl+C"));
                    add(Files::Cut, tr(L"Couper\tCtrl+X", L"Cut\tCtrl+X"));
                    if (selection.size() == 1) {
                        add(Files::Rename, tr(L"Renommer\tF2", L"Rename\tF2"));
                    } else
                        add(BatchRename, tr(L"Renommer en lot…\tF2", L"Batch rename…\tF2"));
                    add(Files::Recycle, tr(L"Supprimer…\tSuppr", L"Delete…\tDel"));
                    add(Files::Reveal, tr(L"Voir dans l’Explorateur Windows", L"Show in Windows Explorer"));
                    sep();
                }
                add(NewFolder, tr(L"Nouveau dossier…\tCtrl+Maj+N", L"New folder…\tCtrl+Shift+N"));
                add(Undo, tr(L"Annuler l’opération\tCtrl+Z", L"Undo operation\tCtrl+Z"));
                add(Files::Paste, tr(L"Coller\tCtrl+V", L"Paste\tCtrl+V"), false,
                    IsClipboardFormatAvailable(CF_HDROP));
                add(Refresh, tr(L"Actualiser\tF5", L"Refresh\tF5"));
            }
        }
        int id = Ui::popup(win, m, pos.x, pos.y);
        DestroyMenu(m);
        if (id>=12000 && id<16000 && !sendFiles.empty()) {
            auto n=(id-12000)%2000;
            if (size_t(n)<=destinations.size()) sendMedia(win,sendFiles,n?destinations[n-1]:L"",id>=14000);
            return;
        }
        if (id == Metadata && exif.files.size() == 1) {
            // A folder refresh can change focus while the popup is open.
            for (int i = 0; i < count(); ++i)
                if (samePath(items[i].file.path, exif.files.front())) {
                    metadata(i, true);
                    break;
                }
            return;
        }
        if (exif.handle(win, id)) {
            if (exif.ranCommand) {
                for (auto& file : exif.files) viewer.invalidateFile(file);
                // Preserve the selection for the next command when paths are unchanged.
                openFolder(path, {}, false, true);
            }
            return;
        }
        if (displays.select(win, id) || tools.handle(win, id))
            return;
        if (id == Unpin)
            toggle(dir);
        else if (id == ShowAll && kind == More && filter == Catalog::Filter::All)
            action(ShowMedia);
        else if (id)
            action(id);
    }
    bool key(MSG &msg) {
        if (msg.message == WM_XBUTTONUP && win && IsChild(win, msg.hwnd)) {
            action(GET_XBUTTON_WPARAM(msg.wParam) == XBUTTON1 ? Back : Forward);
            return true;
        }
        if (tree && msg.hwnd==tree && (msg.message==WM_KEYDOWN || msg.message==WM_SYSKEYDOWN)) {
            auto nodeId=TreeView_GetSelection(tree);
            int key=int(msg.wParam), cmd=0;
            bool control=GetKeyState(VK_CONTROL)<0, shifted=GetKeyState(VK_SHIFT)<0;
            if (key==VK_F2) cmd=Files::Rename;
            if (key==VK_DELETE) cmd=shifted?Files::Permanent:Files::Recycle;
            if (control && key=='C') cmd=Files::Copy;
            if (control && key=='X') cmd=Files::Cut;
            if (control && key=='V') cmd=Files::Paste;
            if (control && shifted && key=='N') cmd=NewFolder;
            if (msg.message==WM_SYSKEYDOWN && key==VK_RETURN) cmd=Props;
            if (cmd) {
                if (nodes.contains(nodeId) && !(msg.lParam & (1L<<30))) treeAction(cmd,nodes.at(nodeId));
                return true;
            }
        }
        if (msg.message != WM_KEYDOWN || !win || !(msg.hwnd == win || IsChild(win, msg.hwnd)))
            return false;
        int vk = int(msg.wParam);
        bool ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0;
        if (ctrl && vk == VK_OEM_COMMA) {
            preferencesWindow();
            return true;
        }
        if (vk == VK_F9) {
            action(Sidebar);
            return true;
        }
        if (ctrl && vk == 'L') {
            editAddress();
            return true;
        }
        if (ctrl && vk == 'F') {
            action(ShowSearch);
            return true;
        }
        if (msg.hwnd == search) {
            if (ctrl && vk == 'A') {
                SendMessageW(search, EM_SETSEL, 0, -1);
                return true;
            }
            if (vk == VK_ESCAPE || vk == VK_RETURN) {
                if (vk == VK_ESCAPE)
                    action(ClearSearch);
                SetFocus(win);
                return true;
            }
            return false;
        }
        if (msg.hwnd == rename || msg.hwnd == address) {
            if (vk == VK_ESCAPE) {
                cancelRename();
                SetWindowTextW(address, path.c_str());
                SetFocus(win);
                return true;
            }
            if (ctrl && vk == 'A') {
                SendMessageW(msg.hwnd, EM_SETSEL, 0, -1);
                return true;
            }
            if (vk != VK_RETURN)
                return false;
            auto value = content(msg.hwnd);
            if (msg.hwnd == rename) {
                auto source = renamePath;
                cancelRename();
                if (!source.empty() && !value.empty()) {
                    if (value.find_first_of(L"\\/:*?\"<>|") == wstring::npos)
                        renameItems({{source, childPath(path, value)}});
                    else
                        MessageBeep(MB_ICONWARNING);
                }
            } else if (!value.empty()) {
                value = clean(value);
                if (value.starts_with(Network::root) && value.size() > 2) {
                    auto start = value.find_first_not_of(L'\\');
                    value = start == wstring::npos ? Network::root : Network::root + value.substr(start);
                }
                if (Network::container(value)) {
                    SetFocus(win);
                    openFolder(value);
                    return true;
                }
                wchar_t full[32768];
                DWORD n = GetFullPathNameW(value.c_str(), 32768, full, nullptr);
                if (n && n < 32768)
                    openFolder(full);
            }
            SetFocus(win);
            return true;
        }
        if (ctrl && shift && vk == 'N') {
            action(NewFolder);
            return true;
        }
        if (ctrl && vk == 'Z') {
            action(Undo);
            return true;
        }
        if (vk == VK_ESCAPE) {
            if (reordering || rubber) {
                if (rubber)
                    selection = originalSelection;
                ReleaseCapture();
                repaint();
                return true;
            }
            if (scanning || duplicatesOnly) {
                action(Duplicates);
                return true;
            }
            if (resolving) {
                cancelAnalysis();
                repaint();
                return true;
            }
            if (searchOpen || !query.empty()) {
                action(ClearSearch);
                return true;
            }
            if (!(msg.lParam & (1L << 30)))
                SendMessageW(win, WM_CLOSE, 0, 0);
            return true;
        }
        if (ctrl && vk == 'O') {
            action(Choose);
            return true;
        }
        if (ctrl && vk == 'D') {
            action(Favorite);
            return true;
        }
        if (vk == VK_F5) {
            action(Refresh);
            return true;
        }
        if (vk == VK_BACK) {
            action(Parent);
            return true;
        }
        if (msg.hwnd == tree || msg.hwnd == pinnedTree)
            return false;
        if (ctrl)
            switch (vk) {
            case 'A':
                for (int i = 0; i < count(); i++)
                    selection.insert(i);
                if (focus < 0 && count())
                    focus = 0;
                repaint();
                return true;
            case 'C':
                action(Files::Copy);
                return true;
            case 'X':
                action(Files::Cut);
                return true;
            case 'V':
                action(Files::Paste);
                return true;
            }
        int i = max(0, focus);
        switch (vk) {
        case VK_RETURN:
        case VK_SPACE:
        case VK_F11:
            open(focus);
            return true;
        case VK_F2:
            action(Files::Rename);
            return true;
        case VK_DELETE:
            if (!(msg.lParam & (1L << 30)))
                action(shift ? Files::Permanent : Files::Recycle);
            return true;
        case VK_HOME:
            i = 0;
            break;
        case VK_END:
            i = count() - 1;
            break;
        case VK_LEFT:
            --i;
            break;
        case VK_RIGHT:
            ++i;
            break;
        case VK_UP:
            i -= cols;
            break;
        case VK_DOWN:
            i += cols;
            break;
        case VK_PRIOR:
            i -= cols * max(1, (bottom - top) / row);
            break;
        case VK_NEXT:
            i += cols * max(1, (bottom - top) / row);
            break;
        default:
            return false;
        }
        if (count())
            select(clamp(i, 0, count() - 1), ctrl, shift);
        return true;
    }

    static LRESULT CALLBACK proc(HWND hwnd, UINT m, WPARAM wp, LPARAM lp) {
        if (m == WM_NCCREATE) {
            auto *self = static_cast<Browser *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
            self->win = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, LONG_PTR(self));
        }
        auto self = reinterpret_cast<Browser *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        return self ? self->handle(m, wp, lp) : DefWindowProcW(hwnd, m, wp, lp);
    }
    wstring treePath(POINT screen) {
        TVHITTESTINFO hit{};
        hit.pt = screen;
        ScreenToClient(pinnedTree, &hit.pt);
        auto pin = TreeView_HitTest(pinnedTree, &hit);
        if (bookmarks.contains(pin))
            return bookmarks[pin];
        hit.pt = screen;
        ScreenToClient(tree, &hit.pt);
        auto id = TreeView_HitTest(tree, &hit);
        return nodes.contains(id) ? nodes[id] : L"";
    }

    void markNode(HWND target, HTREEITEM item) {
        if (target == hoverTree && item == hoverNode)
            return;
        if (hoverTree)
            TreeView_SelectDropTarget(hoverTree, nullptr);
        hoverNode = item;
        hoverTree = target;
        expandAt = GetTickCount64() + 650;
        if (hoverTree)
            TreeView_SelectDropTarget(hoverTree, hoverNode);
    }
    void clearDrag() {
        KillTimer(win, 3);
        markNode(nullptr, nullptr);
        dropIndex = -1;
        dragEffect = 0;
        highlightPath.clear();
        repaint();
    }
    wstring dropDestination(POINT point) {
        dropIndex = -1;
        for (auto control : {tree, pinnedTree}) {
            if (!sidebar)
                break;
            TVHITTESTINFO t{};
            t.pt = point;
            MapWindowPoints(win, control, &t.pt, 1);
            RECT r;
            GetClientRect(control, &r);
            if (!PtInRect(&r, t.pt))
                continue;
            auto id = TreeView_HitTest(control, &t);
            auto &lookup = control == tree ? nodes : bookmarks;
            if (lookup.contains(id) && !Network::container(lookup.at(id))) {
                markNode(control, id);
                return highlightPath = lookup.at(id);
            }
            markNode(control, nullptr);
            return highlightPath = L"";
        }
        markNode(nullptr, nullptr);
        if (point.x < left || point.x >= width || point.y < top || point.y >= bottom)
            return highlightPath = L"";
        int i = hit(point);
        if (i >= 0 && items[i].folder)
            dropIndex = i;
        auto dest = dropIndex < 0 ? path : items[dropIndex].file.path;
        return highlightPath = Network::container(dest) ? L"" : dest;
    }
    void dragTimer() {
        if (hoverTree) {
            POINT pt = dragPoint;
            MapWindowPoints(win, hoverTree, &pt, 1);
            RECT r;
            GetClientRect(hoverTree, &r);
            if (pt.y < px(18))
                SendMessageW(hoverTree, WM_VSCROLL, SB_LINEUP, 0);
            else if (pt.y > r.bottom - px(18))
                SendMessageW(hoverTree, WM_VSCROLL, SB_LINEDOWN, 0);
            else if (hoverTree == tree && hoverNode && GetTickCount64() >= expandAt) {
                expandAt = ULLONG_MAX;
                TreeView_Expand(tree, hoverNode, TVE_EXPAND);
            }
        } else if (dragPoint.x >= left && dragPoint.y > top && dragPoint.y < bottom) {
            if (dragPoint.y < top + px(26))
                scroll(offset - px(30));
            if (dragPoint.y > bottom - px(26))
                scroll(offset + px(30));
        }
    }
    void movePin() {
        auto pin = dragPin;
        auto destination = hoverTree == pinnedTree && bookmarks.contains(hoverNode) ? bookmarks.at(hoverNode) : L"";
        ReleaseCapture();
        if (destination.empty() || pin == destination)
            return;
        auto a = find(favorites.begin(), favorites.end(), pin),
             b = find(favorites.begin(), favorites.end(), destination);
        if (a == favorites.end() || b == favorites.end())
            return;
        if (a < b)
            rotate(a, a + 1, b + 1);
        else
            rotate(b, a, a + 1);
        savePins();
    }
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
