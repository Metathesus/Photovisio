#include "Duplicates.h"
#include "MediaRules.h"
#include "Slideshow.h"
#include <cstdio>
#include <set>
#include <string>

int main() {
    using namespace pv;
    int failures = 0;
    auto check = [&](bool ok, const char* description) {
        if (!ok) {
            std::fprintf(stderr, "FAIL %s\n", description);
            ++failures;
        }
    };
    for (auto filter : {Filter::Media, Filter::Photos, Filter::Videos, Filter::All}) {
        check(visible(Kind::Folder, filter) && !playable(Kind::Folder, filter), "folder outside playlist");
        check(visible(Kind::Other, filter) == (filter == Filter::All) && !playable(Kind::Other, filter), "other files");
        check(visible(Kind::Photo, filter) == (filter != Filter::Videos), "photo filter");
        check(visible(Kind::Video, filter) == (filter != Filter::Photos), "video filter");
    }
    std::set<std::string_view> suffixes;
    int linuxCount = 0;
    for (auto type : videoTypes) {
        check(suffixes.insert(type.suffix).second, "unique video extension");
        if (!type.windowsOnly) ++linuxCount;
    }
    check(suffixes.size() == 21 && linuxCount == 11, "existing Windows and Linux extension sets");
    check(slideSeconds(-1) == 1 && slideSeconds(17) == 17 && slideSeconds(301) == 300, "slide interval");
    const std::vector<int> albums{1, 2, 3, 10};
    auto find = [&](int current) {
        return nextAlbum(albums, [=](int n){ return n == current; }, [](int n){ return n != 2; });
    };
    check(find(1) == albums.begin()+2 && find(3) == albums.begin()+3, "skip empty sibling");
    check(find(10) == albums.end() && find(4) == albums.end(), "no wrap or unknown start");

    struct File { std::string path; unsigned size; int content; };
    struct Entry { File file; bool folder = false; };
    std::vector<Entry> files{{{"a", 9, 1}}, {{"b", 9, 2}}, {{"c", 9, 1}},
                             {{"d", 9, 1}, true}, {{"e", 4, 1}}, {{"f", 9, 2}}};
    auto compare = [](const File& a, const File& b, const auto&) {
        return a.content == b.content ? Comparison::Equal : Comparison::Different;
    };
    auto result = duplicates(files, compare, []{ return false; });
    check(result.groups == 2 && result.group.size() == 4 && result.group.at("a") == result.group.at("c") &&
          result.group.at("b") == result.group.at("f"), "equal sizes, distinct contents, folders and singles");
    bool cancelled = false;
    auto interrupted = duplicates(files, [&](const File& a, const File& b, const auto& stop) {
        cancelled = a.path == "f";
        return compare(a,b,stop);
    }, [&]{ return cancelled; });
    check(cancelled && interrupted.group.empty() && interrupted.groups == 0, "discard partial results on cancellation");
    return failures ? 1 : 0;
}
