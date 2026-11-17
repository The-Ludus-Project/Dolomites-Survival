#pragma once

#include "trail.h"

#include <ludus/graphics/renderer/renderer.hpp>
#include <ludus/graphics/rhi/device.h>
#include <ludus/graphics/text/coverage_atlas.hpp>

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

    [[nodiscard]] bool
    Initialize(const rhi::WindowInfo& window, const Room& room, std::span<const uint8> fontBytes) noexcept;
    [[nodiscard]] FrameResult Draw(const Player& player,
                                   const TrailState* trailOrNull,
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
        FuelFull,
        FuelSpent,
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
        TrailHint Hint = TrailHint::Refuge;
        CompanionReply Reply = CompanionReply::None;
        bool hasPendingHandoff = false;
        bool isRepeating = false;

        [[nodiscard]] bool operator==(const HudState&) const noexcept = default;
    };

    [[nodiscard]] bool initializeRoom(const Room& room) noexcept;
    [[nodiscard]] bool initializeLandscapeMaterials(const Room& room) noexcept;
    [[nodiscard]] bool createLandscapeMaterial(renderer::MaterialProgram program,
                                               const LandscapeAlbedo& albedo,
                                               renderer::MaterialVersion& outMaterial) noexcept;
    [[nodiscard]] bool initializeLandscape(const IndexedLandscape& landscape,
                                           renderer::MaterialVersion material,
                                           const char* label) noexcept;
    [[nodiscard]] bool initializeText(std::span<const uint8> fontBytes) noexcept;
    [[nodiscard]] rhi::RasterStatus updateScene(const Player& player, const TrailState* trailOrNull) noexcept;
    [[nodiscard]] bool updateHud(const HudState& hud) noexcept;
    [[nodiscard]] static Label getCompanionLabel(const HudState& hud) noexcept;
    [[nodiscard]] bool
    appendLabel(Label label, math::Vector2 baseline, math::Vector4 color, const HudState& hud) noexcept;

    static constexpr usize LANDSCAPE_DRAW_CAPACITY = 3;
    static constexpr usize MAX_DRAW_ITEMS = Room::MAX_SURFACES + LANDSCAPE_DRAW_CAPACITY;

    rhi::DeviceHandle mDevice{};
    rhi::SurfaceHandle mSurface{};
    bool mHasDevice = false;
    renderer::Renderer mRenderer;
    renderer::MaterialVersion mLandscapeMaterial{};
    renderer::MaterialVersion mLandscapeDetailMaterial{};
    renderer::OverlayRenderer mOverlayRenderer;
    renderer::OverlayList mOverlayList;
    renderer::PreparedOverlay mOverlay{};
    bool mHasOverlay = false;
    renderer::SceneItem mItems[MAX_DRAW_ITEMS]{};
    renderer::SceneItem mVisibleItems[MAX_DRAW_ITEMS]{};
    SurfaceRole mRoles[MAX_DRAW_ITEMS]{};
    math::Vector3 mShutterHingeWorld{};
    ShutterPhase mShutter = ShutterPhase::Idle;
    RepairCord mCord = RepairCord::OnShelf;
    math::Vector3d mCompanionWorld{};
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
    rhi::TextureHandle mAtlas{};
    HudState mHud{};
};
} // namespace dolomites
