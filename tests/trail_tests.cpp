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
    return test.View.FeetWorld == test.Level.GetPlayerStartWorld() && test.View.Look.Yaw == 0 &&
           test.View.isCrouched == false && state.CompanionFeetWorld == test.Level.GetCompanionStartWorld() &&
           state.Holder == BagHolder::Widow && state.SelectedRoute == Route::Undecided &&
           state.Daylight == DAYLIGHT_RULES.Initial && state.Hint == TrailHint::Refuge &&
           state.hasCompletedLeg == false && state.hasCompanionArrived == false && state.hasArrivedTogether == false &&
           state.DoesCompanionNeedRest() == false;
}

constexpr float64 FORK_TEST_Z = 1.70;
constexpr int COMPANION_ARRIVAL_TICKS = 1800;

bool TestTerrain(Playtest& inoutTest) noexcept
{
    const TerrainGeometry& terrain = inoutTest.Level.GetTerrain();
    constexpr usize GRID_EDGE = 61;
    constexpr usize INDEX_COUNT = (GRID_EDGE - 1) * (GRID_EDGE - 1) * 6;
    constexpr float64 FOOTPRINT_METRES = 600;
    constexpr float64 SAMPLE_SPACING_METRES = 10;
    constexpr float64 START_X = 18;
    constexpr float64 START_Z = 2.6;
    constexpr float64 START_ELEVATION = -4.007446;
    constexpr float64 EAST_ELEVATION = -7.404334;
    constexpr float64 HEIGHT_TOLERANCE = 0.025;
    constexpr float64 WALK_DISTANCE = 5;
    constexpr float64 DROP_DISTANCE = 0.25;
    constexpr int SETTLE_TICKS = 120;
    if (Require(terrain.hasCollider && terrain.PositionsWorld.GetSize() == GRID_EDGE * GRID_EDGE &&
                    terrain.Indices.GetSize() == INDEX_COUNT,
                "load the complete authored terrain with a collider") == false)
    {
        return false;
    }
    const math::Vector3 footprint = terrain.PositionsWorld[GRID_EDGE * GRID_EDGE - 1] - terrain.PositionsWorld[0];
    if (Require(footprint.X == FOOTPRINT_METRES && footprint.Z == FOOTPRINT_METRES,
                "apply the World scale to the terrain mesh") == false)
    {
        return false;
    }

    inoutTest.View.FeetWorld = {START_X, START_ELEVATION + DROP_DISTANCE, START_Z};
    if (Require(inoutTest.Wait(SETTLE_TICKS) &&
                    math::Abs(inoutTest.View.FeetWorld.Y - START_ELEVATION) < HEIGHT_TOLERANCE,
                "land on the imported heightmap beyond the trail decks") == false ||
        Require(inoutTest.WalkTo(START_X + WALK_DISTANCE, START_Z) && inoutTest.Wait(SETTLE_TICKS),
                "walk down the imported slope") == false)
    {
        return false;
    }
    const float64 progress = (inoutTest.View.FeetWorld.X - START_X) / SAMPLE_SPACING_METRES;
    const float64 expectedElevation = START_ELEVATION + progress * (EAST_ELEVATION - START_ELEVATION);
    return Require(math::Abs(inoutTest.View.FeetWorld.Y - expectedElevation) < HEIGHT_TOLERANCE,
                   "walking height follows the interpolated heightmap triangle");
}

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
    const float64 stepFrontZ = test.Level.GetLedge().GetFrontWorld().Z;
    const float64 stepTopY = test.Level.GetLedge().GetTopWorld(0).Y;
    const float64 stepApproachZ = stepFrontZ + 0.34;
    if (Require(test.WalkTo(0, FORK_TEST_Z) && test.WalkTo(SHORT_CENTER_X, FORK_TEST_Z) &&
                    test.WalkTo(SHORT_CENTER_X, stepApproachZ),
                "carry the bag to the short-route ledge") == false ||
        Require(test.Tick({.shouldInteract = true}) && state.Hint == TrailHint::NeedsFreeHand &&
                    state.SelectedRoute == Route::Undecided && state.Daylight == DAYLIGHT_RULES.Initial,
                "the bag prevents the assisted step and leaves the route open") == false ||
        Require(test.WalkTo(SHORT_CENTER_X, FORK_TEST_Z) && test.WalkTo(0, FORK_TEST_Z) &&
                    test.Tick({.shouldInteract = true}) && state.Holder == BagHolder::Companion,
                "return from the ledge and hand off the bag") == false ||
        Require(test.WalkTo(SHORT_CENTER_X, FORK_TEST_Z) && test.WalkTo(SHORT_CENTER_X, stepApproachZ) &&
                    state.Hint == TrailHint::StepUp,
                "free hands expose the assisted step") == false ||
        Require(test.Tick({.shouldInteract = true}) && state.SelectedRoute == Route::Short &&
                    test.View.FeetWorld.Z < stepFrontZ && math::Abs(test.View.FeetWorld.Y - stepTopY) < 0.01,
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
bool MeasureLedge(const char* source, float64& outFrontZ, float64& outStopZ) noexcept
{
    Playtest test;
    if (test.Level.Initialize(Level::Trail, source) == false || test.Tick({.shouldReset = true}) == false ||
        test.WalkTo(0, FORK_TEST_Z) == false || test.WalkTo(SHORT_CENTER_X, FORK_TEST_Z) == false)
    {
        return false;
    }
    outFrontZ = test.Level.GetLedge().GetFrontWorld().Z;
    constexpr float64 POSITION_TOLERANCE = 0.002;
    usize frontTriangles = 0;
    for (const Surface& surface : test.Level.GetSurfaces())
    {
        // Presentation draws every accepted surface. Check the riser triangles in those inputs.
        if (surface.Role == SurfaceRole::Blocker && surface.CornerCount == 3 &&
            math::Abs(surface.CornersWorld[0].Z - outFrontZ) < POSITION_TOLERANCE &&
            math::Abs(surface.CornersWorld[1].Z - outFrontZ) < POSITION_TOLERANCE &&
            math::Abs(surface.CornersWorld[2].Z - outFrontZ) < POSITION_TOLERANCE)
        {
            if (Require(surface.Color.X > surface.Color.Y && surface.Color.Y > surface.Color.Z,
                        "the cooked ledge has its authored timber color") == false)
            {
                return false;
            }
            ++frontTriangles;
        }
    }
    if (Require(frontTriangles == 2, "the visible riser triangles use the World position") == false)
    {
        return false;
    }
    constexpr int WALK_TICKS = 450;
    for (int tick = 0; tick < WALK_TICKS; ++tick)
    {
        if (test.Tick({.Forward = 1}) == false)
        {
            return false;
        }
    }
    outStopZ = test.View.FeetWorld.Z;
    constexpr float64 BODY_CLEARANCE_METRES = 0.262;
    return Require(math::Abs(outStopZ - outFrontZ - BODY_CLEARANCE_METRES) < POSITION_TOLERANCE,
                   "walking stops one body clearance before the drawn ledge") &&
           Require(test.Tick({.shouldReset = true}) && TestShort(test),
                   "bag denial, assisted step and short-route arrival follow this World");
}

bool TestMovedLedge(const char* original, const char* edited) noexcept
{
    float64 originalFrontZ = 0;
    float64 originalStopZ = 0;
    float64 editedFrontZ = 0;
    float64 editedStopZ = 0;
    if (MeasureLedge(original, originalFrontZ, originalStopZ) == false ||
        MeasureLedge(edited, editedFrontZ, editedStopZ) == false)
    {
        return false;
    }
    std::printf("Saved World edit: riser Z %.3f to %.3f, walking stop Z %.3f to %.3f.\n",
                originalFrontZ,
                editedFrontZ,
                originalStopZ,
                editedStopZ);
    constexpr float64 EDIT_DISTANCE_METRES = 0.6;
    constexpr float64 POSITION_TOLERANCE = 0.002;
    return Require(math::Abs(editedFrontZ - originalFrontZ - EDIT_DISTANCE_METRES) < POSITION_TOLERANCE &&
                       math::Abs(editedStopZ - originalStopZ - EDIT_DISTANCE_METRES) < POSITION_TOLERANCE,
                   "rendered ledge and collision stop move the same distance");
}
} // namespace

int main(int argumentCount, const char* arguments[])
{
    if (argumentCount == 3)
    {
        return TestMovedLedge(arguments[1], arguments[2]) == true ? 0 : 1;
    }
    if (argumentCount != 2)
    {
        return 2;
    }
    Playtest test;
    if (Require(test.Level.Initialize(Level::Trail, arguments[1]), "cook the traversal scene") == false ||
        TestTerrain(test) == false ||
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
    std::puts("Passed terrain collision, crouch clearance, bag handoff, both routes, daylight, arrival, companion "
              "rest, and restart.");
    return 0;
}
