#pragma once

#include "recovery.h"
#include "room.h"

#include <optional>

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
    Player,
    Companion,
};

enum class BagExchangeAction : uint8
{
    None,
    Confirm,
    Decline,
    Repeat,
    Demonstrate,
};

enum class CompanionReply : uint8
{
    None,
    Offer,
    GiveBack,
    Demonstrate,
    Accepted,
    Returned,
    Declined,
};

struct BagExchange final
{
    CompanionReply Reply = CompanionReply::None;
    bool hasPendingHandoff = false;
    bool isRepeating = false;
    uint32 GestureAge = 0;
};

inline constexpr uint32 COMPANION_GESTURE_RAISE_TICKS = 24;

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

enum class TrailHint : uint8
{
    Refuge,
    Fork,
    GiveBag,
    TakeBag,
    ShortClimb,
    StepUp,
    LoadedStepUp,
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
    PlanDeparture,
    MarkedPreview,
    ServicePreview,
    VerifyMarker,
    NeedsMarker,
    InsufficientDaylight,
    FollowOnward,
    RestAtAlcove,
    WaitForGroup,
    LowerShelter,
    Overnight,
    TalkToGirl,
    GirlRestCue,
    GroupHeld,
    GroupBlocked,
};

enum class LedgeOutcome : uint8
{
    None,
    NeedsFreeHand,
    Clear,
    PathBlocked,
    LandingBlocked,
    QueryFailed,
};

struct LedgePreview final
{
    LedgeOutcome Outcome = LedgeOutcome::None;
    math::Vector3d LandingWorld{};
};

enum class ChapterPhase : uint8
{
    FirstLeg,
    MaintenanceHut,
    SecondLeg,
    LowerShelter,
};

enum class OnwardRoute : uint8
{
    Undecided,
    Marked,
    Service,
};

enum class GirlCue : uint8
{
    None,
    Landmark,
    Rest
};
enum class GirlChoice : uint8
{
    None,
    VerifyLandmark,
    RestHere,
    RestLater
};
enum class GirlReply : uint8
{
    None,
    Landmark,
    Verified,
    Rest,
    Rested,
    Deferred,
    Dismissed,
    Unaffordable
};
enum class ActorMotion : uint8
{
    Idle,
    Walking,
    Blocked,
    Held,
    Waiting,
    Arrived
};

/// Actor-scoped proposal. Presentation requests never accept its resource-changing choice.
struct GirlExchange final
{
    GirlCue Cue = GirlCue::None;
    GirlChoice Choice = GirlChoice::None;
    GirlReply Reply = GirlReply::None;
    ChapterPhase Phase = ChapterPhase::FirstLeg;
    uint32 Generation = 0;
    uint32 GestureAge = 0;
    bool hasPendingChoice = false;
    bool isRepeating = false;
    bool isDemonstrating = false;
    [[nodiscard]] bool operator==(const GirlExchange&) const noexcept = default;
};
inline constexpr uint32 GIRL_GESTURE_CYCLE_TICKS = 180;
inline constexpr uint32 GIRL_GESTURE_TARGET_TICKS = 90;
inline constexpr uint32 GIRL_REST_COST = 1;

inline constexpr usize CHAPTER_LEG_COUNT = 2;
inline constexpr uint32 MARKED_LINE_COST = 1;
inline constexpr uint32 SERVICE_PATH_COST = 2;
inline constexpr uint32 FATIGUE_PAUSE_COST = 1;

/// Immutable accepted arrival, including the resources and condition at that moment.
struct CompletedLeg final
{
    PlayableProfile Profile = PlayableProfile::Widow;
    BagHolder Holder = BagHolder::Player;
    Route FirstRoute = Route::Undecided;
    OnwardRoute NextRoute = OnwardRoute::Undecided;
    ShutterPhase Shutter = ShutterPhase::Idle;
    RepairCord Cord = RepairCord::OnShelf;
    uint32 Day = 1;
    uint32 Daylight = 0;
    uint32 Fuel = INITIAL_FUEL;
    uint32 DaylightSpent = 0;
    bool doesPlayerNeedRest = false;
    bool doesCompanionNeedRest = false;
    bool doesGirlNeedRest = false;
    uint32 GirlRestDaylightSpent = 0;
    uint32 RouteDaylightSpent = 0;
    uint32 AdultPauseDaylightSpent = 0;
    [[nodiscard]] bool operator==(const CompletedLeg&) const noexcept = default;
};

