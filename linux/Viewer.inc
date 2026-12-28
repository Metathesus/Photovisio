    void open(int i) {
        if (i<0 || i>=catalog.rowCount()) return;
        auto kind=catalog.rows.at(i).kind;
        QString file=path(i);
        if (kind==Kind::Folder) {folder(file);return;}
        if (kind==Kind::Other) {
            statusBar()->showMessage("Fichier hors visionneuse · clic droit pour ouvrir son dossier");
            return;
        }
        slideTimer.stop();
        original={};
        rotation=0;
        ++request;
        playing=i;
        loadEdits();
        select(i);
        auto name=QFileInfo(file).fileName();
        viewer.setWindowTitle(name+" — Photovisio");
        if (!viewer.isVisible()) {
            viewer.setScreen(screen());
            viewer.showFullScreen();
            viewer.activateWindow();
        }
        int pos=catalog.playlist.indexOf(i);
        controls->prev->setEnabled(pos>0);
        controls->next->setEnabled(pos+1<catalog.playlist.size());
        photo->clear();
        if (kind==Kind::Video) {
            viewer.setCurrentWidget(surface);
            controls->media(name,true);
            if (surface->play(file,playback)) return;
            photo->setText("Lecture impossible · vérifiez libmpv");
            viewer.setCurrentWidget(photo);
            controls->media(name,false);
            armSlide();
            return;
        }
        surface->stop();
        viewer.setCurrentWidget(photo);
        controls->media(name,false);
        auto job=new QFutureWatcher<QImage>(this);
        connect(job,&QFutureWatcher<QImage>::finished,this,[this,job,id=request] {
            job->deleteLater();
            if (request!=id) return;
            original=job->result();
            if (original.isNull()) photo->setText("Image illisible");
            else displayImage();
            armSlide();
        });
        auto target=viewer.screen()->size()*viewer.devicePixelRatioF();
        job->setFuture(QtConcurrent::run(decode,file,target));
    }
    void back() {
        ++request;
        controls->slides->setChecked(false);
        controls->hide();
        hideTimer.stop();
        surface->stop();
        playing=-1;
        wheel=0;
        original={};
        photo->clear();
        viewer.hide();
        if (refreshAfterView) {refreshAfterView=false;folder(current);}
        activateWindow();
        if (sort->currentIndex()==Catalog::Resolution && !sortingSizes) rebuild();
        lazy.start();
        view()->setFocus();
    }
    void screenNext() {
        auto screens=QGuiApplication::screens();
        if (screens.size()<2) return;
        auto target=screens.at((screens.indexOf(viewer.screen())+1)%screens.size());
        viewer.setScreen(target);
        viewer.move(target->geometry().topLeft());
        viewer.showFullScreen();
    }
