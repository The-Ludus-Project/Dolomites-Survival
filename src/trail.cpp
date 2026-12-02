#include "trail.h"

#include "trail_layout.h"

#include <ludus/foundation/math/scalar.hpp>

#include <cmath>

namespace dolomites
{
namespace
{
using namespace trail_layout;

constexpr float32 COMPANION_WALK_FRACTION = 0.75F;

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

[[nodiscard]] LedgeOutcome DescribeStepOutcome(StepUpResult result) noexcept
{
    switch (result)
    {
        case StepUpResult::Accepted:
            return LedgeOutcome::Clear;
        case StepUpResult::ObstructedPath:
            return LedgeOutcome::PathBlocked;
        case StepUpResult::ObstructedLanding:
            return LedgeOutcome::LandingBlocked;
        case StepUpResult::QueryFailed:
            return LedgeOutcome::QueryFailed;
    }
    return LedgeOutcome::QueryFailed;
}

[[nodiscard]] bool WalkActor(const Room& room,
                             math::Vector3d targetWorld,
                             math::Vector3d& inoutFeetWorld,
                             bool& outHasReached,
                             ActorMotion& outMotion,
                             float64& inoutVerticalSpeed,
                             float32 walkFraction) noexcept;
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
    mRecovery.Reset();
    mState = TrailState{ .CompanionFeetWorld = room.GetCompanionStartWorld(), .Profile = mState.Profile };
    mState.GirlFeetWorld = room.GetChapter().GirlStartWorld;
    mHasChapter = room.GetChapter().isEnabled;
    mShutterSecondsRemaining = 0;
    mApproachWaypoint = 0;
    mRouteWaypoint = 0;
    mLastStepResult = StepUpResult::Accepted;
    mLastLedgeRequest = LedgeOutcome::None;
    mFollowGeneration = 0;
    mCompanionVerticalSpeed = 0;
    mGirlVerticalSpeed = 0;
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

bool Trail::tryGetLedgeLanding(const Room& room, const Player& player, math::Vector3d& outLandingWorld) const noexcept
{
    return mState.Phase == ChapterPhase::FirstLeg && mState.HasResolvedShutter() == true &&
           mState.SelectedRoute == Route::Undecided &&
           room.GetLedge().TryGetLanding(player.FeetWorld, outLandingWorld) == true;
}

bool Trail::canStepWithCurrentLoad(const Room& room) const noexcept
{
    return mState.Holder != BagHolder::Player || room.GetProfile(mState.Profile).canStepWithBag == true;
}

LedgePreview Trail::PreviewLedge(const Room& room, const Player& player) const noexcept
{
    LedgePreview preview;
    if (tryGetLedgeLanding(room, player, preview.LandingWorld) == false)
    {
        return preview;
    }
    if (canStepWithCurrentLoad(room) == false)
    {
        preview.Outcome = LedgeOutcome::NeedsFreeHand;
        return preview;
    }
    // Probe the game's current collider and body on a copy. Only Step can commit the route.
    Player candidate = player;
    preview.Outcome = DescribeStepOutcome(room.TryStepUp(preview.LandingWorld, candidate));
    return preview;
}

LedgeOutcome Trail::GetLastLedgeRequest() const noexcept
{
    return mLastLedgeRequest;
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

bool Trail::updateShelter(const Room& room, const Controls& controls, const Player& player) noexcept
{
    const math::Vector3d centerWorld = room.GetShutterCenterWorld();
    const bool isOutside = player.FeetWorld.Z <= REFUGE_EXIT_Z;
    const bool isInReach = IsWithinHorizontalReach(player, centerWorld, SHUTTER_REACH_METRES);
    if (isOutside == true || (mState.Shutter == ShutterPhase::PlayerBracing && isInReach == false))
    {
        resolveShutter(ShutterPhase::FuelSpent);
        return true;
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
            return true;
        }
        mState.Shutter = ShutterPhase::Gust;
        mShutterSecondsRemaining = GUST_SECONDS;
    }

    mShutterSecondsRemaining -= TICK_SECONDS;
    if (mShutterSecondsRemaining <= 0)
    {
        resolveShutter(ShutterPhase::FuelSpent);
        return true;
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
            if (mState.isGroupHeld == true)
            {
                return true;
            }
            bool hasReached = false;
            if (WalkActor(room,
                          stationWorld,
                          mState.CompanionFeetWorld,
                          hasReached,
                          mState.CompanionMotion,
                          mCompanionVerticalSpeed,
                          COMPANION_WALK_FRACTION) == false)
            {
                return false;
            }
            if (mState.CompanionMotion == ActorMotion::Blocked)
            {
                mState.Hint = TrailHint::GroupBlocked;
            }
            if (hasReached == true)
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
    return true;
}

void Trail::updateBagExchange(const Room& room,
                              const Controls& controls,
                              const Player& player,
                              BagExchangeAction action) noexcept
{
    BagExchange& exchange = mState.Exchange;
    const bool isAtFork = mState.Phase == ChapterPhase::FirstLeg && mState.SelectedRoute == Route::Undecided &&
                          player.FeetWorld.Z <= REFUGE_EXIT_Z && player.FeetWorld.Z >= FORK_EXIT_Z;
    const bool isAtSafeHut = mState.Phase == ChapterPhase::MaintenanceHut && IsInHut(player.FeetWorld) == true;
    if ((isAtFork == false && isAtSafeHut == false) ||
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
            mState.GirlExchangeState = {};
            mState.OfferedRoute = OnwardRoute::Undecided;
            exchange = { .Reply = proposal, .hasPendingHandoff = true };
        }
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

[[nodiscard]] bool WalkActor(const Room& room,
                             math::Vector3d targetWorld,
                             math::Vector3d& inoutFeetWorld,
                             bool& outHasReached,
                             ActorMotion& outMotion,
                             float64& inoutVerticalSpeed,
                             float32 walkFraction = ACTOR_WALK_FRACTION) noexcept
{
    const float64 x = targetWorld.X - inoutFeetWorld.X;
    const float64 z = targetWorld.Z - inoutFeetWorld.Z;
    const float64 distance = std::hypot(x, z);
    constexpr float64 WAYPOINT_HEIGHT_TOLERANCE_METRES = 0.2;
    outHasReached = IsNear(inoutFeetWorld, targetWorld, ACTOR_WAYPOINT_REACH_METRES) == true &&
                    math::Abs(inoutFeetWorld.Y - targetWorld.Y) <= WAYPOINT_HEIGHT_TOLERANCE_METRES;
    if (outHasReached == true)
    {
        outMotion = ActorMotion::Waiting;
        return true;
    }
    Player actor{ .FeetWorld = inoutFeetWorld, .VerticalSpeed = inoutVerticalSpeed };
    if (room.Step(
            {
                .Forward = distance > 0 ? static_cast<float32>(-z / distance) * walkFraction : 0,
                .Right = distance > 0 ? static_cast<float32>(x / distance) * walkFraction : 0,
            },
            actor) == false)
    {
        return false;
    }
    const math::Vector3d movedWorld = actor.FeetWorld - inoutFeetWorld;
    constexpr float64 BLOCKED_PROGRESS_SQUARED_METRES = 0.00000001;
    outMotion = math::Dot(movedWorld, movedWorld) <= BLOCKED_PROGRESS_SQUARED_METRES ? ActorMotion::Blocked
                                                                                     : ActorMotion::Walking;
    inoutFeetWorld = actor.FeetWorld;
    inoutVerticalSpeed = actor.VerticalSpeed;
    return true;
}
} // namespace

bool Trail::advanceCompanion(const Room& room) noexcept
{
    if (mState.isGroupHeld == true)
    {
        return true;
    }
    constexpr usize APPROACH_COUNT = sizeof(COMPANION_APPROACH) / sizeof(COMPANION_APPROACH[0]);
    bool hasReached = false;
    if (mApproachWaypoint < APPROACH_COUNT)
    {
        if (WalkActor(room,
                      COMPANION_APPROACH[mApproachWaypoint],
                      mState.CompanionFeetWorld,
                      hasReached,
                      mState.CompanionMotion,
                      mCompanionVerticalSpeed,
                      COMPANION_WALK_FRACTION) == false)
        {
            return false;
        }
        if (hasReached == true)
        {
            ++mApproachWaypoint;
        }
        return true;
    }
    if (mState.SelectedRoute == Route::Undecided || mState.hasCompanionArrived == true)
    {
        return true;
    }
    const TrailLedge& ledge = room.GetLedge();
    const math::Vector3d shortWorld[]{
        {SHORT_CENTER_X, 0, FORK_EXIT_Z},
        ledge.GetFrontWorld(),
        ledge.GetTopWorld(0),
        ledge.GetTopWorld(1),
        {SHORT_CENTER_X, MERGE_Y, MERGE_Z},
        COMPANION_HUT_APPROACH_WORLD,
        COMPANION_HUT_ARRIVAL_WORLD,
    };
    const math::Vector3d* pointsWorld = mState.SelectedRoute == Route::Short ? shortWorld : LONG_WAYPOINTS;
    constexpr usize POINT_COUNT = sizeof(LONG_WAYPOINTS) / sizeof(LONG_WAYPOINTS[0]);
    if (mRouteWaypoint == POINT_COUNT)
    {
        mState.hasCompanionArrived =
            IsNear(mState.CompanionFeetWorld, pointsWorld[POINT_COUNT - 1], ACTOR_WAYPOINT_REACH_METRES);
        mState.CompanionMotion = mState.hasCompanionArrived == true ? ActorMotion::Arrived : ActorMotion::Blocked;
        return true;
    }
    constexpr usize LEDGE_APPROACH_INDEX = 1;
    constexpr usize LEDGE_EXIT_INDEX = 3;
    if (mState.SelectedRoute == Route::Short && mRouteWaypoint == LEDGE_APPROACH_INDEX)
    {
        math::Vector3d landingWorld;
        if (ledge.TryGetLanding(mState.CompanionFeetWorld, landingWorld) == true)
        {
            Player actor{ .FeetWorld = mState.CompanionFeetWorld };
            const StepUpResult result = room.TryStepUp(landingWorld, actor);
            if (result == StepUpResult::QueryFailed)
            {
                return false;
            }
            if (result != StepUpResult::Accepted)
            {
                mState.CompanionMotion = ActorMotion::Blocked;
                return true;
            }
            mState.CompanionFeetWorld = actor.FeetWorld;
            mCompanionVerticalSpeed = actor.VerticalSpeed;
            mRouteWaypoint = LEDGE_EXIT_INDEX;
        }
    }
    if (WalkActor(room,
                  pointsWorld[mRouteWaypoint],
                  mState.CompanionFeetWorld,
                  hasReached,
                  mState.CompanionMotion,
                  mCompanionVerticalSpeed,
                  COMPANION_WALK_FRACTION) == false)
    {
        return false;
    }
    if (hasReached == true)
    {
        ++mRouteWaypoint;
        mState.hasCompanionArrived = mRouteWaypoint == POINT_COUNT;
        if (mState.hasCompanionArrived == true)
        {
            mState.CompanionMotion = ActorMotion::Arrived;
        }
    }
    return true;
}

bool Trail::advanceGirl(const Room& room) noexcept
{
    if (mHasChapter == false || mState.SelectedRoute == Route::Undecided || mState.hasGirlArrived == true ||
        mState.isGroupHeld == true)
    {
        return true;
    }
    // The signed bypass is the girl's safe first-leg passage, including on the adult's short route.
    constexpr usize APPROACH_COUNT = sizeof(COMPANION_APPROACH) / sizeof(COMPANION_APPROACH[0]);
    constexpr usize ROUTE_COUNT = sizeof(LONG_WAYPOINTS) / sizeof(LONG_WAYPOINTS[0]);
    const usize waypoint = math::Min(mGirlWaypoint, APPROACH_COUNT + ROUTE_COUNT - 1);
    math::Vector3d targetWorld =
        waypoint < APPROACH_COUNT ? COMPANION_APPROACH[waypoint] : LONG_WAYPOINTS[waypoint - APPROACH_COUNT];
    if (waypoint == APPROACH_COUNT + ROUTE_COUNT - 1)
    {
        targetWorld.X = -targetWorld.X;
    }
    bool hasReached = false;
    if (WalkActor(room, targetWorld, mState.GirlFeetWorld, hasReached, mState.GirlMotion, mGirlVerticalSpeed) == false)
    {
        return false;
    }
    if (hasReached == true)
    {
        if (mGirlWaypoint < APPROACH_COUNT + ROUTE_COUNT)
        {
            ++mGirlWaypoint;
        }
        mState.hasGirlArrived = mGirlWaypoint == APPROACH_COUNT + ROUTE_COUNT;
        if (mState.hasGirlArrived == true)
        {
            mState.GirlMotion = ActorMotion::Arrived;
        }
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
        .doesGirlNeedRest = mState.doesGirlNeedRest,
        .GirlRestDaylightSpent = mState.GirlRestDaylightSpent,
        .RouteDaylightSpent = nextRoute == OnwardRoute::Undecided ? spent : mReservedBaseCost,
        .AdultPauseDaylightSpent = mHasPaidPause == true ? mReservedPauseCost : 0,
    };
}

RecoveryContext Trail::getRecoveryContext() const noexcept
{
    return
    {
        .Site = mState.Phase == ChapterPhase::LowerShelter ? RecoverySite::Lower : RecoverySite::Maintenance,
        .Resources =
        {
            .Day = mState.Day,
            .Daylight = mState.Daylight,
            .Fuel = mState.Fuel,
            .isPlayerTired = mState.DoesPlayerNeedRest(),
            .isCompanionTired = mState.DoesCompanionNeedRest(),
            .isGirlTired = mState.doesGirlNeedRest,
        },
        .Generation = mFollowGeneration,
    };
}

bool Trail::updateRecovery(const Controls& controls, BagExchangeAction action) noexcept
{
    const bool isLower = mState.Phase == ChapterPhase::LowerShelter;
    const RecoveryChoice request = controls.shouldWarmRecover == true     ? RecoveryChoice::Warm
                                   : controls.shouldRestOvernight == true ? RecoveryChoice::Overnight
                                   : controls.shouldContinueLoad == true
                                       ? (isLower == true ? RecoveryChoice::Finish : RecoveryChoice::Continue)
                                       : RecoveryChoice::None;
    if (request != RecoveryChoice::None)
    {
        mState.OfferedRoute = OnwardRoute::Undecided;
        mState.GirlExchangeState = {};
        mState.Exchange = {};
        mRecovery.Offer(request, getRecoveryContext());
        mState.Recovery = mRecovery.GetState();
        return true; // Opening a proposal can never confirm it in the same input frame.
    }
    if (mRecovery.GetState().hasPending == false)
    {
        return false;
    }
    if (action == BagExchangeAction::Decline)
    {
        mRecovery.Cancel();
    }
    else if (action == BagExchangeAction::Confirm)
    {
        RecoveryResources accepted;
        if (mRecovery.Accept(getRecoveryContext(), accepted) == true)
        {
            mState.Day = accepted.Day;
            mState.Daylight = accepted.Daylight;
            mState.Fuel = accepted.Fuel;
            mState.doesPlayerNeedRest = accepted.isPlayerTired;
            mState.doesCompanionNeedRest = accepted.isCompanionTired;
            mState.doesGirlNeedRest = accepted.isGirlTired;
            if (mRecovery.GetState().Choice == RecoveryChoice::Overnight)
            {
                mState.hasRestedOvernight = true;
            }
        }
    }
    mState.Recovery = mRecovery.GetState();
    return true;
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
        mState.GirlExchangeState = {};
        mState.Hint = TrailHint::LowerShelter;
        if (mRecovery.GetState().hasFinished == true)
        {
            if (controls.shouldNextReportPage == true)
            {
                mState.ReportPage = (mState.ReportPage + 1) % REPORT_PAGE_COUNT;
            }
        }
        else if (IsNear(inoutPlayer.FeetWorld, layout.ArrivalWorld, PLAN_REACH_METRES) == true)
        {
            (void)updateRecovery(controls, action);
        }
        else
        {
            mRecovery.Cancel();
            mState.Recovery = mRecovery.GetState();
        }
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
        mState.Hint = TrailHint::PlanDeparture;
        if (selection.has_value() == true && mState.GirlExchangeState.hasPendingChoice == false &&
            mState.Exchange.hasPendingHandoff == false)
        {
            mState.GirlExchangeState = {};
            mState.Exchange = {};
        }
        // Selecting an actor or route invalidates a shelter proposal before F can act.
        if (controls.shouldInteract == true || selection.has_value() == true || canPlan == false)
        {
            mRecovery.Cancel();
            mState.Recovery = mRecovery.GetState();
        }
        if (updateGirlExchange(room, controls, inoutPlayer, selection, action) == true)
        {
            return true;
        }
        const bool hasPendingBagBeforeUpdate = mState.Exchange.hasPendingHandoff;
        updateBagExchange(room, controls, inoutPlayer, action);
        if (mState.Exchange.hasPendingHandoff == true || hasPendingBagBeforeUpdate == true)
        {
            return true;
        }
        if (canPlan == false)
        {
            mState.OfferedRoute = OnwardRoute::Undecided;
            return true;
        }
        if (updateRecovery(controls, action) == true)
        {
            return true;
        }
        if (selection.has_value() == true)
        {
            mState.OfferedRoute = *selection == PlayableProfile::Widow ? OnwardRoute::Marked : OnwardRoute::Service;
        }
        if (action == BagExchangeAction::Decline)
        {
            mState.OfferedRoute = OnwardRoute::Undecided;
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
                // The route preview explicitly confirms continuing with the current load.
                // Record it only if no other shelter decision has already been accepted.
                if (mRecovery.GetState().Count == 0)
                {
                    mRecovery.Offer(RecoveryChoice::Continue, getRecoveryContext());
                    RecoveryResources accepted;
                    (void)mRecovery.Accept(getRecoveryContext(), accepted);
                    mState.Recovery = mRecovery.GetState();
                }
                mRecovery.Cancel();
                mState.Recovery = mRecovery.GetState();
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
                mState.GirlExchangeState = {};
                ++mFollowGeneration;
                mState.CompanionMotion = ActorMotion::Walking;
                mState.GirlMotion = ActorMotion::Walking;
                mGirlWaypoint = 0;
                mNextCompanionWaypoint = 0;
                mState.Hint = TrailHint::FollowOnward;
            }
        }
        return true;
    }

