#include "ViewerInternal.h"
#include "Editing.h"
#include "Language.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include "AdjustmentsDialog.h"
#include "MediaTools.h"
#include "ParameterStore.h"
#include <commdlg.h>
#include <cstring>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>

using namespace viewer_detail;

bool Viewer::openDialog() {
    wchar_t buffer[32768] = L"";
    std::vector<std::wstring> sorted;
    for (const std::wstring& extension : MediaTools::extensions()) sorted.push_back(extension);
    std::sort(sorted.begin(), sorted.end());
    std::wstring patterns;
    for (const std::wstring& extension : sorted) patterns += (patterns.empty() ? L"*." : L";*.") + extension;
    const wchar_t* name = Video::available() ? tr(L"Photos et vidéos", L"Pictures and videos") : tr(L"Photos", L"Pictures");
    std::wstring filter = name;
    filter.push_back(L'\0');
    filter += patterns;
    filter.push_back(L'\0');
    filter += tr(L"Tous les fichiers", L"All files");
    filter.push_back(L'\0');
    filter += L"*.*";
    filter.push_back(L'\0');
    OPENFILENAMEW ofn{sizeof(ofn)};
    ofn.hwndOwner = hwnd_;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = buffer;
    ofn.nMaxFile = static_cast<DWORD>(std::size(buffer));
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (!GetOpenFileNameW(&ofn)) return false;
    open({buffer});
    return true;
}

// MARK: - File commands

void Viewer::reload() {
    const std::wstring* path = navigator_.current();
    if (!path) return;
    const std::wstring file = *path;
    pipeline_->invalidate(file);
    forgetGpu(file);
    showCurrent();
}

void Viewer::revealInExplorer() {
    const std::wstring* path = navigator_.current();
    if (!path) return;
    if (PIDLIST_ABSOLUTE item = ILCreateFromPathW(path->c_str())) {
        SHOpenFolderAndSelectItems(item, 0, nullptr, 0);
        ILFree(item);
    }
}

void Viewer::setAsWallpaper() {
    const std::wstring* path = navigator_.current();
    if (!path) return;
    std::wstring file = *path;
    SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, file.data(), SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
}

void Viewer::copyPath() {
    const std::wstring* path = navigator_.current();
    if (!path || !OpenClipboard(hwnd_)) return;
    EmptyClipboard();
    const size_t bytes = (path->size() + 1) * sizeof(wchar_t);
    if (HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        std::memcpy(GlobalLock(memory), path->c_str(), bytes);
        GlobalUnlock(memory);
        SetClipboardData(CF_UNICODETEXT, memory);
    }
    CloseClipboard();
}

void Viewer::copyImage() {
    if (!current_) return;
    auto cursor = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    auto upright = fullResolutionUpright();
    if (upright && !adjustments_.isIdentity()) upright = applyAdjustmentsForSaving(*upright);
    SetCursor(cursor);
    if (!upright) {
        showNotice(tr(L"Copie en pleine résolution impossible", L"Could not copy at full resolution"));
        return;
    }
    if (!OpenClipboard(hwnd_)) return;
    EmptyClipboard();
    const size_t rowBytes = size_t(upright->width) * 4;
    if (HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + rowBytes * upright->height)) {
        auto* header = static_cast<BITMAPINFOHEADER*>(GlobalLock(memory));
        *header = BITMAPINFOHEADER{};
        header->biSize = sizeof(BITMAPINFOHEADER);
        header->biWidth = static_cast<LONG>(upright->width);
        header->biHeight = static_cast<LONG>(upright->height);  // bottom-up, which every program handles
        header->biPlanes = 1;
        header->biBitCount = 32;
        header->biCompression = BI_RGB;
        auto* bits = reinterpret_cast<uint8_t*>(header + 1);
        for (UINT y = 0; y < upright->height; ++y) {
            std::memcpy(bits + size_t(upright->height - 1 - y) * rowBytes, upright->pixels.get() + size_t(y) * upright->stride, rowBytes);
        }
        GlobalUnlock(memory);
        SetClipboardData(CF_DIB, memory);
    }
    CloseClipboard();
}

