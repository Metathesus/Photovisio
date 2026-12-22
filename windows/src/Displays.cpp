#include "Displays.h"
#include "Language.h"
#include "Settings.h"
#include <algorithm>
#include <cwchar>

namespace Displays {
namespace {
constexpr int first = 2100;
constexpr wchar_t primary[] = L"primary";

std::wstring preference() {
    wchar_t value[512]{};
    GetPrivateProfileStringW(L"Display", L"Target", L"", value, 512, dataFile(L"Photovisio.ini").c_str());
    return value;
}

// Only query physical names for the menu or a fixed target, never on a frame tick.
Screens connected(bool identify) {
    Screens screens;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR h, HDC, LPRECT, LPARAM data) -> BOOL {
        MONITORINFOEXW info{};
        info.cbSize = sizeof(info);
        if (GetMonitorInfoW(h, &info)) {
            auto& list = *reinterpret_cast<Screens*>(data);
            list.push_back({h, info.szDevice, info.szDevice, (info.dwFlags & MONITORINFOF_PRIMARY) != 0});
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&screens));
    std::sort(screens.begin(), screens.end(), [](const Screen& a, const Screen& b) {
        return a.id < b.id;
    });
    if (!identify) return screens;

    UINT32 pathCount = 0, modeCount = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount) != ERROR_SUCCESS)
        return screens;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(pathCount);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount, modes.data(), nullptr)
        != ERROR_SUCCESS) return screens;
    for (UINT32 i = 0; i < pathCount; ++i) {
        auto& path = paths[i];
        DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
        source.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof(source),
                         path.sourceInfo.adapterId, path.sourceInfo.id};
        DISPLAYCONFIG_TARGET_DEVICE_NAME target{};
        target.header = {DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME, sizeof(target),
                         path.targetInfo.adapterId, path.targetInfo.id};
        if (DisplayConfigGetDeviceInfo(&source.header) || DisplayConfigGetDeviceInfo(&target.header)) continue;
        for (auto& s : screens) {
            if (s.id != source.viewGdiDeviceName) continue;
            // Keep the physical path instead of a display number that Windows can reassign.
            if (*target.monitorDevicePath) s.id = target.monitorDevicePath;
            if (*target.monitorFriendlyDeviceName) s.label = target.monitorFriendlyDeviceName;
            break;
        }
    }
    return screens;
}
} // namespace

HMONITOR choose(const Screens& screens, const std::wstring& key, HMONITOR automatic) {
    HMONITOR fallback = screens.empty() ? nullptr : screens.front().handle;
    bool found = false;
    for (const auto& screen : screens) {
        if (screen.primary) fallback = screen.handle;
        if (screen.handle == automatic) found = true;
        if (!key.empty() && _wcsicmp(screen.id.c_str(), key.c_str()) == 0) return screen.handle;
    }
    return key != primary && found ? automatic : fallback;
}

HMONITOR next(const Screens& screens, HMONITOR current) {
    for (size_t i = 0; i < screens.size(); ++i)
        if (screens[i].handle == current) return screens[(i + 1) % screens.size()].handle;
    return choose(screens, primary, nullptr);
}

HMONITOR preferred(HMONITOR automatic) {
    auto key = preference();
    MONITORINFO info{sizeof(info)};
    if (key.empty() && automatic && GetMonitorInfoW(automatic, &info)) return automatic;
    return choose(connected(!key.empty() && key != primary), key, automatic);
}

HMONITOR next(HWND viewer) {
    return next(connected(false), MonitorFromWindow(viewer, MONITOR_DEFAULTTONEAREST));
}

void Menu::append(HMENU parent) {
    auto selected = preference();
    HMENU child = CreatePopupMenu();
    values_.clear();
    auto add = [&](const std::wstring& id, const std::wstring& text) {
        AppendMenuW(child, MF_STRING | (id == selected ? MF_CHECKED : 0), first + values_.size(), text.c_str());
        values_.push_back(id);
    };
    add(L"", tr(L"Automatique", L"Automatic"));
    add(primary, tr(L"Écran principal", L"Primary display"));
    AppendMenuW(child, MF_SEPARATOR, 0, nullptr);
    int number = 0;
    for (const auto& s : connected(true)) {
        auto title = std::wstring(tr(L"Écran ", L"Display ")) + std::to_wstring(++number) + L" — ";
        for (auto c : s.label) {
            if (c == L'&') title += c;
            title += c;
        }
        add(s.id, title);
    }
    if (std::find(values_.begin(), values_.end(), selected) == values_.end())
        AppendMenuW(child, MF_GRAYED | MF_CHECKED, 0, tr(L"Écran déconnecté (automatique)", L"Disconnected display (automatic)"));
    AppendMenuW(parent, MF_POPUP, UINT_PTR(child), tr(L"Écran de visionnage", L"Viewing display"));
}

bool Menu::select(HWND owner, int command) const {
    if (command < first || size_t(command - first) >= values_.size()) return false;
    if (WritePrivateProfileStringW(L"Display", L"Target", values_[command - first].c_str(),
                                   dataFile(L"Photovisio.ini").c_str())) return true;
    MessageBoxW(owner, tr(L"Impossible d’enregistrer l’écran choisi.", L"Could not save display preference."),
                L"Photovisio", MB_ICONWARNING);
    return false;
}
} // namespace Displays
