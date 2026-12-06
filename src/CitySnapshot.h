#pragma once

#include <cstdint>
#include <string>

namespace sc3k::hud
{

struct CitySnapshot
{
    bool valid = false;

    // City identity & calendar
    std::string cityName;
    uint32_t month = 1;
    uint32_t day = 1;
    uint32_t year = 1900;
    int32_t gameSpeed = 1; // 1=Turtle, 2=Llama, 3=Cheetah, 4=African Swallow
    bool paused = false;
    bool disasterActive = false;

    // Performance & camera
    int32_t fps = 0;
    int32_t viewId = 0; // 0=Surface, 1=Subway, 2=Pipes

    // Treasury & Budget (verified 64-bit GZCOM values)
    int64_t totalFunds = 0;
    int64_t estIncome = 0;
    int64_t estExpenses = 0;
    int64_t ytdIncome = 0;
    int64_t ytdExpenses = 0;
    int64_t totalBorrowed = 0;

    // RCI Supply, Demand, and Development Caps (0..100% consumed)
    bool hasValves = false;
    int32_t resPop = 0;
    int32_t comJobs = 0;
    int32_t indJobs = 0;
    int32_t resDemand = 0;
    int32_t comDemand = 0;
    int32_t indDemand = 0;
    uint8_t resCapPct = 0;
    uint8_t comCapPct = 0;
    uint8_t indCapPct = 0;

    // Demographics, Health & Education
    bool hasResidential = false;
    float workforcePct = 0.0f;
    uint8_t workforceEQ = 0;
    uint8_t workforceLE = 0;
    uint8_t healthRating = 0;
    uint8_t schoolRating = 0;
    uint8_t collegeRating = 0;
    int32_t patients = 0;
    int32_t healthCapacity = 0;
    int32_t schoolStudents = 0;
    int32_t schoolCapacity = 0;
    int32_t collegeStudents = 0;
    int32_t collegeCapacity = 0;
    bool schoolStrike = false;
    bool collegeStrike = false;
    bool healthStrike = false;

    // Aura, Land Value & Zoning
    bool hasAura = false;
    int8_t mayorRating = 0; // -100 to +100
    uint8_t avgLandValue = 0;
    uint32_t undevelopedTiles = 0;
    uint32_t abandonedTiles = 0;

    // Safety (Crime, Police, Fire)
    uint8_t avgCrime = 0;
    uint32_t policeCoveragePct = 0;
    uint32_t jailInmates = 0;
    uint32_t jailCapacity = 0;
    uint32_t criminalsAtLarge = 0;
    bool policeStrike = false;
    uint32_t fireCoveragePct = 0;
    bool fireStrike = false;

    // Environment & Waste
    bool hasPollution = false;
    int32_t avgAirPollution = 0;
    int32_t avgWaterPollution = 0;
    int16_t avgGarbage = 0;
    bool garbageUncollected = false;
    int32_t totalGarbageUncollected = 0;
    int32_t totalLandfillCapacity = 0;
    int32_t availLandfillCapacity = 0;
    int32_t agingWaterTreatment = 0;
    int32_t agingIncinerators = 0;
    int32_t agingRecycling = 0;

    int64_t EstAnnualNet() const { return estIncome - estExpenses; }
    int64_t EstMonthlyNet() const { return (estIncome - estExpenses) / 12; }
    int64_t YtdNet() const { return ytdIncome - ytdExpenses; }

    int32_t LandfillFreePct() const
    {
        if (totalLandfillCapacity <= 0)
        {
            return -1;
        }
        const int64_t pct = (static_cast<int64_t>(availLandfillCapacity) * 100) / totalLandfillCapacity;
        if (pct < 0) return 0;
        if (pct > 100) return 100;
        return static_cast<int32_t>(pct);
    }

    int32_t AgingFacilityCount() const
    {
        return agingWaterTreatment + agingIncinerators + agingRecycling;
    }

    bool AnyStrikeActive() const
    {
        return schoolStrike || collegeStrike || healthStrike || policeStrike || fireStrike;
    }
};

} // namespace sc3k::hud
