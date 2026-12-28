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
