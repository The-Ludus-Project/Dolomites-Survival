#include "presentation.h"

#include <ludus/foundation/math/scalar.hpp>
#include <ludus/foundation/time/time.hpp>
#include <ludus/input/keyboard.h>
#include <ludus/platform/base/window.h>

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>

#include <chrono>
#include <cstdio>
#include <optional>
#include <string_view>
#include <thread>

namespace dolomites
{
namespace
{
namespace input = ludus::input;
namespace platform = ludus::platform;
namespace time = ludus::foundation::time;
using ludus::foundation::uint64;

constexpr uint32 WINDOW_WIDTH = 960;
constexpr uint32 WINDOW_HEIGHT = 600;
constexpr float64 MAX_CATCH_UP_SECONDS = 0.10;
constexpr std::chrono::milliseconds IDLE_WAIT{2};
constexpr uint64 TRACE_STEP_INTERVAL = 30;

struct PlaytestRecord final
{
    RecoveryState Recovery;
    uint32 ReportPage;
    ChapterPhase Phase;
    OnwardRoute NextRoute;
    uint32 Day;
    uint32 ReservedDaylight;
    usize CompletedCount;
    bool hasGirlArrived;
    PlayableProfile Profile;
    Route SelectedRoute;
    BagHolder Holder;
    uint32 Daylight;
    uint32 Fuel;
    ShutterPhase Shutter;
    RepairCord Cord;
    bool hasLeftRefuge;
    bool hasPendingHandoff;
    bool hasArrivedTogether;
    bool doesPlayerNeedRest;
    bool doesCompanionNeedRest;
    GirlCue GirlCueState;
    GirlChoice GirlChoiceState;
    GirlReply GirlReplyState;
    ActorMotion CompanionMotion;
    ActorMotion GirlMotion;
    uint32 GirlRestSpent;
    bool hasPendingGirl;
    bool isGirlRepeating;
    bool isGirlDemonstrating;
    bool doesGirlNeedRest;
    bool hasVerifiedMarker;

