// Photovisio Linux — GPL-3.0
#include "Catalog.h"
#include "../common/Slideshow.h"
#include "Controls.h"
#include "Exif.h"
#include "Network.h"
#include <clocale>
#include <QtPrintSupport>
#include "Corrections.h"

static QImage decode(const QString &path, QSize bounds) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    auto size = reader.size();
    if (reader.transformation() & QImageIOHandler::TransformationRotate90) bounds.transpose();
    if (size.isValid() && (size.width()>bounds.width() || size.height()>bounds.height()))
        reader.setScaledSize(size.scaled(bounds, Qt::KeepAspectRatio));
    return reader.read();
}

class Browser : public QMainWindow {
    QFileSystemModel *folders = new QFileSystemModel(this);
    QTreeView *tree = new QTreeView;
    QTreeView *rootTree = new QTreeView;
    QWidget *sidebar = new QWidget;
    Catalog catalog;
    QListView *grid = new QListView;
    QTreeView *details = new QTreeView;
    QStackedWidget *views = new QStackedWidget;
    QLineEdit *search = new QLineEdit;
    QComboBox *filter = new QComboBox;
    QComboBox *sort = new QComboBox;
    QAction *reverse = nullptr, *toggleView = nullptr, *toggleTree = nullptr;
    QFileInfoList entries;
    QHash<QString,QSize> sizes;
    QSet<int> measuring;
    QStringList history;
    int cursor=-1;
    int tile=176;
    bool sortingSizes=false;
    int interval=4;
    QTimer slideTimer, hideTimer;
    int rotation=0;
    QImage original;
    QLineEdit *address = new QLineEdit;
    QStackedWidget viewer;
    QLabel *photo = new QLabel;
    Player *surface = new Player;
    Controls *controls = new Controls(&viewer,surface);
    QString current;
    int playing = -1;
    int generation = 0, request = 0;
    QTimer lazy;
    QThreadPool thumbs;
    QSet<int> loaded;
    const QString home = QDir::home().canonicalPath();
    QSettings settings{QSettings::IniFormat,QSettings::UserScope,"Photovisio","Photovisio"};
    QListWidget *favorites = new QListWidget;
    QAction *star = nullptr;
    QStringList bookmarks = settings.value("favorites").toStringList();
    int wheel = 0;
    PlaybackOptions playback;

    Network network{settings};
    int albumToken=0;
    void updateStar() {
        star->setEnabled(!Network::temporary(current));
        bool saved = bookmarks.contains(current);
        star->setText(saved ? "★" : "☆");
        star->setToolTip(saved ? "Retirer des favoris" : "Ajouter ce dossier aux favoris");
    }
    void refreshFavorites() {
        favorites->clear();
        for (const auto &dir : bookmarks) {
            if (!QDir::isAbsolutePath(dir)) continue;
            auto item = new QListWidgetItem(QFileInfo(dir).fileName(),favorites);
            item->setData(Qt::UserRole,dir);
            item->setToolTip(dir);
        }
        favorites->setVisible(favorites->count()>0);
        favorites->setFixedHeight(qMin(6,favorites->count())*26+4);
        updateStar();
    }
    void toggleBookmark(const QString &dir) {
        if (dir.isEmpty() || Network::temporary(dir)) return;
        if (!bookmarks.removeAll(dir)) bookmarks.append(dir);
        settings.setValue("favorites",bookmarks);
        refreshFavorites();
    }

