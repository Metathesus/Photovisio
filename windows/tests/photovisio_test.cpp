// Photovisio v0.3 regression checks. Optional argument: the three-media fixture from portable.ps1 -MediaTests.
#include "Thumbnails.h"
#include "MediaBar.h"
#include "MediaTools.h"
#include "Network.h"
#include "Editing.h"
#include "Common.h"
#include "Catalog.h"
#include "FileCommands.h"
#include "ShellActions.h"
#include <ole2.h>
#include <cstdio>
#include <objbase.h>
#include <algorithm>
using namespace std;

int wmain(int argc, wchar_t **argv) {
    // Explicit, read-only integration check. Never initiated by the regular test suite.
    if (argc == 2 && wstring(argv[1]) == L"--network") {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        DWORD status = 0;
        auto start = GetTickCount64();
        int announced = 0;
        auto devices = Network::list(
            Network::root, status, [] { return false; },
            [&](const auto &) {
                if (++announced == 1)
                    printf("First computer after %llu ms\n", GetTickCount64() - start);
            });
        printf("Windows discovery: %zu computer(s), status %lu\n", devices.size(), status);
        CoUninitialize();
        return status || announced != int(devices.size()) ? 1 : 0;
    }
    int failures = 0;
    auto check = [&](bool ok, const char *label) {
        printf("%s %s\n", ok ? "OK" : "FAIL", label);
        if (!ok)
            ++failures;
    };
    using MediaTools::Editor;
    using MediaTools::Scope;
    const vector<Editor> editors = {
        {L"Éditeur & Photos", LR"(C:\Program Files\Photo\editor.exe)", Scope::Photos},
        {L"Montage", LR"(D:\Film\vidéo.exe)", Scope::Videos},
        {L"Studio", LR"(D:\Studio.exe)", Scope::Both}};
    check(editors[0].accepts(false) && !editors[0].accepts(true) && editors[1].accepts(true) &&
              !editors[1].accepts(false) && editors[2].accepts(true) && editors[2].accepts(false),
          "editor media filters");
    check(!MediaTools::launch({L"Invalid", L"relative.exe"}, L"C:\\test.jpg") &&
              !MediaTools::launch({L"Invalid", LR"(C:\test.cmd)"}, L"C:\\test.jpg") &&
              !MediaTools::launch(editors[0], L"bad\"argument"),
          "reject invalid editor or file argument");
    for (auto dpi : {96u, 120u, 144u, 168u, 192u}) {
        MediaBar bar(1920, 1080, dpi);
        bool aligned = bar.bounds.left == 0 && bar.bounds.right == 1920 && bar.bounds.bottom == 1080 &&
                       bar.bounds.top == 1080 - MulDiv(40, dpi, 96);
        for (int i : {0, 1, 2, 10, 11}) {
            RECT photo = bar.photo(i), video = bar.slot(i > 2 ? i - 12 : i);
            aligned = aligned && EqualRect(&photo, &video);
        }
        for (int i = 1; i < 12; ++i)
            aligned = aligned && bar.photo(i).left >= bar.photo(i - 1).right;
        check(aligned, "dock, common commands and slide button at display scale");
    }
    const wstring host = LR"(\\media-server)", docs = host + L"\\Documents";
    auto chain = Network::ancestors(docs + L"\\Photos");
    check(chain == vector<wstring>{Network::root, host, docs, docs + L"\\Photos"} && Network::server(docs) == host &&
              Network::container(host) && !Network::container(docs) && Network::share(docs),
          "UNC server / share / subfolder");
    check(Network::ancestors(L"D:\\Photos") == vector<wstring>{L"D:\\", L"D:\\Photos"}, "drive breadcrumbs");
    check(Network::visibleShare(L"Documents", 0) && !Network::visibleShare(L"Admin$", 0) &&
              !Network::visibleShare(L"IPC$", 3) && !Network::visibleShare(L"Printer", 1),
          "filter administrative shares");
    Settings s;
    check(!s.loop && !s.escapeCloses && !s.videoLoopShort && !s.includePdfs, "navigation defaults");
    auto dir = L"\\\\server\\Photos";
    auto a = childPath(dir, L"photo2.jpg"), b = childPath(dir, L"photo10.jpg");
    check(childPath(L"C:\\", L"x.jpg") == L"C:\\x.jpg" && Navigator::folderOf(a) == dir, "drive root and UNC");
    vector<FileEntry> entries{{b}, {a}};
    Navigator::sortEntries(entries, SortOrder::Name, false);
    Navigator nav;
    nav.wraps = s.loop;
    nav.setFiles(entries, a);
    check(nav.index() == 0 && nav.move(1) && *nav.current() == b && !nav.move(1) && *nav.current() == b,
          "natural order, no wrap");
    if (argc > 1) {
        OleInitialize(nullptr);
        const auto extensions = MediaTools::imageExtensions();
        check(is_sorted(extensions.begin(), extensions.end()) &&
                  adjacent_find(extensions.begin(), extensions.end()) == extensions.end() &&
                  binary_search(extensions.begin(), extensions.end(), L"jpg") &&
                  binary_search(extensions.begin(), extensions.end(), L"png") &&
                  !binary_search(extensions.begin(), extensions.end(), L"pdf"),
              "unique WIC extensions, no PDF");
        DWORD error = 0;
        auto cancel = [] { return false; };
        auto list = listFolder(argv[1], false, error, cancel);
        check(!error && list.size() == 4, "one album, three media, no PDF");
        bool album = false, photo = false, png = false, video = false;
        for (auto &e : list) {
            auto result = thumbnails(e, cancel);
            auto cache = thumbnails(e, cancel);
            check(!result.empty() && result.size() == cache.size() && cache[0].bgra == result[0].bgra,
                  "preview and cache");
            if (result.empty())
                continue;
            auto &t = result[0];
            if (e.folder)
                album = result.size() == 2;
            else if (e.video)
                video = t.seconds == 4 && cache[0].seconds == 4;
            else if (Navigator::extensionOf(e.file.path) == L"jpg")
                photo = t.width > t.height;
            else if (Navigator::extensionOf(e.file.path) == L"png")
                png = t.height > t.width;
            check(thumbnails(e, [] { return true; }).empty(), "cancelled job");
        }
        check(album && photo && png && video, "mosaic, aspect ratios, mpv duration");
        auto full = listFolder(argv[1], false, error, cancel, 0, true);
        check(full.size() == 5 && Catalog::filter(full, Catalog::Filter::Media, L"").size() == 4 &&
                  Catalog::filter(full, Catalog::Filter::Videos, L"mp4").size() == 1 &&
                  Catalog::filter(full, Catalog::Filter::Photos, L".PNG").size() == 1,
              "filters and non-media");
        Catalog::Info details;
        for (auto &e : list)
            details[e.file.path] = Catalog::inspect(e);
        Catalog::orderByDimensions(list, details, false);
        if (list.size() == 4) {
            auto &portrait = details[list[1].file.path];
            auto &large = details[list[3].file.path];
            check(list.front().folder && portrait.width == 320 && portrait.height == 480 && large.width == 1280 &&
                      large.height == 720 && large.seconds == 4,
                  "original image and video dimensions, duration, resolution sort");
        }
        auto dir = childPath(Navigator::folderOf(argv[1]), L"Transfers-" + to_wstring(GetTickCount64()));
        if (!CreateDirectoryW(dir.c_str(), nullptr))
            return 1;
        const auto ini = childPath(dir, L"editors.ini");
        HANDLE iniFile = CreateFileW(ini.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (iniFile == INVALID_HANDLE_VALUE) return 1;
        DWORD written = 0;
        WriteFile(iniFile, L"\ufeff", 2, &written, nullptr);
        CloseHandle(iniFile);
        WritePrivateProfileStringW(L"Explorer", L"Test", L"42", ini.c_str());
        check(MediaTools::saveEditors(ini, editors) && MediaTools::loadEditors(ini) == editors &&
                  !MediaTools::saveEditors(ini, {{L"A|B", editors[0].path}}) && MediaTools::loadEditors(ini) == editors,
              "editor names, Unicode, scopes and order persist");
        check(MediaTools::saveEditors(ini, {}) && MediaTools::loadEditors(ini).empty() &&
                  GetPrivateProfileIntW(L"Explorer", L"Test", 0, ini.c_str()) == 42,
              "empty editor list persists and other settings survive");
        auto src = childPath(dir, L"source.jpg"), dupe = childPath(dir, L"copy.jpg"),
             dst = childPath(dir, L"Destination");
        auto fixture = childPath(argv[1], L"01.jpg");
        if (!CopyFileW(fixture.c_str(), src.c_str(), TRUE) || !CopyFileW(fixture.c_str(), dupe.c_str(), TRUE) ||
            !CreateDirectoryW(dst.c_str(), nullptr))
            return 1;
        auto decoded = Decoder().decode(src, 0, {}, -1, false);
        auto exported = childPath(dir, L"export.png");
        check(decoded && !Editing::save(*decoded, src, GUID_ContainerFormatPng, 90, src) &&
                  Editing::save(*decoded, exported, GUID_ContainerFormatPng, 90, src) &&
                  !Editing::save(*decoded, exported, GUID_ContainerFormatPng, 90, src) &&
                  Decoder().inspect(exported).orientedWidth() == 720,
              "export creates only new files");
        auto files = listFolder(dir, false, error, cancel);
        auto groups = Catalog::duplicates(files, cancel);
        check(groups.groups == 1 && groups.group.size() == 2 && groups.group[src] == groups.group[dupe],
              "identical contents");
        check(Catalog::duplicates(files, [] { return true; }).groups == 0, "cancel duplicate search");
        Files::Undo undo;
        auto names = Files::numbered({src, dupe}, L"Été");
        check(names.size() == 2 && names[0].second.ends_with(L"Été_001.jpg") && Files::applyNames(names),
              "batch rename");
        undo.remember(names);
        check(undo.run(nullptr, dir) && GetFileAttributesW(dupe.c_str()) != INVALID_FILE_ATTRIBUTES,
              "undo batch rename");
        check(!Files::applyNames({{src, dupe}}), "reject overwrite");
        auto transfer = [&](const wstring &from, DWORD key, DWORD expected) {
            auto target = Files::target(nullptr, dst);
            ComPtr<IShellItem> item;
            ComPtr<IDataObject> data;
            if (!target ||
                FAILED(SHCreateItemFromParsingName(from.c_str(), nullptr, IID_IShellItem,
                                                   reinterpret_cast<void **>(item.put()))) ||
                FAILED(item->BindToHandler(nullptr, BHID_DataObject, IID_IDataObject,
                                           reinterpret_cast<void **>(data.put()))))
                return false;
            DWORD effect = DROPEFFECT_COPY | DROPEFFECT_MOVE;
            if (FAILED(target->DragEnter(data.get(), key | MK_LBUTTON, {}, &effect)) || effect != expected) {
                target->DragLeave();
                return false;
            }
            auto hr = undo.drop(target.get(), data.get(), key, {}, &effect, dst);
            return SUCCEEDED(hr);
        };
        bool copied = transfer(dupe, MK_CONTROL, DROPEFFECT_COPY);
        check(copied && GetFileAttributesW(childPath(dst, L"copy.jpg").c_str()) != INVALID_FILE_ATTRIBUTES &&
                  GetFileAttributesW(dupe.c_str()) != INVALID_FILE_ATTRIBUTES,
              "Ctrl drop copies");
        bool moved = transfer(src, MK_SHIFT, DROPEFFECT_MOVE);
        check(moved && GetFileAttributesW(childPath(dst, L"source.jpg").c_str()) != INVALID_FILE_ATTRIBUTES &&
                  GetFileAttributesW(src.c_str()) == INVALID_FILE_ATTRIBUTES,
              "Shift drop moves");
        check(!undo.shell && !undo.copies && !undo.changes.empty() && undo.run(nullptr, dir) &&
                  GetFileAttributesW(src.c_str()) != INVALID_FILE_ATTRIBUTES,
              "undo same-volume move");
        OleUninitialize();
    }
    return failures ? 1 : 0;
}
