import XCTest
@testable import Glance

/// How an update is picked from GitHub's releases list, with sample answers and no network.
final class UpdateCheckTests: XCTestCase {
    private let digestA = "sha256:" + String(repeating: "a", count: 64)
    private let digestB = "sha256:" + String(repeating: "B", count: 64)  // upper case: read as lower case

    private func release(_ tag: String, draft: Bool = false, asset: String?, digest: String?) -> [String: Any] {
        var files: [[String: Any]] = []
        if let asset {
            var file: [String: Any] = ["name": asset, "size": 52_000_000,
                                       "browser_download_url": "https://github.com/wards999/Glance/releases/download/\(tag)/\(asset)"]
            if let digest { file["digest"] = digest }
            files.append(file)
        }
        return ["tag_name": tag, "draft": draft, "prerelease": false, "body": "Notes with \"quotes\"", "assets": files]
    }

    private func json(_ object: Any) -> Data { try! JSONSerialization.data(withJSONObject: object) }

    func testVersionsCompareAsNumbers() {
        XCTAssertEqual(UpdateCheck.version("v0.6.31")?.parts, [0, 6, 31])
        XCTAssertEqual(UpdateCheck.version("0.6.9")?.parts, [0, 6, 9])
        XCTAssertGreaterThan(UpdateCheck.version("v0.6.10")!, UpdateCheck.version("v0.6.9")!)
        XCTAssertNil(UpdateCheck.version("mac-deps-20261026"))
        XCTAssertNil(UpdateCheck.version("v0.6"))
        XCTAssertNil(UpdateCheck.version("v0.6.31-beta"))
        XCTAssertEqual(UpdateCheck.macAsset("v0.6.32"), "Glance-mac-v0.6.32.dmg")
    }

    func testNewerReleaseIsOffered() {
        let answer = json([release("v0.6.32", asset: "Glance-mac-v0.6.32.dmg", digest: digestB),
                           release("v0.6.31", asset: "Glance-mac-v0.6.31.dmg", digest: digestA)])
        guard case let .available(tag, url, sha) = UpdateCheck.pick(answer, current: "0.6.31") else { return XCTFail("not offered") }
        XCTAssertEqual(tag, "v0.6.32")
        XCTAssertEqual(sha, String(repeating: "b", count: 64))
        XCTAssertEqual(url.absoluteString, "https://github.com/wards999/Glance/releases/download/v0.6.32/Glance-mac-v0.6.32.dmg")
    }

    func testNewestOfSeveralWins() {
        let answer = json([release("v0.6.33", asset: "Glance-mac-v0.6.33.dmg", digest: digestA),
                           release("v0.6.40", asset: "Glance-mac-v0.6.40.dmg", digest: digestA),
                           release("v0.6.35", asset: "Glance-mac-v0.6.35.dmg", digest: digestA)])
        guard case let .available(tag, _, _) = UpdateCheck.pick(answer, current: "0.6.31") else { return XCTFail() }
        XCTAssertEqual(tag, "v0.6.40")
    }

    func testNothingNewer() {
        let answer = json([release("v0.6.31", asset: "Glance-mac-v0.6.31.dmg", digest: digestA)])
        XCTAssertEqual(UpdateCheck.pick(answer, current: "0.6.31"), .newest(tag: "v0.6.31"))
        XCTAssertEqual(UpdateCheck.pick(json([Any]()), current: "0.6.31"), .newest(tag: "v0.6.31"))
    }

    func testDraftSkipped() {
        let answer = json([release("v0.6.32", draft: true, asset: "Glance-mac-v0.6.32.dmg", digest: digestA)])
        XCTAssertEqual(UpdateCheck.pick(answer, current: "0.6.31"), .newest(tag: "v0.6.31"))
    }

    func testMissingFileSkipped() {
        let answer = json([release("v0.6.33", asset: "Glance-win-v0.6.33.zip", digest: digestA),
                           release("v0.6.32", asset: "Glance.dmg", digest: digestA)])
        XCTAssertEqual(UpdateCheck.pick(answer, current: "0.6.31"), .newest(tag: "v0.6.31"))
    }

    func testMissingOrBadDigestSkipped() {
        let answer = json([release("v0.6.34", asset: "Glance-mac-v0.6.34.dmg", digest: nil),
                           release("v0.6.33", asset: "Glance-mac-v0.6.33.dmg", digest: "sha256:1234"),
                           release("v0.6.32", asset: "Glance-mac-v0.6.32.dmg", digest: digestA)])
        guard case let .available(tag, _, _) = UpdateCheck.pick(answer, current: "0.6.31") else { return XCTFail() }
        XCTAssertEqual(tag, "v0.6.32")
    }

    func testNonVersionTagsIgnored() {
        let answer = json([release("mac-deps-20261026", asset: "Glance-mac-mac-deps-20261026.dmg", digest: digestA)])
        XCTAssertEqual(UpdateCheck.pick(answer, current: "0.6.31"), .newest(tag: "v0.6.31"))
    }

    func testErrorAnswer() {
        let answer = Data(#"{"message": "API rate limit exceeded for 1.2.3.4.", "documentation_url": "https://docs.github.com"}"#.utf8)
        XCTAssertEqual(UpdateCheck.pick(answer, current: "0.6.31"), .error("GitHub said: API rate limit exceeded for 1.2.3.4."))
        XCTAssertEqual(UpdateCheck.pick(Data("<html>Bad gateway</html>".utf8), current: "0.6.31"), .error("GitHub's answer couldn't be read."))
    }
}
