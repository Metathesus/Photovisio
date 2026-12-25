#pragma once

#include <windows.h>

#include <string>

enum class SortOrder { Name = 0, Modified, Created, Size, Random };

/// Roaming preferences and machine-local caches.
std::wstring dataFile(const wchar_t* name);
std::wstring cacheFolder(const wchar_t* name);
void importPreferences(const std::wstring& previous, const std::wstring& roaming);
bool ensureUnicodeIni(const std::wstring& path);

/// Viewer preferences stored in Photovisio.ini.
struct Settings {
    // General
    SortOrder sortOrder = SortOrder::Name;
    bool descending = false;
    bool wheelNavigates = true;  // otherwise the wheel zooms (Ctrl+wheel always zooms)
    int slideshowSeconds = 3;
    bool slideshowNextFolder = false;

    // Display
    bool enlargeSmall = true;
    COLORREF background = RGB(0, 0, 0);
    bool showInfo = false;
    bool showFilename = false;
    bool infoInCorner = false;  // show the info while the mouse is in the top-left corner
    bool pixelatedZoom = true;  // individual pixels above 400%
    bool showControls = true;   // button bar when the mouse nears the bottom (navigation buttons)
    bool hideCursor = true;     // over the picture, after the mouse stops

    // Performance
    int prefetchCount = 3;
    int cacheMB = 0;  // 0: automatic, a quarter of RAM up to 4 GB

    // Editing
    int saveQuality = 90;         // JPEG quality, percent
    bool keepAdjustments = false; // carry brightness etc. on to the next image (F4)

    // What next/previous visit in a folder, in the sort order (the file you opened is always there).
    bool includePictures = true;
    bool includeVideos = true;

    bool holdToZoom = false;
    int holdZoomPercent = 250;

    // Video (needs libmpv-2.dll beside Photovisio.exe)
    bool videoAutoplay = true;    // start playing when you stop on a video
    bool videoAdvance = true;
    bool videoPreviews = true;    // pictures above the timeline as you hover along it
    int subtitleMode = 0;         // 0 only forced (foreign dialogue), 1 always
    int subtitleLanguage = 0;     // index into Video::languages(); 0 English
    int videoVolume = 100;        // percent, as last left (saved when Photovisio closes)
    bool videoMuted = false;      // likewise

    static Settings load();
    void save() const;
};
