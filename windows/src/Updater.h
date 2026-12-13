#pragma once

// Updates on request, never by themselves (docs/decisions/0001-updates-on-request.md): nothing
// here runs unless the person presses "Check for updates" or "Update now", or runs "Glance update".

#include "UpdateCheck.h"

#include <windows.h>

#include <functional>
#include <string>

namespace Updater {

/// This build's version, e.g. "0.6.31" (the release it came from is tagged "v0.6.31").
std::string currentVersion();

/// One request to GitHub for the releases list, then UpdateCheck::pick. Blocks: run it off the UI thread.
UpdateCheck::Result check();

/// The result in a sentence: "You have the newest build (v0.6.31)." / "v0.6.32 is available." / the error.
std::wstring describe(const UpdateCheck::Result& result);

/// Downloads the release's file, checks its SHA-256 against GitHub's, unpacks it and puts it in
/// place of this Glance (asking Windows for administrator rights if its folder needs them).
/// `progress` gets a sentence for each step. Blocks: run it off the UI thread. True when the new
/// version is in place and can be started (restart); otherwise `error` says why, nothing installed.
bool install(const UpdateCheck::Result& release, const std::function<void(const std::wstring&)>& progress,
             std::wstring& error);

/// Starts the new Glance, which waits for this one to close, then opens `file` (may be empty).
bool restart(const std::wstring& file);

/// At start: deletes files a previous update renamed (*.old) and its download folder.
void cleanUpAfterUpdate();

/// Handles Glance's own update command lines, before any window: "Glance update" (check and say,
/// never install), "--apply-update <from> <to>" (the copying, run as administrator when needed),
/// and "--wait-for <process id>". Returns true with `exitCode` set when Glance should stop there.
bool handleCommandLine(int argc, wchar_t** argv, int& exitCode);

}  // namespace Updater
