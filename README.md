# Dolomites Survival

Dolomites Survival is a standalone first-person prototype for Apple silicon macOS. Milestone 1 starts in the refuge, follows one of two trails to the maintenance hut, and tests how handing off the bag changes traversal and arrival. The installed Ludus SDK supplies the window, keyboard actions, camera math, collision queries, Metal renderer and text overlays.

## Build and launch

Use the **0.1.0 arm64 macOS Development SDK** at source revision `cbd847a7cf90e3301be169186d75d43cba7572ec`, built with Clang 23.1.3. CMake checks the revision and profile during configuration. Set `LUDUS_TOOLS` to a prepared Ludus tooling checkout and `LUDUS_SDK_PREFIX` to the matching installed SDK. Run these commands from the game checkout.

```sh
"$LUDUS_TOOLS/scripts/ludus" project repair . --tools "$LUDUS_TOOLS" --sdk "$LUDUS_SDK_PREFIX"
"$LUDUS_TOOLS/scripts/ludus" project check . --tools "$LUDUS_TOOLS" --sdk "$LUDUS_SDK_PREFIX"
"$LUDUS_TOOLS/scripts/ludus" project build .
open "out/build/macos-clang-development/Dolomites_Survival.app"
```

Repair writes the local SDK selection and the `ludus-local-macos-clang-development` preset. From a logged-in macOS Terminal, use `--trace-input` to log pose and traversal state. The original Milestone 0 collision room is available with `--test-room`.

```sh
out/build/macos-clang-development/Dolomites_Survival.app/Contents/MacOS/Dolomites_Survival --trace-input
out/build/macos-clang-development/Dolomites_Survival.app/Contents/MacOS/Dolomites_Survival --test-room
```

In Ludus Editor, **Run** launches the configured macOS target. The World tab opens authored World documents. This prototype builds its render and collision geometry in C++ at startup. The editor-to-runtime World preparation and Play workflow are tracked in [Ludus #1602](https://github.com/The-Ludus-Project/Ludus/issues/1602) and [Ludus #1605](https://github.com/The-Ludus-Project/Ludus/issues/1605).

## Controls and walkthrough

- Click the game window to capture the pointer. Use the mouse to look, **WASD** to move, and **C** to crouch or stand. The low shelf inside the refuge is a place to try standing clearance.
- Follow the companion outside. Aim at him and press **E** to hand him the bag or take it back while the route is undecided.
- The orange trail on the left has a ledge. With a free hand, press **E** at the ledge to step up. Completing the short trail costs one daylight unit.
- The blue trail on the right accepts either bag holder. Completing it costs two daylight units.
- Enter the hut and wait for the companion. The arrival panel shows the route, remaining daylight, and whether he needs a rest from carrying the bag.
- Press **R** to restart with three daylight units and the bag back in the widow’s hands. **Esc** releases the pointer. **Cmd+Q** closes the game.

The initial daylight and fixed leg costs live in `DAYLIGHT_RULES` in `src/trail.h`. The trail geometry and companion waypoints live in `src/trail_map.cpp` and `src/trail_layout.h`.

## Verification

`ctest --preset ludus-local-macos-clang-development --output-on-failure` runs the Milestone 0 room tests and the Milestone 1 trail tests. The trail tests cover crouch clearance, bag transfer in both directions, step eligibility, both routes, both bag holders on the long route, a single daylight charge per leg, waiting for the companion and restarting.

In the native macOS Metal playtest, the short route finished with two daylight units and the companion needing a rest. The long route with the widow carrying the bag finished with one daylight unit and the companion ready to help. The game showed the free-hand prompt when attempting the short ledge with the bag. Restart restored the refuge, bag holder and daylight.

## Pinned SDK integration

- [Ludus #1622](https://github.com/The-Ludus-Project/Ludus/issues/1622) tracks reusable crouch and assisted step-up. This game uses a local adapter on the pinned SDK. The game owns bag eligibility and route commitment. The controller checks standing clearance, the traverse path and the landing and reports the outcome.
- Native relative mouse capture is tracked in [Ludus #1603](https://github.com/The-Ludus-Project/Ludus/issues/1603). The game collects Cocoa deltas and releases capture on Escape or focus loss. It passes look deltas to `GameplayCamera` and leaves keyboard processing with Ludus `Input`.
- In a minimal app bundle that calls `WindowManager::Initialize({})` before creating `NSApplication`, the pin returned false after Launch Services started it with two displays and a regular activation policy. The game initializes AppKit first, then attaches the SDK windowing layer.
- A project that calls only `ludus_compile_renderer_shaders` can miss Slang during `project repair` at this pin. The CMake file documents the underlying `ludus_compile_shader` dependency so the pinned scanner provisions Slang.
