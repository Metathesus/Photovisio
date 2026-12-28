// Photovisio Linux — GPL-3.0
#pragma once
#include <QtWidgets>
#include <QtConcurrent>
#include "../common/MediaRules.h"

using Kind = pv::Kind;
inline QIcon playIcon() {
    QPixmap pm(64,64);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#21699e"));
    p.drawEllipse(1,1,62,62);
    p.setBrush(Qt::white);
    p.drawPolygon(QPolygon{{24,16},{24,48},{49,32}});
    return QIcon(pm);
}
class TileDelegate final : public QStyledItemDelegate {
    QListView *grid;
public:
    explicit TileDelegate(QListView *view):QStyledItemDelegate(view),grid(view) {}
    QSize sizeHint(const QStyleOptionViewItem &,const QModelIndex &) const override {
        return grid->gridSize()-QSize(4,4);
    }
    void paint(QPainter *p,const QStyleOptionViewItem &opt,const QModelIndex &idx) const override {
        auto rect=opt.rect;
        p->save();
        if (opt.state&QStyle::State_Selected) p->fillRect(rect,QColor("#24435c"));
        else if (opt.state&QStyle::State_MouseOver) p->fillRect(rect,QColor("#31343c"));
        auto box=rect.adjusted(6,5,-6,-27);
        auto icon=qvariant_cast<QIcon>(idx.data(Qt::DecorationRole));
        icon.paint(p,box,Qt::AlignCenter);
        p->setPen(QColor("#eef0f4"));
        p->drawText(QRect(rect.left()+4,rect.bottom()-24,rect.width()-8,22),Qt::AlignCenter,
                    opt.fontMetrics.elidedText(idx.data().toString(),Qt::ElideMiddle,rect.width()-10));
        p->restore();
    }
};
inline const QStringList movies = [] {
    QStringList names;
    for (auto type : pv::videoTypes)
        if (!type.windowsOnly) names << QString::fromLatin1(type.suffix.data(), type.suffix.size());
    return names;
}();
inline Kind kindOf(const QFileInfo &file) {
    if (file.isDir()) return Kind::Folder;
    static const auto formats = QImageReader::supportedImageFormats();
    auto ext=file.suffix().toLower();
    if (movies.contains(ext)) return Kind::Video;
    return formats.contains(ext.toLatin1()) ? Kind::Photo : Kind::Other;
}
inline QSize dimensions(const QString &path) {
    QImageReader reader(path);
    auto size=reader.size();
    if (reader.transformation() & QImageIOHandler::TransformationRotate90) size.transpose();
    return size;
}
inline QString pixels(QSize size) {
    return size.isValid() ? QString("%1 × %2").arg(size.width()).arg(size.height()) : "—";
}

// The grid and detail view share row order, selection and thumbnail lifetime.
class Catalog final : public QAbstractTableModel {
public:
    enum Column { Name, Type, Size, Modified, Created, Resolution, Columns };
    static constexpr int Media = int(pv::Filter::Media), Photos = int(pv::Filter::Photos),
                         Videos = int(pv::Filter::Videos), All = int(pv::Filter::All);
    struct Entry {
        QFileInfo file;
        Kind kind;
        QIcon preview;
        QSize size;
        bool measured=false;
        bool media() const { return pv::playable(kind); }
    };
    QList<Entry> rows;
    QList<int> playlist;
    const QStringList headings{"Nom","Type","Taille","Modification","Création","Résolution"};
    const QIcon folderIcon=qApp->style()->standardIcon(QStyle::SP_DirIcon);
    const QIcon videoIcon=playIcon();
    const QIcon otherIcon=qApp->style()->standardIcon(QStyle::SP_FileIcon);
    Qt::ItemFlags flags(const QModelIndex &i) const override {
        return QAbstractTableModel::flags(i) | (i.isValid()?Qt::ItemIsDragEnabled:Qt::NoItemFlags);
    }
    Qt::DropActions supportedDragActions() const override {return Qt::CopyAction|Qt::MoveAction;}
    QStringList mimeTypes() const override {return {"text/uri-list"};}
    QMimeData *mimeData(const QModelIndexList &indexes) const override {
        auto data=new QMimeData;
        QList<QUrl> urls;
        for(auto i:indexes) if (i.column()==0) urls<<QUrl::fromLocalFile(rows.at(i.row()).file.absoluteFilePath());
        data->setUrls(urls);
        return data;
    }
    int rowCount(const QModelIndex &p={}) const override {return p.isValid()?0:rows.size();}
    int columnCount(const QModelIndex &p={}) const override {return p.isValid()?0:Columns;}
    QVariant headerData(int col,Qt::Orientation dir,int role) const override {
        if (role==Qt::DisplayRole && dir==Qt::Horizontal) return headings.value(col);
        return {};
    }
    QVariant data(const QModelIndex &i,int role) const override {
        if (!i.isValid()) return {};
        const auto &r=rows.at(i.row());
        const auto &f=r.file;
        if (role==Qt::ToolTipRole) return f.fileName();
        if (role==Qt::DecorationRole && i.column()==Name) {
            switch(r.kind) {
            case Kind::Folder:return folderIcon;
            case Kind::Video:return videoIcon;
            case Kind::Other:return otherIcon;
            default:return r.preview;
            }
        }
        if (role!=Qt::DisplayRole) return {};
        switch(i.column()) {
        case Name:return f.fileName();
        case Type:return f.isDir()?QString("Dossier"):f.suffix().toUpper();
        case Size:return f.isDir()?QString():QLocale().formattedDataSize(f.size());
        case Modified:return f.lastModified().toString("dd/MM/yyyy HH:mm");
        case Created:return f.birthTime().isValid()?f.birthTime().toString("dd/MM/yyyy HH:mm"):QString("—");
        case Resolution:return r.kind==Kind::Photo ? (r.measured?pixels(r.size):QString("…")) : QString();
        }
        return {};
    }
    void rebuild(const QFileInfoList &files,int filter,QString query,int column,bool reverse,
                 const QHash<QString,QSize> &sizes) {
        beginResetModel();
        rows.clear();
        playlist.clear();
        for (auto &file : files) {
            Kind kind=kindOf(file);
            if (!file.fileName().contains(query,Qt::CaseInsensitive)) continue;
            if (!pv::visible(kind, pv::Filter(filter))) continue;
            auto size=sizes.constFind(file.fileName());
            rows.append(Entry{file,kind,{},size==sizes.end()?QSize():size.value(),size!=sizes.end()});
        }
        QCollator collator;
        collator.setNumericMode(true);
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        auto cmp=[](auto a,auto b){return a<b?-1:a>b?1:0;};
        std::stable_sort(rows.begin(),rows.end(),[&](const Entry &a,const Entry &b){
            if (a.file.isDir()!=b.file.isDir()) return a.file.isDir();
            int order=0;
            switch(column) {
            case Type:order=collator.compare(a.file.suffix(),b.file.suffix()); break;
            case Size:order=cmp(a.file.size(),b.file.size()); break;
            case Modified:order=cmp(a.file.lastModified(),b.file.lastModified()); break;
            case Created:order=cmp(a.file.birthTime(),b.file.birthTime()); break;
            case Resolution:order=cmp(qint64(a.size.width())*a.size.height(),qint64(b.size.width())*b.size.height()); break;
            }
            if (!order) order=collator.compare(a.file.fileName(),b.file.fileName());
            return reverse ? order>0 : order<0;
        });
        for (int i=0;i<rows.size();++i) if (rows[i].media()) playlist.append(i);
        endResetModel();
    }
    void changed(int row,int column) {
        emit dataChanged(index(row,column),index(row,column));
    }
};
