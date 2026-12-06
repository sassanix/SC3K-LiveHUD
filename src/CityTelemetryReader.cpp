#include "CityTelemetryReader.h"

#include "cIGZString.h"
#include "cISC3App.h"
#include "cISC3AuraLayer.h"
#include "cISC3BudgetLayer.h"
#include "cISC3City.h"
#include "cISC3CityView.h"
#include "cISC3CrimeLayer.h"
#include "cISC3FireLayer.h"
#include "cISC3LandValueLayer.h"
#include "cISC3PoliceLayer.h"
#include "cISC3PollutionLayer.h"
#include "cISC3ResidentialLayer.h"
#include "cISC3Valve.h"
#include "cISC3ValveLayer.h"
#include "cISC3WinCityView.h"
#include "cISC3ZoneLayer.h"
#include "cRZAutoRefCount.h"

namespace sc3k::hud
{

namespace
{

// Verified retail SC3KU EcValveId constants.
constexpr uint32_t kResidentialValveId = 3000;
constexpr uint32_t kCommercialValveId = 5000;
constexpr uint32_t kIndustrialValveId = 8000;

} // namespace

CitySnapshot CityTelemetryReader::Sample(cISC3App* app, int32_t measuredFps)
{
    CitySnapshot snap;
    if (!app)
    {
        return snap;
    }

    cISC3City* const city = app->GetCity();
    if (!city)
    {
        return snap;
    }

    snap.valid = true;
    snap.fps = measuredFps;

    // City identity, date & simulation state
    if (cIGZString* const nameStr = city->GetCityName())
    {
        if (const char* raw = nameStr->ToChar())
        {
            snap.cityName.assign(raw, nameStr->Strlen());
        }
    }

    city->GetDate(snap.month, snap.day, snap.year);
    snap.gameSpeed = city->GetGameSpeed();
    snap.paused = city->IsPaused();
    snap.disasterActive = city->IsDisasterActive();

    if (cISC3WinCityView* const winCityView = app->GetISC3WinCityView())
    {
        if (cISC3CityView* const curView = winCityView->GetCurrentView())
        {
            snap.viewId = curView->GetCityViewID();
        }
    }

    // Budget & cashflow (using strictly ABI-verified 64-bit getters)
    if (cISC3BudgetLayer* const budget = city->BudgetLayer())
    {
        snap.totalFunds = budget->GetTotalFunds();
        snap.estIncome = budget->GetEstIncome();
        snap.estExpenses = budget->GetEstExpenses();
        snap.ytdIncome = budget->GetYTDIncome();
        snap.ytdExpenses = budget->GetYTDExpenses();
        snap.totalBorrowed = budget->GetTotalBorrowed();
    }

    // RCI supply, demand & development caps
    cRZAutoRefCount<cISC3ValveLayer> valveLayer;
    if (city->GetLayer(LayerType_cISC3ValveLayer, GZIID_cISC3ValveLayer, valveLayer.AsPPVoid()) && valveLayer)
    {
        snap.hasValves = true;

        cRZAutoRefCount<cISC3Valve> resValve;
        if (valveLayer->GetValvePointer(kResidentialValveId, GZIID_cIS3DValve, resValve.AsPPVoid()) && resValve)
        {
            snap.resPop = resValve->QuerySupplyValue();
            snap.resDemand = resValve->QueryValveValue();
            snap.resCapPct = resValve->GetDemandCap();
        }

        cRZAutoRefCount<cISC3Valve> comValve;
        if (valveLayer->GetValvePointer(kCommercialValveId, GZIID_cIS3DValve, comValve.AsPPVoid()) && comValve)
        {
            snap.comJobs = comValve->QuerySupplyValue();
            snap.comDemand = comValve->QueryValveValue();
            snap.comCapPct = comValve->GetDemandCap();
        }

        cRZAutoRefCount<cISC3Valve> indValve;
        if (valveLayer->GetValvePointer(kIndustrialValveId, GZIID_cIS3DValve, indValve.AsPPVoid()) && indValve)
        {
            snap.indJobs = indValve->QuerySupplyValue();
            snap.indDemand = indValve->QueryValveValue();
            snap.indCapPct = indValve->GetDemandCap();
        }
    }

    // Residential demographics, health & education
    if (cISC3ResidentialLayer* const res = city->ResidentialLayer())
    {
        snap.hasResidential = true;
        if (!snap.hasValves)
        {
            snap.resPop = res->GetPopulation();
            snap.resCapPct = res->GetDevelopmentCap();
        }
        snap.workforcePct = res->GetWorkforcePopPct();
        snap.workforceEQ = res->GetWorkforceEQ();
        snap.workforceLE = res->GetWorkforceLE();
        snap.healthRating = res->GetHealthSystemRating();
        snap.schoolRating = res->GetSchoolSystemRating();
        snap.collegeRating = res->GetCollegeSystemRating();
        snap.patients = res->GetPatientCount();
        snap.healthCapacity = res->GetHealthSystemCapacity();
        snap.schoolStudents = res->GetSchoolStudentCount();
        snap.schoolCapacity = res->GetSchoolSystemCapacity();
        snap.collegeStudents = res->GetCollegeStudentCount();
        snap.collegeCapacity = res->GetCollegeSystemCapacity();
        snap.schoolStrike = res->SchoolIsOnStrike();
        snap.collegeStrike = res->CollegeIsOnStrike();
        snap.healthStrike = res->HealthIsOnStrike();
    }

    // Mayor approval rating
    cRZAutoRefCount<cISC3AuraLayer> auraLayer;
    if (city->GetLayer(LayerType_cISC3AuraLayer, GZIID_cISC3AuraLayer, auraLayer.AsPPVoid()) && auraLayer)
    {
        snap.hasAura = true;
        snap.mayorRating = auraLayer->GetMayorRating();
    }

    // Land value & zoning
    if (cISC3LandValueLayer* const lv = city->LandValueLayer())
    {
        snap.avgLandValue = lv->GetAverageValue();
    }

    if (cISC3ZoneLayer* const zones = city->ZoneLayer())
    {
        snap.undevelopedTiles = zones->GetUndevelopedTileCount();
        snap.abandonedTiles = zones->GetAbandonedTileCount();
    }

    // Crime, Police & Fire
    if (cISC3CrimeLayer* const crime = city->CrimeLayer())
    {
        snap.avgCrime = crime->GetAverageValue();
    }

    if (cISC3PoliceLayer* const police = city->PoliceLayer())
    {
        snap.policeCoveragePct = police->GetPercentCoverage();
        snap.jailInmates = police->GetInmatePopulation();
        snap.jailCapacity = police->GetTotalJailCapacity();
        snap.criminalsAtLarge = police->GetCriminalsAtLarge();
        snap.policeStrike = police->IsOnStrike();
    }

    if (cISC3FireLayer* const fire = city->FireLayer())
    {
        snap.fireCoveragePct = fire->GetPercentCoverage();
        snap.fireStrike = fire->IsOnStrike();
    }

    // Pollution & Waste Management
    if (cISC3PollutionLayer* const poll = city->PollutionLayer())
    {
        snap.hasPollution = true;
        snap.avgAirPollution = poll->GetAverageAirValue();
        snap.avgWaterPollution = poll->GetAverageWaterValue();
        snap.avgGarbage = poll->GetAverageGarbageValue();
        snap.garbageUncollected = poll->IsGarbageUncollected();
        snap.totalGarbageUncollected = poll->GetTotalGarbageUncollected();
        snap.totalLandfillCapacity = poll->GetTotalLandfillCapacity();
        snap.availLandfillCapacity = poll->GetAvailableLandfillCapacity();
        snap.agingWaterTreatment = poll->GetAgingWaterTreatmentCount();
        snap.agingIncinerators = poll->GetAgingIncineratorCount();
        snap.agingRecycling = poll->GetAgingRecyclingCenterCount();
    }

    return snap;
}

} // namespace sc3k::hud
