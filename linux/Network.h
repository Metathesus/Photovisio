// Photovisio Linux — GPL-3.0
#pragma once
#include <QtWidgets>
#include <functional>

class Network final : public QObject {
    struct Session {
        QProcess *process;
        QString point;
        bool readOnly;
    };
    QSettings &prefs;
    QMap<QString,Session> live;
    QStringList saved;
    static QString key(QString path,QString user) { return path+'\n'+user; }
    static QString remote(const QString &id) { return id.section('\n',0,0); }
    static QString user(const QString &id) { return id.section('\n',1); }
    static QString label(const QString &id) { return remote(id)+"   ·   "+user(id); }
    void store() {
        QVariantList items;
        for (auto &id:saved) items<<QVariantMap{{"path",remote(id)},{"user",user(id)}};
        if (items.isEmpty()) prefs.remove("network/history");
        else prefs.setValue("network/history",items);
        prefs.sync();
        refresh();
    }
    void refresh() {
        list.clear();
        QStringList ids=saved;
        for (const auto &id:live.keys()) if (!ids.contains(id)) ids<<id;
        for (const auto &id:ids) {
            auto item=new QStandardItem((live.contains(id)?"●  ":"○  ")+label(id));
            item->setData(id,Qt::UserRole);
            item->setEditable(false);
            auto text=label(id);
            if (live.contains(id)) {
                auto s=live.value(id);
                text+="\n"+s.point+(s.readOnly?" · Lecture seule":"");
                item->setForeground(QColor("#83d6af"));
            }
            item->setToolTip(text);
            list.appendRow(item);
        }
        if (updated) updated();
    }
    static void stop(QProcess *p) {
        p->closeWriteChannel();
        if (p->state()!=QProcess::NotRunning && !p->waitForFinished(4500)) {
            p->terminate();
            p->waitForFinished(4000);
        }
        p->deleteLater();
    }
    void unmount(const QString &id) {
        if (!live.contains(id)) return;
        auto s=live.take(id);
        disconnect(s.process,nullptr,this,nullptr);
        if (leaving) leaving(s.point);
        stop(s.process);
        refresh();
    }
public:
    QStandardItemModel list;
    std::function<void()> updated;
    std::function<void(QString)> leaving;
    explicit Network(QSettings &settings):prefs(settings) {
        for (auto value:prefs.value("network/history").toList()) {
            auto m=value.toMap();
            QString path=m["path"].toString(), account=m["user"].toString();
            if (path.startsWith("//") && !account.isEmpty() && !path.contains('\n') && !account.contains('\n'))
                saved<<key(path,account);
        }
        saved.removeDuplicates();
        refresh();
    }
    ~Network() override {
        updated={};
        leaving={};
        for (auto id:live.keys()) unmount(id);
    }
    static bool temporary(const QString &dir) {
        return dir=="/mnt/photovisio" || dir.startsWith("/mnt/photovisio/");
    }
    QString ask(QWidget *parent,QString id={}) {
        if (live.contains(id)) return live.value(id).point;
        QDialog dlg(parent);
        dlg.setWindowTitle("Connexion SMB");
        dlg.setMinimumWidth(470);
        auto form=new QFormLayout(&dlg);
        form->setContentsMargins(22,20,22,18);
        form->setVerticalSpacing(12);
        auto path=new QLineEdit(remote(id));
        path->setPlaceholderText("//serveur/partage/sous-dossier");
        auto account=new QLineEdit(user(id));
        account->setPlaceholderText("Utilisateur ou DOMAINE\\utilisateur");
        auto password=new QLineEdit;
        password->setEchoMode(QLineEdit::Password);
        auto readonly=new QCheckBox("Lecture seule");
        readonly->setChecked(true);
        form->addRow("Dossier distant",path);
        form->addRow("Utilisateur",account);
        form->addRow("Mot de passe",password);
        form->addRow(readonly);
        auto note=new QLabel("Le mot de passe n’est pas enregistré. Le partage sera démonté à la fermeture de Photovisio.");
        note->setWordWrap(true);
        note->setMinimumHeight(44);
        note->setStyleSheet("color:#b4c6dc");
        form->addRow(note);
        auto buttons=new QDialogButtonBox;
        auto go=buttons->addButton("Connecter",QDialogButtonBox::AcceptRole);
        go->setDefault(true);
        buttons->addButton("Annuler",QDialogButtonBox::RejectRole);
        form->addRow(buttons);
        QString point;
        QProcess *pending=nullptr;
        auto fail=[&](QString message){
            if (pending) {
                pending->disconnect(&dlg);
                pending->deleteLater();
                pending=nullptr;
            }
            note->setText(message);
            for (auto field:QList<QWidget*>{path,account,password,readonly,go}) field->setEnabled(true);
            password->setFocus();
        };
        connect(buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
        connect(buttons,&QDialogButtonBox::accepted,&dlg,[&]{
            if (pending) return;
            auto dir=path->text().trimmed().replace('\\','/');
            if (dir.startsWith("smb://",Qt::CaseInsensitive)) dir=dir.mid(4);
            while (dir.endsWith('/')) dir.chop(1);
            auto login=account->text().trimmed();
            const auto parts=dir.mid(2).split('/');
            if (!dir.startsWith("//") || parts.size()<2 || parts.contains("") || parts.contains("..") ||
                parts.contains(".") || parts.first().contains('@') || login.isEmpty()) {
                fail("Indiquez //serveur/partage ou //serveur/partage/sous-dossier et votre nom d’utilisateur.");
                return;
            }
            auto entry=key(dir,login);
            if (live.contains(entry)) {point=live.value(entry).point;dlg.accept();return;}
            for (auto field:QList<QWidget*>{path,account,password,readonly,go}) field->setDisabled(true);
            note->setText("Connexion au partage…");
            auto p=new QProcess(this);
            pending=p;
            p->setStandardErrorFile(QProcess::nullDevice());
            auto packet=QJsonDocument(QJsonObject{{"path",dir},{"user",login},{"password",password->text()},
                                                  {"readonly",readonly->isChecked()}}).toJson(QJsonDocument::Compact);
            password->clear();
            connect(p,&QProcess::readyReadStandardOutput,&dlg,[&,entry,p]{
                if (!p->canReadLine()) return;
                auto line=QString::fromUtf8(p->readLine()).trimmed();
                if (!line.startsWith("/mnt/photovisio/smb-")) {
                    p->setProperty("error",line);
                    return;
                }
                point=line;
                pending=nullptr;
                p->disconnect(&dlg);
                live.insert(entry,{p,point,readonly->isChecked()});
                connect(p,&QProcess::finished,this,[this,entry,p]{
                    auto s=live.take(entry);
                    if (leaving) leaving(s.point);
                    refresh();
                    p->deleteLater();
                });
                saved.removeAll(entry);
                saved.prepend(entry);
                store();
                dlg.accept();
            });
            connect(p,&QProcess::finished,&dlg,[&,p]{
                auto msg=p->property("error").toString();
                if (msg=="login") fail("Connexion refusée ou partage inaccessible. Vérifiez le chemin, le réseau et les identifiants.");
                else if (msg=="timeout") fail("Le serveur ne répond pas. Vérifiez son nom ou son adresse IP.");
                else if (msg=="invalid") fail("Chemin ou nom d’utilisateur invalide.");
                else fail("Montage impossible. Vérifiez rclone, FUSE 3 et /mnt/photovisio.");
            });
            connect(p,&QProcess::errorOccurred,&dlg,[&](QProcess::ProcessError e){
                if (e==QProcess::FailedToStart) fail("Impossible de démarrer le service de montage.");
            });
            p->start("/usr/bin/python3",{"-I","-B",QCoreApplication::applicationDirPath()+"/../lib/photovisio/smb.py"});
            if (pending) p->write(packet+'\n');
            packet.fill(0);
        });
        if (!id.isEmpty()) password->setFocus();
        dlg.exec();
        if (pending) {
            pending->disconnect(&dlg);
            pending->closeWriteChannel();
            connect(pending,&QProcess::finished,pending,&QObject::deleteLater);
        }
        return point;
    }
    void populate(QWidget *page,bool viewing) {
        auto layout=new QVBoxLayout(page);
        auto add=new QPushButton("+  Ajouter un point de montage…");
        layout->addWidget(add,0,Qt::AlignLeft);
        auto history=new QListView;
        history->setModel(&list);
        history->setSelectionMode(QAbstractItemView::ExtendedSelection);
        layout->addWidget(new QLabel("Montages et historique   ·   ● connecté    ○ déconnecté"));
        layout->addWidget(history);
        auto line=new QHBoxLayout;
        layout->addLayout(line);
        auto action=new QPushButton("Connecter");
        auto remove=new QPushButton("Oublier la sélection");
        auto clear=new QPushButton("Tout oublier");
        for (auto b:{action,remove,clear}) line->addWidget(b);
        auto help=new QLabel("Ctrl ou Maj pour sélectionner plusieurs entrées. Oublier un chemin n’interrompt pas un montage actif. Les actions réseau sont immédiates.");
        help->setWordWrap(true);
        help->setStyleSheet("color:#a7b6c8");
        layout->addWidget(help);
        auto update=[=]{
            auto rows=history->selectionModel()->selectedRows();
            auto id=rows.value(0).data(Qt::UserRole).toString();
            bool active=live.contains(id);
            action->setText(active?"Déconnecter":"Connecter");
            action->setEnabled(rows.size()==1 && !(active && viewing));
            remove->setEnabled(std::any_of(rows.begin(),rows.end(),[this](QModelIndex i){
                return saved.contains(i.data(Qt::UserRole).toString());
            }));
            clear->setEnabled(!saved.isEmpty());
        };
        connect(history->selectionModel(),&QItemSelectionModel::selectionChanged,page,update);
        connect(&list,&QAbstractItemModel::modelReset,page,update);
        connect(&list,&QAbstractItemModel::rowsInserted,page,update);
        connect(add,&QPushButton::clicked,page,[this,page]{ask(page);});
        connect(action,&QPushButton::clicked,page,[this,history,page]{
            auto id=history->selectionModel()->selectedRows().value(0).data(Qt::UserRole).toString();
            if (live.contains(id)) unmount(id); else ask(page,id);
        });
        connect(remove,&QPushButton::clicked,page,[this,history]{
            for (auto i:history->selectionModel()->selectedRows()) saved.removeAll(i.data(Qt::UserRole).toString());
            store();
        });
        connect(clear,&QPushButton::clicked,page,[this,page]{
            if (QMessageBox::question(page,"Réseau","Effacer tous les chemins et utilisateurs de l’historique ?",
                                      QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes) {
                saved.clear();
                store();
            }
        });
        update();
    }
};
