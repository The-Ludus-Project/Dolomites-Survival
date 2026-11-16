#include "presentation.h"

#include "renderer_composite.h"
#include "renderer_flat.h"
#include "renderer_overlay.h"

#include <ludus/foundation/math/projection.hpp>
#include <ludus/foundation/math/quaternion.hpp>
#include <ludus/foundation/math/scalar.hpp>
#include <ludus/foundation/time/time.hpp>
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
constexpr uint32 FONT_PIXEL_HEIGHT = 26;
constexpr uint64 FONT_VERSION = 1;
constexpr uint32 TRIANGLE_INDEX_COUNT = 3;
constexpr uint32 QUAD_INDEX_COUNT = 6;
constexpr uint32 FACE_INDICES[QUAD_INDEX_COUNT]{0, 1, 2, 0, 2, 3};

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

[[nodiscard]] bool
ComputeView(const Player& player, uint32 width, uint32 height, renderer::ViewDescription& outView) noexcept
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
        math::TryPerspectiveReverseZ(FIELD_OF_VIEW, aspect, NEAR_METRES, FAR_METRES, viewToClip) !=
            math::MathStatus::Success)
    {
        return false;
    }
    outView.WorldToClip = viewToClip * worldToView;
    outView.CameraPosition = eyeWorld;
    outView.Depth = renderer::DepthConvention::ReverseZ;
    return true;
}
} // namespace

Presentation::~Presentation()
{
    mOverlayRenderer.Reset();
    mRenderer.Reset();
    if (mHasDevice == true)
    {
        (void)rhi::Destroy(mDevice, mAtlas);
        (void)rhi::DestroyDevice(mDevice);
    }
}

bool Presentation::Initialize(const rhi::WindowInfo& window,
                              const Room& room,
                              std::span<const uint8> fontBytes) noexcept
{
    rhi::DeviceDescription description;
    description.Required.PortableRaster = true;
    const rhi::DeviceStatus started =
        rhi::CreateDevice({.Name = "Dolomites Survival", .Version = 1}, window, description, mDevice, mSurface);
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
    const uint32 surfaceCount = static_cast<uint32>(room.GetSurfaces().GetSize());
    const renderer::Limits limits{.Meshes = surfaceCount, .Objects = surfaceCount};
    if (IsAccepted(mRenderer.Initialize(mDevice,
                                        shaders::renderer_flat::Vertex(),
                                        shaders::renderer_flat::Fragment(),
                                        limits)) == false ||
        WaitForRaster("Flat scene pipeline", [this] { return mRenderer.Poll(); }) == false ||
        IsAccepted(mRenderer.InitializeViews(shaders::renderer_composite::Vertex(),
                                             shaders::renderer_composite::Fragment())) == false ||
        WaitForRaster("Reverse-Z view pipeline", [this] { return mRenderer.PollViews(); }) == false ||
        IsAccepted(mOverlayRenderer.Initialize(mDevice,
                                               shaders::renderer_overlay::Vertex(),
                                               shaders::renderer_overlay::Fragment())) == false ||
        WaitForRaster("HUD pipeline", [this] { return mOverlayRenderer.Poll(); }) == false ||
        mOverlayList.Initialize() != rhi::RasterStatus::Ready)
    {
        std::fprintf(stderr, "Could not initialize room or HUD pipelines.\n");
        return false;
    }
    return initializeRoom(room) && initializeText(fontBytes);
}

