#include "../src/trail.h"
#include "../src/trail_layout.h"

#include <ludus/foundation/math/scalar.hpp>

#include <cmath>
#include <cstdio>
#include <string_view>

namespace
{
using namespace dolomites;
using namespace dolomites::trail_layout;

struct Playtest final
{
    Room Level;
    Trail Game;
    Player View;

    bool Tick(const Controls& controls = {},
              std::optional<PlayableProfile> profileSelection = std::nullopt,
              BagExchangeAction bagAction = BagExchangeAction::None) noexcept
    {
        return Game.Step(Level, controls, View, profileSelection, bagAction);
    }

    bool Choose(BagExchangeAction action) noexcept
    {
        return Tick({}, std::nullopt, action);
    }

    bool ConfirmHandoff() noexcept
    {
        return Tick({.shouldInteract = true}) && Game.GetState().Exchange.hasPendingHandoff == true &&
               Choose(BagExchangeAction::Confirm);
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

    bool AimAt(math::Vector3d targetWorld) noexcept
    {
        constexpr float64 POINTER_RADIANS_PER_UNIT = 0.0035;
        const math::Vector3 eyeWorld = View.GetEyeWorld();
        const float64 x = targetWorld.X - eyeWorld.X;
        const float64 y = targetWorld.Y - eyeWorld.Y;
        const float64 z = targetWorld.Z - eyeWorld.Z;
        const float64 yaw = std::atan2(-x, -z);
        const float64 pitch = std::atan2(y, std::hypot(x, z));
        return Tick({.LookDelta = {static_cast<float32>((View.Look.Yaw - yaw) / POINTER_RADIANS_PER_UNIT),
                                   static_cast<float32>((View.Look.Pitch - pitch) / POINTER_RADIANS_PER_UNIT)}});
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
            math::Vector3 forwardWorld;
            if (camera::TryComputeMovementForward(View.Look, forwardWorld) != camera::CameraStatus::Success ||
                Tick({.Forward = static_cast<float32>((forwardWorld.X * x + forwardWorld.Z * z) / distance),
                      .Right = static_cast<float32>((-forwardWorld.Z * x + forwardWorld.X * z) / distance)}) == false)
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

bool IsReset(const Playtest& test, PlayableProfile expectedProfile = PlayableProfile::Widow) noexcept
{
    const TrailState& state = test.Game.GetState();
    return test.View.FeetWorld == test.Level.GetPlayerStartWorld() && test.View.Look.Yaw == 0 &&
           test.View.isCrouched == false && state.CompanionFeetWorld == test.Level.GetCompanionStartWorld() &&
           state.Profile == expectedProfile && state.hasLeftRefuge == false && state.hasSteppedWithBag == false &&
           state.Holder == BagHolder::Player && state.SelectedRoute == Route::Undecided &&
           state.Daylight == DAYLIGHT_RULES.Initial && state.Hint == TrailHint::Refuge && state.Fuel == INITIAL_FUEL &&
           state.Shutter == ShutterPhase::Idle && state.Cord == RepairCord::OnShelf && state.HasDraft() == false &&
           state.hasCompletedLeg == false && state.hasCompanionArrived == false && state.hasArrivedTogether == false &&
           state.DoesPlayerNeedRest() == false && state.DoesCompanionNeedRest() == false &&
           state.Exchange.hasPendingHandoff == false && state.Exchange.Reply == CompanionReply::None;
}

constexpr float64 FORK_TEST_Z = 1.70;
constexpr int COMPANION_ARRIVAL_TICKS = 1800;
constexpr usize TERRAIN_GRID_EDGE = 61;
constexpr usize TERRAIN_GRID_SAMPLES = TERRAIN_GRID_EDGE * TERRAIN_GRID_EDGE;
constexpr float64 TERRAIN_SAMPLE_SPACING_METRES = 10;

bool TestTerrain(Playtest& inoutTest) noexcept
{
    const IndexedLandscape& terrain = inoutTest.Level.GetTerrain();
    constexpr usize INDEX_COUNT = (TERRAIN_GRID_EDGE - 1) * (TERRAIN_GRID_EDGE - 1) * 6;
    constexpr float64 FOOTPRINT_METRES = 600;
    constexpr float64 START_X = 18;
    constexpr float64 START_Z = 2.6;
    constexpr float64 START_ELEVATION = -4.007446;
    constexpr float64 EAST_ELEVATION = -7.404334;
    constexpr float64 HEIGHT_TOLERANCE = 0.025;
    constexpr float64 WALK_DISTANCE = 5;
    constexpr float64 DROP_DISTANCE = 0.25;
    constexpr int SETTLE_TICKS = 120;
    if (Require(inoutTest.Level.HasTerrainCollider() == true &&
                    terrain.PositionsWorld.GetSize() == TERRAIN_GRID_SAMPLES &&
                    terrain.Indices.GetSize() == INDEX_COUNT,
                "load the complete authored terrain with a collider") == false)
    {
        return false;
    }
    const math::Vector3 footprint = terrain.PositionsWorld[TERRAIN_GRID_SAMPLES - 1] - terrain.PositionsWorld[0];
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
    const float64 progress = (inoutTest.View.FeetWorld.X - START_X) / TERRAIN_SAMPLE_SPACING_METRES;
    const float64 expectedElevation = START_ELEVATION + progress * (EAST_ELEVATION - START_ELEVATION);
    return Require(math::Abs(inoutTest.View.FeetWorld.Y - expectedElevation) < HEIGHT_TOLERANCE,
                   "walking height follows the interpolated heightmap triangle");
}

bool TestSurroundings(const Room& level) noexcept
{
    const IndexedLandscape& surroundings = level.GetSurroundings();
    const IndexedLandscape& heightmap = level.GetTerrain();
    const IndexedLandscape& details = level.GetLandscapeDetails();
    constexpr usize SOURCE_VERTEX_COUNT = 96440;
    constexpr usize SOURCE_INDEX_COUNT = 566880;
    constexpr uint32 ATLAS_EXTENT = 2048;
    if (Require(surroundings.PositionsWorld.GetSize() == SOURCE_VERTEX_COUNT &&
                    surroundings.Indices.GetSize() == SOURCE_INDEX_COUNT,
                "load the full 18 km indexed landscape within the trail budget") == false ||
        Require(level.GetLandscapeAlbedo().Width == ATLAS_EXTENT && level.GetLandscapeAlbedo().Height == ATLAS_EXTENT &&
                    surroundings.Texcoords.GetSize() == surroundings.PositionsWorld.GetSize() &&
                    heightmap.Texcoords.GetSize() == heightmap.PositionsWorld.GetSize(),
                "map both landscapes to the winter albedo") == false ||
        Require(details.Indices.IsEmpty() == false && details.Texcoords.GetSize() == details.PositionsWorld.GetSize() &&
                    level.GetLandscapeDetailAlbedo().Pixels.IsEmpty() == false,
                "load the textured trail-side details outside the trail-surface budget") == false)
    {
        return false;
    }

    const math::Vector3 northwestWorld = heightmap.PositionsWorld[0];
    const math::Vector3 southeastWorld = heightmap.PositionsWorld[TERRAIN_GRID_SAMPLES - 1];
    constexpr float32 SEAM_TOLERANCE_METRES = 0.001F;
    constexpr usize PERIMETER_VERTICES = 4 * (TERRAIN_GRID_EDGE - 1);
    bool hasMatch[TERRAIN_GRID_SAMPLES]{};
    usize matchedVertices = 0;
    math::Vector3 sceneryOnlyWorld{};
    bool hasSceneryOnlyPoint = false;
    for (usize index = 0; index < surroundings.PositionsWorld.GetSize(); ++index)
    {
        const math::Vector3 positionWorld = surroundings.PositionsWorld[index];
        if (positionWorld.X < northwestWorld.X || positionWorld.X > southeastWorld.X ||
            positionWorld.Z < northwestWorld.Z || positionWorld.Z > southeastWorld.Z)
        {
            if (positionWorld.X > southeastWorld.X && positionWorld.Z > northwestWorld.Z &&
                positionWorld.Z < southeastWorld.Z)
            {
                sceneryOnlyWorld = positionWorld;
                hasSceneryOnlyPoint = true;
            }
            continue;
        }
        const usize x = static_cast<usize>((positionWorld.X - northwestWorld.X) / TERRAIN_SAMPLE_SPACING_METRES + 0.5);
        const usize z = static_cast<usize>((positionWorld.Z - northwestWorld.Z) / TERRAIN_SAMPLE_SPACING_METRES + 0.5);
        const usize vertex = z * TERRAIN_GRID_EDGE + x;
        const math::Vector3 differenceWorld = positionWorld - heightmap.PositionsWorld[vertex];
        const math::Vector2 differenceUv = surroundings.Texcoords[index] - heightmap.Texcoords[vertex];
        constexpr float32 SEAM_UV_TOLERANCE = 0.000001F;
        if (Require(x == 0 || x == TERRAIN_GRID_EDGE - 1 || z == 0 || z == TERRAIN_GRID_EDGE - 1,
                    "scenery leaves the playable heightmap interior open") == false ||
            Require(math::Length(differenceWorld) < SEAM_TOLERANCE_METRES,
                    "surroundings and heightmap meet at their perimeter vertices") == false ||
            Require(math::Length(differenceUv) < SEAM_UV_TOLERANCE,
                    "surroundings and heightmap sample the same colour at their seam") == false)
        {
            return false;
        }
        if (hasMatch[vertex] == false)
        {
            hasMatch[vertex] = true;
            ++matchedVertices;
        }
    }
    constexpr float64 COLLISION_PROBE_START_METRES = 0.25;
    Player probe{
        .FeetWorld = {sceneryOnlyWorld.X, sceneryOnlyWorld.Y + COLLISION_PROBE_START_METRES, sceneryOnlyWorld.Z}};
    if (Require(matchedVertices == PERIMETER_VERTICES, "match all 240 perimeter vertices") == false ||
        Require(hasSceneryOnlyPoint == true && level.Step({}, probe) == false,
                "surrounding scenery supplies no ground collision") == false)
    {
        return false;
    }

    constexpr usize APPROACH_COLUMN = 27;
    const math::Vector3 approachWorld = heightmap.PositionsWorld[TERRAIN_GRID_EDGE + APPROACH_COLUMN];
    Player walker{.FeetWorld = {approachWorld.X, approachWorld.Y + COLLISION_PROBE_START_METRES, approachWorld.Z}};
    constexpr int WALK_TICKS = 500;
    for (int tick = 0; tick < WALK_TICKS; ++tick)
    {
        if (Require(level.Step({.Forward = 1}, walker), "stay in the simulation when reaching the scenery") == false)
        {
            return false;
        }
    }
    constexpr float64 EDGE_TOLERANCE_METRES = 0.3;
    return Require(math::Abs(walker.FeetWorld.Z - northwestWorld.Z) < EDGE_TOLERANCE_METRES,
                   "walking stops at the playable edge");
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

bool TestShutterRepair(Playtest& inoutTest) noexcept
{
    Playtest& test = inoutTest;
    const TrailState& state = test.Game.GetState();
    const math::Vector3d cordWorld = test.Level.GetRepairCordWorld();
    const math::Vector3d shutterWorld = test.Level.GetShutterCenterWorld();
    constexpr float64 SHELF_APPROACH_Z = 7.3;
    constexpr float64 SHUTTER_APPROACH_X = 1.55;
    constexpr float64 SHUTTER_APPROACH_Z = 4.9;
    constexpr int COMPANION_BRACE_TICKS = 100;
    constexpr math::Vector2 BRACED_LOOK_DELTA{40, 12};
    return Require(test.WalkTo(cordWorld.X, SHELF_APPROACH_Z) && test.AimAt(cordWorld) &&
                       state.Hint == TrailHint::CollectCord && test.Tick({.shouldInteract = true}) &&
                       state.Cord == RepairCord::Carried && state.Fuel == INITIAL_FUEL,
                   "take one cord off the shelf") &&
           Require(test.WalkTo(SHUTTER_APPROACH_X, SHELF_APPROACH_Z) &&
                       test.WalkTo(SHUTTER_APPROACH_X, SHUTTER_APPROACH_Z) && test.AimAt(shutterWorld) &&
                       state.Shutter == ShutterPhase::Gust && state.Hint == TrailHint::BraceShutter && state.HasDraft(),
                   "approach and aim at the shutter during the gust") &&
           Require(test.Tick({.shouldInteract = true}) && state.Shutter == ShutterPhase::PlayerBracing,
                   "brace the shutter") &&
           Require(test.Tick({.LookDelta = BRACED_LOOK_DELTA}) && test.View.Look.Pitch < 0 &&
                       state.Shutter == ShutterPhase::PlayerBracing,
                   "turn the view while bracing") &&
           Require(test.Tick({.shouldInteract = true}) && state.Shutter == ShutterPhase::CompanionApproaching &&
                       test.Wait(COMPANION_BRACE_TICKS) && state.Shutter == ShutterPhase::CompanionBracing,
                   "the companion moves in and takes over") &&
           Require(test.AimAt(shutterWorld) && test.Tick({.shouldInteract = true}) &&
                       state.Shutter == ShutterPhase::Repaired && state.Cord == RepairCord::Used &&
                       state.Fuel == INITIAL_FUEL && state.HasDraft() == false,
                   "tie the shutter, use one cord, and stop the draft without spending fuel") &&
           Require(test.Tick({.shouldInteract = true}) && test.Wait(COMPANION_ARRIVAL_TICKS) &&
                       state.Fuel == INITIAL_FUEL && state.Shutter == ShutterPhase::Repaired,
                   "repair resolves once") &&
           Require(test.WalkTo(0, SHUTTER_APPROACH_Z) && test.AimAt({0, EYE_HEIGHT_METRES, 0}), "face the trail again");
}

bool TestMissedShutter(Playtest& inoutTest, bool shouldStepClear) noexcept
{
    Playtest& test = inoutTest;
    const TrailState& state = test.Game.GetState();
    const math::Vector3d shutterWorld = test.Level.GetShutterCenterWorld();
    constexpr float64 SHUTTER_APPROACH_X = 1.55;
    constexpr float64 SHUTTER_APPROACH_Z = 4.9;
    constexpr float64 STEP_CLEAR_Z = 5.8;
    if (Require(test.WalkTo(SHUTTER_APPROACH_X, SHUTTER_APPROACH_Z) && test.AimAt(shutterWorld) &&
                    state.Shutter == ShutterPhase::Gust && state.Fuel == INITIAL_FUEL,
                "begin the gust with full fuel") == false)
    {
        return false;
    }
    if (shouldStepClear == true)
    {
        if (Require(test.Tick({.shouldInteract = true}) && state.Shutter == ShutterPhase::PlayerBracing &&
                        test.WalkTo(SHUTTER_APPROACH_X, STEP_CLEAR_Z),
                    "step clear while bracing") == false)
        {
            return false;
        }
    }
    else if (Require(test.Wait(COMPANION_ARRIVAL_TICKS), "let the gust window expire") == false)
    {
        return false;
    }

    return Require(state.Shutter == ShutterPhase::FuelSpent && state.Fuel == INITIAL_FUEL - MISSED_SHUTTER_FUEL_COST &&
                       state.Cord == RepairCord::OnShelf && state.HasDraft(),
                   "the missed gust leaves a draft and charges one fuel") &&
           Require(test.Tick({.shouldInteract = true}) && test.Wait(COMPANION_ARRIVAL_TICKS) &&
                       state.Shutter == ShutterPhase::FuelSpent &&
                       state.Fuel == INITIAL_FUEL - MISSED_SHUTTER_FUEL_COST,
                   "the missed gust resolves once") &&
           Require(test.WalkTo(0, SHUTTER_APPROACH_Z) && test.AimAt({0, EYE_HEIGHT_METRES, 0}),
                   "face the trail from the refuge doorway");
}

bool TestCompanionExchange(Playtest& inoutTest) noexcept
{
    Playtest& test = inoutTest;
    const TrailState& state = test.Game.GetState();
    const BagExchange& exchange = state.Exchange;
    constexpr math::Vector3d LOOK_AWAY_WORLD{4.0, EYE_HEIGHT_METRES, FORK_TEST_Z};
    constexpr math::Vector3d LOOK_FORWARD_WORLD{0, EYE_HEIGHT_METRES, 0};
    constexpr float64 BEYOND_EXCHANGE_REACH_X = 3.2;

    return Require(test.Tick({.shouldReset = true}) && IsReset(test) && test.WalkTo(0, FORK_TEST_Z) && test.Wait(120),
                   "start at the fork with the player holding the bag") &&
           Require(test.Choose(BagExchangeAction::Confirm) && state.Holder == BagHolder::Player &&
                       exchange.hasPendingHandoff == false,
                   "confirmation needs a pending handoff") &&
           Require(test.Tick({.shouldInteract = true}) && test.Tick({.shouldInteract = true}) &&
                       exchange.Reply == CompanionReply::Offer && exchange.hasPendingHandoff == true &&
                       state.Holder == BagHolder::Player,
                   "opening an offer and pressing use again preserve the holder") &&
           Require(test.AimAt(LOOK_AWAY_WORLD) && test.View.Look.Yaw < 0 && test.Wait(COMPANION_ARRIVAL_TICKS) &&
                       exchange.hasPendingHandoff == true && state.Holder == BagHolder::Player,
                   "a fork offer survives looking away and waiting longer than the shutter window") &&
           Require(test.Choose(BagExchangeAction::Demonstrate) && exchange.Reply == CompanionReply::Demonstrate &&
                       exchange.GestureAge == 0 && state.Holder == BagHolder::Player,
                   "demonstrating the offer plays a gesture and preserves the player holder") &&
           Require(test.Choose(BagExchangeAction::Repeat) && exchange.Reply == CompanionReply::Offer &&
                       exchange.GestureAge == 0 && exchange.isRepeating == true && state.Holder == BagHolder::Player,
                   "repeat restores the offer and preserves the player holder") &&
           Require(test.Choose(BagExchangeAction::Decline) && exchange.Reply == CompanionReply::Declined &&
                       exchange.hasPendingHandoff == false && state.Holder == BagHolder::Player,
                   "declining the offer leaves the bag with the player") &&
           Require(test.AimAt(LOOK_FORWARD_WORLD) && test.ConfirmHandoff() &&
                       exchange.Reply == CompanionReply::Accepted && state.Holder == BagHolder::Companion &&
                       test.Choose(BagExchangeAction::Confirm) && state.Holder == BagHolder::Companion,
                   "confirmation transfers the bag once") &&
           Require(test.Tick({.shouldInteract = true}) && test.Choose(BagExchangeAction::Repeat) &&
                       exchange.Reply == CompanionReply::GiveBack && exchange.isRepeating == true &&
                       state.Holder == BagHolder::Companion,
                   "repeating the return proposal preserves the companion holder") &&
           Require(test.Choose(BagExchangeAction::Demonstrate) && exchange.Reply == CompanionReply::Demonstrate &&
                       exchange.hasPendingHandoff == true && state.Holder == BagHolder::Companion,
                   "demonstrating the return preserves the companion holder") &&
           Require(test.Choose(BagExchangeAction::Confirm) && exchange.Reply == CompanionReply::Returned &&
                       state.Holder == BagHolder::Player,
                   "confirming the return gives the bag back") &&
           Require(test.Tick({.shouldInteract = true}) && exchange.hasPendingHandoff == true &&
                       test.WalkTo(BEYOND_EXCHANGE_REACH_X, FORK_TEST_Z) && test.Choose(BagExchangeAction::Confirm) &&
                       exchange.hasPendingHandoff == false && state.Holder == BagHolder::Player,
                   "walking out of reach dismisses an unconfirmed offer");
}

bool TestLong(Playtest& inoutTest, bool shouldGiveBag) noexcept
{
    Playtest& test = inoutTest;
    const TrailState& state = test.Game.GetState();
    const BagHolder expectedHolder = shouldGiveBag == true ? BagHolder::Companion : BagHolder::Player;
    if (Require(test.WalkTo(0, FORK_TEST_Z) && test.Wait(120) && state.Hint == TrailHint::GiveBag,
                "aim at the companion at the fork") == false ||
        Require(test.ConfirmHandoff() && state.Holder == BagHolder::Companion && state.Hint == TrailHint::TakeBag,
                "give the bag to the companion") == false ||
        Require(test.ConfirmHandoff() && state.Holder == BagHolder::Player,
                "take the same bag back before route commitment") == false)
    {
        return false;
    }
    if (shouldGiveBag == true && Require(test.ConfirmHandoff(), "give the bag for the long route") == false)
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
                       state.hasCompanionArrived == true && state.DoesPlayerNeedRest() == false &&
                       state.DoesCompanionNeedRest() == shouldGiveBag,
                   "both arrive and rest depends on the long-route bag holder");
}

bool TestShort(Playtest& inoutTest, bool shouldCarryBag = false) noexcept
{
    Playtest& test = inoutTest;
    const TrailState& state = test.Game.GetState();
    const float64 stepFrontZ = test.Level.GetLedge().GetFrontWorld().Z;
    const float64 stepTopY = test.Level.GetLedge().GetTopWorld(0).Y;
    const float64 stepApproachZ = stepFrontZ + 0.34;
    if (Require(test.WalkTo(0, FORK_TEST_Z) && test.WalkTo(SHORT_CENTER_X, FORK_TEST_Z) &&
                    test.WalkTo(SHORT_CENTER_X, stepApproachZ) && state.Holder == BagHolder::Player,
                "carry the bag to the short-route ledge") == false)
    {
        return false;
    }
    if (shouldCarryBag == true)
    {
        if (Require(test.Tick({}, PlayableProfile::Widow) && state.Profile == PlayableProfile::Technician &&
                        state.hasLeftRefuge == true && state.Hint == TrailHint::LoadedStepUp,
                    "the technician can step with the bag and cannot switch profiles on the trail") == false)
        {
            return false;
        }
    }
    else
    {
        const math::Vector3d feetBeforeUseWorld = test.View.FeetWorld;
        if (Require(test.Tick({.shouldInteract = true}) && state.Hint == TrailHint::NeedsFreeHand &&
                        state.SelectedRoute == Route::Undecided && state.Daylight == DAYLIGHT_RULES.Initial &&
                        state.hasSteppedWithBag == false && test.View.FeetWorld == feetBeforeUseWorld,
                    "the widow stays below the ledge while carrying the bag") == false ||
            Require(test.WalkTo(SHORT_CENTER_X, FORK_TEST_Z) && test.WalkTo(0, FORK_TEST_Z) && test.ConfirmHandoff() &&
                        state.Holder == BagHolder::Companion,
                    "return from the ledge and hand off the bag") == false ||
            Require(test.WalkTo(SHORT_CENTER_X, FORK_TEST_Z) && test.WalkTo(SHORT_CENTER_X, stepApproachZ) &&
                        state.Hint == TrailHint::StepUp,
                    "free hands expose the assisted step") == false)
        {
            return false;
        }
    }

    constexpr float64 LANDING_TOLERANCE_METRES = 0.01;
    const BagHolder expectedHolder = shouldCarryBag == true ? BagHolder::Player : BagHolder::Companion;
    return Require(test.Tick({.shouldInteract = true}) && state.SelectedRoute == Route::Short &&
                       state.Holder == expectedHolder && state.hasSteppedWithBag == shouldCarryBag &&
                       test.View.FeetWorld.Z < stepFrontZ &&
                       math::Abs(test.View.FeetWorld.Y - stepTopY) < LANDING_TOLERANCE_METRES,
                   "clear the same ledge and land on the upper trail") &&
           Require(state.Daylight == DAYLIGHT_RULES.Initial, "committing the short route leaves daylight intact") &&
           Require(test.WalkTo(SHORT_CENTER_X, MERGE_Z - 0.6) && state.hasCompletedLeg == true &&
                       state.Daylight == DAYLIGHT_RULES.Initial - DAYLIGHT_RULES.ShortCost,
                   "charge the short route when it is completed") &&
           Require(test.WalkTo(0, MERGE_Z - 1.0) && test.WalkTo(0, -19.1) && state.hasArrivedTogether == false &&
                       state.Hint == TrailHint::WaitAtHut && state.DoesPlayerNeedRest() == false,
                   "arriving alone shows the wait prompt") &&
           Require(test.Wait(COMPANION_ARRIVAL_TICKS) && state.Hint == TrailHint::Arrived &&
                       state.hasArrivedTogether == true && state.Holder == expectedHolder &&
                       state.DoesPlayerNeedRest() == shouldCarryBag &&
                       state.DoesCompanionNeedRest() == (expectedHolder == BagHolder::Companion),
                   "hut arrival reports the actual bag holder and who needs rest");
}

bool TestTechnician(Playtest& inoutTest) noexcept
{
    Playtest& test = inoutTest;
    const TrailState& state = test.Game.GetState();
    return Require(test.Tick({.shouldReset = true}) && IsReset(test), "restart before changing profile") &&
           Require(test.Tick({}, PlayableProfile::Technician) && state.Profile == PlayableProfile::Technician &&
                       state.Holder == BagHolder::Player,
                   "select the technician at the refuge") &&
           TestShort(test, true) &&
           Require(test.Tick({.shouldReset = true}) && IsReset(test, PlayableProfile::Technician),
                   "restart keeps the profile and clears route fatigue") &&
           Require(test.Tick({}, PlayableProfile::Widow) && state.Profile == PlayableProfile::Widow,
                   "restart reopens profile selection");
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

bool TestEditedLighting(const char* original, const char* edited) noexcept
{
    Room first;
    Room second;
    if (first.Initialize(Level::Trail, original) == false || second.Initialize(Level::Trail, edited) == false)
    {
        return false;
    }
    const WorldLighting& day = first.GetLighting();
    const WorldLighting& night = second.GetLighting();
    const auto& daySky = day.Atmosphere;
    const auto& nightSky = night.Atmosphere;
    return Require(daySky.IsEnabled == true && nightSky.IsEnabled == true && day.LightCount == 2 &&
                       night.LightCount == 2 && daySky.SunSourceId == day.Lights[0].SourceId,
                   "Atmosphere is wired to both authored directional lights") &&
           Require(daySky.DirectionToSunWorld.Y > 0 && nightSky.DirectionToSunWorld.Y < 0 &&
                       day.Lights[0].Intensity > 0 && night.Lights[0].Intensity == 0,
                   "the saved Earth observer time changes the atmosphere and direct sunlight") &&
           Require(daySky.Celestial.DirectionToMoonWorld != nightSky.Celestial.DirectionToMoonWorld &&
                       daySky.Celestial.LunarAngularRadiusRadians > 0 &&
                       nightSky.Celestial.LunarAngularRadiusRadians == 0 && night.Lights[1].Intensity == 0,
                   "the Earth observer moves the Moon and disabling the light removes its disk and illumination") &&
           Require(daySky.Celestial.StarRadiance > 0 && nightSky.Celestial.StarRadiance == 0,
                   "the saved Atmosphere star switch controls the star field");
}
} // namespace

int main(int argumentCount, const char* arguments[])
{
    if (argumentCount == 4 && std::string_view{arguments[1]} == "--lighting")
    {
        return TestEditedLighting(arguments[2], arguments[3]) == true ? 0 : 1;
    }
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
        TestTerrain(test) == false || TestSurroundings(test.Level) == false ||
        Require(test.Tick({.shouldReset = true}) && IsReset(test), "start at the refuge") == false ||
        TestCrouch(test) == false ||
        Require(test.Tick({.shouldReset = true}) && IsReset(test), "restart after crouching and looking") == false ||
        TestShutterRepair(test) == false || TestShort(test) == false ||
        Require(test.Game.GetState().Fuel == INITIAL_FUEL, "short route preserves two fuel after repair") == false ||
        Require(test.Tick({.shouldReset = true}) && IsReset(test), "restart after short-route arrival") == false ||
        TestShutterRepair(test) == false || TestLong(test, false) == false ||
        Require(test.Game.GetState().Fuel == INITIAL_FUEL, "long route preserves two fuel after repair") == false ||
        Require(test.Tick({.shouldReset = true}) && IsReset(test), "restart after long-route arrival") == false ||
        TestMissedShutter(test, true) == false || TestShort(test) == false ||
        Require(test.Game.GetState().Fuel == INITIAL_FUEL - MISSED_SHUTTER_FUEL_COST,
                "short route carries one fuel after stepping clear") == false ||
        Require(test.Tick({.shouldReset = true}) && IsReset(test), "restart after spending fuel") == false ||
        TestMissedShutter(test, false) == false || TestLong(test, true) == false ||
        Require(test.Game.GetState().Fuel == INITIAL_FUEL - MISSED_SHUTTER_FUEL_COST,
                "long route carries one fuel after timing out") == false ||
        TestTechnician(test) == false || TestCompanionExchange(test) == false)
    {
        return 1;
    }
    std::puts("Passed terrain collision, crouch clearance, both profiles, profile locking, bag handoff, both routes, "
              "companion choices, arrival fatigue, shutter outcomes, and restart.");
    return 0;
}
