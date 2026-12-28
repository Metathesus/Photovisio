#include "Ui.h"
#include "../../common/Slideshow.h"
#include "Language.h"
#include <algorithm>
#include <list>
#include <dwmapi.h>
#include <uxtheme.h>

namespace Ui {
namespace {
constexpr COLORREF panel = RGB(32, 34, 39), field = RGB(43, 46, 53), ink = RGB(238, 240, 244);
struct Brushes {
    HBRUSH bg = CreateSolidBrush(panel), input = CreateSolidBrush(field), selected = CreateSolidBrush(RGB(36, 67, 92));
    ~Brushes() {
        DeleteObject(bg);
        DeleteObject(input);
        DeleteObject(selected);
    }
};
Brushes &brushes() {
    static Brushes b;
    return b;
}

struct Row {
    std::wstring label, shortcut;
    bool separator, submenu;
    int width = 0;
};
struct Popup {
    std::list<Row> rows;
    HFONT font;
    UINT dpi;
    int px(int n) const { return MulDiv(n, dpi, 96); }
    explicit Popup(HWND owner) : dpi(GetDpiForWindow(owner)) {
        NONCLIENTMETRICSW metrics{sizeof(metrics)};
        SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, dpi);
        font = CreateFontIndirectW(&metrics.lfMenuFont);
    }
    ~Popup() { DeleteObject(font); }
    void style(HMENU menu, HDC dc) {
        MENUINFO background{sizeof(background), MIM_BACKGROUND};
        background.hbrBack = brushes().bg;
        SetMenuInfo(menu, &background);
        for (int i = 0; i < GetMenuItemCount(menu); ++i) {
            MENUITEMINFOW item{sizeof(item)};
            item.fMask = MIIM_FTYPE | MIIM_SUBMENU | MIIM_STRING;
            if (!GetMenuItemInfoW(menu, i, TRUE, &item)) continue;
            if (item.hSubMenu) style(item.hSubMenu, dc);
            std::wstring text(item.cch + 1, 0);
            item.dwTypeData = text.data();
            ++item.cch;
            if (!GetMenuItemInfoW(menu, i, TRUE, &item)) continue;
            text.resize(item.cch);
            auto tab = text.find(L'\t');
            Row &row = rows.emplace_back(Row{text.substr(0, tab), tab == text.npos ? L"" : text.substr(tab + 1),
                                             bool(item.fType & MFT_SEPARATOR), item.hSubMenu != nullptr});
            RECT r{};
            DrawTextW(dc, row.label.c_str(), -1, &r, DT_CALCRECT | DT_SINGLELINE);
            row.width = r.right + px(42);
            if (!row.shortcut.empty()) {
                DrawTextW(dc, row.shortcut.c_str(), -1, &r, DT_CALCRECT | DT_SINGLELINE);
                row.width += r.right + px(20);
            }
            item.fMask = MIIM_FTYPE | MIIM_DATA;
            item.fType |= MFT_OWNERDRAW;
            item.dwItemData = reinterpret_cast<ULONG_PTR>(&row);
            SetMenuItemInfoW(menu, i, TRUE, &item);
        }
    }
};
thread_local Popup *active = nullptr;

INT_PTR CALLBACK timeProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    auto d = reinterpret_cast<Dialog *>(GetWindowLongPtrW(h, DWLP_USER));
    if (m == WM_INITDIALOG) {
        auto initial = reinterpret_cast<std::pair<Dialog, int> *>(lp);
        d = &initial->first;
        SetWindowLongPtrW(h, DWLP_USER, LONG_PTR(d));
        d->init(h);
        SetWindowTextW(h, tr(L"Diaporama", L"Slideshow"));
        d->label(401, tr(L"Durée par photo (1 à 300 secondes)", L"Time per photo (1 to 300 seconds)"));
        d->label(403, tr(L"Les vidéos sont lues jusqu’à la fin.", L"Videos play to the end."));
        d->label(IDCANCEL, tr(L"Annuler", L"Cancel"));
        SendDlgItemMessageW(h, 402, EM_SETLIMITTEXT, 3, 0);
        SetDlgItemInt(h, 402, initial->second, FALSE);
        return TRUE;
    }
    if (!d) return FALSE;
    if (m == WM_COMMAND) {
        if (LOWORD(wp) == IDCANCEL) EndDialog(h, 0);
        if (LOWORD(wp) == IDOK) {
            auto n = GetDlgItemInt(h, 402, nullptr, FALSE);
            if (n >= pv::minSeconds && n <= pv::maxSeconds)
                EndDialog(h, n);
            else {
                MessageBeep(MB_ICONWARNING);
                SetFocus(GetDlgItem(h, 402));
            }
        }
        return TRUE;
    }
    return d->colors(m, wp, lp);
}
} // namespace

