// Photovisio Linux — GPL-3.0
#pragma once
#include "Catalog.h"

namespace Exif {
inline QString program() { return QStandardPaths::findExecutable("exiftool"); }
inline QStringList arguments(const QString &command) {
    auto args=QProcess::splitCommand(command.trimmed());
    if (!args.isEmpty() && !args.first().startsWith('-')) args.first().prepend('-');
    return args;
}
inline void configure(QWidget *parent,QSettings &settings) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Commandes ExifTool");
    dialog.resize(740,370);
    auto layout=new QVBoxLayout(&dialog);
    auto info=new QLabel("Nommez chaque commande et double-cliquez sur les cellules pour les modifier.\n"
                         "Photovisio ajoute les fichiers sélectionnés. Utilisez des guillemets doubles pour les arguments avec espaces.");
    info->setWordWrap(true);
    layout->addWidget(info);
    auto table=new QTableWidget(0,2);
    table->setHorizontalHeaderLabels({"Nom","Arguments ExifTool"});
    table->horizontalHeader()->setStretchLastSection(true);
    table->setColumnWidth(0,190);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    layout->addWidget(table);
    auto append=[table](QString name,QString args) {
        int row=table->rowCount();
        table->insertRow(row);
        table->setItem(row,0,new QTableWidgetItem(name));
        table->setItem(row,1,new QTableWidgetItem(args));
        table->setCurrentCell(row,0);
    };
    for (auto v:settings.value("exif/commands").toList()) {
        auto m=v.toMap();
        append(m["name"].toString(),m["args"].toString());
    }
    auto buttons=new QDialogButtonBox;
    auto add=buttons->addButton("Ajouter",QDialogButtonBox::ActionRole);
    auto remove=buttons->addButton("Retirer",QDialogButtonBox::ActionRole);
    auto examples=buttons->addButton("Ajouter les exemples",QDialogButtonBox::ActionRole);
    buttons->addButton("Enregistrer",QDialogButtonBox::AcceptRole);
    buttons->addButton("Annuler",QDialogButtonBox::RejectRole);
    layout->addWidget(buttons);
    QObject::connect(add,&QPushButton::clicked,&dialog,[=]{append({},{});table->editItem(table->currentItem());});
    QObject::connect(remove,&QPushButton::clicked,&dialog,[=]{table->removeRow(table->currentRow());});
    QObject::connect(examples,&QPushButton::clicked,&dialog,[=]{
        append("Renommer par date",R"(-filename<DateTimeOriginal -d "%Y%m%d_%H%M%S%%-c.%%e")");
        append("Dates depuis le nom","-filemodifydate<filename -createdate<filename -modifydate<filename -datetimeoriginal<filename -trackcreatedate<filename -trackmodifydate<filename");
    });
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{
        QVariantList values;
        QSet<QString> names;
        for (int i=0;i<table->rowCount();++i) {
            auto name=table->item(i,0)->text().trimmed(), args=table->item(i,1)->text().trimmed();
            if (name.isEmpty() && args.isEmpty()) continue;
            if (name.isEmpty() || names.contains(name) || arguments(args).isEmpty()) {
                QMessageBox::warning(&dialog,"Commande incomplète","Indiquez un nom unique et des arguments pour chaque ligne.");
                return;
            }
            names.insert(name);
            values.append(QVariantMap{{"name",name},{"args",args}});
        }
        settings.setValue("exif/commands",values);
        dialog.accept();
    });
    dialog.exec();
}

// One child process, separate arguments, no command shell. Keep the report
// open until ExifTool has finished writing the selected files.
inline bool run(QWidget *parent,const QStringList &paths,QString name={},QString command={},bool basic=false) {
    if (paths.isEmpty()) return false;
    bool custom=!command.isEmpty();
    if (custom) {
        QMessageBox confirm(QMessageBox::Question,"ExifTool","",QMessageBox::Yes|QMessageBox::No,parent);
        confirm.setTextFormat(Qt::PlainText);
        confirm.setText(QString("Exécuter « %1 » sur %2 fichier(s) ?\n\n%3\n\nLa commande peut modifier les originaux. Pas d’annulation dans Photovisio.").arg(name).arg(paths.size()).arg(command));
        confirm.setDetailedText(paths.join('\n'));
        confirm.setDefaultButton(QMessageBox::Yes);
        confirm.button(QMessageBox::Yes)->setText("Oui");
        confirm.button(QMessageBox::No)->setText("Non");
        if (confirm.exec()!=QMessageBox::Yes) return false;
    }
    QDialog dialog(parent);
    dialog.setWindowTitle(custom ? name : basic?"Métadonnées de base":"Métadonnées complètes");
    dialog.resize(760,500);
    auto layout=new QVBoxLayout(&dialog);
    auto report=new QPlainTextEdit;
    report->setReadOnly(true);
    layout->addWidget(report);
    auto close=new QPushButton("Fermer");
    layout->addWidget(close,0,Qt::AlignRight);
    QObject::connect(close,&QPushButton::clicked,&dialog,&QDialog::accept);
    QStringList args;
    if (basic) {
        QFileInfo f(paths.first());
        report->setPlainText(f.fileName()+"\n"+QLocale().formattedDataSize(f.size())+"   ·   "+f.lastModified().toString("dd/MM/yyyy HH:mm")+
            (kindOf(f)==Kind::Photo?"   ·   "+pixels(dimensions(f.absoluteFilePath())):""));
        args={"-lang","fr","-Make","-Model","-LensModel","-DateTimeOriginal","-CreateDate","-ImageSize","-ExposureTime","-FNumber","-ISO","-FocalLength","-Duration"};
    } else args=custom?arguments(command):QStringList{"-lang","fr","-G1","-a","-u"};
    args.append(paths);
    auto exe=program();
    if (exe.isEmpty()) {
        report->appendPlainText("ExifTool indisponible · paquet libimage-exiftool-perl");
        dialog.exec();
        return false;
    }
    QProcess proc;
    proc.setProcessChannelMode(QProcess::MergedChannels);
    auto progress=new QProgressDialog("ExifTool · traitement en cours…",QString(),0,0,parent);
    progress->setWindowModality(Qt::WindowModal);
    progress->setMinimumDuration(0);
    progress->setValue(0);
    QEventLoop loop;
    QObject::connect(&proc,&QProcess::finished,&loop,&QEventLoop::quit);
    QObject::connect(&proc,&QProcess::errorOccurred,&loop,[&](QProcess::ProcessError e){
        if (e==QProcess::FailedToStart) loop.quit();
    });
    proc.start(exe,args,QIODevice::ReadOnly);
    if (proc.state()!=QProcess::NotRunning) loop.exec();
    delete progress;
    auto output=QString::fromUtf8(proc.readAll());
    if (proc.error()==QProcess::FailedToStart || proc.exitStatus()!=QProcess::NormalExit)
        output+="\n"+proc.errorString();
    else if (proc.exitCode()!=0) output+=QString("\nCode de sortie ExifTool %1").arg(proc.exitCode());
    report->appendPlainText(output);
    report->moveCursor(QTextCursor::Start);
    dialog.exec();
    return custom;
}
}