    mState.Hint = mState.hasRaisedGirlRestCue == true && mState.hasChosenGirlRest == false ? TrailHint::GirlRestCue
                                                                                           : TrailHint::FollowOnward;
    const bool hasConsumedGirl = updateGirlExchange(room, controls, inoutPlayer, selection, action);
    const bool isPauseRequired = mReservedPauseCost > 0 && mHasPaidPause == false;
    if (isPauseRequired == true && IsNear(inoutPlayer.FeetWorld, layout.AlcoveWorld, CHAPTER_REACH_METRES) == true)
    {
        mState.Hint = TrailHint::RestAtAlcove;
        if (controls.shouldInteract == true && hasConsumedGirl == false)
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
                             math::Vector3d slotOffsetWorld,
                             ActorMotion& outMotion,
                             bool isGirl) noexcept {
        if (mState.isGroupHeld == true)
        {
            outMotion = ActorMotion::Held;
            outHasArrived = false;
            return true;
        }
        const math::Vector3d targetWorld =
            (inoutWaypoint < count ? pointsWorld[inoutWaypoint] : layout.ArrivalWorld) + slotOffsetWorld;
        outHasArrived = false;
        bool hasReached = false;
        if (WalkActor(room,
                      targetWorld,
                      inoutFeetWorld,
                      hasReached,
                      outMotion,
                      isGirl == true ? mGirlVerticalSpeed : mCompanionVerticalSpeed) == false)
        {
            return false;
        }
        if (hasReached == true)
        {
            // All actors pause at the same authored alcove before completing the leg.
            if (inoutWaypoint < count && pointsWorld[inoutWaypoint] == layout.AlcoveWorld)
            {
                if (isGirl == true && mState.hasRaisedGirlRestCue == false)
                {
                    mState.hasRaisedGirlRestCue = true;
                    mState.doesGirlNeedRest = true;
                }
                if (isPauseRequired == true || mState.hasChosenGirlRest == false)
                {
                    outMotion = ActorMotion::Waiting;
                    return true;
                }
            }
            if (inoutWaypoint < count)
            {
                ++inoutWaypoint;
            }
            else
            {
                outHasArrived = true;
                outMotion = ActorMotion::Arrived;
            }
        }
        return true;
    };
    if (advance(mNextCompanionWaypoint,
                mState.CompanionFeetWorld,
                mState.hasCompanionArrived,
                COMPANION_SLOT_WORLD,
                mState.CompanionMotion,
                false) == false ||
        advance(mGirlWaypoint, mState.GirlFeetWorld, mState.hasGirlArrived, GIRL_SLOT_WORLD, mState.GirlMotion, true) ==
            false)
    {
        return false;
    }
    if (IsNear(inoutPlayer.FeetWorld, layout.ArrivalWorld, ARRIVAL_REACH_METRES) == true)
    {
        mState.Hint = mState.hasChosenGirlRest == false ? TrailHint::GirlRestCue
                      : isPauseRequired == true         ? TrailHint::RestAtAlcove
                                                        : TrailHint::WaitForGroup;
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
            mState.GirlExchangeState = {};
        }
    }
    if (mState.isGroupHeld == true)
    {
        mState.Hint = TrailHint::GroupHeld;
    }
    else if (mState.CompanionMotion == ActorMotion::Blocked || mState.GirlMotion == ActorMotion::Blocked)
    {
        mState.Hint = TrailHint::GroupBlocked;
    }
    return true;
}

