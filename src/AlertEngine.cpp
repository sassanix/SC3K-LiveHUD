#include "AlertEngine.h"

#include <sstream>

namespace sc3k::hud
{

namespace
{

std::string JoinWithComma(const std::vector<std::string>& items)
{
    std::string out;
    for (size_t i = 0; i < items.size(); ++i)
    {
        if (i > 0) out += ", ";
        out += items[i];
    }
    return out;
}

} // namespace

void AlertEngine::Reset()
{
    lastNotifiedMs_.clear();
}

bool AlertEngine::ShouldEmitTicker(AlertKind kind, uint64_t nowMs, uint64_t cooldownMs)
{
    const auto it = lastNotifiedMs_.find(kind);
    if (it != lastNotifiedMs_.end() && nowMs >= it->second && (nowMs - it->second) < cooldownMs)
    {
        return false;
    }
    lastNotifiedMs_[kind] = nowMs;
    return true;
}

AlertEvaluation AlertEngine::Evaluate(const CitySnapshot& snap, const PluginSettings& settings, uint64_t nowMs)
{
    AlertEvaluation out;
    if (!snap.valid)
    {
        return out;
    }

    const uint64_t cooldownMs = static_cast<uint64_t>(settings.alertCooldownSec) * 1000ULL;

    // 1. Active civic strikes
    if (settings.alertStrikes)
    {
        std::vector<std::string> strikes;
        if (snap.policeStrike) strikes.push_back("Police");
        if (snap.fireStrike) strikes.push_back("Fire");
        if (snap.schoolStrike) strikes.push_back("Schools");
        if (snap.collegeStrike) strikes.push_back("Colleges");
        if (snap.healthStrike) strikes.push_back("Health");

        if (!strikes.empty())
        {
            const std::string list = JoinWithComma(strikes);
            out.activeBadges.push_back("STRIKE:" + list);
            if (settings.tickerAlerts && ShouldEmitTicker(AlertKind::Strike, nowMs, cooldownMs))
            {
                out.tickerNotifications.push_back("LiveHUD Alert: Civic strike active (" + list + ")!");
            }
        }
        else
        {
            lastNotifiedMs_.erase(AlertKind::Strike);
        }
    }

    // 2. Budget deficit (only warn once city actually has revenue/expenses or population)
    if (settings.alertDeficit)
    {
        const int64_t annualNet = snap.EstAnnualNet();
        if (annualNet < 0 && (snap.estExpenses > 0 || snap.resPop > 0))
        {
            out.activeBadges.push_back("DEFICIT");
            if (settings.tickerAlerts && ShouldEmitTicker(AlertKind::Deficit, nowMs, cooldownMs))
            {
                out.tickerNotifications.push_back(
                    "LiveHUD Alert: Projected annual budget deficit (" + std::to_string(annualNet) + "/yr)!");
            }
        }
        else
        {
            lastNotifiedMs_.erase(AlertKind::Deficit);
        }
    }

    // 3. R/C/I development caps
    if (settings.alertCapThresholdPct > 0 && snap.hasValves)
    {
        std::vector<std::string> capped;
        if (snap.resCapPct >= settings.alertCapThresholdPct && snap.resPop > 0)
        {
            capped.push_back("R(" + std::to_string(snap.resCapPct) + "%)");
        }
        if (snap.comCapPct >= settings.alertCapThresholdPct && snap.comJobs > 0)
        {
            capped.push_back("C(" + std::to_string(snap.comCapPct) + "%)");
        }
        if (snap.indCapPct >= settings.alertCapThresholdPct && snap.indJobs > 0)
        {
            capped.push_back("I(" + std::to_string(snap.indCapPct) + "%)");
        }

        if (!capped.empty())
        {
            const std::string list = JoinWithComma(capped);
            out.activeBadges.push_back("CAP:" + list);
            if (settings.tickerAlerts && ShouldEmitTicker(AlertKind::DemandCap, nowMs, cooldownMs))
            {
                out.tickerNotifications.push_back(
                    "LiveHUD Alert: Demand cap nearly full on " + list + " - add parks, rewards, or connections!");
            }
        }
        else
        {
            lastNotifiedMs_.erase(AlertKind::DemandCap);
        }
    }

    // 4. Garbage uncollected / low landfill
    if (settings.alertLandfillLowPct > 0 && snap.hasPollution)
    {
        const int32_t freePct = snap.LandfillFreePct();
        const bool lowLandfill = (freePct >= 0 && freePct <= settings.alertLandfillLowPct);
        const bool pilingUp = snap.garbageUncollected && snap.totalGarbageUncollected > 0;

        if (pilingUp || lowLandfill)
        {
            if (pilingUp)
            {
                out.activeBadges.push_back("GARBAGE:" + std::to_string(snap.totalGarbageUncollected));
            }
            else
            {
                out.activeBadges.push_back("LANDFILL:" + std::to_string(freePct) + "%");
            }

            if (settings.tickerAlerts && ShouldEmitTicker(AlertKind::Garbage, nowMs, cooldownMs))
            {
                if (pilingUp)
                {
                    out.tickerNotifications.push_back(
                        "LiveHUD Alert: Uncollected garbage piling up ("
                        + std::to_string(snap.totalGarbageUncollected) + " tons)!");
                }
                else
                {
                    out.tickerNotifications.push_back(
                        "LiveHUD Alert: Landfill space critically low ("
                        + std::to_string(freePct) + "% free)!");
                }
            }
        }
        else
        {
            lastNotifiedMs_.erase(AlertKind::Garbage);
        }
    }

    // 5. Jail overcrowding / criminals at large
    if (settings.alertJailOvercrowded)
    {
        const bool overcrowded = (snap.jailCapacity > 0 && snap.jailInmates > snap.jailCapacity);
        const bool loose = (snap.criminalsAtLarge > 0);
        if (overcrowded || loose)
        {
            out.activeBadges.push_back("JAIL");
            if (settings.tickerAlerts && ShouldEmitTicker(AlertKind::JailOvercrowded, nowMs, cooldownMs))
            {
                std::ostringstream msg;
                msg << "LiveHUD Alert: Jail capacity exceeded (" << snap.jailInmates << "/" << snap.jailCapacity << ")";
                if (loose)
                {
                    msg << ", " << snap.criminalsAtLarge << " criminals at large";
                }
                msg << "!";
                out.tickerNotifications.push_back(msg.str());
            }
        }
        else
        {
            lastNotifiedMs_.erase(AlertKind::JailOvercrowded);
        }
    }

    // 6. Rising zone abandonment
    if (settings.alertAbandonedThreshold > 0)
    {
        if (snap.abandonedTiles >= static_cast<uint32_t>(settings.alertAbandonedThreshold))
        {
            out.activeBadges.push_back("ABAND:" + std::to_string(snap.abandonedTiles));
            if (settings.tickerAlerts && ShouldEmitTicker(AlertKind::Abandonment, nowMs, cooldownMs))
            {
                out.tickerNotifications.push_back(
                    "LiveHUD Alert: " + std::to_string(snap.abandonedTiles) + " abandoned zone tiles in city.");
            }
        }
        else
        {
            lastNotifiedMs_.erase(AlertKind::Abandonment);
        }
    }

    // 7. Aging sanitation / water treatment plants
    if (settings.alertAgingFacilities && snap.hasPollution)
    {
        const int32_t aging = snap.AgingFacilityCount();
        if (aging > 0)
        {
            out.activeBadges.push_back("AGING:" + std::to_string(aging));
            if (settings.tickerAlerts && ShouldEmitTicker(AlertKind::AgingFacilities, nowMs, cooldownMs))
            {
                out.tickerNotifications.push_back(
                    "LiveHUD Alert: " + std::to_string(aging)
                    + " aging water/waste facility(ies) nearing replacement!");
            }
        }
        else
        {
            lastNotifiedMs_.erase(AlertKind::AgingFacilities);
        }
    }

    return out;
}

} // namespace sc3k::hud
