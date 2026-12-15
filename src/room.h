#pragma once

#include "terrain.h"

#include <ludus/graphics/renderer/atmosphere.hpp>
#include <ludus/graphics/renderer/light_selection.hpp>

#include <ludus/foundation/base/pointer.hpp>
#include <ludus/foundation/math/transform.hpp>
#include <ludus/gameplay/camera/control.hpp>
#include <ludus/physics/collision/triangle_mesh.h>

namespace ludus::resources
{
struct SceneMesh;
}

namespace dolomites
{
struct WorldLighting final
{
    ludus::graphics::renderer::AtmosphereDescription Atmosphere;
    ludus::graphics::renderer::DirectLight Lights[2]{};
    ludus::foundation::usize LightCount = 0;
};
namespace camera = ludus::gameplay::camera;
namespace collision = ludus::physics::collision;
namespace math = ludus::foundation::math;
using ludus::foundation::float32;
using ludus::foundation::float64;
using ludus::foundation::uint32;
using ludus::foundation::uint8;
using ludus::foundation::usize;

inline constexpr usize MAX_TERRAIN_TILES = 80;
struct TerrainTile final
{
    IndexedLandscape Geometry;
    collision::TriangleMesh Support;
};

inline constexpr float64 TICK_SECONDS = 1.0 / 120.0;
inline constexpr float32 EYE_HEIGHT_METRES = 1.62F;
inline constexpr math::Vector3d SPAWN_WORLD{0, 0, 3.5};
inline constexpr math::Vector4 SWITCH_OFF_COLOR{0.93F, 0.39F, 0.09F, 1};
inline constexpr math::Vector4 SWITCH_ON_COLOR{0.11F, 0.9F, 0.58F, 1};

enum class SurfaceRole : uint8
{
    Decoration,
    Support,
    Blocker,
    Switch,
    Companion,
    CompanionArm,
    Bag,
    Ledge,
    Shutter,
    RepairCord,
    Girl,
    GirlArm,
    Draft,
};

inline constexpr usize CORNERS_PER_QUAD = 4;

struct Surface final
{
    math::Vector3 CornersWorld[CORNERS_PER_QUAD]{};
    uint32 CornerCount = 0;
    math::Vector4 Color{};
    SurfaceRole Role = SurfaceRole::Decoration;
};

struct Controls final
{
    math::Vector2 LookDelta{};
    float32 Forward = 0;
    float32 Right = 0;
    bool shouldInteract = false;
    bool shouldReset = false;
    bool shouldToggleCrouch = false;
    bool shouldRestOvernight = false;
    bool shouldWarmRecover = false;
    bool shouldContinueLoad = false;
    bool shouldNextReportPage = false;
    bool shouldHoldGroup = false;
    bool shouldRegroup = false;
};

struct Player final
{
    math::Vector3d FeetWorld = SPAWN_WORLD;
    camera::CameraControlView Look{};
    float64 VerticalSpeed = 0;
    bool isLookingAtSwitch = false;
    bool isSwitchOn = false;
    bool isCrouched = false;
    bool wasStandBlocked = false;

    [[nodiscard]] math::Vector3 GetEyeWorld() const noexcept;
};

enum class Level : uint8
{
    TestRoom,
    Trail,
};

enum class PlayableProfile : uint8
{
    Widow,
    Technician,
};

struct PlayableProfileRules final
{
    math::Vector4 BagColor;
    bool canStepWithBag;
};

inline constexpr PlayableProfileRules WIDOW_PROFILE_DEFAULTS
{
    .BagColor = {0.68F, 0.39F, 0.09F, 1},
    .canStepWithBag = false,
};
inline constexpr PlayableProfileRules TECHNICIAN_PROFILE_DEFAULTS
{
    .BagColor = {0.19F, 0.38F, 0.25F, 1},
    .canStepWithBag = true,
};

enum class StepUpResult : uint8
{
    Accepted,
    ObstructedPath,
    ObstructedLanding,
    QueryFailed,
};

struct TrailLedge final
{
    math::Affine3 MeshToWorld;
    math::Affine3 WorldToMesh;
    math::Vector3 MinimumMesh;
    math::Vector3 MaximumMesh;