bool Trail::Step(const Room& room,
                 const Controls& controls,
                 Player& inoutPlayer,
                 std::optional<PlayableProfile> profileSelection,
                 BagExchangeAction bagAction) noexcept
{
    mLastLedgeRequest = LedgeOutcome::None;
    if (controls.shouldReset == true)
    {
        Reset(room, inoutPlayer);
        return true;
    }
    if (mRecovery.GetState().hasFinished == false &&
        (controls.shouldHoldGroup == true || controls.shouldRegroup == true))
    {
        mRecovery.Cancel();
        mState.Recovery = mRecovery.GetState();
    }
    updateGroupCommands(controls);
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
        if (updateShelter(room, controls, inoutPlayer) == false)
        {
            return false;
        }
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
    const bool isAtStep = tryGetLedgeLanding(room, inoutPlayer, landingWorld);
    if (isAtStep == false)
    {
        mLastStepResult = StepUpResult::Accepted;
    }
    const bool isCarryingBag = mState.Holder == BagHolder::Player;
    if (isAtStep == true && canStepWithCurrentLoad(room) == false)
    {
        mState.Hint = TrailHint::NeedsFreeHand;
        if (controls.shouldInteract == true)
        {
            mLastLedgeRequest = LedgeOutcome::NeedsFreeHand;
        }
    }
    else if (isAtStep == true)
    {
        if (controls.shouldInteract == true)
        {
            mLastStepResult = room.TryStepUp(landingWorld, inoutPlayer);
            mLastLedgeRequest = DescribeStepOutcome(mLastStepResult);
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
    if (advanceCompanion(room) == false)
    {
        return false;
    }
    if (advanceGirl(room) == false)
    {
        return false;
    }
    applyArrival(room, inoutPlayer);
    if (mState.isGroupHeld == true)
    {
        mState.Hint = TrailHint::GroupHeld;
    }
    else if (mState.CompanionMotion == ActorMotion::Blocked || mState.GirlMotion == ActorMotion::Blocked)
    {
        mState.Hint = TrailHint::GroupBlocked;
    }
    return true;
}
} // namespace dolomites
