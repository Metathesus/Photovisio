#pragma once

#include "Adjustments.h"

#include <windows.h>

#include <functional>

/// Sliders for brightness, contrast, colour balance and so on. Changes show immediately.
class AdjustmentsDialog {
public:
    enum class Action { Keep, Save, Clear };
    using Handler = std::function<void(Action)>;
    static void close();
    using Changed = std::function<void(const Adjustments&)>;
    static void show(HWND owner, const Adjustments& current, Changed onChange, Handler action);
    /// Reflects adjustments changed elsewhere (a new image, F5) without reporting a change.
    static void update(const Adjustments& adjustments, bool keep, bool remembered);
    static bool handleMessage(MSG* message);
};
