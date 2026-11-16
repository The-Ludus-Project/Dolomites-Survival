#pragma once

#include "room.h"

namespace dolomites::trail_layout
{
inline constexpr math::Vector3d PLAYER_SPAWN_WORLD{0, 0, 8.2};
inline constexpr math::Vector3d COMPANION_SPAWN_WORLD{0.8, 0, 5.1};
inline constexpr math::Vector3d COMPANION_FORK_WORLD{0, 0, 0.25};
inline constexpr float32 REFUGE_EXIT_Z = 3.2F;
inline constexpr float32 FORK_EXIT_Z = -1.6F;
inline constexpr float32 LONG_COMMIT_Z = -2.8F;
inline constexpr float32 STEP_Z = -6.1F;
inline constexpr float32 STEP_BOTTOM_Y = 1.40F;
inline constexpr float32 STEP_TOP_Y = 2.0F;
inline constexpr float32 MERGE_Z = -13.6F;
inline constexpr float32 MERGE_Y = 0.60F;
inline constexpr float32 HUT_DOOR_Z = -17.60F;
inline constexpr float32 HUT_ARRIVAL_Z = -18.4F;
inline constexpr float32 HUT_BACK_Z = -21.0F;
inline constexpr float32 HUT_HALF_WIDTH = 3.0F;
inline constexpr float32 SHORT_CENTER_X = -3.5F;
inline constexpr float32 LONG_CENTER_X = 3.5F;
inline constexpr float32 ROUTE_HALF_WIDTH = 2.5F;

struct TrailRow final
{
    float32 CenterX;
    float32 Elevation;
    float32 Depth;
};

inline constexpr TrailRow SHORT_APPROACH[]{
    {SHORT_CENTER_X, 0, FORK_EXIT_Z},
    {SHORT_CENTER_X, STEP_BOTTOM_Y, -5.1F},
    {SHORT_CENTER_X, STEP_BOTTOM_Y, STEP_Z},
};

inline constexpr TrailRow SHORT_DESCENT[]{
    {SHORT_CENTER_X, STEP_TOP_Y, STEP_Z},
    {SHORT_CENTER_X, STEP_TOP_Y, -7.4F},
    {SHORT_CENTER_X, MERGE_Y, MERGE_Z},
};

inline constexpr TrailRow LONG_TRAIL[]{
    {LONG_CENTER_X, 0, FORK_EXIT_Z},
    {6.4F, 0.15F, -4.6F},
    {8.0F, 0.31F, -8.1F},
    {6.8F, 0.47F, -11.0F},
    {LONG_CENTER_X, MERGE_Y, MERGE_Z},
};

inline constexpr math::Vector3d COMPANION_APPROACH[]{
    {0.8, 0, 3.8},
    COMPANION_FORK_WORLD,
};

inline constexpr math::Vector3d SHORT_WAYPOINTS[]{
    {SHORT_CENTER_X, 0, FORK_EXIT_Z},
    {SHORT_CENTER_X, STEP_BOTTOM_Y, SHORT_APPROACH[1].Depth},
    {SHORT_CENTER_X, STEP_BOTTOM_Y, STEP_Z},
    {SHORT_CENTER_X, STEP_TOP_Y, STEP_Z},
    {SHORT_CENTER_X, STEP_TOP_Y, SHORT_DESCENT[1].Depth},
    {SHORT_CENTER_X, MERGE_Y, MERGE_Z},
    {0.9, MERGE_Y, -16.5},
    {0.9, MERGE_Y, -19.5},
};

inline constexpr math::Vector3d LONG_WAYPOINTS[]{
    {LONG_CENTER_X, 0, FORK_EXIT_Z},
    {LONG_TRAIL[1].CenterX, LONG_TRAIL[1].Elevation, LONG_TRAIL[1].Depth},
    {LONG_TRAIL[2].CenterX, LONG_TRAIL[2].Elevation, LONG_TRAIL[2].Depth},
    {LONG_TRAIL[3].CenterX, LONG_TRAIL[3].Elevation, LONG_TRAIL[3].Depth},
    {LONG_CENTER_X, MERGE_Y, MERGE_Z},
    {0.9, MERGE_Y, -16.5},
    {0.9, MERGE_Y, -19.5},
};
} // namespace dolomites::trail_layout
