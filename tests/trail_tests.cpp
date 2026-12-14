#include "../src/chapter_report.h"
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

    bool TalkToGirl() noexcept
    {
        return AimAt(Game.GetState().GirlFeetWorld + math::Vector3d{0, 1, 0}) && Tick({ .shouldInteract = true }) &&
               Game.GetState().GirlExchangeState.hasPendingChoice == true;
    }

    bool VerifyLandmark() noexcept
    {
        return TalkToGirl() && Choose(BagExchangeAction::Confirm) && Game.GetState().hasVerifiedMarkedLine == true;
    }

    bool ResolveGirlRest(bool shouldRestHere) noexcept
    {
        return Wait(COMPANION_WAIT_TICKS) && TalkToGirl() &&
               Tick({}, shouldRestHere == true ? PlayableProfile::Widow : PlayableProfile::Technician) &&
               Choose(BagExchangeAction::Confirm) && Game.GetState().hasChosenGirlRest == true;
    }
    static constexpr int COMPANION_WAIT_TICKS = 2400;

    bool ConfirmHandoff() noexcept
    {
        return Tick({ .shouldInteract = true }) && Game.GetState().Exchange.hasPendingHandoff == true &&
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
        return Tick(
        {
            .LookDelta = {static_cast<float32>((View.Look.Yaw - yaw) / POINTER_RADIANS_PER_UNIT),
                          static_cast<float32>((View.Look.Pitch - pitch) / POINTER_RADIANS_PER_UNIT)},
        });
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
                Tick(
                {
                    .Forward = static_cast<float32>((forwardWorld.X * x + forwardWorld.Z * z) / distance),
                    .Right = static_cast<float32>((-forwardWorld.Z * x + forwardWorld.X * z) / distance),
                }) == false)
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
constexpr usize TERRAIN_GRID_EDGE = 601;
constexpr usize TERRAIN_GRID_SAMPLES = TERRAIN_GRID_EDGE * TERRAIN_GRID_EDGE;
constexpr float64 TERRAIN_SAMPLE_SPACING_METRES = 1;

bool TestTerrain(Playtest& inoutTest, float64 elevationOffset = 0) noexcept
{
    const IndexedLandscape& terrain = inoutTest.Level.GetTerrain();
    constexpr usize INDEX_COUNT = (TERRAIN_GRID_EDGE - 1) * (TERRAIN_GRID_EDGE - 1) * 6;
    constexpr float64 FOOTPRINT_METRES = 600;
    constexpr float64 START_X = 24;
    constexpr float64 START_Z = 0;
    constexpr float64 START_ELEVATION = -12.656982;
    constexpr float64 EAST_ELEVATION = -13.275635;
    constexpr float64 HEIGHT_TOLERANCE = 0.025;
    constexpr float64 WALK_DISTANCE = 0.5;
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
                "preserve the survey footprint in world metres") == false)
    {
        return false;
    }

    constexpr usize PROBE_COLUMN = 290;
    constexpr usize PROBE_ROW = 341;
    const math::Vector3 sampleWorld = terrain.PositionsWorld[PROBE_ROW * TERRAIN_GRID_EDGE + PROBE_COLUMN];
    const float64 expectedStart = START_ELEVATION + elevationOffset;
    if (Require(sampleWorld.X == START_X && sampleWorld.Z == START_Z &&
                    math::Abs(sampleWorld.Y - expectedStart) < HEIGHT_TOLERANCE,
                "place the rendered survey sample at its saved World elevation") == false)
    {
        return false;
    }
    inoutTest.View.FeetWorld = {START_X, expectedStart + DROP_DISTANCE, START_Z};
    if (Require(inoutTest.Wait(SETTLE_TICKS) &&
                    math::Abs(inoutTest.View.FeetWorld.Y - expectedStart) < HEIGHT_TOLERANCE,
                "land on the imported summit beyond the trail decks") == false ||
        Require(inoutTest.WalkTo(START_X + WALK_DISTANCE, START_Z) && inoutTest.Wait(SETTLE_TICKS),
                "walk down the imported slope") == false)
    {
        return false;
    }
    const float64 progress = (inoutTest.View.FeetWorld.X - START_X) / TERRAIN_SAMPLE_SPACING_METRES;
    const float64 expectedElevation = expectedStart + progress * (EAST_ELEVATION - START_ELEVATION);
    return Require(math::Abs(inoutTest.View.FeetWorld.Y - expectedElevation) < HEIGHT_TOLERANCE,
                   "walking height follows the interpolated summit triangle");
}

