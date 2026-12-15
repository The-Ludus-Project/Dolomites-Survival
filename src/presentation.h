#pragma once

#include "chapter_report.h"
#include <ludus/text/font_system.h>

#include <ludus/graphics/renderer/render_graph.hpp>
#include <ludus/graphics/renderer/render_graph_activation.hpp>
#include <ludus/graphics/renderer/renderer.hpp>
#include <ludus/graphics/rhi/device.h>
#include <ludus/graphics/text/coverage_atlas.hpp>

#include <optional>
#include <span>

namespace dolomites
{
namespace renderer = ludus::graphics::renderer;
namespace graphics_text = ludus::graphics::text;
namespace rhi = ludus::graphics::rhi;

enum class PointerState : uint8
{
    Free,
    Captured,
    Failed,
};

enum class FrameResult : uint8
{
    Presented,
    Skipped,
    Failed,
};

class Presentation final
{
public:
    ~Presentation();

    [[nodiscard]] bool Initialize(const rhi::WindowInfo& window,
                                  const Room& room,
                                  std::span<const uint8> fontBytes,
                                  std::span<const uint8> trailGraphBytes) noexcept;
    [[nodiscard]] FrameResult Draw(const Player& player,
                                   const TrailState* trailOrNull,
                                   const LedgePreview& ledgePreview,
                                   PointerState pointer,
                                   uint32 width,
                                   uint32 height) noexcept;

private:
    enum class Label : uint8
    {
        Capture,
        CaptureFailed,
        Controls,
        Ramp,
        SwitchOff,
        SwitchOn,
        UseOn,
        UseOff,
        ProfileWidow,
        ProfileTechnician,
        SelectProfile,
        UrnBagWidow,
        UrnBagCompanion,
        SupplyBagTechnician,
        SupplyBagCompanion,
        DaylightInitial,
        DaylightShort,
        DaylightLong,
        DaylightZero,
        FuelFull,
        FuelSpent,
        FuelZero,
        RouteShort,
        RouteLong,
        PlayerRestNeeded,
        CompanionRestNeeded,
        BothReady,
        Together,
        TrailRefuge,
        TrailFork,
        TrailGiveBag,
        TrailTakeBag,
        TrailShortClimb,
        TrailStepUp,
        TrailLoadedStepUp,
        TrailNeedsFreeHand,
        TrailStepPathBlocked,
        TrailLandingBlocked,
        TrailStandBlocked,
        TrailContinueRoute,
        TrailRouteLocked,
        TrailWaitAtHut,
        TrailArrived,
        TrailFindCord,
        TrailCollectCord,
        TrailApproachShutter,
        TrailGustApproach,
        TrailBraceShutter,
        TrailAskCompanionToBrace,
        TrailWaitForBrace,
        TrailTieShutter,
        TrailNeedCord,
        TrailShutterRepaired,
        TrailShutterMissed,
        ChapterPlan,
        ChapterMarkedPreview,
        ChapterServicePreview,
        ChapterVerifyMarker,
        ChapterNeedsMarker,
        ChapterInsufficientDaylight,
        ChapterFollow,
        ChapterRest,
        ChapterWait,
        ChapterArrived,
        ChapterOvernight,
        ChapterTalkGirl,
        ChapterGirlRestCue,
        ChapterGroupHeld,
        ChapterGroupBlocked,
        DayOne,
        DayTwo,
        DayThree,
        ReservedZero,
        ReservedOne,
        ReservedTwo,
        ReservedThree,
        LedgerOne,
        LedgerTwo,
        RouteMarked,
        RouteService,
        MarkedFatigueCost,
        ServiceFatigueCost,
        ExchangeChoices,
        ExchangeChoicesRepeated,
        CompanionOfferUrn,
        CompanionOfferSupply,
        CompanionGiveBack,
        CompanionShowTake,
        CompanionShowReturn,
        CompanionAccepted,
        CompanionReturned,
        CompanionDeclined,
        GirlLandmarkLine,
        GirlLandmarkIntent,
        GirlVerifiedLine,
        GirlRestLine,
        GirlRestIntent,
        GirlRestedLine,
        GirlDeferredLine,
        GirlVerifyChoices,
        GirlRestChoices,
        GirlRestHereSelected,
        GirlRestLaterSelected,
        GirlPresentationKeys,
        GirlRepeatKeys,
        GirlDemonstrateKeys,
        GirlDismissed,
        GirlVerifiedIntent,
        GirlRestedIntent,
        GirlDeferredIntent,
        GirlNoSpareDaylight,
        WidowVerifyGirl,
        TechnicianVerifyGirl,
        WidowRestHere,
        TechnicianRestHere,
        WidowRestLater,
        TechnicianRestLater,
        GirlNeedsRecovery,
        GirlRecovered,
        CompanionBlocked,
        GirlBlocked,
        GroupWaiting,
        LedgePreviewFreeHand,
        LedgePreviewWithBag,
        LedgePreviewNeedHand,
        LedgePreviewPathBlocked,
        LedgePreviewLandingBlocked,
        LedgePreviewLandingBlockedWithFreeHand,
        LedgePreviewQueryFailed,
        AsciiLower,
        AsciiUpper,
        AsciiPunctuation,
        Count,
    };

