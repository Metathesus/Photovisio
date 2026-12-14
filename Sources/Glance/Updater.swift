import AppKit
import CryptoKit

/// Updates on request, never by themselves (docs/decisions/0001-updates-on-request.md): nothing
/// here runs unless the person chooses Glance ▸ Check for Updates… and then Update Now.
@MainActor
enum Updater {
    private static var busy = false
    private static var panel: NSPanel?
    private static var panelText: NSTextField?

    static var currentVersion: String {
        Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? "0.0.0"
    }

    /// Downloads and their unpacked copies, until the next start.
    static var updatesFolder: URL {
        FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
            .appendingPathComponent("Glance/updates", isDirectory: true)
    }

    /// One request to GitHub, then the answer in an alert; Update Now there is the only way on.
    static func check() {
        guard !busy else { return }
        busy = true
        Task {
            let result = await fetch()
            busy = false
            let alert = NSAlert()
            alert.messageText = UpdateCheck.describe(result)
            switch result {
            case .newest:
                alert.informativeText = "Glance looks for a newer version only when you ask."
                alert.addButton(withTitle: "OK")
                alert.runModal()
            case .error:
                alert.alertStyle = .warning
                alert.addButton(withTitle: "OK")
                alert.runModal()
            case let .available(tag, url, sha256):
                alert.informativeText = "Update Now downloads it from GitHub, checks it, puts it in place of this Glance and reopens it."
                alert.addButton(withTitle: "Update Now")
                alert.addButton(withTitle: "Later")
                if alert.runModal() == .alertFirstButtonReturn { install(tag: tag, url: url, sha256: sha256) }
            }
        }
    }

    private static func fetch() async -> UpdateCheck.Result {
        // GLANCE_UPDATE_FEED: another address for the releases list, for testing (a file:// URL works).
        let feed = ProcessInfo.processInfo.environment["GLANCE_UPDATE_FEED"].flatMap(URL.init(string:)) ?? UpdateCheck.releasesURL
        var request = URLRequest(url: feed, cachePolicy: .reloadIgnoringLocalCacheData, timeoutInterval: 30)
        request.setValue("application/vnd.github+json", forHTTPHeaderField: "Accept")
        request.setValue("Glance/\(currentVersion)", forHTTPHeaderField: "User-Agent")
        do {
            let (data, _) = try await URLSession.shared.data(for: request)
            return UpdateCheck.pick(data, current: currentVersion)
        } catch {
            return .error("Couldn't reach GitHub: \(error.localizedDescription)")
        }
    }

    // MARK: - Update Now

    private static func install(tag: String, url: URL, sha256: String) {
        let app = Bundle.main.bundleURL
        let folder = app.deletingLastPathComponent()
        guard app.pathExtension == "app", FileManager.default.isWritableFile(atPath: folder.path) else {
            let alert = NSAlert()
            alert.messageText = "Glance can't replace itself in \(folder.path)."
            alert.informativeText = "Open \(tag)'s Glance-mac-\(tag).dmg from GitHub and drag Glance to Applications by hand."
            alert.addButton(withTitle: "Open the Download Page")
            alert.addButton(withTitle: "Cancel")
            if alert.runModal() == .alertFirstButtonReturn,
               let page = URL(string: "https://github.com/wards999/Glance/releases/tag/\(tag)") {
                NSWorkspace.shared.open(page)
            }
            return
        }
        busy = true
        showProgress("Downloading \(tag)…")
        Task {
            let outcome = await Task.detached { () -> String? in
                await perform(tag: tag, url: url, sha256: sha256, app: app)
            }.value
            busy = false
            hideProgress()
            if let problem = outcome {
                let alert = NSAlert()
                alert.alertStyle = .warning
                alert.messageText = "\(tag) wasn't installed."
                alert.informativeText = problem
                alert.runModal()
                return
            }
            relaunch(app)
        }
    }

