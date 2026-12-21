#pragma once

#include <windows.h>

#include <string>

enum class SortOrder { Name = 0, Modified, Created, Size, Random };

/// Where Photovisio keeps a file of its own (Photovisio.ini, Parameters.ini, Pages.ini): beside
/// Photovisio.exe, so the folder is all there is to Photovisio and copying it takes your settings along.
/// If that folder can't be written to (Program Files, say), %APPDATA%\Photovisio instead.
std::wstring dataFile(const wchar_t* name);

/// Preferences, edited in the Settings dialog. Stored in Photovisio.ini (see dataFile), which is
/// only an implementation detail: nobody needs to edit it by hand.
struct Settings {
    // General
    SortOrder sortOrder = SortOrder::Name;
    bool descending = false;
    bool loop = false;
    bool wheelNavigates = true;  // otherwise the wheel zooms (Ctrl+wheel always zooms)
    bool escapeCloses = false;    // otherwise Esc only leaves full screen
    int slideshowSeconds = 3;

    // Display
    int openIn = 0;               // 0 full screen, 1 a window, 2 as you left it
    bool wasFullScreen = false;   // whether Photovisio was in full screen when it last closed
    bool startFullScreen() const { return openIn == 0 || (openIn == 2 && wasFullScreen); }
    bool enlargeSmall = true;
    COLORREF background = RGB(0, 0, 0);
    bool showInfo = false;
    bool showFilename = false;
    bool infoInCorner = false;  // show the info while the mouse is in the top-left corner
    bool pixelatedZoom = true;  // individual pixels above 400%
    bool showControls = true;   // button bar when the mouse nears the bottom (navigation buttons)
    bool hideCursor = true;     // over the picture (full screen or a window), after the mouse stops

    // Performance
    int prefetchCount = 3;
    int cacheMB = 0;  // 0: automatic, a quarter of RAM up to 4 GB

    // Editing
    int saveQuality = 90;         // JPEG quality, percent
    bool keepAdjustments = false; // carry brightness etc. on to the next image (F4)

    // What next/previous visit in a folder, in the sort order (the file you opened is always there).
    bool includePictures = true;
    bool includeVideos = true;
    bool includePdfs = false;

    // PDF
    int pdfLayout = 0;            // 0 automatic, 1 single page, 2 two pages, 3 two pages with cover
    bool pdfRightToLeft = false;
    bool rememberPdfZoom = true;  // each PDF reopens at the zoom (and position) you left it at
    int holdToZoom = 1;           // 0 off, 1 PDFs only, 2 PDFs and images
    int holdZoomPercent = 250;

    // Video (needs libmpv-2.dll beside Photovisio.exe)
    bool videoAutoplay = true;    // start playing when you stop on a video
    bool videoPreviews = true;    // pictures above the timeline as you hover along it
    bool videoLoopShort = false;   // loop silent clips under 30 seconds, like GIFs
    int subtitleMode = 0;         // 0 only forced (foreign dialogue), 1 always
    int subtitleLanguage = 0;     // index into Video::languages(); 0 English
    int videoVolume = 100;        // percent, as last left (saved when Photovisio closes)
    bool videoMuted = false;      // likewise

    // Window position, remembered between runs (empty: centred, 80% of the screen)
    RECT windowRect{};
    bool maximized = false;

    static Settings load();
    void save() const;
};
