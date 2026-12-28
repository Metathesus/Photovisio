#include "ViewerInternal.h"
#include "Editing.h"
#include "Language.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <shlwapi.h>
#include <d2d1effects.h>
#if __has_include(<d2d1effects_2.h>)
#include <d2d1effects_2.h>
#define PHOTOVISIO_HAS_SHARPEN 1
#endif

using namespace viewer_detail;

namespace {
constexpr size_t kGpuBudget = size_t(1) << 30;  // 1 GB of decoded-ahead textures
D2D1_COLOR_F colour(COLORREF c, float alpha = 1) {
    return D2D1_COLOR_F{GetRValue(c) / 255.0f, GetGValue(c) / 255.0f, GetBValue(c) / 255.0f, alpha};
}
} // namespace

ComPtr<ID3D11Device> Viewer::createDevice() {
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1,
                                        D3D_FEATURE_LEVEL_10_0};
    ComPtr<ID3D11Device> device;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                   levels, ARRAYSIZE(levels), D3D11_SDK_VERSION, device.put(), nullptr, nullptr);
    if (FAILED(hr)) {
        // No usable GPU (remote desktop, broken driver): software rendering still works.
        D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels,
                          ARRAYSIZE(levels), D3D11_SDK_VERSION, device.put(), nullptr, nullptr);
    }
    trace("GPU device created");
    return device;
}

// MARK: - Hold to zoom

bool Viewer::holdToZoomEnabled() const {
    return current_ && settings_.holdToZoom;
}

void Viewer::beginMagnify() {
    if (!current_ || magnifying_) return;
    magnifying_ = true;
    zoomBox_ = false;
    savedZoom_ = zoom_;
    savedCenterX_ = centerX_;
    savedCenterY_ = centerY_;
    savedMode_ = zoomMode_;
    zoom_ = std::min(zoom_ * settings_.holdZoomPercent / 100.0, 32.0);
    zoomMode_ = ZoomMode::Custom;
    POINT mouse;
    GetCursorPos(&mouse);
    ScreenToClient(hwnd_, &mouse);
    followMagnifier(mouse);
    updateTitle();
    render();
    // Sharp pixels for the magnified view replace the stretched ones when they're ready.
    requestResolutionIfNeeded();
}

void Viewer::followMagnifier(POINT point) {
    // Moving across the window moves across the whole page: the point that was under the
    // mouse before magnifying stays under it.
    double width, height;
    viewSize(width, height);
    const double imageX = savedCenterX_ + (point.x - width / 2) / savedZoom_;
    const double imageY = savedCenterY_ + (point.y - height / 2) / savedZoom_;
    centerX_ = imageX - (point.x - width / 2) / zoom_;
    centerY_ = imageY - (point.y - height / 2) / zoom_;
    clampCenter();
}

void Viewer::endMagnify() {
    magnifying_ = false;
    zoom_ = savedZoom_;
    centerX_ = savedCenterX_;
    centerY_ = savedCenterY_;
    zoomMode_ = savedMode_;
    if (zoomMode_ != ZoomMode::Custom) applyZoomMode(); else clampCenter();
    updateTitle();
}

// MARK: - Geometry

void Viewer::viewSize(double& width, double& height) const {
    RECT client{};
    GetClientRect(hwnd_, &client);
    width = std::max<LONG>(client.right - client.left, 1);
    height = std::max<LONG>(client.bottom - client.top, 1);
}

D2D1_MATRIX_3X2_F Viewer::orientation() const {
    D2D1_MATRIX_3X2_F m = Editing::exifMatrix(current_ ? current_->info.orientation : 1);
    for (int i = 0; i < quarterTurns_; ++i) m = Editing::multiply(m, matrix(0, 1, -1, 0));
    return m;
}

double Viewer::orientedWidth() const {
    if (!current_) return 1;
    return orientation()._11 == 0 ? current_->info.height : current_->info.width;
}

double Viewer::orientedHeight() const {
    if (!current_) return 1;
    return orientation()._11 == 0 ? current_->info.width : current_->info.height;
}

double Viewer::fitZoom() const {
    double width, height;
    viewSize(width, height);
    double fit = std::min(width / orientedWidth(), height / orientedHeight());
    return settings_.enlargeSmall ? fit : std::min(fit, 1.0);
}

