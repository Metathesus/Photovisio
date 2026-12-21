#pragma once

#include <windows.h>
#include <objidl.h>

/// A frame of the video in `stream`, `side` pixels at most on its longer edge (mpv, beside `self`).
HRESULT videoThumbnail(HMODULE self, IStream* stream, UINT side, HBITMAP* result, int* seconds = nullptr, SIZE* dimensions = nullptr);
