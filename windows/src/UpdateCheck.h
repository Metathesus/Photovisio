#pragma once

// Picking an update from GitHub's list of releases: no network here, so it's unit-tested
// (windows/tests/update_test.cpp) with sample answers. See docs/decisions/0001-updates-on-request.md.

#include <array>
#include <optional>
#include <string>

namespace UpdateCheck {

/// The releases list Glance asks GitHub for: newest first.
inline constexpr char kReleasesUrl[] = "https://api.github.com/repos/wards999/Glance/releases?per_page=20";

/// "v0.6.31" (or "0.6.31") as (0, 6, 31); nothing for any other shape ("windows-deps-20261021").
std::optional<std::array<int, 3>> parseVersion(const std::string& tag);

/// This platform's file in a release: "Glance-win-v0.6.31.zip".
std::string windowsAsset(const std::string& tag);

struct Result {
    enum Kind { Newest, Available, Error } kind = Error;
    std::string tag;     // Available: the newer release's tag
    std::string url;     // Available: where to download its file
    std::string sha256;  // Available: the file's SHA-256 as GitHub publishes it (64 lowercase hex)
    std::string message; // Error: what went wrong, ready to show
};

/// From GitHub's answer (`json`), the newest release that isn't a draft, has a tag in Glance's
/// format newer than `current` (e.g. "0.6.30"), and has `assetFor(tag)` among its files with a
/// SHA-256 digest. GitHub's error answers ({"message": ...}) come back as "GitHub said: ...".
Result pick(const std::string& json, const std::string& current, std::string (*assetFor)(const std::string&) = windowsAsset);

}  // namespace UpdateCheck
