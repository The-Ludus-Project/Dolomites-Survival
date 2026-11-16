#pragma once

#include "room.h"

namespace dolomites
{
enum class Route : uint8
{
    Undecided,
    Short,
    Long,
};

enum class BagHolder : uint8
{
    Widow,
    Companion,
};

enum class TrailHint : uint8
{
    Refuge,
    Fork,
    GiveBag,
    TakeBag,
    ShortClimb,
    StepUp,
    NeedsFreeHand,
    StepPathBlocked,
    LandingBlocked,
    StandBlocked,
    ContinueRoute,
    RouteLocked,
    WaitAtHut,
    Arrived,
};

struct DaylightRules final
{
    uint32 Initial;
    uint32 ShortCost;
    uint32 LongCost;
};

inline constexpr DaylightRules DAYLIGHT_RULES{.Initial = 3, .ShortCost = 1, .LongCost = 2};
static_assert(DAYLIGHT_RULES.ShortCost <= DAYLIGHT_RULES.Initial && DAYLIGHT_RULES.LongCost <= DAYLIGHT_RULES.Initial);

struct TrailState final
{
    math::Vector3d CompanionFeetWorld{};
    Route SelectedRoute = Route::Undecided;
    BagHolder Holder = BagHolder::Widow;
    TrailHint Hint = TrailHint::Refuge;
    uint32 Daylight = DAYLIGHT_RULES.Initial;
    bool hasCompletedLeg = false;
    bool hasCompanionArrived = false;
    bool hasArrivedTogether = false;

    [[nodiscard]] bool DoesCompanionNeedRest() const noexcept;
    [[nodiscard]] math::Vector3d GetBagPosition(const Player& player) const noexcept;
};

class Trail final
{
public:
    void Reset(const Room& room, Player& outPlayer) noexcept;

    [[nodiscard]] bool Step(const Room& room, const Controls& controls, Player& inoutPlayer) noexcept;
    [[nodiscard]] const TrailState& GetState() const noexcept;

private:
    void advanceCompanion(const TrailLedge& ledge) noexcept;
    void applyArrival(const Player& player) noexcept;

    TrailState mState;
    usize mApproachWaypoint = 0;
    usize mRouteWaypoint = 0;
    StepUpResult mLastStepResult = StepUpResult::Accepted;
};
} // namespace dolomites
