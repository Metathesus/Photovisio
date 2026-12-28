#pragma once
#include <string_view>

namespace pv {
enum class Kind { Folder, Photo, Video, Other };
// The numeric values are persisted in the Windows INI and index the Qt combo box.
enum class Filter { Media = 0, Photos = 1, Videos = 2, All = 3 };

constexpr bool playable(Kind kind, Filter filter = Filter::Media) {
    return (kind == Kind::Photo && filter != Filter::Videos) ||
           (kind == Kind::Video && filter != Filter::Photos);
}

constexpr bool visible(Kind kind, Filter filter) {
    return kind == Kind::Folder || filter == Filter::All || playable(kind, filter);
}

// Keep the Linux preview's existing subset. Image formats depend on WIC or Qt.
struct VideoType {
    std::string_view suffix;
    bool windowsOnly = false;
};
inline constexpr VideoType videoTypes[] = {
    {"mp4"}, {"m4v"}, {"mov"}, {"mkv"}, {"webm"}, {"avi"}, {"wmv"}, {"flv", true},
    {"mpg"}, {"mpeg"}, {"m2ts"}, {"mts"}, {"ts", true}, {"3gp", true}, {"ogv", true},
    {"vob", true}, {"asf", true}, {"f4v", true}, {"rm", true}, {"rmvb", true}, {"divx", true}
};
} // namespace pv
