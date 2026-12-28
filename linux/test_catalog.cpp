// Photovisio Linux — GPL-3.0
#include "Catalog.h"
#include "Corrections.h"

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QLocale::setDefault(QLocale(QLocale::French, QLocale::France));
    QTemporaryDir tmp;
    QDir album(tmp.path());
    if (!tmp.isValid() || !album.mkdir("Jour") ||
        !QFile(tmp.filePath("clip.MP4")).open(QIODevice::WriteOnly) ||
        !QFile(tmp.filePath("notes.txt")).open(QIODevice::WriteOnly)) return 1;
    QImage photo(32, 16, QImage::Format_ARGB32);
    photo.fill(Qt::gray);
    for (auto file : {"photo10.png", "photo2.PNG"})
        if (!photo.save(tmp.filePath(file), "PNG")) return 1;

    int failures = 0;
    auto check = [&](bool ok, const char *label) {
        if (!ok) { qCritical() << label; ++failures; }
    };
    auto files = album.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot);
    Catalog catalog;
    catalog.rebuild(files, Catalog::Media, {}, Catalog::Name, false, {});
    check(catalog.rowCount() == 4 && catalog.rows.first().kind == Kind::Folder &&
          catalog.playlist == QList<int>{1,2,3}, "Folders stay visible but out of the playlist");
    catalog.rebuild(files, Catalog::Photos, "PHOTO", Catalog::Name, false, {});
    check(catalog.rowCount() == 2 && catalog.rows.first().file.fileName() == "photo2.PNG",
          "Case-insensitive search and natural sort");
    check(dimensions(tmp.filePath("photo2.PNG")) == photo.size(), "Read image dimensions");
    catalog.rebuild(files, Catalog::Videos, {}, Catalog::Name, true, {});
    check(catalog.rowCount() == 2 && catalog.playlist == QList<int>{1} &&
          catalog.rows.last().kind == Kind::Video, "Reverse sort keeps folders first");
    catalog.rebuild(files, Catalog::All, "notes", Catalog::Name, false, {});
    check(catalog.rowCount() == 1 && catalog.playlist.isEmpty(), "Non-media clears playlist");
    Corrections edits;
    edits.level[Corrections::Light] = 60;
    auto saved = Corrections::read(edits.values());
    check(saved.level == edits.level && saved.apply(photo) != photo && photo.pixelColor(0,0) == QColor(Qt::gray),
          "Correction round trip preserves the original");
    check(Corrections::read(QVariantList{1, 2}).neutral(), "Ignore truncated settings");
    return failures ? 1 : 0;
}
