#pragma once
#include "Language.h"
#include "Version.h"
#include <string>

inline void showPhotovisioAbout(HWND owner) {
    std::wstring text = L"Photovisio " PHOTOVISIO_VERSION_TEXT L"\n";
    text += tr(L"Glance 0.6.34 © 2026 wards999, simon et contributeurs\n"
               L"Adaptation Windows © 2026 Metathesus et contributeurs (19–22 décembre 2026)\n\n"
               L"Vous pouvez copier, modifier et redistribuer ce logiciel selon la GNU GPL v3.\n"
               L"Aucune garantie. Consultez LICENSE.txt et THIRD-PARTY-NOTICES.md.\n"
               L"Vidéo en option avec libmpv et FFmpeg.\n\n",
               L"Glance 0.6.34 © 2026 wards999, simon and contributors\n"
               L"Windows adaptation © 2026 Metathesus and contributors (19–22 December 2026)\n\n"
               L"You may copy, modify and redistribute this software under the GNU GPL v3.\n"
               L"No warranty. See LICENSE.txt and THIRD-PARTY-NOTICES.md.\n"
               L"Optional video playback with libmpv and FFmpeg.\n\n");
    text += L"https://github.com/Metathesus/Photovisio\nhttps://github.com/wards999/Glance";
    MSGBOXPARAMSW box{sizeof(box)};
    box.hwndOwner = owner;
    box.hInstance = GetModuleHandleW(nullptr);
    box.lpszText = text.c_str();
    box.lpszCaption = tr(L"À propos de Photovisio", L"About Photovisio");
    box.dwStyle = MB_OK | MB_USERICON;
    box.lpszIcon = MAKEINTRESOURCEW(1);
    MessageBoxIndirectW(&box);
}
