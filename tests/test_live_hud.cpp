#include "AlertEngine.h"
#include "CitySnapshot.h"
#include "HudFormatter.h"
#include "HudLayout.h"
#include "PluginSettings.h"

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

using namespace sc3k::hud;

namespace
{

int gPassed = 0;

void Expect(bool cond, const char* expr, int line)
{
    if (!cond)
    {
        std::cerr << "FAIL at line " << line << ": " << expr << "\n";
        std::exit(1);
    }
    ++gPassed;
}

#define EXPECT(expr) Expect((expr), #expr, __LINE__)

CitySnapshot MakeHealthyCity()
{
    CitySnapshot s;
    s.valid = true;
    s.cityName = "New Simtopia";
    s.year = 1924;
    s.month = 6;
    s.day = 15;
    s.gameSpeed = 3;
    s.paused = false;
    s.fps = 60;
    s.viewId = 0;

    s.totalFunds = 48250;
    s.estIncome = 14400;
    s.estExpenses = 9600;
    s.ytdIncome = 7200;
    s.ytdExpenses = 4800;
    s.totalBorrowed = 0;

    s.hasValves = true;
    s.resPop = 24500;
    s.comJobs = 8200;
    s.indJobs = 6300;
    s.resDemand = 1450;
    s.comDemand = 620;
    s.indDemand = -180;
    s.resCapPct = 42;
    s.comCapPct = 55;
    s.indCapPct = 38;

    s.hasResidential = true;
    s.workforcePct = 0.56f;
    s.workforceEQ = 118;
    s.workforceLE = 82;
    s.patients = 420;
    s.healthCapacity = 900;
    s.schoolStudents = 1100;
    s.schoolCapacity = 1500;
    s.collegeStudents = 320;
    s.collegeCapacity = 600;

    s.hasAura = true;
    s.mayorRating = 72;
    s.avgLandValue = 98;
    s.undevelopedTiles = 120;
    s.abandonedTiles = 0;

    s.avgCrime = 8;
    s.policeCoveragePct = 91;
    s.jailInmates = 12;
    s.jailCapacity = 60;
    s.criminalsAtLarge = 0;
    s.fireCoveragePct = 94;

    s.hasPollution = true;
    s.avgAirPollution = 14;
    s.avgWaterPollution = 6;
    s.totalLandfillCapacity = 1000;
    s.availLandfillCapacity = 820;
    return s;
}

void TestNumberAndCurrencyFormatting()
{
    EXPECT(HudFormatter::FormatIntWithCommas(0) == "0");
    EXPECT(HudFormatter::FormatIntWithCommas(999) == "999");
    EXPECT(HudFormatter::FormatIntWithCommas(1234567) == "1,234,567");
    EXPECT(HudFormatter::FormatIntWithCommas(-42500) == "-42,500");

    EXPECT(HudFormatter::FormatSignedInt(64) == "+64");
    EXPECT(HudFormatter::FormatSignedInt(-180) == "-180");
    EXPECT(HudFormatter::FormatSignedInt(0) == "0");

    EXPECT(HudFormatter::FormatCurrency(48250) == "$48,250");
    EXPECT(HudFormatter::FormatCurrency(4800, true) == "+$4,800");
    EXPECT(HudFormatter::FormatCurrency(-1250, true) == "-$1,250");
    EXPECT(HudFormatter::FormatCurrency(0, true) == "$0");

    EXPECT(HudFormatter::FormatSpeedTag(3, false, false) == "Cheetah");
    EXPECT(HudFormatter::FormatSpeedTag(3, true, false) == "PAUSED");
    EXPECT(HudFormatter::FormatSpeedTag(3, false, true) == "DISASTER");
    EXPECT(HudFormatter::FormatViewTag(0) == "Surface");
    EXPECT(HudFormatter::FormatViewTag(1) == "Subway");
    EXPECT(HudFormatter::FormatViewTag(2) == "Pipes");
}

void TestHudLayoutModesAndRciBars()
{
    const CitySnapshot snap = MakeHealthyCity();
    PluginSettings cfg;
    AlertEngine engine;
    const AlertEvaluation eval = engine.Evaluate(snap, cfg, 1000);
    EXPECT(eval.activeBadges.empty());
    EXPECT(eval.tickerNotifications.empty());

    // Compact: 1 line
    cfg.mode = HudMode::Compact;
    auto compact = HudFormatter::FormatHudLines(snap, eval, cfg);
    EXPECT(compact.size() == 1);
    EXPECT(compact[0].find("$48,250") != std::string::npos);
    EXPECT(compact[0].find("+$4,800/yr") != std::string::npos);
    EXPECT(compact[0].find("24,500") != std::string::npos);
    EXPECT(compact[0].find("60 FPS") != std::string::npos);

    // Standard: 2 lines
    cfg.mode = HudMode::Standard;
    auto standard = HudFormatter::FormatHudLines(snap, eval, cfg);
    EXPECT(standard.size() == 2);
    EXPECT(standard[0].find("Cap: R:42% C:55% I:38%") != std::string::npos);
    EXPECT(standard[1].find("Appr: +72") != std::string::npos);
    EXPECT(standard[1].find("EQ: 118 LE: 82") != std::string::npos);

    // Detailed: 4 lines
    cfg.mode = HudMode::Detailed;
    auto detailed = HudFormatter::FormatHudLines(snap, eval, cfg);
    EXPECT(detailed.size() == 4);
    EXPECT(detailed[0].find("1924-06-15 [Cheetah]") != std::string::npos);
    EXPECT(detailed[1].find("Work: 56%") != std::string::npos);
    EXPECT(detailed[2].find("Sch: 1100/1500") != std::string::npos);
    EXPECT(detailed[3].find("Landfill: 82% free") != std::string::npos);
    EXPECT(detailed[3].find("Status: OK") != std::string::npos);

    // Off: 0 lines
    cfg.mode = HudMode::Off;
    EXPECT(HudFormatter::FormatHudLines(snap, eval, cfg).empty());

    // Pure 7-bit ASCII check across all formatted HUD lines (required for SC3K bitmap font)
    cfg.mode = HudMode::Detailed;
    for (const auto& line : HudFormatter::FormatHudLines(snap, eval, cfg))
    {
        for (unsigned char ch : line)
        {
            EXPECT(ch >= 32 && ch <= 126);
        }
    }

    // RCI Bar widths sum to target width
    const auto bars = HudFormatter::ComputeRciBarWidths(snap, 600.0f);
    EXPECT(bars[0] > bars[2] && bars[2] > bars[1]); // R > C > I
    EXPECT(std::fabs((bars[0] + bars[1] + bars[2]) - 600.0f) < 0.1f);

    // Full diagnostics report contains all sections
    const std::string report = HudFormatter::FormatCityReport(snap, eval);
    EXPECT(report.find("New Simtopia") != std::string::npos);
    EXPECT(report.find("ECONOMY & BUDGET") != std::string::npos);
    EXPECT(report.find("RCI DEMAND, JOBS & DEVELOPMENT CAPS") != std::string::npos);
    EXPECT(report.find("ACTIVE WARNINGS") != std::string::npos);
}

void TestAlertEngineAndCooldowns()
{
    CitySnapshot bad = MakeHealthyCity();
    bad.estIncome = 5000;
    bad.estExpenses = 9200; // -$4,200/yr deficit
    bad.policeStrike = true;
    bad.resCapPct = 98;
    bad.garbageUncollected = true;
    bad.totalGarbageUncollected = 340;
    bad.jailInmates = 75;
    bad.jailCapacity = 60;
    bad.abandonedTiles = 40;
    bad.agingIncinerators = 2;

    PluginSettings cfg;
    cfg.tickerAlerts = true;
    cfg.alertCooldownSec = 60;
    cfg.alertCapThresholdPct = 95;
    cfg.alertAbandonedThreshold = 25;

    AlertEngine engine;
    const auto first = engine.Evaluate(bad, cfg, 10000);
    EXPECT(first.activeBadges.size() == 7);
    EXPECT(first.tickerNotifications.size() == 7);

    // Within cooldown (30s later): badges remain visible, ticker notifications are suppressed
    const auto duringCooldown = engine.Evaluate(bad, cfg, 40000);
    EXPECT(duringCooldown.activeBadges.size() == 7);
    EXPECT(duringCooldown.tickerNotifications.empty());

    // After cooldown (65s after first): ticker notifications fire again
    const auto afterCooldown = engine.Evaluate(bad, cfg, 75000);
    EXPECT(afterCooldown.tickerNotifications.size() == 7);

    // Clearing the deficit and then re-entering deficit resets its cooldown cleanly
    bad.estIncome = 15000;
    const auto cleared = engine.Evaluate(bad, cfg, 80000);
    EXPECT(cleared.activeBadges.size() == 6);

    bad.estIncome = 5000;
    const auto retriggered = engine.Evaluate(bad, cfg, 85000);
    EXPECT(retriggered.tickerNotifications.size() == 1);
    EXPECT(retriggered.tickerNotifications[0].find("deficit") != std::string::npos);
}

void TestSettingsIniRoundTrip()
{
    EXPECT(PluginSettings::CycleNextMode(HudMode::Standard) == HudMode::Detailed);
    EXPECT(PluginSettings::CycleNextMode(HudMode::Detailed) == HudMode::Compact);
    EXPECT(PluginSettings::CycleNextMode(HudMode::Compact) == HudMode::Off);
    EXPECT(PluginSettings::CycleNextMode(HudMode::Off) == HudMode::Standard);

    // Position parsing including legacy aliases and short forms
    HudPosition pos = HudPosition::TopLeft;
    EXPECT(PluginSettings::ParsePosition("top", pos) && pos == HudPosition::TopLeft);
    EXPECT(PluginSettings::ParsePosition("top_left", pos) && pos == HudPosition::TopLeft);
    EXPECT(PluginSettings::ParsePosition("top-center", pos) && pos == HudPosition::TopCenter);
    EXPECT(PluginSettings::ParsePosition("tc", pos) && pos == HudPosition::TopCenter);
    EXPECT(PluginSettings::ParsePosition("top_right", pos) && pos == HudPosition::TopRight);
    EXPECT(PluginSettings::ParsePosition("tr", pos) && pos == HudPosition::TopRight);
    EXPECT(PluginSettings::ParsePosition("bottom", pos) && pos == HudPosition::BottomLeft);
    EXPECT(PluginSettings::ParsePosition("bottom_left", pos) && pos == HudPosition::BottomLeft);
    EXPECT(PluginSettings::ParsePosition("bottom_center", pos) && pos == HudPosition::BottomCenter);
    EXPECT(PluginSettings::ParsePosition("bc", pos) && pos == HudPosition::BottomCenter);
    EXPECT(!PluginSettings::ParsePosition("invalid_corner", pos));

    const auto tempIni = std::filesystem::temp_directory_path() / "sc3k_live_hud_test.ini";
    {
        std::ofstream out(tempIni, std::ios::binary | std::ios::trunc);
        out << "\xEF\xBB\xBF"
            << "[general]\n"
            << "enabled = true # active\n"
            << "mode = detailed ; full dashboard\n"
            << "position = bottom\n"
            << "font_size = 22\n"
            << "offset_x = 18\n"
            << "offset_y = -12\n"
            << "draggable = true\n"
            << "show_rci_bar = true\n"
            << "show_fps = false\n"
            << "hotkeys_enabled = true\n"
            << "refresh_interval_ms = 750\n"
            << "log_level = verbose\n\n"
            << "[alerts]\n"
            << "ticker_alerts = false\n"
            << "alert_cooldown_sec = 120\n"
            << "alert_cap_threshold_pct = 90\n"
            << "alert_abandoned_threshold = 50\n"
            << "alert_landfill_low_pct = 20\n";
    }

    PluginSettings loaded;
    EXPECT(loaded.Load(tempIni));
    EXPECT(loaded.enabled);
    EXPECT(loaded.mode == HudMode::Detailed);
    EXPECT(loaded.position == HudPosition::BottomLeft);
    EXPECT(loaded.fontSize == 22);
    EXPECT(loaded.offsetX == 18);
    EXPECT(loaded.offsetY == -12);
    EXPECT(loaded.draggable);
    EXPECT(loaded.showRciBar);
    EXPECT(!loaded.showFps);
    EXPECT(loaded.refreshIntervalMs == 750);
    EXPECT(loaded.logLevel == LogLevel::Verbose);
    EXPECT(!loaded.tickerAlerts);
    EXPECT(loaded.alertCooldownSec == 120);
    EXPECT(loaded.alertCapThresholdPct == 90);
    EXPECT(loaded.alertAbandonedThreshold == 50);
    EXPECT(loaded.alertLandfillLowPct == 20);

    // Save and reload with explicit top_center & auto font_size
    loaded.position = HudPosition::TopCenter;
    loaded.fontSize = 0;
    const auto savedIni = std::filesystem::temp_directory_path() / "sc3k_live_hud_saved.ini";
    EXPECT(loaded.Save(savedIni));

    PluginSettings reloaded;
    reloaded.fontSize = 24;
    EXPECT(reloaded.Load(savedIni));
    EXPECT(reloaded.mode == HudMode::Detailed);
    EXPECT(reloaded.position == HudPosition::TopCenter);
    EXPECT(reloaded.fontSize == 0);
    EXPECT(reloaded.offsetX == 18);
    EXPECT(reloaded.offsetY == -12);
    EXPECT(reloaded.draggable == loaded.draggable);
    EXPECT(reloaded.showRciBar == loaded.showRciBar);
    EXPECT(reloaded.alertCooldownSec == 120);

    std::error_code ec;
    std::filesystem::remove(tempIni, ec);
    std::filesystem::remove(savedIni, ec);
}

void TestAdaptiveHudLayout()
{
    // Auto-scaling font sizes across 800x600 -> 720p -> 1080p -> 3440x1440 ultrawide -> 4K
    const auto m600 = HudLayout::ComputeMetrics(800, 600, 0);
    EXPECT(m600.fontSize == 12);
    EXPECT(m600.maxCardWidthPx == 800 - m600.rightToolbarClearancePx - (2 * m600.marginPx));

    const auto m720 = HudLayout::ComputeMetrics(1280, 720, 0);
    EXPECT(m720.fontSize == 14);

    const auto m1080 = HudLayout::ComputeMetrics(1920, 1080, 0);
    EXPECT(m1080.fontSize == 16);

    const auto mUW = HudLayout::ComputeMetrics(3440, 1440, 0);
    EXPECT(mUW.fontSize == 20);
    EXPECT(mUW.marginPx == 12);
    EXPECT(mUW.rightToolbarClearancePx == 116);
    EXPECT(mUW.bottomBarClearancePx == 58);

    const auto m4k = HudLayout::ComputeMetrics(3840, 2160, 0);
    EXPECT(m4k.fontSize == 26);

    // Manual override and clamping to [10, 36]
    EXPECT(HudLayout::ComputeMetrics(3440, 1440, 24).fontSize == 24);
    EXPECT(HudLayout::ComputeMetrics(3440, 1440, 4).fontSize == 10);
    EXPECT(HudLayout::ComputeMetrics(3440, 1440, 99).fontSize == 36);

    // All 5 anchor positions stay strictly inside the safe city viewport on 3440x1440 ultrawide
    const int32_t safeLeftUW = mUW.marginPx;
    const int32_t safeRightUW = 3440 - mUW.rightToolbarClearancePx - mUW.marginPx;
    const int32_t safeTopUW = mUW.marginPx;
    const int32_t safeBottomUW = 1440 - mUW.bottomBarClearancePx - mUW.marginPx;

    const HudRect tl = HudLayout::ComputeCardRect(3440, 1440, 1100, 120, HudPosition::TopLeft, mUW);
    EXPECT(tl.x == safeLeftUW);
    EXPECT(tl.y == safeTopUW);
    EXPECT(tl.width == 1100 && tl.height == 120);

    const HudRect tc = HudLayout::ComputeCardRect(3440, 1440, 1100, 120, HudPosition::TopCenter, mUW);
    EXPECT(tc.x == safeLeftUW + ((safeRightUW - safeLeftUW) - 1100) / 2);
    EXPECT(tc.y == safeTopUW);

    const HudRect tr = HudLayout::ComputeCardRect(3440, 1440, 1100, 120, HudPosition::TopRight, mUW);
    EXPECT(tr.x + tr.width == safeRightUW);
    EXPECT(tr.y == safeTopUW);

    const HudRect bl = HudLayout::ComputeCardRect(3440, 1440, 1100, 120, HudPosition::BottomLeft, mUW);
    EXPECT(bl.x == safeLeftUW);
    EXPECT(bl.y + bl.height == safeBottomUW);

    const HudRect bc = HudLayout::ComputeCardRect(3440, 1440, 1100, 120, HudPosition::BottomCenter, mUW);
    EXPECT(bc.x == tc.x);
    EXPECT(bc.y + bc.height == safeBottomUW);

    // Extreme negative/positive offsets can NEVER clip the HUD off any edge or over SC3K chrome
    const HudRect clampedNeg = HudLayout::ComputeCardRect(3440, 1440, 1100, 120, HudPosition::TopLeft, mUW, -9999, -9999);
    EXPECT(clampedNeg.x == safeLeftUW);
    EXPECT(clampedNeg.y == safeTopUW);

    const HudRect clampedPos = HudLayout::ComputeCardRect(3440, 1440, 1100, 120, HudPosition::BottomCenter, mUW, 9999, 9999);
    EXPECT(clampedPos.x + clampedPos.width <= safeRightUW);
    EXPECT(clampedPos.y + clampedPos.height <= safeBottomUW);

    // Oversized card width on narrow 800x600 screen clamps cleanly inside safe viewport
    const HudRect narrow = HudLayout::ComputeCardRect(800, 600, 1500, 90, HudPosition::TopLeft, m600);
    EXPECT(narrow.x == m600.marginPx);
    EXPECT(narrow.y == m600.marginPx);
    EXPECT(narrow.x + narrow.width == 800 - m600.rightToolbarClearancePx - m600.marginPx);
}

} // namespace

int main()
{
    TestNumberAndCurrencyFormatting();
    TestHudLayoutModesAndRciBars();
    TestAlertEngineAndCooldowns();
    TestSettingsIniRoundTrip();
    TestAdaptiveHudLayout();

    std::cout << "All " << gPassed << " SC3K-LiveHUD unit assertions passed!\n";
    return 0;
}
