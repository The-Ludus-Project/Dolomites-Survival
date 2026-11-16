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

## Edit the Lagazuoi trail

1. Open the project in Ludus Editor, then double-click **Worlds → trail** in Project Explorer.
2. Search for **Assisted ledge** and select it. In Properties, edit **Position Z** in the scene instance section. Try moving it from −6.1 m to −5.5 m.
3. Apply the edit, save the World, and click **Run**. With the bag still in hand, walk into the timber riser on the orange trail. It should stop you 0.6 m earlier. Hand the bag to the companion to try the assisted step at the moved ledge.

The viewport and game use the placements from [the saved World](authoring/trail.world.json) and the same cooked assets. The standalone app bundles a copy for launches outside the project. `trail.runtime.json` binds the special game roles to stable World entity IDs. The game owns route and companion logic, with the short route’s step and companion climb following the authored ledge.

The World’s Earth Sun, Moon and Atmosphere use the Rifugio Lagazuoi terrace at 46.52775° N, 12.00897° E and 2,752 m. The starting instant is February 12, 2026 at 10:00 local time in Europe/Rome. The editor uses that physical lighting. The standalone game uses baked landscape color and a fixed clear sky. [Lagazuoi terrace survey](https://www.visitdolomites.com/wp-content/uploads/2018/05/PPA_Monte_Lagazuoi_nuova_EN.pdf)

Select **Lagazuoi terrain** in the World to find the imported 61 × 61 heightmap. The 16-bit source image uses a 150 m × 150 m local size, 0 m base elevation and 121.25 m relief. Both axis flips and **Carve rivers** are off. The World scales all axes by four for a 600 m × 600 m footprint with 485 m of relief. The height reference places the DEM surface below the refuge deck. The two authored trail decks support the player along the routes, and the heightmap’s **Static Collider** supplies ground beyond the decks. [Terrain source and attribution](assets/terrain/Lagazuoi%20terrain.md)

**Lagazuoi surroundings** is a cooked scene instance with an 18 × 18 km footprint. Its opening follows the heightmap perimeter at unit scale, with matching edge positions and normals. The game samples a shared winter albedo across the join. The editor uses its generated surface on the editable heightmap, which the surrounding albedo blends into. The cooked scene includes trail-side limestone and dry alpine tussocks. Scenery uses separate indexed draws with a 14 km far plane. Walking stops at the edge of the playable heightmap. [Surroundings source and placement](assets/terrain/Lagazuoi%20surroundings.md)

The pinned SDK exposes triangle rendering and collision but has no public terrain recipe loader. The game reads the saved version 2 Heightmap and its World transform, then shares the generated triangles between drawing and ground collision. The game reports unsupported procedural terrain, sculpting and river carving at launch.

## Controls and walkthrough

- Click the game window to capture the pointer. Use the mouse to look, **WASD** to move, and **C** to crouch or stand. The low shelf inside the refuge is a place to try standing clearance.
- Follow the companion outside. Aim at him and press **E** to hand him the bag or take it back while the route is undecided.
- The orange trail on the left has a ledge. With a free hand, press **E** at the ledge to step up. Completing the short trail costs one daylight unit.
- The blue trail on the right accepts either bag holder. Completing it costs two daylight units.
- Enter the hut and wait for the companion. The arrival panel shows the route, remaining daylight, and whether he needs a rest from carrying the bag.
- Press **R** to restart with three daylight units and the bag back in the widow’s hands. **Esc** releases the pointer. **Cmd+Q** closes the game.

The initial daylight and fixed leg costs live in `DAYLIGHT_RULES` in `src/trail.h`. Companion route waypoints and route checkpoints live in `src/trail_layout.h`.

## Verification

`ctest --preset ludus-local-macos-clang-development --output-on-failure` runs the Milestone 0 room tests, the Milestone 1 trail tests, and a World-edit regression. The regression moves the ledge in a temporary World and measures both the drawn riser and the player's collision stop. The trail tests check heightmap dimensions, landing and walking on the imported slope, all 240 perimeter vertices, render-only surroundings, crouch clearance, bag transfer in both directions, step eligibility, both routes, both bag holders on the long route, a single daylight charge per leg, waiting for the companion and restarting.

In the native macOS Metal playtest, the short route finished with two daylight units and the companion needing a rest. The long route with the widow carrying the bag finished with one daylight unit and the companion ready to help. The game showed the free-hand prompt when attempting the short ledge with the bag. Restart restored the refuge, bag holder and daylight.

## Pinned SDK integration

- [Ludus #1622](https://github.com/The-Ludus-Project/Ludus/issues/1622) tracks reusable crouch and assisted step-up. This game uses a local adapter on the pinned SDK. The game owns bag eligibility and route commitment. The controller checks standing clearance, the traverse path and the landing and reports the outcome.
- Native relative mouse capture is tracked in [Ludus #1603](https://github.com/The-Ludus-Project/Ludus/issues/1603). The game collects Cocoa deltas and releases capture on Escape or focus loss. It passes look deltas to `GameplayCamera` and leaves keyboard processing with Ludus `Input`.
- In a minimal app bundle that calls `WindowManager::Initialize({})` before creating `NSApplication`, the pin returned false after Launch Services started it with two displays and a regular activation policy. The game initializes AppKit first, then attaches the SDK windowing layer.
- A project that calls only `ludus_compile_renderer_shaders` can miss Slang during `project repair` at this pin. The CMake file documents the underlying `ludus_compile_shader` dependency so the pinned scanner provisions Slang.
