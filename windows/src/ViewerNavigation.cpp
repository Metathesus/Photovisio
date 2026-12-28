#include "ViewerInternal.h"
#include "Editing.h"
#include "Language.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include "AdjustmentsDialog.h"
#include "MediaTools.h"
#include "ParameterStore.h"
#include <shlwapi.h>
#include <thread>

using namespace viewer_detail;

// MARK: - Animation and pages

void Viewer::startAnimation() {
    stopAnimation();
    if (!current_ || !current_->info.isGif || current_->info.frameCount < 2) return;
    // Decoding every frame takes a moment for a long GIF; the first frame shows meanwhile.
    const unsigned generation = animationGeneration_;
    const std::wstring path = current_->info.path;
    HWND hwnd = hwnd_;
    std::thread([hwnd, generation, path] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        std::shared_ptr<Animation> animation;
        {
            Decoder decoder;
            animation = decoder.decodeAnimation(path, kAnimationBudget);
        }
        CoUninitialize();
        PostMessageW(hwnd, WM_APP_ANIMATION, 0, reinterpret_cast<LPARAM>(new AnimationResult{generation, path, animation}));
    }).detach();
}

void Viewer::stopAnimation() {
    ++animationGeneration_;
    KillTimer(hwnd_, kAnimationTimer);
    animation_.reset();
    animationGpu_.reset();
}

void Viewer::showAnimationFrame() {
    if (!animation_ || !context_) return;
    const UINT stride = animation_->stride();
    if (!animationGpu_) {
        // One GPU bitmap, refilled with each frame.
        D2D1_BITMAP_PROPERTIES1 properties{};
        properties.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED};
        properties.dpiX = properties.dpiY = 96;
        GpuImage::Tile tile;
        if (FAILED(context_->CreateBitmap(D2D1_SIZE_U{animation_->width, animation_->height}, animation_->frames[0].get(),
                                          stride, &properties, tile.bitmap.put()))) {
            animation_.reset();
            return;
        }
        tile.rect = D2D1_RECT_F{0, 0, float(animation_->width), float(animation_->height)};
        animationGpu_ = std::make_shared<GpuImage>();
        animationGpu_->width = animation_->width;
        animationGpu_->height = animation_->height;
        animationGpu_->tiles.push_back(std::move(tile));
    } else {
        animationGpu_->tiles[0].bitmap->CopyFromMemory(nullptr, animation_->frames[animationFrame_].get(), stride);
    }
    shown_ = animationGpu_;
    render();
    SetTimer(hwnd_, kAnimationTimer, animation_->delaysMs[animationFrame_], nullptr);
}

bool Viewer::hasPages() const {
    return current_ && !current_->info.isGif && current_->info.frameCount > 1 &&
           navigator_.current() && samePath(current_->info.path, *navigator_.current());
}

void Viewer::changePage(int delta) {
    if (!hasPages()) return;
    const long long target = static_cast<long long>(frame_) + delta;
    if (target < 0 || target >= static_cast<long long>(current_->info.frameCount)) {
        MessageBeep(MB_OK);
        return;
    }
    frame_ = static_cast<UINT>(target);
    showCurrent();
}

// MARK: - Opening and navigation

void Viewer::open(const std::vector<std::wstring>& paths) {
    if (paths.empty()) return;
    slidePictures_ = settings_.includePictures;
    slideVideos_ = settings_.includeVideos;
    for (const auto& path : paths) if (Navigator::extensionOf(path) == L"pdf") return;
    frame_ = 0;
    DWORD attributes = GetFileAttributesW(paths[0].c_str());
    if (paths.size() == 1 && attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        scanFolder(paths[0], L"");
    } else if (paths.size() == 1) {
        // Show the file first; list its folder in the background.
        navigator_.setFiles({FileEntry{paths[0]}}, paths[0]);
        showCurrent();
        scanFolder(Navigator::folderOf(paths[0]), paths[0]);
    } else {
        std::vector<FileEntry> files;
        for (const auto& path : paths) files.push_back(Navigator::entryFor(path));
        Navigator::sortEntries(files, settings_.sortOrder, settings_.descending);
        navigator_.setFiles(std::move(files), paths[0]);
        showCurrent();
    }
}

