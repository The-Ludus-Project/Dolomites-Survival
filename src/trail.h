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

enum class ShutterPhase : uint8
{
    Idle,
    Gust,
    PlayerBracing,
    CompanionApproaching,
    CompanionBracing,
    Repaired,
    FuelSpent,
};

enum class RepairCord : uint8
{
    OnShelf,
    Carried,
    Used,
};

inline constexpr uint32 INITIAL_FUEL = 2;
inline constexpr uint32 MISSED_SHUTTER_FUEL_COST = 1;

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
    FindCord,
    CollectCord,
    ApproachShutter,
    GustApproach,
    BraceShutter,
    AskCompanionToBrace,
    WaitForBrace,
    TieShutter,
    NeedCord,
    ShutterRepaired,
    ShutterMissed,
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
    uint32 Fuel = INITIAL_FUEL;
    ShutterPhase Shutter = ShutterPhase::Idle;
    RepairCord Cord = RepairCord::OnShelf;
    bool hasCompletedLeg = false;
    bool hasCompanionArrived = false;
    bool hasArrivedTogether = false;

    [[nodiscard]] bool HasResolvedShutter() const noexcept;
    [[nodiscard]] bool HasDraft() const noexcept;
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
    void updateShelter(const Room& room, const Controls& controls, const Player& player) noexcept;
    void resolveShutter(ShutterPhase outcome) noexcept;
    void advanceCompanion(const TrailLedge& ledge) noexcept;
    void applyArrival(const Player& player) noexcept;

    TrailState mState;
    float64 mShutterSecondsRemaining = 0;
    usize mBraceWaypoint = 0;
    usize mApproachWaypoint = 0;
    usize mRouteWaypoint = 0;
    StepUpResult mLastStepResult = StepUpResult::Accepted;
};
} // namespace dolomites
