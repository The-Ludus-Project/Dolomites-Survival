#pragma once

#include "room.h"

namespace dolomites::trail_layout
{
inline constexpr math::Vector3d COMPANION_FORK_WORLD{0, 0, 0.25};
inline constexpr float32 REFUGE_EXIT_Z = 3.2F;
inline constexpr float32 FORK_EXIT_Z = -1.6F;
inline constexpr float32 LONG_COMMIT_Z = -2.8F;
inline constexpr float32 MERGE_Z = -13.6F;
inline constexpr float32 MERGE_Y = 0.60F;
inline constexpr float32 HUT_ARRIVAL_Z = -18.4F;
inline constexpr float32 HUT_BACK_Z = -21.0F;
inline constexpr float32 HUT_HALF_WIDTH = 3.0F;
inline constexpr float32 SHORT_CENTER_X = -3.5F;
inline constexpr float32 LONG_CENTER_X = 3.5F;

struct TrailRow final
{
    float32 CenterX;
    float32 Elevation;
    float32 Depth;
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

inline constexpr math::Vector3d COMPANION_HUT_APPROACH_WORLD{0.9, MERGE_Y, -16.5};
inline constexpr math::Vector3d COMPANION_HUT_ARRIVAL_WORLD{0.9, MERGE_Y, -19.5};

inline constexpr math::Vector3d LONG_WAYPOINTS[]{
    {LONG_CENTER_X, 0, FORK_EXIT_Z},
    {LONG_TRAIL[1].CenterX, LONG_TRAIL[1].Elevation, LONG_TRAIL[1].Depth},
    {LONG_TRAIL[2].CenterX, LONG_TRAIL[2].Elevation, LONG_TRAIL[2].Depth},
    {LONG_TRAIL[3].CenterX, LONG_TRAIL[3].Elevation, LONG_TRAIL[3].Depth},
    {LONG_CENTER_X, MERGE_Y, MERGE_Z},
    COMPANION_HUT_APPROACH_WORLD,
    COMPANION_HUT_ARRIVAL_WORLD,
};
} // namespace dolomites::trail_layout
