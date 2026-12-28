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
