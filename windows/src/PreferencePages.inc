    // Modal settings with a fixed set of focusable controls. Only the visible
    // page is bound, so changes never overwrite another page's preferences.
    struct SavedPhotos : Ui::Dialog {
        vector<wstring> paths;
        void refresh() {
            paths=ParameterStore::paths();
            HWND list=GetDlgItem(h,512);
            SendMessageW(list,LB_RESETCONTENT,0,0);
            HDC dc=GetDC(list);
            auto old=SelectObject(dc,HFONT(SendMessageW(list,WM_GETFONT,0,0)));
            LONG width=0;
            for (auto &path:paths) {
                SendMessageW(list,LB_ADDSTRING,0,LPARAM(path.c_str()));
                SIZE size{};
                GetTextExtentPoint32W(dc,path.c_str(),int(path.size()),&size);
                width=max(width,size.cx);
            }
            SelectObject(dc,old);
            ReleaseDC(list,dc);
            SendMessageW(list,LB_SETHORIZONTALEXTENT,width+12,0);
            label(511,(wstring(tr(L"Photos avec réglages mémorisés  ·  ",L"Photos with saved adjustments  ·  "))+to_wstring(paths.size())).c_str());
            EnableWindow(GetDlgItem(h,514),FALSE);
            for (int id:{515,516}) EnableWindow(GetDlgItem(h,id),!paths.empty());
        }
        void forget(int id) {
            vector<wstring> targets;
            if (id==514) {
                auto i=SendDlgItemMessageW(h,512,LB_GETCURSEL,0,0);
                if (size_t(i)<paths.size()) targets.push_back(paths[i]);
            } else if (id==515) {
                for (auto &path:paths) if (ParameterStore::missingLocalFile(path)) targets.push_back(path);
            } else targets=paths;
            if (targets.empty()) {
                MessageBoxW(h,tr(L"Aucune photo locale manquante.",L"No missing local photos."),L"Photovisio",MB_OK);
                return;
            }
            auto question=wstring(tr(L"Oublier les réglages de ces photos ? Les fichiers resteront intacts.",
                                      L"Forget these adjustments? Photo files will be untouched."));
            question+=L"\n\n"+(targets.size()==1 ? targets.front() : to_wstring(targets.size())+L" photos");
            if (MessageBoxW(h,question.c_str(),L"Photovisio",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES) return;
            bool ok=true;
            for (auto &path:targets) if(!ParameterStore::clear(path)) ok=false;
            refresh();
            if (!ok) MessageBoxW(h,tr(L"Certains réglages restent enregistrés.",L"Some settings could not be removed."),L"Photovisio",MB_ICONWARNING);
        }
        static INT_PTR CALLBACK proc(HWND h,UINT m,WPARAM wp,LPARAM lp) {
            auto p=reinterpret_cast<SavedPhotos*>(GetWindowLongPtrW(h,DWLP_USER));
            if (m==WM_INITDIALOG) {
                p=reinterpret_cast<SavedPhotos*>(lp);
                SetWindowLongPtrW(h,DWLP_USER,lp);
                p->init(h);
                SetWindowTextW(h,tr(L"Réglages photo mémorisés",L"Saved photo adjustments"));
                p->label(513,tr(L"Le nettoyage ignore les lecteurs réseau et amovibles. Seuls les réglages sont supprimés.",
                                L"Cleanup skips network and removable drives. Only adjustments are removed."));
                p->label(514,tr(L"Oublier la sélection",L"Forget selected"));
                p->label(515,tr(L"Nettoyer les absents",L"Clean up missing files"));
                p->label(516,tr(L"Tout oublier",L"Forget all"));
                p->label(IDCANCEL,tr(L"Fermer",L"Close"));
                p->refresh();
                return TRUE;
            }
            if (!p) return FALSE;
            if (m==WM_COMMAND) {
                int id=LOWORD(wp);
                if (id==IDCANCEL) {EndDialog(h,0);return TRUE;}
                if (id==512 && HIWORD(wp)==LBN_SELCHANGE) EnableWindow(GetDlgItem(h,514),TRUE);
                if (id>=514 && id<=516) p->forget(id);
                return TRUE;
            }
            return p->colors(m,wp,lp);
        }
    };
    struct Pages : Ui::Dialog {
        Browser &app;
        int page;
        struct Row { wstring label,value; function<void()> run; };
        vector<Row> rows;
        vector<wstring> titles;
        explicit Pages(Browser &b):app(b),page(clamp(b.prefs.number(L"Page",0),0,8)) {}
        int px(int n) const {return MulDiv(n,GetDpiForWindow(h),96);}
        void layout() {
            RECT r{}; GetClientRect(h,&r);
            int x=px(198),w=r.right-x-px(20);
            for(int i=0;i<9;++i) {
                MoveWindow(GetDlgItem(h,600+i),px(9),i==8?r.bottom-px(58):px(18+i*39),px(166),px(36),TRUE);
                MoveWindow(GetDlgItem(h,620+i),x,px(58+i*38),w,px(37),TRUE);
            }
            MoveWindow(GetDlgItem(h,650),x,px(19),w,px(26),TRUE);
            MoveWindow(GetDlgItem(h,651),x,r.bottom-px(42),w-px(106),px(26),TRUE);
            MoveWindow(GetDlgItem(h,IDCANCEL),r.right-px(110),r.bottom-px(48),px(90),px(30),TRUE);
            InvalidateRect(h,nullptr,TRUE);
        }
        void load() {
            titles={tr(L"Général",L"General"),tr(L"Explorateur",L"Browser"),tr(L"Affichage",L"Display"),
                tr(L"Vidéo",L"Video"),tr(L"Diaporama",L"Slideshow"),tr(L"Outils",L"Tools"),
                tr(L"Démarrage",L"Startup"),tr(L"Réseau",L"Network"),tr(L"Informations",L"Information")};
            SetWindowTextW(h,tr(L"Paramètres · Photovisio",L"Settings · Photovisio"));
            label(IDCANCEL,tr(L"Fermer",L"Close"));
            label(650,titles[page].c_str());
            label(651,tr(L"Modifications enregistrées automatiquement",L"Changes are saved automatically"));
            rows.clear();
            auto add=[&](wstring title,function<void()> fn,wstring value=L"›"){
                rows.push_back({title,value,fn});
            };
            auto state=[](bool on){return on?tr(L"Activé",L"On"):tr(L"Désactivé",L"Off");};
            auto command=[&](wstring title,int id,wstring value=L"›"){
                add(title,[this,id]{app.action(id);},value);
            };
            auto flag=[&](wstring title,bool Settings::*f){
                add(title,[this,f]{app.viewer.togglePreference(f);},state(app.viewer.preferences().*f));
            };
            auto leave=[&](wstring title,int id) {
                add(title,[this,id]{EndDialog(h,1000+id);});
            };
            auto tools=[&](int index){
                MediaTools::Menu media;
                HMENU m=CreatePopupMenu();
                media.addSettings(m);
                wchar_t name[128]{};
                GetMenuStringW(m,index,name,128,MF_BYPOSITION);
                int cmd=GetMenuItemID(m,index);
                DestroyMenu(m);
                add(name,[this,cmd]{MediaTools::Menu{}.handle(h,cmd);});
            };
            switch(page) {
            case 0:
                command(tr(L"Langue de l’interface",L"Interface language"),french?English:French,french?L"Français":L"English");
                add(tr(L"Applications par défaut…",L"Default apps…"),[this]{FileTypes::choose(h);});
                tools(0);
                break;
            case 1:
                command(tr(L"Arborescence    F9",L"Navigation pane    F9"),Sidebar,state(app.sidebar));
                command(tr(L"Vue du dossier",L"Folder view"),app.details?Grid:DetailsView,app.details?tr(L"Détails",L"Details"):tr(L"Miniatures",L"Thumbnails"));
                command(tr(L"Noms des fichiers",L"File names"),Names,state(app.names));
                command(tr(L"Réduire les miniatures",L"Smaller thumbnails"),Smaller,L"−");
                command(tr(L"Agrandir les miniatures",L"Larger thumbnails"),Larger,to_wstring(app.side)+L" px   +");
                break;
            case 2:
                add(tr(L"Écran de visionnage",L"Viewing display"),[this]{
                    Displays::Menu displays;
                    auto m=CreatePopupMenu(); displays.append(m);
                    RECT r{}; GetWindowRect(GetDlgItem(h,620),&r);
                    auto id=Ui::popup(h,GetSubMenu(m,0),r.left,r.bottom);
                    DestroyMenu(m);
                    displays.select(h,id);
                });
                flag(tr(L"Agrandir les petites images",L"Enlarge small images"),&Settings::enlargeSmall);
                flag(tr(L"Barre de commandes en plein écran",L"Full-screen controls"),&Settings::showControls);
                flag(tr(L"Masquer le curseur inactif",L"Hide idle cursor"),&Settings::hideCursor);
                flag(tr(L"Afficher le nom du fichier",L"Show file name"),&Settings::showFilename);
                flag(tr(L"Informations sur l’image",L"Image information"),&Settings::showInfo);
                flag(tr(L"Navigation à la molette",L"Mouse wheel navigation"),&Settings::wheelNavigates);
                break;
            case 3:
                flag(tr(L"Lecture automatique",L"Autoplay"),&Settings::videoAutoplay);
                flag(tr(L"Passer au média suivant en fin de lecture",L"Advance at end of video"),&Settings::videoAdvance);
                flag(tr(L"Aperçus sur la barre de lecture",L"Timeline previews"),&Settings::videoPreviews);
                flag(tr(L"Couper le son",L"Mute"),&Settings::videoMuted);
                break;
            case 4:
                add(tr(L"Durée par photo",L"Time per picture"),[this]{app.viewer.setInterval(Ui::interval(h,app.viewer.interval()));},
                    to_wstring(app.viewer.interval())+L" s");
                command(tr(L"Continuer dans le dossier suivant",L"Continue in the next folder"),NextSlideFolder,state(app.viewer.nextFolder()));
                break;
            case 5:
                tools(1);
                add(tr(L"Réglages photo mémorisés…",L"Saved photo adjustments…"),[this]{
                    SavedPhotos dialog;
                    DialogBoxParamW(app.instance,MAKEINTRESOURCEW(510),h,SavedPhotos::proc,LPARAM(&dialog));
                });
                add(tr(L"Commandes ExifTool…",L"ExifTool commands…"),[this]{ExifTool::configure(h);});
                leave(tr(L"Rechercher les doublons",L"Find duplicates"),Duplicates);
                add(tr(L"Effacer les destinations récentes",L"Clear recent destinations"),[this]{
                    for(int i=0;i<6;i++)app.prefs.put(L"SendTo"+to_wstring(i),L"");
                },to_wstring(app.recentDestinations().size()));
                break;
            case 6:
                command(tr(L"Reprendre le dernier dossier au démarrage",L"Reopen last folder at startup"),LastFolder,state(app.lastStartup));
                if (!Network::container(app.path))
                    command(tr(L"Utiliser le dossier actuel au démarrage",L"Use current folder at startup"),SetHome,
                        !app.lastStartup && samePath(app.path,app.home)?L"✓":L"›");
                add(tr(L"Choisir le dossier de démarrage…",L"Choose startup folder…"),[this]{
                    auto dir=Files::choose(h);
                    if (dir.empty()) return;
                    if(app.lastStartup) app.action(LastFolder);
                    app.home=dir;
                    app.prefs.put(L"Home",dir);
                });
                add(app.lastStartup?app.lastFolder:app.home,{},L"");
                break;
            case 7:
                leave(tr(L"Ajouter un ordinateur au réseau…",L"Add a network computer…"),AddHost);
                add(tr(L"Oublier les ordinateurs mémorisés",L"Forget saved computers"),[this]{
                    if(MessageBoxW(h,tr(L"Effacer la liste des ordinateurs mémorisés ?",L"Clear the saved computer list?"),
                        L"Photovisio",MB_YESNO|MB_DEFBUTTON2)!=IDYES) return;
                    for(size_t i=0;i<app.knownHosts.size();++i)app.prefs.put(L"Host"+to_wstring(i),L"");
                    app.knownHosts.clear();
                    app.prefs.put(L"Hosts",L"0");
                    app.rebuildTree();
                },to_wstring(app.knownHosts.size()));
                break;
            case 8:
                add(L"Photovisio   ·   Windows x64",{},L"" PHOTOVISIO_VERSION_TEXT);
                add(tr(L"À propos et licences…",L"About and licenses…"),[this]{showPhotovisioAbout(h);});
                tools(0);
                break;
            }
            for(int i=0;i<9;i++){
                label(600+i,titles[i].c_str());
                auto b=GetDlgItem(h,620+i);
                if(i<int(rows.size())){
                    label(620+i,(rows[i].label+L" "+rows[i].value).c_str());
                    EnableWindow(b,bool(rows[i].run));
                }
                ShowWindow(b,i<int(rows.size())?SW_SHOWNA:SW_HIDE);
            }
            InvalidateRect(h,nullptr,TRUE);
        }
        void draw(DRAWITEMSTRUCT &d) {
            bool nav=d.CtlID<620;
            int i=int(d.CtlID)-(nav?600:620);
            if(i<0 || i>=int(nav?titles.size():rows.size())) return;
            HDC dc=d.hDC;
            auto save=SaveDC(dc);
            auto r=d.rcItem;
            bool selected=nav && page==i;
            COLORREF accent=night?RGB(117,196,255):RGB(0,91,157);
            auto fill=[&](RECT box,COLORREF color){
                SetDCBrushColor(dc,color);
                FillRect(dc,&box,HBRUSH(GetStockObject(DC_BRUSH)));
            };
            fill(r,(selected || d.itemState&ODS_SELECTED)?(night?RGB(38,67,92):RGB(217,235,252)):
                nav?(night?RGB(32,34,39):GetSysColor(COLOR_3DFACE)):(night?RGB(44,47,54):RGB(255,255,255)));
            if(selected) fill({0,px(6),px(3),r.bottom-px(6)},accent);
            SetBkMode(dc,TRANSPARENT);
            SelectObject(dc,selected?app.bold:app.font);
            InflateRect(&r,-px(12),0);
            if(!nav && !rows[i].value.empty()){
                SetTextColor(dc,accent);
                DrawTextW(dc,rows[i].value.c_str(),-1,&r,DT_RIGHT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
                SIZE size{};
                GetTextExtentPoint32W(dc,rows[i].value.c_str(),int(rows[i].value.size()),&size);
                r.right-=size.cx+px(12);
            }
            SetTextColor(dc,selected?accent:(night?RGB(238,240,244):RGB(29,35,42)));
            if(nav) {
                static constexpr const wchar_t* glyphs[]={L"\xE713",L"\xE8B7",L"\xE7F4",L"\xE714",
                    L"\xE8BD",L"\xE90F",L"\xE80F",L"\xE968",L"\xE946"};
                auto previous=SelectObject(dc,app.icons);
                DrawTextW(dc,glyphs[i],-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
                SelectObject(dc,previous);
                r.left+=px(24);
            }
            DrawTextW(dc,nav?titles[i].c_str():rows[i].label.c_str(),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
            if(d.itemState&ODS_FOCUS) DrawFocusRect(dc,&r);
            RestoreDC(dc,save);
        }
        static INT_PTR CALLBACK proc(HWND h,UINT m,WPARAM wp,LPARAM lp) {
            auto p=reinterpret_cast<Pages*>(GetWindowLongPtrW(h,DWLP_USER));
            if(m==WM_INITDIALOG){
                p=reinterpret_cast<Pages*>(lp);
                SetWindowLongPtrW(h,DWLP_USER,lp);
                for(int i=0;i<18;i++){
                    int id=i<9?600+i:620+i-9;
                    CreateWindowW(L"BUTTON",L"",WS_CHILD|WS_VISIBLE|BS_OWNERDRAW|WS_TABSTOP,
                        0,0,1,1,h,HMENU(INT_PTR(id)),p->app.instance,nullptr);
                }
                for(int id:{650,651}){
                    auto l=CreateWindowW(L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_CENTERIMAGE|SS_NOPREFIX|SS_ENDELLIPSIS,
                        0,0,1,1,h,HMENU(INT_PTR(id)),p->app.instance,nullptr);
                    SendMessageW(l,WM_SETFONT,WPARAM(id==650?p->app.bold:p->app.font),0);
                }
                p->init(h); p->layout(); p->load();
                SetFocus(GetDlgItem(h,600+p->page));
                return FALSE;
            }
            if(!p) return FALSE;
            if(Ui::menuMessage(m,lp)) return TRUE;
            if(m==WM_DRAWITEM && wp>=600 && wp<630){p->draw(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));return TRUE;}
            if(m==WM_SIZE && p->h){p->layout();return TRUE;}
            if(m==WM_GETMINMAXINFO && p->h){
                reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize={p->px(640),p->px(464)};
                return TRUE;
            }
            if(m==WM_COMMAND && HIWORD(wp)==BN_CLICKED){
                int id=LOWORD(wp);
                if(id==IDCANCEL){EndDialog(h,0);return TRUE;}
                if(id>=600 && id<609) p->page=id-600;
                if(id>=620 && id-620<int(p->rows.size())){
                    auto fn=p->rows[id-620].run;
                    if(fn)fn();
                }
                p->load();
                return TRUE;
            }
            return p->colors(m,wp,lp);
        }
    };
    void preferencesWindow() {
        Pages pages(*this);
        auto result=DialogBoxParamW(instance,MAKEINTRESOURCEW(500),win,Pages::proc,LPARAM(&pages));
        prefs.put(L"Page",to_wstring(pages.page));
        if(result>=1000)action(int(result)-1000);
    }