void Viewer::printImage() {
    if (!current_) return;
    PRINTDLGW dialog{sizeof(dialog)};
    dialog.hwndOwner = hwnd_;
    dialog.Flags = PD_RETURNDC | PD_NOPAGENUMS | PD_NOSELECTION | PD_USEDEVMODECOPIESANDCOLLATE;
    if (!PrintDlgW(&dialog)) return;
    SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    auto upright = fullResolutionUpright();
    if (upright && !adjustments_.isIdentity()) {
        if (auto adjusted = applyAdjustmentsForSaving(*upright)) upright = adjusted;
    }
    if (upright) {
        HDC dc = dialog.hDC;
        // As large as fits the printable area, centred, keeping the proportions.
        const double pageW = GetDeviceCaps(dc, HORZRES), pageH = GetDeviceCaps(dc, VERTRES);
        const double scale = std::min(pageW / upright->width, pageH / upright->height);
        const int w = static_cast<int>(upright->width * scale), h = static_cast<int>(upright->height * scale);
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = static_cast<LONG>(upright->width);
        info.bmiHeader.biHeight = -static_cast<LONG>(upright->height);
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        const std::wstring name = navigator_.current() ? fileName(*navigator_.current()) : L"Photovisio";
        DOCINFOW document{sizeof(document)};
        document.lpszDocName = name.c_str();
        if (StartDocW(dc, &document) > 0) {
            StartPage(dc);
            SetStretchBltMode(dc, HALFTONE);
            SetBrushOrgEx(dc, 0, 0, nullptr);
            StretchDIBits(dc, static_cast<int>((pageW - w) / 2), static_cast<int>((pageH - h) / 2), w, h, 0, 0,
                          static_cast<int>(upright->width), static_cast<int>(upright->height), upright->pixels.get(), &info,
                          DIB_RGB_COLORS, SRCCOPY);
            EndPage(dc);
            EndDoc(dc);
        }
    }
    if (dialog.hDC) DeleteDC(dialog.hDC);
    if (dialog.hDevMode) GlobalFree(dialog.hDevMode);
    if (dialog.hDevNames) GlobalFree(dialog.hDevNames);
}

void Viewer::pasteFromClipboard() {
    if (!OpenClipboard(hwnd_)) return;
    std::vector<std::wstring> files;
    std::shared_ptr<Decoded> pasted;
    if (HANDLE drop = GetClipboardData(CF_HDROP)) {
        // Copied files (from Explorer): open them.
        const UINT count = DragQueryFileW(static_cast<HDROP>(drop), 0xFFFFFFFF, nullptr, 0);
        for (UINT i = 0; i < count; ++i) {
            const UINT length = DragQueryFileW(static_cast<HDROP>(drop), i, nullptr, 0);
            std::wstring path(length, L'\0');
            DragQueryFileW(static_cast<HDROP>(drop), i, path.data(), length + 1);
            files.push_back(path);
        }
    } else if (HANDLE dib = GetClipboardData(CF_DIB)) {
        // A copied picture: 24- or 32-bit, either row order.
        const auto* header = static_cast<const BITMAPINFOHEADER*>(GlobalLock(dib));
        if (header && (header->biBitCount == 24 || header->biBitCount == 32) &&
            (header->biCompression == BI_RGB || header->biCompression == BI_BITFIELDS) && header->biWidth > 0 &&
            header->biHeight != 0) {
            const UINT width = static_cast<UINT>(header->biWidth);
            const UINT height = static_cast<UINT>(std::abs(header->biHeight));
            const bool bottomUp = header->biHeight > 0;
            const size_t masks = header->biCompression == BI_BITFIELDS && header->biSize == sizeof(BITMAPINFOHEADER) ? 12 : 0;
            const auto* bits = reinterpret_cast<const uint8_t*>(header) + header->biSize + masks + header->biClrUsed * 4;
            const size_t sourceStride = ((size_t(width) * header->biBitCount + 31) / 32) * 4;
            pasted = std::make_shared<Decoded>();
            pasted->width = width;
            pasted->height = height;
            pasted->stride = width * 4;
            pasted->pixels.reset(new (std::nothrow) uint8_t[pasted->bytes()]);
            if (pasted->pixels) {
                const int step = header->biBitCount / 8;
                for (UINT y = 0; y < height; ++y) {
                    const uint8_t* src = bits + size_t(bottomUp ? height - 1 - y : y) * sourceStride;
                    uint8_t* dst = pasted->pixels.get() + size_t(y) * pasted->stride;
                    for (UINT x = 0; x < width; ++x) {
                        dst[x * 4 + 0] = src[x * step + 0];
                        dst[x * 4 + 1] = src[x * step + 1];
                        dst[x * 4 + 2] = src[x * step + 2];
                        dst[x * 4 + 3] = 255;  // clipboard alpha is unreliable; treat as opaque
                    }
                }
            } else {
                pasted.reset();
            }
        }
        if (header) GlobalUnlock(dib);
    }
    CloseClipboard();

    if (pasted) {
        // Everything here works on files, so a pasted picture becomes one, in its own temporary
        // folder so navigation doesn't wander into other temporary files.
        wchar_t temp[MAX_PATH];
        GetTempPathW(MAX_PATH, temp);
        const std::wstring folder = std::wstring(temp) + L"Photovisio Pasted " + std::to_wstring(GetTickCount64());
        CreateDirectoryW(folder.c_str(), nullptr);
        const std::wstring path = folder + L"\\Pasted image.png";
        if (Editing::save(*pasted, path, GUID_ContainerFormatPng, 100, L"")) files.push_back(path);
    }
    if (!files.empty()) open(files);
}