    /// The download, check and swap, off the main thread. Nil when the new Glance is in place.
    nonisolated private static func perform(tag: String, url: URL, sha256: String, app: URL) async -> String? {
        let fm = FileManager.default
        let work = await updatesFolder.appendingPathComponent(tag, isDirectory: true)
        try? fm.removeItem(at: work)
        do { try fm.createDirectory(at: work, withIntermediateDirectories: true) } catch {
            return "Glance's update folder couldn't be made."
        }
        let dmg = work.appendingPathComponent(UpdateCheck.macAsset(tag))
        do {
            let (downloaded, _) = try await URLSession.shared.download(from: url)
            try fm.moveItem(at: downloaded, to: dmg)
        } catch {
            try? fm.removeItem(at: work)
            return "The download failed: \(error.localizedDescription)"
        }

        await showProgress("Checking the download…")
        guard fileSHA256(dmg) == sha256 else {
            try? fm.removeItem(at: work)
            return "The download didn't match the SHA-256 GitHub published for it, so it was deleted and nothing was installed."
        }

        await showProgress("Installing \(tag)…")
        let mount = work.appendingPathComponent("mount", isDirectory: true)
        guard run("/usr/bin/hdiutil", ["attach", dmg.path, "-nobrowse", "-readonly", "-noautoopen", "-mountpoint", mount.path]) == 0 else {
            return "The download couldn't be opened."
        }
        let copy = app.deletingLastPathComponent().appendingPathComponent(".Glance-\(tag).app")
        try? fm.removeItem(at: copy)
        let copied = run("/usr/bin/ditto", [mount.appendingPathComponent("Glance.app").path, copy.path]) == 0
        _ = run("/usr/bin/hdiutil", ["detach", mount.path, "-quiet"])
        guard copied else {
            try? fm.removeItem(at: copy)
            return "The new Glance couldn't be copied next to this one."
        }
        guard run("/usr/bin/codesign", ["--verify", copy.path]) == 0 else {
            try? fm.removeItem(at: copy)
            return "The new Glance didn't pass macOS's signature check (codesign --verify)."
        }
        // The swap: this Glance steps aside, the new one takes its name. Its identity is the same,
        // so any permissions carry over.
        let old = app.deletingLastPathComponent().appendingPathComponent(".Glance-old-\(ProcessInfo.processInfo.processIdentifier).app")
        do {
            try fm.moveItem(at: app, to: old)
        } catch {
            try? fm.removeItem(at: copy)
            return "This Glance couldn't be moved aside: \(error.localizedDescription)"
        }
        do {
            try fm.moveItem(at: copy, to: app)
        } catch {
            try? fm.moveItem(at: old, to: app)  // put this one back
            try? fm.removeItem(at: copy)
            return "The new Glance couldn't be put in place: \(error.localizedDescription)"
        }
        try? fm.removeItem(at: old)
        return nil
    }

    nonisolated private static func fileSHA256(_ file: URL) -> String? {
        guard let handle = try? FileHandle(forReadingFrom: file) else { return nil }
        defer { try? handle.close() }
        var hash = SHA256()
        while let chunk = try? handle.read(upToCount: 1 << 20), !chunk.isEmpty { hash.update(data: chunk) }
        return hash.finalize().map { String(format: "%02x", $0) }.joined()
    }

    @discardableResult
    nonisolated private static func run(_ tool: String, _ arguments: [String]) -> Int32 {
        let process = Process()
        process.executableURL = URL(fileURLWithPath: tool)
        process.arguments = arguments
        process.standardOutput = FileHandle.nullDevice
        process.standardError = FileHandle.nullDevice
        do { try process.run() } catch { return -1 }
        process.waitUntilExit()
        return process.terminationStatus
    }

    /// A small shell waits for this Glance to quit, then opens the new one.
    private static func relaunch(_ app: URL) {
        let pid = ProcessInfo.processInfo.processIdentifier
        let shell = Process()
        shell.executableURL = URL(fileURLWithPath: "/bin/sh")
        shell.arguments = ["-c", "while kill -0 \(pid) 2>/dev/null; do sleep 0.2; done; /usr/bin/open \"$0\"", app.path]
        try? shell.run()
        NSApp.terminate(nil)
    }

    /// At start: what an earlier update left behind.
    nonisolated static func cleanUp() {
        Task.detached {
            let fm = FileManager.default
            try? fm.removeItem(at: await updatesFolder)
            // An old copy the swap couldn't delete: .Glance-old-<pid>.app beside this Glance.
            let folder = Bundle.main.bundleURL.deletingLastPathComponent()
            let names = (try? fm.contentsOfDirectory(atPath: folder.path)) ?? []
            for name in names where name.hasPrefix(".Glance-old-") && name.hasSuffix(".app") {
                try? fm.removeItem(at: folder.appendingPathComponent(name))
            }
        }
    }

    // MARK: - Progress

    private static func showProgress(_ text: String) {
        if panel == nil {
            let label = NSTextField(labelWithString: text)
            label.frame = NSRect(x: 56, y: 22, width: 300, height: 20)
            let spinner = NSProgressIndicator(frame: NSRect(x: 20, y: 22, width: 20, height: 20))
            spinner.style = .spinning
            spinner.startAnimation(nil)
            let window = NSPanel(contentRect: NSRect(x: 0, y: 0, width: 380, height: 64),
                                 styleMask: [.titled, .utilityWindow], backing: .buffered, defer: false)
            window.title = "Updating Glance"
            window.contentView?.addSubview(spinner)
            window.contentView?.addSubview(label)
            window.center()
            window.isFloatingPanel = true
            panel = window
            panelText = label
        }
        panelText?.stringValue = text
        panel?.orderFront(nil)
    }

    private static func hideProgress() {
        panel?.orderOut(nil)
    }
}