    [[nodiscard]] bool operator==(const PlaytestRecord&) const noexcept = default;
};

[[nodiscard]] const char* GetShutterName(ShutterPhase phase) noexcept
{
    switch (phase)
    {
        case ShutterPhase::Idle:
            return "idle";
        case ShutterPhase::Gust:
            return "gust";
        case ShutterPhase::PlayerBracing:
            return "player-bracing";
        case ShutterPhase::CompanionApproaching:
            return "companion-approaching";
        case ShutterPhase::CompanionBracing:
            return "companion-bracing";
        case ShutterPhase::Repaired:
            return "repaired";
        case ShutterPhase::FuelSpent:
            return "fuel-spent";
    }
    return "unknown";
}

void TracePlaytest(uint64 step,
                   const TrailState& state,
                   bool shouldReset,
                   std::optional<PlaytestRecord>& inoutPrevious) noexcept
{
    const PlaytestRecord record
    {
        .Recovery = state.Recovery,
        .ReportPage = state.ReportPage,
        .Phase = state.Phase,
        .NextRoute = state.NextRoute,
        .Day = state.Day,
        .ReservedDaylight = state.ReservedDaylight,
        .CompletedCount = state.CompletedCount,
        .hasGirlArrived = state.hasGirlArrived,
        .Profile = state.Profile,
        .SelectedRoute = state.SelectedRoute,
        .Holder = state.Holder,
        .Daylight = state.Daylight,
        .Fuel = state.Fuel,
        .Shutter = state.Shutter,
        .Cord = state.Cord,
        .hasLeftRefuge = state.hasLeftRefuge,
        .hasPendingHandoff = state.Exchange.hasPendingHandoff,
        .hasArrivedTogether = state.hasArrivedTogether,
        .doesPlayerNeedRest = state.DoesPlayerNeedRest(),
        .doesCompanionNeedRest = state.DoesCompanionNeedRest(),
        .GirlCueState = state.GirlExchangeState.Cue,
        .GirlChoiceState = state.GirlExchangeState.Choice,
        .GirlReplyState = state.GirlExchangeState.Reply,
        .CompanionMotion = state.CompanionMotion,
        .GirlMotion = state.GirlMotion,
        .GirlRestSpent = state.GirlRestDaylightSpent,
        .hasPendingGirl = state.GirlExchangeState.hasPendingChoice,
        .isGirlRepeating = state.GirlExchangeState.isRepeating,
        .isGirlDemonstrating = state.GirlExchangeState.isDemonstrating,
        .doesGirlNeedRest = state.doesGirlNeedRest,
        .hasVerifiedMarker = state.hasVerifiedMarkedLine,
    };
    if (shouldReset == false && inoutPrevious == record)
    {
        return;
    }
    const char* event = shouldReset == true ? "reset" : inoutPrevious.has_value() == true ? "change" : "start";
    const char* profile = record.Profile == PlayableProfile::Widow ? "widow" : "technician";
    const char* route = record.SelectedRoute == Route::Undecided ? "undecided"
                        : record.SelectedRoute == Route::Short   ? "short"
                                                                 : "long";
    const char* cord = record.Cord == RepairCord::OnShelf   ? "on-shelf"
                       : record.Cord == RepairCord::Carried ? "carried"
                                                            : "used";
    std::printf("playtest seconds=%.2f event=%s profile=%s shutter=%s cord=%s left_refuge=%d handoff_pending=%d "
                "bag=%s route=%s daylight=%u fuel=%u together=%d player_rest=%d companion_rest=%d "
                "phase=%u onward=%u day=%u reserved=%u ledger=%zu girl_arrived=%d "
                "girl_cue=%u girl_choice=%u girl_reply=%u companion_motion=%u girl_motion=%u girl_rest_spent=%u "
                "girl_pending=%d girl_repeat=%d girl_demonstrate=%d girl_needs_rest=%d marker_verified=%d\n",
                static_cast<float64>(step) * TICK_SECONDS,
                event,
                profile,
                GetShutterName(record.Shutter),
                cord,
                static_cast<int>(record.hasLeftRefuge),
                static_cast<int>(record.hasPendingHandoff),
                record.Holder == BagHolder::Player ? "player" : "companion",
                route,
                record.Daylight,
                record.Fuel,
                static_cast<int>(record.hasArrivedTogether),
                static_cast<int>(record.doesPlayerNeedRest),
                static_cast<int>(record.doesCompanionNeedRest),
                static_cast<unsigned>(record.Phase),
                static_cast<unsigned>(record.NextRoute),
                record.Day,
                record.ReservedDaylight,
                record.CompletedCount,
                static_cast<int>(record.hasGirlArrived),
                static_cast<unsigned>(record.GirlCueState),
                static_cast<unsigned>(record.GirlChoiceState),
                static_cast<unsigned>(record.GirlReplyState),
                static_cast<unsigned>(record.CompanionMotion),
                static_cast<unsigned>(record.GirlMotion),
                record.GirlRestSpent,
                static_cast<int>(record.hasPendingGirl),
                static_cast<int>(record.isGirlRepeating),
                static_cast<int>(record.isGirlDemonstrating),
                static_cast<int>(record.doesGirlNeedRest),
                static_cast<int>(record.hasVerifiedMarker));
    std::printf("recovery choice=%u status=%u pending=%d records=%zu finished=%d report_page=%u\n",
                static_cast<unsigned>(record.Recovery.Choice),
                static_cast<unsigned>(record.Recovery.Status),
                static_cast<int>(record.Recovery.hasPending),
                record.Recovery.Count,
                static_cast<int>(record.Recovery.hasFinished),
                record.ReportPage);
    ShelterText report;
    if (MakeShelterText(state, report) == true && report.isModal == true)
    {
        for (usize index = 0; index < report.Count; ++index)
        {
            std::printf("report %s\n", report.Lines[index].GetData());
        }
    }
    std::fflush(stdout);
    inoutPrevious = record;
}

const char* GetLedgeOutcomeName(LedgeOutcome outcome) noexcept
{
    switch (outcome)
    {
        case LedgeOutcome::None:
            return "none";
        case LedgeOutcome::NeedsFreeHand:
            return "needs-free-hand";
        case LedgeOutcome::Clear:
            return "clear";
        case LedgeOutcome::PathBlocked:
            return "path-blocked";
        case LedgeOutcome::LandingBlocked:
            return "landing-blocked";
        case LedgeOutcome::QueryFailed:
            return "query-failed";
    }
    return "unknown";
}

bool IsLedgeHint(TrailHint hint) noexcept
{
    return hint == TrailHint::StepUp || hint == TrailHint::LoadedStepUp || hint == TrailHint::NeedsFreeHand ||
           hint == TrailHint::StepPathBlocked || hint == TrailHint::LandingBlocked;
}

void TraceLedge(uint64 step,
                bool shouldShowLedgePreview,
                TrailHint previousHint,
                const LedgePreview& previousPreview,
                const Trail& trail,
                const LedgePreview& preview,
                const Player& player) noexcept
{
    const TrailState& state = trail.GetState();
    const LedgeOutcome request = trail.GetLastLedgeRequest();
    const bool hasHintChanged = previousHint != state.Hint &&
                                (IsLedgeHint(previousHint) == true || IsLedgeHint(state.Hint) == true);
    if (hasHintChanged == false && request == LedgeOutcome::None && preview.Outcome == previousPreview.Outcome)
    {
        return;
    }
    const math::Vector3d targetWorld =
        preview.Outcome != LedgeOutcome::None ? preview.LandingWorld : previousPreview.LandingWorld;
    std::printf("ledge-playtest tick=%llu seconds=%.2f variant=%s bag=%s hint=%u previous-hint=%u "
                "preview=%s previous-preview=%s request=%s feet=(%.3f,%.3f,%.3f) target=(%.3f,%.3f,%.3f)\n",
                static_cast<unsigned long long>(step),
                static_cast<float64>(step) * TICK_SECONDS,
                shouldShowLedgePreview == true ? "preview" : "prompt",
                state.Holder == BagHolder::Player ? "player" : "companion",
                static_cast<unsigned>(state.Hint),
                static_cast<unsigned>(previousHint),
                GetLedgeOutcomeName(preview.Outcome),
                GetLedgeOutcomeName(previousPreview.Outcome),
                request == LedgeOutcome::Clear ? "completed" : GetLedgeOutcomeName(request),
                player.FeetWorld.X,
                player.FeetWorld.Y,
                player.FeetWorld.Z,
                targetWorld.X,
                targetWorld.Y,
                targetWorld.Z);
    std::fflush(stdout);
}

enum class Action : input::ActionId
{
    Forward,
    Right,
    Interact,
    Reset,
    Release,
    Crouch,
    SelectWidow,
    SelectTechnician,
    ConfirmHandoff,
    DeclineHandoff,
    RepeatCompanion,
    DemonstrateHandoff,
    Overnight,
    WarmRecover,
    ContinueLoad,
    NextReportPage,
    HoldGroup,
    Regroup,
    ToggleLedgePreview,
};

constexpr input::Binding BINDINGS[]{
    { .Action = static_cast<input::ActionId>(Action::WarmRecover), .PhysicalKey = input::Key::KeyB },
    { .Action = static_cast<input::ActionId>(Action::ContinueLoad), .PhysicalKey = input::Key::KeyV },
    { .Action = static_cast<input::ActionId>(Action::NextReportPage), .PhysicalKey = input::Key::Tab },
    { .Action = static_cast<input::ActionId>(Action::Overnight), .PhysicalKey = input::Key::KeyN },
    { .Action = static_cast<input::ActionId>(Action::HoldGroup), .PhysicalKey = input::Key::KeyX },
    { .Action = static_cast<input::ActionId>(Action::Regroup), .PhysicalKey = input::Key::KeyH },
    { .Action = static_cast<input::ActionId>(Action::ToggleLedgePreview), .PhysicalKey = input::Key::KeyP },
    {
        .Action = static_cast<input::ActionId>(Action::Forward),
        .Kind = input::ActionKind::Axis1D,
        .PhysicalKey = input::Key::KeyW,
    },
    {
        .Action = static_cast<input::ActionId>(Action::Forward),
        .Kind = input::ActionKind::Axis1D,
        .Direction = input::AxisDirection::Negative,
        .PhysicalKey = input::Key::KeyS,
    },
    {
        .Action = static_cast<input::ActionId>(Action::Right),
        .Kind = input::ActionKind::Axis1D,
        .PhysicalKey = input::Key::KeyD,
    },
    {
        .Action = static_cast<input::ActionId>(Action::Right),
        .Kind = input::ActionKind::Axis1D,
        .Direction = input::AxisDirection::Negative,
        .PhysicalKey = input::Key::KeyA,
    },
    { .Action = static_cast<input::ActionId>(Action::Interact), .PhysicalKey = input::Key::KeyE },
    { .Action = static_cast<input::ActionId>(Action::Reset), .PhysicalKey = input::Key::KeyR },
    { .Action = static_cast<input::ActionId>(Action::Release), .PhysicalKey = input::Key::Escape },
    { .Action = static_cast<input::ActionId>(Action::Crouch), .PhysicalKey = input::Key::KeyC },
    { .Action = static_cast<input::ActionId>(Action::SelectWidow), .PhysicalKey = input::Key::Digit1 },
    { .Action = static_cast<input::ActionId>(Action::SelectTechnician), .PhysicalKey = input::Key::Digit2 },
    { .Action = static_cast<input::ActionId>(Action::ConfirmHandoff), .PhysicalKey = input::Key::KeyF },
    { .Action = static_cast<input::ActionId>(Action::DeclineHandoff), .PhysicalKey = input::Key::KeyQ },
    { .Action = static_cast<input::ActionId>(Action::RepeatCompanion), .PhysicalKey = input::Key::KeyT },
    { .Action = static_cast<input::ActionId>(Action::DemonstrateHandoff), .PhysicalKey = input::Key::KeyG },
};

class CocoaInput final
{
public:
    ~CocoaInput()
    {
        releasePointer();
        if (mMonitorOrNull != nil)
        {
            [NSEvent removeMonitor:mMonitorOrNull];
        }
        if (mWindowOrNull != nullptr)
        {
            mWindowOrNull->DetachKeyboardSink();
        }
    }