int interval(HWND owner, int current) {
    std::pair<Dialog, int> params{{}, current};
    auto value = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(400), owner, timeProc, LPARAM(&params));
    return value > 0 ? int(value) : current;
}

bool dark() {
    HIGHCONTRASTW contrast{sizeof(contrast)};
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
        (contrast.dwFlags & HCF_HIGHCONTRASTON))
        return false;
    DWORD light = 1, bytes = sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &bytes);
    return !light;
}

// The caller destroys the transient menu immediately after tracking.
int popup(HWND owner, HMENU menu, int x, int y, UINT extra) {
    auto track = [&] { return TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | extra, x, y, 0, owner, nullptr); };
    if (!dark()) return track();
    Popup popup(owner);
    HDC dc = GetDC(owner);
    auto font = SelectObject(dc, popup.font);
    popup.style(menu, dc);
    SelectObject(dc, font);
    ReleaseDC(owner, dc);
    auto before = active;
    active = &popup;
    int result = track();
    active = before;
    return result;
}

bool menuMessage(UINT msg, LPARAM lp) {
    if (!active || (msg != WM_MEASUREITEM && msg != WM_DRAWITEM)) return false;
    auto &p = *active;
    if (msg == WM_MEASUREITEM) {
        auto m = reinterpret_cast<MEASUREITEMSTRUCT *>(lp);
        if (m->CtlType != ODT_MENU || !m->itemData) return false;
        auto &row = *reinterpret_cast<Row *>(m->itemData);
        m->itemWidth = row.width;
        m->itemHeight = p.px(row.separator ? 7 : 25);
        return true;
    }
    auto d = reinterpret_cast<DRAWITEMSTRUCT *>(lp);
    if (d->CtlType != ODT_MENU || !d->itemData) return false;
    auto &row = *reinterpret_cast<Row *>(d->itemData);
    HDC dc = d->hDC;
    RECT r = d->rcItem;
    int saved = SaveDC(dc);
    bool disabled = d->itemState & (ODS_GRAYED | ODS_DISABLED);
    FillRect(dc, &r, !disabled && (d->itemState & ODS_SELECTED) ? brushes().selected : brushes().bg);
    if (row.separator) {
        r.top = (r.top + r.bottom) / 2;
        r.bottom = r.top + 1;
        r.left += p.px(8);
        r.right -= p.px(8);
        FillRect(dc, &r, brushes().input);
    } else {
        SelectObject(dc, p.font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, disabled ? RGB(142, 147, 155) : ink);
        UINT format = DT_SINGLELINE | DT_VCENTER | DT_HIDEPREFIX;
        if (d->itemState & ODS_CHECKED) {
            RECT check{r.left, r.top, r.left + p.px(25), r.bottom};
            DrawTextW(dc, L"✓", 1, &check, format | DT_CENTER);
        }
        r.left += p.px(26);
        r.right -= p.px(12);
        DrawTextW(dc, row.label.c_str(), -1, &r, format | DT_END_ELLIPSIS);
        if (row.submenu) DrawTextW(dc, L"›", 1, &r, format | DT_RIGHT);
        if (!row.shortcut.empty()) {
            SetTextColor(dc, RGB(171, 179, 191));
            DrawTextW(dc, row.shortcut.c_str(), -1, &r, format | DT_RIGHT);
        }
    }
    RestoreDC(dc, saved);
    return true;
}

void Dialog::init(HWND hwnd) {
    h = hwnd;
    night = dark();
    if (!night) return;
    BOOL on = TRUE;
    DwmSetWindowAttribute(h, 20, &on, sizeof(on));
    EnumChildWindows(
        h,
        [](HWND child, LPARAM) -> BOOL {
            SetWindowTheme(child, L"DarkMode_Explorer", nullptr);
            return TRUE;
        },
        0);
}
INT_PTR Dialog::colors(UINT msg, WPARAM wp, LPARAM lp) const {
    if (!night ||
        (msg != WM_CTLCOLORDLG && msg != WM_CTLCOLORSTATIC && msg != WM_CTLCOLOREDIT && msg != WM_CTLCOLORLISTBOX))
        return FALSE;
    wchar_t cls[32]{};
    if (lp) GetClassNameW(HWND(lp), cls, 32);
    bool input = msg == WM_CTLCOLOREDIT || msg == WM_CTLCOLORLISTBOX || !_wcsicmp(cls, L"Edit");
    SetTextColor(HDC(wp), ink);
    SetBkColor(HDC(wp), input ? field : panel);
    return INT_PTR(input ? brushes().input : brushes().bg);
}
std::wstring Dialog::text(int id) const {
    auto ctrl = GetDlgItem(h, id);
    std::wstring value(GetWindowTextLengthW(ctrl) + 1, 0);
    value.resize(GetWindowTextW(ctrl, value.data(), int(value.size())));
    return value;
}
} // namespace Ui