    [[nodiscard]] math::Vector3d GetFrontWorld() const noexcept;
    [[nodiscard]] math::Vector3d GetTopWorld(float32 depthFraction) const noexcept;
    [[nodiscard]] bool TryGetLanding(math::Vector3d feetWorld, math::Vector3d& outLandingWorld) const noexcept;
};

inline constexpr usize MAX_CHAPTER_WAYPOINTS = 8;
inline constexpr usize MAX_GIRL_TEXT_CHARACTERS = 64;
inline constexpr usize GIRL_TEXT_BYTES = MAX_GIRL_TEXT_CHARACTERS + 1;

/// Short authored Latin text, shaped once with the other HUD labels.
struct GirlDialogue final
{
    char LandmarkLine[GIRL_TEXT_BYTES] = "Guarda quel segno. Anche sulla mappa.";
    char LandmarkIntent[GIRL_TEXT_BYTES] = "She matches the blue diamond to the hut map.";
    char LandmarkAccepted[GIRL_TEXT_BYTES] = "Si, lo stesso sentiero.";
    char RestLine[GIRL_TEXT_BYTES] = "Sono stanca. Possiamo fermarci qui?";
    char RestIntent[GIRL_TEXT_BYTES] = "She asks for a sheltered rest here or at the lower shelter.";
    char RestHere[GIRL_TEXT_BYTES] = "Grazie. Ci riposiamo qui.";
    char RestLater[GIRL_TEXT_BYTES] = "Va bene. Ci riposiamo al riparo.";
};

/// Saved World anchors and routes for the continuation inside the playable patch.
struct ChapterLayout final
{
    math::Vector3d GirlStartWorld{};
    math::Vector3d DepartureWorld{};
    math::Vector3d MapWorld{};
    math::Vector3d LandmarkWorld{};
    math::Vector3d AlcoveWorld{};
    math::Vector3d ObstructionWorld{};
    math::Vector3d RegroupWorld{};
    math::Vector3d ArrivalWorld{};
    math::Vector3d MarkedWorld[MAX_CHAPTER_WAYPOINTS]{};
    math::Vector3d ServiceWorld[MAX_CHAPTER_WAYPOINTS]{};
    usize MarkedCount = 0;
    usize ServiceCount = 0;
    GirlDialogue Dialogue{};
    bool isEnabled = false;
};

class Room final
{
public:
    static constexpr usize MAX_SURFACES = 768;

    /// Returns accepted saved chapter bindings, disabled for a legacy single-leg World.
    [[nodiscard]] const ChapterLayout& GetChapter() const noexcept;