    [[nodiscard]] bool Attach(platform::WindowBase& inoutWindow) noexcept
    {
        if (mKeyboard.IsValid() == false || mKeyboard.ReplaceBindings({BINDINGS}) != input::BindingStatus::Ok)
        {
            return false;
        }
        const platform::NativeWindowInfo native = inoutWindow.GetNativeWindowInfo();
        if (native.System != platform::WindowSystem::Cocoa || native.CocoaWindow == nullptr)
        {
            return false;
        }
        mWindowOrNull = &inoutWindow;
        mNativeOrNull = (__bridge NSWindow*)native.CocoaWindow;
        mNativeOrNull.acceptsMouseMovedEvents = YES;
        inoutWindow.AttachKeyboardSink({ .OnRecord = Record, .OnReset = Reset, .UserData = this });

        // The pinned SDK owns the window and keyboard. Its native window has no relative pointer
        // API, so the game attaches an AppKit monitor scoped to that window.
        constexpr NSEventMask POINTER_EVENTS = NSEventMaskLeftMouseDown | NSEventMaskMouseMoved |
                                               NSEventMaskLeftMouseDragged | NSEventMaskRightMouseDragged |
                                               NSEventMaskOtherMouseDragged;
        mMonitorOrNull = [NSEvent
            addLocalMonitorForEventsMatchingMask:POINTER_EVENTS
                                         handler:^NSEvent*(NSEvent* event) {
                                           if (event.window == mNativeOrNull && mNativeOrNull.isKeyWindow == YES &&
                                               mNativeOrNull.isMainWindow == YES)
                                           {
                                               if (event.type == NSEventTypeLeftMouseDown)
                                               {
                                                   capturePointer();
                                               }
                                               else if (mPointer == PointerState::Captured)
                                               {
                                                   mDelta.X += static_cast<float32>(event.deltaX);
                                                   mDelta.Y += static_cast<float32>(event.deltaY);
                                               }
                                           }
                                           return event;
                                         }];
        return mMonitorOrNull != nil;
    }

