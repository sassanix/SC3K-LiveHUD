#pragma once

#include "CitySnapshot.h"
#include "PluginSettings.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace sc3k::hud
{

enum class AlertKind : uint32_t
{
    Strike = 1,
    Deficit = 2,
    DemandCap = 3,
    Garbage = 4,
    JailOvercrowded = 5,
    Abandonment = 6,
    AgingFacilities = 7,
};

struct AlertEvaluation
{
    // Short status tags displayed directly in the HUD (e.g. "STRIKE(Pol)", "DEFICIT", "CAP:R")
    std::vector<std::string> activeBadges;

    // Newly triggered (or cooldown-expired) alerts to post on SC3K's News Ticker
    std::vector<std::string> tickerNotifications;
};

class AlertEngine
{
public:
    void Reset();
    AlertEvaluation Evaluate(const CitySnapshot& snap, const PluginSettings& settings, uint64_t nowMs);

private:
    bool ShouldEmitTicker(AlertKind kind, uint64_t nowMs, uint64_t cooldownMs);

    std::map<AlertKind, uint64_t> lastNotifiedMs_;
};

} // namespace sc3k::hud
