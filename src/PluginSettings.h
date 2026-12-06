#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace sc3k::hud
{

enum class HudMode
{
    Off,
    Compact,
    Standard,
    Detailed,
};

enum class HudPosition
{
    TopLeft,
    TopCenter,
    TopRight,
    BottomLeft,
    BottomCenter,
};

enum class LogLevel
{
    Off,
    Normal,
    Verbose,
};

struct PluginSettings
{
    // [general]
    bool enabled = true;
    HudMode mode = HudMode::Standard;
    HudPosition position = HudPosition::TopLeft;
    int fontSize = 0; // 0 = auto-scale to screen resolution; or 10-36 px
    int offsetX = 0;
    int offsetY = 0;
    bool draggable = false;
    bool showRciBar = false;
    bool showFps = true;
    bool hotkeysEnabled = true;
    int refreshIntervalMs = 500;
    LogLevel logLevel = LogLevel::Normal;

    // [alerts]
    bool tickerAlerts = true;
    int alertCooldownSec = 90;
    bool alertDeficit = true;
    bool alertStrikes = true;
    int alertCapThresholdPct = 95;
    int alertAbandonedThreshold = 25;
    int alertLandfillLowPct = 15;
    bool alertJailOvercrowded = true;
    bool alertAgingFacilities = true;

    bool Load(const std::filesystem::path& filePath);
    bool Save(const std::filesystem::path& filePath) const;

    static std::string ModeToString(HudMode mode);
    static bool ParseMode(std::string_view text, HudMode& outMode);
    static HudMode CycleNextMode(HudMode current);

    static std::string PositionToString(HudPosition pos);
    static bool ParsePosition(std::string_view text, HudPosition& outPos);
};

} // namespace sc3k::hud
