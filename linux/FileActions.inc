    QWidget *owner() {return playing>=0 ? static_cast<QWidget*>(&viewer) : this;}
    void fileError(QString name) {
        QMessageBox::warning(owner(),"Photovisio","Opération impossible. Vérifiez le nom, les droits et la destination.\n"+name);
    }
    void refreshFiles() {
        if (playing<0) {folder(current);return;}
        auto list=catalog.playlist;
        int n=list.indexOf(playing);
        QString next;
        for(int i:{n+1,n-1}) if (i>=0 && i<list.size()) {next=path(list[i]);break;}
        back();
        folder(current);
        for (auto i:catalog.playlist) if (path(i)==next) {open(i);break;}
    }
    void transfer(QStringList files,QString dest,bool moving) {
        if (dest.isEmpty()) dest=QFileDialog::getExistingDirectory(owner(),"Dossier de destination",current);
        if (dest.isEmpty() || files.isEmpty()) return;
        auto dir=QFileInfo(dest).canonicalFilePath();
        if (dir.isEmpty() || !QFileInfo(dir).isDir()) {fileError(dest);return;}
        bool any=false;
        for (auto file:files) {
            QFileInfo info(file);
            auto out=QDir(dir).filePath(info.fileName());
            if (!info.exists() || info.isSymLink() || info.isRoot() ||
                (moving && (file==home || QStorageInfo(file).rootPath()==file)) ||
                QFileInfo::exists(out) || QFileInfo(out).isSymLink() ||
                (info.isDir() && (dir==info.canonicalFilePath() || dir.startsWith(info.canonicalFilePath()+"/")))) {
                fileError(out);break;
            }
            QProcess proc;
            QProgressDialog progress(moving?"Déplacement en cours…":"Copie en cours…",QString(),0,0,owner());
            progress.setWindowModality(Qt::WindowModal);
            progress.setMinimumDuration(350);
            progress.setValue(0);
            QEventLoop loop;
            connect(&proc,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),&loop,&QEventLoop::quit);
            proc.start(moving?"/usr/bin/mv":"/usr/bin/cp",{moving?"-nT":"-anT","--",file,out});
            if (!proc.waitForStarted()) {fileError(out);break;}
            if (proc.state()!=QProcess::NotRunning) loop.exec();
            progress.hide();
            if (proc.exitStatus()!=QProcess::NormalExit || proc.exitCode() || !QFileInfo::exists(out) ||
                (moving && QFileInfo::exists(file))) {fileError(out);break;}
            any=true;
        }
        if (!any) return;
        if (!Network::temporary(dir)) {
            auto dirs=settings.value("recent").toStringList();
            dirs.removeAll(dir);dirs.prepend(dir);settings.setValue("recent",dirs.mid(0,6));
        }
        if (moving && playing>=0) refreshFiles();
        else if (playing<0) {
            auto next=current;
            if (moving) for (auto file:files) {
                if (!QFileInfo::exists(file) && (current==file || current.startsWith(file+"/")))
                    next=QDir(dir).filePath(QFileInfo(file).fileName())+current.mid(file.size());
            }
            folder(next);
        }
    }
    void sendMenu(QMenu &menu,QStringList files) {
        auto send=menu.addMenu("Envoyer vers");
        auto dirs=settings.value("recent").toStringList()+bookmarks;
        dirs.removeDuplicates();
        for(bool move:{false,true}) {
            auto group=send->addMenu(move?"Déplacer vers":"Copier vers");
            group->addAction("Choisir un dossier…",this,[=]{transfer(files,{},move);});
            if (!dirs.isEmpty()) group->addSeparator();
            for(auto d:dirs) group->addAction((bookmarks.contains(d)?"★  ":"")+QString(d).replace("&","&&"),
                this,[=]{transfer(files,d,move);});
        }
    }
    void removeFiles(QStringList files,bool permanent=false) {
        if (files.isEmpty() || files.contains("/") || files.contains(home)) return;
        for (auto file:files) if (QStorageInfo(file).rootPath()==file) {fileError(file);return;}
        if (QMessageBox::question(owner(),"Photovisio",QString(permanent?"Supprimer définitivement sans corbeille ?\n":"Mettre à la corbeille ?\n")+
            (files.size()==1?files.first():QString::number(files.size())+" éléments"),QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
        for (auto file:files) {
            QFileInfo info(file);
            bool ok=!permanent?QFile::moveToTrash(file):
                    info.isDir() && !info.isSymLink()?info.dir().rmdir(info.fileName()):QFile::remove(file);
            if (!ok) {fileError(file);break;}
        }
        if (playing<0) {
            auto next=current;
            while(!QFileInfo::exists(next) && next!="/") next=QFileInfo(next).absolutePath();
            folder(next);
        } else if (!QFileInfo::exists(path(playing))) refreshFiles();
    }
    void renamePath(QString file,bool create=false) {
        auto info=QFileInfo(file);
        if (!create && (file==home || file=="/" || QStorageInfo(file).rootPath()==file)) return;
        auto name=QInputDialog::getText(this,create?"Nouveau dossier":"Renommer","Nom",QLineEdit::Normal,
            create?"Nouveau dossier":info.fileName());
        if (name.isEmpty()) return;
        if (name=="." || name==".." || name.contains('/')) {fileError(name);return;}
        auto dir=create?QDir(file):info.dir();
        auto target=dir.filePath(name);
        if (create ? !dir.mkdir(name) : !dir.rename(info.fileName(),name)) {fileError(target);return;}
        if (!create) {
            auto fix=[&](QString &s){if (s==file || s.startsWith(file+"/")) s=target+s.mid(file.size());};
            for(auto &d:bookmarks) fix(d);
            for(auto &d:history) fix(d);
            auto startup=settings.value("startup",home).toString();fix(startup);
            settings.setValue("startup",startup);
            settings.setValue("favorites",bookmarks);
            refreshFavorites();
            auto next=current;fix(next);folder(next);
        } else folder(file);
    }
    void clipboardFiles(QStringList files,bool cut) {
        auto data=new QMimeData;
        QList<QUrl> urls;
        QByteArray payload=cut?"cut":"copy";
        for(auto f:files) {
            auto url=QUrl::fromLocalFile(f);
            urls<<url;payload+="\n"+url.toEncoded();
        }
        data->setUrls(urls);
        data->setData("x-special/gnome-copied-files",payload);
        QApplication::clipboard()->setMimeData(data);
    }
    void pasteFiles(QString destination) {
        auto data=QApplication::clipboard()->mimeData();
        if (!data) return;
        auto urls=data->urls();
        auto lines=data->data("x-special/gnome-copied-files").split('\n');
        if (urls.isEmpty()) for (auto line:lines.mid(1)) urls<<QUrl::fromEncoded(line);
        QStringList files;
        for (auto url:urls) if (url.isLocalFile()) files<<url.toLocalFile();
        if (!files.isEmpty()) transfer(files,destination,lines.first()=="cut");
    }
    void fileShortcuts(QAbstractItemView *v,bool treeView) {
        auto bind=[=](QString key,auto fn){
            auto s=new QShortcut(QKeySequence(key),v);
            s->setContext(Qt::WidgetShortcut);
            connect(s,&QShortcut::activated,this,[=]{
                auto files=selection();
                if (treeView) {
                    if (!v->currentIndex().isValid()) return;
                    files={folders->filePath(v->currentIndex())};
                }
                fn(files,treeView?files.first():current);
            });
        };
        bind("Ctrl+Shift+N",[this](auto,auto d){renamePath(d,true);});
        bind("F2",[this](auto f,auto){if(f.size()==1)renamePath(f.first());});
        bind("Ctrl+C",[this](auto f,auto){if(!f.isEmpty())clipboardFiles(f,false);});
        bind("Ctrl+X",[this](auto f,auto){if(!f.isEmpty())clipboardFiles(f,true);});
        bind("Ctrl+V",[this](auto,auto d){pasteFiles(d);});
        bind("Delete",[this](auto f,auto){removeFiles(f);});
        bind("Shift+Delete",[this](auto f,auto){removeFiles(f,true);});
    }
    void treeActions(QMenu &m,QString dir) {
        m.addSeparator();
        m.addAction("Nouveau dossier\tCtrl+Maj+N",this,[=]{renamePath(dir,true);});
        m.addAction("Renommer\tF2",this,[=]{renamePath(dir);});
        m.addAction("Copier\tCtrl+C",this,[=]{clipboardFiles({dir},false);});
        m.addAction("Couper\tCtrl+X",this,[=]{clipboardFiles({dir},true);});
        m.addAction("Coller\tCtrl+V",this,[=]{pasteFiles(dir);});
        m.addAction("Supprimer\tSuppr",this,[=]{removeFiles({dir});});
    }
