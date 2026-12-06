#include "HudFormatter.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace sc3k::hud
{

namespace
{

std::string FormatCapShort(uint8_t pct, int thresholdPct)
{
    std::string s = std::to_string(static_cast<int>(pct)) + "%";
    if (thresholdPct > 0 && pct >= thresholdPct)
    {
        s += "!";
    }
    return s;
}

std::string FormatBadgesInline(const std::vector<std::string>& badges)
{
    if (badges.empty())
    {
        return "OK";
    }
    std::string out;
    const size_t limit = std::min<size_t>(badges.size(), 4);
    for (size_t i = 0; i < limit; ++i)
    {
        if (i > 0) out += " | ";
        out += badges[i];
    }
    if (badges.size() > limit)
    {
        out += " (+" + std::to_string(badges.size() - limit) + ")";
    }
    return out;
}

} // namespace

std::string HudFormatter::FormatIntWithCommas(int64_t value)
{
    const bool neg = value < 0;
    uint64_t absVal = neg
        ? static_cast<uint64_t>(-(value + 1)) + 1ULL
        : static_cast<uint64_t>(value);

    const std::string digits = std::to_string(absVal);
    std::string out;
    out.reserve(digits.size() + digits.size() / 3 + 1);
    if (neg)
    {
        out.push_back('-');
    }

    const size_t n = digits.size();
    for (size_t i = 0; i < n; ++i)
    {
        if (i > 0 && (n - i) % 3 == 0)
        {
            out.push_back(',');
        }
        out.push_back(digits[i]);
    }
    return out;
}

std::string HudFormatter::FormatSignedInt(int64_t value)
{
    if (value > 0)
    {
        return "+" + FormatIntWithCommas(value);
    }
    return FormatIntWithCommas(value);
}

std::string HudFormatter::FormatCurrency(int64_t value, bool alwaysSign)
{
    if (value < 0)
    {
        const uint64_t absVal = static_cast<uint64_t>(-(value + 1)) + 1ULL;
        return "-$" + FormatIntWithCommas(static_cast<int64_t>(absVal));
    }
    if (alwaysSign && value > 0)
    {
        return "+$" + FormatIntWithCommas(value);
    }
    return "$" + FormatIntWithCommas(value);
}

std::string HudFormatter::FormatSpeedTag(int32_t gameSpeed, bool paused, bool disasterActive)
{
    if (disasterActive)
    {
        return "DISASTER";
    }
    if (paused)
    {
        return "PAUSED";
    }
    switch (gameSpeed)
    {
    case 1: return "Turtle";
    case 2: return "Llama";
    case 3: return "Cheetah";
    case 4: return "Swallow";
    default: return "Speed" + std::to_string(gameSpeed);
    }
}

std::string HudFormatter::FormatViewTag(int32_t viewId)
{
    switch (viewId)
    {
    case 0: return "Surface";
    case 1: return "Subway";
    case 2: return "Pipes";
    default: return "Overlay";
    }
}

std::vector<std::string> HudFormatter::FormatHudLines(
    const CitySnapshot& snap,
    const AlertEvaluation& alerts,
    const PluginSettings& settings)
{
    if (!settings.enabled || settings.mode == HudMode::Off || !snap.valid)
    {
        return {};
    }

    std::vector<std::string> lines;

    if (settings.mode == HudMode::Compact)
    {
        std::ostringstream l1;
        l1 << "Funds: " << FormatCurrency(snap.totalFunds)
           << " (" << FormatCurrency(snap.EstAnnualNet(), true) << "/yr)"
           << " | Pop: " << FormatIntWithCommas(snap.resPop)
           << " | RCI: R" << FormatSignedInt(snap.resDemand)
           << " C" << FormatSignedInt(snap.comDemand)
           << " I" << FormatSignedInt(snap.indDemand);
        if (snap.hasAura)
        {
            l1 << " | Appr: " << FormatSignedInt(snap.mayorRating);
        }
        if (!alerts.activeBadges.empty())
        {
            l1 << " | [" << FormatBadgesInline(alerts.activeBadges) << "]";
        }
        if (settings.showFps && snap.fps > 0)
        {
            l1 << " | " << snap.fps << " FPS";
        }
        lines.push_back(l1.str());
        return lines;
    }

    if (settings.mode == HudMode::Standard)
    {
        std::ostringstream l1;
        l1 << "Funds: " << FormatCurrency(snap.totalFunds)
           << " (" << FormatCurrency(snap.EstAnnualNet(), true) << "/yr";
        if (snap.totalBorrowed > 0)
        {
            l1 << ", Debt " << FormatCurrency(snap.totalBorrowed);
        }
        l1 << ")"
           << " | Pop: " << FormatIntWithCommas(snap.resPop)
           << " | RCI: R" << FormatSignedInt(snap.resDemand)
           << " C" << FormatSignedInt(snap.comDemand)
           << " I" << FormatSignedInt(snap.indDemand)
           << " | Cap: R:" << FormatCapShort(snap.resCapPct, settings.alertCapThresholdPct)
           << " C:" << FormatCapShort(snap.comCapPct, settings.alertCapThresholdPct)
           << " I:" << FormatCapShort(snap.indCapPct, settings.alertCapThresholdPct);
        if (settings.showFps && snap.fps > 0)
        {
            l1 << " | " << snap.fps << " FPS";
        }
        lines.push_back(l1.str());

        std::ostringstream l2;
        if (snap.hasAura)
        {
            l2 << "Appr: " << FormatSignedInt(snap.mayorRating) << " | ";
        }
        l2 << "EQ: " << static_cast<int>(snap.workforceEQ)
           << " LE: " << static_cast<int>(snap.workforceLE)
           << " | LV: " << static_cast<int>(snap.avgLandValue)
           << " | Crime: " << static_cast<int>(snap.avgCrime)
           << " (Pol " << snap.policeCoveragePct << "% Fire " << snap.fireCoveragePct << "%)"
           << " | Air: " << snap.avgAirPollution
           << " H2O: " << snap.avgWaterPollution
           << " | Aband: " << snap.abandonedTiles;
        if (!alerts.activeBadges.empty())
        {
            l2 << " | WARN: " << FormatBadgesInline(alerts.activeBadges);
        }
        lines.push_back(l2.str());
        return lines;
    }

    // HudMode::Detailed (4-line Mayor Dashboard)
    {
        std::ostringstream l1;
        l1 << std::setw(4) << std::setfill('0') << snap.year << "-"
           << std::setw(2) << std::setfill('0') << snap.month << "-"
           << std::setw(2) << std::setfill('0') << snap.day
           << " [" << FormatSpeedTag(snap.gameSpeed, snap.paused, snap.disasterActive) << "]"
           << " | Funds: " << FormatCurrency(snap.totalFunds)
           << " | Est: " << FormatCurrency(snap.EstAnnualNet(), true) << "/yr ("
           << FormatCurrency(snap.EstMonthlyNet(), true) << "/mo)"
           << " | YTD: " << FormatCurrency(snap.YtdNet(), true)
           << " | Debt: " << FormatCurrency(snap.totalBorrowed);
        if (settings.showFps && snap.fps > 0)
        {
            l1 << " | " << snap.fps << " FPS";
        }
        lines.push_back(l1.str());
    }

    {
        std::ostringstream l2;
        const int workPct = static_cast<int>(std::lround(snap.workforcePct * 100.0f));
        l2 << "R: " << FormatIntWithCommas(snap.resPop)
           << " (Dem " << FormatSignedInt(snap.resDemand)
           << ", Cap " << FormatCapShort(snap.resCapPct, settings.alertCapThresholdPct) << ")"
           << " | C: " << FormatIntWithCommas(snap.comJobs)
           << " (" << FormatSignedInt(snap.comDemand)
           << ", " << FormatCapShort(snap.comCapPct, settings.alertCapThresholdPct) << ")"
           << " | I: " << FormatIntWithCommas(snap.indJobs)
           << " (" << FormatSignedInt(snap.indDemand)
           << ", " << FormatCapShort(snap.indCapPct, settings.alertCapThresholdPct) << ")"
           << " | Work: " << workPct << "%"
           << " | Undevel: " << snap.undevelopedTiles
           << " Aband: " << snap.abandonedTiles;
        lines.push_back(l2.str());
    }

    {
        std::ostringstream l3;
        if (snap.hasAura)
        {
            l3 << "Appr: " << FormatSignedInt(snap.mayorRating) << " | ";
        }
        l3 << "EQ: " << static_cast<int>(snap.workforceEQ)
           << " LE: " << static_cast<int>(snap.workforceLE)
           << " | Sch: " << snap.schoolStudents << "/" << snap.schoolCapacity
           << " Col: " << snap.collegeStudents << "/" << snap.collegeCapacity
           << " Hosp: " << snap.patients << "/" << snap.healthCapacity
           << " | Pol: " << snap.policeCoveragePct << "% (Jail "
           << snap.jailInmates << "/" << snap.jailCapacity << ")"
           << " Fire: " << snap.fireCoveragePct << "%";
        lines.push_back(l3.str());
    }

    {
        std::ostringstream l4;
        const int32_t lfPct = snap.LandfillFreePct();
        l4 << "LV: " << static_cast<int>(snap.avgLandValue)
           << " | Crime: " << static_cast<int>(snap.avgCrime)
           << " | Air: " << snap.avgAirPollution
           << " H2O: " << snap.avgWaterPollution
           << " | Landfill: " << (lfPct >= 0 ? (std::to_string(lfPct) + "% free") : "None")
           << " (Uncoll: " << snap.totalGarbageUncollected << ")"
           << " | View: " << FormatViewTag(snap.viewId)
           << " | Status: " << FormatBadgesInline(alerts.activeBadges);
        lines.push_back(l4.str());
    }

    return lines;
}

std::array<float, 3> HudFormatter::ComputeRciBarWidths(const CitySnapshot& snap, float totalWidthPx)
{
    if (!snap.valid || totalWidthPx <= 0.0f)
    {
        return { 0.0f, 0.0f, 0.0f };
    }

    const double r = static_cast<double>(std::max<int32_t>(0, snap.resPop));
    const double i = static_cast<double>(std::max<int32_t>(0, snap.indJobs));
    const double c = static_cast<double>(std::max<int32_t>(0, snap.comJobs));
    const double sum = r + i + c;
    if (sum <= 0.0)
    {
        return { 0.0f, 0.0f, 0.0f };
    }

    // SC3K WnToolsBarWindow palette: index 0 = Green (Res), index 1 = Yellow (Ind), index 2 = Red (Com)
    const float w0 = static_cast<float>((r / sum) * totalWidthPx);
    const float w1 = static_cast<float>((i / sum) * totalWidthPx);
    const float w2 = static_cast<float>((c / sum) * totalWidthPx);
    return { w0, w1, w2 };
}

std::string HudFormatter::FormatCityReport(const CitySnapshot& snap, const AlertEvaluation& alerts)
{
    if (!snap.valid)
    {
        return "No city is currently loaded.";
    }

    std::ostringstream ss;
    ss << "City: " << (snap.cityName.empty() ? "(Unnamed City)" : snap.cityName)
       << "  |  Date: " << snap.year << "-"
       << std::setw(2) << std::setfill('0') << snap.month << "-"
       << std::setw(2) << std::setfill('0') << snap.day
       << " (" << FormatSpeedTag(snap.gameSpeed, snap.paused, snap.disasterActive) << ")\n\n";

    ss << "ECONOMY & BUDGET\n"
       << "  Treasury Funds    : " << FormatCurrency(snap.totalFunds) << "\n"
       << "  Est. Annual Net   : " << FormatCurrency(snap.EstAnnualNet(), true)
       << "  (Income " << FormatCurrency(snap.estIncome)
       << " / Expenses " << FormatCurrency(snap.estExpenses) << ")\n"
       << "  YTD Net           : " << FormatCurrency(snap.YtdNet(), true)
       << "  |  Bond Debt: " << FormatCurrency(snap.totalBorrowed) << "\n\n";

    ss << "RCI DEMAND, JOBS & DEVELOPMENT CAPS\n"
       << "  Residential       : " << FormatIntWithCommas(snap.resPop)
       << "  |  Demand: " << FormatSignedInt(snap.resDemand)
       << "  |  Cap Used: " << static_cast<int>(snap.resCapPct) << "%\n"
       << "  Commercial        : " << FormatIntWithCommas(snap.comJobs)
       << "  |  Demand: " << FormatSignedInt(snap.comDemand)
       << "  |  Cap Used: " << static_cast<int>(snap.comCapPct) << "%\n"
       << "  Industrial        : " << FormatIntWithCommas(snap.indJobs)
       << "  |  Demand: " << FormatSignedInt(snap.indDemand)
       << "  |  Cap Used: " << static_cast<int>(snap.indCapPct) << "%\n"
       << "  Zoning Tiles      : " << snap.undevelopedTiles << " undeveloped, "
       << snap.abandonedTiles << " abandoned\n\n";

    ss << "CIVIC HEALTH, SAFETY & ENVIRONMENT\n"
       << "  Mayor Approval    : " << (snap.hasAura ? FormatSignedInt(snap.mayorRating) : "N/A")
       << "  |  Avg Land Value: " << static_cast<int>(snap.avgLandValue) << "\n"
       << "  Workforce EQ / LE : " << static_cast<int>(snap.workforceEQ) << " / "
       << static_cast<int>(snap.workforceLE) << " yrs\n"
       << "  Schools / College : " << snap.schoolStudents << "/" << snap.schoolCapacity
       << "  |  " << snap.collegeStudents << "/" << snap.collegeCapacity << "\n"
       << "  Hospitals         : " << snap.patients << "/" << snap.healthCapacity << "\n"
       << "  Police / Fire     : " << snap.policeCoveragePct << "% (Jail "
       << snap.jailInmates << "/" << snap.jailCapacity << ", Loose " << snap.criminalsAtLarge
       << ")  |  Fire " << snap.fireCoveragePct << "%  |  Crime " << static_cast<int>(snap.avgCrime) << "\n"
       << "  Air / Water Poll. : " << snap.avgAirPollution << " / " << snap.avgWaterPollution << "\n";

    const int32_t lfPct = snap.LandfillFreePct();
    ss << "  Waste / Landfill  : "
       << (lfPct >= 0 ? (std::to_string(lfPct) + "% free") : "No landfill")
       << "  |  Uncollected: " << snap.totalGarbageUncollected
       << "  |  Aging Plants: " << snap.AgingFacilityCount() << "\n\n";

    ss << "ACTIVE WARNINGS\n"
       << "  " << (alerts.activeBadges.empty() ? "None - all monitored systems nominal." : FormatBadgesInline(alerts.activeBadges));

    return ss.str();
}

} // namespace sc3k::hud
