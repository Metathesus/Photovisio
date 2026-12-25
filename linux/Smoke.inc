        // Use only an isolated test HOME containing Album/{01.jpg,02.mov,03.mp4,04.mp4}.
        if (qEnvironmentVariable("PV_TEST_HOME")!=home || current!=home+"/Album")
            qFatal("Run with a dedicated test home");
        if (qEnvironmentVariableIsSet("PV_EDITS")) {
            QTimer::singleShot(200,this,[this]{
                if (catalog.playlist.isEmpty()) qFatal("empty fixture");
                open(catalog.playlist.first());
                QTimer::singleShot(950,this,[this]{
                    QElapsedTimer clock;
                    clock.start();
                    while (original.isNull() && clock.elapsed()<4500) QApplication::processEvents(QEventLoop::AllEvents,50);
                    if (original.isNull()) {
                        qWarning()<<playing<<catalog.playlist<<path(catalog.playlist.first())<<photo->text()<<viewer.size();
                        qFatal("photo");
                    }
                    QMenu menu;
                    viewingMenu(menu);
                    QStringList labels;
                    for(auto a:menu.actions()) labels<<a->text();
                    if (!labels.contains("Édition") || !labels.contains("Envoyer vers")) qFatal("menu");
                    auto file=path(playing);
                    edits.level[Corrections::Light]=70;
                    if (transformed(original)==original || transformed(original,true)!=original) qFatal("comparison");
                    remember(true);
                    edits={};loadEdits();
                    if (!remembered || edits.level[0]!=70) qFatal("remember");
                    remember(false);
                    if (remembered || !edits.neutral()) qFatal("forget");
                    QTimer::singleShot(80,this,[this]{
                        if (!comparisonDialog || comparisonDialog->findChildren<QSlider*>().size()!=8) qFatal("adjust dialog");
                        comparisonDialog->close();
                    });
                    adjustPhoto();
                    QTemporaryDir tmp(home+"/transfers-XXXXXX");
                    if (!tmp.isValid()) qFatal("temp");
                    transfer({file},tmp.path(),false);
                    if (!QFileInfo::exists(tmp.filePath("01.jpg")) || !QFileInfo::exists(file)) qFatal("transfer");
                    back();
                    qInfo()<<"OK editing, comparison, saved adjustments, menu, transfer";
                    qApp->quit();
                });
            });
            return;
        }
        if (qEnvironmentVariableIsSet("PV_ALBUMS")) {
            QTimer::singleShot(200,this,[this]{
                QTemporaryDir tmp(home+"/jours-XXXXXX");
                if (!tmp.isValid()) qFatal("temp");
                QSettings test(tmp.filePath("test.ini"),QSettings::IniFormat);
                QVariantList items;
                for (auto s:{"//nas/Photos/Été","//pc/Docs"}) items<<QVariantMap{{"path",s},{"user","demo"}};
                test.setValue("network/history",items);
                Network n(test);
                QWidget page;
                n.populate(&page,false);
                auto list=page.findChild<QListView*>();
                list->selectionModel()->select(n.list.index(0,0),QItemSelectionModel::Select|QItemSelectionModel::Rows);
                for (auto button:page.findChildren<QPushButton*>()) if (button->text()=="Oublier la sélection") button->click();
                if (test.value("network/history").toList().size()!=1 || n.list.rowCount()!=1) qFatal("history");
                QTimer::singleShot(80,this,[this]{
                    auto dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                    if (!dlg) qFatal("settings");
                    dlg->grab().save(home+"/settings.png");
                    auto tabs=dlg->findChild<QTabWidget*>();
                    if (!tabs || tabs->count()!=9) qFatal("tabs");
                    tabs->setCurrentIndex(7);
                    dlg->grab().save(home+"/network.png");
                    dlg->reject();
                });
                preferences(this);
                QTimer::singleShot(80,this,[this]{
                    auto dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                    if (!dlg) qFatal("login");
                    auto edits=dlg->findChildren<QLineEdit*>();
                    if (edits.size()!=3 || edits[2]->echoMode()!=QLineEdit::Password ||
                        edits[1]->text()!="demo" || !edits[2]->text().isEmpty()) qFatal("login history");
                    dlg->grab().save(home+"/login.png");
                    dlg->reject();
                });
                n.ask(this,n.list.index(0,0).data(Qt::UserRole).toString());
                for (auto day:{"Jour 1","Jour 2","Jour 3","Jour 10"}) QDir(tmp.path()).mkdir(day);
                for (auto day:{"Jour 1","Jour 3","Jour 10"})
                    QFile::copy(home+"/Album/01.jpg",tmp.filePath(QString(day)+"/test.jpg"));
                auto loopUntil=[this](auto predicate){
                    QElapsedTimer clock;
                    clock.start();
                    while (!predicate() && clock.elapsed()<4500) QApplication::processEvents(QEventLoop::AllEvents,50);
                    return predicate();
                };
                settings.setValue("nextFolder",true);
                interval=1;
                folder(tmp.filePath("Jour 1"));
                open(0);
                controls->slides->click();
                if (!loopUntil([&]{return current.endsWith("Jour 3");}) ||
                    !loopUntil([&]{return current.endsWith("Jour 10");}) ||
                    !loopUntil([&]{return !controls->slides->isChecked();})) qFatal("albums");
                back();
                folder(home+"/Album");
                settings.remove("nextFolder");
                qInfo()<<"OK albums, history, credentials dialog and settings";
                qApp->quit();
            });
            return;
        }
        auto scroll = [this](int dy) {
            QWheelEvent event(QPointF(1,1),QPointF(1,1),{},QPoint(0,dy),
                              Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
            QApplication::sendEvent(viewer.currentWidget(),&event);
        };
        if (qEnvironmentVariableIsSet("PV_FEATURES")) {
            QTimer::singleShot(700,this,[this]{
                grab().save(home+"/grid.png");
                if (Exif::arguments(R"(filename<DateTimeOriginal -d "%Y %m")")!=QStringList{"-filename<DateTimeOriginal","-d","%Y %m"}) qFatal("arguments");
                QTemporaryDir tmp(home+"/exif-XXXXXX");
                auto copy=tmp.filePath("test en français.jpg");
                if (!tmp.isValid() || !QFile::copy(path(catalog.playlist.first()),copy)) qFatal("copy");
                QTimer autoClose;
                connect(&autoClose,&QTimer::timeout,this,[]{
                    auto dialog=QApplication::activeModalWidget();
                    if (auto box=qobject_cast<QMessageBox*>(dialog)) box->defaultButton()->click();
                    else if (auto d=qobject_cast<QDialog*>(dialog);d && d->findChild<QPlainTextEdit*>()) d->accept();
                });
                autoClose.start(60);
                if (!Exif::run(this,{copy},"Test",R"(-Artist="Essai Photovisio")")) qFatal("exif write");
                QProcess read;
                read.start(Exif::program(),{"-s3","-Artist",copy});
                read.waitForFinished(4000);
                if (read.readAllStandardOutput().trimmed()!="Essai Photovisio") qFatal("exif check");
                qInfo()<<"ExifTool OK";
                select(catalog.playlist.first());
                toggleView->setChecked(true);
                QTimer::singleShot(500,this,[this]{
                    grab().save(home+"/details.png");
                    if (!catalog.rows.first().size.isValid()) qFatal("dimensions");
                    toggleView->setChecked(false);
                    open(catalog.playlist.first());
                    interval=1;
                    controls->slides->click();
                    controls->reveal();
                    QTimer::singleShot(1900,Qt::PreciseTimer,this,[this]{
                        if (playing!=catalog.playlist[1] || !controls->isVisible()) qFatal("slideshow");
                        controls->grab().save(home+"/bar.png");
                        if (!controls->hasTime()) qWarning("Video time not yet available");
                        QTimer::singleShot(2200,this,[this]{
                            if (playing<catalog.playlist[2]) qFatal("slideshow EOF");
                            back();
                            qInfo()<<"slideshow + video OK";
                            qApp->quit();
                        });
                    });
                });
            });
            return;
        }
        QTimer::singleShot(900,this,[this] {
            auto album = current;
            folder(home+"/..");
            if (current!=QFileInfo(home).absolutePath() || !rootToggle->isChecked() || folders->filePath(tree->rootIndex())!=home) qFatal("root");
            folder(album);
            filter->setCurrentIndex(Catalog::Photos);
            if (catalog.playlist.size()!=1) qFatal("photos");
            filter->setCurrentIndex(Catalog::Videos);
            if (catalog.playlist.size()!=3) qFatal("videos");
            filter->setCurrentIndex(Catalog::All);
            select(catalog.playlist.first());
            toggleView->trigger();
            if (selection().size()!=1) qFatal("view selection");
            reverse->trigger();
            if (selection().size()!=1) qFatal("sort");
            reverse->trigger();
            toggleView->trigger();
            search->setText("03.mp4");
            if (catalog.playlist.size()!=1) qFatal("search");
            search->clear();
            filter->setCurrentIndex(Catalog::Media);
            if (bookmarks.contains(album)) toggleBookmark(album);
            star->trigger();
            settings.sync();
            if (!settings.value("favorites").toStringList().contains(album)) qFatal("save");
            folder(home);
            favorites->itemClicked(favorites->item(0));
            if (current!=album) qFatal("bookmark");
            star->trigger();
            if (bookmarks.contains(album)) qFatal("remove");
            qInfo()<<"Home + favorites OK"<<QGuiApplication::platformName();
        });
        QTimer::singleShot(1700,this,[this] {
            if (catalog.rowCount()!=catalog.playlist.first()+4 || catalog.rows.first().preview.isNull()) qFatal("thumbnail");
            open(catalog.playlist.first());
        });
        QTimer::singleShot(2400,this,[this,scroll] {
            if (photo->pixmap().isNull() || !viewer.isFullScreen()) qFatal("photo");
            scroll(-120);
            controls->reveal();
            QKeyEvent key(QEvent::KeyPress,Qt::Key_F2,Qt::NoModifier);
            QApplication::sendEvent(&viewer,&key);
        });
        QTimer::singleShot(4700,Qt::PreciseTimer,this,[this] {
            controls->grab().save(home+"/controls.png");
            if (!controls->hasTime()) qFatal("video controls");
            controls->hide();
            if (qEnvironmentVariableIsSet("PV_TEST_4K")) {
                auto info=surface->statsText();
                qInfo().noquote()<<"4K test"<<info;
                if (!info.contains("3840 × 2160") || !info.contains("Mbit/s")) qFatal("4K stats");
            }
        });
        const int extra = qEnvironmentVariableIsSet("PV_TEST_4K") ? 3000 : 0;
        for (int i=1;i<=3;i++) {
            QTimer::singleShot(2400+i*3000+extra,Qt::PreciseTimer,this,[this,scroll,i] {
                if (playing!=catalog.playlist.first()+i || !surface->finished() || surface->window()!=&viewer)
                    qFatal("video or EOF %d",i);
                auto frame = surface->grabFramebuffer().scaled(32,32);
                int maxLight=0;
                for (int y=0;y<frame.height();y++)
                    for(int x=0;x<frame.width();x++)
                        maxLight=qMax(maxLight,qGray(frame.pixel(x,y)));
                if (maxLight<10) qFatal("black frame");
                qInfo()<<"Embedded, frame and EOF OK"<<path(playing);
                const auto stats = surface->statsText();
                qInfo().noquote()<<stats;
                if (!stats.contains("Décodage actif") || !stats.contains(PlaybackOptions::label(playback.decoder))
                    || !stats.contains(i==3 ? "H.265" : "H.264")) qFatal("F2");
                if (i<3) {
                    playback.decoder=i==1 ? "vaapi-copy" : "vaapi";
                    scroll(-120);
                }
                else surface->pause();
            });
        }
        QTimer::singleShot(11900+extra,Qt::PreciseTimer,this,[this,scroll] {
            if (!surface->playing()) qFatal("replay");
            playback.decoder="no";
            playback.light=false;
            scroll(120);
            if (playing!=catalog.playlist.first()+2) qFatal("reverse wheel");
        });
        QTimer::singleShot(14500+extra,Qt::PreciseTimer,this,[this] {
            const auto stats = surface->statsText();
            if (!stats.contains("Décodage actif     Logiciel") || !stats.contains("Standard")) qFatal("software");
            QKeyEvent key(QEvent::KeyPress,Qt::Key_F2,Qt::NoModifier);
            QApplication::sendEvent(&viewer,&key);
            if (!surface->statsText().isEmpty()) qFatal("toggle F2");
            QKeyEvent esc(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
            QApplication::sendEvent(&viewer,&esc);
            if (viewer.isVisible() || !isVisible()) qFatal("back");
            qInfo("OK replay wheel escape");
            qApp->quit();
        });
