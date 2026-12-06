#pragma once

#include "PluginSettings.h"

#include <cstdint>

namespace sc3k::hud
{

struct AdaptiveHudMetrics
{
    int32_t fontSize = 16;
    int8_t gutterX = 10;
    int8_t gutterY = 4;
    int32_t marginPx = 10;
    int32_t rightToolbarClearancePx = 116;
    int32_t bottomBarClearancePx = 58;
    int32_t maxCardWidthPx = 1000;
};

struct HudRect
{
    int32_t x = 0;
    int32_t y = 0;
    int32_t width = 0;
    int32_t height = 0;
};

class HudLayout
{
public:
    // Computes resolution-adaptive typography, padding, and safe viewport bounds.
    // `userFontSize == 0` selects automatic scaling from screenH; otherwise clamps to [10, 36].
    static AdaptiveHudMetrics ComputeMetrics(int32_t screenW, int32_t screenH, int userFontSize);

    // Places a HUD card of size (cardW, cardH) inside the safe city viewport without clipping
    // off any screen edge or colliding with SC3K's right vertical toolbar or bottom status bar.
    static HudRect ComputeCardRect(
        int32_t screenW,
        int32_t screenH,
        int32_t cardW,
        int32_t cardH,
        HudPosition pos,
        const AdaptiveHudMetrics& metrics,
        int offsetX = 0,
        int offsetY = 0);
};

} // namespace sc3k::hud
