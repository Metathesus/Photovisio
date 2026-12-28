// Check the actual DLL with a generated video, silent audio track and timed subtitles.
#include "../../Sources/CMpv/include/mpv/client.h"
#include <windows.h>
#include <cstdio>
#include <string>

bool checkVideoTracks(const std::wstring &path) {
    wchar_t exe[32768];
    auto n = GetModuleFileNameW(nullptr, exe, 32768);
    if (!n || n >= 32768) return false;
    std::wstring dll(exe, n);
    dll.resize(dll.find_last_of(L'\\') + 1);
    dll += L"libmpv-2.dll";
    HMODULE module = LoadLibraryExW(dll.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!module) return false;
    const auto test = [&]() -> bool {
#define LOAD(name) auto name = reinterpret_cast<decltype(&::name)>(GetProcAddress(module, #name)); if (!name) return false
        LOAD(mpv_create);
        LOAD(mpv_initialize);
        LOAD(mpv_terminate_destroy);
        LOAD(mpv_set_option_string);
        LOAD(mpv_command);
        LOAD(mpv_wait_event);
        LOAD(mpv_get_property_string);
        LOAD(mpv_free);
#undef LOAD
        auto handle = mpv_create();
        if (!handle) return false;
        const auto run = [&]() -> bool {
            for (auto option : {"config=no", "load-scripts=no", "terminal=no", "vo=null", "ao=null",
                                "hwdec=no", "pause=yes", "sid=1", "sub-auto=no", "start=0.25"}) {
                std::string pair(option);
                auto eq = pair.find('=');
                if (mpv_set_option_string(handle, pair.substr(0, eq).c_str(), option + eq + 1) < 0) return false;
            }
            if (mpv_initialize(handle) < 0) return false;
            auto size = WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1, nullptr, 0, nullptr, nullptr);
            std::string file(size, '\0');
            if (!WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1, file.data(), size, nullptr, nullptr)) return false;
            const char *args[] = {"loadfile", file.c_str(), nullptr};
            if (mpv_command(handle, args) < 0) return false;
            auto read = [&](const char *key) {
                auto value = mpv_get_property_string(handle, key);
                std::string result = value ? value : "";
                mpv_free(value);
                return result;
            };
            const auto deadline = GetTickCount64() + 15000;
            while (GetTickCount64() < deadline) {
                auto event = mpv_wait_event(handle, 0.1)->event_id;
                if (event == MPV_EVENT_END_FILE || event == MPV_EVENT_SHUTDOWN) break;
                if (event != MPV_EVENT_PLAYBACK_RESTART) continue;
                auto video = read("video-format"), audio = read("audio-codec-name"), text = read("sub-text");
                printf("Video: %s (%sx%s), audio: %s, subtitle: %s\n", video.c_str(), read("width").c_str(),
                       read("height").c_str(), audio.c_str(), text.c_str());
                return !video.empty() && !audio.empty() && text == "Photovisio";
            }
            return false;
        };
        bool ok = run();
        mpv_terminate_destroy(handle);
        return ok;
    };
    bool ok = test();
    FreeLibrary(module);
    return ok;
}
