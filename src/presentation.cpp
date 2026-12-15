#include "presentation.h"

#include "renderer_composite.h"
#include "renderer_flat.h"
#include "renderer_overlay.h"

#include <ludus/foundation/math/projection.hpp>
#include <ludus/foundation/math/quaternion.hpp>
#include <ludus/foundation/math/scalar.hpp>
#include <ludus/foundation/time/time.hpp>
#include <ludus/graphics/renderer/views.hpp>
#include <ludus/graphics/rhi/lifetime.h>
#include <ludus/graphics/text/text_adapter.hpp>

#include <chrono>
#include <cstdio>
#include <string_view>
#include <thread>

namespace dolomites
{
namespace
{
namespace time = ludus::foundation::time;
namespace text = ludus::text;
namespace shaders = ludus::shaders;
using ludus::foundation::uint64;

constexpr uint64 READY_TIMEOUT = 5 * time::NANOSECONDS_PER_SECOND;
constexpr std::chrono::milliseconds RETRY_INTERVAL{1};
constexpr float32 FIELD_OF_VIEW = 1.13F;
constexpr float32 NEAR_METRES = 0.06F;
constexpr float32 FAR_METRES = 40.0F;
constexpr float32 TERRAIN_FAR_METRES = 900.0F;
constexpr float32 LANDSCAPE_FAR_METRES = 14000.0F;
constexpr uint32 FONT_PIXEL_HEIGHT = 26;
constexpr uint64 FONT_VERSION = 1;
constexpr uint32 TRIANGLE_INDEX_COUNT = 3;
constexpr uint32 QUAD_INDEX_COUNT = 6;
constexpr uint32 FACE_INDICES[QUAD_INDEX_COUNT]{0, 1, 2, 0, 2, 3};

[[nodiscard]] math::Affine3 GetShutterTransform(ShutterPhase phase, math::Vector3 hingeWorld) noexcept
{
    constexpr float32 IDLE_RADIANS = 0.11F;
    constexpr float32 GUST_RADIANS = 0.97F;
    constexpr float32 BRACED_RADIANS = 0.21F;
    constexpr float32 MISSED_RADIANS = 1.32F;
    float32 angle = 0;
    switch (phase)
    {
        case ShutterPhase::Idle:
            angle = IDLE_RADIANS;
            break;
        case ShutterPhase::Gust:
            angle = GUST_RADIANS;
            break;
        case ShutterPhase::PlayerBracing:
        case ShutterPhase::CompanionApproaching:
        case ShutterPhase::CompanionBracing:
            angle = BRACED_RADIANS;
            break;
        case ShutterPhase::FuelSpent:
            angle = MISSED_RADIANS;
            break;
        case ShutterPhase::Repaired:
            break;
    }
    const float32 cosine = math::Cos(angle);
    const float32 sine = math::Sin(angle);
    return { .Columns = {{cosine, 0, sine}, {0, 1, 0}, {-sine, 0, cosine}}, .Translation = hingeWorld };
}

[[nodiscard]] math::Affine3 GetCompanionArmTransform(const TrailState& trail) noexcept
{
    constexpr math::Vector3 SHOULDER_COMPANION{0.32F, 1.22F, 0.08F};
    constexpr float32 RAISED_PALM_RADIANS = -2.32F;
    constexpr float32 POINT_FORWARD_RADIANS = -1.48F;
    const math::Vector3d feetWorld = trail.CompanionFeetWorld;
    const math::Vector3 translationWorld{static_cast<float32>(feetWorld.X),
                                         static_cast<float32>(feetWorld.Y),
                                         static_cast<float32>(feetWorld.Z)};
    const CompanionReply reply = trail.Exchange.Reply;
    float32 poseAngle = 0;
    if (reply == CompanionReply::Demonstrate)
    {
        poseAngle = POINT_FORWARD_RADIANS;
    }
    else if (reply != CompanionReply::None && reply != CompanionReply::Declined)
    {
        poseAngle = RAISED_PALM_RADIANS;
    }
    const float32 progress =
        static_cast<float32>(trail.Exchange.GestureAge) / static_cast<float32>(COMPANION_GESTURE_RAISE_TICKS);
    const float32 cosine = math::Cos(poseAngle * progress);
    const float32 sine = math::Sin(poseAngle * progress);
    math::Affine3 armToWorld{ .Columns = {{1, 0, 0}, {0, cosine, sine}, {0, -sine, cosine}} };
    armToWorld.Translation =
        translationWorld + SHOULDER_COMPANION - math::TransformVector(armToWorld, SHOULDER_COMPANION);
    return armToWorld;
}

[[nodiscard]] math::Affine3 GetGirlArmTransform(const TrailState& trail, const ChapterLayout& chapter) noexcept
{
    constexpr math::Vector3 SHOULDER_GIRL{0.25F, 1.02F, 0};
    constexpr float32 GESTURE_RAISE_TICKS = 24;
    const GirlExchange& exchange = trail.GirlExchangeState;
    math::Affine3 armToWorld;
    const math::Vector3 feetWorld{static_cast<float32>(trail.GirlFeetWorld.X),
                                  static_cast<float32>(trail.GirlFeetWorld.Y),
                                  static_cast<float32>(trail.GirlFeetWorld.Z)};
    if (exchange.Cue != GirlCue::None && exchange.Reply != GirlReply::Dismissed)
    {
        const math::Vector3d targetWorld = exchange.Cue == GirlCue::Rest                     ? chapter.AlcoveWorld
                                           : exchange.GestureAge < GIRL_GESTURE_TARGET_TICKS ? chapter.LandmarkWorld
                                                                                             : chapter.MapWorld;
        const math::Vector3d offsetWorld = targetWorld - trail.GirlFeetWorld;
        math::Vector3 directionWorld{static_cast<float32>(offsetWorld.X) - SHOULDER_GIRL.X,
                                     static_cast<float32>(offsetWorld.Y) - SHOULDER_GIRL.Y,
                                     static_cast<float32>(offsetWorld.Z) - SHOULDER_GIRL.Z};
        const float32 length = math::Sqrt(math::Dot(directionWorld, directionWorld));
        if (length > 0)
        {
            directionWorld = directionWorld / length;
            const float32 progress = math::Min(static_cast<float32>(exchange.GestureAge) / GESTURE_RAISE_TICKS, 1.0F);
            directionWorld = math::Vector3{0, -1, 0} * (1 - progress) + directionWorld * progress;
            const float32 blendedLength = math::Sqrt(math::Dot(directionWorld, directionWorld));
            if (blendedLength > 0)
            {
                armToWorld.Columns[1] = -directionWorld / blendedLength;
            }
            math::Vector3 rightWorld{armToWorld.Columns[1].Z, 0, -armToWorld.Columns[1].X};
            const float32 rightLength = math::Sqrt(math::Dot(rightWorld, rightWorld));
            if (rightLength > 0)
            {
                armToWorld.Columns[0] = rightWorld / rightLength;
                armToWorld.Columns[2] = math::Cross(armToWorld.Columns[0], armToWorld.Columns[1]);
            }
        }
    }
    armToWorld.Translation = feetWorld + SHOULDER_GIRL - math::TransformVector(armToWorld, SHOULDER_GIRL);
    return armToWorld;
}

[[nodiscard]] bool IsAccepted(rhi::RasterStatus status) noexcept
{
    return status == rhi::RasterStatus::Ready || status == rhi::RasterStatus::Pending;
}

[[nodiscard]] bool WaitForRaster(const char* operation, const auto& poll) noexcept
{
    const uint64 start = time::NowTicks();
    do
    {
        const rhi::RasterStatus status = poll();
        if (status == rhi::RasterStatus::Ready)
        {
            return true;
        }
        if (status != rhi::RasterStatus::Pending && status != rhi::RasterStatus::NotReady)
        {
            std::fprintf(stderr, "%s failed (raster status %u).\n", operation, static_cast<unsigned>(status));
            return false;
        }
        std::this_thread::sleep_for(RETRY_INTERVAL);
    } while (time::NowTicks() - start < READY_TIMEOUT);
    std::fprintf(stderr, "%s timed out.\n", operation);
    return false;
}

[[nodiscard]] bool ComputeView(const Player& player,
                               uint32 width,
                               uint32 height,
                               float32 farMetres,
                               renderer::ViewDescription& outView) noexcept
{
    math::Quaternion orientation;
    if (camera::TryComputeControlOrientation(player.Look, orientation) != camera::CameraStatus::Success)
    {
        return false;
    }
    const math::Vector3 eyeWorld = player.GetEyeWorld();
    const math::Vector3 forwardWorld = math::Rotate(orientation, {0, 0, -1});
    math::Matrix4 worldToView;
    math::Matrix4 viewToClip;
    const float32 aspect = static_cast<float32>(width) / static_cast<float32>(height);
    if (math::TryLookAt(eyeWorld, eyeWorld + forwardWorld, {0, 1, 0}, worldToView) != math::MathStatus::Success ||
        math::TryPerspectiveReverseZ(FIELD_OF_VIEW, aspect, NEAR_METRES, farMetres, viewToClip) !=
            math::MathStatus::Success)
    {
        return false;
    }
    outView.WorldToClip = viewToClip * worldToView;
    outView.CameraPosition = eyeWorld;
    outView.Depth = renderer::DepthConvention::ReverseZ;
    return true;
}

[[nodiscard]] std::optional<math::Vector2> ProjectLedgeMarker(const math::Matrix4& worldToClip,
                                                             math::Vector3d landingWorld,
                                                             uint32 width,
                                                             uint32 height) noexcept
{
    constexpr float32 SURFACE_OFFSET_METRES = 0.04F;
    const math::Vector4 landingClip = worldToClip * math::Vector4{static_cast<float32>(landingWorld.X),
                                                                static_cast<float32>(landingWorld.Y) +
                                                                    SURFACE_OFFSET_METRES,
                                                                static_cast<float32>(landingWorld.Z),
                                                                1};
    if (landingClip.W <= 0 || math::Abs(landingClip.X) > landingClip.W ||
        math::Abs(landingClip.Y) > landingClip.W || landingClip.Z < 0 || landingClip.Z > landingClip.W)
    {
        return std::nullopt;
    }
    return math::Vector2{(1 + landingClip.X / landingClip.W) * 0.5F * static_cast<float32>(width),
                         (1 - landingClip.Y / landingClip.W) * 0.5F * static_cast<float32>(height)};
}
} // namespace

Presentation::~Presentation()
{
    if (mFontSystemOrNull != nullptr)
    {
        (void)text::DestroyFontSystem(mFontSystemOrNull);
    }
    mOverlayRenderer.Reset();
    if (mHasTrailComposite == true)
    {
        (void)mRenderer.Release(mTrailComposite);
    }
    mTrailGraph.Reset();
    mRenderer.Reset();
    if (mHasDevice == true)
    {
        (void)rhi::Destroy(mDevice, mAtlas);
        (void)rhi::DestroyDevice(mDevice);
    }
}

bool Presentation::Initialize(const rhi::WindowInfo& window,
                              const Room& room,
                              std::span<const uint8> fontBytes,
                              std::span<const uint8> trailGraphBytes) noexcept
{
    rhi::DeviceDescription description;
    description.Required.PortableRaster = true;
    if (trailGraphBytes.empty() == false)
    {
        // Budget the tile buffers for both the displayed and replacement scenes.
        constexpr uint32 TRAIL_RESOURCES_PER_KIND = 4096;
        description.Storage.ResourcesPerKind = TRAIL_RESOURCES_PER_KIND;
        description.Storage.ResourceBytes = renderer::RASTER_WORLD_RESOURCE_BYTES;
        description.Storage.HostBytes = renderer::RASTER_WORLD_HOST_BYTES;
        description.Storage.ResourcesPerGraph = renderer::VISIBILITY_GRAPH_RESOURCE_CAPACITY;
    }
    const rhi::DeviceStatus started =
        rhi::CreateDevice({ .Name = "Dolomites Survival", .Version = 1 }, window, description, mDevice, mSurface);
    mHasDevice = started == rhi::DeviceStatus::Ready || started == rhi::DeviceStatus::Pending;
    if (started != rhi::DeviceStatus::Ready)
    {
        std::fprintf(stderr, "The Metal window device could not start (status %u).\n", static_cast<unsigned>(started));
        return false;
    }
    rhi::DeviceInfo info;
    if (rhi::GetDeviceInfo(mDevice, info) != rhi::DeviceStatus::Ready ||
        info.Startup.SelectedBackend != rhi::Backend::Metal)
    {
        std::fprintf(stderr, "The room requires a native Metal device.\n");
        return false;
    }
    const bool hasTerrain = room.GetTerrain().Indices.IsEmpty() == false;
    const bool hasSurroundings = room.GetSurroundings().Indices.IsEmpty() == false ||
                                 room.GetTerrain().NormalsWorld.IsEmpty() == false;
    mFarMetres =
        hasSurroundings == true ? LANDSCAPE_FAR_METRES : (hasTerrain == true ? TERRAIN_FAR_METRES : FAR_METRES);
    if (IsAccepted(mOverlayRenderer.Initialize(mDevice,
                                               shaders::renderer_overlay::Vertex(),
                                               shaders::renderer_overlay::Fragment())) == false ||
        WaitForRaster("HUD pipeline", [this] { return mOverlayRenderer.Poll(); }) == false ||
        mOverlayList.Initialize() != rhi::RasterStatus::Ready)
    {
        std::fprintf(stderr, "Could not initialize the game HUD. Verify the selected SDK and rebuild.\n");
        return false;
    }
    const uint32 drawCapacity = trailGraphBytes.empty() == true ? static_cast<uint32>(room.GetSurfaces().GetSize()) : 1;
    const renderer::Limits limits{ .Meshes = drawCapacity, .Objects = drawCapacity };
    if (IsAccepted(mRenderer.Initialize(mDevice,
                                        shaders::renderer_flat::Vertex(),
                                        shaders::renderer_flat::Fragment(),
                                        limits)) == false ||
        WaitForRaster("Flat scene pipeline", [this] { return mRenderer.Poll(); }) == false ||
        IsAccepted(mRenderer.InitializeViews(shaders::renderer_composite::Vertex(),
                                             shaders::renderer_composite::Fragment())) == false ||
        WaitForRaster("Reverse-Z view pipeline", [this] { return mRenderer.PollViews(); }) == false)
    {
        std::fprintf(stderr, "Could not initialize the presentation pipelines. Verify the SDK and rebuild.\n");
        return false;
    }
    const bool hasScene =
        trailGraphBytes.empty() == true ? initializeRoom(room) : initializeTrail(room, trailGraphBytes);
    mChapter = room.GetChapter();
    return hasScene == true && initializeText(fontBytes, mChapter.Dialogue) == true;
}

bool Presentation::initializeRoom(const Room& room) noexcept
{
    const ludus::foundation::BorrowedView<const Surface> surfaces = room.GetSurfaces();
    for (const Surface& surface : surfaces)
    {
        renderer::SceneItem& item = mItems[mItemCount];
        const uint32 indexCount = surface.CornerCount == CORNERS_PER_QUAD ? QUAD_INDEX_COUNT : TRIANGLE_INDEX_COUNT;
        const renderer::MeshDescription mesh{surface.CornersWorld, surface.CornerCount, FACE_INDICES, indexCount};
        const rhi::RasterStatus created = mRenderer.CreateMesh(mesh, item.Geometry);
        if (IsAccepted(created) == false ||
            WaitForRaster("Room surface", [this, &item] { return mRenderer.GetStatus(item.Geometry); }) == false)
        {
            std::fprintf(stderr,
                         "Could not create room surface %zu (status %u).\n",
                         mItemCount,
                         static_cast<unsigned>(created));
            return false;
        }
        item.SourceId = mItemCount + 1;
        item.Material.Color = surface.Color;
        if (surface.Role == SurfaceRole::Switch)
        {
            mSwitchItemIndex = mItemCount;
        }
        ++mItemCount;
    }
    return mRenderer.CreateSnapshot(mItems, mItemCount, mRoom) == rhi::RasterStatus::Ready;
}

bool Presentation::initializeTrail(const Room& room, std::span<const uint8> graphBytes) noexcept
{
    if (mTrailPackage.Decode({graphBytes.data(), graphBytes.size()}) != renderer::RenderGraphPackageStatus::Ready)
    {
        std::fprintf(stderr, "Could not decode the trail render graph. Rebuild with the pinned SDK.\n");
        return false;
    }
    const renderer::RenderGraphPlan plan = mTrailPackage.GetPlan();
    bool hasExport = false;
    for (uint32 index = 0; index < plan.Resources.GetSize(); ++index)
    {
        if (plan.Resources[index].IsExported == 1)
        {
            if (hasExport == true)
            {
                std::fprintf(stderr,
                             "The trail raster graph must export one color target. Rebuild with the pinned SDK.\n");
                return false;
            }
            mTrailExport = index;
            hasExport = true;
        }
    }
    if (hasExport == false)
    {
        std::fprintf(stderr, "The trail raster graph has no color export. Rebuild with the pinned SDK.\n");
        return false;
    }
    mLighting = room.GetLighting();
    mShutterHingeWorld = room.GetShutterHingeWorld();
    mWidowBagColor = room.GetProfile(PlayableProfile::Widow).BagColor;
    mTechnicianBagColor = room.GetProfile(PlayableProfile::Technician).BagColor;

    // Faces sharing a runtime transform and visibility are one draw. Collision still uses the original faces.
    constexpr math::Vector4 WHITE{1, 1, 1, 1};
    for (const Surface& surface : room.GetSurfaces())
    {
        SurfaceGroup& group = mSurfaceGroups[static_cast<usize>(surface.Role)];
        const uint32 firstVertex = static_cast<uint32>(group.Positions.GetSize());
        const math::Vector3 edgeA = surface.CornersWorld[1] - surface.CornersWorld[0];
        const math::Vector3 edgeB = surface.CornersWorld[2] - surface.CornersWorld[0];
        math::Vector3 normal;
        if (math::TryNormalize(math::Cross(edgeA, edgeB), normal) != math::MathStatus::Success)
        {
            continue; // The legacy pass also produced no fragments from zero-area faces.
        }
        const math::Vector4 color = surface.Role == SurfaceRole::Bag ? WHITE : surface.Color;
        for (usize corner = 0; corner < surface.CornerCount; ++corner)
        {
            if (group.Positions.TryAdd(surface.CornersWorld[corner]) == false ||
                group.Normals.TryAdd(normal) == false || group.Colors.TryAdd(color) == false)
            {
                return false;
            }
        }
        const uint32 indexCount = surface.CornerCount == CORNERS_PER_QUAD ? QUAD_INDEX_COUNT : TRIANGLE_INDEX_COUNT;
        for (uint32 index = 0; index < indexCount; ++index)
        {
            if (group.Indices.TryAdd(firstVertex + FACE_INDICES[index]) == false)
            {
                return false;
            }
        }
    }
    constexpr uint32 UNTEXTURED = 0;
    constexpr uint32 TERRAIN_ALBEDO = 1;
    constexpr uint32 DETAIL_ALBEDO = 2;
    // The graph consumes scene-linear reflectance; the existing landscape texture is tagged sRGB.
    mTrailMaterials[UNTEXTURED].BaseColor = {1, 1, 1};
    const auto setAlbedo = [this](const LandscapeAlbedo& albedo, uint32 index) noexcept {
        constexpr usize RGBA_BYTES_PER_TEXEL = 4;
        mTrailMaterials[index].BaseColor = {1, 1, 1};
        mTrailMaterials[index].Sampler.Filter = rhi::RasterFilter::Linear;
        if (albedo.Pixels.IsEmpty() == false)
        {
            mTrailMaterials[index].ColorTexture = {albedo.Pixels.GetData(),
                                                   albedo.Pixels.GetSize(),
                                                   static_cast<usize>(albedo.Width) * RGBA_BYTES_PER_TEXEL,
                                                   albedo.Width,
                                                   albedo.Height,
                                                   rhi::RasterFormat::Rgba8Srgb};
        }
        else
        {
            mTrailMaterials[index].BaseColor = {0.41F, 0.37F, 0.31F};
        }
    };
    setAlbedo(room.GetLandscapeAlbedo(), TERRAIN_ALBEDO);
    setAlbedo(room.GetLandscapeDetailAlbedo(), DETAIL_ALBEDO);

    for (usize index = 0; index < SURFACE_GROUP_COUNT; ++index)
    {
        const SurfaceGroup& group = mSurfaceGroups[index];
        if (group.Indices.IsEmpty() == true)
        {
            continue;
        }
        const uint32 mesh = static_cast<uint32>(mTrailMeshCount++);
        mTrailMeshes[mesh].Geometry =
        {
            .Positions = group.Positions.GetData(),
            .VertexCount = group.Positions.GetSize(),
            .Indices = group.Indices.GetData(),
            .IndexCount = group.Indices.GetSize(),
            .Normals = group.Normals.GetData(),
            .Colors = group.Colors.AsView(),
        };
        static constexpr uint32 MATERIAL_BINDING[]{UNTEXTURED};
        mTrailMeshes[mesh].MaterialBindings = MATERIAL_BINDING;
        mTrailItems[mesh].SourceId = mesh + 1;
        mTrailItems[mesh].MeshIndex = mesh;
        mTrailRoles[mesh] = static_cast<SurfaceRole>(index);
    }
    constexpr usize PLAYABLE_TERRAIN = 0;
    constexpr usize SURROUNDING_TERRAIN = 1;
    constexpr usize TRAIL_DETAILS = 2;
    for (const TerrainTile& tile : room.GetTerrainTiles())
    {
        if (appendLandscape(tile.Geometry, TERRAIN_ALBEDO, PLAYABLE_TERRAIN) == false)
        {
            return false;
        }
    }
    return appendLandscape(room.GetTerrain(), TERRAIN_ALBEDO, PLAYABLE_TERRAIN) == true &&
           appendLandscape(room.GetSurroundings(), TERRAIN_ALBEDO, SURROUNDING_TERRAIN) == true &&
           appendLandscape(room.GetLandscapeDetails(),
                           room.GetLandscapeDetailAlbedo().Pixels.IsEmpty() == true ? TERRAIN_ALBEDO : DETAIL_ALBEDO,
                           TRAIL_DETAILS) == true;
}

bool Presentation::appendLandscape(const IndexedLandscape& landscape, uint32 materialIndex, usize slot) noexcept
{
    if (landscape.Indices.IsEmpty() == true)
    {
        return true;
    }
    ludus::foundation::Array<math::Vector3>& normals = mLandscapeNormals[slot];
    // Preserve the shared seam normals across independently cooked meshes.
    // Only legacy heightmaps need normals reconstructed from triangles.
    if (landscape.NormalsWorld.IsEmpty() == true)
    {
        if (normals.TryResize(landscape.PositionsWorld.GetSize(), {}) == false)
        {
            return false;
        }
        for (usize start = 0; start < landscape.Indices.GetSize(); start += TRIANGLE_INDEX_COUNT)
        {
            const uint32 a = landscape.Indices[start];
            const uint32 b = landscape.Indices[start + 1];
            const uint32 c = landscape.Indices[start + 2];
            const math::Vector3 p = landscape.PositionsWorld[a];
            const math::Vector3 normal = math::Cross(landscape.PositionsWorld[b] - p, landscape.PositionsWorld[c] - p);
            normals[a] = normals[a] + normal;
            normals[b] = normals[b] + normal;
            normals[c] = normals[c] + normal;
        }
        for (math::Vector3& normal : normals)
        {
            math::Vector3 normalized;
            normal = math::TryNormalize(normal, normalized) == math::MathStatus::Success ? normalized
                                                                                         : math::Vector3{0, 1, 0};
        }
    }
    const uint32 mesh = static_cast<uint32>(mTrailMeshCount++);
    mTrailMeshes[mesh].Geometry =
    {
        .Positions = landscape.PositionsWorld.GetData(),
        .VertexCount = landscape.PositionsWorld.GetSize(),
        .Indices = landscape.Indices.GetData(),
        .IndexCount = landscape.Indices.GetSize(),
        .Texcoords = landscape.Texcoords.GetData(),
        .Normals = landscape.NormalsWorld.IsEmpty() == true ? normals.GetData() : landscape.NormalsWorld.GetData(),
    };
    static constexpr uint32 LANDSCAPE_MATERIALS[]{0, 1, 2};
    mTrailMeshes[mesh].MaterialBindings = {&LANDSCAPE_MATERIALS[materialIndex], 1};
    mTrailItems[mesh].SourceId = mesh + 1;
    mTrailItems[mesh].MeshIndex = mesh;
    mTrailRoles[mesh] = SurfaceRole::Decoration;
    return true;
}

bool Presentation::initializeText(std::span<const uint8> fontBytes, const GirlDialogue& dialogue) noexcept
{
    constexpr usize STATUS_TEXT_BYTES = 32;
    char initial[STATUS_TEXT_BYTES]{};
    char shortRoute[STATUS_TEXT_BYTES]{};
    char longRoute[STATUS_TEXT_BYTES]{};
    char fullFuel[STATUS_TEXT_BYTES]{};
    char spentFuel[STATUS_TEXT_BYTES]{};
    std::snprintf(initial, sizeof(initial), "Daylight: %u", DAYLIGHT_RULES.Initial);
    std::snprintf(shortRoute, sizeof(shortRoute), "Daylight: %u", DAYLIGHT_RULES.Initial - DAYLIGHT_RULES.ShortCost);
    std::snprintf(longRoute, sizeof(longRoute), "Daylight: %u", DAYLIGHT_RULES.Initial - DAYLIGHT_RULES.LongCost);
    std::snprintf(fullFuel, sizeof(fullFuel), "Fuel: %u", INITIAL_FUEL);
    std::snprintf(spentFuel, sizeof(spentFuel), "Fuel: %u", INITIAL_FUEL - MISSED_SHUTTER_FUEL_COST);
    const std::string_view labels[]{
        "Click the room to capture the mouse",
        "Mouse capture failed. Click the room to retry.",
        "WASD Move   E Use   R Reset   X Wait   H Regroup   Esc Release",
        "Follow the marked ramp to the switch",
        "Switch OFF",
        "Switch ON",
        "E   Turn switch on",
        "E   Turn switch off",
        "Playing: Irish widow",
        "Playing: Ghanaian technician",
        "1  Widow   2  Technician",
        "Urn bag: Widow",
        "Urn bag: Companion",
        "Supply bag: Technician",
        "Supply bag: Companion",
        initial,
        shortRoute,
        longRoute,
        "Daylight: 0",
        fullFuel,
        spentFuel,
        "Fuel: 0",
        "Route: Short",
        "Route: Long",
        "You need a rest",
        "Companion needs a rest",
        "Adults ready to continue",
        "Reached the maintenance hut together",
        "Reach the hut together. Leave through the refuge door.",
        "Short left, long right. Look at your companion for help.",
        "E  Offer the bag to your companion",
        "E  Ask for the bag back",
        "Short route. The ledge is ahead.",
        "E  Use your free hand to step up",
        "E  Step up with the bag",
        "You need a free hand. Hand over the bag or take the long route.",
        "The step path is blocked. Move toward the center of the ledge.",
        "The landing is blocked. Choose a clear spot at the ledge.",
        "You need more headroom to stand. Move clear and press C.",
        "Continue to the red-roofed hut.",
        "Your route is set. Return to your chosen trail.",
        "Wait inside for your companion.",
        "R  Start again",
        "Look on the left shelf for the spare cord.",
        "E  Take the spare repair cord",
        "Cord packed. Check the shutter beside the door.",
        "Wind gust! Aim at the shutter, or step outside.",
        "Wind gust! E  Brace the shutter",
        "Bracing. E  Ask your companion to take over",
        "Companion: I'll hold it. Keep the cord ready.",
        "Companion holding. Aim at the shutter and press E to tie.",
        "The shutter needs the spare cord from the shelf.",
        "Shutter tied shut. The draft stopped.",
        "Shutter left open. Spent one fuel to warm up.",
        "B Warm / V Continue / N Overnight | 1 Marked / 2 Service",
        "F Continue + depart: 1 daylight at arrival   Q Cancel   N Overnight",
        "F Continue + depart: 2 daylight at arrival   Q Cancel   N Overnight",
        "Look at the girl. E Ask about her landmark",
        "Ask the girl to match her landmark to the map. Q Cancel",
        "Not enough daylight for route + pause. N Overnight   Q Cancel",
        "Follow the chosen path to the lower shelter. R Restart",
        "Return to the alcove. E Take the reserved fatigue pause",
        "Wait for all three at the lower shelter",
        "B Heated recovery / N Cold overnight / V Finish without heating",
        "Rested overnight. Fuel retained. Choose the onward route.",
        "E Listen to the girl",
        "The girl signals a rest. Return to her at the alcove.",
        "Group waiting. H Continue to the next regroup point",
        "A follower is blocked. Return to them; H Regroup",
        "Day: 1",
        "Day: 2 (overnight delay)",
        "Day: 3 (two overnight delays)",
        "Reserved daylight: 0",
        "Reserved daylight: 1",
        "Reserved daylight: 2",
        "Reserved daylight: 3",
        "Completed legs: 1 / 2",
        "Completed legs: 2 / 2",
        "Route: Marked line",
        "Route: Signed service path",
        "F Continue + depart: 1 route + 1 fatigue pause   Q Cancel   N Overnight",
        "F Continue + depart: 2 route + 1 fatigue pause   Q Cancel   N Overnight",
        "F Confirm   Q Decline   T Repeat   G Demonstrate",
        "Repeated   /   F Confirm   Q Decline   T Repeat   G Demonstrate",
        "Companion: I'll carry the urn carefully.",
        "Companion: I can take the supply bag.",
        "Companion: I can hand it back.",
        "Companion: Pass the bag into my hand.",
        "Companion: I'll pass the bag into your hand.",
        "Companion: I've got the bag.",
        "Companion: The bag is back with you.",
        "Companion: All right. We'll keep it as is.",
        dialogue.LandmarkLine,
        dialogue.LandmarkIntent,
        dialogue.LandmarkAccepted,
        dialogue.RestLine,
        dialogue.RestIntent,
        dialogue.RestHere,
        dialogue.RestLater,
        "F Verify her landmark   Q Leave it unverified",
        "1 Rest here (1 spare daylight)   2 Lower shelter   Q Leave",
        "F Confirm rest here (1 spare daylight)   2 Lower shelter",
        "F Confirm recovery at lower shelter (no cost)   1 Rest here",
        "T Repeat   G Demonstrate   Q Leave",
        "Repeated   /   T Repeat   G Demonstrate   Q Leave",
        "Watch her hand   /   T Repeat   G Demonstrate   Q Leave",
        "You leave the conversation. Resources and bag unchanged.",
        "Marked line verified. The service path remains available.",
        "She has rested here. The reserved arrival budget is safe.",
        "She still needs rest at the lower shelter.",
        "No spare daylight. Choose 2 to recover at the lower shelter.",
        "Widow: Let's compare your marker with the map.",
        "Technician: Let's check that mark against the map.",
        "Widow: We'll stop and rest here together.",
        "Technician: We'll use our spare time for a rest here.",
        "Widow: We'll rest together at the lower shelter.",
        "Technician: We'll recover when we reach the shelter.",
        "Girl needs rest. E Listen when looking at her.",
        "Girl recovered at the alcove",
        "Companion blocked. Return and regroup with H.",
        "Girl blocked. Return and regroup with H.",
        "Group waiting. H Continue along the authored passage",
        "Free hand. E Step up to the mark. P Hide preview.",
        "E Step up to the mark with the bag. P Hide preview.",
        "Need a free hand. Hand off the bag or take the long route.",
        "The body path is blocked. Take the long route.",
        "The landing is blocked. Take the long route.",
        "Free hand, but the landing is blocked. Take the long route.",
        "Landing preview unavailable. Try again or take the long route.",
        "abcdefghijklmnopqrstuvwxyz0123456789",
        "ABCDEFGHIJKLMNOPQRSTUVWXYZ",
        " !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~",

    };
    static_assert(sizeof(labels) / sizeof(labels[0]) == LABEL_COUNT);
    static_assert(static_cast<usize>(Label::ChapterGroupBlocked) - static_cast<usize>(Label::TrailRefuge) ==
                  static_cast<usize>(TrailHint::GroupBlocked));
    if (mCoverage.Initialize() != rhi::RasterStatus::Ready ||
        text::CreateFontSystem({}, &mFontSystemOrNull) != text::Status::Ok)
    {
        std::fprintf(stderr, "Could not initialize the text atlas.\n");
        return false;
    }
    bool isReady = text::LoadFont(mFontSystemOrNull, fontBytes, 0, &mFont) == text::Status::Ok;
    for (usize index = 0; index < LABEL_COUNT && isReady == true; ++index)
    {
        text::LayoutId layout;
        TextRun& run = mLabels[index];
        const text::Status shaped =
            text::ShapeLatin(mFontSystemOrNull, mFont, labels[index], FONT_PIXEL_HEIGHT, &layout);
        if (shaped != text::Status::Ok)
        {
            std::fprintf(stderr,
                         "Could not shape HUD label %zu (text status %u).\n",
                         index,
                         static_cast<unsigned>(shaped));
            isReady = false;
            break;
        }
        const rhi::RasterStatus prepared = graphics_text::PrepareText(mCoverage,
                                                                      mFontSystemOrNull,
                                                                      layout,
                                                                      FONT_VERSION,
                                                                      run.Quads,
                                                                      MAX_LABEL_GLYPHS,
                                                                      run.Count);
        isReady = prepared == rhi::RasterStatus::Ready;
        if (isReady == false)
        {
            std::fprintf(stderr,
                         "Could not prepare HUD label %zu (raster status %u).\n",
                         index,
                         static_cast<unsigned>(prepared));
        }
        for (usize glyph = 0; glyph < run.Count; ++glyph)
        {
            run.Width = math::Max(run.Width, run.Quads[glyph].Rectangle.Z);
        }
        (void)text::DestroyLayout(mFontSystemOrNull, layout);
    }
    if (isReady == false || IsAccepted(mCoverage.Publish(mDevice, mAtlas)) == false ||
        WaitForRaster("Text atlas", [this] { return rhi::GetStatus(mDevice, mAtlas); }) == false)
    {
        std::fprintf(stderr, "Could not prepare readable room labels.\n");
        return false;
    }
    return true;
}

bool Presentation::appendReportLine(std::string_view line,
                                    math::Vector2 baseline,
                                    math::Vector4 color,
                                    const HudState& hud) noexcept
{
    text::LayoutId layout;
    if (text::ShapeLatin(mFontSystemOrNull, mFont, line, FONT_PIXEL_HEIGHT, &layout) != text::Status::Ok)
    {
        return false;
    }
    TextRun run;
    const usize previousGlyphCount = mCoverage.GlyphCount();
    const rhi::RasterStatus status = graphics_text::PrepareText(mCoverage,
                                                                mFontSystemOrNull,
                                                                layout,
                                                                FONT_VERSION,
                                                                run.Quads,
                                                                MAX_LABEL_GLYPHS,
                                                                run.Count);
    (void)text::DestroyLayout(mFontSystemOrNull, layout);
    // ASCII report glyphs are prewarmed before the one immutable texture upload.
    if (status != rhi::RasterStatus::Ready || previousGlyphCount != mCoverage.GlyphCount())
    {
        return false;
    }
    return graphics_text::AppendText(mOverlayList, run.Quads, run.Count, baseline, color, hud.Width, hud.Height) ==
           rhi::RasterStatus::Ready;
}

bool Presentation::appendLabel(Label label, math::Vector2 baseline, math::Vector4 color, const HudState& hud) noexcept
{
    const TextRun& run = mLabels[static_cast<usize>(label)];
    return graphics_text::AppendText(mOverlayList, run.Quads, run.Count, baseline, color, hud.Width, hud.Height) ==
           rhi::RasterStatus::Ready;
}

Presentation::Label Presentation::getCompanionLabel(const HudState& hud) noexcept
{
    switch (hud.Reply)
    {
        case CompanionReply::Offer:
            return hud.Profile == PlayableProfile::Widow ? Label::CompanionOfferUrn : Label::CompanionOfferSupply;
        case CompanionReply::GiveBack:
            return Label::CompanionGiveBack;
        case CompanionReply::Demonstrate:
            return hud.Holder == BagHolder::Player ? Label::CompanionShowTake : Label::CompanionShowReturn;
        case CompanionReply::Accepted:
            return Label::CompanionAccepted;
        case CompanionReply::Returned:
            return Label::CompanionReturned;
        case CompanionReply::Declined:
            return Label::CompanionDeclined;
        case CompanionReply::None:
            return Label::TrailFork;
    }
    return Label::TrailFork;
}

Presentation::Label Presentation::getLedgePreviewLabel(LedgeOutcome outcome, BagHolder holder) noexcept
{
    switch (outcome)
    {
        case LedgeOutcome::Clear:
            return holder == BagHolder::Player ? Label::LedgePreviewWithBag : Label::LedgePreviewFreeHand;
        case LedgeOutcome::NeedsFreeHand:
            return Label::LedgePreviewNeedHand;
        case LedgeOutcome::PathBlocked:
            return Label::LedgePreviewPathBlocked;
        case LedgeOutcome::LandingBlocked:
            return holder == BagHolder::Companion ? Label::LedgePreviewLandingBlockedWithFreeHand
                                                 : Label::LedgePreviewLandingBlocked;
        case LedgeOutcome::QueryFailed:
            return Label::LedgePreviewQueryFailed;
        case LedgeOutcome::None:
            return Label::Count;
    }
    return Label::Count;
}

bool Presentation::updateHud(const HudState& hud) noexcept
{
    if (mHasOverlay == true && hud == mHud)
    {
        return true;
    }
    if (mHasOverlay == true && mOverlayRenderer.Release(mOverlay) != rhi::RasterStatus::Ready)
    {
        return false;
    }
    mHasOverlay = false;
    mOverlayList.Clear();

    constexpr float32 SCREEN_PADDING = 26;
    constexpr float32 BANNER_HEIGHT = 54;
    constexpr float32 LABEL_BASELINE = 36;
    constexpr float32 BANNER_PADDING = 16;
    constexpr float32 CROSSHAIR_RADIUS = 6;
    constexpr float32 CROSSHAIR_STROKE = 1.5F;
    constexpr math::Vector4 PANEL{0.03F, 0.044F, 0.052F, 0.93F};
    constexpr math::Vector4 TEXT{0.89F, 0.94F, 0.96F, 1};
    const float32 width = static_cast<float32>(hud.Width);
    const float32 height = static_cast<float32>(hud.Height);
    const float32 centerX = width * 0.5F;
    const float32 centerY = height * 0.5F;
    const auto addPanel = [this, &hud](math::Vector4 rect, math::Vector4 color) noexcept {
        return mOverlayList.Quad(rect, {}, color, hud.Width, hud.Height) == rhi::RasterStatus::Ready;
    };
    const auto labelWidth = [this](Label label) noexcept { return mLabels[static_cast<usize>(label)].Width; };
    const auto addBanner = [&](Label label, float32 left, float32 top, math::Vector4 color) noexcept {
        const float32 right = left + labelWidth(label) + BANNER_PADDING * 2;
        return addPanel({left, top, right, top + BANNER_HEIGHT}, PANEL) &&
               appendLabel(label, {left + BANNER_PADDING, top + LABEL_BASELINE}, color, hud);
    };

    constexpr float32 REPORT_LINE_HEIGHT = 34;
    if (hud.Shelter.isModal == true)
    {
        if (addPanel({SCREEN_PADDING,
                      SCREEN_PADDING,
                      width - SCREEN_PADDING,
                      SCREEN_PADDING + REPORT_LINE_HEIGHT * static_cast<float32>(hud.Shelter.Count + 1)},
                     PANEL) == false)
        {
            return false;
        }
        for (usize index = 0; index < hud.Shelter.Count; ++index)
        {
            if (appendReportLine(hud.Shelter.Lines[index].GetView(),
                                 {SCREEN_PADDING + BANNER_PADDING,
                                  SCREEN_PADDING + REPORT_LINE_HEIGHT * static_cast<float32>(index + 1)},
                                 TEXT,
                                 hud) == false)
            {
                return false;
            }
        }
        return publishHud(hud);
    }
    const math::Vector4 switchColor = hud.isSwitchOn == true ? SWITCH_ON_COLOR : SWITCH_OFF_COLOR;
    const float32 bottomTop = height - SCREEN_PADDING - BANNER_HEIGHT;
    if (addBanner(Label::Controls, SCREEN_PADDING, bottomTop, TEXT) == false)
    {
        return false;
    }

    Label prompt = Label::Ramp;
    if (hud.isTrail == true)
    {
        const bool isWidow = hud.Profile == PlayableProfile::Widow;
        const bool isCarryingBag = hud.Holder == BagHolder::Player;
        const Label profile = isWidow == true ? Label::ProfileWidow : Label::ProfileTechnician;
        const Label bag = isWidow == true
                              ? (isCarryingBag == true ? Label::UrnBagWidow : Label::UrnBagCompanion)
                              : (isCarryingBag == true ? Label::SupplyBagTechnician : Label::SupplyBagCompanion);
        const Label daylight = hud.Daylight == DAYLIGHT_RULES.Initial ? Label::DaylightInitial
                               : hud.Daylight == 2                    ? Label::DaylightShort
                               : hud.Daylight == 1                    ? Label::DaylightLong
                                                                      : Label::DaylightZero;
        const Label route = hud.Phase == ChapterPhase::SecondLeg || hud.Phase == ChapterPhase::LowerShelter
                                ? (hud.NextRoute == OnwardRoute::Marked ? Label::RouteMarked : Label::RouteService)
                                : (hud.SelectedRoute == Route::Short ? Label::RouteShort : Label::RouteLong);
        const Label rest = hud.doesPlayerNeedRest == true
                               ? Label::PlayerRestNeeded
                               : (hud.doesCompanionNeedRest == true ? Label::CompanionRestNeeded : Label::BothReady);
        float32 top = SCREEN_PADDING;
        if (hud.hasArrivedTogether == true)
        {
            if (addBanner(hud.Phase == ChapterPhase::LowerShelter ? Label::ChapterArrived : Label::Together,
                          SCREEN_PADDING,
                          top,
                          SWITCH_ON_COLOR) == false)
            {
                return false;
            }
            top += BANNER_HEIGHT;
        }
        const Label fuel = hud.Fuel == INITIAL_FUEL ? Label::FuelFull
                           : hud.Fuel == 0          ? Label::FuelZero
                                                    : Label::FuelSpent;
        const Label status[]{profile, bag, daylight, fuel, route, rest};
        constexpr usize REFUGE_STATUS_COUNT = 4;
        constexpr usize ROUTE_STATUS_COUNT = 5;
        constexpr usize ARRIVAL_STATUS_COUNT = sizeof(status) / sizeof(status[0]);
        const usize statusCount =
            (hud.hasArrivedTogether == true || hud.Phase != ChapterPhase::FirstLeg)
                ? ARRIVAL_STATUS_COUNT
                : (hud.SelectedRoute == Route::Undecided ? REFUGE_STATUS_COUNT : ROUTE_STATUS_COUNT);
        for (usize index = 0; index < statusCount; ++index)
        {
            if (addBanner(status[index], SCREEN_PADDING, top, TEXT) == false)
            {
                return false;
            }
            top += BANNER_HEIGHT;
        }
        if (hud.hasLeftRefuge == false && addBanner(Label::SelectProfile, SCREEN_PADDING, top, TEXT) == false)
        {
            return false;
        }
        if (hud.Phase != ChapterPhase::FirstLeg)
        {
            const Label day = hud.Day == 1 ? Label::DayOne : hud.Day == 2 ? Label::DayTwo : Label::DayThree;
            const Label reserved = static_cast<Label>(static_cast<usize>(Label::ReservedZero) + hud.ReservedDaylight);
            const Label ledger = hud.Phase == ChapterPhase::LowerShelter ? Label::LedgerTwo : Label::LedgerOne;
            for (const Label label : {day, reserved, ledger})
            {
                if (addBanner(label, SCREEN_PADDING, top, TEXT) == false)
                {
                    return false;
                }
                top += BANNER_HEIGHT;
            }
        }
        for (const Label label : {hud.isGroupHeld == true ? Label::GroupWaiting : Label::Count,
                                  hud.CompanionMotion == ActorMotion::Blocked ? Label::CompanionBlocked : Label::Count,
                                  hud.GirlMotion == ActorMotion::Blocked ? Label::GirlBlocked : Label::Count,
                                  hud.hasRaisedGirlRestCue == true
                                      ? (hud.doesGirlNeedRest == true ? Label::GirlNeedsRecovery : Label::GirlRecovered)
                                      : Label::Count})
        {
            if (label != Label::Count)
            {
                if (addBanner(label, SCREEN_PADDING, top, TEXT) == false)
                {
                    return false;
                }
                top += BANNER_HEIGHT;
            }
        }
        prompt = static_cast<Label>(static_cast<usize>(Label::TrailRefuge) + static_cast<usize>(hud.Hint));
    }
    else
    {
        const Label state = hud.isSwitchOn == true ? Label::SwitchOn : Label::SwitchOff;
        if (addBanner(state, SCREEN_PADDING, SCREEN_PADDING, switchColor) == false)
        {
            return false;
        }
        if (hud.isLookingAtSwitch == true)
        {
            prompt = hud.isSwitchOn == true ? Label::UseOff : Label::UseOn;
        }
    }
    if ((hud.Hint == TrailHint::MarkedPreview || hud.Hint == TrailHint::ServicePreview) &&
        (hud.doesPlayerNeedRest == true || hud.doesCompanionNeedRest == true))
    {
        prompt = hud.Hint == TrailHint::MarkedPreview ? Label::MarkedFatigueCost : Label::ServiceFatigueCost;
    }
    if (hud.Pointer != PointerState::Captured && hud.hasArrivedTogether == false)
    {
        prompt = hud.Pointer == PointerState::Failed ? Label::CaptureFailed : Label::Capture;
    }
    const bool hasGirlReply = hud.Girl.Reply != GirlReply::None;
    const bool hasCompanionReply =
        hasGirlReply == false && hud.Pointer == PointerState::Captured && hud.Reply != CompanionReply::None;
    const bool canOpenHandoff = hud.Hint == TrailHint::GiveBag || hud.Hint == TrailHint::TakeBag;
    const Label handoffHint = prompt;
    if (hasCompanionReply == true)
    {
        prompt = getCompanionLabel(hud);
    }
    if (hasGirlReply == true)
    {
        switch (hud.Girl.Reply)
        {
            case GirlReply::Landmark:
                prompt = Label::GirlLandmarkLine;
                break;
            case GirlReply::Verified:
                prompt = Label::GirlVerifiedLine;
                break;
            case GirlReply::Rest:
            case GirlReply::Unaffordable:
                prompt = Label::GirlRestLine;
                break;
            case GirlReply::Rested:
                prompt = Label::GirlRestedLine;
                break;
            case GirlReply::Deferred:
                prompt = Label::GirlDeferredLine;
                break;
            case GirlReply::Dismissed:
                prompt = Label::GirlDismissed;
                break;
            case GirlReply::None:
                break;
        }
    }
    const auto addCenteredBanner = [&](Label label, float32 top) noexcept {
        const float32 left = math::Max(SCREEN_PADDING, centerX - labelWidth(label) * 0.5F - BANNER_PADDING);
        return addBanner(label, left, top, TEXT);
    };
    constexpr float32 PROMPT_OFFSET = 47;
    const float32 promptTop = centerY + PROMPT_OFFSET;
    const bool shouldShowLedgePreview = hud.Pointer == PointerState::Captured &&
                                        hud.LedgePreviewOutcome != LedgeOutcome::None &&
                                        hasGirlReply == false && hasCompanionReply == false;
    if (shouldShowLedgePreview == true)
    {
        prompt = getLedgePreviewLabel(hud.LedgePreviewOutcome, hud.Holder);
        if (hud.LedgeMarkerPixel.has_value() == true)
        {
            constexpr float32 MARKER_RADIUS_PIXELS = 8;
            constexpr float32 MARKER_STROKE_PIXELS = 2;
            constexpr math::Vector4 BLOCKED_MARKER_COLOR{1, 0.68F, 0.30F, 1};
            const math::Vector2 centerPixel = *hud.LedgeMarkerPixel;
            const math::Vector4 markerColor =
                hud.LedgePreviewOutcome == LedgeOutcome::Clear ? SWITCH_ON_COLOR : BLOCKED_MARKER_COLOR;
            if (addPanel({centerPixel.X - MARKER_RADIUS_PIXELS, centerPixel.Y - MARKER_STROKE_PIXELS,
                          centerPixel.X + MARKER_RADIUS_PIXELS, centerPixel.Y + MARKER_STROKE_PIXELS},
                         markerColor) == false ||
                addPanel({centerPixel.X - MARKER_STROKE_PIXELS, centerPixel.Y - MARKER_RADIUS_PIXELS,
                          centerPixel.X + MARKER_STROKE_PIXELS, centerPixel.Y + MARKER_RADIUS_PIXELS},
                         markerColor) == false)
            {
                return false;
            }
        }
    }
    if (addCenteredBanner(prompt, promptTop) == false)
    {
        return false;
    }
    if (hasGirlReply == true && hud.Girl.Reply != GirlReply::Dismissed)
    {
        const Label intent = hud.Girl.Reply == GirlReply::Unaffordable ? Label::GirlNoSpareDaylight
                             : hud.Girl.Reply == GirlReply::Verified   ? Label::GirlVerifiedIntent
                             : hud.Girl.Reply == GirlReply::Rested     ? Label::GirlRestedIntent
                             : hud.Girl.Reply == GirlReply::Deferred   ? Label::GirlDeferredIntent
                             : hud.Girl.Cue == GirlCue::Landmark       ? Label::GirlLandmarkIntent
                                                                       : Label::GirlRestIntent;
        if (addCenteredBanner(intent, promptTop + BANNER_HEIGHT) == false)
        {
            return false;
        }
        if (hud.Girl.hasPendingChoice == true)
        {
            const Label choices = hud.Girl.Cue == GirlCue::Landmark          ? Label::GirlVerifyChoices
                                  : hud.Girl.Choice == GirlChoice::RestHere  ? Label::GirlRestHereSelected
                                  : hud.Girl.Choice == GirlChoice::RestLater ? Label::GirlRestLaterSelected
                                                                             : Label::GirlRestChoices;
            const Label keys = hud.Girl.isRepeating == true       ? Label::GirlRepeatKeys
                               : hud.Girl.isDemonstrating == true ? Label::GirlDemonstrateKeys
                                                                  : Label::GirlPresentationKeys;
            if (addCenteredBanner(choices, promptTop + BANNER_HEIGHT * 2) == false ||
                addCenteredBanner(keys, promptTop + BANNER_HEIGHT * 2 + BANNER_HEIGHT) == false)
            {
                return false;
            }
            const bool isWidow = hud.Profile == PlayableProfile::Widow;
            const Label voice = hud.Girl.Choice == GirlChoice::VerifyLandmark
                                    ? (isWidow == true ? Label::WidowVerifyGirl : Label::TechnicianVerifyGirl)
                                : hud.Girl.Choice == GirlChoice::RestHere
                                    ? (isWidow == true ? Label::WidowRestHere : Label::TechnicianRestHere)
                                : hud.Girl.Choice == GirlChoice::RestLater
                                    ? (isWidow == true ? Label::WidowRestLater : Label::TechnicianRestLater)
                                    : Label::Count;
            if (voice != Label::Count &&
                addCenteredBanner(voice, promptTop + BANNER_HEIGHT * 2 + BANNER_HEIGHT * 2) == false)
            {
                return false;
            }
        }
    }
    if (hasCompanionReply == true && (hud.hasPendingHandoff == true || canOpenHandoff == true))
    {
        const Label choices = hud.isRepeating == true ? Label::ExchangeChoicesRepeated : Label::ExchangeChoices;
        if (addCenteredBanner(hud.hasPendingHandoff == true ? choices : handoffHint, promptTop + BANNER_HEIGHT) ==
            false)
        {
            return false;
        }
    }
    if (hud.Pointer == PointerState::Captured)
    {
        const bool hasInteraction = hud.Hint == TrailHint::TalkToGirl || hud.Girl.hasPendingChoice == true ||
                                    canOpenHandoff == true || hud.hasPendingHandoff == true ||
                                    hud.Hint == TrailHint::StepUp || hud.Hint == TrailHint::LoadedStepUp ||
                                    hud.Hint == TrailHint::CollectCord || hud.Hint == TrailHint::BraceShutter ||
                                    hud.Hint == TrailHint::AskCompanionToBrace;
        const bool canInteract = shouldShowLedgePreview == true ? hud.LedgePreviewOutcome == LedgeOutcome::Clear
                                                               : hasInteraction;
        const math::Vector4 aim =
            canInteract == true ? SWITCH_ON_COLOR : (hud.isLookingAtSwitch == true ? switchColor : TEXT);
        if (addPanel({centerX - CROSSHAIR_RADIUS,
                      centerY - CROSSHAIR_STROKE,
                      centerX + CROSSHAIR_RADIUS,
                      centerY + CROSSHAIR_STROKE},
                     aim) == false ||
            addPanel({centerX - CROSSHAIR_STROKE,
                      centerY - CROSSHAIR_RADIUS,
                      centerX + CROSSHAIR_STROKE,
                      centerY + CROSSHAIR_RADIUS},
                     aim) == false)
        {
            return false;
        }
    }
    if (hud.Shelter.Count > 0)
    {
        const float32 feedbackTop = bottomTop - BANNER_HEIGHT;
        if (addPanel({SCREEN_PADDING, feedbackTop, width - SCREEN_PADDING, bottomTop}, PANEL) == false ||
            appendReportLine(hud.Shelter.Lines[0].GetView(),
                             {SCREEN_PADDING + BANNER_PADDING, feedbackTop + LABEL_BASELINE},
                             TEXT,
                             hud) == false)
        {
            return false;
        }
    }
    return publishHud(hud);
}

bool Presentation::publishHud(const HudState& hud) noexcept
{
    if (IsAccepted(mOverlayRenderer.Prepare(mOverlayList, mAtlas, mOverlay)) == false)
    {
        return false;
    }
    mHasOverlay = true;
    mHud = hud;
    return WaitForRaster("HUD upload", [this] { return mOverlayRenderer.GetStatus(mOverlay); });
}

rhi::RasterStatus Presentation::updateScene(const Player& player, const TrailState* trailOrNull) noexcept
{
    if (trailOrNull == nullptr)
    {
        if (player.isSwitchOn == mIsSwitchOn)
        {
            return rhi::RasterStatus::Ready;
        }
        mItems[mSwitchItemIndex].Material.Color = player.isSwitchOn == true ? SWITCH_ON_COLOR : SWITCH_OFF_COLOR;
        const rhi::RasterStatus status = mRenderer.ReplaceSnapshot(mItems, mItemCount, mRoom);
        if (status == rhi::RasterStatus::Ready)
        {
            mIsSwitchOn = player.isSwitchOn;
        }
        return status;
    }

    const math::Vector3d companionWorld = trailOrNull->CompanionFeetWorld;
    const math::Vector3d bagWorld = trailOrNull->GetBagPosition(player);
    const math::Vector4 bagColor =
        trailOrNull->Profile == PlayableProfile::Widow ? mWidowBagColor : mTechnicianBagColor;
    const math::Affine3 armToWorld = GetCompanionArmTransform(*trailOrNull);
    const math::Affine3 girlArmToWorld = GetGirlArmTransform(*trailOrNull, mChapter);
    if (girlArmToWorld == mGirlArmToWorld && trailOrNull->GirlFeetWorld == mGirlWorld &&
        companionWorld == mCompanionWorld && armToWorld == mCompanionArmToWorld && bagWorld == mBagWorld &&
        bagColor == mBagColor && trailOrNull->Shutter == mShutter && trailOrNull->Cord == mCord)
    {
        return rhi::RasterStatus::Ready;
    }
    const math::Affine3 shutterToWorld = GetShutterTransform(trailOrNull->Shutter, mShutterHingeWorld);
    for (usize index = 0; index < mTrailMeshCount; ++index)
    {
        renderer::RenderGraphItem& item = mTrailItems[index];
        const SurfaceRole role = mTrailRoles[index];
        item.IsIntentionallyExcluded = (role == SurfaceRole::Draft && trailOrNull->HasDraft() == false) ||
                                       (role == SurfaceRole::RepairCord && trailOrNull->Cord != RepairCord::OnShelf);
        if (role == SurfaceRole::Shutter)
        {
            item.MeshToWorld = shutterToWorld;
        }
        else if (role == SurfaceRole::GirlArm)
        {
            item.MeshToWorld = girlArmToWorld;
        }
        else if (role == SurfaceRole::CompanionArm)
        {
            item.MeshToWorld = armToWorld;
        }
        else if (role == SurfaceRole::Companion || role == SurfaceRole::Bag || role == SurfaceRole::Girl)
        {
            const math::Vector3d world = role == SurfaceRole::Girl        ? trailOrNull->GirlFeetWorld
                                         : role == SurfaceRole::Companion ? companionWorld
                                                                          : bagWorld;
            item.MeshToWorld.Translation = {static_cast<float32>(world.X),
                                            static_cast<float32>(world.Y),
                                            static_cast<float32>(world.Z)};
            if (role == SurfaceRole::Bag)
            {
                item.SurfaceTint = bagColor;
            }
        }
    }
    ++mTrailContentRevision;
    mCompanionWorld = companionWorld;
    mGirlWorld = trailOrNull->GirlFeetWorld;
    mGirlArmToWorld = girlArmToWorld;
    mCompanionArmToWorld = armToWorld;
    mBagWorld = bagWorld;
    mBagColor = bagColor;
    mShutter = trailOrNull->Shutter;
    mCord = trailOrNull->Cord;
    return rhi::RasterStatus::Ready;
}

FrameResult Presentation::drawTrail(renderer::ViewDescription view, uint32 width, uint32 height) noexcept
{
    using rhi::RasterStatus;
    if (mTrailWidth == 0)
    {
        const renderer::RenderGraphPrograms programs =
            mTrailPackage.GetPrograms(shaders::renderer_composite::Vertex(), shaders::renderer_composite::Fragment());
        if (IsAccepted(mTrailGraph.Initialize(mDevice, mTrailPackage.GetPlan(), programs, nullptr, width, height)) ==
                false ||
            WaitForRaster("Trail raster pipelines", [this] { return mTrailGraph.Poll(); }) == false)
        {
            std::fprintf(stderr, "Could not start the trail raster graph. Rebuild with the pinned SDK.\n");
            return FrameResult::Failed;
        }
        mTrailWidth = width;
        mTrailHeight = height;
    }
    if (mTrailSubmission.IsNull() == false)
    {
        const RasterStatus completed = rhi::GetStatus(mDevice, mTrailSubmission);
        if (completed != RasterStatus::Ready)
        {
            return completed == RasterStatus::Pending ? FrameResult::Skipped : FrameResult::Failed;
        }
        mTrailSubmission = {};
    }
    if (width != mTrailWidth || height != mTrailHeight)
    {
        if (mHasTrailComposite == true && mRenderer.Release(mTrailComposite) != RasterStatus::Ready)
        {
            return FrameResult::Failed;
        }
        mHasTrailComposite = false;
        if (IsAccepted(mTrailGraph.Resize(width, height)) == false)
        {
            return FrameResult::Failed;
        }
        mTrailWidth = width;
        mTrailHeight = height;
    }

    view.EnableLod = true;
    view.LodWidth = width;
    view.LodHeight = height;
    view.Atmosphere = mLighting.Atmosphere;
    // Combine the graph's base exposure with the game camera's daylight adjustment.
    view.RasterExposureStops = -renderer::ViewDescription::MAXIMUM_RASTER_EXPOSURE_STOPS;
    renderer::SceneShaderInputs inputs;
    inputs.Materials = mTrailMaterials;
    inputs.Lights = {mLighting.Lights, mLighting.LightCount};
    renderer::RenderGraphReport report;
    const RasterStatus updated = mTrailGraph.Update({mTrailMeshes, mTrailMeshCount},
                                                    {mTrailItems, mTrailMeshCount},
                                                    {&view, 1},
                                                    ++mViewRevision,
                                                    renderer::RenderGraphCoveragePolicy::RejectIncomplete,
                                                    report,
                                                    &inputs,
                                                    mTrailContentRevision);
    if (IsAccepted(updated) == false || report.UnrenderedWorldFeatures != 0 ||
        WaitForRaster("Trail raster scene", [this] { return mTrailGraph.Poll(); }) == false)
    {
        std::fprintf(stderr,
                     "Could not prepare the trail lighting (status %u, rejection %u). Check the World and graph.\n",
                     static_cast<unsigned>(updated),
                     static_cast<unsigned>(mTrailGraph.GetLastRejection()));
        return FrameResult::Failed;
    }

    if (mHasTrailComposite == false)
    {
        rhi::TextureHandle color;
        rhi::TextureAspect aspect;
        renderer::ViewMapping mapping;
        if (mTrailGraph.GetExportAllocation(mTrailExport, color, aspect) != RasterStatus::Ready ||
            aspect != rhi::TextureAspect::Color ||
            renderer::ResolveViewMapping(
                {static_cast<float32>(width), static_cast<float32>(height), renderer::ScreenFit::Stretch},
                {0, 0, width, height},
                width,
                height,
                mapping) != RasterStatus::Ready ||
            IsAccepted(mRenderer.PreparePresentation(color, mapping, mTrailComposite)) == false)
        {
            std::fprintf(stderr, "Could not prepare the trail color export for presentation.\n");
            return FrameResult::Failed;
        }
        mHasTrailComposite = true;
        if (WaitForRaster("Trail output", [this] { return mRenderer.GetStatus(mTrailComposite); }) == false)
        {
            return FrameResult::Failed;
        }
    }

    const rhi::DeviceStatus begun = rhi::BeginFrame(mDevice, mSurface);
    if (begun != rhi::DeviceStatus::Ready)
    {
        return begun == rhi::DeviceStatus::Skipped ? FrameResult::Skipped : FrameResult::Failed;
    }
    const RasterStatus encoded = mTrailGraph.Encode(mSurface);
    const RasterStatus composited =
        encoded == RasterStatus::Ready ? mRenderer.DrawPresentation(mTrailComposite) : encoded;
    // The graph uses offscreen depth. Initialize the surface depth before the HUD loads it.
    rhi::RasterPassDescription hudBase;
    hudBase.ColorLoad = rhi::RasterLoad::Load;
    hudBase.DepthStore = rhi::RasterStore::Store;
    const RasterStatus depth = composited == RasterStatus::Ready ? rhi::BeginRasterPass(mDevice, hudBase) : composited;
    const RasterStatus hud = depth == RasterStatus::Ready ? mOverlayRenderer.Draw(mOverlay, hudBase) : depth;
    const RasterStatus ended = rhi::EndFrame(mDevice, mTrailSubmission);
    const RasterStatus confirmed = ended == RasterStatus::Ready && mTrailGraph.HasUnconfirmedEncoding() == true
                                       ? mTrailGraph.ConfirmSubmission(mTrailSubmission)
                                       : ended;
    if (encoded != RasterStatus::Ready || hud != RasterStatus::Ready || ended != RasterStatus::Ready ||
        IsAccepted(confirmed) == false)
    {
        std::fprintf(stderr,
                     "Trail frame failed (graph %u, composite %u, HUD %u, submit %u, confirm %u).\n",
                     static_cast<unsigned>(encoded),
                     static_cast<unsigned>(composited),
                     static_cast<unsigned>(hud),
                     static_cast<unsigned>(ended),
                     static_cast<unsigned>(confirmed));
        return FrameResult::Failed;
    }
    return FrameResult::Presented;
}

FrameResult Presentation::Draw(const Player& player,
                               const TrailState* trailOrNull,
                               const LedgePreview& ledgePreview,
                               PointerState pointer,
                               uint32 width,
                               uint32 height) noexcept
{
    if (width == 0 || height == 0)
    {
        return FrameResult::Skipped;
    }
    if (rhi::PollLifetime(mDevice) == rhi::RasterStatus::Failed)
    {
        return FrameResult::Failed;
    }
    const rhi::RasterStatus scene = updateScene(player, trailOrNull);
    if (scene != rhi::RasterStatus::Ready)
    {
        return scene == rhi::RasterStatus::CapacityExceeded ? FrameResult::Skipped : FrameResult::Failed;
    }
    HudState hud
    {
        .Width = width,
        .Height = height,
        .Pointer = pointer,
        .isSwitchOn = player.isSwitchOn,
        .isLookingAtSwitch = player.isLookingAtSwitch,
    };
    if (trailOrNull != nullptr)
    {
        if (MakeShelterText(*trailOrNull, hud.Shelter) == false)
        {
            return FrameResult::Failed;
        }
        hud.isTrail = true;
        hud.hasCompletedLeg = trailOrNull->hasCompletedLeg;
        hud.hasArrivedTogether = trailOrNull->hasArrivedTogether;
        hud.hasLeftRefuge = trailOrNull->hasLeftRefuge;
        hud.doesPlayerNeedRest = trailOrNull->DoesPlayerNeedRest();
        hud.doesCompanionNeedRest = trailOrNull->DoesCompanionNeedRest();
        hud.Profile = trailOrNull->Profile;
        hud.SelectedRoute = trailOrNull->SelectedRoute;
        hud.Holder = trailOrNull->Holder;
        hud.Fuel = trailOrNull->Fuel;
        hud.Daylight = trailOrNull->Daylight;
        hud.Day = trailOrNull->Day;
        hud.ReservedDaylight = trailOrNull->ReservedDaylight;
        hud.Phase = trailOrNull->Phase;
        hud.NextRoute = trailOrNull->NextRoute;
        hud.OfferedRoute = trailOrNull->OfferedRoute;
        hud.Hint = trailOrNull->Hint;
        hud.Reply = trailOrNull->Exchange.Reply;
        hud.hasPendingHandoff = trailOrNull->Exchange.hasPendingHandoff;
        hud.isRepeating = trailOrNull->Exchange.isRepeating;
        hud.Girl = trailOrNull->GirlExchangeState;
        hud.Girl.GestureAge = 0; // Gesture animation does not change the shaped HUD text.
        hud.GirlMotion = trailOrNull->GirlMotion;
        hud.CompanionMotion = trailOrNull->CompanionMotion;
        hud.hasRaisedGirlRestCue = trailOrNull->hasRaisedGirlRestCue;
        hud.doesGirlNeedRest = trailOrNull->doesGirlNeedRest;
        hud.isGroupHeld = trailOrNull->isGroupHeld;
    }
    renderer::ViewDescription viewDescription;
    if (ComputeView(player, width, height, mFarMetres, viewDescription) == false)
    {
        return FrameResult::Failed;
    }
    if (ledgePreview.Outcome != LedgeOutcome::None && pointer == PointerState::Captured)
    {
        hud.LedgePreviewOutcome = ledgePreview.Outcome;
        hud.LedgeMarkerPixel = ProjectLedgeMarker(viewDescription.WorldToClip, ledgePreview.LandingWorld, width, height);
    }
    if (updateHud(hud) == false)
    {
        return FrameResult::Failed;
    }
    const rhi::DeviceStatus target = rhi::SetFrameTarget(mDevice, mSurface, { .Width = width, .Height = height });
    if (target != rhi::DeviceStatus::Ready)
    {
        return target == rhi::DeviceStatus::Skipped ? FrameResult::Skipped : FrameResult::Failed;
    }
    if (hud.isTrail == true)
    {
        return drawTrail(viewDescription, width, height);
    }
    renderer::PreparedView view;
    renderer::ViewReport report;
    const rhi::RasterStatus prepared = mRenderer.PrepareView(mRoom, viewDescription, view, report);
    if (prepared == rhi::RasterStatus::CapacityExceeded)
    {
        return FrameResult::Skipped;
    }
    if (IsAccepted(prepared) == false)
    {
        return FrameResult::Failed;
    }
    if (WaitForRaster("Frame view", [this, view] { return mRenderer.GetStatus(view); }) == false)
    {
        (void)mRenderer.Release(view);
        return FrameResult::Failed;
    }

    const rhi::DeviceStatus begun = rhi::BeginFrame(mDevice, mSurface);
    if (begun != rhi::DeviceStatus::Ready)
    {
        (void)mRenderer.Release(view);
        return begun == rhi::DeviceStatus::Skipped ? FrameResult::Skipped : FrameResult::Failed;
    }
    rhi::RasterPassDescription pass;
    pass.Clear[0] = 0.035F;
    pass.Clear[1] = 0.05F;
    pass.Clear[2] = 0.065F;
    pass.DepthStore = rhi::RasterStore::Store;
    pass.ClearDepth = 0;
    const bool hasDrawn = mRenderer.DrawView(view, pass) == rhi::RasterStatus::Ready &&
                          mOverlayRenderer.Draw(mOverlay, pass) == rhi::RasterStatus::Ready;
    rhi::SubmissionToken completion;
    const rhi::RasterStatus ended = rhi::EndFrame(mDevice, completion);
    const rhi::RasterStatus released = mRenderer.Release(view);
    if (hasDrawn == false || ended != rhi::RasterStatus::Ready || released != rhi::RasterStatus::Ready)
    {
        std::fprintf(stderr,
                     "Frame submission failed (draw %d, submit %u, release %u).\n",
                     hasDrawn,
                     static_cast<unsigned>(ended),
                     static_cast<unsigned>(released));
        return FrameResult::Failed;
    }
    return FrameResult::Presented;
}
} // namespace dolomites
