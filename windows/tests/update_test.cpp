// Checks how an update is picked from GitHub's releases list, with sample answers and no network.
// Run: glance-tests.exe (all of windows/tests; prints FAIL lines and exits 1 on any failure).

#include "UpdateCheck.h"

#include <cstdio>
#include <string>

int updateFailures = 0;

namespace {

void expect(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++updateFailures;
    }
}

const std::string kDigestA = "sha256:" + std::string(64, 'a');
const std::string kDigestB = "sha256:" + std::string(64, 'B');  // upper case: read as lower case

std::string release(const std::string& tag, bool draft, const std::string& asset, const std::string& digest) {
    std::string assets = asset.empty() ? "" :
        R"({"name": ")" + asset + R"(", "browser_download_url": "https://github.com/wards999/Glance/releases/download/)" + tag +
        "/" + asset + R"(", "size": 52000000)" + (digest.empty() ? "" : R"(, "digest": ")" + digest + R"(")") + "}";
    return R"({"tag_name": ")" + tag + R"(", "draft": )" + (draft ? "true" : "false") +
           R"(, "prerelease": false, "name": "Glance x", "body": "Notes with \"quotes\" and a \\ backslash\n", "assets": [)" + assets + "]}";
}

std::string list(std::initializer_list<std::string> releases) {
    std::string text = "[";
    for (const auto& r : releases) text += (text.size() > 1 ? ", " : "") + r;
    return text + "]";
}

}  // namespace

void runUpdateTests() {
    using UpdateCheck::Result;
    using UpdateCheck::parseVersion;

    // Versions compare as numbers, never as text.
    expect(parseVersion("v0.6.31") == std::array<int, 3>{0, 6, 31}, "parse v0.6.31");
    expect(parseVersion("0.6.9") == std::array<int, 3>{0, 6, 9}, "parse 0.6.9 without v");
    expect(*parseVersion("v0.6.10") > *parseVersion("v0.6.9"), "0.6.10 is newer than 0.6.9");
    expect(!parseVersion("windows-deps-20261021"), "a build-dependency tag isn't a version");
    expect(!parseVersion("v0.6"), "two parts aren't a version");
    expect(!parseVersion("v0.6.31-beta"), "a suffix isn't a version");

    const std::string win = UpdateCheck::windowsAsset("v0.6.32");
    expect(win == "Glance-win-v0.6.32.zip", "Windows file name");

    // A newer release with this platform's file and digest: offered.
    Result r = UpdateCheck::pick(list({release("v0.6.32", false, "Glance-win-v0.6.32.zip", kDigestB),
                                       release("v0.6.31", false, "Glance-win-v0.6.31.zip", kDigestA)}), "0.6.31");
    expect(r.kind == Result::Available && r.tag == "v0.6.32", "newer release offered");
    expect(r.sha256 == std::string(64, 'b'), "digest read, without sha256:, in lower case");
    expect(r.url == "https://github.com/wards999/Glance/releases/download/v0.6.32/Glance-win-v0.6.32.zip", "download URL");

    // The newest wins even when the list isn't in order.
    r = UpdateCheck::pick(list({release("v0.6.33", false, "Glance-win-v0.6.33.zip", kDigestA),
                                release("v0.6.40", false, "Glance-win-v0.6.40.zip", kDigestA),
                                release("v0.6.35", false, "Glance-win-v0.6.35.zip", kDigestA)}), "0.6.31");
    expect(r.kind == Result::Available && r.tag == "v0.6.40", "newest of several");

    // Only older or the same: up to date, naming the running build.
    r = UpdateCheck::pick(list({release("v0.6.31", false, "Glance-win-v0.6.31.zip", kDigestA),
                                release("v0.6.30", false, "Glance-win-v0.6.30.zip", kDigestA)}), "0.6.31");
    expect(r.kind == Result::Newest && r.tag == "v0.6.31", "nothing newer");

    // A draft is never offered, even if newer.
    r = UpdateCheck::pick(list({release("v0.6.32", true, "Glance-win-v0.6.32.zip", kDigestA)}), "0.6.31");
    expect(r.kind == Result::Newest, "draft skipped");

    // Newer, but without this platform's file (only the Mac's, or an old-style name): skipped, and
    // an older release with the file isn't offered either.
    r = UpdateCheck::pick(list({release("v0.6.33", false, "Glance-mac-v0.6.33.dmg", kDigestA),
                                release("v0.6.32", false, "Glance-windows.zip", kDigestA)}), "0.6.31");
    expect(r.kind == Result::Newest, "no Windows file: skipped");

    // Newer with the file but no digest: skipped (never installed unchecked); the next one is used.
    r = UpdateCheck::pick(list({release("v0.6.33", false, "Glance-win-v0.6.33.zip", ""),
                                release("v0.6.32", false, "Glance-win-v0.6.32.zip", kDigestA)}), "0.6.31");
    expect(r.kind == Result::Available && r.tag == "v0.6.32", "no digest: skipped, next taken");
    r = UpdateCheck::pick(list({release("v0.6.33", false, "Glance-win-v0.6.33.zip", "sha256:1234")}), "0.6.31");
    expect(r.kind == Result::Newest, "malformed digest: skipped");
    r = UpdateCheck::pick(list({release("v0.6.33", false, "Glance-win-v0.6.33.zip", "md5:" + std::string(32, 'a'))}), "0.6.31");
    expect(r.kind == Result::Newest, "not SHA-256: skipped");

    // Releases that aren't Glance versions (the build-dependency releases) are ignored.
    r = UpdateCheck::pick(list({release("windows-deps-20261021", false, "Glance-win-windows-deps-20261021.zip", kDigestA)}), "0.6.31");
    expect(r.kind == Result::Newest, "non-version tag ignored");

    // GitHub's error answer.
    r = UpdateCheck::pick(R"({"message": "API rate limit exceeded for 1.2.3.4.", "documentation_url": "https://docs.github.com"})", "0.6.31");
    expect(r.kind == Result::Error && r.message == "GitHub said: API rate limit exceeded for 1.2.3.4.", "error answer");

    // Not JSON at all, and an empty list.
    r = UpdateCheck::pick("<html>Bad gateway</html>", "0.6.31");
    expect(r.kind == Result::Error, "not JSON");
    r = UpdateCheck::pick("[]", "0.6.31");
    expect(r.kind == Result::Newest && r.tag == "v0.6.31", "empty list");
}