#include "Preferences.inc"
    void metadata(int mode=0,QString name={},QString cmd={}) {
        auto files=selection(true);
        if (files.isEmpty()) return;
        if (!mode) files={files.first()};
        slideTimer.stop();
        bool changed=Exif::run(playing>=0?static_cast<QWidget*>(&viewer):this,files,name,cmd,!mode);
        if (changed) {
            if (playing>=0) back();
            folder(current);
        }
        armSlide();
    }
    void contextMenu(QPoint global) {
        QMenu menu;
        auto files=selection(true);
        if (playing>=0) {
            slideTimer.stop();
            viewingMenu(menu);
            menu.exec(global);
            armSlide();
            return;
        }
        auto all=selection();
        if (all.size()==1 && files.isEmpty()) {
            auto dir=all.first();
            menu.addAction(bookmarks.contains(dir)?"Retirer des favoris":"Ajouter aux favoris",this,[this,dir]{toggleBookmark(dir);});
        }
        if (!files.isEmpty()) {
            if (files.size()==1) openWith(menu,files.first());
            sendMenu(menu,files);
            menu.addAction("Supprimer",this,[=]{removeFiles(files);});
            menu.addSeparator();
            auto sub=menu.addMenu("EXIF");
            sub->addAction("Métadonnées de base    Alt+Entrée",this,[this]{metadata();});
            if (!Exif::program().isEmpty()) {
                sub->addAction("Métadonnées complètes",this,[this]{metadata(1);});
                if (playing<0) {
                    sub->addSeparator();
                    for (auto v:settings.value("exif/commands").toList()) {
                        auto m=v.toMap();
                        QString name=m["name"].toString(), cmd=m["args"].toString();
                        sub->addAction(name,this,[this,name,cmd]{metadata(2,name,cmd);});
                    }
                }
            }
        }
        menu.addAction("Ouvrir le dossier dans Fichiers",this,[this]{QDesktopServices::openUrl(QUrl::fromLocalFile(current));});
        slideTimer.stop();
        menu.exec(global);
        armSlide();
    }
    bool eventFilter(QObject *obj,QEvent *e) override {
        if (playing>=0 && viewer.currentWidget()==photo && (obj==&viewer || obj==photo || obj==comparisonDialog)) {
            if (e->type()==QEvent::WindowDeactivate && comparing) {comparing=false;displayImage();}
            if (e->type()==QEvent::KeyPress || e->type()==QEvent::KeyRelease) {
                auto k=static_cast<QKeyEvent*>(e);
                if (k->key()==Qt::Key_B && !k->modifiers()) {
                    if(!k->isAutoRepeat()) {comparing=e->type()==QEvent::KeyPress;displayImage();}
                    return true;
                }
            }
        }
        if (obj==grid->viewport() && e->type()==QEvent::Wheel && playing<0) {
            auto scroll=static_cast<QWheelEvent*>(e);
            if (scroll->modifiers()&Qt::ControlModifier) {
                tile=qBound(112,tile+(scroll->angleDelta().y()>0?16:-16),320);
                settings.setValue("tile",tile);
                grid->setIconSize({tile-20,tile*7/8-38});
                grid->setGridSize({tile,tile*7/8});
                rebuild();
                return true;
            }
        }
        if ((obj==grid->viewport() || obj==details->viewport()) && e->type()==QEvent::Resize) lazy.start();
        if (playing<0 || (obj!=&viewer && obj!=photo && obj!=surface)) return false;
        if (e->type()==QEvent::Close) {back();return true;}
        if (e->type()==QEvent::MouseMove) {
            int y=static_cast<QMouseEvent*>(e)->position().y();
            if (y>=viewer.height()-12 && !controls->isVisible()) controls->reveal();
            if (controls->isVisible() && y<viewer.height()-42) hideTimer.start();
        }
        if (obj==&viewer && e->type()==QEvent::Resize && controls->isVisible()) controls->reveal();
        if (e->type()==QEvent::ContextMenu) {
            contextMenu(static_cast<QContextMenuEvent*>(e)->globalPos());
            return true;
        }
        if (e->type()==QEvent::MouseButtonDblClick && static_cast<QMouseEvent*>(e)->button()==Qt::LeftButton) {back();return true;}
        if (e->type()==QEvent::MouseButtonPress) {
            auto btn=static_cast<QMouseEvent*>(e)->button();
            if (btn==Qt::BackButton || btn==Qt::ForwardButton) {advance(btn==Qt::BackButton?-1:1);return true;}
            if (obj==surface && btn==Qt::LeftButton) {surface->pause();return true;}
        }
        if (e->type()==QEvent::Wheel) {
            auto *scroll=static_cast<QWheelEvent*>(e);
            int delta=scroll->angleDelta().y();
            if (!delta) delta=scroll->pixelDelta().y();
            if (wheel*delta<0 || scroll->phase()==Qt::ScrollBegin) wheel=0;
            wheel+=delta;
            if (qAbs(wheel)>=120) {int steps=wheel/120;wheel%=120;advance(-steps);}
            e->accept();
            return true;
        }
        if (e->type()==QEvent::KeyPress) {
            auto key=static_cast<QKeyEvent*>(e);
            bool image=viewer.currentWidget()==photo && !original.isNull();
            if (key->isAutoRepeat() && (key->key()==Qt::Key_Delete || key->key()==Qt::Key_F4 || key->key()==Qt::Key_F5)) return true;
            if (key->matches(QKeySequence::Delete)) {slideTimer.stop();removeFiles({path(playing)});armSlide();return true;}
            if (key->key()==Qt::Key_C && key->modifiers()==(Qt::ControlModifier|Qt::ShiftModifier)) {
                QApplication::clipboard()->setText(path(playing));return true;
            }
            if (image && key->matches(QKeySequence::Copy)) {copyPhoto();return true;}
            if (image && key->matches(QKeySequence::Save)) {slideTimer.stop();exportPhoto();armSlide();return true;}
            if (image && key->matches(QKeySequence::Print)) {slideTimer.stop();printPhoto();armSlide();return true;}
            if (image && !key->modifiers()) switch(key->key()) {
                case Qt::Key_E: adjustPhoto();return true;
                case Qt::Key_F4: settings.setValue("keep",!settings.value("keep").toBool());return true;
                case Qt::Key_F5: autoCorrect();return true;
                case Qt::Key_F2: metadata();return true;
                case Qt::Key_L: rotation=(rotation+270)%360;displayImage();return true;
            }
            switch(key->key()) {
            case Qt::Key_F2:
                if (viewer.currentWidget()==surface && !key->isAutoRepeat()) surface->toggleStats();
                return true;
            case Qt::Key_S: if (!key->isAutoRepeat() && !key->modifiers()) controls->slides->click();return true;
            case Qt::Key_R: if (key->modifiers()==Qt::ControlModifier) open(playing);
                            else if (viewer.currentWidget()==photo) controls->rotate->click();
                            return true;
            case Qt::Key_M: if (key->modifiers()==Qt::ControlModifier) screenNext();else surface->mute();return true;
            case Qt::Key_Return: case Qt::Key_Enter: if (key->modifiers()==Qt::AltModifier) metadata();return true;
            case Qt::Key_Escape: case Qt::Key_F11: back();return true;
            case Qt::Key_Space: case Qt::Key_Right: advance(1);return true;
            case Qt::Key_Backspace: case Qt::Key_Left: advance(-1);return true;
            }
        }
        return false;
    }
    void initViewer() {
        viewer.setStyleSheet("QStackedWidget, QLabel#photo {background:black;color:white;}");
        photo->setObjectName("photo");
        photo->setAlignment(Qt::AlignCenter);
        photo->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
        viewer.addWidget(photo);
        viewer.addWidget(surface);
        for (auto w:QList<QWidget*>{&viewer,surface,photo}) {
            w->setMouseTracking(true);
            w->installEventFilter(this);
        }
        interval=pv::slideSeconds(settings.value("interval",4).toInt());
        slideTimer.setSingleShot(true);
        hideTimer.setSingleShot(true);
        hideTimer.setInterval(650);
        connect(&hideTimer,&QTimer::timeout,this,[this]{if (!controls->underMouse()) controls->hide();});
        connect(&slideTimer,&QTimer::timeout,this,[this]{advance(1,true);});
        connect(controls->prev,&QToolButton::clicked,this,[this]{advance(-1);});
        connect(controls->next,&QToolButton::clicked,this,[this]{advance(1);});
        connect(controls->exit,&QToolButton::clicked,this,[this]{back();});
        connect(controls->slides,&QToolButton::toggled,this,[this]{++albumToken;armSlide();});
        connect(controls->slides,&QWidget::customContextMenuRequested,this,[this]{preferences(&viewer,"Diaporama");});
        connect(controls->options,&QToolButton::clicked,this,[this]{preferences(&viewer);});
        connect(controls->monitor,&QToolButton::clicked,this,[this]{screenNext();});
        connect(controls->rotate,&QToolButton::clicked,this,[this]{rotation=(rotation+90)%360;displayImage();});
        surface->onEnd=[this]{
            int id=request;
            QTimer::singleShot(0,this,[this,id]{
                if (!QApplication::activeModalWidget() && !QApplication::activePopupWidget() &&
                    id==request && surface->atEnd() && (controls->slides->isChecked() ||
                    settings.value("autoNext",false).toBool())) advance(1,true);
            });
        };
        surface->onError=[this]{
            if (controls->slides->isChecked()) slideTimer.start(interval*1000);
        };
    }
