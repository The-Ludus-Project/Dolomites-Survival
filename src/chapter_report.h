#pragma once

#include "trail.h"
#include <ludus/foundation/strings/static_string.hpp>

namespace dolomites
{
inline constexpr usize REPORT_LINE_BYTES = 72;
inline constexpr usize REPORT_LINE_COUNT = 14;
using ReportLine = ludus::foundation::StaticString<REPORT_LINE_BYTES>;

struct ShelterText final
{
    ReportLine Lines[REPORT_LINE_COUNT];
    usize Count = 0;
    bool isModal = false;
    [[nodiscard]] bool operator==(const ShelterText& other) const noexcept;
};

// Formats accepted history and proposals only; never advances the simulation.
// Capacity/format failures preserve the caller's last report.
[[nodiscard]] bool MakeShelterText(const TrailState& state, ShelterText& outText) noexcept;
} // namespace dolomites
