#pragma once

#include "room.h"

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
    [[nodiscard]] FrameResult Draw(const Player& player, PointerState pointer, uint32 width, uint32 height) noexcept;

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

        [[nodiscard]] bool operator==(const HudState&) const noexcept = default;
    };

    [[nodiscard]] bool initializeRoom(const Room& room) noexcept;
    [[nodiscard]] bool initializeText(std::span<const uint8> fontBytes) noexcept;
    [[nodiscard]] bool updateHud(const HudState& hud) noexcept;
    [[nodiscard]] bool
    appendLabel(Label label, math::Vector2 baseline, math::Vector4 color, const HudState& hud) noexcept;

    static constexpr usize MAX_DRAW_ITEMS = 64;

    rhi::DeviceHandle mDevice{};
    rhi::SurfaceHandle mSurface{};
    bool mHasDevice = false;
    renderer::Renderer mRenderer;
    renderer::OverlayRenderer mOverlayRenderer;
    renderer::OverlayList mOverlayList;
    renderer::PreparedOverlay mOverlay{};
    bool mHasOverlay = false;
    renderer::SceneItem mItems[MAX_DRAW_ITEMS]{};
    usize mItemCount = 0;
    usize mSwitchItemIndex = 0;
    renderer::Snapshot mRoom{};
    bool mIsSwitchOn = false;
    TextRun mLabels[LABEL_COUNT]{};
    rhi::TextureHandle mAtlas{};
    HudState mHud{};
};
} // namespace dolomites