    QAbstractItemView *view() const { return static_cast<QAbstractItemView*>(views->currentWidget()); }
    QString path(int row) const { return catalog.rows.at(row).file.absoluteFilePath(); }
    int row() const { return view()->currentIndex().row(); }
    void select(int i) {
        if (i<0 || i>=catalog.rowCount()) return;
        auto idx=catalog.index(i,0);
        view()->selectionModel()->setCurrentIndex(idx,QItemSelectionModel::ClearAndSelect|QItemSelectionModel::Rows);
        view()->scrollTo(idx);
    }
    QStringList selection(bool filesOnly=false) const {
        if (playing>=0) return {path(playing)};
        QStringList selected;
        for (auto idx:view()->selectionModel()->selectedIndexes())
            if (idx.column()==0 && (!filesOnly || catalog.rows.at(idx.row()).kind!=Kind::Folder)) selected<<path(idx.row());
        return selected;
    }
    void status() {
        int n=catalog.playlist.size();
        statusBar()->showMessage(QString("  %1 éléments    ·    %2 médias    ·    %3 sélectionné(s)%4")
            .arg(catalog.rowCount()).arg(n).arg(selection().size())
            .arg(sortingSizes?"    ·    Lecture des dimensions…":""));
    }
    void previews() {
        if (playing>=0 || catalog.rows.isEmpty()) return;
        bool list=view()==details;
        int cols=list?1:qMax(1,grid->viewport()->width()/tile);
        int height=tile*7/8;
        int start=list?qMax(0,details->indexAt(QPoint(2,2)).row()):grid->verticalScrollBar()->value()/height*cols;
        int last=qMin(catalog.rowCount(),start+(list?details->height()/20+5:cols*(grid->height()/height+3)));
        for (int i:loaded.values()) {
            if (list || i<start-cols || i>=last) {
                catalog.rows[i].preview={};
                loaded.remove(i);
                catalog.changed(i,Catalog::Name);
            }
        }
        for (int i=start;i<last;i++) {
            auto &r=catalog.rows[i];
            if (r.kind!=Kind::Photo) continue;
            if (list) {
                if (r.measured || measuring.contains(i) || sortingSizes) continue;
                measuring.insert(i);
                auto job=new QFutureWatcher<QSize>(this);
                connect(job,&QFutureWatcher<QSize>::finished,this,[this,job,i,g=generation]{
                    job->deleteLater();
                    if (generation!=g) return;
                    measuring.remove(i);
                    auto &entry=catalog.rows[i];
                    entry.measured=true;
                    entry.size=job->result();
                    sizes.insert(entry.file.fileName(),entry.size);
                    catalog.changed(i,Catalog::Resolution);
                });
                job->setFuture(QtConcurrent::run(&thumbs,dimensions,path(i)));
            } else if (!loaded.contains(i)) {
                loaded.insert(i);
                auto job=new QFutureWatcher<QImage>(this);
                connect(job,&QFutureWatcher<QImage>::finished,this,[this,job,i,g=generation]{
                    job->deleteLater();
                    if (generation!=g || !loaded.contains(i)) return;
                    auto image=job->result();
                    if (!image.isNull()) catalog.rows[i].preview=QPixmap::fromImage(image);
                    catalog.changed(i,Catalog::Name);
                });
                job->setFuture(QtConcurrent::run(&thumbs,decode,path(i),grid->iconSize()));
            }
        }
    }
    void rebuild(bool preserve=true) {
        if (playing>=0) return;
        QStringList selected=preserve?selection():QStringList();
        QString focus=preserve && row()>=0 ? path(row()) : QString();
        ++generation;
        loaded.clear();
        measuring.clear();
        sortingSizes=false;
        auto col=sort->currentIndex();
        bool descending=reverse->isChecked();
        details->header()->setSortIndicator(col,descending?Qt::DescendingOrder:Qt::AscendingOrder);
        reverse->setText(descending?"↓":"↑");
        catalog.rebuild(entries,filter->currentIndex(),search->text().trimmed(),col,descending,sizes);
        QSet<QString> keep(selected.begin(),selected.end());
        QItemSelection restored;
        QStringList todo;
        for (int i=0;i<catalog.rowCount();++i) {
            const auto &r=catalog.rows.at(i);
            if (keep.contains(path(i))) restored.select(catalog.index(i,0),catalog.index(i,Catalog::Columns-1));
            if (path(i)==focus) view()->selectionModel()->setCurrentIndex(catalog.index(i,0),QItemSelectionModel::NoUpdate);
            if (col==Catalog::Resolution && !r.measured && r.kind==Kind::Photo) todo<<path(i);
        }
        view()->selectionModel()->select(restored,QItemSelectionModel::ClearAndSelect);
        if (row()>=0) view()->scrollTo(catalog.index(row(),0));
        if (!todo.isEmpty()) {
            sortingSizes=true;
            auto job=new QFutureWatcher<QHash<QString,QSize>>(this);
            connect(job,&QFutureWatcherBase::finished,this,[this,job,g=generation]{
                job->deleteLater();
                if (g!=generation) return;
                sizes.insert(job->result());
                sortingSizes=false;
                if (playing<0) rebuild();
            });
            job->setFuture(QtConcurrent::run(&thumbs,[todo]{
                QHash<QString,QSize> out;
                for (auto &p:todo) out.insert(QFileInfo(p).fileName(),dimensions(p));
                return out;
            }));
        }
        status();
        lazy.start();
    }
    void folder(QString dir,QString selected={},bool record=true,const QFileInfoList *prefetched=nullptr) {
        if (playing>=0) return;
        QFileInfo info(dir);
        auto resolved=info.canonicalFilePath();
        if (resolved.isEmpty() || !info.isDir() || !info.isReadable() || !info.isExecutable()) {
            statusBar()->showMessage("Dossier inaccessible");
            address->setText(current);
            return;
        }
        bool changed=current!=resolved;
        if (changed) {
            QSignalBlocker block(search);
            search->clear();
            if (record) {
                while (history.size()>cursor+1) history.removeLast();
                history<<resolved;
                ++cursor;
            }
        }
        current=resolved;
        if (!Network::temporary(current)) settings.setValue("lastFolder",current);
        address->setText(current);
        updateStar();
        bool personal=current==home || current.startsWith(home+"/");
        auto target=personal?tree:rootTree;
        if (!personal) rootToggle->setChecked(true);
        auto index=folders->index(current);
        if (index==target->rootIndex()) index={};
        target->setCurrentIndex(index);
        if (index.isValid()) target->scrollTo(index);
        sizes.clear();
        entries=prefetched?*prefetched:QDir(current).entryInfoList(QDir::AllDirs|QDir::Files|QDir::NoDotAndDotDot|QDir::NoSymLinks,QDir::NoSort);
        if (!selected.isEmpty()) {
            QSignalBlocker block(filter);
            filter->setCurrentIndex(Catalog::Media);
        }
        rebuild(!changed);
        if (!selected.isEmpty()) for (int i:catalog.playlist)
            if (path(i)==selected) {open(i);break;}
    }
    void travel(int delta) {
        int n=cursor+delta;
        if (n<0 || n>=history.size()) return;
        folder(history[n],{},false);
        if (current==history[n]) cursor=n;
    }
    QToolButton *rootToggle=new QToolButton;
    void armSlide() {
        slideTimer.stop();
        if (playing<0 || !controls->slides->isChecked()) return;
        if (viewer.currentWidget()==photo) {
            if (!original.isNull() || !photo->text().isEmpty()) slideTimer.start(interval*1000);
        }
        else if (surface->atEnd()) slideTimer.start(1);
    }
    void advance(int count,bool timed=false) {
        const auto &list=catalog.playlist;
        if (list.isEmpty()) return;
        int pos=list.indexOf(playing);
        int target=qBound(0,pos+count,int(list.size())-1);
        if (target!=pos) open(list[target]);
        else if (timed && controls->slides->isChecked()) {
            if (settings.value("nextFolder",false).toBool()) nextAlbum();
            else controls->slides->setChecked(false);
        }
    }
    void nextAlbum() {
        auto parent=QFileInfo(current).absolutePath();
        if (current==parent || parent=="/mnt/photovisio") {
            controls->slides->setChecked(false);
            return;
        }
        auto task=new QFutureWatcher<QPair<QString,QFileInfoList>>(this);
        int token=++albumToken;
        connect(task,&QFutureWatcherBase::finished,this,[this,task,token,id=request] {
            task->deleteLater();
            if (id!=request || token!=albumToken || !controls->slides->isChecked()) return;
            auto next=task->result();
            if (next.first.isEmpty()) {controls->slides->setChecked(false);return;}
            int old=playing;
            playing=-1;
            folder(next.first,{},true,&next.second);
            if (current!=next.first) {
                playing=old;
                controls->slides->setChecked(false);
                return;
            }
            if (catalog.playlist.isEmpty()) {back();return;}
            open(catalog.playlist.first());
        });
        task->setFuture(QtConcurrent::run([dir=current,parent,mode=filter->currentIndex()]()->QPair<QString,QFileInfoList>{
            auto siblings=QDir(parent).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks,QDir::NoSort);
            QCollator collator(QLocale(QLocale::French));
            collator.setCaseSensitivity(Qt::CaseInsensitive);
            collator.setNumericMode(true);
            std::sort(siblings.begin(),siblings.end(),[&](const QFileInfo &a,const QFileInfo &b){
                int cmp=collator.compare(a.fileName(),b.fileName());
                return cmp?cmp<0:a.fileName()<b.fileName();
            });
            QFileInfoList files;
            auto next=pv::nextAlbum(siblings,
                [&](const QFileInfo &sibling){ return sibling.absoluteFilePath()==dir; },
                [&](const QFileInfo &sibling){
                    if (!sibling.isReadable() || !sibling.isExecutable()) return false;
                    files=QDir(sibling.absoluteFilePath()).entryInfoList(
                        QDir::AllDirs|QDir::Files|QDir::NoDotAndDotDot|QDir::NoSymLinks,QDir::NoSort);
                    return std::any_of(files.cbegin(),files.cend(),[&](const QFileInfo &file){
                        return pv::playable(kindOf(file),pv::Filter(mode));
                    });
                });
            if (next==siblings.cend()) return {};
            return {next->absoluteFilePath(),files};
        }));
    }