void Viewer::scanFolder(const std::wstring& folder, const std::wstring& selected) {
    HWND hwnd = hwnd_;
    const SortOrder order = settings_.sortOrder;
    const bool descending = settings_.descending;
    // Next/previous visit the kinds ticked in Settings, in the sort order, the same either way.
    const bool withPictures = settings_.includePictures;
    const bool withVideo = settings_.includeVideos;
    std::thread([hwnd, folder, selected, order, descending, withPictures, withVideo] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        auto files = Navigator::scan(folder, MediaTools::extensions(withPictures, withVideo));
        // The file you opened is always listed (even a kind that isn't ticked), in its place in the order.
        if (!selected.empty() &&
            std::none_of(files.begin(), files.end(), [&](const FileEntry& f) { return samePath(f.path, selected); })) {
            files.push_back(Navigator::entryFor(selected));
        }
        Navigator::sortEntries(files, order, descending);
        CoUninitialize();
        PostMessageW(hwnd, WM_APP_FOLDER, 0, reinterpret_cast<LPARAM>(new FolderResult{selected, std::move(files)}));
    }).detach();
}

DecodeRequest Viewer::openingRequest() const {
    // Enough pixels to fit the window, rounded up so small resizes still hit decoded-ahead images.
    double width, height;
    viewSize(width, height);
    auto bucket = [](double pixels) { return std::max(1u, static_cast<UINT>(std::ceil(pixels / 256.0))) * 256u; };
    return DecodeRequest{bucket(width), bucket(height), 0};
}

void Viewer::go(int delta) {
    // Wait for each image before accepting another repeat of a held key.
    if (keyRepeating_ && waiting_) return;
    trace(delta > 0 ? "go: next" : "go: previous");
    direction_ = delta < 0 ? -1 : 1;
    goToFile(delta);
}

void Viewer::goToFile(int delta) {
    if (!navigator_.move(delta)) {
        return;
    }
    frame_ = 0;
    showCurrent();
}

void Viewer::showCurrent(bool restore) {
    comparing_ = false;
    if (findingAlbum_) {
        ++albumGeneration_;
        findingAlbum_ = false;
        if (slideshow_) setSlideshow(true);
    }
    const std::wstring* path = navigator_.current();
    if (waiting_) pipeline_->drop(wantedKey_);
    edited_.reset();
    hasSelection_ = false;
    if (!settings_.keepAdjustments || !restore) adjustments_ = {};
    remembered_ = false;
    if (path && !isVideoFile(*path)) {
        if (auto saved = ParameterStore::load(*path)) {
            remembered_ = true;
            if (restore) adjustments_ = *saved;
        }
        updateAdjustmentsDialog();
    } else AdjustmentsDialog::close();
    if (!path) {
        if (showingVideo_) leaveVideo();
        stopAnimation();
        waiting_ = false;
        current_.reset();
        shown_.reset();
        updateTitle();
        render();
        return;
    }
    if (isVideoFile(*path)) {
        showVideo(*path);
        return;
    }
    if (showingVideo_) leaveVideo();
    const DecodeKey key{*path, frame_, openingRequest()};
    wantedKey_ = key;
    levelKey_ = {};
    if (auto hit = pipeline_->cached(key)) {
        // Decoded ahead: on screen in the same message as the key press.
        waiting_ = false;
        busy_ = false;
        KillTimer(hwnd_, kBusyTimer);
        show(key, hit, true);
        prefetchNeighbors();
        return;
    }
    // Keep the previous picture up until the new one is ready.
    waiting_ = true;
    pipeline_->load(key);
    SetTimer(hwnd_, kBusyTimer, kBusyDelayMs, nullptr);
    updateTitle();
}

void Viewer::show(const DecodeKey& key, const std::shared_ptr<Decoded>& image, bool resetView) {
    current_ = image;
    currentKey_ = key;
    if (resetView) stopAnimation();
    shown_ = context_ ? gpuFor(key, image) : nullptr;
    if (resetView) {
        if (image->info.isGif && image->info.frameCount > 1) startAnimation();
        quarterTurns_ = 0;
        zoomMode_ = ZoomMode::Fit;
        requestedLevel_ = 0;
        magnifying_ = false;
        applyZoomMode();
    } else {
        clampCenter();
    }
    updateTitle();
    if (context_) {
        render();
    } else {
        // GPU not ready yet: paint with GDI right now rather than waiting for it.
        InvalidateRect(hwnd_, nullptr, FALSE);
        UpdateWindow(hwnd_);
    }
    requestResolutionIfNeeded();
}

