    void initSidebar(QSplitter *split) {
        auto layout = new QVBoxLayout(sidebar);
        layout->setContentsMargins(0,0,0,0);
        layout->setSpacing(2);
        layout->addWidget(new QLabel("  ★  Favoris"));
        favorites->setObjectName("favorites");
        favorites->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        favorites->setContextMenuPolicy(Qt::CustomContextMenu);
        layout->addWidget(favorites);
        connect(favorites,&QListWidget::itemClicked,this,[this](QListWidgetItem *item){
            folder(item->data(Qt::UserRole).toString());
        });
        connect(favorites,&QWidget::customContextMenuRequested,this,[this](QPoint p){
            auto *item = favorites->itemAt(p);
            if (!item) return;
            QString dir = item->data(Qt::UserRole).toString();
            QMenu menu;
            auto remove = menu.addAction("Retirer des favoris");
            if (menu.exec(favorites->viewport()->mapToGlobal(p))==remove) toggleBookmark(dir);
        });
        layout->addWidget(new QLabel("  Dossier personnel"));
        layout->addWidget(tree,1);
        rootToggle->setText("Racine  /");
        rootToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        rootToggle->setArrowType(Qt::RightArrow);
        rootToggle->setCheckable(true);
        layout->addWidget(rootToggle);
        layout->addWidget(rootTree,1);
        rootTree->hide();
        connect(rootToggle,&QToolButton::toggled,this,[this](bool on) {
            rootTree->setVisible(on);
            rootToggle->setArrowType(on?Qt::DownArrow:Qt::RightArrow);
        });
        auto networkHeader=new QToolButton;
        networkHeader->setText("Réseau   +");
        networkHeader->setToolTip("Connecter un partage SMB");
        layout->addWidget(networkHeader);
        auto shares=new QListView;
        shares->setModel(&network.list);
        shares->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        shares->setTextElideMode(Qt::ElideMiddle);
        shares->setStyleSheet("QListView::item{height:26px;padding-left:6px;}");
        layout->addWidget(shares);
        network.updated=[this,shares]{
            shares->setVisible(network.list.rowCount()>0);
            shares->setFixedHeight(qMin(5,network.list.rowCount())*26+4);
        };
        network.updated();
        network.leaving=[this](QString point){
            if (point.isEmpty()) return;
            if (current==point || current.startsWith(point+"/")) {
                if (playing>=0) back();
                folder(home);
            }
        };
        connect(networkHeader,&QToolButton::clicked,this,[this]{
            auto dir=network.ask(this);
            if (!dir.isEmpty()) folder(dir);
        });
        connect(shares,&QListView::clicked,this,[this](QModelIndex i){
            auto dir=network.ask(this,i.data(Qt::UserRole).toString());
            if (!dir.isEmpty()) folder(dir);
        });
        split->addWidget(sidebar);
        folders->setFilter(QDir::AllDirs|QDir::NoDotAndDotDot|QDir::NoSymLinks);
        folders->setRootPath("/");
        for (auto t:{tree,rootTree}) {
            t->setModel(folders);
            fileShortcuts(t,true);
            if (t==tree) t->setRootIndex(folders->index(home));
            t->setHeaderHidden(true);
            t->setUniformRowHeights(true);
            for (int i=1;i<folders->columnCount();++i) t->hideColumn(i);
            connect(t,&QTreeView::clicked,this,[this](QModelIndex i){folder(folders->filePath(i));});
            t->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(t,&QTreeView::customContextMenuRequested,this,[this,t](QPoint p){
                auto i=t->indexAt(p);
                if (!i.isValid()) return;
                auto dir=folders->filePath(i);
                QMenu menu;
                auto pin=menu.addAction(bookmarks.contains(dir)?"Retirer des favoris":"Ajouter aux favoris");
                treeActions(menu,dir);
                if (menu.exec(t->viewport()->mapToGlobal(p))==pin) toggleBookmark(dir);
            });
        }
    }
    void initViews(QSplitter *split) {
        split->addWidget(views);
        split->setSizes({235,815});
        views->addWidget(grid);
        views->addWidget(details);
        grid->setViewMode(QListView::IconMode);
        grid->setItemDelegate(new TileDelegate(grid));
        tile=qBound(112,settings.value("tile",176).toInt(),320);
        grid->setMovement(QListView::Static);
        grid->setResizeMode(QListView::Adjust);
        grid->setIconSize({tile-20,tile*7/8-38});
        grid->setGridSize({tile,tile*7/8});
        grid->setWordWrap(false);
        grid->setUniformItemSizes(true);
        grid->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        details->setRootIsDecorated(false);
        details->setUniformRowHeights(true);
        details->setAlternatingRowColors(true);
        for (auto v:QList<QAbstractItemView*>{grid,details}) {
            v->setModel(&catalog);
            fileShortcuts(v,false);
            v->setDragEnabled(true);
            v->setDragDropMode(QAbstractItemView::DragOnly);
            v->setDefaultDropAction(Qt::CopyAction);
            v->setSelectionBehavior(QAbstractItemView::SelectRows);
            v->setSelectionMode(QAbstractItemView::ExtendedSelection);
            v->setEditTriggers(QAbstractItemView::NoEditTriggers);
            v->setContextMenuPolicy(Qt::CustomContextMenu);
            v->viewport()->installEventFilter(this);
            connect(v->verticalScrollBar(),&QScrollBar::valueChanged,this,[this]{lazy.start();});
            connect(v,&QAbstractItemView::doubleClicked,this,[this](QModelIndex i){open(i.row());});
            connect(v,&QWidget::customContextMenuRequested,this,[this,v](QPoint p){
                auto i=v->indexAt(p);
                if (i.isValid() && !v->selectionModel()->isSelected(i)) select(i.row());
                contextMenu(v->viewport()->mapToGlobal(p));
            });
            for (auto key:{Qt::Key_Return,Qt::Key_Enter}) {
                auto shortcut=new QShortcut(QKeySequence(key),v);
                shortcut->setContext(Qt::WidgetShortcut);
                connect(shortcut,&QShortcut::activated,this,[this]{open(row());});
            }
        }
        details->setSelectionModel(grid->selectionModel());
        connect(grid->selectionModel(),&QItemSelectionModel::selectionChanged,this,[this]{status();});
        auto header=details->header();
        header->setSectionsClickable(true);
        header->setSortIndicatorShown(true);
        header->setStretchLastSection(false);
        header->resizeSection(0,240);
        header->resizeSection(1,75);
        header->resizeSection(3,152);
        header->resizeSection(4,152);
        header->resizeSection(5,120);
        header->restoreState(settings.value("columns").toByteArray());
        connect(header,&QHeaderView::sectionClicked,this,[this](int col){
            if (sort->currentIndex()==col) reverse->toggle();
            else sort->setCurrentIndex(col);
        });
    }
    void updateView(bool list) {
        views->setCurrentWidget(list?static_cast<QWidget*>(details):grid);
        if (row()>=0) view()->scrollTo(catalog.index(row(),0));
        toggleView->setText(list?"Miniatures":"Détails");
        settings.setValue("details",list);
        lazy.start();
    }
    void initBar() {
        auto bar=addToolBar("Navigation");
        bar->setMovable(false);
        toggleTree=bar->addAction("☰");
        toggleTree->setToolTip("Afficher ou masquer l’arborescence · F9");
        toggleTree->setShortcut(Qt::Key_F9);
        toggleTree->setCheckable(true);
        connect(toggleTree,&QAction::toggled,this,[this](bool hidden){
            sidebar->setHidden(hidden);
            settings.setValue("hideTree",hidden);
        });
        toggleTree->setChecked(settings.value("hideTree",false).toBool());
        bar->addAction("‹",this,[this]{travel(-1);})->setShortcut(QKeySequence("Alt+Left"));
        bar->addAction("›",this,[this]{travel(1);})->setShortcut(QKeySequence("Alt+Right"));
        bar->addAction("Accueil",this,[this]{folder(home);});
        address->setMinimumWidth(80);
        bar->addWidget(address);
        star=bar->addAction("☆",this,[this]{toggleBookmark(current);});
        star->setShortcut(QKeySequence("Ctrl+D"));
        auto refresh=bar->addAction("↻",this,[this]{folder(current);});
        refresh->setToolTip("Actualiser · F5");
        refresh->setShortcut(Qt::Key_F5);
        filter->addItems({"Photos et vidéos","Photos","Vidéos","Tous les fichiers"});
        filter->setCurrentIndex(qBound(0,settings.value("filter",0).toInt(),3));
        bar->addWidget(filter);
        auto find=bar->addAction("⌕",this,[this]{
            if (search->isVisible()) {search->clear();search->hide();view()->setFocus();}
            else {search->show();search->setFocus();}
        });
        find->setToolTip("Rechercher dans ce dossier · Ctrl+F");
        sort->addItems(catalog.headings);
        sort->setToolTip("Trier par");
        sort->setCurrentIndex(qBound(0,settings.value("sort",0).toInt(),int(Catalog::Columns)-1));
        bar->addWidget(sort);
        reverse=bar->addAction("↑");
        reverse->setToolTip("Inverser le tri");
        reverse->setCheckable(true);
        reverse->setChecked(settings.value("descending",false).toBool());
        toggleView=bar->addAction("Détails");
        toggleView->setCheckable(true);
        connect(toggleView,&QAction::toggled,this,[this](bool checked){updateView(checked);});
        { QSignalBlocker block(toggleView);toggleView->setChecked(settings.value("details",false).toBool()); }

        bar->addAction("⚙",this,[this]{preferences(this);})->setToolTip("Paramètres");
        connect(filter,&QComboBox::currentIndexChanged,this,[this](int n){settings.setValue("filter",n);rebuild();});
        connect(sort,&QComboBox::currentIndexChanged,this,[this](int n){settings.setValue("sort",n);rebuild();});
        connect(reverse,&QAction::toggled,this,[this](bool on){settings.setValue("descending",on);rebuild();});
        search->setPlaceholderText("Rechercher dans ce dossier · Échap pour effacer");
        search->setClearButtonEnabled(true);
        search->hide();
        connect(search,&QLineEdit::textChanged,this,[this]{rebuild();});
        auto shortcut=[this](QString keys,auto fn){
            auto s=new QShortcut(QKeySequence(keys),this);
            connect(s,&QShortcut::activated,this,fn);
        };
        shortcut("Ctrl+F",[this]{search->show();search->setFocus();search->selectAll();});
        shortcut("Ctrl+L",[this]{address->setFocus();address->selectAll();});
        shortcut("Escape",[this]{search->clear();search->hide();view()->setFocus();});
        shortcut("Alt+Return",[this]{metadata();});
        shortcut("Ctrl+,",[this]{preferences(this);});
        for (auto v:QList<QAbstractItemView*>{grid,details}) {
            auto startSlide=new QShortcut(QKeySequence("S"),v);
            startSlide->setContext(Qt::WidgetShortcut);
            connect(startSlide,&QShortcut::activated,this,[this]{
                if (catalog.playlist.isEmpty()) return;
                open(catalog.playlist.contains(row())?row():catalog.playlist.first());
                controls->slides->setChecked(true);
            });
        }
        connect(address,&QLineEdit::returnPressed,this,[this]{
            QString dir=address->text();
            if (dir=="~") dir=home;
            if (dir.startsWith("~/")) dir=home+dir.mid(1);
            folder(QDir(current).absoluteFilePath(dir));
        });
    }