    void RefreshFocus() noexcept
    {
        if (mNativeOrNull.isKeyWindow == NO || NSApp.isActive == NO)
        {
            releasePointer();
        }
    }

    [[nodiscard]] PointerState GetPointerState() const noexcept
    {
        return mPointer;
    }

    [[nodiscard]] bool ShouldToggleLedgePreview() const noexcept
    {
        return mPointer == PointerState::Captured && getAction(Action::ToggleLedgePreview).Pressed == true;
    }

    [[nodiscard]] std::optional<PlayableProfile> GetProfileSelection() const noexcept
    {
        if (mPointer == PointerState::Captured)
        {
            if (getAction(Action::SelectWidow).Pressed == true)
            {
                return PlayableProfile::Widow;
            }
            if (getAction(Action::SelectTechnician).Pressed == true)
            {
                return PlayableProfile::Technician;
            }
        }
        return std::nullopt;
    }

    [[nodiscard]] BagExchangeAction GetBagExchangeAction() const noexcept
    {
        if (mPointer != PointerState::Captured)
        {
            return BagExchangeAction::None;
        }
        // When commands coincide, favor the actions that preserve the current holder.
        if (getAction(Action::DeclineHandoff).Pressed == true)
        {
            return BagExchangeAction::Decline;
        }
        if (getAction(Action::RepeatCompanion).Pressed == true)
        {
            return BagExchangeAction::Repeat;
        }
        if (getAction(Action::DemonstrateHandoff).Pressed == true)
        {
            return BagExchangeAction::Demonstrate;
        }
        return getAction(Action::ConfirmHandoff).Pressed == true ? BagExchangeAction::Confirm : BagExchangeAction::None;
    }