void Viewer::onDecoded(std::unique_ptr<DecodeResult> result) {
    if (waiting_ && result->key == wantedKey_) {
        trace("decode delivered");
        waiting_ = false;
        busy_ = false;
        KillTimer(hwnd_, kBusyTimer);
        if (result->image) {
            show(result->key, result->image, true);
        } else {
            current_.reset();
            shown_.reset();
            updateTitle();
            render();
        }
        prefetchNeighbors();
        return;
    }
    if (!result->image) return;
    if (current_ && !edited_ && result->key == levelKey_ && result->image->longSide() > current_->longSide()) {
        show(result->key, result->image, false);  // sharper pixels for the zoomed view
        return;
    }
    // Decoded ahead: upload it now, while idle, so showing it later is only a draw.
    if (context_ && std::find(prefetchKeys_.begin(), prefetchKeys_.end(), result->key) != prefetchKeys_.end()) {
        gpuFor(result->key, result->image);
    }
}

void Viewer::prefetchNeighbors() {
    std::vector<DecodeKey> keys;
    const DecodeRequest request = openingRequest();
    // Mostly in the direction of travel, plus one behind.
    std::vector<int> offsets;
    const int ahead = settings_.prefetchCount;
    for (int i = 1; i <= ahead; ++i) offsets.push_back(i * direction_);
    if (!offsets.empty()) offsets.insert(offsets.begin() + std::min<size_t>(2, offsets.size()), -direction_);
    const std::wstring* now = navigator_.current();
    for (int offset : offsets) {
        const std::wstring* path = navigator_.at(offset);
        if (!path || (now && samePath(*path, *now))) continue;
        if (isVideoFile(*path)) {
            // Videos aren't decoded ahead (that's what keeps browsing past them instant), but
            // one right next to you gets the player ready, so it opens without a pause.
            if ((offset == 1 || offset == -1) && !video_) {
                video_ = std::make_unique<VideoPlayer>(hwnd_, WM_APP_VIDEO, WM_APP_VIDEO_PREVIEW);
                video_->setOptions(videoOptions());
                video_->warm();
            }
            continue;
        }
        const DecodeKey key{*path, 0, request};
        if (std::find(keys.begin(), keys.end(), key) == keys.end()) keys.push_back(key);
    }
    prefetchKeys_ = keys;
    pipeline_->prefetch(keys);
}

// MARK: - Videos

bool Viewer::isVideoFile(const std::wstring& path) const {
    return Video::available() && Video::isVideo(path);
}

VideoPlayer::Options Viewer::videoOptions() const {
    VideoPlayer::Options options;
    options.autoplay = settings_.videoAutoplay;
    options.previews = settings_.videoPreviews;
    options.alwaysSubtitles = settings_.subtitleMode == 1;
    options.subtitleLanguage = settings_.subtitleLanguage;
    options.volume = settings_.videoVolume;
    options.muted = settings_.videoMuted;
    return options;
}

void Viewer::showVideo(const std::wstring& path) {
    // Nothing of the picture machinery applies: no decoding, no zoom, no adjustments.
    waiting_ = false;
    busy_ = false;
    KillTimer(hwnd_, kBusyTimer);
    stopAnimation();
    current_.reset();
    shown_.reset();
    hasSelection_ = false;
    if (!video_) {
        video_ = std::make_unique<VideoPlayer>(hwnd_, WM_APP_VIDEO, WM_APP_VIDEO_PREVIEW);
        video_->setOptions(videoOptions());
    }
    showingVideo_ = true;
    videoPath_ = path;
    // Plays at once, except while a key is held down to skim: then it waits until you stop,
    // so videos you pass on the way don't each start up.
    const bool playNow = settings_.videoAutoplay && !keyRepeating_;
    KillTimer(hwnd_, kVideoPlayTimer);
    if (!video_->open(path, playNow)) {
        // libmpv-2.dll couldn't be loaded: say so rather than showing nothing.
        showingVideo_ = false;
        render();
        showNotice(tr(L"Lecture impossible. Vérifiez libmpv-2.dll.", L"Playback failed. Check libmpv-2.dll."));
        return;
    }
    if (settings_.videoAutoplay && !playNow) SetTimer(hwnd_, kVideoPlayTimer, kVideoPlayDelayMs, nullptr);
    SetTimer(hwnd_, kVideoTickTimer, 250, nullptr);
    SetFocus(hwnd_);  // keys stay with Photovisio, not mpv's window
    syncVideoControls();  // the file name box, for this file
    render();
    updateTitle();
    prefetchNeighbors();
}

