#pragma once
#include "Viewer.h"

// Shared contracts for the viewer window, navigation, editing and renderer.
namespace viewer_detail {
inline constexpr UINT WM_APP_DECODED = WM_APP + 1;
inline constexpr UINT WM_APP_FOLDER = WM_APP + 2;
inline constexpr UINT WM_APP_GPU_READY = WM_APP + 3;
inline constexpr UINT WM_APP_ANIMATION = WM_APP + 4;
inline constexpr UINT WM_APP_VIDEO = WM_APP + 5;
inline constexpr UINT WM_APP_VIDEO_PREVIEW = WM_APP + 6;
inline constexpr UINT WM_APP_DISPLAYS = WM_APP + 7;
inline constexpr UINT_PTR kVideoPlayTimer = 6;  // a video starts once you've stopped on it
inline constexpr UINT_PTR kVideoTickTimer = 7;  // the controls' clock
inline constexpr UINT kVideoPlayDelayMs = 300;
inline constexpr UINT_PTR kNoticeTimer = 8;  // the note at the top goes after a few seconds
inline constexpr UINT kNoticeMs = 3000;
inline constexpr UINT_PTR kAnimationTimer = 4;
inline constexpr UINT_PTR kIdleTimer = 5;
inline constexpr UINT kIdleDelayMs = 1000;
inline constexpr size_t kAnimationBudget = size_t(512) << 20;  // longer/larger GIFs just show their first frame
inline constexpr UINT_PTR kSlideshowTimer = 1;
inline constexpr UINT_PTR kHoldTimer = 2;
inline constexpr UINT_PTR kBusyTimer = 3;
inline constexpr UINT kHoldDelayMs = 200;
inline constexpr UINT kBusyDelayMs = 150;
inline constexpr UINT kEditedMarker = 0xFFFFFFFF;  // DecodeRequest::longSide of a cropped picture's cache key

struct FolderResult {
    std::wstring selected;  // empty: a folder was opened, show its first image
    std::vector<FileEntry> files;
    unsigned albumGeneration = 0;
};

struct AnimationResult {
    unsigned generation;
    std::wstring path;
    std::shared_ptr<Animation> animation;
};

inline D2D1_MATRIX_3X2_F matrix(float m11, float m12, float m21, float m22, float dx = 0, float dy = 0) {
    D2D1_MATRIX_3X2_F m;
    m._11 = m11;
    m._12 = m12;
    m._21 = m21;
    m._22 = m22;
    m._31 = dx;
    m._32 = dy;
    return m;
}

inline D2D1_MATRIX_3X2_F identity() { return matrix(1, 0, 0, 1); }

inline std::wstring fileName(const std::wstring& path) {
    size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}
} // namespace viewer_detail
