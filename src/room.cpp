#include "room.h"

#include <ludus/foundation/math/quaternion.hpp>
#include <ludus/foundation/math/scalar.hpp>

namespace dolomites
{
namespace
{
constexpr float64 WALK_SPEED_METRES_PER_SECOND = 3.2;
constexpr float64 GRAVITY_METRES_PER_SECOND_SQUARED = 9.81;
constexpr float64 PLAYER_HALF_WIDTH_METRES = 0.26;
constexpr float64 PLAYER_HALF_HEIGHT_METRES = 0.86;
constexpr float64 CROUCHED_HALF_HEIGHT_METRES = 0.53;
constexpr float32 CROUCHED_EYE_HEIGHT_METRES = 0.98F;
constexpr float64 CROUCHED_SPEED_METRES_PER_SECOND = 1.7;
constexpr float64 STEP_CLEARANCE_METRES = 0.025;
constexpr float64 LANDING_HEIGHT_TOLERANCE_METRES = 0.01;
constexpr float64 FLOOR_CLEARANCE_METRES = 0.015;
constexpr float64 WALL_CLEARANCE_METRES = 0.002;
constexpr float64 SUPPORT_PROBE_ABOVE_FEET_METRES = 0.12;
constexpr float64 SUPPORT_PROBE_RANGE_METRES = 8.0;
constexpr float64 INTERACTION_RANGE_METRES = 2.0;
constexpr float32 POINTER_RADIANS_PER_UNIT = 0.0035F;

constexpr float32 ROOM_LEFT = -5.0F;
constexpr float32 ROOM_RIGHT = 5.0F;
constexpr float32 ROOM_NEAR = 5.0F;
constexpr float32 ROOM_FAR = -8.0F;
constexpr float32 ROOM_HEIGHT = 4.5F;
constexpr float32 RAMP_LEFT = -4.25F;
constexpr float32 RAMP_RIGHT = -1.75F;
constexpr float32 RAMP_BOTTOM = -0.7F;
constexpr float32 RAMP_TOP = -4.9F;
constexpr float32 RAMP_RISE = 1.3F;
constexpr float32 SWITCH_DEPTH = ROOM_FAR + 0.055F;
constexpr float32 SWITCH_CENTRE_Y = RAMP_RISE + EYE_HEIGHT_METRES;
constexpr float32 SWITCH_CENTRE_X = -3.0F;
constexpr float32 OBSTACLE_LEFT = -0.85F;
constexpr float32 OBSTACLE_RIGHT = 0.85F;
constexpr float32 OBSTACLE_NEAR = 0.2F;
constexpr float32 OBSTACLE_FAR = -0.55F;
constexpr float32 OBSTACLE_HEIGHT = 2.0F;

constexpr uint32 CORNERS_PER_TRIANGLE = 3;
constexpr uint32 INDICES_PER_QUAD = 6;
constexpr uint32 QUAD_INDICES[INDICES_PER_QUAD]{0, 1, 2, 0, 2, 3};
[[nodiscard]] collision::BoxCastInput
MakeBodyCast(math::Vector3d feetWorld, bool isCrouched, math::Vector3d displacementWorld = {}) noexcept
{
    const float64 halfHeight = isCrouched == true ? CROUCHED_HALF_HEIGHT_METRES : PLAYER_HALF_HEIGHT_METRES;
    return
    {
        .CenterMesh = feetWorld + math::Vector3d{0, halfHeight + FLOOR_CLEARANCE_METRES, 0},
        .HalfExtentsMesh = {PLAYER_HALF_WIDTH_METRES, halfHeight, PLAYER_HALF_WIDTH_METRES},
        .TranslationMesh = displacementWorld,
    };
}

[[nodiscard]] collision::RaycastInput MakeSupportRay(math::Vector3d feetWorld) noexcept
{
    return
    {
        .OriginMesh = feetWorld + math::Vector3d{0, SUPPORT_PROBE_ABOVE_FEET_METRES, 0},
        .DirectionMesh = {0, -1, 0},
        .MaxDistanceMeters = SUPPORT_PROBE_RANGE_METRES,
    };
}
} // namespace

math::Vector3 Player::GetEyeWorld() const noexcept
{
    return {static_cast<float32>(FeetWorld.X),
            static_cast<float32>(FeetWorld.Y) + (isCrouched == true ? CROUCHED_EYE_HEIGHT_METRES : EYE_HEIGHT_METRES),
            static_cast<float32>(FeetWorld.Z)};
}

bool Room::Initialize(Level level, const char* assetRootOrNull) noexcept
{
    mSurfaceCount = 0;
    mHasSurfaceOverflow = false;
    mLevel = level;
    mWidowProfile = WIDOW_PROFILE_DEFAULTS;
    mTechnicianProfile = TECHNICIAN_PROFILE_DEFAULTS;
    mTerrain = {};
    mTerrainTiles.Clear();
    mLighting = {};
    mChapter = {};
    mSurroundings = {};
    mLandscapeDetails = {};
    mLandscapeAlbedo = {};
    mLandscapeDetailAlbedo = {};
    mHasTerrainCollider = false;
    if (level == Level::Trail)
    {
        if (assetRootOrNull == nullptr || loadTrail(assetRootOrNull) == false)
        {
            return false;
        }
    }
    else
    {
        buildTestRoom();
    }
    if (mHasTerrainCollider == true)
    {
        const collision::TriangleMeshSource source{
            {mTerrain.PositionsWorld.GetData(), mTerrain.PositionsWorld.GetSize()},
            {mTerrain.Indices.GetData(), mTerrain.Indices.GetSize()},
        };
        if (collision::TriangleMesh::TryCook(source, {}, mTerrainSupport).Result != collision::Status::Success)
        {
            return false;
        }
    }
    return mHasSurfaceOverflow == false && cook(SurfaceRole::Support, mSupport) &&
           cook(SurfaceRole::Blocker, mBlockers) && (level == Level::Trail || cook(SurfaceRole::Switch, mSwitch));
}

const ChapterLayout& Room::GetChapter() const noexcept
{
    return mChapter;
}

void Room::addSurface(const Surface& surface) noexcept
{
    if (mSurfaceCount == MAX_SURFACES)
    {
        mHasSurfaceOverflow = true;
        return;
    }
    mSurfaces[mSurfaceCount++] = surface;
}

void Room::buildTestRoom() noexcept
{
    const auto addQuad = [this](math::Vector3 a,
                                math::Vector3 b,
                                math::Vector3 c,
                                math::Vector3 d,
                                math::Vector4 color,
                                SurfaceRole role = SurfaceRole::Decoration) noexcept {
        addSurface({{a, b, c, d}, CORNERS_PER_QUAD, color, role});
    };
    const auto addTriangle = [this](math::Vector3 a, math::Vector3 b, math::Vector3 c, math::Vector4 color) noexcept {
        addSurface({{a, b, c, {}}, CORNERS_PER_TRIANGLE, color, SurfaceRole::Blocker});
    };
    const auto addDeck = [&addQuad](float32 left,
                                    float32 right,
                                    float32 near,
                                    float32 far,
                                    float32 nearHeight,
                                    float32 farHeight,
                                    math::Vector4 color,
                                    SurfaceRole role) noexcept {
        addQuad({left, nearHeight, near},
                {right, nearHeight, near},
                {right, farHeight, far},
                {left, farHeight, far},
                color,
                role);
    };
    const auto addWall = [&addQuad](float32 left,
                                    float32 right,
                                    float32 bottom,
                                    float32 top,
                                    float32 depth,
                                    math::Vector4 color,
                                    SurfaceRole role) noexcept {
        addQuad({left, bottom, depth}, {right, bottom, depth}, {right, top, depth}, {left, top, depth}, color, role);
    };

    constexpr SurfaceRole SUPPORT = SurfaceRole::Support;
    constexpr SurfaceRole BLOCKER = SurfaceRole::Blocker;
    constexpr SurfaceRole DECORATION = SurfaceRole::Decoration;
    addDeck(ROOM_LEFT, ROOM_RIGHT, ROOM_NEAR, ROOM_FAR, 0, 0, {0.095F, 0.13F, 0.16F, 1}, SUPPORT);
    addQuad({ROOM_LEFT, ROOM_HEIGHT, ROOM_FAR},
            {ROOM_RIGHT, ROOM_HEIGHT, ROOM_FAR},
            {ROOM_RIGHT, ROOM_HEIGHT, ROOM_NEAR},
            {ROOM_LEFT, ROOM_HEIGHT, ROOM_NEAR},
            {0.09F, 0.12F, 0.15F, 1});
    addWall(ROOM_LEFT, ROOM_RIGHT, 0, ROOM_HEIGHT, ROOM_FAR, {0.22F, 0.27F, 0.32F, 1}, BLOCKER);
    addWall(ROOM_RIGHT, ROOM_LEFT, 0, ROOM_HEIGHT, ROOM_NEAR, {0.17F, 0.21F, 0.25F, 1}, BLOCKER);
    addQuad({ROOM_LEFT, 0, ROOM_NEAR},
            {ROOM_LEFT, 0, ROOM_FAR},
            {ROOM_LEFT, ROOM_HEIGHT, ROOM_FAR},
            {ROOM_LEFT, ROOM_HEIGHT, ROOM_NEAR},
            {0.14F, 0.19F, 0.24F, 1},
            BLOCKER);
    addQuad({ROOM_RIGHT, 0, ROOM_FAR},
            {ROOM_RIGHT, 0, ROOM_NEAR},
            {ROOM_RIGHT, ROOM_HEIGHT, ROOM_NEAR},
            {ROOM_RIGHT, ROOM_HEIGHT, ROOM_FAR},
            {0.17F, 0.22F, 0.26F, 1},
            BLOCKER);

    addDeck(RAMP_LEFT, RAMP_RIGHT, RAMP_BOTTOM, RAMP_TOP, 0, RAMP_RISE, {0.39F, 0.29F, 0.16F, 1}, SUPPORT);
    addDeck(RAMP_LEFT, RAMP_RIGHT, RAMP_TOP, ROOM_FAR, RAMP_RISE, RAMP_RISE, {0.32F, 0.24F, 0.14F, 1}, SUPPORT);
    constexpr math::Vector4 RAMP_EDGE_COLOR{0.21F, 0.15F, 0.10F, 1};
    addTriangle({RAMP_LEFT, 0, RAMP_BOTTOM},
                {RAMP_LEFT, RAMP_RISE, RAMP_TOP},
                {RAMP_LEFT, 0, RAMP_TOP},
                RAMP_EDGE_COLOR);
    addTriangle({RAMP_RIGHT, 0, RAMP_BOTTOM},
                {RAMP_RIGHT, 0, RAMP_TOP},
                {RAMP_RIGHT, RAMP_RISE, RAMP_TOP},
                RAMP_EDGE_COLOR);
    addQuad({RAMP_LEFT, 0, RAMP_TOP},
            {RAMP_LEFT, RAMP_RISE, RAMP_TOP},
            {RAMP_LEFT, RAMP_RISE, ROOM_FAR},
            {RAMP_LEFT, 0, ROOM_FAR},
            RAMP_EDGE_COLOR,
            BLOCKER);
    addQuad({RAMP_RIGHT, 0, ROOM_FAR},
            {RAMP_RIGHT, RAMP_RISE, ROOM_FAR},
            {RAMP_RIGHT, RAMP_RISE, RAMP_TOP},
            {RAMP_RIGHT, 0, RAMP_TOP},
            RAMP_EDGE_COLOR,
            BLOCKER);

    addWall(OBSTACLE_LEFT, OBSTACLE_RIGHT, 0, OBSTACLE_HEIGHT, OBSTACLE_NEAR, {0.41F, 0.17F, 0.11F, 1}, BLOCKER);
    addWall(OBSTACLE_RIGHT, OBSTACLE_LEFT, 0, OBSTACLE_HEIGHT, OBSTACLE_FAR, {0.30F, 0.12F, 0.08F, 1}, BLOCKER);
    addQuad({OBSTACLE_LEFT, 0, OBSTACLE_FAR},
            {OBSTACLE_LEFT, 0, OBSTACLE_NEAR},
            {OBSTACLE_LEFT, OBSTACLE_HEIGHT, OBSTACLE_NEAR},
            {OBSTACLE_LEFT, OBSTACLE_HEIGHT, OBSTACLE_FAR},
            {0.34F, 0.135F, 0.09F, 1},
            BLOCKER);
    addQuad({OBSTACLE_RIGHT, 0, OBSTACLE_NEAR},
            {OBSTACLE_RIGHT, 0, OBSTACLE_FAR},
            {OBSTACLE_RIGHT, OBSTACLE_HEIGHT, OBSTACLE_FAR},
            {OBSTACLE_RIGHT, OBSTACLE_HEIGHT, OBSTACLE_NEAR},
            {0.29F, 0.115F, 0.075F, 1},
            BLOCKER);
    addDeck(OBSTACLE_LEFT,
            OBSTACLE_RIGHT,
            OBSTACLE_NEAR,
            OBSTACLE_FAR,
            OBSTACLE_HEIGHT,
            OBSTACLE_HEIGHT,
            {0.49F, 0.24F, 0.16F, 1},
            DECORATION);

    constexpr math::Vector4 GUIDE_COLOR{0.67F, 0.49F, 0.20F, 1};
    for (float32 edge : {-4.15F, -1.95F})
    {
        const float32 stripeWidth = 0.18F;
        const float32 paintHeight = 0.008F;
        addDeck(edge, edge + stripeWidth, ROOM_NEAR, RAMP_BOTTOM, paintHeight, paintHeight, GUIDE_COLOR, DECORATION);
        addDeck(edge,
                edge + stripeWidth,
                RAMP_BOTTOM,
                RAMP_TOP,
                paintHeight,
                RAMP_RISE + paintHeight,
                GUIDE_COLOR,
                DECORATION);
        addDeck(edge,
                edge + stripeWidth,
                RAMP_TOP,
                ROOM_FAR,
                RAMP_RISE + paintHeight,
                RAMP_RISE + paintHeight,
                GUIDE_COLOR,
                DECORATION);
    }
    for (float32 x = -4.0F; x <= 4.0F; x += 2.0F)
    {
        const float32 seamWidth = 0.025F;
        addWall(x, x + seamWidth, 0, ROOM_HEIGHT, ROOM_FAR + 0.009F, {0.12F, 0.16F, 0.20F, 1}, DECORATION);
    }
    addWall(OBSTACLE_LEFT, OBSTACLE_RIGHT, 1.43F, 1.58F, OBSTACLE_NEAR + 0.01F, {0.92F, 0.54F, 0.16F, 1}, DECORATION);
    addWall(SWITCH_CENTRE_X - 0.56F,
            SWITCH_CENTRE_X + 0.56F,
            SWITCH_CENTRE_Y - 0.45F,
            SWITCH_CENTRE_Y + 0.45F,
            SWITCH_DEPTH - 0.02F,
            {0.045F, 0.062F, 0.073F, 1},
            DECORATION);
    addWall(SWITCH_CENTRE_X - 0.31F,
            SWITCH_CENTRE_X + 0.31F,
            SWITCH_CENTRE_Y - 0.23F,
            SWITCH_CENTRE_Y + 0.23F,
            SWITCH_DEPTH,
            SWITCH_OFF_COLOR,
            SurfaceRole::Switch);
}

ludus::foundation::BorrowedView<const Surface> Room::GetSurfaces() const noexcept
{
    return {mSurfaces, mSurfaceCount};
}

bool Room::cook(SurfaceRole role, collision::TriangleMesh& outMesh) const noexcept
{
    constexpr usize MAX_POSITIONS = MAX_SURFACES * CORNERS_PER_QUAD;
    constexpr usize MAX_INDICES = MAX_SURFACES * INDICES_PER_QUAD;
    math::Vector3 positionsWorld[MAX_POSITIONS]{};
    uint32 indices[MAX_INDICES]{};
    uint32 positionCount = 0;
    uint32 indexCount = 0;
    for (usize index = 0; index < mSurfaceCount; ++index)
    {
        const Surface& surface = mSurfaces[index];
        if (surface.Role != role)
        {
            continue;
        }
        const uint32 surfaceIndexCount =
            surface.CornerCount == CORNERS_PER_QUAD ? INDICES_PER_QUAD : CORNERS_PER_TRIANGLE;
        for (uint32 corner = 0; corner < surfaceIndexCount; ++corner)
        {
            indices[indexCount++] = positionCount + QUAD_INDICES[corner];
        }
        for (uint32 corner = 0; corner < surface.CornerCount; ++corner)
        {
            positionsWorld[positionCount++] = surface.CornersWorld[corner];
        }
    }
    const collision::TriangleMeshSource source{{positionsWorld, positionCount}, {indices, indexCount}};
    return collision::TriangleMesh::TryCook(source, {}, outMesh).Result == collision::Status::Success;
}

bool Room::moveAlong(math::Vector3d displacementWorld, Player& inoutPlayer) const noexcept
{
    const float64 distance = math::Max(math::Abs(displacementWorld.X), math::Abs(displacementWorld.Z));
    if (distance == 0)
    {
        return true;
    }
    collision::BoxCastResult hit;
    const collision::BoxCastInput query =
        MakeBodyCast(inoutPlayer.FeetWorld, inoutPlayer.isCrouched, displacementWorld);
    if (mBlockers.CastBoxClosest(query, hit) != collision::Status::Success)
    {
        return false;
    }
    const float64 fraction = hit.HasHit == true ? math::Max(0.0, hit.Fraction - WALL_CLEARANCE_METRES / distance) : 1.0;
    inoutPlayer.FeetWorld = inoutPlayer.FeetWorld + displacementWorld * fraction;
    return true;
}

collision::Status Room::castGround(const collision::RaycastInput& query,
                                   collision::RaycastResult& outHit) const noexcept
{
    const collision::Status support = mSupport.RaycastClosest(query, outHit);
    if (support != collision::Status::Success || mHasTerrainCollider == false)
    {
        return support;
    }
    collision::RaycastResult terrainHit;
    const collision::Status terrain = mTerrainSupport.RaycastClosest(query, terrainHit);
    if (terrain == collision::Status::Success && terrainHit.HasHit == true &&
        (outHit.HasHit == false || terrainHit.DistanceMeters < outHit.DistanceMeters))
    {
        outHit = terrainHit;
    }
    if (terrain != collision::Status::Success)
    {
        return terrain;
    }
    for (const TerrainTile& tile : mTerrainTiles)
    {
        const collision::Status result = tile.Support.RaycastClosest(query, terrainHit);
        if (result != collision::Status::Success)
        {
            return result;
        }
        if (terrainHit.HasHit == true && (outHit.HasHit == false || terrainHit.DistanceMeters < outHit.DistanceMeters))
        {
            outHit = terrainHit;
        }
    }
    return collision::Status::Success;
}

Room::GroundingResult Room::findFloor(Player& inoutPlayer) const noexcept
{
    collision::RaycastResult hit;
    if (castGround(MakeSupportRay(inoutPlayer.FeetWorld), hit) != collision::Status::Success)
    {
        return GroundingResult::QueryFailed;
    }
    if (mLevel == Level::Trail &&
        (hit.HasHit == false || inoutPlayer.FeetWorld.Y - hit.PositionMesh.Y > SUPPORT_PROBE_ABOVE_FEET_METRES))
    {
        // Keep the feet above a platform while a corner of the body still overlaps its top.
        // Otherwise the body drops into the side wall before it can clear the edge.
        for (const float64 x : {-PLAYER_HALF_WIDTH_METRES, PLAYER_HALF_WIDTH_METRES})
        {
            for (const float64 z : {-PLAYER_HALF_WIDTH_METRES, PLAYER_HALF_WIDTH_METRES})
            {
                collision::RaycastResult corner;
                const math::Vector3d cornerWorld = inoutPlayer.FeetWorld + math::Vector3d{x, 0, z};
                // Only a deck can hold the player up at a corner. On a slope,
                // the uphill corner would suspend the feet above the centre sample.
                if (mSupport.RaycastClosest(MakeSupportRay(cornerWorld), corner) != collision::Status::Success)
                {
                    return GroundingResult::QueryFailed;
                }
                if (corner.HasHit == true &&
                    math::Abs(corner.PositionMesh.Y - inoutPlayer.FeetWorld.Y) < SUPPORT_PROBE_ABOVE_FEET_METRES &&
                    (hit.HasHit == false || corner.PositionMesh.Y > hit.PositionMesh.Y))
                {
                    hit = corner;
                }
            }
        }
    }
    if (hit.HasHit == false)
    {
        return GroundingResult::Missing;
    }
    inoutPlayer.VerticalSpeed -= GRAVITY_METRES_PER_SECOND_SQUARED * TICK_SECONDS;
    inoutPlayer.FeetWorld.Y += inoutPlayer.VerticalSpeed * TICK_SECONDS;
    if (inoutPlayer.FeetWorld.Y <= hit.PositionMesh.Y)
    {
        inoutPlayer.FeetWorld.Y = hit.PositionMesh.Y;
        inoutPlayer.VerticalSpeed = 0;
    }
    return GroundingResult::Supported;
}

bool Room::updateStance(bool shouldToggle, Player& inoutPlayer) const noexcept
{
    if (shouldToggle == true && inoutPlayer.isCrouched == false)
    {
        inoutPlayer.isCrouched = true;
        return true;
    }
    if (inoutPlayer.isCrouched == false || (shouldToggle == false && inoutPlayer.wasStandBlocked == false))
    {
        return true;
    }
    collision::BoxCastResult hit;
    if (mBlockers.CastBoxClosest(MakeBodyCast(inoutPlayer.FeetWorld, false), hit) != collision::Status::Success)
    {
        return false;
    }
    if (shouldToggle == true && hit.HasHit == false)
    {
        inoutPlayer.isCrouched = false;
    }
    inoutPlayer.wasStandBlocked = hit.HasHit;
    return true;
}

StepUpResult Room::TryStepUp(math::Vector3d landingWorld, Player& inoutPlayer) const noexcept
{
    // Check the whole raised body path and the final support, including overhead geometry.
    const math::Vector3d start = inoutPlayer.FeetWorld;
    const float64 rise = landingWorld.Y - start.Y + STEP_CLEARANCE_METRES;
    const math::Vector3d raiseWorld{0, rise, 0};
    const math::Vector3d acrossWorld{landingWorld.X - start.X, 0, landingWorld.Z - start.Z};
    const bool isCrouched = inoutPlayer.isCrouched;
    collision::BoxCastResult hit;
    if (mBlockers.CastBoxClosest(MakeBodyCast(start, isCrouched, raiseWorld), hit) != collision::Status::Success)
    {
        return StepUpResult::QueryFailed;
    }
    if (hit.HasHit == true)
    {
        return StepUpResult::ObstructedPath;
    }
    if (mBlockers.CastBoxClosest(MakeBodyCast(start + raiseWorld, isCrouched, acrossWorld), hit) !=
        collision::Status::Success)
    {
        return StepUpResult::QueryFailed;
    }
    if (hit.HasHit == true)
    {
        return StepUpResult::ObstructedPath;
    }

    collision::RaycastResult floor;
    if (mBlockers.CastBoxClosest(MakeBodyCast(landingWorld, isCrouched), hit) != collision::Status::Success ||
        castGround(MakeSupportRay(landingWorld), floor) != collision::Status::Success)
    {
        return StepUpResult::QueryFailed;
    }
    if (hit.HasHit == true || floor.HasHit == false ||
        math::Abs(floor.PositionMesh.Y - landingWorld.Y) > LANDING_HEIGHT_TOLERANCE_METRES)
    {
        return StepUpResult::ObstructedLanding;
    }
    inoutPlayer.FeetWorld = floor.PositionMesh;
    inoutPlayer.VerticalSpeed = 0;
    return StepUpResult::Accepted;
}

bool Room::IsAimingAt(const Player& player, math::Vector3d targetWorld, float64 radius, float64 reach) const noexcept
{
    math::Quaternion look;
    if (camera::TryComputeControlOrientation(player.Look, look) != camera::CameraStatus::Success)
    {
        return false;
    }
    const math::Vector3 eyeWorld = player.GetEyeWorld();
    const math::Vector3 forwardWorld = math::Rotate(look, {0, 0, -1});
    const math::Vector3d eye{eyeWorld.X, eyeWorld.Y, eyeWorld.Z};
    const math::Vector3d direction{forwardWorld.X, forwardWorld.Y, forwardWorld.Z};
    const math::Vector3d offset = targetWorld - eye;
    const float64 distance = math::Dot(offset, direction);
    const math::Vector3d perpendicular = offset - direction * distance;
    if (distance <= 0 || distance > reach || math::Dot(perpendicular, perpendicular) > radius * radius)
    {
        return false;
    }
    collision::RaycastResult hit;
    return mBlockers.RaycastClosest({ .OriginMesh = eye, .DirectionMesh = direction, .MaxDistanceMeters = distance },
                                    hit) == collision::Status::Success &&
           hit.HasHit == false;
}

bool Room::findSwitch(Player& inoutPlayer) const noexcept
{
    math::Quaternion orientation;
    if (camera::TryComputeControlOrientation(inoutPlayer.Look, orientation) != camera::CameraStatus::Success)
    {
        return false;
    }
    const math::Vector3 eyeWorld = inoutPlayer.GetEyeWorld();
    const math::Vector3 forwardWorld = math::Rotate(orientation, {0, 0, -1});
    const collision::RaycastInput query
    {
        .OriginMesh = {eyeWorld.X, eyeWorld.Y, eyeWorld.Z},
        .DirectionMesh = {forwardWorld.X, forwardWorld.Y, forwardWorld.Z},
        .MaxDistanceMeters = INTERACTION_RANGE_METRES,
    };
    collision::RaycastResult candidate;
    collision::RaycastResult blocker;
    if (mSwitch.RaycastClosest(query, candidate) != collision::Status::Success ||
        mBlockers.RaycastClosest(query, blocker) != collision::Status::Success)
    {
        return false;
    }
    inoutPlayer.isLookingAtSwitch =
        candidate.HasHit == true && (blocker.HasHit == false || candidate.DistanceMeters < blocker.DistanceMeters);
    return true;
}

bool Room::Step(const Controls& controls, Player& inoutPlayer) const noexcept
{
    Player next = controls.shouldReset == true ? Player{} : inoutPlayer;
    if (controls.shouldReset == true)
    {
        inoutPlayer = next;
        return true;
    }
    const camera::CameraLookSettings lookSettings{ .PointerRadiansPerUnit = POINTER_RADIANS_PER_UNIT };
    math::Vector3 forwardWorld;
    if (camera::TryAdvanceControlView(next.Look,
                                      { .PointerDelta = controls.LookDelta },
                                      lookSettings,
                                      TICK_SECONDS,
                                      next.Look) != camera::CameraStatus::Success ||
        camera::TryComputeMovementForward(next.Look, forwardWorld) != camera::CameraStatus::Success)
    {
        return false;
    }

    const math::Vector3 rightWorld{-forwardWorld.Z, 0, forwardWorld.X};
    const math::Vector3 directionWorld = forwardWorld * controls.Forward + rightWorld * controls.Right;
    const float64 length = math::Sqrt(math::Dot(directionWorld, directionWorld));
    if (updateStance(controls.shouldToggleCrouch, next) == false)
    {
        return false;
    }
    const float64 speed = next.isCrouched == true ? CROUCHED_SPEED_METRES_PER_SECOND : WALK_SPEED_METRES_PER_SECOND;
    const float64 distance = TICK_SECONDS * speed / math::Max(1.0, length);
    if (moveAlong({directionWorld.X * distance, 0, 0}, next) == false ||
        moveAlong({0, 0, directionWorld.Z * distance}, next) == false)
    {
        return false;
    }
    GroundingResult ground = findFloor(next);
    if (ground == GroundingResult::Missing && mHasTerrainCollider == true && next.FeetWorld != inoutPlayer.FeetWorld)
    {
        // Stop at the playable edge when a move has no ground beyond it.
        next.FeetWorld = inoutPlayer.FeetWorld;
        ground = findFloor(next);
    }
    if (ground != GroundingResult::Supported || (mLevel == Level::TestRoom && findSwitch(next) == false))
    {
        return false;
    }
    if (controls.shouldInteract == true && next.isLookingAtSwitch == true)
    {
        next.isSwitchOn = next.isSwitchOn == false;
    }
    inoutPlayer = next;
    return true;
}
} // namespace dolomites
