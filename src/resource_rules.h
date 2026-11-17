#pragma once

#include "room.h"

namespace dolomites
{
inline constexpr uint32 INITIAL_FUEL = 2;
inline constexpr uint32 MISSED_SHUTTER_FUEL_COST = 1;
inline constexpr uint32 WARM_FUEL_COST = 1;
inline constexpr uint32 WARM_DAYLIGHT_COST = 1;
inline constexpr uint32 REPORT_PAGE_COUNT = 3;

struct DaylightRules final
{
    uint32 Initial;
    uint32 ShortCost;
    uint32 LongCost;
};

inline constexpr DaylightRules DAYLIGHT_RULES{ .Initial = 3, .ShortCost = 1, .LongCost = 2 };
static_assert(DAYLIGHT_RULES.ShortCost <= DAYLIGHT_RULES.Initial && DAYLIGHT_RULES.LongCost <= DAYLIGHT_RULES.Initial);

} // namespace dolomites
