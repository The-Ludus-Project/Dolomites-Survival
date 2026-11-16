#include "../src/trail.h"
#include "../src/trail_layout.h"

#include <ludus/foundation/math/scalar.hpp>

#include <cstdio>

namespace
{
using namespace dolomites;
using namespace dolomites::trail_layout;

struct Playtest final
{
    Room Level;
    Trail Game;
    Player View;

    bool Tick(const Controls& controls = {}) noexcept
    {
        return Game.Step(Level, controls, View);
    }

    bool Wait(int ticks) noexcept
    {
        for (int tick = 0; tick < ticks; ++tick)
        {
            if (Tick() == false)
            {
                return false;
            }
        }
        return true;
    }

    bool WalkTo(float64 targetX, float64 targetZ) noexcept
    {
        constexpr int MAX_TICKS = 600;
        constexpr float64 REACH_METRES = 0.025;
        for (int tick = 0; tick < MAX_TICKS; ++tick)
        {
            const float64 x = targetX - View.FeetWorld.X;
            const float64 z = targetZ - View.FeetWorld.Z;
            const float64 distance = math::Sqrt(x * x + z * z);
            if (distance <= REACH_METRES)
            {
                return true;
            }
            if (Tick({.Forward = static_cast<float32>(-z / distance), .Right = static_cast<float32>(x / distance)}) ==
                false)
            {
                break;
            }
        }
        std::fprintf(stderr,
                     "Walk to (%.3f, %.3f) stopped at (%.3f, %.3f, %.3f)\n",
                     targetX,
                     targetZ,
                     View.FeetWorld.X,
                     View.FeetWorld.Y,
                     View.FeetWorld.Z);
        return false;
    }
};

bool Require(bool isTrue, const char* scenario) noexcept
{
    if (isTrue == false)
    {
        std::fprintf(stderr, "Failed: %s\n", scenario);
    }
    return isTrue;
}

bool IsReset(const Playtest& test) noexcept
{
    const TrailState& state = test.Game.GetState();
    return test.View.FeetWorld == PLAYER_SPAWN_WORLD && test.View.Look.Yaw == 0 && test.View.isCrouched == false &&
           state.CompanionFeetWorld == COMPANION_SPAWN_WORLD && state.Holder == BagHolder::Widow &&
           state.SelectedRoute == Route::Undecided && state.Daylight == DAYLIGHT_RULES.Initial &&
           state.Hint == TrailHint::Refuge && state.hasCompletedLeg == false && state.hasCompanionArrived == false &&
           state.hasArrivedTogether == false && state.DoesCompanionNeedRest() == false;
}

constexpr float64 FORK_TEST_Z = 1.70;
constexpr int COMPANION_ARRIVAL_TICKS = 1800;

bool TestCrouch(Playtest& inoutTest) noexcept
{
    Playtest& test = inoutTest;
    constexpr float64 SHELF_X = -2.4;
    constexpr float64 OUTSIDE_SHELF_Z = 6.8;
    constexpr float64 UNDER_SHELF_Z = 5.8;
    return Require(test.WalkTo(SHELF_X, OUTSIDE_SHELF_Z), "approach the refuge shelf") &&
           Require(test.Tick({.shouldToggleCrouch = true}) && test.View.isCrouched == true, "enter crouch") &&
           Require(test.WalkTo(SHELF_X, UNDER_SHELF_Z), "walk below standing clearance") &&
           Require(test.Tick({.shouldToggleCrouch = true}) && test.View.isCrouched == true &&
                       test.View.wasStandBlocked == true && test.Game.GetState().Hint == TrailHint::StandBlocked,
                   "standing stays blocked below the shelf") &&
           Require(test.WalkTo(SHELF_X, OUTSIDE_SHELF_Z) && test.Tick({.shouldToggleCrouch = true}) &&
                       test.View.isCrouched == false,
                   "stand again outside the shelf") &&
           Require(test.Tick({.LookDelta = {80, -20}}) && test.View.Look.Yaw < 0 && test.View.Look.Pitch > 0,
                   "mouse-look uses the traversal controller");
}

bool TestLong(Playtest& inoutTest, bool shouldGiveBag) noexcept
{
    Playtest& test = inoutTest;
    const TrailState& state = test.Game.GetState();
    const BagHolder expectedHolder = shouldGiveBag == true ? BagHolder::Companion : BagHolder::Widow;
    if (Require(test.WalkTo(0, FORK_TEST_Z) && test.Wait(120) && state.Hint == TrailHint::GiveBag,
                "aim at the companion at the fork") == false ||
        Require(test.Tick({.shouldInteract = true}) && state.Holder == BagHolder::Companion &&
                    state.Hint == TrailHint::TakeBag,
                "give the bag to the companion") == false ||
        Require(test.Tick({.shouldInteract = true}) && state.Holder == BagHolder::Widow,
                "take the same bag back before route commitment") == false)
    {
        return false;
    }
    if (shouldGiveBag == true &&
        Require(test.Tick({.shouldInteract = true}), "give the bag for the long route") == false)
    {
        return false;
    }
    if (Require(test.WalkTo(LONG_CENTER_X, FORK_TEST_Z), "approach the long trail") == false)
    {
        return false;
    }
    for (const TrailRow& row : LONG_TRAIL)
    {
        if (Require(test.WalkTo(row.CenterX, row.Depth), "walk along the long trail") == false)
        {
            return false;
        }
    }
    return Require(state.SelectedRoute == Route::Long && state.Holder == expectedHolder, "commit the long route") &&
           Require(test.WalkTo(LONG_CENTER_X, MERGE_Z - 0.6) && state.hasCompletedLeg == true &&
                       state.Daylight == DAYLIGHT_RULES.Initial - DAYLIGHT_RULES.LongCost,
                   "charge the long route at the merge") &&
           Require(test.WalkTo(LONG_CENTER_X, MERGE_Z + 0.3) && test.WalkTo(LONG_CENTER_X, MERGE_Z - 0.6) &&
                       state.Daylight == DAYLIGHT_RULES.Initial - DAYLIGHT_RULES.LongCost,
                   "re-entering the merge never charges a second leg") &&
           Require(test.WalkTo(0, MERGE_Z - 1.0) && test.WalkTo(0, -19.1), "enter the hut") &&
           Require(test.Wait(COMPANION_ARRIVAL_TICKS) && state.hasArrivedTogether == true &&
                       state.hasCompanionArrived == true && state.DoesCompanionNeedRest() == shouldGiveBag,
                   "both arrive and rest depends on the long-route bag holder");
}

bool TestShort(Playtest& inoutTest) noexcept
{
    Playtest& test = inoutTest;
    const TrailState& state = test.Game.GetState();
    constexpr float64 STEP_APPROACH_Z = STEP_Z + 0.34;
    if (Require(test.WalkTo(0, FORK_TEST_Z) && test.WalkTo(SHORT_CENTER_X, FORK_TEST_Z) &&
                    test.WalkTo(SHORT_CENTER_X, STEP_APPROACH_Z),
                "carry the bag to the short-route ledge") == false ||
        Require(test.Tick({.shouldInteract = true}) && state.Hint == TrailHint::NeedsFreeHand &&
                    state.SelectedRoute == Route::Undecided && state.Daylight == DAYLIGHT_RULES.Initial,
                "the bag prevents the assisted step and leaves the route open") == false ||
        Require(test.WalkTo(SHORT_CENTER_X, FORK_TEST_Z) && test.WalkTo(0, FORK_TEST_Z) &&
                    test.Tick({.shouldInteract = true}) && state.Holder == BagHolder::Companion,
                "return from the ledge and hand off the bag") == false ||
        Require(test.WalkTo(SHORT_CENTER_X, FORK_TEST_Z) && test.WalkTo(SHORT_CENTER_X, STEP_APPROACH_Z) &&
                    state.Hint == TrailHint::StepUp,
                "free hands expose the assisted step") == false ||
        Require(test.Tick({.shouldInteract = true}) && state.SelectedRoute == Route::Short &&
                    test.View.FeetWorld.Z < STEP_Z && math::Abs(test.View.FeetWorld.Y - STEP_TOP_Y) < 0.01,
                "clear the ledge and land on the upper trail") == false)
    {
        return false;
    }
    return Require(state.Daylight == DAYLIGHT_RULES.Initial, "committing the short route leaves daylight intact") &&
           Require(test.WalkTo(SHORT_CENTER_X, MERGE_Z - 0.6) && state.hasCompletedLeg == true &&
                       state.Daylight == DAYLIGHT_RULES.Initial - DAYLIGHT_RULES.ShortCost,
                   "charge the short route when it is completed") &&
           Require(test.WalkTo(0, MERGE_Z - 1.0) && test.WalkTo(0, -19.1) && state.hasArrivedTogether == false &&
                       state.Hint == TrailHint::WaitAtHut,
                   "arriving alone shows the wait prompt") &&
           Require(test.Wait(COMPANION_ARRIVAL_TICKS) && state.Hint == TrailHint::Arrived &&
                       state.hasArrivedTogether == true && state.DoesCompanionNeedRest() == true,
                   "the companion reaches the hut and needs rest after carrying the bag");
}
} // namespace

int main()
{
    Playtest test;
    if (Require(test.Level.Initialize(Level::Trail), "cook the traversal scene") == false ||
        Require(test.Tick({.shouldReset = true}) && IsReset(test), "start at the refuge") == false ||
        TestCrouch(test) == false ||
        Require(test.Tick({.shouldReset = true}) && IsReset(test), "restart after crouching and looking") == false ||
        TestShort(test) == false ||
        Require(test.Tick({.shouldReset = true}) && IsReset(test), "restart after short-route arrival") == false ||
        TestLong(test, false) == false ||
        Require(test.Tick({.shouldReset = true}) && IsReset(test), "restart after long-route arrival") == false ||
        TestLong(test, true) == false)
    {
        return 1;
    }
    std::puts("Passed crouch clearance, bag handoff, both routes, daylight, arrival, companion rest, and restart.");
    return 0;
}
