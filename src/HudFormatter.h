#pragma once

#include "AlertEngine.h"
#include "CitySnapshot.h"
#include "PluginSettings.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace sc3k::hud
{

// Pure ASCII formatting helpers compatible with SC3K's bitmap FixedSerif font.
class HudFormatter
{
public:
    static std::string FormatIntWithCommas(int64_t value);
    static std::string FormatSignedInt(int64_t value);
    static std::string FormatCurrency(int64_t value, bool alwaysSign = false);
    static std::string FormatSpeedTag(int32_t gameSpeed, bool paused, bool disasterActive);
    static std::string FormatViewTag(int32_t viewId);

    // Produces 0 (Off), 1 (Compact), 2 (Standard), or 4 (Detailed) HUD text lines.
    static std::vector<std::string> FormatHudLines(
        const CitySnapshot& snap,
        const AlertEvaluation& alerts,
        const PluginSettings& settings);

    // Computes pixel widths for a 3-segment R/I/C supply bar graph (fits within totalWidthPx).
    static std::array<float, 3> ComputeRciBarWidths(const CitySnapshot& snap, float totalWidthPx);

    // Produces a full multi-section City Diagnostics Report for Alt+J / HudReport dialog.
    static std::string FormatCityReport(
        const CitySnapshot& snap,
        const AlertEvaluation& alerts);
};

} // namespace sc3k::hud
