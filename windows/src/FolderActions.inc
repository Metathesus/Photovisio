    static bool mutableDir(const wstring &dir) {
        return !dir.empty() && !Network::container(dir) && !Network::share(dir) && parent(dir)!=dir;
    }
    void treeAction(int id, wstring dir) {
        if (dir.empty() || Network::container(dir)) return;
        bool editable=mutableDir(dir);
        if (id==Open) { openFolder(dir); return; }
        if (id==Unpin) { toggle(dir); return; }
        if (id==CopyPath) {
            if (!OpenClipboard(win)) return;
            size_t bytes=(dir.size()+1)*sizeof(wchar_t);
            auto data=GlobalAlloc(GMEM_MOVEABLE,bytes);
            if (data) {
                if (auto p=GlobalLock(data)) {
                    memcpy(p,dir.c_str(),bytes);
                    GlobalUnlock(data);
                    if (EmptyClipboard() && SetClipboardData(CF_UNICODETEXT,data)) data=nullptr;
                }
                if (data) GlobalFree(data);
            }
            CloseClipboard();
            return;
        }
        if (id==RevealDir || id==Props) {
            SHELLEXECUTEINFOW info{sizeof(info)};
            info.hwnd=win;
            info.lpFile=dir.c_str();
            info.fMask=SEE_MASK_INVOKEIDLIST;
            info.lpVerb=id==Props?L"properties":L"open";
            info.nShow=SW_SHOWNORMAL;
            ShellExecuteExW(&info);
            return;
        }
        wstring next=path, chosen;
        auto within=[&](const wstring &s){
            return samePath(s,dir) || (s.size()>dir.size() && s[dir.size()]==L'\\' &&
                   !_wcsnicmp(s.c_str(),dir.c_str(),dir.size()));
        };
        if (id==NewFolder) {
            chosen=Files::newFolder(win,dir);
            if (chosen.empty()) return;
            undo.rememberFolder(chosen);
            next=dir;
        } else if (id==Files::Paste) {
            Files::perform(win,Files::Paste,dir,{}, {},&undo);
            next=dir;
        } else if (!editable) return;
        else if (id==Files::Copy || id==Files::Cut) {
            Files::perform(win,Files::Action(id),parent(dir),{dir});
            return;
        } else if (id==Files::Rename) {
            auto plan=Files::folderRename(win,dir);
            if (plan.empty()) return;
            if (!Files::applyNames(plan)) {
                MessageBoxW(win,tr(L"Renommage impossible. Vérifiez le nom et les droits.",L"Cannot rename. Check name and permissions."),L"Photovisio",MB_ICONWARNING);
                return;
            }
            auto update=[&](wstring &s){if(within(s)) s=plan.front().second+s.substr(dir.size());};
            update(next);
            for (auto &s:favorites) update(s);
            for (auto &s:history) update(s);
            update(home);
            prefs.put(L"Home",home);
            savePins();
            undo.remember(plan);
        } else if (id==Files::Recycle || id==Files::Permanent) {
            Files::perform(win,Files::Action(id),parent(dir),{dir});
            if (GetFileAttributesW(dir.c_str())!=INVALID_FILE_ATTRIBUTES) return;
            if (within(path)) next=parent(dir);
            if (id==Files::Recycle) undo.useShell();
        } else return;
        rebuildTree();
        openFolder(next,chosen);
        SetFocus(tree);
    }
    void treeMenu(POINT pt,const wstring &dir) {
        HMENU m=CreatePopupMenu();
        auto add=[&](int id,const wchar_t *title,bool on=true){
            AppendMenuW(m,MF_STRING|(on?0:MF_GRAYED),id,title);
        };
        auto sep=[&]{AppendMenuW(m,MF_SEPARATOR,0,nullptr);};
        bool valid=mutableDir(dir);
        add(Open,tr(L"Ouvrir",L"Open"));
        add(Unpin,pinned(dir)?tr(L"Retirer des favoris",L"Unpin from favorites"):tr(L"Ajouter aux favoris",L"Add to favorites"));
        sep();
        add(NewFolder,tr(L"Nouveau dossier…\tCtrl+Maj+N",L"New folder…\tCtrl+Shift+N"));
        sep();
        add(Files::Cut,tr(L"Couper\tCtrl+X",L"Cut\tCtrl+X"),valid);
        add(Files::Copy,tr(L"Copier\tCtrl+C",L"Copy\tCtrl+C"),valid);
        add(Files::Paste,tr(L"Coller\tCtrl+V",L"Paste\tCtrl+V"),IsClipboardFormatAvailable(CF_HDROP));
        sep();
        add(Files::Rename,tr(L"Renommer…\tF2",L"Rename…\tF2"),valid);
        add(Files::Recycle,tr(L"Supprimer…\tSuppr",L"Delete…\tDel"),valid);
        sep();
        add(CopyPath,tr(L"Copier le chemin",L"Copy path"));
        add(RevealDir,tr(L"Ouvrir dans l’Explorateur Windows",L"Open in Windows Explorer"));
        add(Props,tr(L"Propriétés\tAlt+Entrée",L"Properties\tAlt+Enter"));
        int id=Ui::popup(win,m,pt.x,pt.y);
        DestroyMenu(m);
        if (id==Files::Recycle && GetKeyState(VK_SHIFT)<0) id=Files::Permanent;
        if (id) treeAction(id,dir);
    }
    vector<wstring> recentDestinations() {
        vector<wstring> dirs;
        for (int i=0;i<6;i++) {
            auto d=prefs.get(L"SendTo"+to_wstring(i));
            if (!d.empty()) dirs.push_back(d);
        }
        return dirs;
    }
    bool sendMedia(HWND owner,const vector<wstring>& files,wstring dir,bool moving) {
        if (dir.empty()) dir=Files::choose(owner);
        if (dir.empty()) return false;
        if (!Files::transfer(owner,files,dir,moving,undo)) {
            MessageBoxW(owner,tr(L"Transfert impossible. Vérifiez la destination.",L"Could not transfer. Check the destination."),L"Photovisio",MB_ICONWARNING);
            return false;
        }
        auto dirs=recentDestinations();
        erase_if(dirs,[&](auto &d){return samePath(d,dir);});
        dirs.insert(dirs.begin(),dir);
        for (size_t i=0;i<dirs.size() && i<6;++i) prefs.put(L"SendTo"+to_wstring(i),dirs[i]);
        if (owner==win && moving) openFolder(path);
        if (win) SetTimer(win,1,850,nullptr);
        return true;
    }
    void appendSendMenu(HMENU parentMenu,vector<wstring>& dirs) {
        dirs=recentDestinations();
        for (auto &dir:favorites)
            if (!Network::container(dir) && none_of(dirs.begin(),dirs.end(),[&](auto &d){return samePath(d,dir);}))
                dirs.push_back(dir);
        auto send=CreatePopupMenu();
        for (int moving : {0,1}) {
            auto id=12000+moving*2000;
            auto title=moving?tr(L"Déplacer vers…",L"Move to…"):tr(L"Copier vers…",L"Copy to…");
            if (dirs.empty()) AppendMenuW(send,MF_STRING,id,title);
            else {
                auto choices=CreatePopupMenu();
                AppendMenuW(choices,MF_STRING,id,tr(L"Choisir un dossier…",L"Choose a folder…"));
                AppendMenuW(choices,MF_SEPARATOR,0,nullptr);
                for (auto &dir:dirs) {
                    wstring label=pinned(dir)?L"★  ":L"";
                    for (auto c:dir) {label+=c;if (c==L'&') label+=c;}
                    AppendMenuW(choices,MF_STRING,++id,label.c_str());
                }
                AppendMenuW(send,MF_POPUP,UINT_PTR(choices),title);
            }
        }
        AppendMenuW(parentMenu,MF_POPUP,UINT_PTR(send),tr(L"Envoyer vers",L"Send to"));
    }