    static constexpr usize LABEL_COUNT = static_cast<usize>(Label::Count);
    static constexpr usize MAX_LABEL_GLYPHS = 72;
    struct TextRun final
    {
        graphics_text::TextQuad Quads[MAX_LABEL_GLYPHS]{};
        usize Count = 0;
        float32 Width = 0;
    };

    struct HudState final
    {
        ShelterText Shelter{};
        uint32 Width = 0;
        uint32 Height = 0;
        PointerState Pointer = PointerState::Free;
        bool isSwitchOn = false;
        bool isLookingAtSwitch = false;
        bool isTrail = false;
        bool hasCompletedLeg = false;
        bool hasArrivedTogether = false;
        bool hasLeftRefuge = false;
        bool doesPlayerNeedRest = false;
        bool doesCompanionNeedRest = false;
        Route SelectedRoute = Route::Undecided;
        PlayableProfile Profile = PlayableProfile::Widow;
        BagHolder Holder = BagHolder::Player;
        uint32 Fuel = INITIAL_FUEL;
        uint32 Daylight = DAYLIGHT_RULES.Initial;
        uint32 Day = 1;
        uint32 ReservedDaylight = 0;
        ChapterPhase Phase = ChapterPhase::FirstLeg;
        OnwardRoute NextRoute = OnwardRoute::Undecided;
        OnwardRoute OfferedRoute = OnwardRoute::Undecided;
        TrailHint Hint = TrailHint::Refuge;
        CompanionReply Reply = CompanionReply::None;
        bool hasPendingHandoff = false;
        bool isRepeating = false;
        GirlExchange Girl{};
        ActorMotion CompanionMotion = ActorMotion::Idle;
        ActorMotion GirlMotion = ActorMotion::Idle;
        bool hasRaisedGirlRestCue = false;
        bool doesGirlNeedRest = false;
        bool isGroupHeld = false;
        LedgeOutcome LedgePreviewOutcome = LedgeOutcome::None;
        std::optional<math::Vector2> LedgeMarkerPixel{};

        [[nodiscard]] bool operator==(const HudState&) const noexcept = default;
    };

    [[nodiscard]] static Label getLedgePreviewLabel(LedgeOutcome outcome, BagHolder holder) noexcept;

    [[nodiscard]] bool initializeRoom(const Room& room) noexcept;
    [[nodiscard]] bool initializeTrail(const Room& room, std::span<const uint8> graphBytes) noexcept;
    [[nodiscard]] bool appendLandscape(const IndexedLandscape& landscape, uint32 materialIndex, usize slot) noexcept;
    [[nodiscard]] FrameResult drawTrail(renderer::ViewDescription view, uint32 width, uint32 height) noexcept;
    [[nodiscard]] bool initializeText(std::span<const uint8> fontBytes, const GirlDialogue& dialogue) noexcept;
    [[nodiscard]] rhi::RasterStatus updateScene(const Player& player, const TrailState* trailOrNull) noexcept;
    [[nodiscard]] bool updateHud(const HudState& hud) noexcept;
    [[nodiscard]] bool publishHud(const HudState& hud) noexcept;
    [[nodiscard]] bool
    appendReportLine(std::string_view line, math::Vector2 baseline, math::Vector4 color, const HudState& hud) noexcept;
    [[nodiscard]] static Label getCompanionLabel(const HudState& hud) noexcept;
    [[nodiscard]] bool
    appendLabel(Label label, math::Vector2 baseline, math::Vector4 color, const HudState& hud) noexcept;

