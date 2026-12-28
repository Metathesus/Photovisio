// Photovisio regression checks. Optional argument: the three-media fixture from portable.ps1 -MediaTests.
#include "Thumbnails.h"
#include "ParameterStore.h"
#include "MediaBar.h"
#include "Displays.h"
#include "MediaTools.h"
#include "ExifTool.h"
#include "Language.h"
#include "FileTypes.h"
#include "Network.h"
#include "Editing.h"
#include "Common.h"
#include "Catalog.h"
#include "FileCommands.h"
#include "ShellActions.h"
#include <ole2.h>
#include <shlwapi.h>
#include <cstdio>
#include <fstream>
#include <objbase.h>
#include <algorithm>
using namespace std;

int orientationFailures();
bool checkDialogs(const wstring& directory);
bool checkVideoTracks(const wstring& path);

int wmain(int argc, wchar_t **argv) {
    if (argc == 3 && wstring(argv[1]) == L"--tracks")
        return checkVideoTracks(argv[2]) ? 0 : 1;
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
    int failures = orientationFailures();
    auto check = [&](bool ok, const char *label) {
        printf("%s %s\n", ok ? "OK" : "FAIL", label);
        if (!ok)
            ++failures;
    };
    // Build the real Win32 menus, without executing a command or reading a user's INI.
    const bool savedLanguage = french;
    wchar_t localExe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, localExe, MAX_PATH);
    auto menuLabels = [&](bool available, int basic, vector<wstring> files) {
        HMENU parent = CreatePopupMenu();
        ExifTool::Menu menu;
        menu.append(parent, move(files), basic,
                    {available ? localExe : L"", {{L"A & B", L"-a"}, {L"Dates", L"-s"}}});
        vector<wstring> labels;
        if (GetMenuItemCount(parent)) {
            wchar_t label[256]{};
            GetMenuStringW(parent, 0, label, 256, MF_BYPOSITION);
            labels.emplace_back(label);
            auto child = GetSubMenu(parent, 0);
            for (int i = 0; i < GetMenuItemCount(child); ++i) {
                GetMenuStringW(child, i, label, 256, MF_BYPOSITION);
                labels.emplace_back(label);
            }
            if (basic && menu.files.size() == 1) check(GetMenuItemID(child, 0) == UINT(basic), "built-in EXIF action");
        }
        DestroyMenu(parent);
        return labels;
    };
    french = true;
    check(menuLabels(false, 42, {L"a.jpg"}) == vector<wstring>{L"EXIF", L"Métadonnées de base\tAlt+Entrée"} &&
          menuLabels(false, 0, {L"a.mp4"}).empty() && menuLabels(false, 42, {L"a.jpg",L"b.jpg"}).empty(),
          "basic EXIF without ExifTool, no empty submenu");
    check(menuLabels(true, 42, {L"a.jpg"}) == vector<wstring>{L"EXIF", L"Métadonnées de base\tAlt+Entrée",
          L"Métadonnées complètes", L"", L"A && B", L"Dates", L"", L"Gérer les commandes…"},
          "unified EXIF menu and custom command order");
    french = false;
    const vector<wstring> external{L"EXIF", L"Full metadata", L"", L"A && B", L"Dates", L"", L"Manage commands…"};
    check(menuLabels(true, 0, {L"a.mp4"}) == external && menuLabels(true, 42, {L"a.jpg",L"b.jpg"}) == external,
          "English EXIF menu for video and multiple files");
    french = savedLanguage;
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
    const auto m1 = reinterpret_cast<HMONITOR>(UINT_PTR(1));
    const auto m2 = reinterpret_cast<HMONITOR>(UINT_PTR(2));
    const auto m3 = reinterpret_cast<HMONITOR>(UINT_PTR(3));
    const Displays::Screens screens{{m1, L"a", L"A", false}, {m2, L"b", L"B", true}, {m3, L"c", L"C", false}};
    check(Displays::choose(screens, L"", m3) == m3 && Displays::choose(screens, L"primary", m3) == m2 &&
              Displays::choose(screens, L"a", m3) == m1 && Displays::choose(screens, L"missing", m3) == m3 &&
              Displays::choose(screens, L"missing", nullptr) == m2,
          "display automatic, primary, fixed and disconnected fallback");
    check(Displays::next(screens, m1) == m2 && Displays::next(screens, m2) == m3 &&
              Displays::next(screens, m3) == m1, "cycle through displays");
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
        MediaBar multi(640, 480, dpi, true);
        RECT hidden = bar.displayButton(), photo = multi.photo(12), video = multi.displayButton();
        check(aligned && IsRectEmpty(&hidden) && EqualRect(&photo, &video) &&
                  multi.photo(9).right <= photo.left && photo.right == multi.photo(10).left,
              "dock, common commands and display switch at display scale");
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
    auto dir = L"\\\\server\\Photos";
    auto a = childPath(dir, L"photo2.jpg"), b = childPath(dir, L"photo10.jpg");
    check(childPath(L"C:\\", L"x.jpg") == L"C:\\x.jpg" && Navigator::folderOf(a) == dir, "drive root and UNC");
    vector<FileEntry> entries{{b}, {a}};
    Navigator::sortEntries(entries, SortOrder::Name, false);
    Navigator nav;
    nav.setFiles(entries, a);
    check(!nav.move(-1) && !nav.at(-1) && !nav.at(2), "stop at folder boundaries");
    check(nav.index() == 0 && nav.move(1) && *nav.current() == b && !nav.move(1) && *nav.current() == b,
          "natural order, no wrap");
    if (argc > 1) {
        OleInitialize(nullptr);
        auto dir = childPath(Navigator::folderOf(argv[1]), L"Transfers-" + to_wstring(GetTickCount64()));
        if (!CreateDirectoryW(dir.c_str(), nullptr))
            return 1;
        const auto cacheRoot = childPath(dir, L"Cache");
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
            auto result = thumbnails(e, cancel, cacheRoot);
            auto cache = thumbnails(e, cancel, cacheRoot);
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
            check(thumbnails(e, [] { return true; }, cacheRoot).empty(), "cancelled job");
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
        const auto day1 = childPath(dir,L"Jour 1"), day2 = childPath(dir,L"Jour 2");
        const auto day3 = childPath(dir,L"Jour 3"), day10 = childPath(dir,L"Jour 10");
        for (auto &day : {day1,day2,day3,day10}) CreateDirectoryW(day.c_str(),nullptr);
        for (auto &day : {day3,day10})
            CopyFileW(childPath(argv[1],L"01.jpg").c_str(),childPath(day,L"photo.jpg").c_str(),TRUE);
        auto next = Navigator::nextAlbum(day1,{L"jpg"});
        check(next.size()==1 && next.front().path==childPath(day3,L"photo.jpg") &&
              Navigator::nextAlbum(day10,{L"jpg"}).empty() && Navigator::nextAlbum(day1,{L"mp4"}).empty(),
              "slideshow: natural sibling order, skip empty, respect media filter, no wrap");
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
        {
            auto db = childPath(dir,L"Corrections.ini");
            auto photo = childPath(dir,L"Été=10%3D.jpg");
            Adjustments edits;
            edits.brightness = 0.25f;
            edits.autoCorrect = true;
            check(ParameterStore::save(photo, edits, db) && ParameterStore::load(photo,db)==edits &&
                  ParameterStore::paths(db)==vector<wstring>{lowercase(photo)}, "saved photo adjustments and escaped paths");
            check(!ParameterStore::missingLocalFile(LR"(\\server\photos\absent.jpg)") &&
                  !ParameterStore::missingLocalFile(db) && ParameterStore::missingLocalFile(photo),
                  "cleanup skips network shares and existing files");
            check(ParameterStore::clear(photo,db) && !ParameterStore::load(photo,db) &&
                  ParameterStore::paths(db).empty(), "forget saved adjustments");
            DeleteFileW(db.c_str());
        }
        auto profile = childPath(dir,L"Roaming");
        CreateDirectoryW(profile.c_str(),nullptr);
        if (argc > 3 && wstring(argv[3]) == L"--dialogs") check(checkDialogs(profile),"desktop dialogs");
        auto legacy = childPath(dir,L"Photovisio.ini"), migrated = childPath(profile,L"Photovisio.ini");
        CopyFileW(ini.c_str(),legacy.c_str(),TRUE);
        WritePrivateProfileStringW(L"Photovisio", L"SlideshowSeconds", L"17", legacy.c_str());
        importPreferences(dir,profile);
        WritePrivateProfileStringW(L"Explorer",L"Test",L"24",migrated.c_str());
        importPreferences(dir,profile);
        check(GetPrivateProfileIntW(L"Explorer",L"Test",0,migrated.c_str()) == 24 &&
              GetPrivateProfileIntW(L"Photovisio",L"SlideshowSeconds",0,migrated.c_str()) == 17 &&
              GetPrivateProfileIntW(L"Explorer",L"Test",0,legacy.c_str()) == 42, "migrate preferences once");
        // Simulate the per-user registry in a unique key. No shell or real default-app changes.
        auto scratch = L"Software\\Photovisio-Test-" + to_wstring(GetCurrentProcessId()) + L"-" + to_wstring(GetTickCount64());
        HKEY root{};
        DWORD disposition = 0;
        if (RegCreateKeyExW(HKEY_CURRENT_USER,scratch.c_str(),0,nullptr,0,KEY_ALL_ACCESS,nullptr,&root,&disposition) ||
            disposition != REG_CREATED_NEW_KEY) return 1;
        wstring failed;
        vector<FileTypes::Type> types{{L"jpg",false,true},{L"png",false,false},{L"mp4",true,true}};
        check(!FileTypes::apply(root,types,failed) && FileTypes::listed(root,L"jpg") &&
              !FileTypes::listed(root,L"png") && FileTypes::listed(root,L"mp4"), "register only selected file types");
        types[0].selected = false;
        types[1].selected = true;
        check(!FileTypes::apply(root,types,failed) && !FileTypes::listed(root,L"jpg") &&
              FileTypes::listed(root,L"png") && FileTypes::listed(root,L"mp4"), "change registration without clearing other types");
        RegCloseKey(root);
        check(!RegDeleteTreeW(HKEY_CURRENT_USER, scratch.c_str()), "remove isolated registration test");
        auto configPath = childPath(profile,L"ExifTool.ini");
        auto config = ExifTool::load(configPath);
        config.commands.push_back({L"Vérifier Noël",L"-DateTimeOriginal"});
        check(config.commands.size() == 3 && ExifTool::save(configPath,config) &&
              ExifTool::load(configPath).commands == config.commands, "named ExifTool commands and quoting persist");
        auto src = childPath(dir, L"source.jpg"), dupe = childPath(dir, L"copy.jpg"),
             dst = childPath(dir, L"Destination");
        auto fixture = childPath(argv[1], L"01.jpg");
        if (argc > 2 && wstring(argv[2]) == L"--exif" && config.commands.size() == 3) {
            auto first = childPath(profile,L"Été & 20231231_105917.jpg");
            auto second = childPath(profile,L"été 20231231_105917.jpg");
            CopyFileW(fixture.c_str(),first.c_str(),TRUE);
            CopyFileW(fixture.c_str(),second.c_str(),TRUE);
            auto dates = ExifTool::run(config.exe,config.commands[1].args,{first,second});
            auto info = ExifTool::run(config.exe,L"-G1 -a -s",{first});
            auto rename = ExifTool::run(config.exe,config.commands[0].args,{first,second});
            check(dates.code == 0 && info.code == 0 && info.output.find(L"2023:12:31 10:59:17") != wstring::npos,
                  "ExifTool dates and file info on temporary photos");
            check(rename.code == 0 && PathFileExistsW(childPath(profile,L"20231231_105917.jpg").c_str()) &&
                  PathFileExistsW(childPath(profile,L"20231231_105917-1.jpg").c_str()),
                  "ExifTool batch rename with Unicode and collision suffix");
            auto videoFile = childPath(profile,L"20240123_125001.mp4");
            CopyFileW(childPath(argv[1],L"02.mp4").c_str(),videoFile.c_str(),TRUE);
            auto videoDates = ExifTool::run(config.exe,config.commands[1].args,{videoFile});
            auto videoInfo = ExifTool::run(config.exe,L"-TrackCreateDate -TrackModifyDate",{videoFile});
            check(videoDates.code == 0 && videoInfo.code == 0 &&
                  videoInfo.output.find(L"2024:01:23 12:50:01") != wstring::npos,"ExifTool dates on temporary MP4");
            if (failures) {
                for (auto r : {&dates,&info,&rename})
                    for (auto ch : r->output) putchar(ch > 127 ? '?' : char(ch));
            }
        }
        if (!CopyFileW(fixture.c_str(), src.c_str(), TRUE) || !CopyFileW(fixture.c_str(), dupe.c_str(), TRUE) ||
            !CreateDirectoryW(dst.c_str(), nullptr))
            return 1;
        auto decoded = Decoder().decode(src, 0, {});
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
        // Same length, different last byte beyond the first 64 KiB block.
        auto pairDir = childPath(dir, L"Pair");
        if (!CreateDirectoryW(pairDir.c_str(), nullptr)) return 1;
        for (auto name : {L"a.jpg", L"b.jpg"}) {
            ofstream output(childPath(pairDir, name).c_str(), ios::binary);
            output << string(65536, 'x') << char(name[0]);
            output.close();
            if (!output) return 1;
        }
        auto pairFiles = listFolder(pairDir, false, error, cancel);
        auto different = Catalog::duplicates(pairFiles, cancel);
        check(pairFiles.size() == 2 && !different.groups && !different.skipped, "same size, different contents");
        check(DeleteFileW(childPath(pairDir, L"b.jpg").c_str()) != 0, "remove temporary file after listing");
        auto missing = Catalog::duplicates(pairFiles, cancel);
        check(!missing.groups && missing.skipped == 1, "missing duplicate candidate is skipped");
        Files::Undo undo;
        ComPtr<IShellItem> pasteItem;
        ComPtr<IDataObject> pasteData;
        check(SUCCEEDED(SHCreateItemFromParsingName(exported.c_str(), nullptr, IID_IShellItem,
                                                     reinterpret_cast<void **>(pasteItem.put()))) &&
              SUCCEEDED(pasteItem->BindToHandler(nullptr, BHID_DataObject, IID_IDataObject,
                                                 reinterpret_cast<void **>(pasteData.put()))) &&
              Files::paste(nullptr,pasteData.get(),dst,&undo) && undo.copies &&
              PathFileExistsW(childPath(dst,L"export.png").c_str()) && PathFileExistsW(exported.c_str()),
              "paste copies immediately and preserves source");
        pasteItem.reset();
        pasteData.reset();
        const auto family=childPath(dir,L"Famille"), movedFolder=childPath(dir,L"Envoi");
        CreateDirectoryW(family.c_str(),nullptr);
        CreateDirectoryW(movedFolder.c_str(),nullptr);
        auto sentSrc=childPath(family,L"source.jpg"), sentCopy=childPath(family,L"copy.jpg");
        check(Files::transfer(nullptr,{src,dupe},family,false,undo) &&
              PathFileExistsW(sentSrc.c_str()) && PathFileExistsW(sentCopy.c_str()) && PathFileExistsW(src.c_str()),
              "send to: copy multiple files without clipboard");
        check(Files::transfer(nullptr,{sentSrc,sentCopy},movedFolder,true,undo) &&
              !PathFileExistsW(sentSrc.c_str()) && !PathFileExistsW(sentCopy.c_str()) &&
              PathFileExistsW(childPath(movedFolder,L"copy.jpg").c_str()),"send to: move multiple files");
        check(Files::applyNames({{family,childPath(dir,L"Vacances")}}),"rename folder");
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
