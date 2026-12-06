#include "PluginSettings.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>

namespace sc3k::hud
{

namespace
{

std::string Trim(std::string_view sv)
{
    const size_t first = sv.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos)
    {
        return {};
    }
    const size_t last = sv.find_last_not_of(" \t\r\n");
    return std::string(sv.substr(first, last - first + 1));
}

std::string ToLower(std::string_view sv)
{
    std::string out(sv);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return out;
}

std::string StripInlineComment(std::string_view sv)
{
    for (size_t i = 0; i < sv.size(); ++i)
    {
        if ((sv[i] == '#' || sv[i] == ';') && (i == 0 || sv[i - 1] == ' ' || sv[i - 1] == '\t'))
        {
            return Trim(sv.substr(0, i));
        }
    }
    return Trim(sv);
}

bool ParseBool(std::string_view val, bool fallback)
{
    const std::string lower = ToLower(Trim(val));
    if (lower == "1" || lower == "true" || lower == "yes" || lower == "on") return true;
    if (lower == "0" || lower == "false" || lower == "no" || lower == "off") return false;
    return fallback;
}

int ParseInt(std::string_view val, int fallback, int minVal, int maxVal)
{
    const std::string s = Trim(val);
    if (s.empty()) return fallback;
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 10);
    if (end != s.c_str() + s.size()) return fallback;
    return std::clamp(static_cast<int>(v), minVal, maxVal);
}

const char* BoolStr(bool v) { return v ? "true" : "false"; }

const char* LogLevelToString(LogLevel l)
{
    switch (l)
    {
    case LogLevel::Off: return "off";
    case LogLevel::Verbose: return "verbose";
    case LogLevel::Normal:
    default: return "normal";
    }
}

LogLevel ParseLogLevel(std::string_view s)
{
    const std::string lower = ToLower(Trim(s));
    if (lower == "off" || lower == "none" || lower == "0") return LogLevel::Off;
    if (lower == "verbose" || lower == "debug" || lower == "2") return LogLevel::Verbose;
    return LogLevel::Normal;
}

} // namespace

std::string PluginSettings::ModeToString(HudMode mode)
{
    switch (mode)
    {
    case HudMode::Off: return "off";
    case HudMode::Compact: return "compact";
    case HudMode::Standard: return "standard";
    case HudMode::Detailed: return "detailed";
    default: return "standard";
    }
}

bool PluginSettings::ParseMode(std::string_view text, HudMode& outMode)
{
    const std::string lower = ToLower(Trim(text));
    if (lower == "off" || lower == "hide" || lower == "hidden" || lower == "none" || lower == "0")
    {
        outMode = HudMode::Off;
        return true;
    }
    if (lower == "compact" || lower == "mini" || lower == "1")
    {
        outMode = HudMode::Compact;
        return true;
    }
    if (lower == "standard" || lower == "normal" || lower == "default" || lower == "2")
    {
        outMode = HudMode::Standard;
        return true;
    }
    if (lower == "detailed" || lower == "full" || lower == "dashboard" || lower == "4")
    {
        outMode = HudMode::Detailed;
        return true;
    }
    return false;
}

HudMode PluginSettings::CycleNextMode(HudMode current)
{
    switch (current)
    {
    case HudMode::Standard: return HudMode::Detailed;
    case HudMode::Detailed: return HudMode::Compact;
    case HudMode::Compact:  return HudMode::Off;
    case HudMode::Off:
    default:                return HudMode::Standard;
    }
}

std::string PluginSettings::PositionToString(HudPosition pos)
{
    switch (pos)
    {
    case HudPosition::TopLeft:      return "top_left";
    case HudPosition::TopCenter:    return "top_center";
    case HudPosition::TopRight:     return "top_right";
    case HudPosition::BottomLeft:   return "bottom_left";
    case HudPosition::BottomCenter: return "bottom_center";
    default:                        return "top_left";
    }
}

bool PluginSettings::ParsePosition(std::string_view text, HudPosition& outPos)
{
    std::string lower = ToLower(Trim(text));
    std::replace(lower.begin(), lower.end(), '-', '_');
    if (lower == "top_left" || lower == "topleft" || lower == "top" || lower == "tl")
    {
        outPos = HudPosition::TopLeft;
        return true;
    }
    if (lower == "top_center" || lower == "topcenter" || lower == "tc" || lower == "center")
    {
        outPos = HudPosition::TopCenter;
        return true;
    }
    if (lower == "top_right" || lower == "topright" || lower == "tr")
    {
        outPos = HudPosition::TopRight;
        return true;
    }
    if (lower == "bottom_left" || lower == "bottomleft" || lower == "bottom" || lower == "bl")
    {
        outPos = HudPosition::BottomLeft;
        return true;
    }
    if (lower == "bottom_center" || lower == "bottomcenter" || lower == "bc")
    {
        outPos = HudPosition::BottomCenter;
        return true;
    }
    return false;
}

