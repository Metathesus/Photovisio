#include "Settings.h"
#include "../../common/Slideshow.h"

#include <shlobj.h>

#include <algorithm>
#include <cwchar>
#include <iterator>
#include <map>

namespace {

constexpr wchar_t kSection[] = L"Photovisio";

std::wstring appDataFolder(REFKNOWNFOLDERID id) {
    PWSTR appData = nullptr;
    std::wstring path;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &appData))) {
        path = std::wstring(appData) + L"\\Photovisio";
        CoTaskMemFree(appData);
        if (!CreateDirectoryW(path.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) path.clear();
    }
    return path;
}

}  // namespace

bool ensureUnicodeIni(const std::wstring& path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_EXISTS;
    DWORD written = 0;
    bool ok = WriteFile(f, L"\ufeff", 2, &written, nullptr) && written == 2;
    CloseHandle(f);
    return ok;
}

void importPreferences(const std::wstring& previous, const std::wstring& roaming) {
    if (roaming.empty() || previous.empty()) return;
    for (const auto* name : {L"\\Photovisio.ini", L"\\Parameters.ini"}) {
        // Never overwrite an existing profile or remove a portable user's backup.
        CopyFileW((previous + name).c_str(), (roaming + name).c_str(), TRUE);
    }
}

std::wstring dataFile(const wchar_t* name) {
    static const std::wstring folder = [] {
        auto roaming = appDataFolder(FOLDERID_RoamingAppData);
        if (roaming.empty()) return roaming;
        wchar_t exe[32768];
        DWORD n = GetModuleFileNameW(nullptr, exe, DWORD(std::size(exe)));
        if (n && n < std::size(exe)) {
            std::wstring path(exe, n);
            importPreferences(path.substr(0, path.find_last_of(L'\\')), roaming);
        }
        ensureUnicodeIni(roaming + L"\\Photovisio.ini");
        return roaming;
    }();
    return folder.empty() ? std::wstring() : folder + L"\\" + name;
}

std::wstring cacheFolder(const wchar_t* name) {
    static const auto folder = appDataFolder(FOLDERID_LocalAppData);
    return folder.empty() ? std::wstring() : folder + L"\\" + name;
}

Settings Settings::load() {
    Settings s;
    const std::wstring path = dataFile(L"Photovisio.ini");
    if (path.empty()) return s;

    // One read of the whole section rather than a file access per key: this runs at launch.
    std::wstring buffer(8192, L'\0');
    DWORD length = GetPrivateProfileSectionW(kSection, buffer.data(), static_cast<DWORD>(buffer.size()), path.c_str());
    std::map<std::wstring, std::wstring> values;
    for (size_t start = 0; start < length;) {
        std::wstring line(buffer.c_str() + start);
        start += line.size() + 1;
        size_t equals = line.find(L'=');
        if (equals != std::wstring::npos) values[line.substr(0, equals)] = line.substr(equals + 1);
    }
    auto number = [&](const wchar_t* key, int fallback) {
        auto it = values.find(key);
        return it == values.end() ? fallback : _wtoi(it->second.c_str());
    };
    auto flag = [&](const wchar_t* key, bool fallback) { return number(key, fallback ? 1 : 0) != 0; };

    s.sortOrder = static_cast<SortOrder>(std::clamp(number(L"SortOrder", 0), 0, 4));
    s.descending = flag(L"Descending", s.descending);
    s.wheelNavigates = flag(L"WheelNavigates", s.wheelNavigates);
    s.slideshowSeconds = pv::slideSeconds(number(L"SlideshowSeconds", s.slideshowSeconds));
    s.slideshowNextFolder = flag(L"SlideshowNextFolder", false);
    s.enlargeSmall = flag(L"EnlargeSmall", s.enlargeSmall);
    s.background = static_cast<COLORREF>(number(L"Background", static_cast<int>(s.background)));
    s.showInfo = flag(L"ShowInfo", s.showInfo);
    s.showFilename = flag(L"ShowFilename", s.showFilename);
    s.infoInCorner = flag(L"InfoInCorner", s.infoInCorner);
    s.pixelatedZoom = flag(L"PixelatedZoom", s.pixelatedZoom);
    s.showControls = flag(L"ShowControls", s.showControls);
    s.hideCursor = flag(L"HideCursor", s.hideCursor);
    s.prefetchCount = std::clamp(number(L"PrefetchCount", s.prefetchCount), 0, 8);
    s.cacheMB = std::clamp(number(L"CacheMB", s.cacheMB), 0, 65536);
    s.saveQuality = std::clamp(number(L"SaveQuality", s.saveQuality), 30, 100);
    s.keepAdjustments = flag(L"KeepAdjustments", s.keepAdjustments);
    s.includePictures = flag(L"IncludePictures", s.includePictures);
    s.includeVideos = flag(L"IncludeVideos", s.includeVideos);
    s.videoAutoplay = flag(L"VideoAutoplay", s.videoAutoplay);
    s.videoAdvance = flag(L"VideoAdvance", s.videoAdvance);
    s.videoPreviews = flag(L"VideoPreviews", s.videoPreviews);
    s.subtitleMode = std::clamp(number(L"SubtitleMode", s.subtitleMode), 0, 1);
    s.subtitleLanguage = std::max(0, number(L"SubtitleLanguage", s.subtitleLanguage));
    s.videoVolume = std::clamp(number(L"VideoVolume", s.videoVolume), 0, 100);
    s.videoMuted = flag(L"VideoMuted", s.videoMuted);
    s.holdToZoom = number(L"HoldToZoom", 0) >= 2;  // 2 enables images in older profiles.
    s.holdZoomPercent = std::clamp(number(L"HoldZoomPercent", s.holdZoomPercent), 150, 400);
    return s;
}

void Settings::save() const {
    const std::wstring path = dataFile(L"Photovisio.ini");
    if (path.empty()) return;
    std::wstring section;
    auto put = [&](const wchar_t* key, long long value) {
        section += key;
        section += L'=';
        section += std::to_wstring(value);
        section += L'\0';
    };
    put(L"SortOrder", static_cast<int>(sortOrder));
    put(L"Descending", descending);
    put(L"WheelNavigates", wheelNavigates);
    put(L"SlideshowSeconds", slideshowSeconds);
    put(L"SlideshowNextFolder", slideshowNextFolder);
    put(L"EnlargeSmall", enlargeSmall);
    put(L"Background", static_cast<long long>(background));
    put(L"ShowInfo", showInfo);
    put(L"ShowFilename", showFilename);
    put(L"InfoInCorner", infoInCorner);
    put(L"PixelatedZoom", pixelatedZoom);
    put(L"ShowControls", showControls);
    put(L"HideCursor", hideCursor);
    put(L"PrefetchCount", prefetchCount);
    put(L"CacheMB", cacheMB);
    put(L"SaveQuality", saveQuality);
    put(L"KeepAdjustments", keepAdjustments);
    put(L"IncludePictures", includePictures);
    put(L"IncludeVideos", includeVideos);
    put(L"VideoAutoplay", videoAutoplay);
    put(L"VideoAdvance", videoAdvance);
    put(L"VideoPreviews", videoPreviews);
    put(L"SubtitleMode", subtitleMode);
    put(L"SubtitleLanguage", subtitleLanguage);
    put(L"VideoVolume", videoVolume);
    put(L"VideoMuted", videoMuted);
    put(L"HoldToZoom", holdToZoom ? 2 : 0);
    put(L"HoldZoomPercent", holdZoomPercent);
    section += L'\0';
    WritePrivateProfileSectionW(kSection, section.c_str(), path.c_str());
}
