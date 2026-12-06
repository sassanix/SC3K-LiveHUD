#include "HudLayout.h"

#include <algorithm>

namespace sc3k::hud
{

AdaptiveHudMetrics HudLayout::ComputeMetrics(int32_t screenW, int32_t screenH, int userFontSize)
{
    const int32_t w = std::max<int32_t>(640, screenW);
    const int32_t h = std::max<int32_t>(480, screenH);

    AdaptiveHudMetrics m;

    // Auto-scale typography and spacing to remain crisp and legible across 800x600 -> 1080p -> 3440x1440 -> 4K.
    if (h < 720)
    {
        m.fontSize = 12;
        m.gutterX = 6;
        m.gutterY = 3;
        m.marginPx = 6;
    }
    else if (h < 900)
    {
        m.fontSize = 14;
        m.gutterX = 8;
        m.gutterY = 3;
        m.marginPx = 8;
    }
    else if (h < 1200)
    {
        m.fontSize = 16;
        m.gutterX = 10;
        m.gutterY = 4;
        m.marginPx = 10;
    }
    else if (h < 1800)
    {
        // 1440p / 3440x1440 ultrawide
        m.fontSize = 20;
        m.gutterX = 12;
        m.gutterY = 5;
        m.marginPx = 12;
    }
    else
    {
        // 4K / 2160p+
        m.fontSize = 26;
        m.gutterX = 16;
        m.gutterY = 6;
        m.marginPx = 16;
    }

    if (userFontSize > 0)
    {
        m.fontSize = std::clamp(userFontSize, 10, 36);
        m.gutterX = static_cast<int8_t>(std::clamp(m.fontSize / 2, 5, 18));
        m.gutterY = static_cast<int8_t>(std::clamp(m.fontSize / 4, 2, 8));
    }

    // SC3K's fixed-pixel UI chrome sits on the RIGHT (~108px toolbar) and BOTTOM (~52px ticker/cash bar).
    m.rightToolbarClearancePx = 116;
    m.bottomBarClearancePx = 58;

    const int32_t availW = w - m.rightToolbarClearancePx - (2 * m.marginPx);
    m.maxCardWidthPx = std::max<int32_t>(320, availW);
    return m;
}

HudRect HudLayout::ComputeCardRect(
    int32_t screenW,
    int32_t screenH,
    int32_t cardW,
    int32_t cardH,
    HudPosition pos,
    const AdaptiveHudMetrics& metrics,
    int offsetX,
    int offsetY)
{
    const int32_t w = std::max<int32_t>(640, screenW);
    const int32_t h = std::max<int32_t>(480, screenH);

    const int32_t safeLeft = metrics.marginPx;
    const int32_t safeRight = std::max<int32_t>(safeLeft + 320, w - metrics.rightToolbarClearancePx - metrics.marginPx);
    const int32_t safeTop = metrics.marginPx;
    const int32_t safeBottom = std::max<int32_t>(safeTop + 60, h - metrics.bottomBarClearancePx - metrics.marginPx);

    const int32_t clampedW = std::clamp(cardW, 1, safeRight - safeLeft);
    const int32_t clampedH = std::clamp(cardH, 1, safeBottom - safeTop);

    int32_t x = safeLeft;
    int32_t y = safeTop;

    switch (pos)
    {
    case HudPosition::TopLeft:
        x = safeLeft;
        y = safeTop;
        break;

    case HudPosition::TopCenter:
        x = safeLeft + ((safeRight - safeLeft) - clampedW) / 2;
        y = safeTop;
        break;

    case HudPosition::TopRight:
        x = safeRight - clampedW;
        y = safeTop;
        break;

    case HudPosition::BottomLeft:
        x = safeLeft;
        y = safeBottom - clampedH;
        break;

    case HudPosition::BottomCenter:
        x = safeLeft + ((safeRight - safeLeft) - clampedW) / 2;
        y = safeBottom - clampedH;
        break;
    }

    x += offsetX;
    y += offsetY;

    // Final hard clamp so the HUD card can NEVER clip off any edge or collide with SC3K's chrome.
    x = std::clamp(x, safeLeft, std::max(safeLeft, safeRight - clampedW));
    y = std::clamp(y, safeTop, std::max(safeTop, safeBottom - clampedH));

    return { x, y, clampedW, clampedH };
}

} // namespace sc3k::hud
