# Dolomites Survival

Milestone 0 is a standalone first-person room for Apple silicon macOS. The room has a marked ramp, a solid obstacle and an operable switch. The room geometry, controller and interaction state live in the game. The installed Ludus SDK supplies the window, keyboard actions, camera math, collision queries, Metal renderer and text overlays.

## Build and launch

Use the **0.1.0 arm64 macOS Development SDK** at source revision `cbd847a7cf90e3301be169186d75d43cba7572ec`, built with Clang 23.1.3. CMake checks the revision and profile during configuration. Set `LUDUS_TOOLS` to a prepared Ludus tooling checkout and `LUDUS_SDK_PREFIX` to the matching installed SDK. Run these commands from the game checkout.

```sh
"$LUDUS_TOOLS/scripts/ludus" project repair . --tools "$LUDUS_TOOLS" --sdk "$LUDUS_SDK_PREFIX"
"$LUDUS_TOOLS/scripts/ludus" project check . --tools "$LUDUS_TOOLS" --sdk "$LUDUS_SDK_PREFIX"
"$LUDUS_TOOLS/scripts/ludus" project build .
open "out/build/macos-clang-development/Dolomites_Survival.app"
```

Repair writes the local SDK selection and the `ludus-local-macos-clang-development` preset. From a logged-in macOS Terminal, the bundle executable accepts `--trace-input` to log player pose and switch events.

```sh
out/build/macos-clang-development/Dolomites_Survival.app/Contents/MacOS/Dolomites_Survival --trace-input
```

## Controls and walkthrough

- Click the room to capture the pointer. Move the mouse to look and use **WASD** to walk or strafe.
- Hold **W** from spawn to test the freestanding obstacle.
- Press **R** to reset the room. Strafe left into the marked lane, walk up the ramp and look at the amber panel. When the prompt appears, press **E**. The panel turns green and the HUD reads **Switch ON**.
- Press **Esc** to release the pointer or **Cmd+Q** to close the game.

## Verification

- Setup, build and the `dolomites_room` CTest passed against the pinned SDK. The test covers initial out-of-range use, a stationary stop at the freestanding obstacle under sustained forward input, ramp height, in-range use, aim rejection and reset.
- In the launched Cocoa/Metal game on macOS 26.6, the trace recorded changing yaw and pitch, movement from spawn up the ramp to the 1.30 m landing, and continued forward movement stopping at the rear wall at Z = −7.738 m. Using the switch produced a green panel and **Switch ON** in the presented game window.

## Pinned SDK integration

- Native relative mouse capture is tracked in [Ludus #1603](https://github.com/The-Ludus-Project/Ludus/issues/1603). The game collects Cocoa deltas and releases capture on Escape or focus loss. It passes look deltas to `GameplayCamera` and leaves keyboard processing with Ludus `Input`.
- In a minimal app bundle that calls `WindowManager::Initialize({})` before creating `NSApplication`, the pin returned false after Launch Services started it with two displays and a regular activation policy. The game initializes AppKit first, then attaches the SDK windowing layer.
- A project that calls only `ludus_compile_renderer_shaders` can miss Slang during `project repair` at this pin. The CMake file documents the underlying `ludus_compile_shader` dependency so the pinned scanner provisions Slang.