    [[nodiscard]] bool Initialize(Level level = Level::TestRoom, const char* assetRootOrNull = nullptr) noexcept;
    [[nodiscard]] const TrailLedge& GetLedge() const noexcept
    {
        return mLedge;
    }
    [[nodiscard]] math::Vector3d GetPlayerStartWorld() const noexcept
    {
        return mPlayerStartWorld;
    }
    [[nodiscard]] math::Vector3d GetCompanionStartWorld() const noexcept
    {
        return mCompanionStartWorld;
    }
    [[nodiscard]] math::Vector3 GetShutterHingeWorld() const noexcept
    {
        return mShutterHingeWorld;
    }
    [[nodiscard]] math::Vector3d GetShutterCenterWorld() const noexcept
    {
        return mShutterCenterWorld;
    }
    [[nodiscard]] math::Vector3d GetRepairCordWorld() const noexcept
    {
        return mRepairCordWorld;
    }
    [[nodiscard]] const PlayableProfileRules& GetProfile(PlayableProfile profile) const noexcept
    {
        return profile == PlayableProfile::Widow ? mWidowProfile : mTechnicianProfile;
    }
    [[nodiscard]] const ludus::foundation::Array<TerrainTile>& GetTerrainTiles() const noexcept
    {
        return mTerrainTiles;
    }
    [[nodiscard]] const IndexedLandscape& GetTerrain() const noexcept
    {
        return mTerrain;
    }
    [[nodiscard]] const IndexedLandscape& GetSurroundings() const noexcept
    {
        return mSurroundings;
    }
    [[nodiscard]] const IndexedLandscape& GetLandscapeDetails() const noexcept
    {
        return mLandscapeDetails;
    }
    [[nodiscard]] const LandscapeAlbedo& GetLandscapeAlbedo() const noexcept
    {
        return mLandscapeAlbedo;
    }
    [[nodiscard]] const LandscapeAlbedo& GetLandscapeDetailAlbedo() const noexcept
    {
        return mLandscapeDetailAlbedo;
    }
    [[nodiscard]] bool HasTerrainCollider() const noexcept
    {
        return mHasTerrainCollider;
    }
    [[nodiscard]] const WorldLighting& GetLighting() const noexcept
    {
        return mLighting;
    }
    [[nodiscard]] ludus::foundation::BorrowedView<const Surface> GetSurfaces() const noexcept;
    [[nodiscard]] bool Step(const Controls& controls, Player& inoutPlayer) const noexcept;
    [[nodiscard]] StepUpResult TryStepUp(math::Vector3d landingWorld, Player& inoutPlayer) const noexcept;
    [[nodiscard]] bool
    IsAimingAt(const Player& player, math::Vector3d targetWorld, float64 radius, float64 reach) const noexcept;

private:
    enum class GroundingResult : uint8
    {
        Supported,
        Missing,
        QueryFailed,
    };

    void buildTestRoom() noexcept;
    [[nodiscard]] bool loadTrail(const char* assetRoot) noexcept;
    [[nodiscard]] bool addTrailMesh(const ludus::resources::SceneMesh& mesh,
                                    const math::Affine3& meshToWorld,
                                    math::Vector4 color,
                                    SurfaceRole role) noexcept;
    void addShutterDraft() noexcept;
    void addSurface(const Surface& surface) noexcept;
    [[nodiscard]] bool cook(SurfaceRole role, collision::TriangleMesh& outMesh) const noexcept;
    [[nodiscard]] bool moveAlong(math::Vector3d displacementWorld, Player& inoutPlayer) const noexcept;
    [[nodiscard]] bool updateStance(bool shouldToggle, Player& inoutPlayer) const noexcept;
    [[nodiscard]] GroundingResult findFloor(Player& inoutPlayer) const noexcept;
    [[nodiscard]] collision::Status castGround(const collision::RaycastInput& query,
                                               collision::RaycastResult& outHit) const noexcept;
    [[nodiscard]] bool findSwitch(Player& inoutPlayer) const noexcept;

    Surface mSurfaces[MAX_SURFACES]{};
    usize mSurfaceCount = 0;
    bool mHasSurfaceOverflow = false;
    Level mLevel = Level::TestRoom;
    TrailLedge mLedge{};
    math::Vector3d mPlayerStartWorld{};
    math::Vector3d mCompanionStartWorld{};
    math::Vector3d mBagStartWorld{};
    math::Vector3 mShutterHingeWorld{};
    math::Vector3d mShutterCenterWorld{};
    math::Vector3d mRepairCordWorld{};
    PlayableProfileRules mWidowProfile = WIDOW_PROFILE_DEFAULTS;
    PlayableProfileRules mTechnicianProfile = TECHNICIAN_PROFILE_DEFAULTS;
    IndexedLandscape mTerrain;
    ludus::foundation::Array<TerrainTile> mTerrainTiles;
    WorldLighting mLighting;
    ChapterLayout mChapter;
    IndexedLandscape mSurroundings;
    IndexedLandscape mLandscapeDetails;
    LandscapeAlbedo mLandscapeAlbedo;
    LandscapeAlbedo mLandscapeDetailAlbedo;
    bool mHasTerrainCollider = false;
    collision::TriangleMesh mTerrainSupport;
    collision::TriangleMesh mSupport;
    collision::TriangleMesh mBlockers;
    collision::TriangleMesh mSwitch;
};
} // namespace dolomites
