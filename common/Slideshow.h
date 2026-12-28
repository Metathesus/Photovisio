#pragma once
#include <algorithm>

namespace pv {
inline constexpr int minSeconds = 1;
inline constexpr int maxSeconds = 300;

constexpr int slideSeconds(int value) {
    return std::clamp(value, minSeconds, maxSeconds);
}

// Each platform sorts and checks permissions locally. Never wrap to an earlier album.
template<class Range, class IsCurrent, class HasMedia>
auto nextAlbum(const Range& siblings, IsCurrent current, HasMedia hasMedia) {
    auto it = std::find_if(siblings.begin(), siblings.end(), current);
    if (it == siblings.end()) return it;
    return std::find_if(++it, siblings.end(), hasMedia);
}
} // namespace pv