void Viewer::applyZoomMode() {
    if (!current_) return;
    if (zoomMode_ == ZoomMode::Fit) zoom_ = fitZoom();
    if (zoomMode_ == ZoomMode::Actual) zoom_ = 1;
    if (zoomMode_ != ZoomMode::Custom) {
        centerX_ = orientedWidth() / 2;
        centerY_ = orientedHeight() / 2;
    }
    clampCenter();
    updateTitle();
}

void Viewer::clampCenter() {
    double width, height;
    viewSize(width, height);
    const double halfW = width / 2 / zoom_, halfH = height / 2 / zoom_;
    const double ow = orientedWidth(), oh = orientedHeight();
    centerX_ = ow <= halfW * 2 ? ow / 2 : std::clamp(centerX_, halfW, ow - halfW);
    centerY_ = oh <= halfH * 2 ? oh / 2 : std::clamp(centerY_, halfH, oh - halfH);
}

bool Viewer::canPanX() const {
    double width, height;
    viewSize(width, height);
    return current_ && orientedWidth() * zoom_ > width + 0.5;
}

bool Viewer::canPanY() const {
    double width, height;
    viewSize(width, height);
    return current_ && orientedHeight() * zoom_ > height + 0.5;
}

D2D1_POINT_2F Viewer::toImage(double x, double y) const {
    double width, height;
    viewSize(width, height);
    return D2D1_POINT_2F{static_cast<float>(centerX_ + (x - width / 2) / zoom_), static_cast<float>(centerY_ + (y - height / 2) / zoom_)};
}

D2D1_POINT_2F Viewer::toView(double x, double y) const {
    double width, height;
    viewSize(width, height);
    return D2D1_POINT_2F{static_cast<float>(width / 2 + (x - centerX_) * zoom_), static_cast<float>(height / 2 + (y - centerY_) * zoom_)};
}

void Viewer::setZoom(double zoom, double anchorX, double anchorY) {
    if (!current_) return;
    double width, height;
    viewSize(width, height);
    zoom = std::clamp(zoom, std::min(fitZoom(), 1.0) / 8, 32.0);
    // Keep the image point under the anchor where it is.
    const double imageX = centerX_ + (anchorX - width / 2) / zoom_;
    const double imageY = centerY_ + (anchorY - height / 2) / zoom_;
    zoom_ = zoom;
    zoomMode_ = ZoomMode::Custom;
    centerX_ = imageX - (anchorX - width / 2) / zoom_;
    centerY_ = imageY - (anchorY - height / 2) / zoom_;
    clampCenter();
    updateTitle();
    render();
    requestResolutionIfNeeded();
}

void Viewer::zoomBy(double factor) {
    if (!current_) return;
    double target = zoom_ * factor;
    if ((zoom_ < 1 && target > 1) || (zoom_ > 1 && target < 1)) target = 1;  // stop at 100% on the way
    const double fit = fitZoom();
    if (factor < 1 && zoom_ > fit + 1e-4 && target < fit) {
        zoomMode_ = ZoomMode::Fit;
        applyZoomMode();
        return;
    }
    double width, height;
    viewSize(width, height);
    setZoom(target, width / 2, height / 2);
}

void Viewer::zoomToRect(double x0, double y0, double x1, double y1) {
    double width, height;
    viewSize(width, height);
    const D2D1_POINT_2F a = toImage(std::min(x0, x1), std::min(y0, y1));
    const D2D1_POINT_2F b = toImage(std::max(x0, x1), std::max(y0, y1));
    zoom_ = std::clamp(std::min(width / (b.x - a.x), height / (b.y - a.y)), 0.01, 32.0);
    zoomMode_ = ZoomMode::Custom;
    centerX_ = (a.x + b.x) / 2;
    centerY_ = (a.y + b.y) / 2;
    clampCenter();
    updateTitle();
    requestResolutionIfNeeded();
}

void Viewer::scrollBy(double dx, double dy) {
    if (!current_) return;
    centerX_ += dx / zoom_;
    centerY_ += dy / zoom_;
    clampCenter();
}

