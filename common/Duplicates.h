#pragma once
#include <cstdint>
#include <map>
#include <vector>

namespace pv {
enum class Comparison { Unreadable, Different, Equal };

template<class Path>
struct Matches {
    std::map<Path, int> group;
    int skipped = 0, groups = 0;
};

// Compare one representative of each distinct content with the same byte count.
// The caller owns the entries and supplies the platform-specific file reader.
template<class Entry, class Compare, class Stop>
auto duplicates(const std::vector<Entry>& entries, Compare compare, Stop stop)
    -> Matches<decltype(Entry::file.path)> {
    Matches<decltype(Entry::file.path)> result;
    std::map<std::uint64_t, std::vector<const Entry*>> sizes;
    for (const auto& entry : entries)
        if (!entry.folder) sizes[entry.file.size].push_back(&entry);
    for (const auto& bucket : sizes) {
        if (bucket.second.size() < 2) continue;
        std::vector<const Entry*> unique;
        for (auto item : bucket.second) {
            if (stop()) return {};
            bool found = false, failed = false;
            for (auto candidate : unique) {
                auto comparison = compare(item->file, candidate->file, stop);
                if (stop()) return {};
                if (comparison == Comparison::Unreadable) failed = true;
                if (comparison != Comparison::Equal) continue;
                int& group = result.group[candidate->file.path];
                if (!group) group = ++result.groups;
                result.group[item->file.path] = group;
                found = true;
                break;
            }
            if (!found) {
                unique.push_back(item);
                if (failed) ++result.skipped;
            }
        }
    }
    return result;
}
} // namespace pv