    [[nodiscard]] bool Consume(uint64 step, Controls& outControls) noexcept
    {
        outControls = {};
        if (mKeyboard.ConsumeStep(step) != input::StepStatus::Ok)
        {
            return false;
        }
        if (mPointer != PointerState::Captured)
        {
            return true;
        }
        if (getAction(Action::Release).Pressed == true)
        {
            releasePointer();
            // Cancel held actions on explicit release as well as on window focus loss.
            mKeyboard.RequestReset(input::ResetReason::ExplicitLive, { .Focused = true });
            return true;
        }
        outControls =
        {
            .LookDelta = mDelta,
            .Forward = getAction(Action::Forward).Value,
            .Right = getAction(Action::Right).Value,
            .shouldInteract = getAction(Action::Interact).Pressed,
            .shouldReset = getAction(Action::Reset).Pressed,
            .shouldToggleCrouch = getAction(Action::Crouch).Pressed,
            .shouldRestOvernight = getAction(Action::Overnight).Pressed,
            .shouldWarmRecover = getAction(Action::WarmRecover).Pressed,
            .shouldContinueLoad = getAction(Action::ContinueLoad).Pressed,
            .shouldNextReportPage = getAction(Action::NextReportPage).Pressed,
            .shouldHoldGroup = getAction(Action::HoldGroup).Pressed,
            .shouldRegroup = getAction(Action::Regroup).Pressed,
        };
        mDelta = {};
        return true;
    }

private:
    static void Record(void* context, const input::KeyboardRecord& record) noexcept
    {
        (void)static_cast<CocoaInput*>(context)->mKeyboard.Ingest(record);
    }

    static void Reset(void* context, input::ResetReason reason, const input::FocusBaseline& baseline) noexcept
    {
        CocoaInput& bridge = *static_cast<CocoaInput*>(context);
        bridge.mKeyboard.RequestReset(reason, baseline);
        if (baseline.Focused == false)
        {
            bridge.releasePointer();
        }
    }

    [[nodiscard]] input::ActionState getAction(Action action) const noexcept
    {
        input::ActionState result;
        (void)mKeyboard.GetAction(static_cast<input::ActionId>(action), result);
        return result;
    }

    void capturePointer() noexcept
    {
        if (mPointer == PointerState::Captured)
        {
            return;
        }
        mDelta = {};
        const CGError error = CGAssociateMouseAndMouseCursorPosition(false);
        if (error != kCGErrorSuccess)
        {
            mPointer = PointerState::Failed;
            std::fprintf(stderr, "AppKit mouse capture failed (%d). Click the game window to retry.\n", error);
            return;
        }
        [NSCursor hide];
        mPointer = PointerState::Captured;
    }

    void releasePointer() noexcept
    {
        if (mPointer == PointerState::Captured)
        {
            (void)CGAssociateMouseAndMouseCursorPosition(true);
            [NSCursor unhide];
        }
        mDelta = {};
        mPointer = PointerState::Free;
    }

