#pragma once
#include <windows.h>
#include <d2d1.h>
#include <algorithm>

// Client coordinates shared by the photo surface and the video overlay.
struct MediaBar {
    static constexpr int height = 40;
    static constexpr int reveal = 8;
    RECT bounds;
    int button, edge;

    bool multiple;
    MediaBar(int w, int h, UINT dpi, bool multi = false)
        : bounds{0, std::max(0, h - MulDiv(height, dpi, 96)), w, h},
          button(std::max(1, std::min(MulDiv(36, dpi, 96), w / (multi ? 14 : 13)))),
          edge(std::min(button / 4, MulDiv(6, dpi, 96))), multiple(multi) {
    }
    RECT slot(int i) const {
        int x = i < 0 ? bounds.right - edge + i * button : edge + i * button;
        return {x, bounds.top, x + button, bounds.bottom};
    }
    RECT displayButton() const { return multiple ? slot(-3) : RECT{}; }
    RECT photo(int i) const {
        if (i < 3)
            return slot(i);
        if (i == 12)
            return displayButton();
        if (i >= 10)
            return slot(i - 12);
        // Keep the seven photo-only tools centred in the remaining space.
        int x = (slot(2).right + slot(multiple ? -3 : -2).left - 7 * button) / 2 + (i - 3) * button;
        return {x, bounds.top, x + button, bounds.bottom};
    }
    static void displays(ID2D1RenderTarget *target, D2D1_RECT_F r, ID2D1SolidColorBrush *ink) {
        float x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2;
        float u = std::min((r.right - r.left) / 34, (r.bottom - r.top) / 40);
        auto p = [&](float dx, float dy) { return D2D1::Point2F(x + dx * u, y + dy * u); };
        auto line = [&](float a, float b, float c, float d) {
            target->DrawLine(p(a, b), p(c, d), ink, 1.45f * u);
        };
        line(-4, -3, -4, -8);
        line(-4, -8, 10, -8);
        line(10, -8, 10, 2);
        line(10, 2, 4, 2);
        target->DrawRectangle(D2D1::RectF(x - 10*u, y - 3*u, x + 4*u, y + 6*u), ink, 1.45f*u);
        line(-3, 6, -3, 9);
        line(-7, 9, 1, 9);
    }
    static void screen(ID2D1RenderTarget *target, D2D1_RECT_F r, ID2D1SolidColorBrush *ink, bool active) {
        const auto color = ink->GetColor();
        if (active)
            ink->SetColor(D2D1::ColorF(0x54C4FF));
        float x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2;
        float unit = std::min((r.right - r.left) / 34, (r.bottom - r.top) / 40);
        auto p = [&](float dx, float dy) { return D2D1::Point2F(x + dx * unit, y + dy * unit); };
        auto line = [&](float a, float b, float c, float d) {
            target->DrawLine(p(a, b), p(c, d), ink, 1.45f * unit);
        };
        target->DrawRectangle(D2D1::RectF(x - 8 * unit, y - 7 * unit, x + 8 * unit, y + 4 * unit), ink, 1.45f * unit);
        line(-2, -4, -2, 1);
        line(-2, -4, 2, -1.5f);
        line(-2, 1, 2, -1.5f);
        line(0, 4, 0, 6);
        line(0, 6, -5, 9);
        line(0, 6, 5, 9);
        ink->SetColor(color);
    }
};
