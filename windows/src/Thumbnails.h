#pragma once
#include "Navigator.h"
#include <memory>
#include <functional>
#include <vector>

struct Tile {
    int width = 0, height = 0, seconds = 0;
    std::vector<unsigned char> bgra;
};
using Preview = std::vector<Tile>;
struct Entry {
    FileEntry file;
    bool folder = false, video = false, other = false;
};
std::wstring childPath(const std::wstring &directory, const std::wstring &name);
std::vector<Entry> listFolder(const std::wstring &path, bool directoriesOnly, DWORD &error,
                              const std::function<bool()> &cancelled, int limit = 0, bool all = false);
Preview thumbnails(const Entry &item, const std::function<bool()> &cancelled);
Preview thumbnails(const Entry &item, const std::function<bool()> &cancelled, const std::wstring &cacheRoot);
