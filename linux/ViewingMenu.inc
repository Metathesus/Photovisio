    void autoCorrect() {edits.automatic=!edits.automatic;displayImage();}
    void copyPhoto() {auto img=fullPhoto();if (!img.isNull()) QApplication::clipboard()->setImage(img);}
    void changeDate(bool taken) {
        auto file=path(playing);
        auto date=QDateTime::currentDateTime();
        if (taken) {
            QProcess read;
            read.start(Exif::program(),{"-s3","-DateTimeOriginal",file});
            if (!read.waitForFinished(6000)) {fileError(file);return;}
            date=QDateTime::fromString(QString::fromUtf8(read.readAllStandardOutput()).trimmed(),"yyyy:MM:dd HH:mm:ss");
            if (!date.isValid()) {QMessageBox::information(&viewer,"Photovisio","Date de prise de vue indisponible.");return;}
        }
        if (QMessageBox::question(&viewer,"Photovisio","Modifier la date du fichier original ?\n"+file+"\n"+date.toString(Qt::ISODate),
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
        QFile f(file);
        if (!f.open(QIODevice::ReadOnly) || !f.setFileTime(date,QFileDevice::FileModificationTime)) fileError(file);
        else refreshAfterView=true;
    }
    void openWith(QMenu &m,QString file) {
        auto sub=m.addMenu("Ouvrir avec");
        for (auto program:settings.value("editors").toStringList())
            sub->addAction(QFileInfo(program).fileName(),this,[=]{if(!QProcess::startDetached(program,{file})) fileError(program);});
        sub->addAction("Choisir une application…",this,[=]{
            auto program=QFileDialog::getOpenFileName(owner(),"Choisir une application","/usr/bin");
            if (program.isEmpty()) return;
            if (!QProcess::startDetached(program,{file})) {fileError(program);return;}
            auto editors=settings.value("editors").toStringList();
            editors.removeAll(program);editors.prepend(program);settings.setValue("editors",editors.mid(0,12));
        });
    }
    void viewingMenu(QMenu &m) {
        bool video=viewer.currentWidget()==surface;
        auto file=path(playing);
        if (video) {
            m.addAction("Lecture / Pause",surface,&Player::pause);
            m.addAction("Muet\tM",surface,&Player::mute);
            m.addAction("Piste audio suivante",surface,[this]{surface->cycleTrack(false);});
            m.addAction("Sous-titres suivants",surface,[this]{surface->cycleTrack(true);});
        } else {
            auto z=m.addMenu("Zoom");
            for (double n:{0.5,1.,1.5,2.,3.}) z->addAction(n==1?"Adapter à l’écran":QString::number(n*100)+" %",this,[=]{zoom=n;displayImage();});
        }
        auto slide=m.addMenu("Diaporama");
        slide->addAction(controls->slides->isChecked()?"Arrêter\tS":"Démarrer\tS",controls->slides,&QToolButton::click);
        slide->addAction("Durée et enchaînement…",this,[this]{preferences(&viewer,"Diaporama");});
        m.addSeparator();
        QMenu *edit=&m;
        if(!video) {
            edit=m.addMenu("Édition");
            edit->menuAction()->setEnabled(!original.isNull());
            auto transform=edit->addMenu("Transformer l’image");
            transform->addAction("Rotation à droite\tR",controls->rotate,&QToolButton::click);
            transform->addAction("Rotation à gauche\tL",this,[this]{rotation=(rotation+270)%360;displayImage();});
            transform->addAction("Recadrer…",this,[this]{cropImage();});
            auto a=edit->addAction("Correction automatique\tF5",this,[this]{autoCorrect();});
            a->setCheckable(true);a->setChecked(edits.automatic);
            edit->addAction("Ajuster l’image…\tE",this,[this]{adjustPhoto();});
            a=edit->addAction("Appliquer aux photos suivantes\tF4",this,[this](bool on){settings.setValue("keep",on);});
            a->setCheckable(true);a->setChecked(settings.value("keep").toBool());
            edit->addAction("Rétablir l’image originale",this,[this]{edits={};rotation=0;crop={0,0,1,1};zoom=1;displayImage();});
            edit->addSeparator();
            edit->addAction("Enregistrer sous…\tCtrl+S",this,[this]{exportPhoto();});
        }
        auto date=edit->addMenu("Modifier la date du fichier");
        date->addAction("Maintenant",this,[this]{changeDate(false);});
        if (!video && !Exif::program().isEmpty()) date->addAction("Date de prise de vue (EXIF)",this,[this]{changeDate(true);});
        openWith(m,file);
        if (!video) m.addAction("Imprimer…\tCtrl+P",this,[this]{printPhoto();});
        m.addSeparator();
        if (!video) m.addAction("Copier\tCtrl+C",this,[this]{copyPhoto();});
        m.addAction("Copier le chemin\tCtrl+Maj+C",this,[file]{QApplication::clipboard()->setText(file);});
        sendMenu(m,{file});
        m.addAction("Supprimer\tSuppr",this,[=]{removeFiles({file});});
        m.addSeparator();
        if(video) m.addAction("Informations vidéo\tF2",surface,&Player::toggleStats);
        else m.addAction("Informations EXIF\tF2",this,[this]{metadata();});
        m.addAction("Ouvrir le dossier dans Fichiers",this,[this]{QDesktopServices::openUrl(QUrl::fromLocalFile(current));});
        auto display=m.addMenu("Affichage");
        display->addAction("Afficher les commandes",controls,[this]{controls->reveal();});
        if (!video) {
            auto a=display->addAction("Agrandir les petites images",this,[this](bool checked){settings.setValue("enlarge",checked); displayImage();});
            a->setCheckable(true);a->setChecked(settings.value("enlarge").toBool());
        }
        if (QGuiApplication::screens().size()>1) m.addAction("Écran suivant\tCtrl+M",this,[this]{screenNext();});
        m.addSeparator();
        m.addAction("Retour à l’explorateur\tF11",this,[this]{back();});
        m.addAction("Quitter",qApp,&QApplication::quit);
    }
    void printPhoto() {
        QPrinter printer;
        QPrintDialog dialog(&printer,&viewer);
        if (dialog.exec()!=QDialog::Accepted) return;
        auto image=fullPhoto();
        if (image.isNull()) return;
        QPainter painter(&printer);
        QRect r=printer.pageRect(QPrinter::DevicePixel).toRect();
        QRect target(QPoint(),image.size().scaled(r.size(),Qt::KeepAspectRatio));
        target.moveCenter(r.center());
        painter.drawImage(target,image);
    }