D2D1_MATRIX_3X2_F Viewer::imageTransform() const {
    double width, height;
    viewSize(width, height);
    const double bitmapW = shown_->width, bitmapH = shown_->height;
    // The bitmap may be a reduced decode: scale it up to full-resolution units, then by the zoom.
    const double scale = zoom_ * double(current_->info.longSide()) / std::max(bitmapW, bitmapH);
    const double ow = orientedWidth(), oh = orientedHeight();
    double cx = width / 2 + (ow / 2 - centerX_) * zoom_;
    double cy = height / 2 + (oh / 2 - centerY_) * zoom_;
    // Snap the image's corner to whole pixels so 100% is pixel-exact.
    const double left = cx - ow * zoom_ / 2, top = cy - oh * zoom_ / 2;
    cx += std::round(left) - left;
    cy += std::round(top) - top;

    D2D1_MATRIX_3X2_F m = matrix(1, 0, 0, 1, float(-bitmapW / 2), float(-bitmapH / 2));
    m = Editing::multiply(m, matrix(float(scale), 0, 0, float(scale)));
    m = Editing::multiply(m, orientation());
    return Editing::multiply(m, matrix(1, 0, 0, 1, float(cx), float(cy)));
}

// MARK: - Graphics

bool Viewer::initGraphics() {
    // The device started at launch; after a GPU reset, make a new one here.
    d3d_ = pendingDevice_.valid() ? pendingDevice_.get() : createDevice();
    if (!d3d_) return false;
    if (!d2dFactory_ && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), nullptr,
                                                 reinterpret_cast<void**>(d2dFactory_.put())))) {
        return false;
    }
    auto dxgiDevice = d3d_.as<IDXGIDevice>();
    if (!dxgiDevice || FAILED(d2dFactory_->CreateDevice(dxgiDevice.get(), d2dDevice_.put())) ||
        FAILED(d2dDevice_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, context_.put()))) {
        return false;
    }

    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    dxgiDevice->GetAdapter(adapter.put());
    if (!adapter || FAILED(adapter->GetParent(__uuidof(IDXGIFactory2), reinterpret_cast<void**>(factory.put())))) {
        return false;
    }
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.Scaling = DXGI_SCALING_NONE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    if (FAILED(factory->CreateSwapChainForHwnd(d3d_.get(), hwnd_, &desc, nullptr, nullptr, swapChain_.put()))) {
        return false;
    }
    factory->MakeWindowAssociation(hwnd_, DXGI_MWA_NO_ALT_ENTER);  // we do our own full screen
    createTarget();
    const D2D1_COLOR_F white{1, 1, 1, 0.9f};
    const D2D1_COLOR_F shade{0, 0, 0, 0.6f};
    const D2D1_COLOR_F dark{0, 0, 0, 0.9f};
    context_->CreateSolidColorBrush(&white, nullptr, brush_.put());
    context_->CreateSolidColorBrush(&shade, nullptr, overlayBrush_.put());
    context_->CreateSolidColorBrush(&dark, nullptr, darkBrush_.put());
    maxBitmapSize_ = context_->GetMaximumBitmapSize();
    trace("Direct2D ready");
    return true;
}

void Viewer::releaseGraphics() {
    gpuCache_.clear();
    gpuOrder_.clear();
    gpuBytes_ = 0;
    shown_.reset();
    brush_.reset();
    overlayBrush_.reset();
    darkBrush_.reset();
    colorEffect_.reset();
    gammaEffect_.reset();
    sharpenEffect_.reset();
    target_.reset();
    if (context_) context_->SetTarget(nullptr);
    swapChain_.reset();
    context_.reset();
    d2dDevice_.reset();
    d3d_.reset();
}

void Viewer::createTarget() {
    ComPtr<IDXGISurface> surface;
    if (FAILED(swapChain_->GetBuffer(0, __uuidof(IDXGISurface), reinterpret_cast<void**>(surface.put())))) return;
    D2D1_BITMAP_PROPERTIES1 properties{};
    properties.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE};
    properties.dpiX = properties.dpiY = 96;  // work in device pixels
    properties.bitmapOptions = static_cast<D2D1_BITMAP_OPTIONS>(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW);
    context_->CreateBitmapFromDxgiSurface(surface.get(), &properties, target_.put());
    context_->SetTarget(target_.get());
    context_->SetDpi(96, 96);
}