#include "Editing.inc"
#include "FileActions.inc"
#include "ViewingMenu.inc"
    void displayImage() {
        if (original.isNull()) return;
        auto image=transformed(original,comparing);
        if (image.isNull()) return;
        controls->name->setText(QFileInfo(path(playing)).fileName()+(remembered?"  ·  Réglages mémorisés":""));
        auto bounds=viewer.size()*viewer.devicePixelRatioF();
        auto size=image.size();
        if (settings.value("enlarge",false).toBool() || image.width()>bounds.width() || image.height()>bounds.height())
            size.scale(bounds,Qt::KeepAspectRatio);
        if (size*zoom!=image.size()) image=image.scaled(size*zoom,Qt::KeepAspectRatio,Qt::SmoothTransformation);
        auto pix=QPixmap::fromImage(image);
        pix.setDevicePixelRatio(viewer.devicePixelRatioF());
        photo->setPixmap(pix);
    }
#include "Viewer.inc"
#include "Explorer.inc"
public:
    Browser() {
        setWindowTitle("Photovisio");
        resize(1100,680);
        thumbs.setMaxThreadCount(2);
        lazy.setSingleShot(true);
        lazy.setInterval(45);
        connect(&lazy,&QTimer::timeout,this,[this]{previews();});
        auto main=new QWidget;
        auto layout=new QVBoxLayout(main);
        layout->setContentsMargins(0,0,0,0);
        layout->setSpacing(0);
        layout->addWidget(search);
        auto split=new QSplitter;
        layout->addWidget(split,1);
        setCentralWidget(main);
        auto mode=settings.value("video/decoder","auto-safe").toString();
        if (QStringList{"auto-safe","vaapi","vaapi-copy","no"}.contains(mode)) playback.decoder=mode;
        playback.light=settings.value("video/light",true).toBool();
        initBar();
        initSidebar(split);
        initViews(split);
        updateView(toggleView->isChecked());
        initViewer();
        refreshFavorites();
    }
    ~Browser() override {
        settings.setValue("columns",details->header()->saveState());
        surface->onEnd={};
        surface->onError={};
        surface->controls={};
    }
    void start(QString arg) {
        show();
        if (arg.isEmpty() && settings.value("resume",false).toBool()) arg=settings.value("lastFolder").toString();
        if (arg.isEmpty()) arg=settings.value("startup",home).toString();
        if (!QFileInfo(arg).exists()) arg=home;
        QFileInfo chosen(arg.isEmpty()?home:arg);
        if (chosen.isFile()) folder(chosen.absolutePath(),chosen.absoluteFilePath());
        else folder(chosen.absoluteFilePath());
        if (current.isEmpty()) folder(home);
        view()->setFocus();
    }
