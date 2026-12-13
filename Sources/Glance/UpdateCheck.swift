import Foundation

/// Picking an update from GitHub's list of releases: no network here, so it's unit-tested
/// (Tests/GlanceTests) with sample answers. See docs/decisions/0001-updates-on-request.md.
enum UpdateCheck {
    /// The releases list Glance asks GitHub for: newest first.
    static let releasesURL = URL(string: "https://api.github.com/repos/wards999/Glance/releases?per_page=20")!

    struct Version: Comparable, Equatable {
        let parts: [Int]  // major, minor, patch
        static func < (a: Version, b: Version) -> Bool { a.parts.lexicographicallyPrecedes(b.parts) }
    }

    /// "v0.6.31" (or "0.6.31") as (0, 6, 31); nil for any other shape ("mac-deps-20261026").
    static func version(_ tag: String) -> Version? {
        let text = tag.hasPrefix("v") || tag.hasPrefix("V") ? String(tag.dropFirst()) : tag
        let pieces = text.split(separator: ".", omittingEmptySubsequences: false)
        guard pieces.count == 3 else { return nil }
        var parts: [Int] = []
        for piece in pieces {
            guard !piece.isEmpty, piece.count <= 6, piece.allSatisfy({ $0.isASCII && $0.isNumber }), let n = Int(piece) else { return nil }
            parts.append(n)
        }
        return Version(parts: parts)
    }

    /// This platform's file in a release: "Glance-mac-v0.6.31.dmg".
    static func macAsset(_ tag: String) -> String { "Glance-mac-\(tag).dmg" }

    enum Result: Equatable {
        case newest(tag: String)                                  // "You have the newest build (v0.6.31)"
        case available(tag: String, url: URL, sha256: String)     // sha256: 64 lowercase hex
        case error(String)                                        // ready to show
    }

    /// From GitHub's answer, the newest release that isn't a draft, has a tag in Glance's format
    /// newer than `current` (e.g. "0.6.30"), and has `asset(tag)` among its files with a SHA-256
    /// digest. GitHub's error answers ({"message": ...}) come back as "GitHub said: ...".
    static func pick(_ json: Data, current: String, asset: (String) -> String = macAsset) -> Result {
        guard let root = try? JSONSerialization.jsonObject(with: json) else {
            return .error("GitHub's answer couldn't be read.")
        }
        if let object = root as? [String: Any] {
            let message = object["message"] as? String ?? "(no message)"
            return .error("GitHub said: \(message)")
        }
        guard let releases = root as? [[String: Any]] else { return .error("GitHub's answer couldn't be read.") }
        guard let running = version(current) else { return .error("This build's version (\(current)) isn't one Glance can compare.") }
        var best: (version: Version, result: Result)?
        for release in releases {
            if release["draft"] as? Bool == true { continue }
            guard let tag = release["tag_name"] as? String, let v = version(tag), v > running else { continue }
            if let best, v <= best.version { continue }
            guard let assets = release["assets"] as? [[String: Any]],
                  let file = assets.first(where: { $0["name"] as? String == asset(tag) }),
                  let digest = file["digest"] as? String, digest.hasPrefix("sha256:"),
                  let link = file["browser_download_url"] as? String, let url = URL(string: link) else { continue }
            let hex = digest.dropFirst("sha256:".count).lowercased()
            guard hex.count == 64, hex.allSatisfy({ $0.isHexDigit }) else { continue }  // never installed unchecked
            best = (v, .available(tag: tag, url: url, sha256: hex))
        }
        return best?.result ?? .newest(tag: current.hasPrefix("v") ? current : "v" + current)
    }

    /// The result in a sentence.
    static func describe(_ result: Result) -> String {
        switch result {
        case .newest(let tag): return "You have the newest build (\(tag))."
        case .available(let tag, _, _): return "\(tag) is available."
        case .error(let message): return message
        }
    }
}