void Viewer::setModificationDate(bool toDateTaken) {
    changed_ = true;
    const std::wstring* path = navigator_.current();
    if (!path) return;
    FILETIME time{};
    if (toDateTaken) {
        if (!current_ || !current_->info.takenTime) return;
        time.dwLowDateTime = static_cast<DWORD>(current_->info.takenTime);
        time.dwHighDateTime = static_cast<DWORD>(current_->info.takenTime >> 32);
    } else {
        GetSystemTimeAsFileTime(&time);
    }
    HANDLE file = CreateFileW(path->c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        MessageBoxW(hwnd_, tr(L"Impossible de modifier la date.", L"The file's date couldn't be changed."), L"Photovisio", MB_OK | MB_ICONWARNING);
        return;
    }
    SetFileTime(file, nullptr, nullptr, &time);
    CloseHandle(file);
}

void Viewer::updateAdjustmentsDialog() {
    AdjustmentsDialog::update(adjustments_, settings_.keepAdjustments, remembered_);
}

void Viewer::saveParameters() {
    auto path = navigator_.current();
    if (!path || waiting_ || !current_ || adjustments_.isIdentity()) return;
    if (ParameterStore::save(*path, adjustments_)) {
        remembered_ = true;
        updateAdjustmentsDialog();
        showNotice(tr(L"Réglages mémorisés pour cette photo", L"Adjustments saved for this photo"));
    } else showNotice(tr(L"Échec de la mémorisation", L"Could not save adjustments"));
}

void Viewer::clearParameters() {
    auto path = navigator_.current();
    if (!path || waiting_ || !current_ || !remembered_) return;
    if (ParameterStore::clear(*path)) {
        remembered_ = false;
        setAdjustments({});
        updateAdjustmentsDialog();
        showNotice(tr(L"Réglages oubliés", L"Saved adjustments removed"));
    } else showNotice(tr(L"Suppression impossible", L"Could not remove adjustments"));
}