bool TestSurroundings(const Room& level) noexcept
{
    const IndexedLandscape& surroundings = level.GetSurroundings();
    const IndexedLandscape& summit = level.GetTerrain();
    const IndexedLandscape& details = level.GetLandscapeDetails();
    constexpr usize SOURCE_VERTEX_COUNT = 98600;
    constexpr usize SOURCE_INDEX_COUNT = 573360;
    constexpr uint32 ATLAS_EXTENT = 2048;
    if (Require(surroundings.PositionsWorld.GetSize() == SOURCE_VERTEX_COUNT &&
                    surroundings.Indices.GetSize() == SOURCE_INDEX_COUNT,
                "load the full 18 km indexed landscape within the trail budget") == false ||
        Require(level.GetLandscapeAlbedo().Width == ATLAS_EXTENT && level.GetLandscapeAlbedo().Height == ATLAS_EXTENT &&
                    surroundings.Texcoords.GetSize() == surroundings.PositionsWorld.GetSize() &&
                    summit.Texcoords.GetSize() == summit.PositionsWorld.GetSize(),
                "map both landscapes to the winter albedo") == false ||
        Require(details.Indices.IsEmpty() == false && details.Texcoords.GetSize() == details.PositionsWorld.GetSize() &&
                    level.GetLandscapeDetailAlbedo().Pixels.IsEmpty() == false,
                "load the textured trail-side details outside the trail-surface budget") == false)
    {
        return false;
    }

    const math::Vector3 northwestWorld = summit.PositionsWorld[0];
    const math::Vector3 southeastWorld = summit.PositionsWorld[TERRAIN_GRID_SAMPLES - 1];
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
        const math::Vector3 differenceWorld = positionWorld - summit.PositionsWorld[vertex];
        const math::Vector3 differenceNormal = surroundings.NormalsWorld[index] - summit.NormalsWorld[vertex];
        constexpr float32 SEAM_NORMAL_TOLERANCE = 0.00001F;
        const math::Vector2 differenceUv = surroundings.Texcoords[index] - summit.Texcoords[vertex];
        constexpr float32 SEAM_UV_TOLERANCE = 0.000001F;
        if (Require(x == 0 || x == TERRAIN_GRID_EDGE - 1 || z == 0 || z == TERRAIN_GRID_EDGE - 1,
                    "scenery leaves the playable summit interior open") == false ||
            Require(math::Length(differenceWorld) < SEAM_TOLERANCE_METRES,
                    "surroundings and summit meet at their perimeter vertices") == false ||
            Require(math::Length(differenceNormal) < SEAM_NORMAL_TOLERANCE,
                    "preserve the summit normals across the scenery seam") == false ||
            Require(math::Length(differenceUv) < SEAM_UV_TOLERANCE,
                    "surroundings and summit sample the same colour at their seam") == false)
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
    Player probe
    {
        .FeetWorld = {sceneryOnlyWorld.X, sceneryOnlyWorld.Y + COLLISION_PROBE_START_METRES, sceneryOnlyWorld.Z},
    };
    if (Require(matchedVertices == PERIMETER_VERTICES, "match all 2400 perimeter vertices") == false ||
        Require(hasSceneryOnlyPoint == true && level.Step({}, probe) == false,
                "surrounding scenery supplies no ground collision") == false)
    {
        return false;
    }

    constexpr usize APPROACH_COLUMN = 280;
    const math::Vector3 approachWorld = summit.PositionsWorld[TERRAIN_GRID_EDGE + APPROACH_COLUMN];
    Player walker{ .FeetWorld = {approachWorld.X, approachWorld.Y + COLLISION_PROBE_START_METRES, approachWorld.Z} };
    constexpr int WALK_TICKS = 500;
    for (int tick = 0; tick < WALK_TICKS; ++tick)
    {
        if (Require(level.Step({ .Forward = 1 }, walker), "stay in the simulation when reaching the scenery") == false)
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
           Require(test.Tick({ .shouldToggleCrouch = true }) && test.View.isCrouched == true, "enter crouch") &&
           Require(test.WalkTo(SHELF_X, UNDER_SHELF_Z), "walk below standing clearance") &&
           Require(test.Tick({ .shouldToggleCrouch = true }) && test.View.isCrouched == true &&
                       test.View.wasStandBlocked == true && test.Game.GetState().Hint == TrailHint::StandBlocked,
                   "standing stays blocked below the shelf") &&
           Require(test.WalkTo(SHELF_X, OUTSIDE_SHELF_Z) && test.Tick({ .shouldToggleCrouch = true }) &&
                       test.View.isCrouched == false,
                   "stand again outside the shelf") &&
           Require(test.Tick({ .LookDelta = {80, -20} }) && test.View.Look.Yaw < 0 && test.View.Look.Pitch > 0,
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
                       state.Hint == TrailHint::CollectCord && test.Tick({ .shouldInteract = true }) &&
                       state.Cord == RepairCord::Carried && state.Fuel == INITIAL_FUEL,
                   "take one cord off the shelf") &&
           Require(test.WalkTo(SHUTTER_APPROACH_X, SHELF_APPROACH_Z) &&
                       test.WalkTo(SHUTTER_APPROACH_X, SHUTTER_APPROACH_Z) && test.AimAt(shutterWorld) &&
                       state.Shutter == ShutterPhase::Gust && state.Hint == TrailHint::BraceShutter && state.HasDraft(),
                   "approach and aim at the shutter during the gust") &&
           Require(test.Tick({ .shouldInteract = true }) && state.Shutter == ShutterPhase::PlayerBracing,
                   "brace the shutter") &&
           Require(test.Tick({ .LookDelta = BRACED_LOOK_DELTA }) && test.View.Look.Pitch < 0 &&
                       state.Shutter == ShutterPhase::PlayerBracing,
                   "turn the view while bracing") &&
           Require(test.Tick({ .shouldInteract = true }) && state.Shutter == ShutterPhase::CompanionApproaching &&
                       test.Wait(COMPANION_BRACE_TICKS) && state.Shutter == ShutterPhase::CompanionBracing,
                   "the companion moves in and takes over") &&
           Require(test.AimAt(shutterWorld) && test.Tick({ .shouldInteract = true }) &&
                       state.Shutter == ShutterPhase::Repaired && state.Cord == RepairCord::Used &&
                       state.Fuel == INITIAL_FUEL && state.HasDraft() == false,
                   "tie the shutter, use one cord, and stop the draft without spending fuel") &&
           Require(test.Tick({ .shouldInteract = true }) && test.Wait(COMPANION_ARRIVAL_TICKS) &&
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
        if (Require(test.Tick({ .shouldInteract = true }) && state.Shutter == ShutterPhase::PlayerBracing &&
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
           Require(test.Tick({ .shouldInteract = true }) && test.Wait(COMPANION_ARRIVAL_TICKS) &&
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

    return Require(test.Tick({ .shouldReset = true }) && IsReset(test) && test.WalkTo(0, FORK_TEST_Z) && test.Wait(120),
                   "start at the fork with the player holding the bag") &&
           Require(test.Choose(BagExchangeAction::Confirm) && state.Holder == BagHolder::Player &&
                       exchange.hasPendingHandoff == false,
                   "confirmation needs a pending handoff") &&
           Require(test.Tick({ .shouldInteract = true }) && test.Tick({ .shouldInteract = true }) &&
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
           Require(test.Tick({ .shouldInteract = true }) && test.Choose(BagExchangeAction::Repeat) &&
                       exchange.Reply == CompanionReply::GiveBack && exchange.isRepeating == true &&
                       state.Holder == BagHolder::Companion,
                   "repeating the return proposal preserves the companion holder") &&
           Require(test.Choose(BagExchangeAction::Demonstrate) && exchange.Reply == CompanionReply::Demonstrate &&
                       exchange.hasPendingHandoff == true && state.Holder == BagHolder::Companion,
                   "demonstrating the return preserves the companion holder") &&
           Require(test.Choose(BagExchangeAction::Confirm) && exchange.Reply == CompanionReply::Returned &&
                       state.Holder == BagHolder::Player,
                   "confirming the return gives the bag back") &&
           Require(test.Tick({ .shouldInteract = true }) && exchange.hasPendingHandoff == true &&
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
        if (Require(test.Tick({ .shouldInteract = true }) && state.Hint == TrailHint::NeedsFreeHand &&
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
    return Require(test.Tick({ .shouldInteract = true }) && state.SelectedRoute == Route::Short &&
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
           Require(test.Wait(COMPANION_ARRIVAL_TICKS) &&
                       (state.Hint == TrailHint::Arrived || state.Phase == ChapterPhase::MaintenanceHut) &&
                       state.hasArrivedTogether == true && state.Holder == expectedHolder &&
                       state.DoesPlayerNeedRest() == shouldCarryBag &&
                       state.DoesCompanionNeedRest() == (expectedHolder == BagHolder::Companion),
                   "hut arrival reports the actual bag holder and who needs rest");
}

bool TestTechnician(Playtest& inoutTest) noexcept
{
    Playtest& test = inoutTest;
    const TrailState& state = test.Game.GetState();
    return Require(test.Tick({ .shouldReset = true }) && IsReset(test), "restart before changing profile") &&
           Require(test.Tick({}, PlayableProfile::Technician) && state.Profile == PlayableProfile::Technician &&
                       state.Holder == BagHolder::Player,
                   "select the technician at the refuge") &&
           TestShort(test, true) &&
           Require(test.Tick({ .shouldReset = true }) && IsReset(test, PlayableProfile::Technician),
                   "restart keeps the profile and clears route fatigue") &&
           Require(test.Tick({}, PlayableProfile::Widow) && state.Profile == PlayableProfile::Widow,
                   "restart reopens profile selection");
}

bool IsChapterReset(const Playtest& test, PlayableProfile profile) noexcept
{
    const TrailState& state = test.Game.GetState();
    return IsReset(test, profile) && state.Phase == ChapterPhase::FirstLeg && state.CompletedCount == 0 &&
           state.Day == 1 && state.ReservedDaylight == 0 && state.NextRoute == OnwardRoute::Undecided &&
           state.OfferedRoute == OnwardRoute::Undecided &&
           state.GirlFeetWorld == test.Level.GetChapter().GirlStartWorld && state.hasGirlArrived == false &&
           state.hasVerifiedMarkedLine == false && state.hasRestedOvernight == false && state.Recovery.Count == 0 &&
           state.Recovery.hasPending == false && state.Recovery.hasFinished == false && state.ReportPage == 0;
}

bool ProbeChapterObstruction(Playtest& inoutTest) noexcept
{
    Playtest& test = inoutTest;
    const math::Vector3d postWorld = test.Level.GetChapter().ObstructionWorld;
    constexpr float64 APPROACH_X = -8;
    constexpr float64 CLEAR_Z = -36;
    if (test.WalkTo(0, CLEAR_Z) == false || test.WalkTo(APPROACH_X, CLEAR_Z) == false ||
        test.WalkTo(APPROACH_X, postWorld.Z) == false ||
        test.AimAt({postWorld.X, test.View.GetEyeWorld().Y, postWorld.Z}) == false)
    {
        return false;
    }
    constexpr int PROBE_TICKS = 360;
    for (int tick = 0; tick < PROBE_TICKS; ++tick)
    {
        if (test.Tick({ .Forward = 1 }) == false)
        {
            return false;
        }
    }
    std::printf("Chapter control probe: authored post X %.3f, walking stop X %.3f.\n",
                postWorld.X,
                test.View.FeetWorld.X);
    if (Require(test.View.FeetWorld.X < postWorld.X - 0.5 && test.View.FeetWorld.X > postWorld.X - 1,
                "the visible authored post blocks ordinary walking input") == false)
    {
        return false;
    }
    return test.WalkTo(APPROACH_X, postWorld.Z) && test.WalkTo(APPROACH_X, CLEAR_Z) && test.WalkTo(0, CLEAR_Z);
}

bool WalkSecondLeg(Playtest& inoutTest, bool shouldPause) noexcept
{
    Playtest& test = inoutTest;
    const ChapterLayout& layout = test.Level.GetChapter();
    const TrailState& state = test.Game.GetState();
    const math::Vector3d* pointsWorld =
        state.NextRoute == OnwardRoute::Marked ? layout.MarkedWorld : layout.ServiceWorld;
    const usize count = state.NextRoute == OnwardRoute::Marked ? layout.MarkedCount : layout.ServiceCount;
    for (usize index = 0; index < count; ++index)
    {
        if (test.WalkTo(pointsWorld[index].X, pointsWorld[index].Z) == false)
        {
            return false;
        }
        if (pointsWorld[index] == layout.AlcoveWorld)
        {
            if (ProbeChapterObstruction(test) == false ||
                test.WalkTo(layout.AlcoveWorld.X, layout.AlcoveWorld.Z) == false)
            {
                return false;
            }
        }
        if (pointsWorld[index] == layout.AlcoveWorld && shouldPause == true)
        {
            const uint32 daylight = state.Daylight;
            if (Require(test.Tick({ .shouldInteract = true }) && test.Tick({ .shouldInteract = true }) &&
                            state.Daylight == daylight - FATIGUE_PAUSE_COST &&
                            state.ReservedDaylight == MARKED_LINE_COST && state.DoesPlayerNeedRest() == false &&
                            state.DoesCompanionNeedRest() == false,
                        "the alcove charges its reserved pause once and clears fatigue") == false)
            {
                return false;
            }
        }
        if (pointsWorld[index] == layout.AlcoveWorld && test.ResolveGirlRest(false) == false)
        {
            return false;
        }
    }
    return test.WalkTo(layout.ArrivalWorld.X, layout.ArrivalWorld.Z) &&
           test.AimAt(layout.RegroupWorld + math::Vector3d{0, 1.3, 0}) && test.Wait(COMPANION_ARRIVAL_TICKS * 2);
}

bool TestChapter(Playtest& inoutTest) noexcept
{
    Playtest& test = inoutTest;
    const TrailState& state = test.Game.GetState();
    if (test.Tick({ .shouldReset = true }, PlayableProfile::Widow) == false ||
        test.Tick({}, PlayableProfile::Widow) == false || TestShutterRepair(test) == false || TestShort(test) == false)
    {
        return false;
    }
    const CompletedLeg first = state.Ledger[0];
    if (Require(state.Phase == ChapterPhase::MaintenanceHut && state.CompletedCount == 1 && state.Daylight == 2 &&
                    first.Daylight == 2 && first.Fuel == 2 && first.Shutter == ShutterPhase::Repaired &&
                    first.Cord == RepairCord::Used && first.Holder == BagHolder::Companion &&
                    first.doesCompanionNeedRest == true && state.hasGirlArrived == true,
                "maintenance arrival records the accepted first leg and all three actors") == false ||
        Require(test.Tick({}, PlayableProfile::Widow) && test.Choose(BagExchangeAction::Confirm) &&
                    state.Hint == TrailHint::NeedsMarker && state.Phase == ChapterPhase::MaintenanceHut &&
                    state.Daylight == 2 && state.CompletedCount == 1,
                "the marked line requires the saved hut map check without charging") == false ||
        Require(test.VerifyLandmark() && state.hasVerifiedMarkedLine == true && test.Tick({}, PlayableProfile::Widow) &&
                    test.Choose(BagExchangeAction::Confirm) && state.Phase == ChapterPhase::SecondLeg &&
                    state.ReservedDaylight == 2 && state.Daylight == 2 && state.Fuel == 2 &&
                    state.Profile == PlayableProfile::Widow && state.Holder == BagHolder::Companion &&
                    state.DoesCompanionNeedRest() == true && state.CompletedCount == 1,
                "departure retains resources, holder and fatigue and reserves both costs") == false ||
        Require(test.Choose(BagExchangeAction::Confirm) && state.ReservedDaylight == 2 && state.Daylight == 2,
                "repeated departure confirmation does not reserve or charge twice") == false ||
        WalkSecondLeg(test, true) == false ||
        Require(state.Phase == ChapterPhase::LowerShelter && state.hasArrivedTogether == true &&
                    state.hasGirlArrived == true && state.hasCompanionArrived == true && state.CompletedCount == 2 &&
                    state.Daylight == 0 && state.ReservedDaylight == 0 && state.Fuel == 2 &&
                    state.Ledger[1].DaylightSpent == 2 && state.Ledger[0].Daylight == first.Daylight &&
                    state.GirlFeetWorld != state.CompanionFeetWorld &&
                    std::hypot(state.CompanionFeetWorld.X - test.View.FeetWorld.X,
                               state.CompanionFeetWorld.Z - test.View.FeetWorld.Z) > 1 &&
                    state.Ledger[0].doesCompanionNeedRest == true,
                "marked arrival spends only the remainder and preserves immutable history") == false)
    {
        std::fprintf(stderr,
                     "Chapter state phase=%u girl=(%.2f,%.2f,%.2f) companion=(%.2f,%.2f,%.2f) ledger=%zu daylight=%u\n",
                     static_cast<unsigned>(state.Phase),
                     state.GirlFeetWorld.X,
                     state.GirlFeetWorld.Y,
                     state.GirlFeetWorld.Z,
                     state.CompanionFeetWorld.X,
                     state.CompanionFeetWorld.Y,
                     state.CompanionFeetWorld.Z,
                     state.CompletedCount,
                     state.Daylight);
        return false;
    }
    std::puts(
        "Chapter Run A: widow, repaired, marked, bag companion, fuel 2, daylight 0, ledger 2, all three arrived.");
    if (Require(test.WalkTo(0, -46) && test.WalkTo(0, -49) && test.Choose(BagExchangeAction::Confirm) &&
                    state.Daylight == 0 && state.CompletedCount == 2,
                "revisiting arrival cannot duplicate a charge or record") == false ||
        Require(test.Tick({ .shouldReset = true }) && IsChapterReset(test, PlayableProfile::Widow),
                "first chapter restart restores refuge, girl, adults, bag, resources and empty ledger") == false ||
        Require(test.Tick({}, PlayableProfile::Technician), "select technician after restart") == false ||
        TestMissedShutter(test, true) == false || TestLong(test, false) == false ||
        Require(state.CompletedCount == 1 && state.Daylight == 1 && state.Fuel == 1 &&
                    state.Cord == RepairCord::OnShelf && state.Shutter == ShutterPhase::FuelSpent,
                "skipped shutter and long route carry exactly one fuel and one daylight") == false ||
        Require(test.Tick({}, PlayableProfile::Technician) && test.Choose(BagExchangeAction::Confirm) &&
                    state.Phase == ChapterPhase::MaintenanceHut && state.Hint == TrailHint::InsufficientDaylight &&
                    state.Daylight == 1 && state.ReservedDaylight == 0,
                "service admission explains insufficient daylight and offers overnight rest") == false ||
        Require(test.Tick(
        {
            .shouldRestOvernight = true,
        }) &&
                    test.Choose(BagExchangeAction::Confirm) && state.Day == 2 && state.Daylight == 3 &&
                    state.Fuel == 1 && test.Tick({ .shouldRestOvernight = true }) && state.Day == 2 &&
                    state.Ledger[0].Day == 1 && state.Ledger[0].Daylight == 1 && state.Ledger[0].Fuel == 1,
                "one confirmed overnight delay leaves the accepted first leg and fuel intact") == false ||
        Require(test.Tick({}, PlayableProfile::Technician) && test.Choose(BagExchangeAction::Confirm) &&
                    state.Phase == ChapterPhase::SecondLeg && state.NextRoute == OnwardRoute::Service &&
                    state.ReservedDaylight == 2 && state.Daylight == 3 && state.Holder == BagHolder::Player &&
                    state.Profile == PlayableProfile::Technician,
                "service departure carries the selected profile and player-held bag") == false ||
        WalkSecondLeg(test, false) == false ||
        Require(state.Phase == ChapterPhase::LowerShelter && state.CompletedCount == 2 && state.Day == 2 &&
                    state.Daylight == 1 && state.Fuel == 1 && state.ReservedDaylight == 0 &&
                    state.Ledger[1].DaylightSpent == SERVICE_PATH_COST && state.Ledger[1].Holder == BagHolder::Player,
                "service arrival charges once after regrouping all three") == false ||
        Require(test.Tick({ .shouldReset = true }) && IsChapterReset(test, PlayableProfile::Technician),
                "second restart clears the different chapter outcome and retains only profile selection") == false)
    {
        std::fprintf(stderr,
                     "Service state phase=%u girl=(%.2f,%.2f,%.2f) companion=(%.2f,%.2f,%.2f) ledger=%zu daylight=%u\n",
                     static_cast<unsigned>(state.Phase),
                     state.GirlFeetWorld.X,
                     state.GirlFeetWorld.Y,
                     state.GirlFeetWorld.Z,
                     state.CompanionFeetWorld.X,
                     state.CompanionFeetWorld.Y,
                     state.CompanionFeetWorld.Z,
                     state.CompletedCount,
                     state.Daylight);
        return false;
    }
    std::puts("Chapter Run B: technician, skipped, service, bag player, fuel 1, daylight 1, day 2, ledger 2; restart "
              "passed twice.");
    return true;
}

bool HasSameAcceptedState(const TrailState& before, const TrailState& after) noexcept
{
    return before.Profile == after.Profile && before.Holder == after.Holder && before.Day == after.Day &&
           before.Daylight == after.Daylight && before.Fuel == after.Fuel &&
           before.ReservedDaylight == after.ReservedDaylight && before.Phase == after.Phase &&
           before.SelectedRoute == after.SelectedRoute && before.NextRoute == after.NextRoute &&
           before.Shutter == after.Shutter && before.Cord == after.Cord &&
           before.CompletedCount == after.CompletedCount && before.Ledger[0] == after.Ledger[0] &&
           before.Ledger[1] == after.Ledger[1] && before.hasVerifiedMarkedLine == after.hasVerifiedMarkedLine &&
           before.doesGirlNeedRest == after.doesGirlNeedRest && before.hasChosenGirlRest == after.hasChosenGirlRest &&
           before.GirlRestDaylightSpent == after.GirlRestDaylightSpent &&
           before.doesPlayerNeedRest == after.doesPlayerNeedRest &&
           before.doesCompanionNeedRest == after.doesCompanionNeedRest &&
           before.hasRestedOvernight == after.hasRestedOvernight;
}

bool TestGirlPresentation(Playtest& inoutTest) noexcept
{
    Playtest& test = inoutTest;
    const TrailState before = test.Game.GetState();
    const GirlChoice choice = before.GirlExchangeState.Choice;
    const GirlExchange& exchange = test.Game.GetState().GirlExchangeState;
    const float64 yaw = test.View.Look.Yaw;
    if (Require(exchange.hasPendingChoice == true &&
                    test.Tick(
                    {
                        .LookDelta = {35, -12},
                    }) &&
                    test.View.Look.Yaw != yaw && exchange.hasPendingChoice == true,
                "look remains active while listening to the girl") == false ||
        Require(test.Choose(BagExchangeAction::Repeat) && exchange.isRepeating == true && exchange.GestureAge == 0 &&
                    exchange.Choice == choice && HasSameAcceptedState(before, test.Game.GetState()),
                "repeat replays the same girl proposal without accepting or changing resources") == false ||
        Require(test.Wait(100) && test.Choose(BagExchangeAction::Demonstrate) && exchange.isDemonstrating == true &&
                    exchange.GestureAge == 0 && exchange.Choice == choice &&
                    HasSameAcceptedState(before, test.Game.GetState()),
                "demonstrate replays pointing while preserving resources, bag holder and accepted chapter state") ==
            false ||
        Require(test.Wait(100) && HasSameAcceptedState(before, test.Game.GetState()),
                "the pointing cycle spends no resource and cannot complete an accepted choice") == false)
    {
        return false;
    }
    std::printf("Girl presentation: profile=%u cue=%u choice=%u holder=%u fuel=%u daylight=%u reserved=%u ledger=%zu; "
                "repeat and demonstrate unchanged.\n",
                static_cast<unsigned>(before.Profile),
                static_cast<unsigned>(exchange.Cue),
                static_cast<unsigned>(choice),
                static_cast<unsigned>(before.Holder),
                before.Fuel,
                before.Daylight,
                before.ReservedDaylight,
                before.CompletedCount);
    return true;
}

bool WalkToGirlAlcove(Playtest& inoutTest) noexcept
{
    Playtest& test = inoutTest;
    const ChapterLayout& layout = test.Level.GetChapter();
    const TrailState& state = test.Game.GetState();
    const math::Vector3d* pointsWorld =
        state.NextRoute == OnwardRoute::Marked ? layout.MarkedWorld : layout.ServiceWorld;
    const usize count = state.NextRoute == OnwardRoute::Marked ? layout.MarkedCount : layout.ServiceCount;
    for (usize index = 0; index < count; ++index)
    {
        if (test.WalkTo(pointsWorld[index].X, pointsWorld[index].Z) == false)
        {
            return false;
        }
        if (pointsWorld[index] == layout.AlcoveWorld)
        {
            return Require(test.Wait(3600) && state.hasRaisedGirlRestCue == true && state.doesGirlNeedRest == true &&
                               state.GirlMotion == ActorMotion::Waiting &&
                               state.CompanionMotion == ActorMotion::Waiting && state.hasArrivedTogether == false,
                           "the girl requests a rest and both independent followers wait at the alcove");
        }
    }
    return false;
}

bool FinishGirlLeg(Playtest& inoutTest) noexcept
{
    Playtest& test = inoutTest;
    const ChapterLayout& layout = test.Level.GetChapter();
    return test.WalkTo(layout.RegroupWorld.X, layout.RegroupWorld.Z) &&
           test.WalkTo(layout.ArrivalWorld.X, layout.ArrivalWorld.Z) &&
           test.AimAt(layout.RegroupWorld + math::Vector3d{0, 1.3, 0}) && test.Wait(2400);
}

bool AcceptRecovery(Playtest& inoutTest, RecoveryChoice choice) noexcept
{
    const TrailState before = inoutTest.Game.GetState();
    const Controls controls
    {
        .shouldRestOvernight = choice == RecoveryChoice::Overnight,
        .shouldWarmRecover = choice == RecoveryChoice::Warm,
        .shouldContinueLoad = choice == RecoveryChoice::Continue || choice == RecoveryChoice::Finish,
    };
    const TrailState& state = inoutTest.Game.GetState();
    return Require(inoutTest.Tick(controls) && state.Recovery.hasPending == true &&
                       HasSameAcceptedState(before, state) && state.Recovery.Count == before.Recovery.Count &&
                       inoutTest.Choose(BagExchangeAction::Repeat) &&
                       inoutTest.Choose(BagExchangeAction::Demonstrate) && HasSameAcceptedState(before, state) &&
                       inoutTest.Wait(60) && inoutTest.Choose(BagExchangeAction::Confirm) &&
                       state.Recovery.hasPending == false && state.Recovery.Count == before.Recovery.Count + 1,
                   "recovery previews and presentation preserve resources; F accepts one record");
}

bool TestRecoveryController() noexcept
{
    Recovery recovery;
    RecoveryContext context;
    context.Resources.isPlayerTired = true;
    recovery.Offer(RecoveryChoice::Warm, context);
    RecoveryResources preserved = context.Resources;
    ++context.Generation;
    if (Require(recovery.Accept(context, preserved) == false && preserved == context.Resources &&
                    recovery.GetState().Count == 0 && recovery.GetState().Status == RecoveryStatus::Stale,
                "a stale addressed recovery cannot commit and preserves output") == false)
    {
        return false;
    }
    context.Resources.Daylight = 0;
    recovery.Offer(RecoveryChoice::Warm, context);
    if (Require(recovery.GetState().Status == RecoveryStatus::NoDaylight && recovery.GetState().hasPending == false,
                "zero daylight cannot underflow a warm recovery") == false)
    {
        return false;
    }
    context.Site = RecoverySite::Lower;
    context.Resources.Fuel = 0;
    context.Resources.isGirlTired = true;
    recovery.Offer(RecoveryChoice::Warm, context);
    if (Require(recovery.GetState().Status == RecoveryStatus::NoFuel && recovery.Accept(context, preserved) == false,
                "zero fuel explains heating shortage without charging") == false)
    {
        return false;
    }
    recovery.Offer(RecoveryChoice::Finish, context);
    if (Require(recovery.GetState().Status == RecoveryStatus::NeedsRecovery,
                "a tired girl cannot be silently marked recovered") == false)
    {
        return false;
    }
    recovery.Offer(RecoveryChoice::Overnight, context);
    if (Require(recovery.Accept(context, preserved) && preserved.Fuel == 0 && preserved.Day == 2 &&
                    preserved.Daylight == DAYLIGHT_RULES.Initial && preserved.isGirlTired == false &&
                    preserved.isPlayerTired == false && recovery.Accept(context, preserved) == false &&
                    recovery.GetState().Count == 1 && recovery.GetState().hasFinished == true,
                "cold overnight completes recovery with zero fuel exactly once") == false)
    {
        return false;
    }
    recovery.Reset();
    context.Resources = { .Day = 2, .Daylight = 0, .Fuel = 1 };
    recovery.Offer(RecoveryChoice::Warm, context);
    if (Require(recovery.GetState().Choice == RecoveryChoice::Finish && recovery.Accept(context, preserved) &&
                    preserved == context.Resources && recovery.GetState().hasFinished == true,
                "heating an already recovered party becomes a free finish") == false)
    {
        return false;
    }
    recovery.Reset();
    context.Site = RecoverySite::Maintenance;
    context.Resources.Daylight = DAYLIGHT_RULES.Initial;
    recovery.Offer(RecoveryChoice::Warm, context);
    --context.Resources.Fuel;
    preserved = context.Resources;
    if (Require(recovery.Accept(context, preserved) == false && preserved == context.Resources &&
                    recovery.GetState().Count == 0,
                "a resource change invalidates the captured preview before acceptance") == false)
    {
        return false;
    }
    recovery.Offer(RecoveryChoice::Overnight, context);
    recovery.Reset();
    return Require(recovery.Accept(context, preserved) == false && recovery.GetState().Count == 0 &&
                       recovery.GetState().hasPending == false,
                   "reset discards a pending overnight and its confirmation");
}

bool TestRecovery(Playtest& inoutTest) noexcept
{
    Playtest& test = inoutTest;
    const TrailState& state = test.Game.GetState();
    if (TestRecoveryController() == false)
    {
        return false;
    }
    constexpr uint32 EXAMPLE_COUNT = 7;
    constexpr uint32 LOADED_TECHNICIAN_CASE = 3;
    constexpr uint32 OVERNIGHT_WIDOW_CASE = 4;
    constexpr uint32 LAST_FUEL_CASE = 5;
    constexpr uint32 ALCOVE_CASE = 6;
    for (uint32 example = 0; example < EXAMPLE_COUNT; ++example)
    {
        const PlayableProfile profile = example == LOADED_TECHNICIAN_CASE || example == LAST_FUEL_CASE
                                            ? PlayableProfile::Technician
                                            : PlayableProfile::Widow;
        const PlayableProfile previousProfile = state.Profile;
        if (Require(test.Tick({ .shouldReset = true }) && IsChapterReset(test, previousProfile),
                    "restart empties recovery, report, ledger and outstanding resource reservations") == false ||
            test.Tick({}, profile) == false)
        {
            return false;
        }
        const bool shouldRepair = example == 0 || example == LOADED_TECHNICIAN_CASE;
        const bool shouldShort = example < 2 || example == LOADED_TECHNICIAN_CASE;
        if ((shouldRepair == true ? TestShutterRepair(test) : TestMissedShutter(test, true)) == false ||
            (shouldShort == true ? TestShort(test, profile == PlayableProfile::Technician) : TestLong(test, false)) ==
                false ||
            state.Phase != ChapterPhase::MaintenanceHut)
        {
            return false;
        }
        const CompletedLeg first = state.Ledger[0];
        if (test.VerifyLandmark() == false)
        {
            return false;
        }
        // Cancelling, leaving reach, actor retarget and regroup invalidate proposals.
        const TrailState before = state;
        if (Require(test.Tick({ .shouldWarmRecover = true }) && test.Choose(BagExchangeAction::Decline) &&
                        test.Choose(BagExchangeAction::Confirm) && HasSameAcceptedState(before, state) &&
                        test.Tick({ .shouldWarmRecover = true }) && test.Tick({ .shouldHoldGroup = true }) &&
                        test.Choose(BagExchangeAction::Confirm) && HasSameAcceptedState(before, state),
                    "cancelled and regroup-invalidated recovery confirmations are inert") == false)
        {
            return false;
        }
        if (example == 0 || example == LOADED_TECHNICIAN_CASE || example == LAST_FUEL_CASE)
        {
            if (AcceptRecovery(test, RecoveryChoice::Warm) == false)
            {
                return false;
            }
            const TrailState accepted = state;
            if (Require(test.Choose(BagExchangeAction::Confirm) && test.Tick({ .shouldWarmRecover = true }) &&
                            test.Choose(BagExchangeAction::Confirm) && HasSameAcceptedState(accepted, state) &&
                            state.Recovery.Count == accepted.Recovery.Count,
                        "held confirmation or reopening accepted warm recovery cannot double-charge") == false)
            {
                return false;
            }
        }
        else if (example < OVERNIGHT_WIDOW_CASE)
        {
            if (AcceptRecovery(test, RecoveryChoice::Continue) == false)
            {
                return false;
            }
        }
        if (example == LAST_FUEL_CASE)
        {
            if (Require(state.Fuel == 0 && state.Daylight == 0 && test.Tick({}, PlayableProfile::Technician) &&
                            test.Choose(BagExchangeAction::Confirm) && state.Hint == TrailHint::InsufficientDaylight &&
                            state.ReservedDaylight == 0,
                        "zero-daylight departure explains the shortage and offers overnight") == false)
            {
                return false;
            }
        }
        if (example >= OVERNIGHT_WIDOW_CASE && AcceptRecovery(test, RecoveryChoice::Overnight) == false)
        {
            return false;
        }
        const bool shouldService = example >= OVERNIGHT_WIDOW_CASE;
        const bool shouldPause = example == 1;
        if (test.Tick({}, shouldService == true ? PlayableProfile::Technician : PlayableProfile::Widow) == false ||
            test.Choose(BagExchangeAction::Confirm) == false || state.Phase != ChapterPhase::SecondLeg ||
            WalkToGirlAlcove(test) == false)
        {
            return false;
        }
        if (shouldPause == true)
        {
            const uint32 daylight = state.Daylight;
            if (Require(test.Tick({ .shouldInteract = true }) && test.Tick({ .shouldInteract = true }) &&
                            state.Daylight == daylight - FATIGUE_PAUSE_COST &&
                            state.ReservedDaylight == MARKED_LINE_COST,
                        "reserved adult pause charged once independently from route") == false)
            {
                return false;
            }
        }
        if (test.ResolveGirlRest(example == ALCOVE_CASE) == false || FinishGirlLeg(test) == false)
        {
            return false;
        }
        const uint32 arrivalDay = example >= OVERNIGHT_WIDOW_CASE ? 2 : 1;
        const uint32 arrivalDaylight = example == OVERNIGHT_WIDOW_CASE || example == LAST_FUEL_CASE ? 1 : 0;
        const uint32 arrivalFuel = example == LAST_FUEL_CASE ? 0 : 1;
        const CompletedLeg lower = state.Ledger[1];
        if (Require(state.Phase == ChapterPhase::LowerShelter && state.CompletedCount == CHAPTER_LEG_COUNT &&
                        state.Day == arrivalDay && state.Daylight == arrivalDaylight && state.Fuel == arrivalFuel &&
                        state.ReservedDaylight == 0 && state.Ledger[0] == first &&
                        lower.RouteDaylightSpent == (shouldService == true ? SERVICE_PATH_COST : MARKED_LINE_COST) &&
                        lower.AdultPauseDaylightSpent == (shouldPause == true ? FATIGUE_PAUSE_COST : 0) &&
                        lower.GirlRestDaylightSpent == (example == ALCOVE_CASE ? GIRL_REST_COST : 0) &&
                        lower.DaylightSpent ==
                            lower.RouteDaylightSpent + lower.AdultPauseDaylightSpent + lower.GirlRestDaylightSpent &&
                        state.doesGirlNeedRest == (example != ALCOVE_CASE),
                    "design example arrival matches separate route, pause and optional girl rest charges") == false)
        {
            return false;
        }
        std::printf("Recovery Run %u arrival: profile=%u day=%u daylight=%u fuel=%u girl_need=%d route_cost=%u "
                    "pause_cost=%u girl_cost=%u\n",
                    example + 1,
                    static_cast<unsigned>(profile),
                    state.Day,
                    state.Daylight,
                    state.Fuel,
                    static_cast<int>(state.doesGirlNeedRest),
                    lower.RouteDaylightSpent,
                    lower.AdultPauseDaylightSpent,
                    lower.GirlRestDaylightSpent);
        if (test.Wait(120) == false)
        {
            return false;
        }
        if (example != ALCOVE_CASE)
        {
            const TrailState tiredGirl = state;
            if (Require(test.Tick({ .shouldContinueLoad = true }) &&
                            state.Recovery.Status == RecoveryStatus::NeedsRecovery &&
                            test.Choose(BagExchangeAction::Confirm) && HasSameAcceptedState(tiredGirl, state),
                        "finishing with a tired girl requires heating or overnight recovery") == false)
            {
                return false;
            }
        }
        if (example == LAST_FUEL_CASE)
        {
            const TrailState emptyFuel = state;
            if (Require(test.Tick({ .shouldWarmRecover = true }) && state.Recovery.Status == RecoveryStatus::NoFuel &&
                            test.Choose(BagExchangeAction::Confirm) && HasSameAcceptedState(emptyFuel, state),
                        "last-fuel case offers free overnight and cannot heat with zero fuel") == false ||
                AcceptRecovery(test, RecoveryChoice::Overnight) == false)
            {
                return false;
            }
        }
        else if (AcceptRecovery(test, example == ALCOVE_CASE ? RecoveryChoice::Finish : RecoveryChoice::Warm) == false)
        {
            return false;
        }
        const uint32 finalDay = example == LAST_FUEL_CASE ? arrivalDay + 1 : arrivalDay;
        const uint32 finalDaylight = example == LAST_FUEL_CASE ? DAYLIGHT_RULES.Initial : arrivalDaylight;
        const uint32 finalFuel = example == ALCOVE_CASE ? arrivalFuel : 0;
        if (Require(state.Recovery.hasFinished == true && state.Day == finalDay && state.Daylight == finalDaylight &&
                        state.Fuel == finalFuel && state.doesGirlNeedRest == false &&
                        state.DoesPlayerNeedRest() == false && state.DoesCompanionNeedRest() == false &&
                        state.Ledger[0] == first && state.Ledger[1] == lower,
                    "lower shelter recovery completes the chapter and preserves both immutable arrivals") == false)
        {
            return false;
        }
        const TrailState finished = state;
        if (Require(test.Choose(BagExchangeAction::Confirm) && test.Tick({ .shouldRestOvernight = true }) &&
                        test.Choose(BagExchangeAction::Confirm) && HasSameAcceptedState(finished, state) &&
                        state.Recovery == finished.Recovery,
                    "finished chapter cannot spend fuel, roll days or mutate the outcome") == false)
        {
            return false;
        }
        for (uint32 page = 0; page < REPORT_PAGE_COUNT; ++page)
        {
            ShelterText report;
            if (Require(MakeShelterText(state, report) && report.isModal == true && report.Count > 0 &&
                            state.ReportPage == page && test.Wait(60) && test.Tick({ .shouldNextReportPage = true }),
                        "each outcome page fits bounded text and is presentation-only") == false)
            {
                return false;
            }
        }
        std::printf("Recovery Run %u finished: day=%u daylight=%u fuel=%u girl_need=%d records=%zu ledger=%zu\n",
                    example + 1,
                    state.Day,
                    state.Daylight,
                    state.Fuel,
                    static_cast<int>(state.doesGirlNeedRest),
                    state.Recovery.Count,
                    state.CompletedCount);
        if (test.Wait(120) == false)
        {
            return false;
        }
    }
    return true;
}

bool TestGirl(Playtest& inoutTest) noexcept
{
    Playtest& test = inoutTest;
    const TrailState& state = test.Game.GetState();
    if (test.Tick({ .shouldReset = true }) == false || test.Tick({}, PlayableProfile::Widow) == false ||
        TestShutterRepair(test) == false || TestShort(test) == false || test.TalkToGirl() == false ||
        TestGirlPresentation(test) == false)
    {
        return false;
    }
    const TrailState firstHut = state;
    if (Require(test.Tick({ .shouldHoldGroup = true }) && test.Choose(BagExchangeAction::Confirm) &&
                    state.GirlExchangeState.hasPendingChoice == false && state.hasVerifiedMarkedLine == false &&
                    HasSameAcceptedState(firstHut, state),
                "interruption cancels the girl's stale landmark confirmation") == false ||
        Require(test.TalkToGirl() && test.WalkTo(2.6, -20.6) && test.Choose(BagExchangeAction::Confirm) &&
                    state.GirlExchangeState.hasPendingChoice == false && state.hasVerifiedMarkedLine == false &&
                    state.Holder == BagHolder::Companion,
                "leaving the girl's reach cancels her proposal without moving the bag") == false ||
        Require(test.WalkTo(0, -19.1) && test.TalkToGirl() &&
                    test.AimAt(state.CompanionFeetWorld + math::Vector3d{0, 1.26, 0}) &&
                    test.Tick({ .shouldInteract = true }) && test.Choose(BagExchangeAction::Confirm) &&
                    state.GirlExchangeState.hasPendingChoice == false && state.Exchange.hasPendingHandoff == false &&
                    state.Holder == BagHolder::Companion && state.hasVerifiedMarkedLine == false,
                "retargeting cancels the girl proposal; F cannot become an adult bag handoff") == false ||
        Require(test.Tick({ .shouldInteract = true }) && state.Exchange.hasPendingHandoff == true &&
                    test.AimAt(state.GirlFeetWorld + math::Vector3d{0, 1, 0}) &&
                    test.Tick({ .shouldInteract = true }, std::nullopt, BagExchangeAction::Confirm) &&
                    state.Exchange.hasPendingHandoff == false && state.GirlExchangeState.hasPendingChoice == false &&
                    state.Holder == BagHolder::Companion && HasSameAcceptedState(firstHut, state),
                "simultaneous retarget and confirm cancels the old actor instead of transferring the bag") == false ||
        Require(test.VerifyLandmark() && state.Phase == ChapterPhase::MaintenanceHut &&
                    state.OfferedRoute == OnwardRoute::Undecided && test.Choose(BagExchangeAction::Confirm) &&
                    state.Phase == ChapterPhase::MaintenanceHut,
                "landmark confirmation unlocks the line without confirming departure") == false ||
        Require(test.Tick({}, PlayableProfile::Widow) && test.Choose(BagExchangeAction::Confirm) &&
                    state.NextRoute == OnwardRoute::Marked && state.ReservedDaylight == 2 &&
                    state.GirlExchangeState.Reply == GirlReply::None,
                "the verified marker admits the marked route and reserves fatigue") == false)
    {
        return false;
    }
    const TrailState departure = state;
    const math::Vector3d companionBefore = state.CompanionFeetWorld;
    const math::Vector3d girlBefore = state.GirlFeetWorld;
    if (Require(test.Tick(
    {
        .shouldHoldGroup = true,
    }) &&
                    test.Wait(240) && state.CompanionFeetWorld == companionBefore &&
                    state.GirlFeetWorld == girlBefore && state.CompanionMotion == ActorMotion::Held &&
                    state.GirlMotion == ActorMotion::Held && state.hasGirlArrived == false &&
                    state.hasCompanionArrived == false && HasSameAcceptedState(departure, state),
                "hold cancels movement and both arrivals without touching resources") == false ||
        Require(test.Tick({ .shouldRegroup = true }) && state.isGroupHeld == false,
                "regroup resumes each independent route cursor") == false ||
        WalkToGirlAlcove(test) == false ||
        Require(test.AimAt(test.Level.GetChapter().ObstructionWorld) && test.Tick({ .shouldInteract = true }) &&
                    state.Daylight == 1 && state.ReservedDaylight == 1,
                "the adult's mandatory fatigue pause is separate from the girl's optional rest") == false ||
        test.TalkToGirl() == false || TestGirlPresentation(test) == false ||
        Require(test.Tick({}, PlayableProfile::Widow) && test.Choose(BagExchangeAction::Confirm) &&
                    state.GirlExchangeState.Reply == GirlReply::Unaffordable && state.hasChosenGirlRest == false &&
                    state.Daylight == state.ReservedDaylight && state.Holder == BagHolder::Companion,
                "optional girl rest cannot consume the reserved arrival budget") == false ||
        TestGirlPresentation(test) == false ||
        Require(test.Tick({}, PlayableProfile::Technician) && test.Choose(BagExchangeAction::Confirm) &&
                    state.hasChosenGirlRest == true && state.doesGirlNeedRest == true &&
                    state.GirlRestDaylightSpent == 0,
                "explicit deferral carries the girl's recovery need and leaves resources intact") == false ||
        FinishGirlLeg(test) == false ||
        Require(state.Phase == ChapterPhase::LowerShelter && state.CompletedCount == 2 && state.Fuel == 2 &&
                    state.Daylight == 0 && state.doesGirlNeedRest == true && state.Ledger[1].doesGirlNeedRest == true &&
                    state.Holder == BagHolder::Companion && state.hasGirlArrived == true &&
                    state.hasCompanionArrived == true,
                "all three regroup with the deferred need in the lower-shelter record") == false)
    {
        return false;
    }
    std::puts("Girl Run A: widow / marked / bag companion / fuel 2 / daylight 0 / girl needs lower-shelter recovery; "
              "hold, regroup, stale choices and presentation passed.");
    if (Require(test.Tick({ .shouldReset = true }) && IsChapterReset(test, PlayableProfile::Widow) &&
                    state.GirlExchangeState.Reply == GirlReply::None && state.hasRaisedGirlRestCue == false &&
                    state.doesGirlNeedRest == false,
                "restart clears the girl's accepted and pending cues") == false ||
        test.Tick({}, PlayableProfile::Technician) == false || TestMissedShutter(test, true) == false ||
        TestLong(test, false) == false || test.TalkToGirl() == false || TestGirlPresentation(test) == false)
    {
        return false;
    }
    const TrailState beforeDismiss = state;
    if (Require(test.Tick({ .shouldRestOvernight = true }) && HasSameAcceptedState(beforeDismiss, state),
                "an open actor conversation cannot confirm an unrelated overnight command") == false ||
        Require(test.Choose(BagExchangeAction::Decline) && state.hasVerifiedMarkedLine == false &&
                    state.GirlExchangeState.hasPendingChoice == false && HasSameAcceptedState(beforeDismiss, state),
                "dismissal leaves the landmark unverified and the service path available") == false ||
        Require(test.Tick({}, PlayableProfile::Technician) && test.Choose(BagExchangeAction::Confirm) &&
                    state.Phase == ChapterPhase::MaintenanceHut && state.Hint == TrailHint::InsufficientDaylight &&
                    state.GirlExchangeState.Reply == GirlReply::None && test.Tick({ .shouldRestOvernight = true }) &&
                    test.Choose(BagExchangeAction::Confirm) && state.Day == 2 && state.Fuel == 1 &&
                    test.Tick({}, PlayableProfile::Technician) && test.Choose(BagExchangeAction::Confirm) &&
                    state.NextRoute == OnwardRoute::Service && state.ReservedDaylight == 2 && state.Daylight == 3,
                "the unverified service path remains usable after an explicit overnight rest") == false ||
        WalkToGirlAlcove(test) == false || test.TalkToGirl() == false || TestGirlPresentation(test) == false ||
        test.Tick({}, PlayableProfile::Widow) == false || TestGirlPresentation(test) == false ||
        Require(test.Choose(BagExchangeAction::Confirm) && state.hasChosenGirlRest == true &&
                    state.doesGirlNeedRest == false && state.Daylight == 2 && state.ReservedDaylight == 2 &&
                    state.GirlRestDaylightSpent == 1 && state.Holder == BagHolder::Player &&
                    test.Choose(BagExchangeAction::Confirm) && state.Daylight == 2,
                "one confirmed alcove rest spends one spare daylight once and preserves the player-held bag") ==
            false ||
        FinishGirlLeg(test) == false ||
        Require(state.Phase == ChapterPhase::LowerShelter && state.Day == 2 && state.Fuel == 1 && state.Daylight == 0 &&
                    state.CompletedCount == 2 && state.Ledger[1].doesGirlNeedRest == false &&
                    state.Ledger[1].GirlRestDaylightSpent == 1 &&
                    state.Ledger[1].DaylightSpent == SERVICE_PATH_COST + GIRL_REST_COST &&
                    state.Holder == BagHolder::Player,
                "the rested girl's condition and separate rest charge reach the lower shelter") == false)
    {
        return false;
    }
    std::puts("Girl Run B: technician / service / bag player / fuel 1 / day 2 / daylight 0 / girl rested at alcove; "
              "repeat and demonstrate preserved resources and bag.");
    return Require(test.Tick({ .shouldReset = true }) && IsChapterReset(test, PlayableProfile::Technician) &&
                       state.GirlExchangeState.hasPendingChoice == false && state.GirlRestDaylightSpent == 0 &&
                       state.isGroupHeld == false,
                   "second restart restores all actors, resources and an empty girl/chapter history");
}

bool TestGirlPendingReset(Playtest& inoutTest) noexcept
{
    Playtest& test = inoutTest;
    if (test.Tick({ .shouldReset = true }) == false || TestShort(test) == false || test.TalkToGirl() == false ||
        test.Choose(BagExchangeAction::Demonstrate) == false || test.Tick({ .shouldReset = true }) == false ||
        IsChapterReset(test, PlayableProfile::Widow) == false)
    {
        return false;
    }
    const TrailState reset = test.Game.GetState();
    return Require(test.Choose(BagExchangeAction::Confirm) &&
                       test.Game.GetState().GirlExchangeState.hasPendingChoice == false &&
                       test.Game.GetState().GirlExchangeState.Reply == GirlReply::None &&
                       HasSameAcceptedState(reset, test.Game.GetState()),
                   "reset cancels the demonstrated girl proposal and its stale confirm cannot change the next run");
}

bool TestGirlBlocked(Playtest& inoutTest) noexcept
{
    Playtest& test = inoutTest;
    const TrailState& state = test.Game.GetState();
    if (test.Tick({ .shouldReset = true }) == false || TestShutterRepair(test) == false || TestShort(test) == false ||
        test.VerifyLandmark() == false || test.Tick({}, PlayableProfile::Widow) == false ||
        test.Choose(BagExchangeAction::Confirm) == false || test.Wait(4800) == false)
    {
        return false;
    }
    const TrailState before = state;
    if (Require(state.GirlMotion == ActorMotion::Blocked && state.CompanionMotion == ActorMotion::Waiting &&
                    state.GirlFeetWorld != state.CompanionFeetWorld && state.hasGirlArrived == false &&
                    state.CompletedCount == 1,
                "only the girl's route is blocked; the companion reaches the safe waiting point independently") ==
            false ||
        Require(test.Tick({ .shouldHoldGroup = true }) && test.Wait(240) && test.Tick({ .shouldRegroup = true }) &&
                    test.Wait(240) && state.GirlMotion == ActorMotion::Blocked && state.hasArrivedTogether == false &&
                    state.hasGirlArrived == false && HasSameAcceptedState(before, state),
                "cancel and regroup do not teleport past an obstruction or accept a stale arrival") == false)
    {
        std::fprintf(stderr,
                     "Blocked case girl=%u at(%.3f,%.3f) companion=%u at(%.3f,%.3f) phase=%u ledger=%zu\n",
                     static_cast<unsigned>(state.GirlMotion),
                     state.GirlFeetWorld.X,
                     state.GirlFeetWorld.Z,
                     static_cast<unsigned>(state.CompanionMotion),
                     state.CompanionFeetWorld.X,
                     state.CompanionFeetWorld.Z,
                     static_cast<unsigned>(state.Phase),
                     state.CompletedCount);
        return false;
    }
    std::puts("Girl blocked Run: independent blocked/waiting actors; no arrival, resource charge or stale "
              "confirmation; hold and regroup preserved state.");
    return Require(test.Tick({ .shouldReset = true }) && IsChapterReset(test, PlayableProfile::Widow) &&
                       state.GirlExchangeState.Reply == GirlReply::None && state.GirlMotion == ActorMotion::Idle &&
                       state.CompanionMotion == ActorMotion::Idle,
                   "restart clears blocked and interrupted follow paths");
}

bool MeasureChapterObstruction(const char* root, float64& outStopX, float64& outRenderedMinimumX) noexcept
{
    Room room;
    if (room.Initialize(Level::Trail, root) == false)
    {
        return false;
    }
    bool hasRenderedCorner = false;
    for (const Surface& surface : room.GetSurfaces())
    {
        for (uint32 index = 0; index < surface.CornerCount; ++index)
        {
            const math::Vector3 cornerWorld = surface.CornersWorld[index];
            if (surface.Role == SurfaceRole::Blocker && math::Abs(cornerWorld.Y - 2.6F) < 0.001F &&
                math::Abs(cornerWorld.Z + 39) <= 0.501F)
            {
                outRenderedMinimumX = hasRenderedCorner == false
                                          ? cornerWorld.X
                                          : math::Min(outRenderedMinimumX, static_cast<float64>(cornerWorld.X));
                hasRenderedCorner = true;
            }
        }
    }
    if (Require(hasRenderedCorner, "the post has renderable triangles at its authored bounds") == false)
    {
        return false;
    }
    // Cross the specific collidable post at the alcove, clear of the roof and shelter walls.
    Player player{ .FeetWorld = {-8, 0.6, -39} };
    constexpr int WALK_TICKS = 360;
    for (int tick = 0; tick < WALK_TICKS; ++tick)
    {
        if (room.Step({ .Right = 1 }, player) == false)
        {
            return false;
        }
    }
    outStopX = player.FeetWorld.X;
    return true;
}

bool TestChapterWorld(const char* original, const char* edited) noexcept
{
    float64 originalStopX = 0;
    float64 editedStopX = 0;
    float64 originalRenderedX = 0;
    float64 editedRenderedX = 0;
    Playtest test;
    if (MeasureChapterObstruction(original, originalStopX, originalRenderedX) == false ||
        MeasureChapterObstruction(edited, editedStopX, editedRenderedX) == false ||
        test.Level.Initialize(Level::Trail, edited) == false || test.Tick({ .shouldReset = true }) == false ||
        TestShort(test) == false || test.VerifyLandmark() == false || test.Tick({}, PlayableProfile::Widow) == false ||
        test.Choose(BagExchangeAction::Confirm) == false)
    {
        return false;
    }
    const TrailState& state = test.Game.GetState();
    const uint32 reserved = state.ReservedDaylight;
    if (Require(test.Level.Initialize(Level::Trail, edited) && state.ReservedDaylight == reserved &&
                    state.CompletedCount == 1 && state.Daylight == 2,
                "reloading saved bindings preserves the live reservation and ledger") == false)
    {
        return false;
    }
    const ChapterLayout& layout = test.Level.GetChapter();
    for (usize index = 0; index < layout.MarkedCount; ++index)
    {
        if (test.WalkTo(layout.MarkedWorld[index].X, layout.MarkedWorld[index].Z) == false)
        {
            return false;
        }
        if (layout.MarkedWorld[index] == layout.AlcoveWorld &&
            (test.Tick({ .shouldInteract = true }) == false || test.ResolveGirlRest(false) == false))
        {
            return false;
        }
    }
    if (Require(test.WalkTo(0, -49) && test.Wait(COMPANION_ARRIVAL_TICKS * 2) &&
                    state.Phase == ChapterPhase::SecondLeg && state.CompletedCount == 1,
                "moving the saved arrival marker removes the old arrival region") == false ||
        Require(test.WalkTo(layout.ArrivalWorld.X, layout.ArrivalWorld.Z) && test.Wait(120) &&
                    state.Phase == ChapterPhase::LowerShelter && state.CompletedCount == 2,
                "the new World position admits all three actors and records one arrival") == false)
    {
        return false;
    }
    constexpr float64 EDIT_DISTANCE_METRES = -2;
    constexpr float64 EDIT_TOLERANCE_METRES = 0.002;
    std::printf("Edited chapter: arrival X %.3f, obstruction collision stop X %.3f -> %.3f.\n",
                layout.ArrivalWorld.X,
                originalStopX,
                editedStopX);
    return Require(math::Abs(editedRenderedX - originalRenderedX - EDIT_DISTANCE_METRES) < EDIT_TOLERANCE_METRES,
                   "the post's renderer triangles follow the same saved World edit") &&
           Require(math::Abs(editedStopX - originalStopX - EDIT_DISTANCE_METRES) < EDIT_TOLERANCE_METRES,
                   "the saved alcove obstruction moves the physical walking stop by two metres");
}

bool MeasureLedge(const char* source, float64& outFrontZ, float64& outStopZ) noexcept
{
    Playtest test;
    if (test.Level.Initialize(Level::Trail, source) == false || test.Tick({ .shouldReset = true }) == false ||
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
        if (test.Tick({ .Forward = 1 }) == false)
        {
            return false;
        }
    }
    outStopZ = test.View.FeetWorld.Z;
    constexpr float64 BODY_CLEARANCE_METRES = 0.262;
    return Require(math::Abs(outStopZ - outFrontZ - BODY_CLEARANCE_METRES) < POSITION_TOLERANCE,
                   "walking stops one body clearance before the drawn ledge") &&
           Require(test.Tick({ .shouldReset = true }) && TestShort(test),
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

bool TestLedgePreview(const char* original, const char* obstructed) noexcept
{
    Playtest test;
    Room blockedRoom;
    if (Require(test.Level.Initialize(Level::Trail, original) && blockedRoom.Initialize(Level::Trail, obstructed),
                "cook the original trail and the trial copy with a landing obstruction") == false ||
        test.Tick({ .shouldReset = true }) == false || TestShutterRepair(test) == false)
    {
        return false;
    }
    const TrailState& state = test.Game.GetState();
    const float64 stepFrontZ = test.Level.GetLedge().GetFrontWorld().Z;
    const float64 stepApproachZ = stepFrontZ + 0.34;
    const auto walkToLedge = [&test, stepApproachZ] {
        return test.WalkTo(SHORT_CENTER_X, FORK_TEST_Z) && test.WalkTo(SHORT_CENTER_X, stepApproachZ);
    };
    const auto exchangeBag = [&test] {
        return test.WalkTo(SHORT_CENTER_X, FORK_TEST_Z) && test.WalkTo(0, FORK_TEST_Z) && test.ConfirmHandoff();
    };
    if (Require(test.WalkTo(0, FORK_TEST_Z) && walkToLedge() && state.Holder == BagHolder::Player,
                "approach the authored ledge with the bag") == false)
    {
        return false;
    }
    const math::Vector3d loadedFeetWorld = test.View.FeetWorld;
    const LedgePreview carrying = test.Game.PreviewLedge(test.Level, test.View);
    if (Require(carrying.Outcome == LedgeOutcome::NeedsFreeHand && test.View.FeetWorld == loadedFeetWorld &&
                    state.SelectedRoute == Route::Undecided && test.Game.GetLastLedgeRequest() == LedgeOutcome::None,
                "a loaded Widow sees the denial before any step request or route commitment") == false ||
        Require(test.Tick({ .shouldInteract = true }) &&
                    test.Game.GetLastLedgeRequest() == LedgeOutcome::NeedsFreeHand &&
                    test.View.FeetWorld == loadedFeetWorld,
                "an explicit loaded attempt reports the same rule and preserves footing") == false ||
        Require(exchangeBag() && test.Game.PreviewLedge(test.Level, test.View).Outcome == LedgeOutcome::None &&
                    state.Holder == BagHolder::Companion && walkToLedge(),
                "leaving range clears the cue and a handoff frees the hand") == false ||
        Require(test.Game.PreviewLedge(test.Level, test.View).Outcome == LedgeOutcome::Clear && exchangeBag() &&
                    state.Holder == BagHolder::Player && walkToLedge() &&
                    test.Game.PreviewLedge(test.Level, test.View).Outcome == LedgeOutcome::NeedsFreeHand,
                "the preview refreshes after handoff and after taking the bag back") == false ||
        Require(exchangeBag() && state.Holder == BagHolder::Companion && walkToLedge(),
                "approach the same ledge with a free hand for the obstruction comparison") == false)
    {
        return false;
    }

    const Player before = test.View;
    const uint32 daylight = state.Daylight;
    const LedgePreview clear = test.Game.PreviewLedge(test.Level, test.View);
    const LedgePreview blocked = test.Game.PreviewLedge(blockedRoom, test.View);
    if (Require(clear.Outcome == LedgeOutcome::Clear && blocked.Outcome == LedgeOutcome::LandingBlocked &&
                    clear.LandingWorld == blocked.LandingWorld && test.View.FeetWorld == before.FeetWorld &&
                    test.View.Look.Yaw == before.Look.Yaw && test.View.Look.Pitch == before.Look.Pitch &&
                    state.Daylight == daylight && state.SelectedRoute == Route::Undecided &&
                    test.Game.GetLastLedgeRequest() == LedgeOutcome::None,
                "the same target refreshes from clear to blocked without moving or committing anything") == false ||
        Require(test.Game.Step(blockedRoom, { .LookDelta = {7, 4}, .shouldInteract = true }, test.View) &&
                    test.Game.GetLastLedgeRequest() == LedgeOutcome::LandingBlocked &&
                    test.View.FeetWorld == before.FeetWorld && test.View.Look.Yaw != before.Look.Yaw &&
                    state.SelectedRoute == Route::Undecided && state.Daylight == daylight,
                "an explicit request rechecks the obstruction while look remains responsive") == false)
    {
        return false;
    }
    const float32 yaw = test.View.Look.Yaw;
    constexpr float64 LANDING_TOLERANCE_METRES = 0.01;
    return Require(test.Tick({ .LookDelta = {7, 4}, .shouldInteract = true }) &&
                       test.Game.GetLastLedgeRequest() == LedgeOutcome::Clear && state.SelectedRoute == Route::Short &&
                       test.View.FeetWorld.Z < stepFrontZ &&
                       math::Length(test.View.FeetWorld - clear.LandingWorld) < LANDING_TOLERANCE_METRES &&
                       test.View.Look.Yaw != yaw &&
                       test.Game.PreviewLedge(test.Level, test.View).Outcome == LedgeOutcome::None &&
                       test.Tick({}) && test.Game.GetLastLedgeRequest() == LedgeOutcome::None,
                   "a new request lands at the preview marker and clears the one-shot result");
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
    if (argumentCount == 4 && std::string_view{arguments[1]} == "--ledge-preview")
    {
        return TestLedgePreview(arguments[2], arguments[3]) == true ? 0 : 1;
    }
    if (argumentCount == 3 &&
        (std::string_view{arguments[1]} == "--girl" || std::string_view{arguments[1]} == "--girl-blocked" ||
         std::string_view{arguments[1]} == "--girl-reset"))
    {
        Playtest test;
        if (test.Level.Initialize(Level::Trail, arguments[2]) == false)
        {
            return 1;
        }
        const bool isPassed = std::string_view{arguments[1]} == "--girl"         ? TestGirl(test)
                              : std::string_view{arguments[1]} == "--girl-reset" ? TestGirlPendingReset(test)
                                                                                 : TestGirlBlocked(test);
        return isPassed == true ? 0 : 1;
    }
    if (argumentCount == 3 && std::string_view{arguments[1]} == "--lowered-summit")
    {
        Playtest test;
        constexpr float64 LOWERED_METRES = -2;
        return test.Level.Initialize(Level::Trail, arguments[2]) == true && TestTerrain(test, LOWERED_METRES) == true
                   ? 0
                   : 1;
    }
    if (argumentCount == 3 && std::string_view{arguments[1]} == "--recovery")
    {
        Playtest test;
        return test.Level.Initialize(Level::Trail, arguments[2]) == true && TestRecovery(test) == true ? 0 : 1;
    }
    if (argumentCount == 4 && std::string_view{arguments[1]} == "--chapter-world")
    {
        return TestChapterWorld(arguments[2], arguments[3]) == true ? 0 : 1;
    }
    if (argumentCount == 4 && std::string_view{arguments[1]} == "--lighting")
    {
        return TestEditedLighting(arguments[2], arguments[3]) == true ? 0 : 1;
    }
    if (argumentCount == 3 && std::string_view{arguments[1]} == "--chapter")
    {
        Playtest test;
        return test.Level.Initialize(Level::Trail, arguments[2]) == true && TestChapter(test) == true ? 0 : 1;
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
        Require(test.Tick({ .shouldReset = true }) && IsReset(test), "start at the refuge") == false ||
        TestCrouch(test) == false ||
        Require(test.Tick({ .shouldReset = true }) && IsReset(test), "restart after crouching and looking") == false ||
        TestShutterRepair(test) == false || TestShort(test) == false ||
        Require(test.Game.GetState().Fuel == INITIAL_FUEL, "short route preserves two fuel after repair") == false ||
        Require(test.Tick({ .shouldReset = true }) && IsReset(test), "restart after short-route arrival") == false ||
        TestShutterRepair(test) == false || TestLong(test, false) == false ||
        Require(test.Game.GetState().Fuel == INITIAL_FUEL, "long route preserves two fuel after repair") == false ||
        Require(test.Tick({ .shouldReset = true }) && IsReset(test), "restart after long-route arrival") == false ||
        TestMissedShutter(test, true) == false || TestShort(test) == false ||
        Require(test.Game.GetState().Fuel == INITIAL_FUEL - MISSED_SHUTTER_FUEL_COST,
                "short route carries one fuel after stepping clear") == false ||
        Require(test.Tick({ .shouldReset = true }) && IsReset(test), "restart after spending fuel") == false ||
        TestMissedShutter(test, false) == false || TestLong(test, true) == false ||
        Require(test.Game.GetState().Fuel == INITIAL_FUEL - MISSED_SHUTTER_FUEL_COST,
                "long route carries one fuel after timing out") == false ||
        TestTechnician(test) == false || TestCompanionExchange(test) == false || TestChapter(test) == false)
    {
        return 1;
    }
    std::puts("Passed terrain collision, crouch clearance, both profiles, profile locking, bag handoff, both routes, "
              "companion choices, arrival fatigue, shutter outcomes, and restart.");
    return 0;
}