void Viewer::leaveVideo() {
    KillTimer(hwnd_, kVideoPlayTimer);
    KillTimer(hwnd_, kVideoTickTimer);
    showingVideo_ = false;
    videoPressed_ = false;
    if (GetCapture() == hwnd_) ReleaseCapture();
    if (video_) video_->close();
}

void Viewer::syncVideoControls() {
    if (!showingVideo_ || !video_) return;
    const bool busy = video_->scrubbing();
    video_->setSlideshow(slideshow_);
    video_->setControlsVisible(settings_.showControls && (barVisible_ || busy));
    // The file name, as over pictures: the video window covers what render() draws.
    std::wstring label;
    if (const std::wstring* path = navigator_.current(); path && (settings_.showFilename || showingFullInfo())) {
        const std::wstring position = std::to_wstring(navigator_.index() + 1) + L" / " + std::to_wstring(navigator_.count());
        label = showingFullInfo() ? fileName(*path) + L"\n" + position + L"\n" + video_->describe()
                                  : fileName(*path) + L"    " + position;
    }
    video_->setLabel(label);
}

bool Viewer::videoKey(WPARAM key, bool control, bool shift) {
    if (!video_) return false;
    switch (key) {
    case VK_SPACE: go(1); break;
    // Arrows move through the video; Page Up/Down, Backspace and the wheel still change file.
    // Shift steps one frame at a time (held, it keeps stepping); Ctrl+Shift jumps 30 seconds.
    case VK_LEFT:
        if (shift && !control) video_->frameStep(false, keyRepeating_);
        else video_->seekBy(shift ? -30 : control ? -1 : -5);
        break;
    case VK_RIGHT:
        if (shift && !control) video_->frameStep(true, keyRepeating_);
        else video_->seekBy(shift ? 30 : control ? 1 : 5);
        break;
    case VK_UP: video_->changeVolume(5); break;
    case VK_DOWN: video_->changeVolume(-5); break;
    case 'M': video_->toggleMute(); break;
    case 'J': video_->cycleSubtitles(!shift); break;  // as in mpv
    case 'V':
        if (control) return false;  // Ctrl+V is still Paste
        video_->toggleSubtitles();
        break;
    case VK_OEM_COMMA: video_->frameStep(false, keyRepeating_); break;   // ,
    case VK_OEM_PERIOD: video_->frameStep(true, keyRepeating_); break;   // .
    default: return false;
    }
    syncVideoControls();
    return true;
}

UINT Viewer::sharpLevel(const Decoded& image, double zoom) {
    const UINT full = image.info.longSide();
    return Decoder::halvingLevel(full, static_cast<UINT>(std::ceil(full * std::min(zoom, 1.0))));
}

void Viewer::requestResolutionIfNeeded() {
    if (!current_ || edited_ || animation_ || (current_->info.isGif && current_->info.frameCount > 1)) return;
    const UINT full = current_->info.longSide();
    const UINT have = current_->longSide();
    if (have >= full) return;
    const double needed = full * std::min(zoom_, 1.0);
    if (needed <= have * 1.02) return;
    UINT level = sharpLevel(*current_, zoom_);
    if (level <= requestedLevel_ || level <= have) return;
    requestedLevel_ = level;
    levelKey_ = DecodeKey{current_->info.path, current_->frame, DecodeRequest{0, 0, level}};
    pipeline_->load(levelKey_);
}