struct TrailState final
{
    RecoveryState Recovery{};
    uint32 ReportPage = 0;
    GirlExchange GirlExchangeState{};
    ActorMotion CompanionMotion = ActorMotion::Idle;
    ActorMotion GirlMotion = ActorMotion::Idle;
    bool isGroupHeld = false;
    bool hasRaisedGirlRestCue = false;
    bool hasChosenGirlRest = false;
    bool doesGirlNeedRest = false;
    uint32 GirlRestDaylightSpent = 0;
    math::Vector3d CompanionFeetWorld{};
    math::Vector3d GirlFeetWorld{};
    ChapterPhase Phase = ChapterPhase::FirstLeg;
    OnwardRoute NextRoute = OnwardRoute::Undecided;
    OnwardRoute OfferedRoute = OnwardRoute::Undecided;
    CompletedLeg Ledger[CHAPTER_LEG_COUNT]{};
    usize CompletedCount = 0;
    uint32 Day = 1;
    uint32 ReservedDaylight = 0;
    bool hasRestedOvernight = false;
    bool hasVerifiedMarkedLine = false;
    bool hasGirlArrived = false;
    bool doesPlayerNeedRest = false;
    bool doesCompanionNeedRest = false;
    Route SelectedRoute = Route::Undecided;
    PlayableProfile Profile = PlayableProfile::Widow;
    BagHolder Holder = BagHolder::Player;
    TrailHint Hint = TrailHint::Refuge;
    BagExchange Exchange{};
    uint32 Daylight = DAYLIGHT_RULES.Initial;
    uint32 Fuel = INITIAL_FUEL;
    ShutterPhase Shutter = ShutterPhase::Idle;
    RepairCord Cord = RepairCord::OnShelf;
    bool hasLeftRefuge = false;
    bool hasSteppedWithBag = false;
    bool hasCompletedLeg = false;
    bool hasCompanionArrived = false;
    bool hasArrivedTogether = false;

    [[nodiscard]] bool HasResolvedShutter() const noexcept;
    [[nodiscard]] bool HasDraft() const noexcept;
    [[nodiscard]] bool DoesPlayerNeedRest() const noexcept;
    [[nodiscard]] bool DoesCompanionNeedRest() const noexcept;
    [[nodiscard]] math::Vector3d GetBagPosition(const Player& player) const noexcept;
};

class Trail final
{
public:
    void Reset(const Room& room, Player& outPlayer) noexcept;

    [[nodiscard]] bool Step(const Room& room,
                            const Controls& controls,
                            Player& inoutPlayer,
                            std::optional<PlayableProfile> profileSelection = std::nullopt,
                            BagExchangeAction bagAction = BagExchangeAction::None) noexcept;
    [[nodiscard]] const TrailState& GetState() const noexcept;
    /// Evaluate the current approach and bag rule without advancing the player or the trail.
    [[nodiscard]] LedgePreview PreviewLedge(const Room& room, const Player& player) const noexcept;
    /// Outcome of the explicit ledge request on the last tick, or None if there was no request.
    [[nodiscard]] LedgeOutcome GetLastLedgeRequest() const noexcept;

private:
    [[nodiscard]] bool tryGetLedgeLanding(const Room& room,
                                          const Player& player,
                                          math::Vector3d& outLandingWorld) const noexcept;
    [[nodiscard]] bool canStepWithCurrentLoad(const Room& room) const noexcept;
    [[nodiscard]] bool updateShelter(const Room& room, const Controls& controls, const Player& player) noexcept;
    void resolveShutter(ShutterPhase outcome) noexcept;
    void updateBagExchange(const Room& room,
                           const Controls& controls,
                           const Player& player,
                           BagExchangeAction action) noexcept;
    [[nodiscard]] bool advanceCompanion(const Room& room) noexcept;
    void applyArrival(const Room& room, const Player& player) noexcept;
    [[nodiscard]] bool stepChapter(const Room& room,
                                   const Controls& controls,
                                   Player& inoutPlayer,
                                   std::optional<PlayableProfile> selection,
                                   BagExchangeAction action) noexcept;
    [[nodiscard]] bool advanceGirl(const Room& room) noexcept;
    void recordArrival(OnwardRoute nextRoute, uint32 spent) noexcept;
    [[nodiscard]] bool updateGirlExchange(const Room& room,
                                          const Controls& controls,
                                          const Player& player,
                                          std::optional<PlayableProfile> selection,
                                          BagExchangeAction action) noexcept;
    void updateGroupCommands(const Controls& controls) noexcept;

    [[nodiscard]] RecoveryContext getRecoveryContext() const noexcept;
    [[nodiscard]] bool updateRecovery(const Controls& controls, BagExchangeAction action) noexcept;

    Recovery mRecovery;
    TrailState mState;
    float64 mShutterSecondsRemaining = 0;
    usize mApproachWaypoint = 0;
    usize mRouteWaypoint = 0;
    usize mGirlWaypoint = 0;
    usize mNextCompanionWaypoint = 0;
    uint32 mReservedBaseCost = 0;
    uint32 mReservedPauseCost = 0;
    uint32 mSecondLegSpent = 0;
    bool mHasPaidPause = false;
    bool mHasChapter = false;
    uint32 mFollowGeneration = 0;
    float64 mCompanionVerticalSpeed = 0;
    float64 mGirlVerticalSpeed = 0;
    StepUpResult mLastStepResult = StepUpResult::Accepted;
    LedgeOutcome mLastLedgeRequest = LedgeOutcome::None;
};
} // namespace dolomites
