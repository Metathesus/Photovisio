#pragma once
#include <windows.h>
inline bool french = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH;
inline const wchar_t *tr(const wchar_t *fr, const wchar_t *en) {
    return french ? fr : en;
}