void Viewer::resize() {
    if (!swapChain_) return;
    context_->SetTarget(nullptr);
    target_.reset();
    swapChain_->ResizeBuffers(0, 0, 0, DXGI_FORMAT_UNKNOWN, 0);
    createTarget();
}

std::shared_ptr<GpuImage> Viewer::upload(const Decoded& image) {
    auto gpu = std::make_shared<GpuImage>();
    gpu->width = image.width;
    gpu->height = image.height;
    gpu->bytes = image.bytes();
    const UINT longSide = image.longSide();
    const UINT tile = longSide <= maxBitmapSize_ ? longSide : std::min(maxBitmapSize_, 8192u);
    D2D1_BITMAP_PROPERTIES1 properties{};
    properties.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED};
    properties.dpiX = properties.dpiY = 96;
    for (UINT y = 0; y < image.height; y += tile) {
        for (UINT x = 0; x < image.width; x += tile) {
            const UINT w = std::min(tile, image.width - x), h = std::min(tile, image.height - y);
            GpuImage::Tile t;
            const uint8_t* start = image.pixels.get() + size_t(y) * image.stride + size_t(x) * 4;
            if (FAILED(context_->CreateBitmap(D2D1_SIZE_U{w, h}, start, image.stride, &properties, t.bitmap.put()))) {
                return nullptr;
            }
            t.rect = D2D1_RECT_F{float(x), float(y), float(x + w), float(y + h)};
            gpu->tiles.push_back(std::move(t));
        }
    }
    return gpu;
}

std::shared_ptr<GpuImage> Viewer::gpuFor(const DecodeKey& key, const std::shared_ptr<Decoded>& image) {
    if (auto it = gpuCache_.find(key); it != gpuCache_.end()) return it->second;
    auto gpu = upload(*image);
    if (!gpu) return nullptr;
    gpuCache_[key] = gpu;
    gpuOrder_.push_back(key);
    gpuBytes_ += gpu->bytes;
    // Oldest first, never what's on screen.
    while (gpuBytes_ > kGpuBudget && gpuOrder_.size() > 1) {
        auto victim = std::find_if(gpuOrder_.begin(), gpuOrder_.end(),
                                   [&](const DecodeKey& k) { return !(k == currentKey_) && !(k == key); });
        if (victim == gpuOrder_.end()) break;
        gpuBytes_ -= gpuCache_[*victim]->bytes;
        gpuCache_.erase(*victim);
        gpuOrder_.erase(victim);
    }
    return gpu;
}

void Viewer::forgetGpu(const std::wstring& path) {
    for (auto it = gpuOrder_.begin(); it != gpuOrder_.end();) {
        if (samePath(it->path, path)) {
            gpuBytes_ -= gpuCache_[*it]->bytes;
            gpuCache_.erase(*it);
            it = gpuOrder_.erase(it);
        } else {
            ++it;
        }
    }
}

