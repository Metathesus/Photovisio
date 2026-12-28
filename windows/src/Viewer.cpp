#include "ViewerInternal.h"
#include "../../common/Slideshow.h"
#include "MediaBar.h"

#include "AdjustmentsDialog.h"
#include "Editing.h"
#include "ShellActions.h"
#include "ParameterStore.h"
#include "Language.h"
#include "MediaTools.h"
#include "Displays.h"
#include "Ui.h"

#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <thread>

using namespace viewer_detail;

namespace {
constexpr wchar_t kClassName[] = L"PhotovisioViewer";
constexpr int kSlideshowChoices[] = {1, 2, 3, 5, 10, 30};

enum Command {
    CmdOpen = 1,
    CmdSaveAs,
    CmdReload,
    CmdReveal,
    CmdWallpaper,
    CmdCopy,
    CmdCopyPath,
    CmdInfo,
    CmdFilename,
    CmdFirst,
    CmdLast,
    CmdLoop,
    CmdSlideshow,
    CmdRotateRight,
    CmdRotateLeft,
    CmdCrop,
    CmdRevert,
    CmdAutoCorrect,
    CmdAdjustments,
    CmdKeepAdjustments,
    CmdZoomIn,
    CmdZoomOut,
    CmdFit,
    CmdActual,
    CmdEnlarge,
    CmdBackToBrowser,
    CmdNextDisplay,
    CmdRecycle,
    CmdPrint,
    CmdPaste,
    CmdDateNow,
    CmdDateTaken,
    CmdNextPage,
    CmdPreviousPage,
    CmdSaveParameters,
    CmdClearParameters,
    CmdControls,
    CmdCustomInterval,
    CmdPlayPause,
    CmdMute,
    CmdNextFile,
    CmdPreviousFile,
    CmdExit,
    CmdIntervalBase = 200,  // + index into kSlideshowChoices
};

}  // namespace

Viewer::Viewer(HINSTANCE instance) : instance_(instance), settings_(Settings::load()) {
    appliedSort_ = settings_.sortOrder;
    appliedDescending_ = settings_.descending;
}

Viewer::~Viewer() {
    pipeline_.reset();
}

// MARK: - Window

bool Viewer::create() {
    WNDCLASSEXW wc{sizeof(wc)};
    wc.style = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    // photovisio.ico (resource 1): large for Alt+Tab, small for the title bar and taskbar.
    wc.hIcon = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON),
                                             GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));
    wc.hIconSm = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                               GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
    // Black from the very first frame, before anything is drawn.
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);

    // Hidden until beginViewing places the viewer on the chosen monitor.
    // Clipping children keeps painting off the video's window when there is one.
    hwnd_ = CreateWindowExW(WS_EX_ACCEPTFILES, kClassName, L"Photovisio", WS_POPUP | WS_CLIPCHILDREN, 0, 0, 1, 1,
                            nullptr, nullptr, instance_, this);
    if (!hwnd_) return false;

    // Loading the GPU driver is the slowest part of starting up, so it runs on its own thread
    // and the window hears when it's done; nothing waits for it.
    pendingDevice_ = std::async(std::launch::async, [hwnd = hwnd_] {
        auto device = createDevice();
        PostMessageW(hwnd, WM_APP_GPU_READY, 0, 0);
        return device;
    });

    unsigned threads = std::clamp(std::thread::hardware_concurrency() / 4, 2u, 4u);
    pipeline_ = std::make_unique<Pipeline>(hwnd_, WM_APP_DECODED, cacheLimit(), threads);
    trace("window and decoder threads created");
    return true;
}

size_t Viewer::cacheLimit() const {
    if (settings_.cacheMB > 0) return size_t(settings_.cacheMB) << 20;
    MEMORYSTATUSEX memory{sizeof(memory)};
    GlobalMemoryStatusEx(&memory);
    return static_cast<size_t>(std::min<ULONGLONG>(memory.ullTotalPhys / 4, ULONGLONG(4) << 30));
}

void Viewer::setInterval(int seconds) {
    if (seconds == interval() || seconds != pv::slideSeconds(seconds)) return;
    settings_.slideshowSeconds = seconds;
    settings_.save();
    if (slideshow_) SetTimer(hwnd_, kSlideshowTimer, UINT(seconds) * 1000, nullptr);
}

void Viewer::invalidateFile(const std::wstring& path) {
    if (pipeline_) pipeline_->invalidate(path);
    forgetGpu(path);
}

void Viewer::browse(std::vector<FileEntry> files, const std::wstring& path, SortOrder order, bool descending,
                    bool pictures, bool videos) {
    slidePictures_ = pictures;
    slideVideos_ = videos;
    changed_ = false;
    settings_.sortOrder = appliedSort_ = order;
    settings_.descending = appliedDescending_ = descending;
    navigator_.setFiles(std::move(files), path);
    frame_ = 0;
    showCurrent();
    show();
}

void Viewer::show() {
    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
    SetFocus(hwnd_);
    UpdateWindow(hwnd_);
}

void Viewer::back() {
    if (!IsWindowVisible(hwnd_)) return;
    std::wstring path = navigator_.current() ? *navigator_.current() : L"";
    setSlideshow(false);
    if (GetCapture() == hwnd_) ReleaseCapture();
    dragging_ = zoomBox_ = selecting_ = holdPending_ = magnifying_ = false;
    KillTimer(hwnd_, kHoldTimer);
    navigator_.setFiles({}, L"");
    pipeline_->prefetch({});
    showCurrent();
    ShowWindow(hwnd_, SW_HIDE);
    if (onReturn) onReturn(path, settings_.sortOrder, settings_.descending);
}

void Viewer::paintWithGdi(HDC dc) {
    RECT client{};
    GetClientRect(hwnd_, &client);
    HBRUSH background = CreateSolidBrush(settings_.background);
    FillRect(dc, &client, background);
    DeleteObject(background);
    // GDI can't rotate cheaply; a rotated photo simply waits the extra moment for the GPU.
    if (!current_ || current_->info.orientation != 1 || quarterTurns_ != 0) return;

    double width, height;
    viewSize(width, height);
    const double left = width / 2 - centerX_ * zoom_;
    const double top = height / 2 - centerY_ * zoom_;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = static_cast<LONG>(current_->width);
    info.bmiHeader.biHeight = -static_cast<LONG>(current_->height);  // top-down rows
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, nullptr);
    StretchDIBits(dc, static_cast<int>(std::lround(left)), static_cast<int>(std::lround(top)),
                  static_cast<int>(std::lround(orientedWidth() * zoom_)), static_cast<int>(std::lround(orientedHeight() * zoom_)),
                  0, 0, static_cast<int>(current_->width), static_cast<int>(current_->height), current_->pixels.get(), &info,
                  DIB_RGB_COLORS, SRCCOPY);
    trace("first image painted with GDI");
}

