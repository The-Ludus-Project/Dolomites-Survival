#include "trail_layout.h"

namespace dolomites
{
void Room::buildTrail() noexcept
{
    using namespace trail_layout;

    constexpr SurfaceRole SOLID = SurfaceRole::Blocker;
    constexpr SurfaceRole GROUND = SurfaceRole::Support;
    constexpr math::Vector4 STONE{0.17F, 0.24F, 0.29F, 1};
    constexpr math::Vector4 DARK_STONE{0.10F, 0.15F, 0.18F, 1};
    constexpr math::Vector4 TIMBER{0.38F, 0.24F, 0.14F, 1};
    constexpr math::Vector4 WARM_PLASTER{0.48F, 0.41F, 0.30F, 1};
    constexpr math::Vector4 SNOW{0.73F, 0.84F, 0.88F, 1};
    constexpr math::Vector4 SHORT_MARKER{0.92F, 0.47F, 0.15F, 1};
    constexpr math::Vector4 LONG_MARKER{0.18F, 0.69F, 0.82F, 1};
    constexpr math::Vector4 HUT_RED{0.63F, 0.21F, 0.14F, 1};
    constexpr math::Vector4 COAT{0.28F, 0.56F, 0.43F, 1};
    constexpr math::Vector4 SKIN{0.65F, 0.46F, 0.30F, 1};
    constexpr math::Vector4 BAG{0.83F, 0.57F, 0.23F, 1};

    const auto quad = [this](math::Vector3 a,
                             math::Vector3 b,
                             math::Vector3 c,
                             math::Vector3 d,
                             math::Vector4 color,
                             SurfaceRole role = SurfaceRole::Decoration) noexcept {
        addSurface({{a, b, c, d}, CORNERS_PER_QUAD, color, role});
    };
    const auto triangle = [this](math::Vector3 a, math::Vector3 b, math::Vector3 c, math::Vector4 color) noexcept {
        constexpr uint32 TRIANGLE_CORNERS = 3;
        addSurface({{a, b, c, {}}, TRIANGLE_CORNERS, color});
    };
    const auto deck =
        [&quad](float32 left, float32 right, float32 near, float32 far, float32 height, math::Vector4 color) noexcept {
            quad({left, height, near}, {right, height, near}, {right, height, far}, {left, height, far}, color, GROUND);
        };
    const auto wall = [&quad](float32 left,
                              float32 right,
                              float32 base,
                              float32 top,
                              float32 atZ,
                              math::Vector4 color,
                              SurfaceRole role = SurfaceRole::Blocker) noexcept {
        quad({left, base, atZ}, {right, base, atZ}, {right, top, atZ}, {left, top, atZ}, color, role);
    };
    const auto side = [&quad](math::Vector3 near, math::Vector3 far, float32 height, math::Vector4 color) noexcept {
        quad(near, far, far + math::Vector3{0, height, 0}, near + math::Vector3{0, height, 0}, color, SOLID);
    };
    const auto box = [&quad](math::Vector3 low,
                             math::Vector3 high,
                             math::Vector4 color,
                             SurfaceRole role = SurfaceRole::Decoration) noexcept {
        const float32 left = low.X;
        const float32 bottom = low.Y;
        const float32 far = low.Z;
        const float32 right = high.X;
        const float32 top = high.Y;
        const float32 near = high.Z;
        quad({left, bottom, near}, {right, bottom, near}, {right, top, near}, {left, top, near}, color, role);
        quad({right, bottom, far}, {left, bottom, far}, {left, top, far}, {right, top, far}, color, role);
        quad({left, bottom, far}, {left, bottom, near}, {left, top, near}, {left, top, far}, color, role);
        quad({right, bottom, near}, {right, bottom, far}, {right, top, far}, {right, top, near}, color, role);
        quad({left, top, near}, {right, top, near}, {right, top, far}, {left, top, far}, color, role);
        quad({left, bottom, far}, {right, bottom, far}, {right, bottom, near}, {left, bottom, near}, color, role);
    };

    constexpr float32 REFUGE_HALF_WIDTH = 3.8F;
    constexpr float32 REFUGE_BACK_Z = 10;
    constexpr float32 REFUGE_CEILING_Y = 3.2F;
    constexpr float32 REFUGE_EXIT_HALF_WIDTH = 1.3F;
    constexpr float32 REFUGE_LINTEL_Y = 2.35F;
    deck(-REFUGE_HALF_WIDTH, REFUGE_HALF_WIDTH, REFUGE_BACK_Z, REFUGE_EXIT_Z, 0, TIMBER);
    wall(REFUGE_HALF_WIDTH, -REFUGE_HALF_WIDTH, 0, REFUGE_CEILING_Y, REFUGE_BACK_Z, WARM_PLASTER);
    wall(-REFUGE_HALF_WIDTH, -REFUGE_EXIT_HALF_WIDTH, 0, REFUGE_CEILING_Y, REFUGE_EXIT_Z, WARM_PLASTER);
    wall(REFUGE_EXIT_HALF_WIDTH, REFUGE_HALF_WIDTH, 0, REFUGE_CEILING_Y, REFUGE_EXIT_Z, WARM_PLASTER);
    wall(-REFUGE_EXIT_HALF_WIDTH, REFUGE_EXIT_HALF_WIDTH, REFUGE_LINTEL_Y, REFUGE_CEILING_Y, REFUGE_EXIT_Z, TIMBER);
    side({-REFUGE_HALF_WIDTH, 0, REFUGE_BACK_Z}, {-REFUGE_HALF_WIDTH, 0, REFUGE_EXIT_Z}, REFUGE_CEILING_Y, STONE);
    side({REFUGE_HALF_WIDTH, 0, REFUGE_EXIT_Z}, {REFUGE_HALF_WIDTH, 0, REFUGE_BACK_Z}, REFUGE_CEILING_Y, STONE);
    quad({-REFUGE_HALF_WIDTH, REFUGE_CEILING_Y, REFUGE_EXIT_Z},
         {REFUGE_HALF_WIDTH, REFUGE_CEILING_Y, REFUGE_EXIT_Z},
         {REFUGE_HALF_WIDTH, REFUGE_CEILING_Y, REFUGE_BACK_Z},
         {-REFUGE_HALF_WIDTH, REFUGE_CEILING_Y, REFUGE_BACK_Z},
         TIMBER,
         SOLID);
    box({-3.3F, 1.26F, 5.4F}, {-1.6F, 1.53F, 6.3F}, TIMBER, SOLID);
    box({-3.3F, 0, 5.4F}, {-3.18F, 1.26F, 6.3F}, DARK_STONE, SOLID);
    box({2.35F, 0, 5.15F}, {3.2F, 1.0F, 6.1F}, DARK_STONE, SOLID);
    box({2.67F, 1.0F, 5.36F}, {2.88F, REFUGE_CEILING_Y, 5.57F}, DARK_STONE);

    constexpr float32 APRON_HALF_WIDTH = 6.6F;
    constexpr float32 RAIL_HEIGHT = 0.48F;
    constexpr float32 INNER_OPENING_X = 1.0F;
    constexpr float32 OUTER_OPENING_X = 6.0F;
    deck(-APRON_HALF_WIDTH, APRON_HALF_WIDTH, REFUGE_EXIT_Z, FORK_EXIT_Z, 0, SNOW);
    wall(-APRON_HALF_WIDTH, -REFUGE_HALF_WIDTH, 0, RAIL_HEIGHT, REFUGE_EXIT_Z, STONE);
    wall(REFUGE_HALF_WIDTH, APRON_HALF_WIDTH, 0, RAIL_HEIGHT, REFUGE_EXIT_Z, STONE);
    side({-APRON_HALF_WIDTH, 0, REFUGE_EXIT_Z}, {-APRON_HALF_WIDTH, 0, FORK_EXIT_Z}, RAIL_HEIGHT, STONE);
    side({APRON_HALF_WIDTH, 0, FORK_EXIT_Z}, {APRON_HALF_WIDTH, 0, REFUGE_EXIT_Z}, RAIL_HEIGHT, STONE);
    wall(-APRON_HALF_WIDTH, -OUTER_OPENING_X, 0, RAIL_HEIGHT, FORK_EXIT_Z, STONE);
    wall(-INNER_OPENING_X, INNER_OPENING_X, 0, RAIL_HEIGHT, FORK_EXIT_Z, STONE);
    wall(OUTER_OPENING_X, APRON_HALF_WIDTH, 0, RAIL_HEIGHT, FORK_EXIT_Z, STONE);

    const auto ribbon = [&quad, &side, &SNOW](const auto& rows, math::Vector4 railColor) noexcept {
        for (usize rowIndex = 1; rowIndex < sizeof(rows) / sizeof(rows[0]); ++rowIndex)
        {
            const TrailRow& near = rows[rowIndex - 1];
            const TrailRow& far = rows[rowIndex];
            const math::Vector3 leftNear{near.CenterX - ROUTE_HALF_WIDTH, near.Elevation, near.Depth};
            const math::Vector3 rightNear{near.CenterX + ROUTE_HALF_WIDTH, near.Elevation, near.Depth};
            const math::Vector3 leftFar{far.CenterX - ROUTE_HALF_WIDTH, far.Elevation, far.Depth};
            const math::Vector3 rightFar{far.CenterX + ROUTE_HALF_WIDTH, far.Elevation, far.Depth};
            quad(leftNear, rightNear, rightFar, leftFar, SNOW, GROUND);
            side(leftNear, leftFar, RAIL_HEIGHT, railColor);
            side(rightFar, rightNear, RAIL_HEIGHT, railColor);
        }
    };
    ribbon(SHORT_APPROACH, SHORT_MARKER);
    ribbon(SHORT_DESCENT, SHORT_MARKER);
    ribbon(LONG_TRAIL, LONG_MARKER);

    wall(-OUTER_OPENING_X, -INNER_OPENING_X, STEP_BOTTOM_Y, STEP_TOP_Y, STEP_Z, TIMBER);
    // Close the two side gaps between the lower and upper rails at the ledge.
    wall(-OUTER_OPENING_X, -OUTER_OPENING_X + 0.14F, STEP_BOTTOM_Y, STEP_TOP_Y + RAIL_HEIGHT, STEP_Z, SHORT_MARKER);
    wall(-INNER_OPENING_X - 0.14F, -INNER_OPENING_X, STEP_BOTTOM_Y, STEP_TOP_Y + RAIL_HEIGHT, STEP_Z, SHORT_MARKER);

    box({-1.1F, 0, -1.64F}, {-0.88F, 1.7F, -1.48F}, SHORT_MARKER);
    box({0.88F, 0, -1.64F}, {1.1F, 1.7F, -1.48F}, LONG_MARKER);

    constexpr float32 APRON_TOP_Y = MERGE_Y + RAIL_HEIGHT;
    deck(-APRON_HALF_WIDTH, APRON_HALF_WIDTH, MERGE_Z, HUT_DOOR_Z, MERGE_Y, SNOW);
    side({-APRON_HALF_WIDTH, MERGE_Y, MERGE_Z}, {-APRON_HALF_WIDTH, MERGE_Y, HUT_DOOR_Z}, RAIL_HEIGHT, STONE);
    side({APRON_HALF_WIDTH, MERGE_Y, HUT_DOOR_Z}, {APRON_HALF_WIDTH, MERGE_Y, MERGE_Z}, RAIL_HEIGHT, STONE);
    wall(-OUTER_OPENING_X, -APRON_HALF_WIDTH, MERGE_Y, APRON_TOP_Y, MERGE_Z, STONE);
    wall(INNER_OPENING_X, -INNER_OPENING_X, MERGE_Y, APRON_TOP_Y, MERGE_Z, STONE);
    wall(APRON_HALF_WIDTH, OUTER_OPENING_X, MERGE_Y, APRON_TOP_Y, MERGE_Z, STONE);
    wall(-APRON_HALF_WIDTH, -HUT_HALF_WIDTH, MERGE_Y, APRON_TOP_Y, HUT_DOOR_Z, STONE);
    wall(HUT_HALF_WIDTH, APRON_HALF_WIDTH, MERGE_Y, APRON_TOP_Y, HUT_DOOR_Z, STONE);

    constexpr float32 DOOR_HALF_WIDTH = 1.4F;
    constexpr float32 HUT_WALL_HEIGHT = 2.9F;
    constexpr float32 HUT_EAVE_Y = MERGE_Y + HUT_WALL_HEIGHT;
    constexpr float32 HUT_RIDGE_Y = 4.9F;
    deck(-HUT_HALF_WIDTH, HUT_HALF_WIDTH, HUT_DOOR_Z, HUT_BACK_Z, MERGE_Y, TIMBER);
    wall(-HUT_HALF_WIDTH, -DOOR_HALF_WIDTH, MERGE_Y, HUT_EAVE_Y, HUT_DOOR_Z, HUT_RED);
    wall(DOOR_HALF_WIDTH, HUT_HALF_WIDTH, MERGE_Y, HUT_EAVE_Y, HUT_DOOR_Z, HUT_RED);
    wall(-DOOR_HALF_WIDTH, DOOR_HALF_WIDTH, MERGE_Y + 2.2F, HUT_EAVE_Y, HUT_DOOR_Z, HUT_RED);
    wall(-HUT_HALF_WIDTH, HUT_HALF_WIDTH, MERGE_Y, HUT_EAVE_Y, HUT_BACK_Z, TIMBER);
    side({-HUT_HALF_WIDTH, MERGE_Y, HUT_DOOR_Z}, {-HUT_HALF_WIDTH, MERGE_Y, HUT_BACK_Z}, HUT_WALL_HEIGHT, TIMBER);
    side({HUT_HALF_WIDTH, MERGE_Y, HUT_BACK_Z}, {HUT_HALF_WIDTH, MERGE_Y, HUT_DOOR_Z}, HUT_WALL_HEIGHT, TIMBER);
    triangle({-HUT_HALF_WIDTH, HUT_EAVE_Y, HUT_DOOR_Z},
             {HUT_HALF_WIDTH, HUT_EAVE_Y, HUT_DOOR_Z},
             {0, HUT_RIDGE_Y, HUT_DOOR_Z},
             HUT_RED);
    quad({-HUT_HALF_WIDTH, HUT_EAVE_Y, HUT_DOOR_Z},
         {0, HUT_RIDGE_Y, HUT_DOOR_Z},
         {0, HUT_RIDGE_Y, HUT_BACK_Z},
         {-HUT_HALF_WIDTH, HUT_EAVE_Y, HUT_BACK_Z},
         SNOW);
    quad({0, HUT_RIDGE_Y, HUT_DOOR_Z},
         {HUT_HALF_WIDTH, HUT_EAVE_Y, HUT_DOOR_Z},
         {HUT_HALF_WIDTH, HUT_EAVE_Y, HUT_BACK_Z},
         {0, HUT_RIDGE_Y, HUT_BACK_Z},
         SNOW);
    quad({-0.24F, MERGE_Y + 0.012F, HUT_DOOR_Z},
         {0.24F, MERGE_Y + 0.012F, HUT_DOOR_Z},
         {0.24F, MERGE_Y + 0.012F, HUT_ARRIVAL_Z},
         {-0.24F, MERGE_Y + 0.012F, HUT_ARRIVAL_Z},
         SHORT_MARKER);

    constexpr math::Vector4 DISTANT_ROCK{0.37F, 0.54F, 0.64F, 1};
    constexpr math::Vector4 DISTANT_SNOW{0.60F, 0.73F, 0.80F, 1};
    triangle({-31, -6, -34}, {-2, -6, -34}, {-15, 12, -34}, DISTANT_ROCK);
    triangle({-20, 5, -33.95F}, {-9, 5, -33.95F}, {-15, 12, -33.95F}, DISTANT_SNOW);
    triangle({-10, -6, -36}, {15, -6, -36}, {4, 10, -36}, DISTANT_SNOW);
    triangle({2, -6, -31}, {33, -6, -31}, {17, 11, -31}, DISTANT_ROCK);
    triangle({12, 5, -30.95F}, {22, 5, -30.95F}, {17, 11, -30.95F}, DISTANT_SNOW);

    box({-0.23F, 0, -0.14F}, {0.23F, 0.67F, 0.14F}, DARK_STONE, SurfaceRole::Companion);
    box({-0.30F, 0.64F, -0.16F}, {0.30F, 1.40F, 0.16F}, COAT, SurfaceRole::Companion);
    box({-0.14F, 1.39F, -0.13F}, {0.14F, 1.71F, 0.13F}, SKIN, SurfaceRole::Companion);
    box({-0.15F, 1.64F, -0.15F}, {0.15F, 1.80F, 0.15F}, DARK_STONE, SurfaceRole::Companion);
    box({-0.13F, -0.19F, -0.10F}, {0.13F, 0.19F, 0.10F}, BAG, SurfaceRole::Bag);
}
} // namespace dolomites
