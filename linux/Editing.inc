    QSettings adjustments{QSettings::IniFormat,QSettings::UserScope,"Photovisio","Parameters"};
    Corrections edits;
    bool comparing=false,remembered=false;
    QRectF crop{0,0,1,1};
    double zoom=1;
    QString photoKey() const {
        return QString::fromLatin1(path(playing).toUtf8().toBase64(QByteArray::Base64UrlEncoding|QByteArray::OmitTrailingEquals));
    }
    void loadEdits() {
        comparing=false;
        zoom=1;
        crop={0,0,1,1};
        if (!settings.value("keep",false).toBool()) edits={};
        remembered=adjustments.contains(photoKey());
        if (remembered) edits=Corrections::read(adjustments.value(photoKey()));
    }
    void remember(bool save) {
        if (save) adjustments.setValue(photoKey(),edits.values());
        else {adjustments.remove(photoKey());edits={};}
        adjustments.sync();
        if (adjustments.status()!=QSettings::NoError)
            QMessageBox::warning(&viewer,"Photovisio","Impossible de modifier les réglages mémorisés.");
        remembered=adjustments.contains(photoKey());
        displayImage();
    }
    void managePhotos(QWidget *owner) {
        QDialog dlg(owner);
        dlg.resize(680,380);
        dlg.setWindowTitle("Réglages photo mémorisés");
        QVBoxLayout layout(&dlg);
        QLabel count;
        QListWidget list;
        list.setSelectionMode(QAbstractItemView::ExtendedSelection);
        layout.addWidget(&count);
        layout.addWidget(&list);
        auto refresh=[&]{
            list.clear();
            for(auto key:adjustments.childKeys()) {
                auto file=QString::fromUtf8(QByteArray::fromBase64(key.toLatin1(),QByteArray::Base64UrlEncoding));
                auto item=new QListWidgetItem(file,&list);
                item->setData(Qt::UserRole,key);
                item->setToolTip(file);
            }
            list.sortItems();
            count.setText(QString("%1 photo(s) · Les fichiers originaux restent intacts.").arg(list.count()));
        };
        refresh();
        auto buttons=new QDialogButtonBox(QDialogButtonBox::Close);
        layout.addWidget(buttons);
        connect(buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
        for (int mode:{0,1,2}) {
            auto button=buttons->addButton(QStringList{"Oublier la sélection","Nettoyer les absents","Tout oublier"}[mode],QDialogButtonBox::ActionRole);
            connect(button,&QPushButton::clicked,&dlg,[&,mode]{
                QStringList keys;
                for(int i=0;i<list.count();++i) {
                    auto item=list.item(i);
                    if (mode==0 && !item->isSelected()) continue;
                    if (mode==1) {
                        auto file=item->text();
                        if (!file.startsWith(home+"/") || Network::temporary(file)) continue;
                        QFileInfo info(file);
                        auto dir=info.absolutePath();
                        QStorageInfo disk(dir);
                        if (!disk.isReady() || !QList<QByteArray>{"ext4","ext3","xfs","btrfs","f2fs"}.contains(disk.fileSystemType())
                            || QFileInfo(dir).canonicalFilePath()!=dir || !QFileInfo(dir).isReadable() ||
                            !QFileInfo(dir).isExecutable() || info.exists() || info.isSymLink()) continue;
                    }
                    keys<<item->data(Qt::UserRole).toString();
                }
                if (keys.isEmpty()) {QMessageBox::information(&dlg,"Photovisio","Aucun réglage à supprimer.");return;}
                if (QMessageBox::question(&dlg,"Photovisio",QString("Oublier les réglages de %1 photo(s) ?").arg(keys.size()),
                    QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
                for (auto &key:keys) adjustments.remove(key);
                adjustments.sync();
                if (playing>=0 && keys.contains(photoKey())) { remembered=false;edits={};displayImage(); }
                refresh();
            });
        }
        dlg.exec();
    }
    QImage transformed(QImage img,bool before=false) const {
        if (img.isNull()) return {};
        if (crop!=QRectF(0,0,1,1)) img=img.copy(QRectF(crop.x()*img.width(),crop.y()*img.height(),
            crop.width()*img.width(),crop.height()*img.height()).toAlignedRect().intersected(img.rect()));
        if (rotation) img=img.transformed(QTransform().rotate(rotation));
        return before ? img : edits.apply(img);
    }
    QImage fullPhoto() {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        QImageReader reader(path(playing));
        reader.setAutoTransform(true);
        auto image=transformed(reader.read());
        QApplication::restoreOverrideCursor();
        if(image.isNull()) QMessageBox::warning(&viewer,"Photovisio","Impossible de charger l’image en pleine résolution.");
        return image;
    }
    void exportPhoto() {
        auto src=QFileInfo(path(playing));
        QString fmt="JPEG (*.jpg)";
        auto target=QFileDialog::getSaveFileName(&viewer,"Enregistrer sous",src.dir().filePath(src.completeBaseName()+" - copie.jpg"),
            "JPEG (*.jpg);;PNG (*.png);;BMP (*.bmp)",&fmt,QFileDialog::DontConfirmOverwrite);
        if (target.isEmpty()) return;
        if (QFileInfo(target).suffix().isEmpty()) target+="."+fmt.mid(fmt.indexOf('.')+1,3);
        auto image=fullPhoto();
        if (image.isNull()) return;
        QFile file(target);
        if (!file.open(QIODevice::WriteOnly|QIODevice::NewOnly)) {
            QMessageBox::warning(&viewer,"Photovisio","Choisissez un nouveau nom dans un dossier accessible. Aucun fichier ne sera remplacé."); return;
        }
        if (!image.save(&file,QFileInfo(target).suffix().toLatin1().constData(),96) || !file.flush()) {
            file.remove();
            QMessageBox::warning(&viewer,"Photovisio","Échec de l’enregistrement.");
        } else refreshAfterView=true;
    }
    void cropImage() {
        if (original.isNull()) return;
        QDialog dlg(&viewer);
        dlg.setWindowTitle("Recadrer · Dessinez un rectangle");
        QVBoxLayout layout(&dlg);
        struct Selection:QLabel {
            QRubberBand box{QRubberBand::Rectangle,this};
            QPoint start;
            void mousePressEvent(QMouseEvent *e) override {
                start=e->pos();box.setGeometry(QRect(start,QSize()));box.show();
            }
            void mouseMoveEvent(QMouseEvent *e) override {
                box.setGeometry(QRect(start,e->pos()).normalized().intersected(rect()));
            }
        } preview;
        auto pix=QPixmap::fromImage(original.scaled(viewer.size()*0.7,Qt::KeepAspectRatio,Qt::SmoothTransformation));
        preview.setPixmap(pix);
        preview.setFixedSize(pix.size());
        layout.addWidget(&preview);
        QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
        layout.addWidget(&buttons);
        connect(&buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
        connect(&buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
        if (!dlg.exec()) return;
        auto r=preview.box.geometry();
        if(r.width()<3 || r.height()<3) return;
        crop={double(r.x())/pix.width(),double(r.y())/pix.height(),double(r.width())/pix.width(),double(r.height())/pix.height()};
        displayImage();
    }
    void adjustPhoto() {
        if (original.isNull()) return;
        controls->slides->setChecked(false);
        QDialog dlg(&viewer);
        dlg.setWindowTitle("Ajuster l’image");
        dlg.installEventFilter(this);
        QVBoxLayout layout(&dlg);
        auto form=new QFormLayout;
        layout.addLayout(form);
        QStringList labels={"Luminosité","Contraste","Saturation","Gamma","Netteté","Cyan / Rouge","Magenta / Vert","Jaune / Bleu"};
        QList<QSlider*> sliders;
        QCheckBox automatic("Correction automatique"), keep("Appliquer aux photos suivantes");
        QPushButton save("Mémoriser pour cette photo"), forget("Oublier les réglages");
        QTimer debounce;
        debounce.setSingleShot(true);
        connect(&debounce,&QTimer::timeout,&dlg,[&]{displayImage();});
        auto update=[&]{
            save.setEnabled(!edits.neutral() && !Network::temporary(current));
            forget.setEnabled(remembered);
            debounce.start(28);
        };
        for(int i=0;i<labels.size();++i) {
            auto s=new QSlider(Qt::Horizontal);
            sliders<<s;
            s->setMinimumWidth(210);
            s->setRange(i==Corrections::Sharp?0:-100,100);
            form->addRow(labels[i],s);
            connect(s,&QSlider::valueChanged,&dlg,[&,i](int v){edits.level[i]=v;update();});
        }
        auto sync=[&]{
            for(int i=0;i<sliders.size();++i) sliders[i]->setValue(edits.level[i]);
            automatic.setChecked(edits.automatic);
            keep.setChecked(settings.value("keep",false).toBool());
            update();
        };
        layout.addWidget(&automatic);layout.addWidget(&keep);
        layout.addWidget(&save);layout.addWidget(&forget);
        layout.addWidget(new QLabel("L’original reste intact. Maintenez B pour comparer."));
        QDialogButtonBox buttons(QDialogButtonBox::Reset|QDialogButtonBox::Close);
        layout.addWidget(&buttons);
        connect(&automatic,&QCheckBox::toggled,&dlg,[&](bool on){edits.automatic=on;update();});
        connect(&keep,&QCheckBox::toggled,&dlg,[&](bool on){settings.setValue("keep",on);});
        connect(&save,&QPushButton::clicked,&dlg,[&]{remember(true);sync();});
        connect(&forget,&QPushButton::clicked,&dlg,[&]{remember(false);sync();});
        connect(buttons.button(QDialogButtonBox::Reset),&QPushButton::clicked,&dlg,[&]{edits={};sync();});
        connect(&buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
        sync();
        dlg.adjustSize();
        dlg.move(viewer.geometry().topRight()-QPoint(dlg.width()+24,-44));
        comparisonDialog=&dlg;
        dlg.exec();
        comparisonDialog=nullptr;
        comparing=false;displayImage();
    }
    QWidget *comparisonDialog=nullptr;
    bool refreshAfterView=false;
