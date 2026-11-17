#include "trail.h"

#include "trail_layout.h"

#include <ludus/foundation/math/scalar.hpp>

#include <cmath>

namespace dolomites
{
namespace
{
using namespace trail_layout;

constexpr float64 COMPANION_SPEED_METRES_PER_SECOND = 2.4;
constexpr float64 LOADED_COMPANION_SPEED_METRES_PER_SECOND = 1.9;
constexpr float64 COMPANION_REACH_METRES = 2.4;
constexpr float64 EXCHANGE_REACH_METRES = 2.6;
constexpr float64 COMPANION_AIM_RADIUS_METRES = 0.63;
constexpr float64 COMPANION_AIM_HEIGHT_METRES = 1.26;
constexpr float64 CORD_AIM_RADIUS_METRES = 0.26;
constexpr float64 SHUTTER_AIM_RADIUS_METRES = 0.75;
constexpr float64 SHUTTER_REACH_METRES = 2.1;
constexpr float64 GUST_TRIGGER_REACH_METRES = 2.45;
constexpr float64 DOOR_APPROACH_Z = 4.5;
constexpr float64 DOOR_HALF_WIDTH_METRES = 1.3;
constexpr float64 GUST_SECONDS = 9.0;
constexpr float64 PLAYER_BRACE_EXTENSION_SECONDS = 6.0;
constexpr float64 COMPANION_BRACE_SECONDS = 8.0;
constexpr math::Vector3d COMPANION_BRACE_OFFSET_WORLD{-0.48, 0, 0.76};

[[nodiscard]] bool IsWithinHorizontalReach(const Player& player, math::Vector3d targetWorld, float64 reach) noexcept
{
    const float64 x = player.FeetWorld.X - targetWorld.X;
    const float64 z = player.FeetWorld.Z - targetWorld.Z;
    return x * x + z * z <= reach * reach;
}

[[nodiscard]] bool IsInHut(math::Vector3d feetWorld) noexcept
{
    return feetWorld.Z <= HUT_ARRIVAL_Z && feetWorld.Z >= HUT_BACK_Z && math::Abs(feetWorld.X) < HUT_HALF_WIDTH;
}

[[nodiscard]] Route GetBranch(math::Vector3d feetWorld) noexcept
{
    if (feetWorld.Z >= FORK_EXIT_Z || feetWorld.Z <= MERGE_Z)
    {
        return Route::Undecided;
    }
    return feetWorld.X < 0 ? Route::Short : Route::Long;
}

[[nodiscard]] bool FollowWaypoints(ludus::foundation::BorrowedView<const math::Vector3d> waypoints,
                                   float64 metres,
                                   usize& inoutIndex,
                                   math::Vector3d& inoutFeetWorld) noexcept
{
    if (inoutIndex == waypoints.GetSize())
    {
        return true;
    }
    const math::Vector3d targetWorld = waypoints[inoutIndex];
    const math::Vector3d offsetWorld = targetWorld - inoutFeetWorld;
    const float64 distance = math::Sqrt(math::Dot(offsetWorld, offsetWorld));
    if (distance <= metres)
    {
        inoutFeetWorld = targetWorld;
        ++inoutIndex;
    }
    else
    {
        inoutFeetWorld = inoutFeetWorld + offsetWorld * (metres / distance);
    }
    return inoutIndex == waypoints.GetSize();
}
} // namespace

bool TrailState::HasResolvedShutter() const noexcept
{
    return Shutter == ShutterPhase::Repaired || Shutter == ShutterPhase::FuelSpent;
}

bool TrailState::HasDraft() const noexcept
{
    return Shutter != ShutterPhase::Idle && Shutter != ShutterPhase::Repaired;
}

bool TrailState::DoesPlayerNeedRest() const noexcept
{
    if (Phase != ChapterPhase::FirstLeg)
    {
        return doesPlayerNeedRest;
    }
    return hasArrivedTogether == true && hasSteppedWithBag == true;
}

bool TrailState::DoesCompanionNeedRest() const noexcept
{
    if (Phase != ChapterPhase::FirstLeg)
    {
        return doesCompanionNeedRest;
    }
    return hasArrivedTogether == true && Holder == BagHolder::Companion;
}

math::Vector3d TrailState::GetBagPosition(const Player& player) const noexcept
{
    if (Holder == BagHolder::Companion)
    {
        return CompanionFeetWorld + math::Vector3d{0.36, 0.86, 0};
    }
    math::Vector3 forwardWorld{0, 0, -1};
    (void)camera::TryComputeMovementForward(player.Look, forwardWorld);
    const math::Vector3d rightWorld{-forwardWorld.Z, 0, forwardWorld.X};
    const math::Vector3d forward{forwardWorld.X, 0, forwardWorld.Z};
    const float64 carryHeight = player.isCrouched == true ? 0.46 : 0.9;
    return player.FeetWorld + rightWorld * 0.42 + forward * 0.26 + math::Vector3d{0, carryHeight, 0};
}

void Trail::Reset(const Room& room, Player& outPlayer) noexcept
{
    outPlayer = Player{ .FeetWorld = room.GetPlayerStartWorld() };
    mState = TrailState{ .CompanionFeetWorld = room.GetCompanionStartWorld(), .Profile = mState.Profile };
    mState.GirlFeetWorld = room.GetChapter().GirlStartWorld;
    mHasChapter = room.GetChapter().isEnabled;
    mShutterSecondsRemaining = 0;
    mBraceWaypoint = 0;
    mApproachWaypoint = 0;
    mRouteWaypoint = 0;
    mLastStepResult = StepUpResult::Accepted;
    mGirlWaypoint = 0;
    mNextCompanionWaypoint = 0;
    mReservedBaseCost = 0;
    mReservedPauseCost = 0;
    mSecondLegSpent = 0;
    mHasPaidPause = false;
}

const TrailState& Trail::GetState() const noexcept
{
    return mState;
}

void Trail::resolveShutter(ShutterPhase outcome) noexcept
{
    mState.Shutter = outcome;
    if (outcome == ShutterPhase::Repaired)
    {
        mState.Cord = RepairCord::Used;
    }
    else
    {
        mState.Fuel -= MISSED_SHUTTER_FUEL_COST;
    }
}

void Trail::updateShelter(const Room& room, const Controls& controls, const Player& player) noexcept
{
    const math::Vector3d centerWorld = room.GetShutterCenterWorld();
    const bool isOutside = player.FeetWorld.Z <= REFUGE_EXIT_Z;
    const bool isInReach = IsWithinHorizontalReach(player, centerWorld, SHUTTER_REACH_METRES);
    if (isOutside == true || (mState.Shutter == ShutterPhase::PlayerBracing && isInReach == false))
    {
        resolveShutter(ShutterPhase::FuelSpent);
        return;
    }

    const bool isAimingAtCord =
        mState.Cord == RepairCord::OnShelf &&
        room.IsAimingAt(player, room.GetRepairCordWorld(), CORD_AIM_RADIUS_METRES, SHUTTER_REACH_METRES) == true;
    const bool shouldCollect = isAimingAtCord == true && controls.shouldInteract == true;
    if (shouldCollect == true)
    {
        mState.Cord = RepairCord::Carried;
    }

    if (mState.Shutter == ShutterPhase::Idle)
    {
        const bool isAtDoor =
            player.FeetWorld.Z <= DOOR_APPROACH_Z && math::Abs(player.FeetWorld.X) <= DOOR_HALF_WIDTH_METRES;
        if (isAtDoor == false && IsWithinHorizontalReach(player, centerWorld, GUST_TRIGGER_REACH_METRES) == false)
        {
            mState.Hint = isAimingAtCord == true && shouldCollect == false
                              ? TrailHint::CollectCord
                              : (mState.Cord == RepairCord::OnShelf ? TrailHint::FindCord : TrailHint::ApproachShutter);
            return;
        }
        mState.Shutter = ShutterPhase::Gust;
        mShutterSecondsRemaining = GUST_SECONDS;
    }

    mShutterSecondsRemaining -= TICK_SECONDS;
    if (mShutterSecondsRemaining <= 0)
    {
        resolveShutter(ShutterPhase::FuelSpent);
        return;
    }

    const bool isAimingAtShutter =
        isInReach == true &&
        room.IsAimingAt(player, centerWorld, SHUTTER_AIM_RADIUS_METRES, SHUTTER_REACH_METRES) == true;
    const bool shouldUse = controls.shouldInteract == true && shouldCollect == false;
    switch (mState.Shutter)
    {
        case ShutterPhase::Gust:
            if (shouldUse == true && isAimingAtShutter == true)
            {
                mState.Shutter = ShutterPhase::PlayerBracing;
                mShutterSecondsRemaining += PLAYER_BRACE_EXTENSION_SECONDS;
                mState.Hint = TrailHint::AskCompanionToBrace;
            }
            else
            {
                mState.Hint = isAimingAtShutter == true ? TrailHint::BraceShutter : TrailHint::GustApproach;
            }
            break;
        case ShutterPhase::PlayerBracing:
            mState.Hint = TrailHint::AskCompanionToBrace;
            if (shouldUse == true)
            {
                mState.Shutter = ShutterPhase::CompanionApproaching;
                mShutterSecondsRemaining = math::Max(mShutterSecondsRemaining, COMPANION_BRACE_SECONDS);
                mState.Hint = TrailHint::WaitForBrace;
            }
            break;
        case ShutterPhase::CompanionApproaching: {
            math::Vector3d stationWorld = centerWorld + COMPANION_BRACE_OFFSET_WORLD;
            stationWorld.Y = room.GetCompanionStartWorld().Y;
            const math::Vector3d braceWaypoints[]{stationWorld};
            const float64 step = COMPANION_SPEED_METRES_PER_SECOND * TICK_SECONDS;
            if (FollowWaypoints(braceWaypoints, step, mBraceWaypoint, mState.CompanionFeetWorld) == true)
            {
                mState.Shutter = ShutterPhase::CompanionBracing;
                mState.Hint = mState.Cord == RepairCord::Carried ? TrailHint::TieShutter : TrailHint::NeedCord;
            }
            break;
        }
        case ShutterPhase::CompanionBracing:
            mState.Hint = mState.Cord == RepairCord::Carried ? TrailHint::TieShutter : TrailHint::NeedCord;
            if (shouldUse == true && isAimingAtShutter == true && mState.Cord == RepairCord::Carried)
            {
                resolveShutter(ShutterPhase::Repaired);
            }
            break;
        default:
            break;
    }
    if (isAimingAtCord == true && shouldCollect == false)
    {
        mState.Hint = TrailHint::CollectCord;
    }
}

void Trail::updateBagExchange(const Room& room,
                              const Controls& controls,
                              const Player& player,
                              BagExchangeAction action) noexcept
{
    BagExchange& exchange = mState.Exchange;
    if (mState.SelectedRoute != Route::Undecided || player.FeetWorld.Z > REFUGE_EXIT_Z ||
        player.FeetWorld.Z < FORK_EXIT_Z ||
        IsWithinHorizontalReach(player, mState.CompanionFeetWorld, EXCHANGE_REACH_METRES) == false)
    {
        exchange = {};
        return;
    }

    if (exchange.GestureAge < COMPANION_GESTURE_RAISE_TICKS)
    {
        ++exchange.GestureAge;
    }
    const bool isCarryingBag = mState.Holder == BagHolder::Player;
    const CompanionReply proposal = isCarryingBag == true ? CompanionReply::Offer : CompanionReply::GiveBack;

    // Once open, the exchange stays available in reach even if the player looks away.
    if (exchange.hasPendingHandoff == true)
    {
        switch (action)
        {
            case BagExchangeAction::Confirm:
                mState.Holder = isCarryingBag == true ? BagHolder::Companion : BagHolder::Player;
                exchange = { .Reply = isCarryingBag == true ? CompanionReply::Accepted : CompanionReply::Returned };
                break;
            case BagExchangeAction::Decline:
                exchange = { .Reply = CompanionReply::Declined };
                break;
            case BagExchangeAction::Repeat:
                exchange = { .Reply = proposal, .hasPendingHandoff = true, .isRepeating = true };
                break;
            case BagExchangeAction::Demonstrate:
                exchange = { .Reply = CompanionReply::Demonstrate, .hasPendingHandoff = true };
                break;
            case BagExchangeAction::None:
                break;
        }
    }

    const math::Vector3d aimPointWorld = mState.CompanionFeetWorld + math::Vector3d{0, COMPANION_AIM_HEIGHT_METRES, 0};
    if (exchange.hasPendingHandoff == false &&
        room.IsAimingAt(player, aimPointWorld, COMPANION_AIM_RADIUS_METRES, COMPANION_REACH_METRES) == true)
    {
        mState.Hint = mState.Holder == BagHolder::Player ? TrailHint::GiveBag : TrailHint::TakeBag;
        if (controls.shouldInteract == true && action == BagExchangeAction::None)
        {
            exchange = { .Reply = proposal, .hasPendingHandoff = true };
        }
    }
}

void Trail::advanceCompanion(const TrailLedge& ledge) noexcept
{
    const float64 speed = mState.Holder == BagHolder::Companion ? LOADED_COMPANION_SPEED_METRES_PER_SECOND
                                                                : COMPANION_SPEED_METRES_PER_SECOND;
    const float64 step = speed * TICK_SECONDS;
    if (FollowWaypoints(COMPANION_APPROACH, step, mApproachWaypoint, mState.CompanionFeetWorld) == false ||
        mState.SelectedRoute == Route::Undecided)
    {
        return;
    }
    if (mState.SelectedRoute == Route::Short)
    {
        const math::Vector3d shortWaypoints[]{
            {SHORT_CENTER_X, 0, FORK_EXIT_Z},
            ledge.GetFrontWorld(),
            ledge.GetTopWorld(0),
            ledge.GetTopWorld(1),
            {SHORT_CENTER_X, MERGE_Y, MERGE_Z},
            {0.9, MERGE_Y, -16.5},
            {0.9, MERGE_Y, -19.5},
        };
        mState.hasCompanionArrived = FollowWaypoints(shortWaypoints, step, mRouteWaypoint, mState.CompanionFeetWorld);
    }
    else
    {
        mState.hasCompanionArrived = FollowWaypoints(LONG_WAYPOINTS, step, mRouteWaypoint, mState.CompanionFeetWorld);
    }
}

void Trail::applyArrival(const Room& room, const Player& player) noexcept
{
    if (mState.SelectedRoute == Route::Undecided)
    {
        return;
    }
    if (mState.hasCompletedLeg == false && player.FeetWorld.Z <= MERGE_Z)
    {
        const uint32 cost = mState.SelectedRoute == Route::Short ? DAYLIGHT_RULES.ShortCost : DAYLIGHT_RULES.LongCost;
        mState.Daylight -= cost;
        mState.hasCompletedLeg = true;
    }
    if (mState.hasCompletedLeg == true && IsInHut(player.FeetWorld) == true)
    {
        mState.hasArrivedTogether =
            mState.hasCompanionArrived == true && (mHasChapter == false || mState.hasGirlArrived == true);
        mState.Hint = mState.hasArrivedTogether == true ? TrailHint::Arrived : TrailHint::WaitAtHut;
        if (mState.hasArrivedTogether == true && room.GetChapter().isEnabled == true)
        {
            mState.doesPlayerNeedRest = mState.DoesPlayerNeedRest();
            mState.doesCompanionNeedRest = mState.DoesCompanionNeedRest();
            recordArrival(OnwardRoute::Undecided, DAYLIGHT_RULES.Initial - mState.Daylight);
            mState.Phase = ChapterPhase::MaintenanceHut;
            mState.Exchange = {};
            mState.Hint = TrailHint::PlanDeparture;
        }
    }
}

namespace
{
constexpr float64 CHAPTER_REACH_METRES = 1.25;
constexpr float64 PLAN_REACH_METRES = 2.5;
constexpr float64 ACTOR_WAYPOINT_REACH_METRES = 0.08;
constexpr float32 ACTOR_WALK_FRACTION = 0.65F;
constexpr float64 ARRIVAL_VERTICAL_REACH_METRES = 1;
constexpr float64 ARRIVAL_REACH_METRES = 2;
constexpr math::Vector3d COMPANION_SLOT_WORLD{-0.85, 0, 1.4};
constexpr math::Vector3d GIRL_SLOT_WORLD{0.45, 0, 1.4};

[[nodiscard]] bool IsNear(math::Vector3d aWorld, math::Vector3d bWorld, float64 reach) noexcept
{
    const float64 x = aWorld.X - bWorld.X;
    const float64 z = aWorld.Z - bWorld.Z;
    return x * x + z * z <= reach * reach && math::Abs(aWorld.Y - bWorld.Y) <= ARRIVAL_VERTICAL_REACH_METRES;
}

[[nodiscard]] bool
WalkActor(const Room& room, math::Vector3d targetWorld, math::Vector3d& inoutFeetWorld, bool& outHasReached) noexcept
{
    const float64 x = targetWorld.X - inoutFeetWorld.X;
    const float64 z = targetWorld.Z - inoutFeetWorld.Z;
    const float64 distance = std::hypot(x, z);
    outHasReached = IsNear(inoutFeetWorld, targetWorld, ACTOR_WAYPOINT_REACH_METRES);
    if (outHasReached == true || distance == 0)
    {
        return true;
    }
    Player actor{ .FeetWorld = inoutFeetWorld };
    if (room.Step(
            {
                .Forward = static_cast<float32>(-z / distance) * ACTOR_WALK_FRACTION,
                .Right = static_cast<float32>(x / distance) * ACTOR_WALK_FRACTION,
            },
            actor) == false)
    {
        return false;
    }
    inoutFeetWorld = actor.FeetWorld;
    return true;
}
} // namespace

bool Trail::advanceGirl(const Room& room) noexcept
{
    if (mHasChapter == false || mState.SelectedRoute == Route::Undecided || mState.hasGirlArrived == true)
    {
        return true;
    }
    // The signed bypass is the girl's safe first-leg passage, including on the adult's short route.
    constexpr usize APPROACH_COUNT = sizeof(COMPANION_APPROACH) / sizeof(COMPANION_APPROACH[0]);
    constexpr usize ROUTE_COUNT = sizeof(LONG_WAYPOINTS) / sizeof(LONG_WAYPOINTS[0]);
    math::Vector3d targetWorld = mGirlWaypoint < APPROACH_COUNT ? COMPANION_APPROACH[mGirlWaypoint]
                                                                : LONG_WAYPOINTS[mGirlWaypoint - APPROACH_COUNT];
    if (mGirlWaypoint == APPROACH_COUNT + ROUTE_COUNT - 1)
    {
        targetWorld.X = -targetWorld.X;
    }
    bool hasReached = false;
    if (WalkActor(room, targetWorld, mState.GirlFeetWorld, hasReached) == false)
    {
        return false;
    }
    if (hasReached == true)
    {
        ++mGirlWaypoint;
        mState.hasGirlArrived = mGirlWaypoint == APPROACH_COUNT + ROUTE_COUNT;
    }
    return true;
}

void Trail::recordArrival(OnwardRoute nextRoute, uint32 spent) noexcept
{
    if (mState.CompletedCount >= CHAPTER_LEG_COUNT)
    {
        return;
    }
    mState.Ledger[mState.CompletedCount++] =
    {
        .Profile = mState.Profile,
        .Holder = mState.Holder,
        .FirstRoute = mState.SelectedRoute,
        .NextRoute = nextRoute,
        .Shutter = mState.Shutter,
        .Cord = mState.Cord,
        .Day = mState.Day,
        .Daylight = mState.Daylight,
        .Fuel = mState.Fuel,
        .DaylightSpent = spent,
        .doesPlayerNeedRest = mState.DoesPlayerNeedRest(),
        .doesCompanionNeedRest = mState.DoesCompanionNeedRest(),
    };
}

bool Trail::stepChapter(const Room& room,
                        const Controls& controls,
                        Player& inoutPlayer,
                        std::optional<PlayableProfile> selection,
                        BagExchangeAction action) noexcept
{
    const ChapterLayout& layout = room.GetChapter();
    const Player previous = inoutPlayer;
    if (room.Step(controls, inoutPlayer) == false)
    {
        return false;
    }
    if (mState.Phase == ChapterPhase::LowerShelter)
    {
        mState.Hint = TrailHint::LowerShelter;
        return true;
    }
    if (mState.Phase == ChapterPhase::MaintenanceHut)
    {
        // A route starts only through the displayed confirmation in the hut.
        if (IsInHut(inoutPlayer.FeetWorld) == false)
        {
            inoutPlayer.FeetWorld = previous.FeetWorld;
            inoutPlayer.VerticalSpeed = previous.VerticalSpeed;
        }
        const bool canPlan = IsNear(inoutPlayer.FeetWorld, layout.DepartureWorld, PLAN_REACH_METRES);
        const bool canCheckMap = room.IsAimingAt(inoutPlayer, layout.MapWorld, CHAPTER_REACH_METRES, PLAN_REACH_METRES);
        mState.Hint = canCheckMap == true && mState.hasVerifiedMarkedLine == false ? TrailHint::VerifyMarker
                                                                                   : TrailHint::PlanDeparture;
        if (canPlan == false)
        {
            mState.OfferedRoute = OnwardRoute::Undecided;
            return true;
        }
        if (controls.shouldInteract == true && canCheckMap == true)
        {
            mState.hasVerifiedMarkedLine = true;
        }
        if (selection.has_value() == true)
        {
            mState.OfferedRoute = *selection == PlayableProfile::Widow ? OnwardRoute::Marked : OnwardRoute::Service;
        }
        if (action == BagExchangeAction::Decline)
        {
            mState.OfferedRoute = OnwardRoute::Undecided;
        }
        if (action == BagExchangeAction::Demonstrate && mState.hasRestedOvernight == false)
        {
            // Minimal cold-rest escape for route admission; richer shelter choices belong to #24.
            mState.hasRestedOvernight = true;
            ++mState.Day;
            mState.Daylight = DAYLIGHT_RULES.Initial;
            mState.doesPlayerNeedRest = false;
            mState.doesCompanionNeedRest = false;
            mState.OfferedRoute = OnwardRoute::Undecided;
            mState.Hint = TrailHint::Overnight;
            return true;
        }
        const OnwardRoute offered = mState.OfferedRoute;
        if (offered == OnwardRoute::Undecided)
        {
            return true;
        }
        const uint32 baseCost = offered == OnwardRoute::Marked ? MARKED_LINE_COST : SERVICE_PATH_COST;
        const uint32 pauseCost =
            mState.DoesPlayerNeedRest() == true || mState.DoesCompanionNeedRest() == true ? FATIGUE_PAUSE_COST : 0;
        if (offered == OnwardRoute::Marked && mState.hasVerifiedMarkedLine == false)
        {
            mState.Hint = TrailHint::NeedsMarker;
        }
        else if (baseCost + pauseCost > mState.Daylight)
        {
            mState.Hint = TrailHint::InsufficientDaylight;
        }
        else
        {
            mState.Hint = offered == OnwardRoute::Marked ? TrailHint::MarkedPreview : TrailHint::ServicePreview;
            if (action == BagExchangeAction::Confirm)
            {
                mState.Phase = ChapterPhase::SecondLeg;
                mState.NextRoute = offered;
                mState.OfferedRoute = OnwardRoute::Undecided;
                mState.ReservedDaylight = baseCost + pauseCost;
                mReservedBaseCost = baseCost;
                mReservedPauseCost = pauseCost;
                mState.hasArrivedTogether = false;
                mState.hasGirlArrived = false;
                mState.hasCompanionArrived = false;
                mState.Exchange = {};
                mGirlWaypoint = 0;
                mNextCompanionWaypoint = 0;
                mState.Hint = TrailHint::FollowOnward;
            }
        }
        return true;
    }

    mState.Hint = TrailHint::FollowOnward;
    const bool isPauseRequired = mReservedPauseCost > 0 && mHasPaidPause == false;
    if (isPauseRequired == true && IsNear(inoutPlayer.FeetWorld, layout.AlcoveWorld, CHAPTER_REACH_METRES) == true)
    {
        mState.Hint = TrailHint::RestAtAlcove;
        if (controls.shouldInteract == true)
        {
            mState.Daylight -= mReservedPauseCost;
            mState.ReservedDaylight -= mReservedPauseCost;
            mSecondLegSpent += mReservedPauseCost;
            mState.doesPlayerNeedRest = false;
            mState.doesCompanionNeedRest = false;
            mHasPaidPause = true;
        }
    }
    const math::Vector3d* pointsWorld =
        mState.NextRoute == OnwardRoute::Marked ? layout.MarkedWorld : layout.ServiceWorld;
    const usize count = mState.NextRoute == OnwardRoute::Marked ? layout.MarkedCount : layout.ServiceCount;
    const auto advance = [&](usize& inoutWaypoint,
                             math::Vector3d& inoutFeetWorld,
                             bool& outHasArrived,
                             math::Vector3d slotOffsetWorld) noexcept {
        const math::Vector3d targetWorld =
            (inoutWaypoint < count ? pointsWorld[inoutWaypoint] : layout.ArrivalWorld) + slotOffsetWorld;
        bool hasReached = false;
        if (WalkActor(room, targetWorld, inoutFeetWorld, hasReached) == false)
        {
            return false;
        }
        if (hasReached == true)
        {
            // All actors pause at the same authored alcove before completing the leg.
            if (isPauseRequired == true && IsNear(targetWorld, layout.AlcoveWorld, CHAPTER_REACH_METRES) == true)
            {
                return true;
            }
            if (inoutWaypoint < count)
            {
                ++inoutWaypoint;
            }
            else
            {
                outHasArrived = true;
            }
        }
        return true;
    };
    if (advance(mNextCompanionWaypoint, mState.CompanionFeetWorld, mState.hasCompanionArrived, COMPANION_SLOT_WORLD) ==
            false ||
        advance(mGirlWaypoint, mState.GirlFeetWorld, mState.hasGirlArrived, GIRL_SLOT_WORLD) == false)
    {
        return false;
    }
    if (IsNear(inoutPlayer.FeetWorld, layout.ArrivalWorld, ARRIVAL_REACH_METRES) == true)
    {
        mState.Hint = isPauseRequired == true ? TrailHint::RestAtAlcove : TrailHint::WaitForGroup;
        if ((mReservedPauseCost == 0 || mHasPaidPause == true) && mState.hasCompanionArrived == true &&
            mState.hasGirlArrived == true &&
            IsNear(mState.CompanionFeetWorld, layout.ArrivalWorld, ARRIVAL_REACH_METRES) == true &&
            IsNear(mState.GirlFeetWorld, layout.ArrivalWorld, ARRIVAL_REACH_METRES) == true)
        {
            mState.Daylight -= mReservedBaseCost;
            mState.ReservedDaylight -= mReservedBaseCost;
            mSecondLegSpent += mReservedBaseCost;
            recordArrival(mState.NextRoute, mSecondLegSpent);
            mState.hasArrivedTogether = true;
            mState.Phase = ChapterPhase::LowerShelter;
            mState.Hint = TrailHint::LowerShelter;
        }
    }
    return true;
}

bool Trail::Step(const Room& room,
                 const Controls& controls,
                 Player& inoutPlayer,
                 std::optional<PlayableProfile> profileSelection,
                 BagExchangeAction bagAction) noexcept
{
    if (controls.shouldReset == true)
    {
        Reset(room, inoutPlayer);
        return true;
    }
    if (mState.Phase != ChapterPhase::FirstLeg)
    {
        return stepChapter(room, controls, inoutPlayer, profileSelection, bagAction);
    }
    if (mState.hasArrivedTogether == true)
    {
        return room.Step({ .LookDelta = controls.LookDelta }, inoutPlayer);
    }

    const Player previous = inoutPlayer;
    if (room.Step(controls, inoutPlayer) == false)
    {
        return false;
    }
    if (mState.hasLeftRefuge == false && profileSelection.has_value() == true)
    {
        mState.Profile = *profileSelection;
    }
    mState.hasLeftRefuge = mState.hasLeftRefuge || inoutPlayer.FeetWorld.Z <= REFUGE_EXIT_Z;

    if (mState.HasResolvedShutter() == false)
    {
        updateShelter(room, controls, inoutPlayer);
        if (mState.HasResolvedShutter() == false)
        {
            if (inoutPlayer.wasStandBlocked == true)
            {
                mState.Hint = TrailHint::StandBlocked;
            }
            return true;
        }
    }

    const Route branch = GetBranch(inoutPlayer.FeetWorld);
    const bool isRouteLocked =
        mState.SelectedRoute != Route::Undecided && branch != Route::Undecided && branch != mState.SelectedRoute;
    if (isRouteLocked == true)
    {
        inoutPlayer.FeetWorld = previous.FeetWorld;
        inoutPlayer.VerticalSpeed = previous.VerticalSpeed;
    }
    if (mState.SelectedRoute == Route::Undecided && branch == Route::Long && inoutPlayer.FeetWorld.Z <= LONG_COMMIT_Z)
    {
        mState.SelectedRoute = Route::Long;
    }

    mState.Hint = TrailHint::ContinueRoute;
    math::Vector3d landingWorld;
    const bool isAtStep = mState.SelectedRoute == Route::Undecided &&
                          room.GetLedge().TryGetLanding(inoutPlayer.FeetWorld, landingWorld) == true;
    if (isAtStep == false)
    {
        mLastStepResult = StepUpResult::Accepted;
    }
    const bool isCarryingBag = mState.Holder == BagHolder::Player;
    if (isAtStep == true && isCarryingBag == true && room.GetProfile(mState.Profile).canStepWithBag == false)
    {
        mState.Hint = TrailHint::NeedsFreeHand;
    }
    else if (isAtStep == true)
    {
        if (controls.shouldInteract == true)
        {
            mLastStepResult = room.TryStepUp(landingWorld, inoutPlayer);
            if (mLastStepResult == StepUpResult::QueryFailed)
            {
                return false;
            }
            if (mLastStepResult == StepUpResult::Accepted)
            {
                mState.SelectedRoute = Route::Short;
                mState.hasSteppedWithBag = isCarryingBag;
            }
        }
        if (mState.SelectedRoute == Route::Undecided)
        {
            switch (mLastStepResult)
            {
                case StepUpResult::ObstructedPath:
                    mState.Hint = TrailHint::StepPathBlocked;
                    break;
                case StepUpResult::ObstructedLanding:
                    mState.Hint = TrailHint::LandingBlocked;
                    break;
                default:
                    mState.Hint = isCarryingBag == true ? TrailHint::LoadedStepUp : TrailHint::StepUp;
                    break;
            }
        }
    }
    else if (mState.SelectedRoute == Route::Undecided)
    {
        if (inoutPlayer.FeetWorld.Z > REFUGE_EXIT_Z)
        {
            mState.Hint =
                mState.Shutter == ShutterPhase::Repaired ? TrailHint::ShutterRepaired : TrailHint::ShutterMissed;
        }
        else if (branch == Route::Short)
        {
            mState.Hint = TrailHint::ShortClimb;
        }
        else
        {
            mState.Hint = TrailHint::Fork;
        }
    }
    updateBagExchange(room, controls, inoutPlayer, bagAction);
    if (isRouteLocked == true)
    {
        mState.Hint = TrailHint::RouteLocked;
    }
    if (inoutPlayer.wasStandBlocked == true)
    {
        mState.Hint = TrailHint::StandBlocked;
    }
    advanceCompanion(room.GetLedge());
    if (advanceGirl(room) == false)
    {
        return false;
    }
    applyArrival(room, inoutPlayer);
    return true;
}
} // namespace dolomites
