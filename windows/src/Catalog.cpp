#include "Catalog.h"
#include "Decoder.h"
#include "Language.h"
#include "../thumbnails/VideoThumbnail.h"
#include <shlwapi.h>
#include <algorithm>
#include <array>
#include <cstdio>

namespace Catalog {
using namespace std;
wstring Details::resolution() const {
    return width && height ? to_wstring(width) + L" × " + to_wstring(height) : L"";
}
wstring Details::duration() const {
    if (!seconds)
        return {};
    wchar_t text[48];
    swprintf_s(text, L"%02d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
    return text;
}
Details inspect(const Entry &item) {
    Details out;
    if (item.other || item.folder)
        return out;
    if (item.video) {
        SIZE size{};
        ComPtr<IStream> stream;
        if (SUCCEEDED(SHCreateStreamOnFileEx(item.file.path.c_str(), STGM_READ | STGM_SHARE_DENY_NONE, 0, FALSE,
                                             nullptr, stream.put())) &&
            SUCCEEDED(videoThumbnail(GetModuleHandleW(nullptr), stream.get(), 0, nullptr, &out.seconds, &size))) {
            out.width = size.cx;
            out.height = size.cy;
        }
    } else {
        auto image = Decoder().inspect(item.file.path);
        out.width = image.orientedWidth();
        out.height = image.orientedHeight();
        for (auto &line : {image.taken, image.camera, image.lens, image.exposure})
            if (!line.empty())
                out.exif += (out.exif.empty() ? L"" : L"\n") + line;
    }
    return out;
}
wstring date(unsigned long long ticks) {
    FILETIME utc{DWORD(ticks), DWORD(ticks >> 32)};
    SYSTEMTIME time{}, local{};
    if (!ticks || !FileTimeToSystemTime(&utc, &time) || !SystemTimeToTzSpecificLocalTime(nullptr, &time, &local))
        return {};
    wchar_t d[96]{}, t[64]{};
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &local, nullptr, d, 96, nullptr);
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &local, nullptr, t, 64);
    return wstring(d) + L"  " + t;
}
wstring size(unsigned long long bytes) {
    if (bytes < 1024)
        return to_wstring(bytes) + tr(L" o", L" B");
    const wchar_t *units[] = {tr(L" Ko", L" KB"), tr(L" Mo", L" MB"), tr(L" Go", L" GB"), tr(L" To", L" TB")};
    int u = 0;
    double n = bytes / 1024.;
    while (n >= 1024 && u < 3) {
        ++u;
        n /= 1024;
    }
    wchar_t s[48];
    swprintf_s(s, L"%.1f", n);
    if (french)
        if (auto comma = wcschr(s, L'.'))
            *comma = L',';
    return wstring(s) + units[u];
}
vector<Entry> filter(const vector<Entry> &source, Filter type, const wstring &query) {
    vector<Entry> result;
    for (const auto &e : source) {
        if (!e.folder && type != Filter::All &&
            (e.other || (type == Filter::Photos && e.video) || (type == Filter::Videos && !e.video)))
            continue;
        if (!query.empty() && !StrStrIW(PathFindFileNameW(e.file.path.c_str()), query.c_str()))
            continue;
        result.push_back(e);
    }
    return result;
}
void orderByDimensions(vector<Entry> &files, const Info &info, bool descending) {
    auto dimensions = [&](auto &e) {
        auto it = info.find(e.file.path);
        if (it == info.end())
            return pair<uint64_t, unsigned>{};
        auto &m = it->second;
        return pair<uint64_t, unsigned>{uint64_t(m.width) * m.height, m.width};
    };
    stable_sort(files.begin(), files.end(), [&](auto &a, auto &b) {
        if (a.folder != b.folder)
            return a.folder;
        auto x = dimensions(a), y = dimensions(b);
        if (!x.first || !y.first)
            return x.first > y.first;
        return descending ? x > y : x < y;
    });
}

namespace {
// Open both files without allowing writes. A matching length is only a prefilter.
struct Reader {
    HANDLE handle;
    explicit Reader(const FileEntry &f)
        : handle(CreateFileW(f.path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                             FILE_FLAG_SEQUENTIAL_SCAN, nullptr)) {}
    ~Reader() {
        if (handle != INVALID_HANDLE_VALUE)
            CloseHandle(handle);
    }
    bool matches(const FileEntry &f) {
        LARGE_INTEGER length;
        FILETIME time;
        return handle != INVALID_HANDLE_VALUE && GetFileSizeEx(handle, &length) &&
               uint64_t(length.QuadPart) == f.size && GetFileTime(handle, nullptr, nullptr, &time) &&
               ((uint64_t(time.dwHighDateTime) << 32) | time.dwLowDateTime) == f.modified;
    }
};
int compareFiles(const FileEntry &a, const FileEntry &b, const function<bool()> &stop) {
    Reader first(a), second(b);
    if (!first.matches(a) || !second.matches(b))
        return -1;
    array<BYTE, 65536> x, y;
    for (uint64_t left = a.size; left;) {
        if (stop())
            return -1;
        DWORD n = DWORD(min<uint64_t>(x.size(), left)), nx = 0, ny = 0;
        if (!ReadFile(first.handle, x.data(), n, &nx, nullptr) ||
            !ReadFile(second.handle, y.data(), n, &ny, nullptr) || nx != n || ny != n)
            return -1;
        if (memcmp(x.data(), y.data(), n))
            return 0;
        left -= n;
    }
    return 1;
}
} // namespace
Matches duplicates(const vector<Entry> &entries, const function<bool()> &stop) {
    Matches result;
    map<uint64_t, vector<const FileEntry *>> sizes;
    for (auto &e : entries)
        if (!e.folder)
            sizes[e.file.size].push_back(&e.file);
    for (auto &[bytes, list] : sizes) {
        if (list.size() < 2)
            continue;
        vector<const FileEntry *> unique;
        for (auto f : list) {
            if (stop())
                return {};
            bool found = false, failed = false;
            for (auto candidate : unique) {
                int equal = compareFiles(*f, *candidate, stop);
                if (equal < 0) {
                    failed = true;
                    continue;
                }
                if (!equal)
                    continue;
                int &g = result.group[candidate->path];
                if (!g)
                    g = ++result.groups;
                result.group[f->path] = g;
                found = true;
                break;
            }
            if (!found) {
                unique.push_back(f);
                if (failed)
                    ++result.skipped;
            }
        }
    }
    return result;
}
} // namespace Catalog