void Viewer::moveToRecycleBin() {
    const std::wstring* path = navigator_.current();
    if (!path) return;
    const std::wstring file = *path;
    auto question = std::wstring(tr(L"Supprimer ce fichier ? Sans corbeille, la suppression sera définitive.\n\n",
                                     L"Delete this file? Without a recycle bin, deletion is permanent.\n\n")) + file;
    if (MessageBoxW(hwnd_, question.c_str(), L"Photovisio", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES) return;
    if (showingVideo_ && video_) video_->close();
    // Recycle Bin, so it's recoverable; the file list must end with two nulls. A file that can't
    // go there (a network share, or bigger than the bin) would be deleted for good without asking,
    // so FOF_WANTNUKEWARNING makes Windows ask first in that case only.
    std::wstring from = file;
    from.push_back(L'\0');
    SHFILEOPSTRUCTW operation{};
    operation.hwnd = hwnd_;
    operation.wFunc = FO_DELETE;
    operation.pFrom = from.c_str();
    operation.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_WANTNUKEWARNING | FOF_SILENT;
    if (SHFileOperationW(&operation) != 0 || operation.fAnyOperationsAborted) {
        if (showingVideo_) showCurrent();
        return;
    }
    removeTransferred(file);
}

void Viewer::removeTransferred(const std::wstring& file) {
    changed_ = true;
    pipeline_->invalidate(file);
    forgetGpu(file);
    navigator_.removeCurrent();
    if (!navigator_.current()) { back(); return; }
    frame_ = 0;
    showCurrent();
}

// MARK: - Editing

void Viewer::setAdjustments(const Adjustments& adjustments) {
    adjustments_ = adjustments;
    updateTitle();
    render();
}

std::shared_ptr<Decoded> Viewer::fullResolutionUpright() {
    // A cropped picture is already upright; only a rotation since then still needs applying.
    if (edited_) return quarterTurns_ ? Editing::orient(*edited_, orientation()) : edited_;
    if (!current_) return nullptr;
    Decoder decoder;
    auto full = decoder.decode(current_->info.path, current_->frame, DecodeRequest{});
    return full ? Editing::orient(*full, orientation()) : nullptr;
}

std::shared_ptr<Decoded> Viewer::applyAdjustmentsForSaving(const Decoded& upright) {
    if (!context_ || std::max(upright.width, upright.height) > maxBitmapSize_) return nullptr;
    D2D1_BITMAP_PROPERTIES1 sourceProperties{};
    sourceProperties.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED};
    sourceProperties.dpiX = sourceProperties.dpiY = 96;
    D2D1_BITMAP_PROPERTIES1 targetProperties = sourceProperties;
    targetProperties.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET;
    D2D1_BITMAP_PROPERTIES1 readProperties = sourceProperties;
    readProperties.bitmapOptions = static_cast<D2D1_BITMAP_OPTIONS>(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW);
    const D2D1_SIZE_U size{upright.width, upright.height};
    ComPtr<ID2D1Bitmap1> source, target, readback;
    if (FAILED(context_->CreateBitmap(size, upright.pixels.get(), upright.stride, &sourceProperties, source.put())) ||
        FAILED(context_->CreateBitmap(size, nullptr, 0, &targetProperties, target.put())) ||
        FAILED(context_->CreateBitmap(size, nullptr, 0, &readProperties, readback.put()))) {
        return nullptr;
    }
    // Draw through the same effects as the screen, into an off-screen bitmap of full size.
    ComPtr<ID2D1Image> output;
    if (!applyEffects(source.get(), output)) return nullptr;
    ComPtr<ID2D1Image> screen;
    context_->GetTarget(screen.put());
    context_->SetTarget(target.get());
    context_->BeginDraw();
    const D2D1_MATRIX_3X2_F plain = identity();
    context_->SetTransform(&plain);
    context_->DrawImage(output.get(), nullptr, nullptr, D2D1_INTERPOLATION_MODE_LINEAR, D2D1_COMPOSITE_MODE_SOURCE_COPY);
    HRESULT hr = context_->EndDraw();
    context_->SetTarget(screen.get());
    if (FAILED(hr) || FAILED(readback->CopyFromBitmap(nullptr, target.get(), nullptr))) return nullptr;

    D2D1_MAPPED_RECT mapped{};
    if (FAILED(readback->Map(D2D1_MAP_OPTIONS_READ, &mapped))) return nullptr;
    auto result = std::make_shared<Decoded>();
    result->info = upright.info;
    result->frame = upright.frame;
    result->width = upright.width;
    result->height = upright.height;
    result->stride = upright.width * 4;
    result->pixels.reset(new (std::nothrow) uint8_t[result->bytes()]);
    if (result->pixels) {
        for (UINT y = 0; y < upright.height; ++y) {
            std::memcpy(result->pixels.get() + size_t(y) * result->stride, mapped.bits + size_t(y) * mapped.pitch, result->stride);
        }
    }
    readback->Unmap();
    return result->pixels ? result : nullptr;
}

