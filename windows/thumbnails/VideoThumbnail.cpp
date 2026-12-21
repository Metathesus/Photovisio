// Explorer thumbnails for videos: a frame a tenth of the way in, decoded by mpv (the libmpv-2.dll
// beside this DLL), so any video Glance plays gets one, even those Windows can't read.
//
// Explorer hands us the file as a stream, which only the thread it gave it to may use. mpv reads
// on threads of its own, so each read is passed to the thread that asked for the thumbnail and
// answered there.

#include "VideoThumbnail.h"

#include "../../Sources/CMpv/include/mpv/client.h"
#include "../../Sources/CMpv/include/mpv/render.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

namespace {

// From mpv's stream_cb.h: mpv reads a "glance://" address through these.
struct StreamCallbacks {
    void* cookie;
    int64_t (*read)(void* cookie, char* buffer, uint64_t size);
    int64_t (*seek)(void* cookie, int64_t offset);
    int64_t (*size)(void* cookie);
    void (*close)(void* cookie);
    void (*cancel)(void* cookie);
};
using OpenStream = int (*)(void* userData, char* uri, StreamCallbacks* info);

struct Api {
    decltype(&mpv_create) create;
    decltype(&mpv_initialize) initialize;
    decltype(&mpv_terminate_destroy) terminateDestroy;
    decltype(&mpv_set_option_string) setOptionString;
    decltype(&mpv_get_property) getProperty;
    decltype(&mpv_command) command;
    decltype(&mpv_wait_event) waitEvent;
    decltype(&mpv_render_context_create) renderCreate;
    decltype(&mpv_render_context_update) renderUpdate;
    decltype(&mpv_render_context_render) renderRender;
    decltype(&mpv_render_context_free) renderFree;
    int (*addStream)(mpv_handle*, const char* protocol, void* userData, OpenStream open);
};

const Api* api(HMODULE self) {
    static Api loaded{};
    static const Api* result = [self]() -> const Api* {
        wchar_t path[MAX_PATH * 4];
        const DWORD length = GetModuleFileNameW(self, path, static_cast<DWORD>(std::size(path)));
        std::wstring dll(path, length);
        dll = dll.substr(0, dll.find_last_of(L'\\') + 1) + L"libmpv-2.dll";
        HMODULE module = LoadLibraryExW(dll.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        bool ok = module != nullptr;
        auto find = [&](auto& function, const char* name) {
            if (!ok) return;
            function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(
                reinterpret_cast<void*>(GetProcAddress(module, name)));
            ok = function != nullptr;
        };
        find(loaded.create, "mpv_create");
        find(loaded.initialize, "mpv_initialize");
        find(loaded.terminateDestroy, "mpv_terminate_destroy");
        find(loaded.setOptionString, "mpv_set_option_string");
        find(loaded.getProperty, "mpv_get_property");
        find(loaded.command, "mpv_command");
        find(loaded.waitEvent, "mpv_wait_event");
        find(loaded.renderCreate, "mpv_render_context_create");
        find(loaded.renderUpdate, "mpv_render_context_update");
        find(loaded.renderRender, "mpv_render_context_render");
        find(loaded.renderFree, "mpv_render_context_free");
        find(loaded.addStream, "mpv_stream_cb_add_ro");
        return ok ? &loaded : nullptr;
    }();
    return result;
}

/// mpv's reads, answered on the thread that owns Explorer's stream.
struct Bridge {
    enum class Op { None, Read, Seek };
    std::mutex lock;
    std::condition_variable changed;
    Op op = Op::None;
    char* buffer = nullptr;
    uint64_t count = 0;
    int64_t offset = 0;
    int64_t result = 0;
    bool answered = false;
    bool finished = false;   // the frame is taken (or mpv gave up)
    bool abandoned = false;  // past the deadline: every read now fails, so mpv stops
    int64_t length = 0;

    int64_t ask(Op what, char* to, uint64_t size, int64_t at) {
        std::unique_lock hold(lock);
        changed.wait(hold, [&] { return op == Op::None || abandoned; });
        if (abandoned) return -1;
        op = what, buffer = to, count = size, offset = at, answered = false;
        changed.notify_all();
        changed.wait(hold, [&] { return answered || abandoned; });
        const int64_t value = answered ? result : -1;
        op = Op::None;
        changed.notify_all();
        return value;
    }

    /// On the stream's own thread, until the work is finished or the deadline passes.
    void serve(IStream* stream, std::chrono::steady_clock::time_point deadline) {
        std::unique_lock hold(lock);
        while (!finished) {
            if (!changed.wait_until(hold, deadline, [&] { return finished || (op != Op::None && !answered); })) {
                abandoned = true;
                changed.notify_all();
                changed.wait(hold, [&] { return finished; });
                return;
            }
            if (finished) break;
            LARGE_INTEGER at;
            at.QuadPart = offset;
            ULARGE_INTEGER now{};
            if (op == Op::Seek) {
                result = SUCCEEDED(stream->Seek(at, STREAM_SEEK_SET, &now)) ? static_cast<int64_t>(now.QuadPart) : -1;
            } else {
                ULONG read = 0;
                const ULONG want = static_cast<ULONG>(std::min<uint64_t>(count, 1u << 20));
                result = SUCCEEDED(stream->Read(buffer, want, &read)) ? read : -1;
            }
            answered = true;
            changed.notify_all();
        }
    }

    void finish() {
        std::lock_guard hold(lock);
        finished = true;
        changed.notify_all();
    }
};

int64_t readStream(void* cookie, char* buffer, uint64_t size) {
    return static_cast<Bridge*>(cookie)->ask(Bridge::Op::Read, buffer, size, 0);
}
int64_t seekStream(void* cookie, int64_t offset) {
    const int64_t at = static_cast<Bridge*>(cookie)->ask(Bridge::Op::Seek, nullptr, 0, offset);
    return at < 0 ? MPV_ERROR_GENERIC : at;
}
int64_t streamSize(void* cookie) { return static_cast<Bridge*>(cookie)->length; }
void closeStream(void*) {}

int openStream(void* userData, char*, StreamCallbacks* info) {
    *info = {userData, readStream, seekStream, streamSize, closeStream, nullptr};
    return 0;
}

bool waitFor(const Api* mpv, mpv_handle* handle, mpv_event_id wanted, std::chrono::steady_clock::time_point deadline) {
    while (true) {
        const double left = std::chrono::duration<double>(deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) return false;
        const mpv_event* event = mpv->waitEvent(handle, left);
        if (event->event_id == wanted) return true;
        if (event->event_id == MPV_EVENT_END_FILE || event->event_id == MPV_EVENT_SHUTDOWN) return false;
    }
}

/// On a thread of its own: open the video through the bridge, take the frame, draw it into pixels.
bool takeFrame(const Api* mpv, Bridge* bridge, UINT side, std::vector<uint8_t>& pixels, int& width, int& height, int* seconds, SIZE* dimensions,
               std::chrono::steady_clock::time_point deadline) {
    mpv_handle* handle = mpv->create();
    if (!handle) return false;
    const std::pair<const char*, const char*> options[] = {
        {"vo", "libmpv"}, {"aid", "no"}, {"sid", "no"}, {"pause", "yes"}, {"idle", "yes"}, {"keep-open", "yes"},
        {"hwdec", "auto-copy"}, {"hwdec-codecs", "hevc,av1,vp9"}, {"vd-lavc-fast", "yes"}, {"cache", "no"},
        {"demuxer-max-bytes", "8MiB"}, {"load-scripts", "no"}, {"ytdl", "no"}, {"terminal", "no"}, {"config", "no"},
        {"osd-level", "0"}};
    for (const auto& [name, value] : options) mpv->setOptionString(handle, name, value);
    mpv_render_context* context = nullptr;
    mpv_render_param create[] = {{MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(MPV_RENDER_API_TYPE_SW)},
                                 {MPV_RENDER_PARAM_INVALID, nullptr}};
    bool ok = mpv->initialize(handle) >= 0 && mpv->addStream(handle, "glance", bridge, openStream) >= 0 &&
              mpv->renderCreate(&context, handle, create) >= 0;
    if (ok) {
        const char* load[] = {"loadfile", "glance://video", nullptr};
        mpv->command(handle, load);
        ok = waitFor(mpv, handle, MPV_EVENT_FILE_LOADED, deadline);
    }
    if (ok) {
        // The picture's shape from the file itself: mpv only knows its own once a frame is decoded.
        double duration = 0, w = 0, h = 0, par = 1, rotation = 0;
        mpv->getProperty(handle, "duration", MPV_FORMAT_DOUBLE, &duration);
        mpv->getProperty(handle, "current-tracks/video/demux-w", MPV_FORMAT_DOUBLE, &w);
        mpv->getProperty(handle, "current-tracks/video/demux-h", MPV_FORMAT_DOUBLE, &h);
        mpv->getProperty(handle, "current-tracks/video/demux-par", MPV_FORMAT_DOUBLE, &par);
        mpv->getProperty(handle, "current-tracks/video/demux-rotation", MPV_FORMAT_DOUBLE, &rotation);
        if (seconds && duration > 0 && duration < INT_MAX) *seconds = int(std::round(duration));
        if (par > 0) w *= par;
        if (std::lround(rotation) % 180 == 90) std::swap(w, h);  // phones filming upright
        ok = w > 0 && h > 0 && w <= INT_MAX && h <= INT_MAX;
        if (ok && dimensions) *dimensions = {std::lround(w), std::lround(h)};
        if (ok && side) {
            const double scale = std::min(1.0, std::min<double>(side, 1920) / std::max(w, h));
            width = std::max(1, static_cast<int>(std::lround(w * scale)));
            height = std::max(1, static_cast<int>(std::lround(h * scale)));
            // A tenth of the way in, past any fade from black; the nearest keyframe is quick.
            if (duration > 1) {
                char at[32];
                snprintf(at, sizeof(at), "%.3f", duration / 10);
                const char* seek[] = {"seek", at, "absolute+keyframes", nullptr};
                mpv->command(handle, seek);
            }
            int size[2] = {width, height};
            size_t stride = size_t(width) * 4;
            pixels.assign(stride * height, 0);
            mpv_render_param params[] = {{MPV_RENDER_PARAM_SW_SIZE, size},
                                         {MPV_RENDER_PARAM_SW_FORMAT, const_cast<char*>("bgr0")},
                                         {MPV_RENDER_PARAM_SW_STRIDE, &stride},
                                         {MPV_RENDER_PARAM_SW_POINTER, pixels.data()},
                                         {MPV_RENDER_PARAM_INVALID, nullptr}};
            // Draw each new frame until mpv says the seek is over: that one is the frame wanted.
            bool drawn = false;
            ok = false;
            while (std::chrono::steady_clock::now() < deadline) {
                if (mpv->renderUpdate(context) & MPV_RENDER_UPDATE_FRAME) {
                    mpv->renderRender(context, params);
                    drawn = true;
                }
                int seeking = 1;
                mpv->getProperty(handle, "seeking", MPV_FORMAT_FLAG, &seeking);
                if (drawn && !seeking) {
                    ok = true;
                    break;
                }
                Sleep(2);
            }
        }
    }
    if (context) mpv->renderFree(context);
    mpv->terminateDestroy(handle);
    return ok;
}

// One video at a time: each mpv holds a decoder and its buffers, and Explorer may ask for dozens.
std::mutex g_one;

}  // namespace

HRESULT videoThumbnail(HMODULE self, IStream* stream, UINT side, HBITMAP* result, int* seconds, SIZE* dimensions) {
    std::lock_guard one(g_one);
    const Api* mpv = api(self);
    if (!mpv) return E_FAIL;
    STATSTG stat{};
    if (FAILED(stream->Stat(&stat, STATFLAG_NONAME))) return E_FAIL;
    LARGE_INTEGER start{};
    stream->Seek(start, STREAM_SEEK_SET, nullptr);

    Bridge bridge;
    bridge.length = static_cast<int64_t>(stat.cbSize.QuadPart);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    std::vector<uint8_t> pixels;
    int width = 0, height = 0;
    bool ok = false;
    std::thread worker([&] {
        ok = takeFrame(mpv, &bridge, side, pixels, width, height, seconds, dimensions, deadline);
        bridge.finish();
    });
    bridge.serve(stream, deadline + std::chrono::seconds(1));
    worker.join();
    if (!ok) return E_FAIL;
    if (!side) return S_OK;

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;  // top-down, as mpv draws
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap || !bits) {
        if (bitmap) DeleteObject(bitmap);
        return E_OUTOFMEMORY;
    }
    std::memcpy(bits, pixels.data(), pixels.size());
    *result = bitmap;
    return S_OK;
}
