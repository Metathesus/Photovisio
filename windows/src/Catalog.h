#pragma once
#include "Thumbnails.h"
#include <map>
#include <string>

namespace Catalog {
enum class Filter { Media, Photos, Videos, All };
struct Details {
    unsigned width = 0, height = 0;
    int seconds = 0;
    std::wstring exif;
    std::wstring resolution() const;
    std::wstring duration() const;
};
using Info = std::map<std::wstring, Details>;
struct Matches {
    std::map<std::wstring, int> group;
    int skipped = 0, groups = 0;
};
Details inspect(const Entry &item);
std::wstring date(unsigned long long ticks);
std::wstring size(unsigned long long bytes);
std::vector<Entry> filter(const std::vector<Entry> &source, Filter type, const std::wstring &query);
Matches duplicates(const std::vector<Entry> &entries, const std::function<bool()> &stop);
void orderByDimensions(std::vector<Entry> &files, const Info &info, bool descending);
} // namespace Catalog
