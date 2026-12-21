#include "Thumbnails.h"
#include "Editing.h"
#include "Video.h"
#include "../thumbnails/VideoThumbnail.h"
#include <shlwapi.h>
#include <algorithm>
#include <cmath>

using namespace std;

wstring childPath(const wstring &directory, const wstring &name) {
    return directory + (directory.ends_with(L'\\') ? L"" : L"\\") + name;
}

namespace {
unsigned long long ticks(FILETIME t) {
    return (uint64_t(t.dwHighDateTime) << 32) | t.dwLowDateTime;
}
const auto &formats() {
    static const auto exts = [] {
        auto list = Decoder::supportedExtensions();
        unordered_set<wstring> types(list.begin(), list.end());
        types.erase(L"pdf");
        if (Video::available())
            types.insert(Video::extensions().begin(), Video::extensions().end());
        return types;
    }();
    return exts;
}
} // namespace

vector<Entry> listFolder(const wstring &path, bool directoriesOnly, DWORD &error, const function<bool()> &cancelled,
                         int limit, bool all) {
    error = 0;
    vector<Entry> result;
    WIN32_FIND_DATAW d{};
    HANDLE h = FindFirstFileExW(childPath(path, L"*").c_str(), FindExInfoBasic, &d, FindExSearchNameMatch, nullptr,
                                FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) {
        error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND)
            error = 0;
        return {};
    }
    do {
        if (cancelled())
            break;
        if (d.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM))
            continue;
        bool folder = (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (directoriesOnly && !folder)
            continue;
        wstring name = d.cFileName;
        if (folder && (limit || name == L"." || name == L".."))
            continue;
        bool other = !folder && !formats().contains(Navigator::extensionOf(name));
        if (other && !all)
            continue;
        result.push_back({{childPath(path, name), ticks(d.ftLastWriteTime), ticks(d.ftCreationTime),
                           (uint64_t(d.nFileSizeHigh) << 32) | d.nFileSizeLow},
                          folder,
                          !folder && !other && Video::isVideo(name),other});
        if (limit && result.size() >= size_t(limit))
            break;
    } while (FindNextFileW(h, &d));
    FindClose(h);
    return result;
}

namespace {
// A bounded direct-mapped cache. Check the full key and dimensions before reading any pixels.
constexpr UINT side = 256;
struct Header {
    uint64_t key;
    int width, height, seconds;
    DWORD length;
};
bool cache(Tile &tile, const FileEntry &f, bool write) {
    uint64_t key = 14695981039346656037ull;
    for (auto c : f.path)
        key = (key ^ c) * 1099511628211ull;
    key = ((key ^ f.modified) * 1099511628211ull) ^ f.size;
    static const auto root = dataFile(L"Cache");
    if (root.empty())
        return false;
    if (write)
        CreateDirectoryW(root.c_str(), nullptr);
    auto slot = childPath(root, L"pv1-" + to_wstring(key % 2048) + L".bin");
    HANDLE h = CreateFileW(slot.c_str(), write ? GENERIC_WRITE : GENERIC_READ, write ? 0 : FILE_SHARE_READ, nullptr,
                           write ? CREATE_ALWAYS : OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    Header info{key, tile.width, tile.height, tile.seconds, DWORD(tile.bgra.size())};
    DWORD n = 0;
    bool ok = false;
    if (write) {
        ok = WriteFile(h, &info, sizeof(info), &n, nullptr) && n == sizeof(info) &&
             WriteFile(h, tile.bgra.data(), info.length, &n, nullptr) && n == info.length;
    } else if (ReadFile(h, &info, sizeof(info), &n, nullptr) && n == sizeof(info) && info.key == key &&
               info.width > 0 && info.height > 0 && info.width <= int(side) && info.height <= int(side) &&
               info.length == 4u * info.width * info.height) {
        tile = {info.width, info.height, info.seconds};
        tile.bgra.resize(info.length);
        ok = ReadFile(h, tile.bgra.data(), info.length, &n, nullptr) && n == info.length;
    }
    CloseHandle(h);
    return ok;
}

bool decodeTile(Tile &tile, const Entry &item) {
    if (item.video) {
        ComPtr<IStream> stream;
        HBITMAP image = nullptr;
        if (FAILED(SHCreateStreamOnFileEx(item.file.path.c_str(), STGM_READ | STGM_SHARE_DENY_NONE, 0, FALSE, nullptr,
                                          stream.put())) ||
            FAILED(videoThumbnail(GetModuleHandleW(nullptr), stream.get(), side, &image, &tile.seconds)))
            return false;
        BITMAP bmp{};
        GetObjectW(image, sizeof(bmp), &bmp);
        tile.width = bmp.bmWidth;
        tile.height = bmp.bmHeight;
        auto p = static_cast<unsigned char *>(bmp.bmBits);
        if (p)
            tile.bgra.assign(p, p + size_t(tile.height) * bmp.bmWidthBytes);
        DeleteObject(image);
        return p != nullptr;
    }
    Decoder decoder;
    auto decoded = decoder.decode(item.file.path, 0, {0, 0, side}, -1, false);
    if (!decoded)
        return false;
    if (decoded->info.orientation != 1)
        decoded = Editing::orient(*decoded, Editing::exifMatrix(decoded->info.orientation));
    if (!decoded)
        return false;
    double factor = min(1., double(side) / decoded->longSide());
    tile.width = max(1, int(round(decoded->width * factor)));
    tile.height = max(1, int(round(decoded->height * factor)));
    tile.bgra.resize(4 * tile.width * tile.height);
    if (factor == 1) {
        memcpy(tile.bgra.data(), decoded->pixels.get(), tile.bgra.size());
        return true;
    }
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmap> source;
    ComPtr<IWICBitmapScaler> scaler;
    return decoded->bytes() <= UINT_MAX &&
           SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory,
                                      reinterpret_cast<void **>(factory.put()))) &&
           SUCCEEDED(factory->CreateBitmapFromMemory(decoded->width, decoded->height, GUID_WICPixelFormat32bppPBGRA,
                                                     decoded->stride, UINT(decoded->bytes()), decoded->pixels.get(),
                                                     source.put())) &&
           SUCCEEDED(factory->CreateBitmapScaler(scaler.put())) &&
           SUCCEEDED(scaler->Initialize(source.get(), tile.width, tile.height, WICBitmapInterpolationModeFant)) &&
           SUCCEEDED(scaler->CopyPixels(nullptr, 4 * tile.width, UINT(tile.bgra.size()), tile.bgra.data()));
}
} // namespace

Preview thumbnails(const Entry &item, const function<bool()> &cancelled) {
    Preview result;
    DWORD error;
    auto draw = [&](const Entry &file) {
        if (cancelled())
            return;
        Tile tile;
        if (!cache(tile, file.file, false)) {
            tile = {};
            if (!decodeTile(tile, file))
                return;
            cache(tile, file.file, true);
        }
        result.push_back(move(tile));
    };
    if (item.folder) {
        for (auto &f : listFolder(item.file.path, false, error, cancelled, 4))
            draw(f);
    } else
        draw(item);
    return result;
}
