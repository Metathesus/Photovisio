# 0001. Updates on request, never by themselves

Date: 2026-12-13. Status: accepted. Modelled on Glass's ADR 0044 (wards999/Glass).

## Context

Glance is installed by hand: unzip the Windows download anywhere, or drag the Mac app to
Applications. Updating meant going to GitHub, downloading and replacing files by hand. Neither
version is code-signed (no Authenticode, no Developer ID), so there's no signature to vouch for a
download, and a viewer that contacts the internet unasked would surprise people.

## Decision

Glance updates only when you ask, in two steps:

1. **Check for updates** (Windows: Settings ▸ Updates, or `Glance update` at a command prompt;
   Mac: Glance ▸ Check for Updates…) makes one request to GitHub,
   `https://api.github.com/repos/wards999/Glance/releases?per_page=20`, and says either
   "You have the newest build (v0.6.31)" or "v0.6.32 is available". `Glance update` only checks
   and reports; it never installs.
2. **Update now** (only after a check found something) downloads, checks and installs it.

Nothing happens on its own: no checks at start, on a timer or in the background, and no
automatic downloads or installs.

**Choosing the release** (`windows/src/UpdateCheck.cpp`, `Sources/Glance/UpdateCheck.swift`,
unit-tested with sample answers and no network): the newest release that isn't a draft, whose tag
is a Glance version (`v<major>.<minor>.<patch>`, compared as numbers, never as text) newer than
the running build, and which has this platform's file, `Glance-win-<tag>.zip` or
`Glance-mac-<tag>.dmg`, with a `digest` (`sha256:<64 hex>`, published by GitHub for every
release file). Files without a digest are skipped. If GitHub answers with an error
(`{"message": ...}`, a rate limit say), Glance shows "GitHub said: ...".

**Trust**: the file's SHA-256 must equal GitHub's digest, or it's deleted and nothing is installed.
With no code signing, that check plus your pressing the button is the trust model for now.

**Installing on Windows** (`windows/src/Updater.cpp`): Windows' own `curl.exe` downloads to
`%LOCALAPPDATA%\Glance\updates\<tag>`, BCrypt checks the SHA-256, Windows' `tar.exe` unpacks.
The files are copied over Glance's own folder; files in use (the running `Glance.exe`, loaded
DLLs) are renamed `*.old` first and deleted at the next start, with the download. If the folder
isn't writable (Program Files, say), the new `Glance.exe --apply-update` does the copying as
administrator, after Windows' own prompt. Then the new Glance starts (`--wait-for` the old one's
process, so it closes and saves its settings first) and opens what was on screen. Glance has no
service or tray icon, so there's nothing else to restart.

**Installing on the Mac** (`Sources/Glance/Updater.swift`): URLSession downloads to
`~/Library/Application Support/Glance/updates/<tag>`, CryptoKit checks the SHA-256, the DMG is
mounted read-only (`hdiutil attach -nobrowse -readonly`), `ditto` copies Glance.app beside the
running one, `codesign --verify` checks the copy (an ad-hoc signature), the copy is swapped in
place of the running app, and a small shell process waits for this Glance to quit and `open`s the
new one. The app's identity is unchanged, so anything macOS allowed it carries over. If the app's
folder isn't writable, Glance says to open the DMG from GitHub and drag it in by hand.

**Releases**: each tag's builds (`.github/workflows/`) attach `Glance-win-<tag>.zip` and
`Glance-mac-<tag>.dmg` to a draft release of that tag, and fail if the tag isn't the version
compiled in (`windows/src/Version.h`, `Resources/Info.plist`). The draft is published by hand
after checking it, as before; GitHub adds each file's digest itself.

`GLANCE_UPDATE_FEED` (an environment variable, for testing) points the check at another releases
list, a `file:///` one included, so the whole path can be tried without a real release.

## Consequences

- The first real end-to-end test is updating from the first release that has this feature to the
  next one. Releases before it can't update themselves, and their downloads (`Glance-windows.zip`,
  `Glance.dmg`) aren't offered.
- Locally (Windows, 2026-12-13) the whole path was tried with `GLANCE_UPDATE_FEED`: a wrong digest
  deleted the download and installed nothing; the right one replaced the files (the running
  `Glance.exe` renamed and cleaned up at the next start) and restarted into the new Glance on the
  same picture.
- Release downloads are now named with their tag.