bool Presentation::initializeRoom(const Room& room) noexcept
{
    const ludus::foundation::BorrowedView<const Surface> surfaces = room.GetSurfaces();
    if (surfaces.GetSize() > MAX_DRAW_ITEMS)
    {
        std::fprintf(stderr, "The room exceeds its draw item capacity.\n");
        return false;
    }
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

bool Presentation::initializeText(std::span<const uint8> fontBytes) noexcept
{
    constexpr std::string_view LABELS[LABEL_COUNT]{
        "Click the room to capture the mouse",
        "Mouse capture failed. Click the room to retry.",
        "WASD  Move     Mouse  Look     R  Reset     Esc  Release",
        "Follow the marked ramp to the switch",
        "Switch OFF",
        "Switch ON",
        "E   Turn switch on",
        "E   Turn switch off",
    };
    graphics_text::CoverageAtlas atlas;
    text::FontSystem* fontSystemOrNull = nullptr;
    if (atlas.Initialize() != rhi::RasterStatus::Ready ||
        text::CreateFontSystem({}, &fontSystemOrNull) != text::Status::Ok)
    {
        std::fprintf(stderr, "Could not initialize the text atlas.\n");
        return false;
    }
    text::FontId font;
    bool isReady = text::LoadFont(fontSystemOrNull, fontBytes, 0, &font) == text::Status::Ok;
    for (usize index = 0; index < LABEL_COUNT && isReady == true; ++index)
    {
        text::LayoutId layout;
        TextRun& run = mLabels[index];
        if (text::ShapeLatin(fontSystemOrNull, font, LABELS[index], FONT_PIXEL_HEIGHT, &layout) != text::Status::Ok)
        {
            isReady = false;
            break;
        }
        isReady = graphics_text::PrepareText(atlas,
                                             fontSystemOrNull,
                                             layout,
                                             FONT_VERSION,
                                             run.Quads,
                                             MAX_LABEL_GLYPHS,
                                             run.Count) == rhi::RasterStatus::Ready;
        for (usize glyph = 0; glyph < run.Count; ++glyph)
        {
            run.Width = math::Max(run.Width, run.Quads[glyph].Rectangle.Z);
        }
        (void)text::DestroyLayout(fontSystemOrNull, layout);
    }
    (void)text::DestroyFontSystem(fontSystemOrNull);
    if (isReady == false || IsAccepted(atlas.Publish(mDevice, mAtlas)) == false ||
        WaitForRaster("Text atlas", [this] { return rhi::GetStatus(mDevice, mAtlas); }) == false)
    {
        std::fprintf(stderr, "Could not prepare readable room labels.\n");
        return false;
    }
    return true;
}

bool Presentation::appendLabel(Label label, math::Vector2 baseline, math::Vector4 color, const HudState& hud) noexcept
{
    const TextRun& run = mLabels[static_cast<usize>(label)];
    return graphics_text::AppendText(mOverlayList, run.Quads, run.Count, baseline, color, hud.Width, hud.Height) ==
           rhi::RasterStatus::Ready;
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

    const Label stateLabel = hud.isSwitchOn == true ? Label::SwitchOn : Label::SwitchOff;
    const math::Vector4 stateColor = hud.isSwitchOn == true ? SWITCH_ON_COLOR : SWITCH_OFF_COLOR;
    const float32 bottomTop = height - SCREEN_PADDING - BANNER_HEIGHT;
    if (addBanner(stateLabel, SCREEN_PADDING, SCREEN_PADDING, stateColor) == false ||
        addBanner(Label::Controls, SCREEN_PADDING, bottomTop, TEXT) == false)
    {
        return false;
    }

    Label prompt = Label::Ramp;
    if (hud.Pointer != PointerState::Captured)
    {
        prompt = hud.Pointer == PointerState::Failed ? Label::CaptureFailed : Label::Capture;
    }
    else if (hud.isLookingAtSwitch == true)
    {
        prompt = hud.isSwitchOn == true ? Label::UseOff : Label::UseOn;
    }
    const float32 promptLeft = math::Max(SCREEN_PADDING, centerX - labelWidth(prompt) * 0.5F - BANNER_PADDING);
    constexpr float32 PROMPT_OFFSET = 47;
    if (addBanner(prompt, promptLeft, centerY + PROMPT_OFFSET, TEXT) == false)
    {
        return false;
    }
    if (hud.Pointer == PointerState::Captured)
    {
        const math::Vector4 aim = hud.isLookingAtSwitch == true ? stateColor : TEXT;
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
    if (IsAccepted(mOverlayRenderer.Prepare(mOverlayList, mAtlas, mOverlay)) == false)
    {
        return false;
    }
    mHasOverlay = true;
    mHud = hud;
    return WaitForRaster("HUD upload", [this] { return mOverlayRenderer.GetStatus(mOverlay); });
}

FrameResult Presentation::Draw(const Player& player, PointerState pointer, uint32 width, uint32 height) noexcept
{
    if (width == 0 || height == 0)
    {
        return FrameResult::Skipped;
    }
    if (rhi::PollLifetime(mDevice) == rhi::RasterStatus::Failed)
    {
        return FrameResult::Failed;
    }
    if (player.isSwitchOn != mIsSwitchOn)
    {
        mItems[mSwitchItemIndex].Material.Color = player.isSwitchOn == true ? SWITCH_ON_COLOR : SWITCH_OFF_COLOR;
        if (mRenderer.ReplaceSnapshot(mItems, mItemCount, mRoom) != rhi::RasterStatus::Ready)
        {
            return FrameResult::Failed;
        }
        mIsSwitchOn = player.isSwitchOn;
    }
    const HudState hud{width, height, pointer, player.isSwitchOn, player.isLookingAtSwitch};
    renderer::ViewDescription viewDescription;
    if (ComputeView(player, width, height, viewDescription) == false || updateHud(hud) == false)
    {
        return FrameResult::Failed;
    }
    const rhi::DeviceStatus target = rhi::SetFrameTarget(mDevice, mSurface, {.Width = width, .Height = height});
    if (target != rhi::DeviceStatus::Ready)
    {
        return target == rhi::DeviceStatus::Skipped ? FrameResult::Skipped : FrameResult::Failed;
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