bool PluginSettings::Load(const std::filesystem::path& filePath)
{
    std::ifstream in(filePath);
    if (!in.is_open())
    {
        return false;
    }

    std::string section;
    std::string line;
    while (std::getline(in, line))
    {
        if (line.size() >= 3 &&
            static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB &&
            static_cast<unsigned char>(line[2]) == 0xBF)
        {
            line.erase(0, 3);
        }

        const std::string trimmed = Trim(line);
        if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';')
        {
            continue;
        }
        if (trimmed.front() == '[' && trimmed.back() == ']')
        {
            section = ToLower(Trim(trimmed.substr(1, trimmed.size() - 2)));
            continue;
        }

        const size_t eq = trimmed.find('=');
        if (eq == std::string::npos)
        {
            continue;
        }

        const std::string key = ToLower(Trim(trimmed.substr(0, eq)));
        const std::string val = StripInlineComment(trimmed.substr(eq + 1));

        if (section == "general")
        {
            if (key == "enabled") { enabled = ParseBool(val, enabled); }
            else if (key == "mode") { HudMode m = mode; if (ParseMode(val, m)) mode = m; }
            else if (key == "position") { HudPosition p = position; if (ParsePosition(val, p)) position = p; }
            else if (key == "font_size")
            {
                if (ToLower(Trim(val)) == "auto")
                {
                    fontSize = 0;
                }
                else
                {
                    const int parsed = ParseInt(val, fontSize, 0, 36);
                    fontSize = (parsed > 0 && parsed < 10) ? 10 : parsed;
                }
            }
            else if (key == "offset_x") { offsetX = ParseInt(val, offsetX, -2000, 2000); }
            else if (key == "offset_y") { offsetY = ParseInt(val, offsetY, -2000, 2000); }
            else if (key == "draggable") { draggable = ParseBool(val, draggable); }
            else if (key == "show_rci_bar") { showRciBar = ParseBool(val, showRciBar); }
            else if (key == "show_fps") { showFps = ParseBool(val, showFps); }
            else if (key == "hotkeys_enabled") { hotkeysEnabled = ParseBool(val, hotkeysEnabled); }
            else if (key == "refresh_interval_ms") { refreshIntervalMs = ParseInt(val, refreshIntervalMs, 250, 5000); }
            else if (key == "log_level") { logLevel = ParseLogLevel(val); }
        }
        else if (section == "alerts")
        {
            if (key == "ticker_alerts") { tickerAlerts = ParseBool(val, tickerAlerts); }
            else if (key == "alert_cooldown_sec") { alertCooldownSec = ParseInt(val, alertCooldownSec, 10, 600); }
            else if (key == "alert_deficit") { alertDeficit = ParseBool(val, alertDeficit); }
            else if (key == "alert_strikes") { alertStrikes = ParseBool(val, alertStrikes); }
            else if (key == "alert_cap_threshold_pct") { alertCapThresholdPct = ParseInt(val, alertCapThresholdPct, 0, 100); }
            else if (key == "alert_abandoned_threshold") { alertAbandonedThreshold = ParseInt(val, alertAbandonedThreshold, 0, 100000); }
            else if (key == "alert_landfill_low_pct") { alertLandfillLowPct = ParseInt(val, alertLandfillLowPct, 0, 100); }
            else if (key == "alert_jail_overcrowded") { alertJailOvercrowded = ParseBool(val, alertJailOvercrowded); }
            else if (key == "alert_aging_facilities") { alertAgingFacilities = ParseBool(val, alertAgingFacilities); }
        }
    }

    return true;
}

bool PluginSettings::Save(const std::filesystem::path& filePath) const
{
    std::error_code ec;
    if (filePath.has_parent_path())
    {
        std::filesystem::create_directories(filePath.parent_path(), ec);
    }

    std::ofstream out(filePath, std::ios::trunc);
    if (!out.is_open())
    {
        return false;
    }

    out << "# SC3K-LiveHUD Configuration\n"
        << "# Edit this file or use Ctrl+Alt+Shift+C in-game commands (HudHelp).\n\n"
        << "[general]\n"
        << "enabled = " << BoolStr(enabled) << "\n"
        << "mode = " << ModeToString(mode) << "\n"
        << "position = " << PositionToString(position) << "\n"
        << "font_size = " << (fontSize == 0 ? std::string("auto") : std::to_string(fontSize)) << "\n"
        << "offset_x = " << offsetX << "\n"
        << "offset_y = " << offsetY << "\n"
        << "draggable = " << BoolStr(draggable) << "\n"
        << "show_rci_bar = " << BoolStr(showRciBar) << "\n"
        << "show_fps = " << BoolStr(showFps) << "\n"
        << "hotkeys_enabled = " << BoolStr(hotkeysEnabled) << "\n"
        << "refresh_interval_ms = " << refreshIntervalMs << "\n"
        << "log_level = " << LogLevelToString(logLevel) << "\n\n"
        << "[alerts]\n"
        << "ticker_alerts = " << BoolStr(tickerAlerts) << "\n"
        << "alert_cooldown_sec = " << alertCooldownSec << "\n"
        << "alert_deficit = " << BoolStr(alertDeficit) << "\n"
        << "alert_strikes = " << BoolStr(alertStrikes) << "\n"
        << "alert_cap_threshold_pct = " << alertCapThresholdPct << "\n"
        << "alert_abandoned_threshold = " << alertAbandonedThreshold << "\n"
        << "alert_landfill_low_pct = " << alertLandfillLowPct << "\n"
        << "alert_jail_overcrowded = " << BoolStr(alertJailOvercrowded) << "\n"
        << "alert_aging_facilities = " << BoolStr(alertAgingFacilities) << "\n";

    return out.good();
}

} // namespace sc3k::hud