    input::InputSystem mKeyboard;
    platform::WindowBase* mWindowOrNull = nullptr;
    NSWindow* __weak mNativeOrNull = nil;
    id mMonitorOrNull = nil;
    math::Vector2 mDelta{};
    PointerState mPointer = PointerState::Free;
};

void TraceStep(uint64 step, const Controls& controls, const Player& player) noexcept
{
    const bool hasLooked = controls.LookDelta.X != 0 || controls.LookDelta.Y != 0;
    const bool hasMoved = controls.Forward != 0 || controls.Right != 0;
    if (controls.shouldInteract == true || controls.shouldReset == true ||
        (step % TRACE_STEP_INTERVAL == 0 && hasMoved == true) || hasLooked == true)
    {
        std::printf("tick=%llu feet=(%.3f, %.3f, %.3f) yaw=%.3f pitch=%.3f aimed=%d interact=%d switch=%s\n",
                    static_cast<unsigned long long>(step),
                    player.FeetWorld.X,
                    player.FeetWorld.Y,
                    player.FeetWorld.Z,
                    static_cast<double>(player.Look.Yaw),
                    static_cast<double>(player.Look.Pitch),
                    player.isLookingAtSwitch,
                    controls.shouldInteract,
                    player.isSwitchOn == true ? "on" : "off");
        std::fflush(stdout);
    }
}

[[nodiscard]] bool StartApplication() noexcept
{
    // A Launch Services bundle may already be a regular AppKit app. Let the game
    // own that lifecycle so the pinned Platform attaches to the existing NSApp.
    NSApplication* application = [NSApplication sharedApplication];
    if (application == nil || NSScreen.screens.count == 0 ||
        (application.activationPolicy != NSApplicationActivationPolicyRegular &&
         [application setActivationPolicy:NSApplicationActivationPolicyRegular] == NO))
    {
        return false;
    }
    [application finishLaunching];
    return true;
}

void InstallQuitMenu(const platform::NativeWindowInfo& native) noexcept
{
    NSMenu* bar = [[NSMenu alloc] initWithTitle:@"Dolomites Survival"];
    NSMenuItem* applicationItem = [[NSMenuItem alloc] initWithTitle:@"Dolomites Survival"
                                                             action:nullptr
                                                      keyEquivalent:@""];
    NSMenu* menu = [[NSMenu alloc] initWithTitle:@"Dolomites Survival"];
    NSMenuItem* quit = [[NSMenuItem alloc] initWithTitle:@"Quit Dolomites Survival"
                                                  action:@selector(performClose:)
                                           keyEquivalent:@"q"];
    quit.target = (__bridge NSWindow*)native.CocoaWindow;
    [menu addItem:quit];
    applicationItem.submenu = menu;
    [bar addItem:applicationItem];
    NSApp.mainMenu = bar;
}

int Run(Level level, bool shouldTrace, bool shouldTracePlaytest, bool shouldShowLedgePreview) noexcept
{
    Room room;
    const bool isTrail = level == Level::Trail;
    // Editor Run sets the project directory as the working directory. Finder launches the bundled copy.
    NSString* assetRootOrNull = nil;
    if (isTrail == true)
    {
        assetRootOrNull = [NSFileManager.defaultManager fileExistsAtPath:@"ludus.project.json"]
                              ? NSFileManager.defaultManager.currentDirectoryPath
                              : NSBundle.mainBundle.resourcePath;
    }
    if (room.Initialize(level, assetRootOrNull.fileSystemRepresentation) == false)
    {
        std::fprintf(stderr, "Could not cook the room collision geometry.\n");
        return 1;
    }
    platform::WindowManager manager;
    ludus::foundation::UniquePtr<platform::Window> window;
    if (StartApplication() == false || manager.Initialize({}) == false)
    {
        std::fprintf(stderr,
                     "Could not initialize Cocoa (screens %lu, activation policy %ld). "
                     "Launch from the logged-in macOS desktop.\n",
                     static_cast<unsigned long>(NSScreen.screens.count),
                     static_cast<long>(NSApp.activationPolicy));
        return 1;
    }
    if (manager.CreateWindow(
            {
                .Name = "Dolomites Survival",
                .Width = WINDOW_WIDTH,
                .Height = WINDOW_HEIGHT,
            },
            window) == false)
    {
        std::fprintf(stderr, "Could not create the Cocoa game window.\n");
        return 1;
    }
    InstallQuitMenu(window->GetNativeWindowInfo());
    CocoaInput inputBridge;
    if (inputBridge.Attach(*window) == false)
    {
        std::fprintf(stderr, "Could not attach the game controls to the Cocoa window.\n");
        return 1;
    }
    NSData* fontOrNull = [NSData dataWithContentsOfFile:@"/System/Library/Fonts/Supplemental/Arial.ttf"];
    if (fontOrNull == nil)
    {
        std::fprintf(stderr, "Could not open macOS Arial.ttf for the in-game HUD.\n");
        return 1;
    }
    Presentation presentation;
    NSData* trailGraphOrNull = nil;
    if (isTrail == true)
    {
        NSURL* urlOrNull = [NSBundle.mainBundle URLForResource:@"trail_raster" withExtension:@"lurgrt"];
        if (urlOrNull != nil)
        {
            trailGraphOrNull = [NSData dataWithContentsOfURL:urlOrNull];
        }
        if (trailGraphOrNull == nil)
        {
            std::fprintf(stderr, "Could not read the bundled trail render graph. Build the game and Run again.\n");
            return 1;
        }
    }
    if (presentation.Initialize(window->GetNativeWindowInfo(),
                                room,
                                {static_cast<const uint8*>(fontOrNull.bytes), fontOrNull.length},
                                {static_cast<const uint8*>(trailGraphOrNull.bytes), trailGraphOrNull.length}) == false)
    {
        return 1;
    }

    Player player;
    Trail trail;
    LedgePreview ledgePreview;
    bool isPreviewDismissed = false;
    std::optional<PlaytestRecord> previousPlaytestRecord;
    if (isTrail == true)
    {
        trail.Reset(room, player);
        const math::Vector3d frontWorld = room.GetLedge().GetFrontWorld();
        std::printf("Trail World %s/authoring/trail.world.json. Assisted ledge front at (%.3f, %.3f, %.3f).\n",
                    assetRootOrNull.fileSystemRepresentation,
                    frontWorld.X,
                    frontWorld.Y,
                    frontWorld.Z);
        constexpr usize INDICES_PER_TRIANGLE = 3;
        const IndexedLandscape& terrain = room.GetTerrain();
        if (terrain.Indices.IsEmpty() == false)
        {
            usize vertices = terrain.PositionsWorld.GetSize();
            usize indices = terrain.Indices.GetSize();
            for (const TerrainTile& tile : room.GetTerrainTiles())
            {
                vertices += tile.Geometry.PositionsWorld.GetSize();
                indices += tile.Geometry.Indices.GetSize();
            }
            std::printf("Terrain loaded with %zu vertices and %zu triangles. Static Collider %s.\n",
                        vertices,
                        indices / INDICES_PER_TRIANGLE,
                        room.HasTerrainCollider() == true ? "enabled" : "disabled");
        }
        const IndexedLandscape& surroundings = room.GetSurroundings();
        if (surroundings.Indices.IsEmpty() == false)
        {
            std::printf("Lagazuoi surroundings loaded with %zu vertices and %zu indexed scenery triangles.\n",
                        surroundings.PositionsWorld.GetSize(),
                        surroundings.Indices.GetSize() / INDICES_PER_TRIANGLE);
        }
        std::fflush(stdout);
        if (shouldTracePlaytest == true)
        {
            TracePlaytest(0, trail.GetState(), false, previousPlaytestRecord);
        }
    }
    NSSound* gustSoundOrNull = nil;
    if (isTrail == true)
    {
        NSURL* gustUrlOrNull = [NSBundle.mainBundle URLForResource:@"shutter-gust" withExtension:@"wav"];
        if (gustUrlOrNull != nil)
        {
            gustSoundOrNull = [[NSSound alloc] initWithContentsOfURL:gustUrlOrNull byReference:NO];
        }
        if (gustSoundOrNull == nil)
        {
            std::fprintf(stderr, "The shutter gust audio is unavailable. Rebuild the game bundle to restore it.\n");
        }
    }
    ShutterPhase previousShutter = ShutterPhase::Idle;
    uint64 previous = time::NowTicks();
    uint64 step = 0;
    float64 accumulator = 0;
    bool hasPresented = false;
    while (true)
    {
        @autoreleasepool
        {
            if (window->HandleEvent({}) == false)
            {
                return 0;
            }
            inputBridge.RefreshFocus();
            const uint64 now = time::NowTicks();
            const float64 elapsed =
                static_cast<float64>(now - previous) / static_cast<float64>(time::NANOSECONDS_PER_SECOND);
            previous = now;
            accumulator = math::Min(accumulator + elapsed, MAX_CATCH_UP_SECONDS);
            while (accumulator >= TICK_SECONDS)
            {
                Controls controls;
                ++step;
                if (inputBridge.Consume(step, controls) == false)
                {
                    std::fprintf(stderr, "Could not read input.\n");
                    return 1;
                }
                const std::optional<PlayableProfile> profileSelection = inputBridge.GetProfileSelection();
                const BagExchangeAction bagAction = inputBridge.GetBagExchangeAction();
                const TrailHint previousHint = trail.GetState().Hint;
                const LedgePreview previousPreview = ledgePreview;
                if ((isTrail == true ? trail.Step(room, controls, player, profileSelection, bagAction)
                                     : room.Step(controls, player)) == false)
                {
                    std::fprintf(stderr,
                                 "The room simulation failed at tick %llu.\n",
                                 static_cast<unsigned long long>(step));
                    return 1;
                }
                const TrailState& state = trail.GetState();
                // Thanks to Muresan, McIntosh and Hornbæk, "Using Feedforward to Reveal Interaction Possibilities
                // in Virtual Reality" (https://doi.org/10.1145/3603623), for the action and outcome preview.
                // This cue marks the expected footing while keeping the authored World and player pose intact.
                if (isTrail == true && shouldShowLedgePreview == true)
                {
                    ledgePreview = trail.PreviewLedge(room, player);
                    if (ledgePreview.Outcome == LedgeOutcome::None)
                    {
                        isPreviewDismissed = false;
                    }
                    else if (inputBridge.ShouldToggleLedgePreview() == true)
                    {
                        isPreviewDismissed = isPreviewDismissed == false;
                    }
                    if (isPreviewDismissed == true || inputBridge.GetPointerState() != PointerState::Captured ||
                        state.Exchange.Reply != CompanionReply::None || state.GirlExchangeState.Reply != GirlReply::None)
                    {
                        ledgePreview = {};
                    }
                }
                const bool hasShutterChanged = state.Shutter != previousShutter;
                if (hasShutterChanged == true && state.Shutter == ShutterPhase::Gust)
                {
                    [gustSoundOrNull play];
                }
                else if (controls.shouldReset == true)
                {
                    [gustSoundOrNull stop];
                }
                previousShutter = state.Shutter;
                if (isTrail == true && shouldTracePlaytest == true)
                {
                    TracePlaytest(step, state, controls.shouldReset, previousPlaytestRecord);
                    TraceLedge(step, shouldShowLedgePreview, previousHint, previousPreview, trail, ledgePreview, player);
                }
                if (shouldTrace == true)
                {
                    TraceStep(step, controls, player);
                    if (isTrail == true && (controls.shouldInteract == true || controls.shouldReset == true ||
                                            controls.shouldToggleCrouch == true || hasShutterChanged == true ||
                                            profileSelection.has_value() == true ||
                                            bagAction != BagExchangeAction::None || step % TRACE_STEP_INTERVAL == 0))
                    {
                        const char* profileName = state.Profile == PlayableProfile::Widow ? "widow" : "technician";
                        std::printf("trail tick=%llu profile=%s route=%u holder=%u daylight=%u fuel=%u shutter=%u "
                                    "cord=%u hint=%u crouched=%d profile-locked=%d together=%d player-rest=%d "
                                    "companion-rest=%d exchange-action=%u reply=%u pending=%d repeated=%d\n",
                                    static_cast<unsigned long long>(step),
                                    profileName,
                                    static_cast<unsigned>(state.SelectedRoute),
                                    static_cast<unsigned>(state.Holder),
                                    state.Daylight,
                                    state.Fuel,
                                    static_cast<unsigned>(state.Shutter),
                                    static_cast<unsigned>(state.Cord),
                                    static_cast<unsigned>(state.Hint),
                                    player.isCrouched,
                                    state.hasLeftRefuge,
                                    state.hasArrivedTogether,
                                    state.DoesPlayerNeedRest(),
                                    state.DoesCompanionNeedRest(),
                                    static_cast<unsigned>(bagAction),
                                    static_cast<unsigned>(state.Exchange.Reply),
                                    state.Exchange.hasPendingHandoff,
                                    state.Exchange.isRepeating);
                        std::fflush(stdout);
                    }
                }
                accumulator -= TICK_SECONDS;
            }
            const platform::NativeWindowInfo native = window->GetNativeWindowInfo();
            const FrameResult frame = presentation.Draw(player,
                                                        isTrail == true ? &trail.GetState() : nullptr,
                                                        ledgePreview,
                                                        inputBridge.GetPointerState(),
                                                        native.Width,
                                                        native.Height);
            if (frame == FrameResult::Failed)
            {
                std::fprintf(stderr, "Could not present the room.\n");
                return 1;
            }
            if (frame == FrameResult::Presented && hasPresented == false)
            {
                hasPresented = true;
                std::printf("Dolomites Survival presented its first native Metal frame.\n");
                std::fflush(stdout);
            }
            std::this_thread::sleep_for(IDLE_WAIT);
        }
    }
}
} // namespace
} // namespace dolomites

int main(int argc, const char* argv[])
{
    bool shouldTrace = false;
    bool shouldTracePlaytest = false;
    bool shouldShowLedgePreview = false;
    dolomites::Level level = dolomites::Level::Trail;
    for (int index = 1; index < argc; ++index)
    {
        const std::string_view argument(argv[index]);
        if (argument == "--trace-input")
        {
            shouldTrace = true;
        }
        else if (argument == "--trace-playtest")
        {
            shouldTracePlaytest = true;
        }
        else if (argument == "--test-room")
        {
            level = dolomites::Level::TestRoom;
        }
        else if (argument == "--ledge-preview")
        {
            shouldShowLedgePreview = true;
        }
        else
        {
            std::fprintf(stderr,
                         "Usage: Dolomites_Survival [--test-room] [--trace-input] [--trace-playtest] [--ledge-preview]\n");
            return 2;
        }
    }
    @autoreleasepool
    {
        return dolomites::Run(level, shouldTrace, shouldTracePlaytest, shouldShowLedgePreview);
    }
}
