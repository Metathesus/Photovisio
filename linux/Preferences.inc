    void preferences(QWidget *parent,QString section={}) {
        ++albumToken;
        slideTimer.stop();
        QDialog dlg(parent);
        dlg.setWindowTitle("Paramètres · Photovisio");
        dlg.resize(906,504);
        dlg.setObjectName("preferences");
        dlg.setStyleSheet(R"(
            #preferences { background:#191c20; }
            #preferences QTabWidget::pane { border:1px solid #393e47; border-radius:6px; background:#202329; }
            #preferences QTabBar::tab { background:#191c20; color:#bac1ca; padding:11px 16px; }
            #preferences QTabBar::tab:selected { color:white; border-bottom:3px solid #4ea8eb; }
            #preferences QGroupBox { font-weight:600; border:1px solid #3b414b; border-radius:6px;
                                      margin-top:12px; padding:14px 8px 8px 8px; }
            #preferences QGroupBox::title { color:#9dd2ff; subcontrol-origin:margin; left:12px; padding:0 6px; }
            #preferences QPushButton { padding:7px 12px; border-radius:4px; }
            #preferences QPushButton#save { border-color:#186cad; background:#186cad; }
            #preferences QPushButton:hover { background:#345678; }
            #preferences QPushButton:disabled { color:#858f99; }
            #preferences QCheckBox { spacing:9px; }
            #preferences QCheckBox::indicator:unchecked { border:1px solid #718094; border-radius:3px; width:13px; height:13px; }
            #preferences QListView::item { padding:7px; }
        )");
        auto layout=new QVBoxLayout(&dlg);
        layout->setContentsMargins(16,12,16,14);
        layout->setSpacing(14);
        auto tabs=new QTabWidget;
        auto row=new QHBoxLayout;
        auto categories=new QListWidget;
        categories->setFixedWidth(148);
        tabs->tabBar()->hide();
        row->addWidget(categories);
        row->addWidget(tabs,1);
        layout->addLayout(row,1);
        auto page=[tabs](QString title){
            auto widget=new QWidget;
            tabs->addTab(widget,title);
            auto box=new QVBoxLayout(widget);
            box->setContentsMargins(18,16,18,16);
            box->setSpacing(14);
            return box;
        };
        auto group=[](QVBoxLayout *box,QString title){
            auto panel=new QGroupBox(title);
            box->addWidget(panel);
            auto form=new QFormLayout(panel);
            form->setVerticalSpacing(12);
            return form;
        };
        auto general=page("Général");
        auto app=group(general,"Photovisio " PHOTOVISIO_VERSION_TEXT);
        app->addRow(new QLabel("Visionneuse photo et vidéo · Linux · Qt 6"));
        auto startupPage=page("Démarrage");
        auto startup=group(startupPage,"Dossier de démarrage");
        auto dir=new QLineEdit(settings.value("startup",home).toString());
        dir->setReadOnly(true);
        startup->addRow(dir);
        auto use=new QPushButton("Utiliser le dossier actuel au démarrage");
        use->setEnabled(!Network::temporary(current));
        auto choose=new QPushButton("Choisir le dossier de démarrage…");
        startup->addRow(use,choose);
        auto resume=new QCheckBox("Reprendre le dernier dossier au démarrage");
        resume->setChecked(settings.value("resume",false).toBool());
        startup->addRow(resume);
        dir->setDisabled(resume->isChecked());
        connect(resume,&QCheckBox::toggled,dir,&QWidget::setDisabled);
        connect(use,&QPushButton::clicked,&dlg,[&]{dir->setText(current);resume->setChecked(false);});
        connect(choose,&QPushButton::clicked,&dlg,[&]{
            auto path=QFileDialog::getExistingDirectory(&dlg,"Dossier de démarrage",dir->text(),
                                                        QFileDialog::ShowDirsOnly|QFileDialog::DontUseNativeDialog);
            if (path.isEmpty()) return;
            if (Network::temporary(path)) {
                QMessageBox::information(&dlg,"Dossier temporaire","Reconnectez ce partage depuis Réseau à chaque session.");
                return;
            }
            dir->setText(path);
            resume->setChecked(false);
        });
        startupPage->addStretch();
        auto explore=page("Explorateur");
        auto browser=group(explore,"Navigation");
        auto treeBox=new QCheckBox("Afficher l’arborescence");
        treeBox->setChecked(!toggleTree->isChecked());
        auto detailBox=new QCheckBox("Afficher les fichiers en mode Détails");
        detailBox->setChecked(toggleView->isChecked());
        browser->addRow(treeBox);browser->addRow(detailBox);
        treeBox->setEnabled(playing<0);detailBox->setEnabled(playing<0);
        explore->addStretch();
        auto display=page("Affichage");
        auto pics=group(display,"Visionnage");
        auto enlarge=new QCheckBox("Agrandir les petites images");
        enlarge->setChecked(settings.value("enlarge",false).toBool());
        pics->addRow(enlarge);
        display->addStretch();
        auto toolPage=page("Outils");
        auto tools=group(toolPage,"Médias et métadonnées");
        auto formats=new QPushButton("Formats pris en charge…");
        auto exif=new QPushButton("Commandes ExifTool…");
        app->addRow(formats);
        tools->addRow(exif);
        auto saved=new QPushButton("Réglages photo mémorisés…");
        tools->addRow(saved);
        connect(saved,&QPushButton::clicked,&dlg,[&]{managePhotos(&dlg);});
        auto recent=new QPushButton("Effacer les destinations récentes");
        tools->addRow(recent);
        connect(recent,&QPushButton::clicked,&dlg,[&]{settings.remove("recent");recent->setEnabled(false);});
        auto editor=new QPushButton("Gérer les éditeurs…");
        tools->addRow(editor);
        connect(editor,&QPushButton::clicked,&dlg,[&]{
            QDialog d(&dlg);
            d.setWindowTitle("Ouvrir avec · Éditeurs");
            QVBoxLayout box(&d);
            QListWidget list;
            list.addItems(settings.value("editors").toStringList());
            box.addWidget(&list);
            QDialogButtonBox buttons(QDialogButtonBox::Close);
            box.addWidget(&buttons);
            auto add=buttons.addButton("Ajouter",QDialogButtonBox::ActionRole);
            auto remove=buttons.addButton("Retirer",QDialogButtonBox::ActionRole);
            connect(add,&QPushButton::clicked,&d,[&]{
                auto name=QFileDialog::getOpenFileName(&d,"Choisir une application","/usr/bin");
                if (!name.isEmpty() && QFileInfo(name).isExecutable() && list.findItems(name,Qt::MatchExactly).isEmpty()) list.addItem(name);
            });
            connect(remove,&QPushButton::clicked,&d,[&]{delete list.takeItem(list.currentRow());});
            connect(&buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
            d.exec();
            QStringList names;
            for(int i=0;i<list.count();++i) names<<list.item(i)->text();
            settings.setValue("editors",names);
        });
        toolPage->addStretch();
        connect(formats,&QPushButton::clicked,&dlg,[&]{
            QStringList extensions;
            for (auto &fmt:QImageReader::supportedImageFormats()) extensions<<QString::fromLatin1(fmt);
            QMessageBox::information(&dlg,"Formats pris en charge","Images · Qt\n"+extensions.join(", ")+"\n\nVidéos · libmpv\n"+movies.join(", "));
        });
        connect(exif,&QPushButton::clicked,&dlg,[&]{Exif::configure(&dlg,settings);});
        general->addStretch();
        auto slides=page("Diaporama");
        auto timing=group(slides,"Durée");
        auto duration=new QSpinBox;
        duration->setRange(pv::minSeconds,pv::maxSeconds);
        duration->setSuffix(" s");
        duration->setValue(interval);
        timing->addRow("Chaque photo",duration);
        timing->addRow(new QLabel("Les vidéos sont lues en entier."));
        auto albums=group(slides,"Enchaînement des dossiers");
        auto next=new QCheckBox("Passer automatiquement au dossier suivant");
        next->setChecked(settings.value("nextFolder",false).toBool());
        albums->addRow(next);
        auto note=new QLabel("Le diaporama parcourt les dossiers de même niveau par nom (Jour 2 avant Jour 10). Il saute ceux sans média correspondant au filtre et s’arrête au dernier.");
        note->setWordWrap(true);
        albums->addRow(note);
        slides->addStretch();
        auto video=page("Vidéo");
        auto options=group(video,"Décodage et affichage");
        auto decoder=new QComboBox;
        for (auto mode:QStringList{"auto-safe","vaapi","vaapi-copy","no"})
            decoder->addItem(PlaybackOptions::label(mode),mode);
        decoder->setCurrentIndex(decoder->findData(playback.decoder));
        options->addRow("Mode de décodage",decoder);
        auto light=new QCheckBox("Rendu léger");
        light->setChecked(playback.light);
        options->addRow(light);
        options->addRow(new QLabel("Appliqué à la prochaine vidéo. F2 affiche le décodeur actif pendant la lecture."));
        auto end=group(video,"Fin de lecture");
        auto autoNext=new QCheckBox("Après une vidéo, passer au média suivant hors diaporama");
        autoNext->setChecked(settings.value("autoNext",false).toBool());
        end->addRow(autoNext);
        video->addStretch();
        auto net=new QWidget;
        tabs->addTab(net,"Réseau");
        network.populate(net,playing>=0);
        auto about=page("Informations");
        auto info=group(about,"Photovisio " PHOTOVISIO_VERSION_TEXT " · Linux");
        info->addRow(new QLabel("Licence GNU GPL v3 · Metathesus et contributeurs"));
        auto link=new QLabel("<a style='color:#9dd2ff' href='https://github.com/Metathesus/Photovisio'>Code source et documentation</a>");
        link->setOpenExternalLinks(true);
        info->addRow(link);
        about->addStretch();
        if (section.isEmpty()) section=settings.value("settingsPage","Général").toString();
        int active=0;
        for(int i=0;i<tabs->count();++i) {
            categories->addItem(tabs->tabText(i));
            if(tabs->tabText(i)==section) active=i;
        }
        connect(categories,&QListWidget::currentRowChanged,tabs,&QTabWidget::setCurrentIndex);
        categories->setCurrentRow(active);
        auto buttons=new QDialogButtonBox;
        auto save=buttons->addButton("Enregistrer",QDialogButtonBox::AcceptRole);
        save->setObjectName("save");
        save->setDefault(true);
        buttons->addButton("Annuler",QDialogButtonBox::RejectRole);
        layout->addWidget(buttons);
        connect(buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
        bool accepted=dlg.exec();
        settings.setValue("settingsPage",tabs->tabText(tabs->currentIndex()));
        if (accepted) {
            settings.setValue("enlarge",enlarge->isChecked());
            if (playing<0) {
                toggleTree->setChecked(!treeBox->isChecked());
                toggleView->setChecked(detailBox->isChecked());
            } else displayImage();
            interval=duration->value();
            settings.setValue("interval",interval);
            settings.setValue("startup",dir->text());
            settings.setValue("resume",resume->isChecked());
            settings.setValue("nextFolder",next->isChecked());
            settings.setValue("autoNext",autoNext->isChecked());
            playback.decoder=decoder->currentData().toString();
            playback.light=light->isChecked();
            settings.setValue("video/decoder",playback.decoder);
            settings.setValue("video/light",playback.light);
        }
        armSlide();
    }