    static constexpr usize LANDSCAPE_DRAW_CAPACITY = 3;
    static constexpr usize SURFACE_GROUP_COUNT = static_cast<usize>(SurfaceRole::Draft) + 1;
    static constexpr usize TRAIL_MESH_CAPACITY = SURFACE_GROUP_COUNT + LANDSCAPE_DRAW_CAPACITY + MAX_TERRAIN_TILES;
    struct SurfaceGroup final
    {
        ludus::foundation::Array<math::Vector3> Positions;
        ludus::foundation::Array<math::Vector3> Normals;
        ludus::foundation::Array<math::Vector4> Colors;
        ludus::foundation::Array<uint32> Indices;
    };

    rhi::DeviceHandle mDevice{};
    rhi::SurfaceHandle mSurface{};
    bool mHasDevice = false;
    renderer::Renderer mRenderer;
    renderer::RenderGraphPackage mTrailPackage;
    renderer::RenderGraph mTrailGraph;
    renderer::Presentation mTrailComposite{};
    WorldLighting mLighting;
    SurfaceGroup mSurfaceGroups[SURFACE_GROUP_COUNT];
    ludus::foundation::Array<math::Vector3> mLandscapeNormals[LANDSCAPE_DRAW_CAPACITY];
    renderer::RenderGraphMesh mTrailMeshes[TRAIL_MESH_CAPACITY]{};
    renderer::RenderGraphItem mTrailItems[TRAIL_MESH_CAPACITY]{};
    SurfaceRole mTrailRoles[TRAIL_MESH_CAPACITY]{};
    renderer::SceneShaderMaterial mTrailMaterials[LANDSCAPE_DRAW_CAPACITY]{};
    usize mTrailMeshCount = 0;
    ludus::foundation::uint64 mViewRevision = 0;
    ludus::foundation::uint64 mTrailContentRevision = 1;
    rhi::SubmissionToken mTrailSubmission{};
    uint32 mTrailWidth = 0;
    uint32 mTrailHeight = 0;
    uint32 mTrailExport = 0;
    bool mHasTrailComposite = false;
    renderer::OverlayRenderer mOverlayRenderer;
    renderer::OverlayList mOverlayList;
    renderer::PreparedOverlay mOverlay{};
    bool mHasOverlay = false;
    renderer::SceneItem mItems[Room::MAX_SURFACES]{};
    math::Vector3 mShutterHingeWorld{};
    ShutterPhase mShutter = ShutterPhase::Idle;
    RepairCord mCord = RepairCord::OnShelf;
    math::Vector3d mCompanionWorld{};
    math::Vector3d mGirlWorld{};
    math::Affine3 mGirlArmToWorld;
    ChapterLayout mChapter;
    math::Affine3 mCompanionArmToWorld{};
    math::Vector3d mBagWorld{};
    math::Vector4 mWidowBagColor{};
    math::Vector4 mTechnicianBagColor{};
    math::Vector4 mBagColor{};
    usize mItemCount = 0;
    float32 mFarMetres = 0;
    usize mSwitchItemIndex = 0;
    renderer::Snapshot mRoom{};
    bool mIsSwitchOn = false;
    TextRun mLabels[LABEL_COUNT]{};
    ludus::text::FontSystem* mFontSystemOrNull = nullptr;
    ludus::text::FontId mFont;
    graphics_text::CoverageAtlas mCoverage;
    rhi::TextureHandle mAtlas{};
    HudState mHud{};
};
} // namespace dolomites
