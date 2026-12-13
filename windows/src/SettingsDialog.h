#pragma once

#include "Settings.h"

#include <functional>
#include <string>

/// The Settings window. Every control applies and saves immediately; there's no OK or Apply.
class SettingsDialog {
public:
    /// `currentFile`: what's on screen, for an update to open again once the new Glance starts.
    static void show(HWND owner, Settings* settings, std::function<void()> onChange,
                     std::function<std::wstring()> currentFile = {});
    /// For the message loop: keyboard navigation (Tab, Esc) inside the dialog.
    static bool handleMessage(MSG* message);
};