bool Viewer::applyEffects(ID2D1Image* input, ComPtr<ID2D1Image>& output) {
    if (adjustments_.isIdentity() || !context_) return false;
    ComPtr<ID2D1Image> image(input);
    if (adjustments_.needsColorMatrix()) {
        if (!colorEffect_) context_->CreateEffect(CLSID_D2D1ColorMatrix, colorEffect_.put());
        if (colorEffect_) {
            // Auto correction measures each picture once.
            const std::wstring identity = current_ ? current_->info.path + L"#" + std::to_wstring(current_->frame) : L"";
            if (adjustments_.autoCorrect && current_ && levelsFor_ != identity) {
                levels_ = measureLevels(*current_);
                levelsFor_ = identity;
            }
            colorEffect_->SetInput(0, image.get());
            colorEffect_->SetValue(D2D1_COLORMATRIX_PROP_COLOR_MATRIX, colorMatrix(adjustments_, levels_));
            colorEffect_->SetValue(D2D1_COLORMATRIX_PROP_CLAMP_OUTPUT, TRUE);
            colorEffect_->GetOutput(image.put());
        }
    }
    if (adjustments_.gamma != 0) {
        if (!gammaEffect_) context_->CreateEffect(CLSID_D2D1GammaTransfer, gammaEffect_.put());
        if (gammaEffect_) {
            const float exponent = std::pow(2.0f, -adjustments_.gamma);
            gammaEffect_->SetInput(0, image.get());
            gammaEffect_->SetValue(D2D1_GAMMATRANSFER_PROP_RED_EXPONENT, exponent);
            gammaEffect_->SetValue(D2D1_GAMMATRANSFER_PROP_GREEN_EXPONENT, exponent);
            gammaEffect_->SetValue(D2D1_GAMMATRANSFER_PROP_BLUE_EXPONENT, exponent);
            gammaEffect_->SetValue(D2D1_GAMMATRANSFER_PROP_ALPHA_DISABLE, TRUE);
            gammaEffect_->GetOutput(image.put());
        }
    }
#ifdef PHOTOVISIO_HAS_SHARPEN
    if (adjustments_.sharpen > 0) {
        if (!sharpenEffect_) context_->CreateEffect(CLSID_D2D1Sharpen, sharpenEffect_.put());
        if (sharpenEffect_) {
            sharpenEffect_->SetInput(0, image.get());
            sharpenEffect_->SetValue(D2D1_SHARPEN_PROP_SHARPNESS, adjustments_.sharpen * 5.0f);
            sharpenEffect_->SetValue(D2D1_SHARPEN_PROP_THRESHOLD, 0.0f);
            sharpenEffect_->GetOutput(image.put());
        }
    }
#endif
    output = image;
    return true;
}

void Viewer::drawImage(D2D1_INTERPOLATION_MODE mode) {
    for (const auto& tile : shown_->tiles) {
        ComPtr<ID2D1Image> adjusted;
        if (!comparing_ && applyEffects(tile.bitmap.get(), adjusted)) {
            const D2D1_POINT_2F offset{tile.rect.left, tile.rect.top};
            context_->DrawImage(adjusted.get(), &offset, nullptr, mode, D2D1_COMPOSITE_MODE_SOURCE_OVER);
            // The effects are reused for the next tile, so this one must be drawn first.
            if (shown_->tiles.size() > 1) context_->Flush();
        } else {
            context_->DrawBitmap(tile.bitmap.get(), &tile.rect, 1.0f, mode, nullptr, nullptr);
        }
    }
}

std::wstring Viewer::overlayText() const {
    const std::wstring* path = navigator_.current();
    if (!path) return {};
    const std::wstring position = std::to_wstring(navigator_.index() + 1) + L" / " + std::to_wstring(navigator_.count());
    const bool ready = current_ && samePath(current_->info.path, *path);
    const auto mark = comparing_ ? tr(L"   ·   Avant", L"   ·   Before") :
        remembered_ ? tr(L"   ·   Réglages mémorisés", L"   ·   Saved adjustments") : L"";
    if (!showingFullInfo()) {
        return fileName(*path) + L"    " + position + mark;
    }

    std::wstring text = fileName(*path) + mark + L"\n" + position;
    if (!ready) return text;
    const ImageInfo& info = current_->info;
    wchar_t line[200];
    wchar_t size[32] = L"";
    StrFormatByteSizeW(static_cast<LONGLONG>(info.fileSize), size, static_cast<UINT>(std::size(size)));
    swprintf(line, 200, L"\n%u × %u px  (%.1f MP)", info.orientedWidth(), info.orientedHeight(),
             double(info.width) * info.height / 1e6);
    text += line;
    text += L"\n" + std::wstring(size) + (info.format.empty() ? L"" : L"  ·  " + info.format);
    if (!info.taken.empty()) text += tr(L"\nDate     ", L"\nTaken   ") + info.taken;
    if (!info.camera.empty()) text += tr(L"\nAppareil ", L"\nCamera  ") + info.camera;
    if (!info.lens.empty()) text += tr(L"\nObjectif ", L"\nLens    ") + info.lens;
    if (!info.exposure.empty()) text += L"\n" + info.exposure;
    swprintf(line, 200, L"\nZoom    %d%%", static_cast<int>(std::lround(zoom_ * 100)));
    text += line;
    if (edited_ || !adjustments_.isIdentity()) text += tr(L"  ·  modifiée", L"  ·  edited");
    return text;
}