void Viewer::cropToSelection() {
    if (!hasSelection_ || !current_) return;
    SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    // Crops work on full-resolution pixels, whatever is on screen.
    auto upright = fullResolutionUpright();
    if (!upright) return;
    const double scale = double(upright->width) / orientedWidth();
    RECT area{static_cast<LONG>(std::floor(selection_.left * scale)), static_cast<LONG>(std::floor(selection_.top * scale)),
              static_cast<LONG>(std::ceil(selection_.right * scale)), static_cast<LONG>(std::ceil(selection_.bottom * scale))};
    auto cropped = Editing::crop(*upright, area);
    if (!cropped) return;
    edited_ = cropped;
    hasSelection_ = false;
    const DecodeKey key{current_->info.path, current_->frame, DecodeRequest{0, 0, kEditedMarker}};
    forgetGpu(current_->info.path);
    show(key, edited_, true);
}

void Viewer::revertEdits() {
    edited_.reset();
    hasSelection_ = false;
    quarterTurns_ = 0;
    setAdjustments(Adjustments{});
    updateAdjustmentsDialog();
    showCurrent(false);
}

void Viewer::saveAs() {
    const std::wstring* path = navigator_.current();
    if (!path || !current_) return;
    const std::wstring source = *path;

    std::wstring name = fileName(source);
    const size_t dot = name.find_last_of(L'.');
    if (dot != std::wstring::npos) name.resize(dot);
    name += tr(L" - copie", L" - copy");
    wchar_t file[MAX_PATH * 4] = L"";
    wcsncpy_s(file, name.c_str(), _TRUNCATE);

    const std::wstring extension = Navigator::extensionOf(source);
    const DWORD filter = extension == L"png" ? 2 : (extension == L"tif" || extension == L"tiff") ? 3 : extension == L"bmp" ? 4 : 1;
    const wchar_t* extensions[] = {L"jpg", L"png", L"tif", L"bmp"};
    const GUID containers[] = {GUID_ContainerFormatJpeg, GUID_ContainerFormatPng, GUID_ContainerFormatTiff, GUID_ContainerFormatBmp};
    const std::wstring folder = Navigator::folderOf(source);

    OPENFILENAMEW ofn{sizeof(ofn)};
    ofn.hwndOwner = hwnd_;
    ofn.lpstrFilter = L"JPEG\0*.jpg;*.jpeg\0PNG\0*.png\0TIFF\0*.tif;*.tiff\0BMP\0*.bmp\0";
    ofn.nFilterIndex = filter;
    ofn.lpstrFile = file;
    ofn.nMaxFile = static_cast<DWORD>(std::size(file));
    ofn.lpstrInitialDir = folder.c_str();
    ofn.lpstrDefExt = extensions[filter - 1];
    ofn.lpstrTitle = tr(L"Enregistrer sous", L"Save as");
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (!GetSaveFileNameW(&ofn)) return;
    const std::wstring target = file;
    if (samePath(target, source) || GetFileAttributesW(target.c_str()) != INVALID_FILE_ATTRIBUTES) {
        MessageBoxW(hwnd_, tr(L"Choisissez un nouveau nom. Aucun fichier ne sera remplacé.",
                              L"Choose a new name. Existing files are protected."), L"Photovisio", MB_ICONINFORMATION);
        return;
    }
    const int format = static_cast<int>(std::clamp<DWORD>(ofn.nFilterIndex, 1, 4)) - 1;

    SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    auto upright = fullResolutionUpright();
    if (upright && !adjustments_.isIdentity()) {
        auto adjusted = applyAdjustmentsForSaving(*upright);
        if (!adjusted) {
            MessageBoxW(hwnd_, tr(L"Image trop grande pour enregistrer les réglages.", L"This image is too large to save with adjustments applied."), L"Photovisio", MB_OK | MB_ICONWARNING);
            return;
        }
        upright = adjusted;
    }
    if (!upright || !Editing::save(*upright, target, containers[format], settings_.saveQuality, source)) {
        MessageBoxW(hwnd_, tr(L"Impossible d’enregistrer cette image ici.", L"The image couldn't be saved there."), L"Photovisio", MB_OK | MB_ICONWARNING);
        return;
    }
    changed_ = true;
    if (samePath(Navigator::folderOf(target), folder)) {
        scanFolder(folder, source);  // so the new file is in the folder listing
    }
}
