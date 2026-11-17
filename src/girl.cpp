#include "trail.h"

#include <ludus/foundation/math/scalar.hpp>

namespace dolomites
{
namespace
{
constexpr float64 GIRL_REACH_METRES = 3;
constexpr float64 GIRL_AIM_HEIGHT_METRES = 1;
constexpr float64 GIRL_AIM_RADIUS_METRES = 0.45;
} // namespace

void Trail::updateGroupCommands(const Controls& controls) noexcept
{
    if (controls.shouldHoldGroup == false && controls.shouldRegroup == false)
    {
        return;
    }
    ++mFollowGeneration;
    mState.GirlExchangeState = {};
    mState.Exchange = {};
    mState.OfferedRoute = OnwardRoute::Undecided;
    if (mState.Phase != ChapterPhase::FirstLeg && mState.Phase != ChapterPhase::SecondLeg)
    {
        return;
    }
    mState.isGroupHeld = controls.shouldHoldGroup;
    mState.hasCompanionArrived = false;
    mState.hasGirlArrived = false;
    mState.hasArrivedTogether = false;
    mState.CompanionMotion = mState.isGroupHeld == true ? ActorMotion::Held : ActorMotion::Walking;
    mState.GirlMotion = mState.CompanionMotion;
}

bool Trail::updateGirlExchange(const Room& room,
                               const Controls& controls,
                               const Player& player,
                               std::optional<PlayableProfile> selection,
                               BagExchangeAction action) noexcept
{
    GirlExchange& exchange = mState.GirlExchangeState;
    const math::Vector3d offsetWorld = player.FeetWorld - mState.GirlFeetWorld;
    const bool isInReach = math::Dot(offsetWorld, offsetWorld) <= GIRL_REACH_METRES * GIRL_REACH_METRES;
    const bool isAimingAtGirl = room.IsAimingAt(player,
                                                mState.GirlFeetWorld + math::Vector3d{0, GIRL_AIM_HEIGHT_METRES, 0},
                                                GIRL_AIM_RADIUS_METRES,
                                                GIRL_REACH_METRES);
    const bool isInterrupted = mState.isGroupHeld == true || mState.GirlMotion == ActorMotion::Blocked ||
                               mState.CompanionMotion == ActorMotion::Blocked;
    if (exchange.Cue != GirlCue::None &&
        (isInReach == false || exchange.Phase != mState.Phase || exchange.Generation != mFollowGeneration ||
         isInterrupted == true || (controls.shouldInteract == true && isAimingAtGirl == false)))
    {
        const bool wasPending = exchange.hasPendingChoice;
        exchange = {};
        // A stale confirmation cannot become a departure, handoff, or another actor's command.
        if (wasPending == true)
        {
            return true;
        }
    }
    if (exchange.GestureAge < GIRL_GESTURE_CYCLE_TICKS)
    {
        ++exchange.GestureAge;
    }
    GirlCue cue = GirlCue::None;
    if (mState.Phase == ChapterPhase::MaintenanceHut && mState.hasVerifiedMarkedLine == false)
    {
        cue = GirlCue::Landmark;
    }
    else if (mState.Phase == ChapterPhase::SecondLeg && mState.hasRaisedGirlRestCue == true &&
             mState.hasChosenGirlRest == false)
    {
        cue = GirlCue::Rest;
    }
    if (cue != GirlCue::None && isInReach == true && isAimingAtGirl == true && controls.shouldInteract == true &&
        mState.Exchange.hasPendingHandoff == true)
    {
        mState.Exchange = {};
        mState.OfferedRoute = OnwardRoute::Undecided;
        if (action != BagExchangeAction::None)
        {
            return true;
        }
    }
    if (exchange.hasPendingChoice == false)
    {
        if (cue == GirlCue::None || isInterrupted == true || isInReach == false || isAimingAtGirl == false)
        {
            return false;
        }
        mState.Hint = TrailHint::TalkToGirl;
        if (controls.shouldInteract == true && action == BagExchangeAction::None)
        {
            exchange =
            {
                .Cue = cue,
                .Choice = cue == GirlCue::Landmark ? GirlChoice::VerifyLandmark : GirlChoice::None,
                .Reply = cue == GirlCue::Landmark ? GirlReply::Landmark : GirlReply::Rest,
                .Phase = mState.Phase,
                .Generation = mFollowGeneration,
                .hasPendingChoice = true,
            };
            mState.Exchange = {};
            mState.OfferedRoute = OnwardRoute::Undecided;
            return true;
        }
        return false;
    }
    if (exchange.Cue != cue)
    {
        exchange = {};
        return true;
    }
    if (exchange.Cue == GirlCue::Rest && selection.has_value() == true)
    {
        exchange.Choice = *selection == PlayableProfile::Widow ? GirlChoice::RestHere : GirlChoice::RestLater;
    }
    if (action == BagExchangeAction::Repeat || action == BagExchangeAction::Demonstrate)
    {
        exchange.GestureAge = 0;
        exchange.isRepeating = action == BagExchangeAction::Repeat;
        exchange.isDemonstrating = action == BagExchangeAction::Demonstrate;
        exchange.Reply = exchange.Cue == GirlCue::Landmark ? GirlReply::Landmark : GirlReply::Rest;
        return true;
    }
    if (action == BagExchangeAction::Decline)
    {
        exchange.hasPendingChoice = false;
        exchange.Choice = GirlChoice::None;
        exchange.Reply = GirlReply::Dismissed;
        return true;
    }
    if (action != BagExchangeAction::Confirm || exchange.Choice == GirlChoice::None)
    {
        return true;
    }
    switch (exchange.Choice)
    {
        case GirlChoice::VerifyLandmark:
            mState.hasVerifiedMarkedLine = true;
            exchange.Reply = GirlReply::Verified;
            break;
        case GirlChoice::RestHere:
            if (mState.Daylight < mState.ReservedDaylight || mState.Daylight - mState.ReservedDaylight < GIRL_REST_COST)
            {
                exchange.Reply = GirlReply::Unaffordable;
                return true;
            }
            mState.Daylight -= GIRL_REST_COST;
            mState.GirlRestDaylightSpent = GIRL_REST_COST;
            mSecondLegSpent += GIRL_REST_COST;
            mState.doesGirlNeedRest = false;
            mState.hasChosenGirlRest = true;
            exchange.Reply = GirlReply::Rested;
            break;
        case GirlChoice::RestLater:
            mState.hasChosenGirlRest = true;
            exchange.Reply = GirlReply::Deferred;
            break;
        case GirlChoice::None:
            return true;
    }
    exchange.hasPendingChoice = false;
    exchange.Choice = GirlChoice::None;
    return true;
}
} // namespace dolomites
