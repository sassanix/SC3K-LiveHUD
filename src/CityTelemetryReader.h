#pragma once

#include "CitySnapshot.h"

#include <cstdint>

class cISC3App;

namespace sc3k::hud
{

class CityTelemetryReader
{
public:
    static CitySnapshot Sample(cISC3App* app, int32_t measuredFps);
};

} // namespace sc3k::hud