bool Viewer::ensureText() {
    if (!dwrite_ && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                               reinterpret_cast<IUnknown**>(dwrite_.put())))) {
        return false;
    }
    const UINT dpi = GetDpiForWindow(hwnd_);
    if (!textFormat_ || textFormatDpi_ != dpi) {
        textFormat_.reset();
        // Monospaced so the info panel's labels line up.
        dwrite_->CreateTextFormat(L"Consolas", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                  DWRITE_FONT_STRETCH_NORMAL, 13.0f * dpi / 96.0f, L"", textFormat_.put());
        textFormatDpi_ = dpi;
    }
    return static_cast<bool>(textFormat_);
}

void Viewer::drawBusyNote() {
    if (!ensureText()) return;
    const std::wstring text = tr(L"Chargement…", L"Loading…");
    const float scale = GetDpiForWindow(hwnd_) / 96.0f;
    ComPtr<IDWriteTextLayout> layout;
    if (FAILED(dwrite_->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), textFormat_.get(), 800.0f * scale,
                                         100.0f * scale, layout.put()))) {
        return;
    }
    DWRITE_TEXT_METRICS metrics{};
    layout->GetMetrics(&metrics);
    double width, height;
    viewSize(width, height);
    const float padX = 14 * scale, padY = 8 * scale, left = 20 * scale;
    const float bottom = static_cast<float>(height) - 20 * scale;
    const float top = bottom - metrics.height - padY * 2;
    const D2D1_ROUNDED_RECT box{{left, top, left + metrics.width + padX * 2, bottom}, 8 * scale, 8 * scale};
    context_->FillRoundedRectangle(&box, overlayBrush_.get());
    context_->DrawTextLayout(D2D1_POINT_2F{left + padX, top + padY}, layout.get(), brush_.get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
}

void Viewer::drawOverlay() {
    const std::wstring text = overlayText();
    if (text.empty() || !ensureText()) return;
    const float scale = GetDpiForWindow(hwnd_) / 96.0f;
    double width, height;
    viewSize(width, height);
    const float left = 20 * scale, top = 16 * scale, padX = 14 * scale, padY = 10 * scale;
    // Each line stays on one line: the box grows to fit it, and a name too long for the window
    // ends in an ellipsis rather than wrapping.
    const float maxWidth = std::max(static_cast<float>(width) - left * 2 - padX * 2, 40 * scale);
    ComPtr<IDWriteTextLayout> layout;
    if (FAILED(dwrite_->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), textFormat_.get(), maxWidth,
                                         2000.0f * scale, layout.put()))) {
        return;
    }
    layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    const DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
    ComPtr<IDWriteInlineObject> ellipsis;
    dwrite_->CreateEllipsisTrimmingSign(textFormat_.get(), ellipsis.put());
    layout->SetTrimming(&trimming, ellipsis.get());
    DWRITE_TEXT_METRICS metrics{};
    layout->GetMetrics(&metrics);
    const float textWidth = std::min(metrics.width, maxWidth);
    const D2D1_ROUNDED_RECT box{{left, top, left + textWidth + padX * 2, top + metrics.height + padY * 2}, 8 * scale, 8 * scale};
    overlayRect_ = box.rect;
    context_->FillRoundedRectangle(&box, overlayBrush_.get());
    context_->DrawTextLayout(D2D1_POINT_2F{left + padX, top + padY}, layout.get(), brush_.get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
}

void Viewer::showNotice(const std::wstring& text) {
    notice_ = text;
    SetTimer(hwnd_, kNoticeTimer, kNoticeMs, nullptr);
    render();
}

