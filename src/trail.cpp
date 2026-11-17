#include "trail.h"

#include "trail_layout.h"

#include <ludus/foundation/math/scalar.hpp>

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
    return hasArrivedTogether == true && hasSteppedWithBag == true;
}

bool TrailState::DoesCompanionNeedRest() const noexcept
{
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
    outPlayer = Player{.FeetWorld = room.GetPlayerStartWorld()};
    mState = TrailState{.CompanionFeetWorld = room.GetCompanionStartWorld(), .Profile = mState.Profile};
    mShutterSecondsRemaining = 0;
    mBraceWaypoint = 0;
    mApproachWaypoint = 0;
    mRouteWaypoint = 0;
    mLastStepResult = StepUpResult::Accepted;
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
                exchange = {.Reply = isCarryingBag == true ? CompanionReply::Accepted : CompanionReply::Returned};
                break;
            case BagExchangeAction::Decline:
                exchange = {.Reply = CompanionReply::Declined};
                break;
            case BagExchangeAction::Repeat:
                exchange = {.Reply = proposal, .hasPendingHandoff = true, .isRepeating = true};
                break;
            case BagExchangeAction::Demonstrate:
                exchange = {.Reply = CompanionReply::Demonstrate, .hasPendingHandoff = true};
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
            exchange = {.Reply = proposal, .hasPendingHandoff = true};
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

void Trail::applyArrival(const Player& player) noexcept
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
        mState.hasArrivedTogether = mState.hasCompanionArrived;
        mState.Hint = mState.hasArrivedTogether == true ? TrailHint::Arrived : TrailHint::WaitAtHut;
    }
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
    if (mState.hasArrivedTogether == true)
    {
        return room.Step({.LookDelta = controls.LookDelta}, inoutPlayer);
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
    applyArrival(inoutPlayer);
    return true;
}
} // namespace dolomites
