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