LRESULT CALLBACK Viewer::windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        reinterpret_cast<Viewer*>(create->lpCreateParams)->hwnd_ = hwnd;
    }
    auto* viewer = reinterpret_cast<Viewer*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    return viewer ? viewer->handle(message, wParam, lParam) : DefWindowProcW(hwnd, message, wParam, lParam);
}

LRESULT Viewer::handle(UINT message, WPARAM wParam, LPARAM lParam) {
    if (Ui::menuMessage(message, lParam)) return TRUE;
    switch (message) {
    case WM_APP_DECODED:
        onDecoded(std::unique_ptr<DecodeResult>(reinterpret_cast<DecodeResult*>(lParam)));
        return 0;

    case WM_APP_FOLDER: {
        std::unique_ptr<FolderResult> result(reinterpret_cast<FolderResult*>(lParam));
        if (result->albumGeneration) {
            if (!slideshow_ || !findingAlbum_ || result->albumGeneration != albumGeneration_) return 0;
            findingAlbum_ = false;
            if (result->files.empty()) {
                setSlideshow(false);
                return 0;
            }
            navigator_.setFiles(std::move(result->files), L"");
            changed_ = true;
            frame_ = 0;
            showCurrent();
            setSlideshow(true);
            return 0;
        }
        if (result->selected.empty()) {
            navigator_.setFiles(std::move(result->files), L"");
            frame_ = 0;
            showCurrent();
        } else if (const std::wstring* now = navigator_.current(); now && samePath(*now, result->selected)) {
            // Only if you haven't opened something else meanwhile.
            navigator_.setFiles(std::move(result->files), result->selected);
            updateTitle();
            prefetchNeighbors();
            render();
        }
        return 0;
    }

    case WM_APP_ANIMATION: {
        std::unique_ptr<AnimationResult> result(reinterpret_cast<AnimationResult*>(lParam));
        if (result->generation != animationGeneration_ || !result->animation || result->animation->frames.size() < 2 || !current_ ||
            !samePath(result->path, current_->info.path)) {
            return 0;  // you've moved on
        }
        animation_ = result->animation;
        animationFrame_ = 0;
        showAnimationFrame();
        return 0;
    }

    case WM_APP_VIDEO:
        if (video_ && video_->handleEvents()) {
            updateTitle();
            syncVideoControls();  // the size and length, for the info
        }
        return 0;

    case WM_APP_VIDEO_PREVIEW:
        if (video_) video_->takePreview(lParam);
        return 0;

    case WM_APP_GPU_READY:
        // Swap to GPU drawing; the picture doesn't move, only the drawing path changes.
        if (!context_ && initGraphics()) {
            if (current_) shown_ = gpuFor(currentKey_, current_);
            if (animation_) {
                showAnimationFrame();  // a GIF's frames can be ready before the GPU is
            } else {
                render();
            }
        }
        return 0;

    case WM_TIMER:
        if (inMenu_ && (wParam == kSlideshowTimer || wParam == kVideoTickTimer)) return 0;
        if (wParam == VideoPlayer::kScrubTimer) {
            if (video_) video_->scrubRested();
            else KillTimer(hwnd_, wParam);
            return 0;
        }
        if (wParam == kVideoPlayTimer) {
            KillTimer(hwnd_, kVideoPlayTimer);
            if (showingVideo_ && video_ && settings_.videoAutoplay) video_->play();
            syncVideoControls();
            return 0;
        }
        if (wParam == kNoticeTimer) {
            KillTimer(hwnd_, kNoticeTimer);
            notice_.clear();
            render();
            return 0;
        }
        if (wParam == kVideoTickTimer) {
            if (showingVideo_ && video_) {
                video_->tick();
                if (video_->finished() && (slideshow_ || settings_.videoAdvance) && navigator_.at(1)) {
                    direction_ = 1;
                    goToFile(1);
                    if (slideshow_) setSlideshow(true);
                } else if (video_->finished() && slideshow_ && !findingAlbum_) {
                    continueSlideshow();
                }
            }
            return 0;
        }
        if (wParam == kSlideshowTimer) {
            if (!slideshow_ || findingAlbum_) return 0;
            if (showingVideo_ && video_ && !video_->finished()) return 0;  // a video plays to its end first
            direction_ = 1;
            if (navigator_.move(1)) {
                frame_ = 0;
                showCurrent();
            } else {
                continueSlideshow();
            }
        } else if (wParam == kHoldTimer) {
            KillTimer(hwnd_, kHoldTimer);
            holdPending_ = false;
            if (dragging_ && !didDrag_) beginMagnify();
        } else if (wParam == kBusyTimer) {
            KillTimer(hwnd_, kBusyTimer);
            if (waiting_) {
                busy_ = true;
                render();
            }
        } else if (wParam == kAnimationTimer) {
            if (animation_) {
                animationFrame_ = (animationFrame_ + 1) % animation_->frames.size();
                showAnimationFrame();
            }
        } else if (wParam == kIdleTimer) {
            // The mouse has rested: hide the buttons (unless it's on them) and, in full
            // screen, the pointer.
            KillTimer(hwnd_, kIdleTimer);
            if (showingVideo_) {
                if (barVisible_ && !(video_ && video_->overControls(lastMouse_))) barVisible_ = false;
                syncVideoControls();
            } else if (barVisible_ && !overPhotoBar(lastMouse_)) {
                barVisible_ = false;
                barHover_ = -1;
                render();
            }
            // Only while the pointer is over the picture (full screen or in a window, not the title
            // bar): hiding it over another app (after a quick move to another monitor, say) could
            // leave it invisible there.
            POINT pointer{};
            GetCursorPos(&pointer);
            POINT inside = pointer;
            ScreenToClient(hwnd_, &inside);
            RECT client{};
            GetClientRect(hwnd_, &client);
            if (settings_.hideCursor && !dragging_ && WindowFromPoint(pointer) == hwnd_ && PtInRect(&client, inside) &&
                !barVisible_ && !(showingVideo_ && video_ && video_->overControls(lastMouse_))) {
                cursorHidden_ = true;
                hiddenAt_ = pointer;
                SetCursor(nullptr);
            }
        }
        return 0;

    case WM_SETCURSOR:
        if (cursorHidden_) {
            // Any movement at all brings it back, even one whose WM_MOUSEMOVE went elsewhere.
            POINT pointer{};
            GetCursorPos(&pointer);
            if (LOWORD(lParam) == HTCLIENT && pointer.x == hiddenAt_.x && pointer.y == hiddenAt_.y) {
                SetCursor(nullptr);
                return TRUE;
            }
            cursorHidden_ = false;
        }
        break;

    case WM_MOUSELEAVE:
        trackingMouse_ = false;
        KillTimer(hwnd_, kIdleTimer);
        cursorHidden_ = false;
        if (barVisible_ || cornerInfo_) {
            barVisible_ = false;
            barHover_ = -1;
            cornerInfo_ = false;
            render();
        }
        if (video_) video_->mouseLeave();
        syncVideoControls();
        return 0;

    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED) {
            if (video_) {
                video_->layout();
            }
            resize();
            if (zoomMode_ != ZoomMode::Custom) applyZoomMode(); else clampCenter();
            render();
            requestResolutionIfNeeded();
        }
        return 0;

    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(hwnd_, &paint);
        if (!context_) paintWithGdi(dc);
        EndPaint(hwnd_, &paint);
        render();
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;  // everything is painted in WM_PAINT; avoid a flash of the class brush

    case WM_GETMINMAXINFO: {
        auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
        info->ptMinTrackSize = {320, 240};
        return 0;
    }

    case WM_DISPLAYCHANGE:
        if (IsWindowVisible(hwnd_)) PostMessageW(hwnd_, WM_APP_DISPLAYS, 0, 0);
        return 0;
    case WM_APP_DISPLAYS: {
        if (!IsWindowVisible(hwnd_)) return 0;
        MONITORINFO info{sizeof(info)};
        if (temporaryDisplay_ && !GetMonitorInfoW(temporaryDisplay_, &info)) temporaryDisplay_ = nullptr;
        placeOnDisplay(temporaryDisplay_ ? temporaryDisplay_ : Displays::preferred(automaticDisplay_));
        return 0;
    }
    case WM_DPICHANGED:
        // Full screen always uses the monitor bounds instead of the suggested window size.
        return 0;

    case WM_KILLFOCUS:
    case WM_KEYUP:
        if (comparing_ && (message == WM_KILLFOCUS || wParam == 'B')) {
            comparing_ = false;
            render();
        }
        break;

    case WM_KEYDOWN: {
        // Bit 30: the key was already down, so this is Windows repeating a held key.
        keyRepeating_ = (lParam & (1 << 30)) != 0;
        const bool handled = onKey(wParam, GetKeyState(VK_CONTROL) < 0, GetKeyState(VK_SHIFT) < 0);
        keyRepeating_ = false;
        if (handled) return 0;
        break;
    }

    case WM_SYSKEYDOWN:
        if (wParam == VK_RETURN) {  // Alt+Enter
            back();
            return 0;
        }
        break;

    case WM_MOUSEWHEEL: {
        POINT p{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ScreenToClient(hwnd_, &p);
        int delta = GET_WHEEL_DELTA_WPARAM(wParam);
        bool control = GET_KEYSTATE_WPARAM(wParam) & MK_CONTROL;
        if (showingVideo_ && video_ && (control || !settings_.wheelNavigates)) {
            video_->changeVolume(delta > 0 ? 5 : -5);  // where pictures would zoom, videos get louder
            return 0;
        }
        if (settings_.wheelNavigates && !control) {
            // High-resolution wheels send small steps; act on whole notches.
            wheelRemainder_ += delta;
            while (std::abs(wheelRemainder_) >= WHEEL_DELTA) {
                go(wheelRemainder_ > 0 ? -1 : 1);
                wheelRemainder_ -= wheelRemainder_ > 0 ? WHEEL_DELTA : -WHEEL_DELTA;
            }
        } else if (current_) {
            setZoom(zoom_ * std::pow(1.2, double(delta) / WHEEL_DELTA), p.x, p.y);
        }
        return 0;
    }

    case WM_LBUTTONDOWN: {
        const POINT p{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        if (showingVideo_) {
            // The controls take their clicks (and a drag along the timeline); a click anywhere
            // else plays or pauses, on release, so a double-click can mean full screen instead.
            SetCapture(hwnd_);
            if (!(video_ && video_->mouseDown(p))) videoPressed_ = true;
            // The bar's file and full screen buttons.
            switch (video_ ? video_->takeAction() : VideoPlayer::Action::None) {
            case VideoPlayer::Action::PreviousFile:
                ReleaseCapture();
                goToFile(-1);
                return 0;
            case VideoPlayer::Action::NextFile:
                ReleaseCapture();
                goToFile(1);
                return 0;
            case VideoPlayer::Action::Slideshow:
                ReleaseCapture();
                command(CmdSlideshow);
                return 0;
            case VideoPlayer::Action::Info:
                ReleaseCapture();
                command(CmdInfo);
                return 0;
            case VideoPlayer::Action::NextDisplay:
                ReleaseCapture();
                command(CmdNextDisplay);
                return 0;
            case VideoPlayer::Action::BackToBrowser:
                ReleaseCapture();
                back();
                return 0;
            default: break;
            }
            syncVideoControls();
            return 0;
        }
        if (const int button = barVisible_ ? controlBarHit(p) : -1; button >= 0) {
            command(barButtons_[button].command);
            render();
            return 0;
        }
        if (overPhotoBar(p)) return 0;
        if (!current_) return 0;
        SetCapture(hwnd_);
        dragging_ = true;
        didDrag_ = false;
        dragStart_ = dragLast_ = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        selecting_ = (wParam & MK_CONTROL) != 0;  // Ctrl+drag selects an area to crop
        // Drag pans a zoomed-in image; when it all fits, drag draws a rectangle to zoom into.
        zoomBox_ = !selecting_ && !(canPanX() || canPanY());
        if (!selecting_ && holdToZoomEnabled()) {
            holdPending_ = true;
            SetTimer(hwnd_, kHoldTimer, kHoldDelayMs, nullptr);
        }
        return 0;
    }

    case WM_MOUSEMOVE:
        mouseActivity(POINT{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
        if (showingVideo_) {
            if (video_) video_->mouseMove(POINT{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
            return 0;
        }
        if (dragging_) {
            POINT p{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            if (magnifying_) {
                followMagnifier(p);
                render();
                return 0;
            }
            const bool moved = std::abs(p.x - dragStart_.x) + std::abs(p.y - dragStart_.y) > 4;
            if (holdPending_) {
                if (!moved) return 0;  // still might be a hold
                KillTimer(hwnd_, kHoldTimer);
                holdPending_ = false;
            }
            if (moved) didDrag_ = true;
            if (selecting_) {
                const D2D1_POINT_2F a = toImage(dragStart_.x, dragStart_.y), b = toImage(p.x, p.y);
                const float w = static_cast<float>(orientedWidth()), h = static_cast<float>(orientedHeight());
                selection_ = D2D1_RECT_F{std::clamp(std::min(a.x, b.x), 0.0f, w), std::clamp(std::min(a.y, b.y), 0.0f, h),
                                         std::clamp(std::max(a.x, b.x), 0.0f, w), std::clamp(std::max(a.y, b.y), 0.0f, h)};
                hasSelection_ = didDrag_;
            } else if (!zoomBox_) {
                scrollBy(dragLast_.x - p.x, dragLast_.y - p.y);
            }
            dragLast_ = p;
            render();
        }
        return 0;

    case WM_LBUTTONUP:
        if (showingVideo_) {
            ReleaseCapture();
            const POINT p{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            if (video_ && video_->scrubbing()) {
                video_->mouseUp(p);
            } else if (videoPressed_ && video_) {
                video_->togglePause();
            }
            videoPressed_ = false;
            syncVideoControls();
            return 0;
        }
        if (dragging_) {
            ReleaseCapture();
            KillTimer(hwnd_, kHoldTimer);
            holdPending_ = false;
            dragging_ = false;
            if (magnifying_) {
                endMagnify();
            } else if (zoomBox_ && didDrag_ && std::abs(dragLast_.x - dragStart_.x) >= 8 && std::abs(dragLast_.y - dragStart_.y) >= 8) {
                zoomToRect(dragStart_.x, dragStart_.y, dragLast_.x, dragLast_.y);
            } else if (selecting_ && (selection_.right - selection_.left < 4 || selection_.bottom - selection_.top < 4)) {
                hasSelection_ = false;
            } else if (!selecting_ && !didDrag_) {
                hasSelection_ = false;  // a plain click clears the selection
            }
            zoomBox_ = false;
            selecting_ = false;
            render();
        }
        return 0;

    case WM_LBUTTONDBLCLK: {
        // Two quick clicks on a button (Next twice, say) are two presses, not a double-click.
        const POINT p{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        if (showingVideo_ ? video_ && video_->overControls(p) : overPhotoBar(p)) {
            return handle(WM_LBUTTONDOWN, wParam, lParam);
        }
        back();
        return 0;
    }

    case WM_XBUTTONUP:
        go(GET_XBUTTON_WPARAM(wParam) == XBUTTON1 ? -1 : 1);
        return TRUE;

    case WM_CONTEXTMENU: {
        int x = GET_X_LPARAM(lParam), y = GET_Y_LPARAM(lParam);
        if (x == -1 && y == -1) {  // keyboard menu key
            POINT p{0, 0};
            ClientToScreen(hwnd_, &p);
            x = p.x;
            y = p.y;
        }
        POINT at{x, y};
        ScreenToClient(hwnd_, &at);
        RECT client{};
        GetClientRect(hwnd_, &client);
        auto slides = MediaBar(client.right, client.bottom, GetDpiForWindow(hwnd_), GetSystemMetrics(SM_CMONITORS)>1).slot(2);
        if (barVisible_ && PtInRect(&slides, at)) {
            HMENU intervals = CreatePopupMenu();
            for (int i = 0; i < int(std::size(kSlideshowChoices)); ++i) {
                int seconds = kSlideshowChoices[i];
                auto label = std::to_wstring(seconds) + L" s";
                AppendMenuW(intervals, MF_STRING | (seconds == settings_.slideshowSeconds ? MF_CHECKED : 0),
                            CmdIntervalBase + i, label.c_str());
            }
            AppendMenuW(intervals, MF_STRING, CmdCustomInterval, tr(L"Durée personnalisée…", L"Custom interval…"));
            int id = Ui::popup(hwnd_, intervals, x, y);
            DestroyMenu(intervals);
            if (id) command(id);
            return 0;
        }
        showContextMenu(x, y);
        return 0;
    }

    case WM_DROPFILES: {
        HDROP drop = reinterpret_cast<HDROP>(wParam);
        std::vector<std::wstring> paths;
        UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
        for (UINT i = 0; i < count; ++i) {
            UINT length = DragQueryFileW(drop, i, nullptr, 0);
            std::wstring path(length, L'\0');
            DragQueryFileW(drop, i, path.data(), length + 1);
            paths.push_back(path);
        }
        DragFinish(drop);
        open(paths);
        return 0;
    }

    case WM_DESTROY: {
        if (video_) {
            // The level you left it at, and whether it was muted, for next time.
            settings_.videoVolume = video_->volume();
            settings_.videoMuted = video_->muted();
        }
        settings_.save();
        video_.reset();     // mpv and its windows first, while the parent still exists
        pipeline_.reset();  // stop the workers before the window goes away
        PostQuitMessage(0);
        return 0;
    }
    }
    return DefWindowProcW(hwnd_, message, wParam, lParam);
}

bool Viewer::onKey(WPARAM key, bool control, bool shift) {
    if (control && key == 'M') {
        if (!keyRepeating_) command(CmdNextDisplay);
        return true;
    }
    if (showingVideo_ && videoKey(key, control, shift)) return true;
    if (control && (key == VK_NEXT || key == VK_PRIOR)) {
        goToFile(key == VK_NEXT ? 1 : -1);
        render();
        return true;
    }
    double width, height;
    viewSize(width, height);
    const double step = std::max(width, height) * 0.15;
    switch (key) {
    // Arrows pan a zoomed-in image and change image otherwise.
    case VK_RIGHT: if (canPanX()) scrollBy(step, 0); else go(1); break;
    case VK_LEFT: if (canPanX()) scrollBy(-step, 0); else go(-1); break;
    case VK_DOWN: if (canPanY()) scrollBy(0, step); else go(1); break;
    case VK_UP: if (canPanY()) scrollBy(0, -step); else go(-1); break;
    case VK_SPACE: case VK_NEXT: go(1); break;
    case VK_BACK: case VK_PRIOR: go(-1); break;
    case VK_HOME: command(CmdFirst); break;
    case VK_END: command(CmdLast); break;
    case VK_ADD: case VK_OEM_PLUS: command(CmdZoomIn); break;
    case VK_SUBTRACT: case VK_OEM_MINUS: command(CmdZoomOut); break;
    case '0': case VK_NUMPAD0: command(CmdFit); break;
    case '1': case VK_NUMPAD1: command(CmdActual); break;
    case 'F': case VK_F11: command(CmdBackToBrowser); break;
    case 'R': command(control ? CmdReload : CmdRotateRight); break;
    case 'L': command(CmdRotateLeft); break;
    case 'B':
        if (control || !current_ || showingVideo_) return false;
        comparing_ = true;
        break;
    case 'E': command(CmdAdjustments); break;
    case 'W': command(CmdReveal); break;
    case VK_F2: command(control ? CmdFilename : CmdInfo); break;
    case VK_F4: command(CmdKeepAdjustments); break;
    case VK_F5: command(CmdAutoCorrect); break;
    case VK_DELETE: if (!keyRepeating_) command(CmdRecycle); break;
    case VK_RETURN:
        if (!hasSelection_) return false;
        command(CmdCrop);
        break;
    case 'S':
        command(control ? CmdSaveAs : CmdSlideshow);
        break;
    case 'C':
        if (!control) return false;
        command(shift ? CmdCopyPath : CmdCopy);
        break;
    case 'O':
        if (!control) return false;
        command(CmdOpen);
        break;
    case 'P':
        if (!control) return false;
        command(CmdPrint);
        break;
    case 'V':
        if (!control) return false;
        command(CmdPaste);
        break;
    case 'N':
        if (!control) return false;
        command(CmdControls);
        break;
    case VK_OEM_4: command(CmdPreviousPage); break;  // [
    case VK_OEM_6: command(CmdNextPage); break;      // ]
    case VK_ESCAPE:
        if (dragging_) {
            ReleaseCapture();
            dragging_ = zoomBox_ = selecting_ = false;
            if (magnifying_) endMagnify();
        } else if (hasSelection_) {
            hasSelection_ = false;
        } else if (!keyRepeating_) {
            back();
        }
        break;
    default:
        return false;
    }
    render();
    return true;
}

void Viewer::beginViewing(HMONITOR automatic) {
    automaticDisplay_ = automatic;
    temporaryDisplay_ = nullptr;
    placeOnDisplay(Displays::preferred(automatic));
}

void Viewer::placeOnDisplay(HMONITOR target) {
    MONITORINFO monitor{sizeof(monitor)};
    if (!GetMonitorInfoW(target, &monitor) &&
        !GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &monitor)) return;
    constexpr UINT flags = SWP_NOACTIVATE | SWP_NOOWNERZORDER;
    const RECT& r = monitor.rcMonitor;
    barHover_ = -1;
    SetWindowPos(hwnd_, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, flags);
    // Same-size monitors may trigger no WM_SIZE, even when the scaling changes.
    if (showingVideo_ && video_) video_->layout();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void Viewer::updateTitle() {
    const std::wstring* path = navigator_.current();
    if (!path) {
        SetWindowTextW(hwnd_, L"Photovisio");
        return;
    }
    std::wstring title = fileName(*path) + L"  -  " + std::to_wstring(navigator_.index() + 1) + L" / " +
                         std::to_wstring(navigator_.count());
    if (showingVideo_) {
        if (video_) {
            if (const std::wstring details = video_->describe(); !details.empty()) title += L"  -  " + details;
        }
    } else if (current_ && samePath(current_->info.path, *path)) {
        title += L"  -  " + std::to_wstring(current_->info.orientedWidth()) + L" x " +
                 std::to_wstring(current_->info.orientedHeight());
        if (hasPages()) {
            title += L"  -  page " + std::to_wstring(frame_ + 1) + L"/" + std::to_wstring(current_->info.frameCount);
        }
        title += L"  -  " + std::to_wstring(static_cast<int>(std::lround(zoom_ * 100))) + L"%";
        if (edited_ || !adjustments_.isIdentity()) title += tr(L"  -  modifiée", L"  -  edited");
    } else if (!waiting_) {
        title += tr(L"  -  impossible d’ouvrir ce fichier", L"  -  can't open this file");
    }
    title += L"  -  Photovisio";
    SetWindowTextW(hwnd_, title.c_str());
}

void Viewer::showContextMenu(int x, int y) {
    const bool hasImage = current_ != nullptr && !waiting_;
    const bool hasFile = navigator_.current() != nullptr;
    const bool severalFiles = navigator_.count() > 1;
    auto add = [](HMENU menu, int id, const wchar_t* text, bool enabled = true, bool checked = false) {
        AppendMenuW(menu, MF_STRING | (enabled ? 0 : MF_GRAYED) | (checked ? MF_CHECKED : 0), id, text);
    };
    auto separator = [](HMENU menu) { AppendMenuW(menu, MF_SEPARATOR, 0, nullptr); };
    auto submenu = [](HMENU menu, HMENU child, const wchar_t* text) {
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(child), text);
    };
    HMENU menu = CreatePopupMenu();

    if (!showingVideo_) {
        HMENU zoom = CreatePopupMenu();
        add(zoom, CmdZoomIn, tr(L"Zoom avant\t+", L"Zoom in\t+"), hasImage);
        add(zoom, CmdZoomOut, tr(L"Zoom arrière\t-", L"Zoom out\t-"), hasImage);
        add(zoom, CmdFit, tr(L"Adapter à l’écran\t0", L"Fit to window\t0"), hasImage);
        add(zoom, CmdActual, tr(L"Taille réelle (100 %)\t1", L"Actual size (100%)\t1"), hasImage);
        submenu(menu, zoom, L"Zoom");
    } else {
        const bool open = video_ && video_->isOpen();
        add(menu, CmdPlayPause, open && !video_->paused() ? L"Pause" : tr(L"Lecture", L"Play"), open);
        add(menu, CmdMute, tr(L"Muet\tM", L"Mute\tM"), open);
        if (open) video_->appendTrackMenus(menu);
    }
    HMENU slideshow = CreatePopupMenu();
    add(slideshow, CmdSlideshow, slideshow_ ? tr(L"Arrêter le diaporama\tS", L"Stop slideshow\tS") : tr(L"Démarrer le diaporama\tS", L"Start slideshow\tS"),
        severalFiles || nextFolder());
    separator(slideshow);
    for (int i = 0; i < static_cast<int>(std::size(kSlideshowChoices)); ++i) {
        std::wstring text = std::to_wstring(kSlideshowChoices[i]) + (kSlideshowChoices[i] == 1 ? tr(L" seconde", L" second") : tr(L" secondes", L" seconds"));
        add(slideshow, CmdIntervalBase + i, text.c_str(), true, settings_.slideshowSeconds == kSlideshowChoices[i]);
    }
    std::wstring duration = tr(L"Durée personnalisée…", L"Custom interval…");
    duration += L"\t" + std::to_wstring(interval()) + L" s";
    add(slideshow, CmdCustomInterval, duration.c_str());
    submenu(menu, slideshow, tr(L"Diaporama", L"Slideshow"));
    separator(menu);

    auto date = CreatePopupMenu();
    add(date, CmdDateNow, tr(L"Maintenant", L"Now"), hasFile);
    if (!showingVideo_) {
        add(date, CmdDateTaken, tr(L"Date de prise de vue (EXIF)", L"Date taken (EXIF)"), hasImage && current_->info.takenTime != 0);
        auto edit = CreatePopupMenu();
        auto transform = CreatePopupMenu();
        add(transform, CmdRotateRight, tr(L"Rotation à droite\tR", L"Rotate right\tR"), hasImage);
        add(transform, CmdRotateLeft, tr(L"Rotation à gauche\tL", L"Rotate left\tL"), hasImage);
        add(transform, CmdCrop, tr(L"Recadrer la sélection\tEntrée", L"Crop to selection\tEnter"), hasSelection_);
        submenu(edit, transform, tr(L"Transformer l’image", L"Transform image"));
        add(edit, CmdAutoCorrect, tr(L"Correction automatique\tF5", L"Auto correction\tF5"), hasImage, adjustments_.autoCorrect);
        add(edit, CmdAdjustments, tr(L"Ajuster l’image…\tE", L"Adjust image…\tE"), hasImage);
        add(edit, CmdKeepAdjustments, tr(L"Appliquer aux photos suivantes\tF4", L"Apply to following photos\tF4"), true, settings_.keepAdjustments);
        add(edit, CmdRevert, tr(L"Rétablir l’image originale", L"Restore original image"), edited_ || !adjustments_.isIdentity() || quarterTurns_);
        separator(edit);
        add(edit, CmdSaveAs, tr(L"Enregistrer sous…\tCtrl+S", L"Save as…\tCtrl+S"), hasImage);
        submenu(edit, date, tr(L"Modifier la date du fichier", L"Change file modification date"));
        submenu(menu, edit, tr(L"Édition", L"Edit"));
    }
    MediaTools::Menu tools;
    if (hasFile) tools.addOpenWith(menu, *navigator_.current(), showingVideo_, false);
    if (showingVideo_) submenu(menu, date, tr(L"Modifier la date du fichier", L"Change file modification date"));
    else add(menu, CmdPrint, tr(L"Imprimer…\tCtrl+P", L"Print…\tCtrl+P"), hasImage);
    separator(menu);
    if (!showingVideo_) add(menu, CmdCopy, tr(L"Copier\tCtrl+C", L"Copy\tCtrl+C"), hasImage);
    add(menu, CmdCopyPath, tr(L"Copier le chemin\tCtrl+Maj+C", L"Copy file path\tCtrl+Shift+C"), hasFile);
    std::vector<std::wstring> destinations;
    if (hasFile && appendSendMenu && sendMedia) appendSendMenu(menu,destinations);
    add(menu, CmdRecycle, tr(L"Supprimer\tSuppr", L"Delete\tDel"), hasFile);
    separator(menu);
    add(menu, CmdInfo, showingVideo_ ? tr(L"Informations vidéo\tF2", L"Video information\tF2") :
        tr(L"Informations EXIF\tF2", L"EXIF information\tF2"), true, settings_.showInfo);
    add(menu, CmdReveal, tr(L"Voir dans l’Explorateur Windows\tW", L"Show in File Explorer\tW"), hasFile);
    separator(menu);
    auto display = CreatePopupMenu();
    add(display, CmdFilename, tr(L"Afficher le nom du fichier\tCtrl+F2", L"Show filename\tCtrl+F2"), true, settings_.showFilename);
    add(display, CmdControls, tr(L"Afficher les commandes\tCtrl+N", L"Show controls\tCtrl+N"), true, settings_.showControls);
    if (!showingVideo_) {
        add(display, CmdEnlarge, tr(L"Agrandir les petites images", L"Enlarge small images"), true, settings_.enlargeSmall);
        add(display, CmdWallpaper, tr(L"Définir comme fond d’écran", L"Set as desktop wallpaper"), hasFile);
    }
    submenu(menu,display,tr(L"Affichage",L"Display"));
    Displays::Menu displays;
    if (GetSystemMetrics(SM_CMONITORS) > 1) {
        displays.append(display);
        add(menu, CmdNextDisplay, tr(L"Écran suivant\tCtrl+M", L"Next display\tCtrl+M"));
    }
    separator(menu);
    add(menu, CmdBackToBrowser, tr(L"Retour à l’explorateur\tF11", L"Back to browser\tF11"));
    add(menu, CmdExit, tr(L"Quitter", L"Exit"));

    const std::wstring file = hasFile ? *navigator_.current() : L"";
    inMenu_ = true;
    int chosen = Ui::popup(hwnd_, menu, x, y);
    DestroyMenu(menu);
    if (chosen && file == (navigator_.current() ? *navigator_.current() : L"")) {
        if (chosen >= 12000 && chosen < 16000 && sendMedia && hasFile) {
            const bool moving = chosen >= 14000;
            const size_t n = (chosen-12000)%2000;
            if (n <= destinations.size()) {
                auto dir = n ? destinations[n-1] : Files::choose(hwnd_);
                if (!dir.empty()) {
                    if (moving && showingVideo_ && video_) video_->close();
                    const bool ok = sendMedia(hwnd_,{file},dir,moving);
                    if (ok) changed_ = true;
                    if (moving) {
                        auto attr = GetFileAttributesW(file.c_str());
                        if (ok && attr == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_FILE_NOT_FOUND)
                            removeTransferred(file);
                        else if (showingVideo_) showCurrent();
                    }
                }
            }
        } else if (displays.select(hwnd_, chosen))
            beginViewing(automaticDisplay_);
        else if (!tools.handle(hwnd_, chosen))
            command(chosen);
        render();
    }
    inMenu_ = false;
}

void Viewer::command(int id) {
    if (video_ && video_->trackCommand(id)) return;
    if (id >= CmdIntervalBase && id < CmdIntervalBase + static_cast<int>(std::size(kSlideshowChoices))) {
        setInterval(kSlideshowChoices[id - CmdIntervalBase]);
        return;
    }
    switch (id) {
    case CmdOpen: openDialog(); break;
    case CmdSaveAs: saveAs(); break;
    case CmdReload: reload(); break;
    case CmdReveal: revealInExplorer(); break;
    case CmdWallpaper: setAsWallpaper(); break;
    case CmdCopy: copyImage(); break;
    case CmdPrint: printImage(); break;
    case CmdPaste: pasteFromClipboard(); break;
    case CmdDateNow: setModificationDate(false); break;
    case CmdDateTaken: setModificationDate(true); break;
    case CmdNextPage: changePage(1); break;
    case CmdPreviousPage: changePage(-1); break;
    case CmdSaveParameters: saveParameters(); break;
    case CmdClearParameters: clearParameters(); break;
    case CmdControls:
        settings_.showControls = !settings_.showControls;
        settings_.save();
        if (!settings_.showControls) barVisible_ = false;
        break;
    case CmdCustomInterval: setInterval(Ui::interval(hwnd_, interval())); break;
    case CmdCopyPath: copyPath(); break;
    case CmdInfo:
        settings_.showInfo = !settings_.showInfo;
        settings_.save();
        syncVideoControls();
        break;
    case CmdFilename:
        settings_.showFilename = !settings_.showFilename;
        settings_.save();
        syncVideoControls();
        break;
    case CmdNextFile: goToFile(1); break;
    case CmdPreviousFile: goToFile(-1); break;
    case CmdPlayPause: if (video_) video_->togglePause(); break;
    case CmdMute: if (video_) video_->toggleMute(); break;
    case CmdFirst:
        direction_ = 1;
        navigator_.first();
        frame_ = 0;
        showCurrent();
        break;
    case CmdLast:
        direction_ = -1;
        navigator_.last();
        frame_ = 0;
        showCurrent();
        break;
    case CmdSlideshow: setSlideshow(!slideshow_); break;
    case CmdZoomIn: zoomBy(1.25); break;
    case CmdZoomOut: zoomBy(0.8); break;
    case CmdFit:
        zoomMode_ = ZoomMode::Fit;
        applyZoomMode();
        break;
    case CmdActual: {
        double width, height;
        viewSize(width, height);
        setZoom(1, width / 2, height / 2);
        break;
    }
    case CmdEnlarge:
        settings_.enlargeSmall = !settings_.enlargeSmall;
        settings_.save();
        applySettings();
        break;
    case CmdRotateRight:
    case CmdRotateLeft:
        if (!current_) break;
        quarterTurns_ = (quarterTurns_ + (id == CmdRotateRight ? 1 : 3)) % 4;
        hasSelection_ = false;
        centerX_ = orientedWidth() / 2;
        centerY_ = orientedHeight() / 2;
        if (zoomMode_ != ZoomMode::Custom) applyZoomMode(); else clampCenter();
        updateTitle();
        break;
    case CmdCrop: cropToSelection(); break;
    case CmdRevert: revertEdits(); break;
    case CmdAutoCorrect: {
        Adjustments changed = adjustments_;
        changed.autoCorrect = !changed.autoCorrect;
        setAdjustments(changed);
        updateAdjustmentsDialog();
        break;
    }
    case CmdAdjustments:
        if (current_ && !waiting_) {
            setSlideshow(false);
            AdjustmentsDialog::show(hwnd_, adjustments_, [this](const Adjustments& a) { setAdjustments(a); },
                [this](AdjustmentsDialog::Action action) {
                    using A = AdjustmentsDialog::Action;
                    command(action == A::Keep ? CmdKeepAdjustments : action == A::Save ? CmdSaveParameters : CmdClearParameters);
                });
            updateAdjustmentsDialog();
        }
        break;
    case CmdKeepAdjustments:
        settings_.keepAdjustments = !settings_.keepAdjustments;
        updateAdjustmentsDialog();
        settings_.save();
        break;
    case CmdBackToBrowser: back(); break;
    case CmdNextDisplay:
        if (GetSystemMetrics(SM_CMONITORS) > 1) {
            temporaryDisplay_ = Displays::next(hwnd_);
            placeOnDisplay(temporaryDisplay_);
        }
        break;
    case CmdRecycle:
        moveToRecycleBin();
        break;
    case CmdExit: DestroyWindow(hwnd_); break;
    }
}

/// Apply a change made from the viewer menu.
void Viewer::applySettings() {
    if (settings_.sortOrder != appliedSort_ || settings_.descending != appliedDescending_) {
        appliedSort_ = settings_.sortOrder;
        appliedDescending_ = settings_.descending;
        navigator_.sort(settings_.sortOrder, settings_.descending);
    }
    if (slideshow_) SetTimer(hwnd_, kSlideshowTimer, UINT(settings_.slideshowSeconds) * 1000, nullptr);
    if (!settings_.infoInCorner) cornerInfo_ = false;
    if (!settings_.showControls) {
        barVisible_ = false;
        barHover_ = -1;
    }
    if (video_) video_->setOptions(videoOptions());
    syncVideoControls();
    if (pipeline_) pipeline_->setCostLimit(cacheLimit());
    if (zoomMode_ == ZoomMode::Fit) applyZoomMode();
    updateTitle();
    if (current_) prefetchNeighbors();
    render();
}

void Viewer::continueSlideshow() {
    if (!nextFolder() || !navigator_.current()) {
        setSlideshow(false);
        return;
    }
    if (findingAlbum_) return;
    findingAlbum_ = true;
    KillTimer(hwnd_, kSlideshowTimer);
    auto dir = Navigator::folderOf(*navigator_.current());
    std::thread([hwnd = hwnd_, dir, token = ++albumGeneration_, pictures = slidePictures_,
                 videos = slideVideos_, sort = settings_.sortOrder, desc = settings_.descending] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        auto files = Navigator::nextAlbum(dir, MediaTools::extensions(pictures, videos));
        Navigator::sortEntries(files, sort, desc);
        CoUninitialize();
        auto result = new FolderResult{L"", std::move(files), token};
        if (!PostMessageW(hwnd, WM_APP_FOLDER, 0, reinterpret_cast<LPARAM>(result))) delete result;
    }).detach();
}

void Viewer::setSlideshow(bool on) {
    if (on && navigator_.count() < 2 && !nextFolder()) return;
    if (!on) { findingAlbum_ = false; ++albumGeneration_; }
    slideshow_ = on;
    if (video_) video_->setSlideshow(on);
    if (!showingVideo_ && barVisible_) render();
    if (on) SetTimer(hwnd_, kSlideshowTimer, UINT(settings_.slideshowSeconds) * 1000, nullptr);
    else KillTimer(hwnd_, kSlideshowTimer);
}

// MARK: - Button bar

bool Viewer::ensureIconFont() {
    if (!ensureText()) return false;
    const UINT dpi = GetDpiForWindow(hwnd_);
    if (iconFormat_ && iconFormatDpi_ == dpi) return true;
    iconFormat_.reset();
    // Windows 11's icon font, or Windows 10's.
    ComPtr<IDWriteFontCollection> fonts;
    dwrite_->GetSystemFontCollection(fonts.put(), FALSE);
    UINT32 index = 0;
    BOOL exists = FALSE;
    const wchar_t* family = L"Segoe Fluent Icons";
    if (fonts) fonts->FindFamilyName(family, &index, &exists);
    if (!exists) family = L"Segoe MDL2 Assets";
    dwrite_->CreateTextFormat(family, nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                              16.0f * dpi / 96.0f, L"", iconFormat_.put());
    if (!iconFormat_) return false;
    iconFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    iconFormat_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    tipFormat_.reset();
    dwrite_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                              12.0f * dpi / 96.0f, L"", tipFormat_.put());
    if (tipFormat_) tipFormat_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    iconFormatDpi_ = dpi;
    return true;
}

void Viewer::mouseActivity(POINT point) {
    // Windows sends "moves" that aren't (after redraws, for example); only real ones count.
    if (point.x == lastMouse_.x && point.y == lastMouse_.y) return;
    lastMouse_ = point;
    if (cursorHidden_) {
        cursorHidden_ = false;
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
    }
    if (!trackingMouse_) {
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, hwnd_, 0};
        trackingMouse_ = TrackMouseEvent(&track) != 0;
    }
    double width, height;
    viewSize(width, height);
    const double scale = GetDpiForWindow(hwnd_) / 96.0;
    if (showingVideo_) {
        if (settings_.infoInCorner && !dragging_) cornerInfo_ = point.x < 160 * scale && point.y < 120 * scale;
        barVisible_ = settings_.showControls && !dragging_ && point.y >= height - (barVisible_ ? MediaBar::height : MediaBar::reveal) * scale;
        syncVideoControls();
        SetTimer(hwnd_, kIdleTimer, kIdleDelayMs, nullptr);
        return;
    }
    // The info shows while the mouse is in the top-left corner (or over the info it brought up).
    bool changed = false;
    if (settings_.infoInCorner && !dragging_) {
        const bool overInfo = cornerInfo_ && point.x >= overlayRect_.left && point.x < overlayRect_.right &&
                              point.y >= overlayRect_.top && point.y < overlayRect_.bottom;
        const bool inCorner = (point.x < 160 * scale && point.y < 120 * scale) || overInfo;
        if (inCorner != cornerInfo_) {
            cornerInfo_ = inCorner;
            changed = true;
        }
    }
    const bool nearBottom = settings_.showControls && current_ && !dragging_ && point.y >= height - (barVisible_ ? MediaBar::height : MediaBar::reveal) * scale;
    const int hover = barVisible_ ? controlBarHit(point) : -1;
    if (nearBottom != barVisible_ || hover != barHover_) {
        barVisible_ = nearBottom || hover >= 0;
        barHover_ = barVisible_ ? hover : -1;
        changed = true;
    }
    if (changed) render();
    SetTimer(hwnd_, kIdleTimer, kIdleDelayMs, nullptr);
}

bool Viewer::overPhotoBar(POINT p) const {
    RECT client{};
    GetClientRect(hwnd_, &client);
    const MediaBar bar(client.right, client.bottom, GetDpiForWindow(hwnd_));
    return barVisible_ && PtInRect(&bar.bounds, p);
}

int Viewer::controlBarHit(POINT point) const {
    for (size_t i = 0; i < barButtons_.size(); ++i) {
        const D2D1_RECT_F& r = barButtons_[i].rect;
        if (point.x >= r.left && point.x < r.right && point.y >= r.top && point.y < r.bottom) return static_cast<int>(i);
    }
    return -1;
}

void Viewer::drawControlBar() {
    if (!ensureIconFont()) return;
    // The navigation buttons: the common commands, one click away.
    struct Button {
        int command;
        const wchar_t* glyph;
        bool text;
    };
    // What each button does, with its key, shown over the button under the mouse.
    auto tip = [&](int command) -> const wchar_t* {
        switch (command) {
        case CmdPreviousFile: return tr(L"Fichier précédent (Page Up)", L"Previous file (Page Up)");
        case CmdNextFile: return tr(L"Fichier suivant (Page Down)", L"Next file (Page Down)");
        case CmdRotateLeft: return tr(L"Rotation à gauche (L)", L"Rotate left (L)");
        case CmdRotateRight: return tr(L"Rotation à droite (R)", L"Rotate right (R)");
        case CmdZoomOut: return tr(L"Zoom arrière (-)", L"Zoom out (-)");
        case CmdZoomIn: return tr(L"Zoom avant (+)", L"Zoom in (+)");
        case CmdFit: return tr(L"Adapter à l’écran (0)", L"Fit to window (0)");
        case CmdActual: return tr(L"Taille réelle (1)", L"Actual size (1)");
        case CmdInfo: return tr(L"Informations (F2)", L"Picture info (F2)");
        case CmdNextDisplay: return tr(L"Écran suivant (Ctrl+M)", L"Next display (Ctrl+M)");
        case CmdAdjustments: return tr(L"Ajuster l’image (E)", L"Adjust image (E)");
        case CmdSlideshow: return slideshow_ ? tr(L"Arrêter le diaporama (S)", L"Stop slideshow (S)") : tr(L"Démarrer le diaporama (S)", L"Start slideshow (S)");
        case CmdBackToBrowser: return tr(L"Retour à l’explorateur (F11)", L"Back to browser (F11)");
        default: return nullptr;
        }
    };
    const Button buttons[] = {
        {CmdPreviousFile, L"\xE892"}, {CmdNextFile, L"\xE893"}, {CmdSlideshow, L""},
        {CmdRotateLeft, L"\xE7A7"}, {CmdRotateRight, L"\xE7A6"}, {CmdZoomOut, L"\xE71F"},
        {CmdZoomIn, L"\xE8A3"}, {CmdFit, L"\xE9A6"}, {CmdActual, L"1:1", true},
        {CmdAdjustments, L"\xE9E9"}, {CmdInfo, L"\xE946"}, {CmdBackToBrowser, L"\xE73F"},
        {CmdNextDisplay, L""},
    };
    double width, height;
    viewSize(width, height);
    const float scale = GetDpiForWindow(hwnd_) / 96.0f;
    MediaBar bar(int(width), int(height), GetDpiForWindow(hwnd_), GetSystemMetrics(SM_CMONITORS) > 1);
    const float top = float(bar.bounds.top);
    auto color = overlayBrush_->GetColor();
    overlayBrush_->SetColor(D2D1::ColorF(0.07f, 0.07f, 0.08f, 0.92f));
    context_->FillRectangle(D2D1::RectF(0, top, float(width), float(height)), overlayBrush_.get());
    overlayBrush_->SetColor(color);
    barButtons_.clear();
    for (size_t i = 0; i < std::size(buttons); ++i) {
        if (!bar.multiple && buttons[i].command == CmdNextDisplay) continue;
        RECT b = bar.photo(int(i));
        const D2D1_RECT_F rect{float(b.left), top, float(b.right), float(b.bottom)};
        barButtons_.push_back(BarButton{buttons[i].command, buttons[i].glyph, buttons[i].text, rect});
        if (static_cast<int>(i) == barHover_) {
            const D2D1_ROUNDED_RECT highlight{rect, 6 * scale, 6 * scale};
            context_->FillRoundedRectangle(&highlight, overlayBrush_.get());
        }
        if (buttons[i].command == CmdNextDisplay) {
            MediaBar::displays(context_.get(), rect, brush_.get());
            continue;
        }
        if (buttons[i].command == CmdSlideshow) {
            MediaBar::screen(context_.get(), rect, brush_.get(), slideshow_);
            continue;
        }
        const wchar_t* glyph = buttons[i].glyph;
        IDWriteTextFormat* format = buttons[i].text ? textFormat_.get() : iconFormat_.get();
        if (buttons[i].text) {
            textFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            textFormat_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
        context_->DrawText(glyph, static_cast<UINT32>(wcslen(glyph)), format, &rect, brush_.get(),
                           D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
        if (buttons[i].text) {
            textFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            textFormat_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        }
    }

    // The hovered button's name, in a small label just above the bar (kept inside the window).
    const wchar_t* name = barHover_ >= 0 && barHover_ < static_cast<int>(barButtons_.size())
                              ? tip(barButtons_[barHover_].command) : nullptr;
    ComPtr<IDWriteTextLayout> layout;
    if (name && tipFormat_ &&
        SUCCEEDED(dwrite_->CreateTextLayout(name, static_cast<UINT32>(wcslen(name)), tipFormat_.get(), 1000 * scale,
                                            100 * scale, layout.put()))) {
        DWRITE_TEXT_METRICS metrics{};
        layout->GetMetrics(&metrics);
        const float padX = 8 * scale, padY = 4 * scale;
        const float boxWidth = metrics.width + padX * 2, boxHeight = metrics.height + padY * 2;
        const D2D1_RECT_F& button = barButtons_[barHover_].rect;
        const float centre = (button.left + button.right) / 2;
        const float boxLeft = std::clamp(centre - boxWidth / 2, 4 * scale, std::max(4 * scale, static_cast<float>(width) - boxWidth - 4 * scale));
        const float boxTop = top - 6 * scale - boxHeight;
        const D2D1_ROUNDED_RECT box{{boxLeft, boxTop, boxLeft + boxWidth, boxTop + boxHeight}, 5 * scale, 5 * scale};
        context_->FillRoundedRectangle(&box, overlayBrush_.get());
        context_->FillRoundedRectangle(&box, overlayBrush_.get());  // twice: easier to read over a bright picture
        context_->DrawTextLayout({boxLeft + padX, boxTop + padY}, layout.get(), brush_.get());
    }
}
