#include "../src/room.h"

#include <cstdio>

namespace
{
using namespace dolomites;

[[nodiscard]] bool Advance(const Room& room, const Controls& controls, int steps, Player& inoutPlayer) noexcept
{
    for (int step = 0; step < steps; ++step)
    {
        if (room.Step(controls, inoutPlayer) == false)
        {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool Require(bool isTrue, const char* scenario) noexcept
{
    if (isTrue == false)
    {
        std::fprintf(stderr, "Failed: %s\n", scenario);
    }
    return isTrue;
}
} // namespace

int main()
{
    Room room;
    Player player;
    if (Require(room.Initialize(), "cook render-aligned colliders") == false ||
        Require(room.Step({.shouldInteract = true}, player) && player.isSwitchOn == false, "out-of-range use") ==
            false ||
        Require(Advance(room, {.Forward = 1}, 240, player), "walk into the obstacle") == false)
    {
        return 1;
    }
    const float64 wallZ = player.FeetWorld.Z;
    if (Require(wallZ > 0.46 && wallZ < 0.47, "the player's AABB stops at the obstacle") == false ||
        Require(Advance(room, {.Forward = 1}, 240, player) && player.FeetWorld.Z == wallZ,
                "holding forward cannot cross the wall") == false ||
        Require(room.Step({.LookDelta = {120, -40}}, player) && player.Look.Yaw < 0 && player.Look.Pitch > 0,
                "pointer deltas change yaw and pitch") == false ||
        Require(room.Step({.shouldReset = true}, player) && player.FeetWorld == SPAWN_WORLD && player.Look.Yaw == 0,
                "reset restores the accepted spawn and aim") == false)
    {
        return 1;
    }
    if (Require(Advance(room, {.Right = -1}, 112, player), "strafe into the ramp lane") == false ||
        Require(Advance(room, {.Forward = 1}, 235, player) && player.FeetWorld.Y > 0.55 && player.FeetWorld.Y < 0.75,
                "the player matches the ramp slope") == false ||
        Require(Advance(room, {.Forward = 1}, 135, player) && player.FeetWorld.Y > 1.29 && player.FeetWorld.Y < 1.31 &&
                    player.isLookingAtSwitch == true,
                "reach the landing and focus the switch") == false ||
        Require(room.Step({.shouldInteract = true}, player) && player.isSwitchOn == true, "use flips the panel once") ==
            false ||
        Require(Advance(room, {}, 120, player) && player.isSwitchOn == true, "the accepted switch state persists") ==
            false ||
        Require(room.Step({.LookDelta = {300, 0}, .shouldInteract = true}, player) &&
                    player.isLookingAtSwitch == false && player.isSwitchOn == true,
                "looking away rejects use") == false ||
        Require(room.Step({.shouldReset = true}, player) && player.FeetWorld == SPAWN_WORLD &&
                    player.isSwitchOn == false,
                "reset restores the switch") == false)
    {
        return 1;
    }
    return 0;
}