void Viewer::drawNotice() {
    if (!ensureText()) return;
    const float scale = GetDpiForWindow(hwnd_) / 96.0f;
    ComPtr<IDWriteTextLayout> layout;
    if (FAILED(dwrite_->CreateTextLayout(notice_.c_str(), static_cast<UINT32>(notice_.size()), textFormat_.get(), 800.0f * scale,
                                         100.0f * scale, layout.put()))) {
        return;
    }
    layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    DWRITE_TEXT_METRICS metrics{};
    layout->GetMetrics(&metrics);
    double width, height;
    viewSize(width, height);
    // Top centre, or below the info box at the top left in a window too narrow for both.
    const float padX = 16 * scale, padY = 8 * scale;
    const float left = (static_cast<float>(width) - metrics.width) / 2 - padX;
    const float top = overlayRect_.bottom > 0 && left < overlayRect_.right + 8 * scale ? overlayRect_.bottom + 8 * scale : 16 * scale;
    const D2D1_ROUNDED_RECT box{{left, top, left + metrics.width + padX * 2, top + metrics.height + padY * 2}, 8 * scale, 8 * scale};
    context_->FillRoundedRectangle(&box, overlayBrush_.get());
    context_->DrawTextLayout(D2D1_POINT_2F{left + padX - metrics.left, top + padY}, layout.get(), brush_.get(),
                             D2D1_DRAW_TEXT_OPTIONS_NONE);
}

void Viewer::render() {
    if (!context_ || !target_) return;
    context_->BeginDraw();
    const D2D1_MATRIX_3X2_F plain = identity();
    const D2D1_COLOR_F background = colour(settings_.background);
    context_->SetTransform(&plain);
    context_->Clear(&background);
    overlayRect_ = {};  // set again if the info is drawn

    if (current_ && !shown_) shown_ = gpuFor(currentKey_, current_);
    if (current_ && shown_) {
        const D2D1_MATRIX_3X2_F transform = imageTransform();
        context_->SetTransform(&transform);
        // Screen pixels per bitmap pixel decides the filter: smooth when shrinking, real pixels
        // when blown right up (if Settings asks for that).
        const double scale = std::sqrt(transform._11 * transform._11 + transform._12 * transform._12);
        const D2D1_INTERPOLATION_MODE mode = (scale >= 4 && settings_.pixelatedZoom) ? D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR
                                             : scale < 0.99 ? D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC
                                                            : D2D1_INTERPOLATION_MODE_LINEAR;
        drawImage(mode);
        context_->SetTransform(&plain);
    }
    if (dragging_ && zoomBox_ && didDrag_ && brush_) {
        D2D1_RECT_F box{float(std::min(dragStart_.x, dragLast_.x)) + 0.5f, float(std::min(dragStart_.y, dragLast_.y)) + 0.5f,
                        float(std::max(dragStart_.x, dragLast_.x)) + 0.5f, float(std::max(dragStart_.y, dragLast_.y)) + 0.5f};
        context_->DrawRectangle(&box, brush_.get(), 1.0f, nullptr);
    }
    if (hasSelection_ && brush_ && darkBrush_) {
        // Crop selection: a light line over a dark one, visible on any picture.
        const D2D1_POINT_2F a = toView(selection_.left, selection_.top), b = toView(selection_.right, selection_.bottom);
        const D2D1_RECT_F box{std::round(a.x) + 0.5f, std::round(a.y) + 0.5f, std::round(b.x) - 0.5f, std::round(b.y) - 0.5f};
        context_->DrawRectangle(&box, darkBrush_.get(), 3.0f, nullptr);
        context_->DrawRectangle(&box, brush_.get(), 1.0f, nullptr);
    }
    if (showingFullInfo() || settings_.showFilename) drawOverlay();
    if (busy_ && waiting_) drawBusyNote();
    if (barVisible_ && settings_.showControls && current_) drawControlBar();
    if (!notice_.empty()) drawNotice();

    HRESULT hr = context_->EndDraw();
    if (SUCCEEDED(hr)) hr = swapChain_->Present(1, 0);
    static bool firstImagePresented = false;
    if (!firstImagePresented && shown_) {
        firstImagePresented = true;
        trace("first image presented");
    }
    // Each new picture or page as it reaches the screen (for timing page turns).
    static const GpuImage* lastPresented = nullptr;
    if (shown_ && shown_.get() != lastPresented) {
        lastPresented = shown_.get();
        trace("image presented");
    }
    if (hr == D2DERR_RECREATE_TARGET || hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
        // GPU reset or driver update: rebuild everything and draw again.
        releaseGraphics();
        if (initGraphics()) InvalidateRect(hwnd_, nullptr, FALSE);
    }
}
