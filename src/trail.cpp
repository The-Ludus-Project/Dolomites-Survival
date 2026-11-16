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
constexpr float64 COMPANION_AIM_RADIUS_METRES = 0.63;
constexpr float64 COMPANION_AIM_HEIGHT_METRES = 1.26;
constexpr float64 STEP_REACH_METRES = 0.95;
constexpr float64 STEP_SIDE_CLEARANCE_METRES = 0.34;
constexpr float64 STEP_LANDING_DEPTH_METRES = 0.55;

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

[[nodiscard]] bool CanReachStep(const Player& player) noexcept
{
    const math::Vector3d feetWorld = player.FeetWorld;
    const float64 span = ROUTE_HALF_WIDTH - STEP_SIDE_CLEARANCE_METRES;
    return math::Abs(feetWorld.X - SHORT_CENTER_X) < span && feetWorld.Z >= STEP_Z &&
           feetWorld.Z <= STEP_Z + STEP_REACH_METRES;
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

Trail::Trail() noexcept
{
    mState.CompanionFeetWorld = COMPANION_SPAWN_WORLD;
}

void Trail::reset(Player& outPlayer) noexcept
{
    outPlayer = Player{.FeetWorld = PLAYER_SPAWN_WORLD};
    mState = TrailState{.CompanionFeetWorld = COMPANION_SPAWN_WORLD};
    mApproachWaypoint = 0;
    mRouteWaypoint = 0;
    mLastStepResult = StepUpResult::Accepted;
}

const TrailState& Trail::GetState() const noexcept
{
    return mState;
}

void Trail::advanceCompanion() noexcept
{
    const float64 speed = mState.Holder == BagHolder::Companion ? LOADED_COMPANION_SPEED_METRES_PER_SECOND
                                                                : COMPANION_SPEED_METRES_PER_SECOND;
    const float64 step = speed * TICK_SECONDS;
    if (FollowWaypoints(COMPANION_APPROACH, step, mApproachWaypoint, mState.CompanionFeetWorld) == false ||
        mState.SelectedRoute == Route::Undecided)
    {
        return;
    }
    const ludus::foundation::BorrowedView<const math::Vector3d> waypoints =
        mState.SelectedRoute == Route::Short ? ludus::foundation::BorrowedView<const math::Vector3d>{SHORT_WAYPOINTS}
                                             : ludus::foundation::BorrowedView<const math::Vector3d>{LONG_WAYPOINTS};
    mState.hasCompanionArrived = FollowWaypoints(waypoints, step, mRouteWaypoint, mState.CompanionFeetWorld);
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

bool Trail::Step(const Room& room, const Controls& controls, Player& inoutPlayer) noexcept
{
    if (controls.shouldReset == true)
    {
        reset(inoutPlayer);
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
    const bool isAtStep = mState.SelectedRoute == Route::Undecided && CanReachStep(inoutPlayer) == true;
    if (isAtStep == false)
    {
        mLastStepResult = StepUpResult::Accepted;
    }
    if (isAtStep == true && mState.Holder == BagHolder::Widow)
    {
        mState.Hint = TrailHint::NeedsFreeHand;
    }
    else if (isAtStep == true)
    {
        if (controls.shouldInteract == true)
        {
            const math::Vector3d landingWorld{inoutPlayer.FeetWorld.X, STEP_TOP_Y, STEP_Z - STEP_LANDING_DEPTH_METRES};
            mLastStepResult = room.TryStepUp(landingWorld, inoutPlayer);
            if (mLastStepResult == StepUpResult::QueryFailed)
            {
                return false;
            }
            if (mLastStepResult == StepUpResult::Accepted)
            {
                mState.SelectedRoute = Route::Short;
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
                    mState.Hint = TrailHint::StepUp;
                    break;
            }
        }
    }
    else if (mState.SelectedRoute == Route::Undecided)
    {
        if (inoutPlayer.FeetWorld.Z > REFUGE_EXIT_Z)
        {
            mState.Hint = TrailHint::Refuge;
        }
        else if (branch == Route::Short)
        {
            mState.Hint = TrailHint::ShortClimb;
        }
        else
        {
            mState.Hint = TrailHint::Fork;
            const math::Vector3d aimPoint =
                mState.CompanionFeetWorld + math::Vector3d{0, COMPANION_AIM_HEIGHT_METRES, 0};
            if (inoutPlayer.FeetWorld.Z >= FORK_EXIT_Z &&
                room.IsAimingAt(inoutPlayer, aimPoint, COMPANION_AIM_RADIUS_METRES, COMPANION_REACH_METRES) == true)
            {
                if (controls.shouldInteract == true)
                {
                    mState.Holder = mState.Holder == BagHolder::Widow ? BagHolder::Companion : BagHolder::Widow;
                }
                mState.Hint = mState.Holder == BagHolder::Widow ? TrailHint::GiveBag : TrailHint::TakeBag;
            }
        }
    }
    if (isRouteLocked == true)
    {
        mState.Hint = TrailHint::RouteLocked;
    }
    if (inoutPlayer.wasStandBlocked == true)
    {
        mState.Hint = TrailHint::StandBlocked;
    }
    advanceCompanion();
    applyArrival(inoutPlayer);
    return true;
}
} // namespace dolomites