#ifdef PV_SMOKE
    void smoke() {
#include "Smoke.inc"
    }
#endif
};

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    std::setlocale(LC_NUMERIC,"C");
    app.setWindowIcon(QIcon(":/photovisio.png"));
    app.setStyle("Fusion");
    app.setStyleSheet("QWidget{background:#202227;color:#eef0f4;font-size:13px;}"
        "QListView,QTreeView{background:#18191d;alternate-background-color:#202227;border:none;}"
        "QHeaderView::section,QComboBox,QSpinBox,QPushButton{background:#30333b;border:1px solid #444854;padding:5px;}"
        "QMenu{background:#242730;border:1px solid #41454f;padding:4px;} QMenu::item{padding:5px 20px;}"
        "QMenu::item:selected,QPushButton:hover{background:#355673;} QMenu::item:disabled{color:#969eae;}"
        "QListWidget{background:#18191d;border:none;} QTreeView{border:none;}"
        "QTreeView::item{height:25px;} QListWidget#favorites::item{height:26px;padding-left:9px;} QAbstractItemView::item:selected{background:#24435c;}"
        "QAbstractItemView::item:hover{background:#31343c;} QToolBar{spacing:6px;padding:4px;border:none;}"
        "QLineEdit{background:#2b2e35;border:1px solid #393c43;padding:5px;border-radius:4px;}"
        "QToolButton{padding:5px;} QToolButton:hover{background:#31343c;}");
    Browser window;
    window.start(app.arguments().value(1));
#ifdef PV_SMOKE
    window.smoke();
#endif
    return app.exec();
}
