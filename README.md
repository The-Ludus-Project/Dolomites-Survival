# Dolomites Survival

Dolomites Survival is a standalone first-person prototype for Apple silicon macOS. The prototype starts with a shutter encounter in the refuge, then follows one of two trails to the maintenance hut and continues to an editable lower shelter. The shutter outcome determines the fuel carried into the hut. The Irish widow and the Ghanaian technician face different tradeoffs when carrying the bag on the short route. The installed Ludus SDK supplies the window, keyboard actions, camera math, collision queries, Metal renderer and text overlays.

## Build and launch

Use the **0.1.0 arm64 macOS Development SDK** at the source revision in `config/ludus-tools-revision.txt` (currently `3cbedee9f958b737bed0251b10203767d2833bad`), built with Clang 23.1.3. CMake checks the revision and profile during configuration; moving the pin (the Editor's **Move CI pin**, or `ludus project ci pin`) moves that check too. Set `LUDUS_TOOLS` to a prepared Ludus tooling checkout and `LUDUS_SDK_PREFIX` to the matching installed SDK. Run these commands from the game checkout.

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

The viewport and game use the placements from [the saved World](authoring/trail.world.json) and the same cooked assets. The standalone app bundles a copy for launches outside the project. `trail.runtime.json` binds the special game roles to stable World entity IDs. The game owns route, companion and shutter logic. The short route’s step and companion climb follow the authored ledge. The shutter and spare repair cord have their own World placements. Keep the shutter aligned with the window opening when editing the refuge.

The World’s Earth Sun, Moon and Atmosphere use the Rifugio Lagazuoi terrace at 46.52775° N, 12.00897° E and 2,752 m. The starting instant is February 12, 2026 at 10:00 local time in Europe/Rome. Select **Sun**, change the Earth observer date or time in Properties, save the World, then click **Run**. The game resolves the Atmosphere’s linked Sun and Moon from the saved World and uses the SDK’s clustered deferred raster graph for the sky and surface lighting. The game camera uses a fixed daylight exposure. The HUD’s **Daylight** count is the route budget. [Lagazuoi terrace survey](https://www.visitdolomites.com/wp-content/uploads/2018/05/PPA_Monte_Lagazuoi_nuova_EN.pdf)

Select **Lagazuoi terrain** in the World to find the imported 61 × 61 heightmap. The 16-bit source image uses a 150 m × 150 m local size, 0 m base elevation and 121.25 m relief. Both axis flips and **Carve rivers** are off. The World scales all axes by four for a 600 m × 600 m footprint with 485 m of relief. The height reference places the DEM surface below the refuge deck. The two authored trail decks support the player along the routes, and the heightmap’s **Static Collider** supplies ground beyond the decks. [Terrain source and attribution](assets/terrain/Lagazuoi%20terrain.md)

**Lagazuoi surroundings** is a cooked scene instance with an 18 × 18 km footprint. Its opening follows the heightmap perimeter at unit scale, with matching edge positions and normals. The game samples a shared winter albedo across the join. The editor uses its generated surface on the editable heightmap, which the surrounding albedo blends into. The cooked scene includes 1,500 winter valley trees and sparse trail-side limestone, dry grass and low cushions. The summit stays treeless and both legs have protected walking corridors. Scenery uses separate indexed draws with a 14 km far plane. Walking stops at the edge of the playable heightmap. [Surroundings source, placement, matching editor/Run views and frame costs](assets/terrain/Lagazuoi%20surroundings.md)

The pinned SDK exposes triangle rendering and collision but has no public terrain recipe loader. The game reads the saved version 2 Heightmap and its World transform, then shares the generated triangles between drawing and ground collision. The game reports unsupported procedural terrain, sculpting and river carving at launch.

## Controls and walkthrough

- Click the game window to capture the pointer. Use the mouse to look, **WASD** to move, and **C** to crouch or stand. The low shelf inside the refuge is a place to try standing clearance.
- In the refuge, press **1** for the Irish widow or **2** for the Ghanaian technician. The profile locks when you leave the refuge.
- Take the spare repair cord from the shelf on the left with **E**. Approach the wooden shutter beside the door. A wind gust, swinging panel and draft mark the brace window.
- Aim at the shutter and press **E** to brace it. You can still look around. Press **E** to ask the companion to take over, then aim back at the shutter and press **E** to tie it shut. Repair uses the cord and preserves both fuel units. Let the gust expire, walk out the refuge door, or step away while bracing to spend one fuel warming up before departure.
- Follow the companion outside. Aim at him and press **E** to offer the bag or ask for it back. While the exchange is open, **F** confirms the transfer, **Q** declines, **T** repeats the line and gesture, and **G** demonstrates the exchange. You can look around and take time to decide. Walking out of reach dismisses the offer.
- The orange trail on the left has a ledge. Press **E** there to step up. The technician can keep the supply bag and will need a rest at the hut if he climbs while carrying it. The widow needs to hand the urn bag to the companion to make the climb. Completing the short trail costs one daylight unit.
- The blue trail on the right accepts either bag holder. Completing it costs two daylight units.
- Enter the hut and wait for the companion. The arrival panel shows the profile, route, bag holder, remaining daylight and fuel, and who needs a rest.
- Press **R** to keep the selected profile, reopen profile selection, and restart with the bag in the player’s hands, two fuel and three daylight units. The cord and shutter return to their opening states. **Esc** releases the pointer. **Cmd+Q** closes the game.

The initial daylight and fixed first-leg costs live in `DAYLIGHT_RULES` in `src/resource_rules.h`. Companion route waypoints and route checkpoints live in `src/trail_layout.h`. The `profiles` section of [trail.runtime.json](authoring/trail.runtime.json) sets loaded-step eligibility and the RGB color of each bag. Both profiles use the same controls, ledge collision and confirmed handoff in either direction.

## Continue from the maintenance hut

The local girl has a distinct World spawn and visible placeholder body. She takes the signed bypass around the first ledge and regroups with the adults. The first hut records the accepted route, profile, bag holder, shutter and cord outcome, fuel, daylight, and adult fatigue once all three arrive.

At the hut, look at the girl and press **E** to hear her landmark cue. **F** confirms that her diamond matches the hut map; **Q** leaves the marked line unverified. Press **1** for that line or **2** for the signed service path. **F** confirms the displayed departure and **Q** cancels it. The marked line costs one daylight and the service path costs two. A tired adult adds one reserved daylight for the mandatory alcove pause. The preview includes that cost and rejects a route the group cannot afford. **B** previews warm recovery, **V** previews continuing with the current load, and **N** previews cold overnight rest. **F** confirms the preview and **Q** cancels it. Warm recovery costs one fuel and one daylight and clears adult fatigue. Continuing keeps that fatigue and its reserved pause. Overnight advances the day, restores three daylight, keeps fuel and clears adult fatigue. Each accepted shelter choice is recorded once. Confirming a route directly also confirms continuing with the displayed current load and pause cost.

Departure keeps the accepted first-leg state. At the alcove, **E** spends the reserved fatigue pause once. The remaining route cost is paid only when all three reach the lower shelter. The HUD shows actual daylight, reserved daylight, fuel, day, and completed-leg count. **R** restarts the whole chapter with the selected profile, all three actors at their original spawns, one bag, and an empty ledger.

The two onward routes, map, departure, alcove, regroup, arrival marker and girl spawn use stable IDs in [trail.runtime.json](authoring/trail.runtime.json). Move their entities in the World and save before Run. **Lower shelter · arrival marker** drives the visible marker and three-person arrival region. **Alcove · editable obstruction** supplies the visible collidable post. Route waypoints share the alcove and regroup entities, so those edits also change the followers' targets. Keep the routes and arrival inside the authored foundation and keep a clear passage through both hut doorways.

The chapter foundation is tracked in [#22](https://github.com/The-Ludus-Project/Dolomites-Survival/issues/22). The girl supplies the map check through her landmark conversation. [#23](https://github.com/The-Ludus-Project/Dolomites-Survival/issues/23) adds the girl's landmark conversation, rest cues and independent collision-aware following. [#24](https://github.com/The-Ludus-Project/Dolomites-Survival/issues/24) adds confirmed warm/overnight recovery, lower-shelter choices and the full chapter outcome report. The current ledger is run-local; quitting and resuming from a persistent save is outside this card.

## Recover and finish the chapter

At the maintenance hut, **B**, **V**, and **N** show the resulting fuel, daylight, day and rest condition before **F** commits. **Q** cancels. Repeat (**T**) and demonstrate (**G**) preserve the proposal and all resources. Starting an actor conversation, changing the route, leaving planning reach, waiting/regrouping or resetting invalidates the old recovery confirmation. Zero daylight or an unaffordable departure offers the overnight option in the same HUD.

At the lower shelter, **B** previews heated recovery: spend one fuel only if somebody still needs recovery, with no daylight charge. **N** previews free cold overnight rest: advance one day, restore three daylight and clear all rest needs, even with no fuel. If the girl rested at the alcove, **V** previews finishing without heating; **B** also resolves to that zero-cost finish when everybody is recovered. A tired girl prevents that finish and the HUD offers heating or overnight. **F** confirms the selected final recovery and opens the chapter outcome report.

Use **Tab** to cycle through final resources and condition, immutable leg arrivals with separate route/adult-pause/girl-rest costs, and the accepted shelter decisions with before/after resources and overnight delays. Repeating confirmations cannot spend fuel, daylight or calendar days again. The report and `--trace-input` use the same bounded formatter. **R** clears both accepted and pending choices, both leg records, all reservations and the report, then returns the three actors and player-held bag to the refuge. The chapter still uses a run-local ledger; overnight changes the resource day counter while the saved World's lighting instant stays authored.

## Listen to the girl

Look at the girl and press **E** at the maintenance hut or her alcove rest cue. Her short Italian line appears with an English intent prompt, a pointing gesture, the available choices and the selected adult's response. **T** repeats the line and gesture. **G** demonstrates the same intent. Both preserve fuel, daylight, reserved daylight, the bag holder and accepted chapter history. Looking away keeps a reachable conversation open. Leaving reach, retargeting with E, waiting/regrouping, restarting or changing chapter phase cancels pending confirmations.

At the first hut, **F** verifies her diamond against the saved World map and opens the marked line. Dismissing the exchange keeps the signed service path available. At the alcove, **1** selects rest here and **2** selects recovery at the lower shelter; **F** confirms the shown response. Rest here costs one *unreserved* daylight. When that would consume the arrival budget, the prompt explains the limit and offers recovery at the shelter. Deferring spends nothing and carries her rest need into the arrival record. Her optional rest is separate from the adult's mandatory fatigue pause. The lower-shelter HUD reports whether she recovered or still needs rest; use **B** or **N**, then **F**, to complete recovery there.

**N** previews overnight rest at either shelter while no actor choice is open. **F** is required to accept its day rollover. **G** is presentation only. **X** asks the group to wait and invalidates pending commands and arrivals. **H** resumes their independent cursors toward the next authored regroup point. Collision can stop either follower without completing the other actor's route or teleporting anyone. The companion uses the public collision/step queries on the short path; the girl takes the authored signed bypass on both first-leg choices. These are bounded saved routes, with no navigation-mesh detour or crowd planner.

The matching diamonds and pointing arm are editable World meshes. `chapter.landmark` and `girl_arm_parts` in [trail.runtime.json](authoring/trail.runtime.json) bind their stable identities. `chapter.dialogue` owns the displayed Italian lines and intent prompts; each is one nonempty line of at most 64 UTF-8 bytes. Save and Run to use the edited World and text.

## Verification

For Milestone 4, use the [solo playtest guide](docs/milestone-4-playtest.md) to build the candidate, observe two fresh players, and record what each player understood.

The [Milestone 5 chapter design](docs/milestone-5-design.md) covers the local girl, maintenance-hut recovery, and a second leg to a lower shelter, with carried state and engine adoption requirements.

`ctest --preset ludus-local-macos-clang-development --output-on-failure` runs nine cases covering the Milestone 0 room, trail/shutter/chapter, girl conversations, pending-choice reset, a blocked girl route, and three World-edit regressions. The chapter test moves the arrival marker and alcove post, checks removal of the old arrival region, and measures the collision stop shift. It also reloads bindings without changing the live reservation or first-leg record. The ledge test measures the drawn riser and the player's collision stop after moving it in a temporary World. The lighting test changes the saved Earth observer time and disables the Moon and stars. It checks the Sun and Moon directions, direct illumination, lunar disk and star field supplied to the renderer. The trail tests check heightmap dimensions, landing and walking on the imported slope, all 240 perimeter vertices, render-only surroundings, crouch clearance, bag transfer in both directions, step eligibility, both routes, both bag holders on the long route, a single daylight charge per leg, waiting for the companion and restarting. They also cover profile selection, locked selection on the trail, who needs a rest at the hut, cord use, view movement while bracing, stepping clear, the gust timeout, and a single fuel charge across repeated interactions and arrival.

The Milestone 5 chapter foundation (#22) was verified with the pinned SDK above. Two scripted native control replays went through the editor's actual **Build and Run** action and the game's normal simulation and Metal presentation loop. Each produced a maintenance-hut arrival and a lower-shelter arrival, then restarted the whole chapter.

| Playable profile and first leg | Onward leg | Bag holder | Lower-shelter fuel | Day / daylight | Completed records |
| --- | --- | --- | --- | --- | --- |
| Widow, repaired shutter, short after handoff | Map-checked marked line, fatigue pause | Companion | 2 | 1 / 0 | 2 |
| Technician, skipped shutter, long with bag | Service path after overnight cold rest | Player | 1 | 2 / 1 | 2 |

In the isolated editor fixture, Properties moved the lower-shelter arrival marker from X = 0 to 2.6 m and the alcove post from X = −2.8 to −4.8 m. Apply and asynchronous Save finished before Run. Both native routes then completed at the moved marker. Ordinary movement input against the visible post stopped at X = −5.662 m, compared with −3.662 m before the edit. The regression also confirms that the old arrival point no longer completes the leg. Repeating departure, pause, arrival, and overnight commands preserves single charges and records. Restart restored fuel two, daylight three, the original three spawns and an empty ledger after each different outcome. A separate native inspection used the actual **R** key from the lower shelter and visibly returned to the refuge with the girl and companion, the bag back with the widow, fuel two and daylight three.

The editor's existing Qt accessibility crash required the isolated editor harness. It used the real Properties fields, Apply, Save, and Build and Run actions, with generated replay controls confined to the ignored verification fixture. These are engine/game verification runs; the two first-time human M4 sessions remain deferred. The leg remains an editable greybox. The current recovery choices and final report are described below.

The girl conversations (#23) were verified in two complete native editor Run replays on the same pinned SDK, plus a separate blocked-path Run.

| Playable profile / onward route | Bag | Cue outcome at lower shelter | Fuel | Day / daylight |
| --- | --- | --- | --- | --- |
| Widow / marked line after repaired short route | Companion | Rest deferred; girl still needs recovery | 2 | 1 / 0 |
| Technician / service path after skipped long route and overnight | Player | One spare daylight spent at the alcove; girl recovered | 1 | 2 / 0 |

Both profiles showed the landmark and rest text, intent prompts and pointing gestures in presented Metal frames. Repeating and demonstrating both cues preserved resources, bag ownership, reservations and accepted records, including when a rest response was already selected. The first case rejected an alcove rest that would consume its reserved arrival daylight. The second charged the optional rest once. Four arrivals and two full restarts were presented across the complete runs.

Actual **T** and **G** key presses were also checked in a held native rest conversation: fuel 2, daylight 1, reserved daylight 1, bag with the companion and ledger 1 all stayed unchanged. An unaffordable rest showed its explanation and the lower-shelter alternative. **R** cancelled that pending choice and restored the refuge, one girl, both adults, the player-held bag, fuel 2, daylight 3 and an empty ledger.

The blocked World fixture placed a narrow post on the girl's line. She stopped at X = −4.515 m, Z = −28.438 m while the companion independently reached the safe waiting point. Wait/regroup did not teleport her or complete an arrival, and restart restored the original resources, spawns and empty cue/leg history. The native harness uses the actual editor Build and Run action; generated input recording and replay code stays in the ignored verification fixture. The two first-time human M4 sessions remain deferred.

For the lighting playtest, the native game showed a blue morning sky and cool mountain shadows at 10:00. Changing the Sun’s Earth observer time to 16:45 in Properties, saving, and launching again warmed the mountain faces and changed the sky through the refuge doorway. Both launches used the editor’s Build and Run action through the isolated harness.

Milestone 3 profile comparison in the native macOS Metal game launched by Editor **Run**.

| Profile and route | Bag at the hut | Who needs a rest |
| --- | --- | --- |
| Technician, short with the bag | Technician | Technician |
| Widow, short after handoff | Companion | Companion |
| Widow, long with the bag | Widow | Neither |

With the same **E** input at the ledge, the technician landed at Y = 2.000 m, Z = −6.661 m and the loaded widow stayed at Y = 1.400 m, Z = −5.838 m. The widow reached the same landing after the handoff. Restart kept each selected profile and reopened selection.

In the native fork exchange, **T** replayed the same reply and raised-hand gesture. **G** showed where to pass the bag. Both kept the bag with its current holder, whether that was the widow or the companion. Declining kept the holder too. Confirming transferred the bag in each direction. The offer stayed open past the refuge's nine-second gust window.

The Milestone 2 playtest verified fuel carryover on both routes.

| Shutter outcome | Short route fuel | Long route fuel |
| --- | --- | --- |
| Repaired | 2 | 2 |
| Skipped | 1 | 1 |

The short route used the companion bag handoff and finished with two daylight units. The long route kept the bag with the widow and finished with one daylight unit. Restart restored the cord, shutter and fuel between runs. The shutter test exercised look deltas while bracing. The editor’s Qt accessibility crash required invoking the same Build and Run action from an isolated editor harness.

The recovery chapter (#24) was verified with the same arm64 macOS Development SDK at `cbd847a7cf90e3301be169186d75d43cba7572ec`, Clang 23.1.3. Seven continuous native control replays used the editor's real **Build and Run** action, the normal fixed-step game simulation and Metal presentation. The six design examples and one optional alcove-rest branch produced 14 shelter arrivals, seven finishes, six clean restarts and all 21 report pages. Lower-shelter arrivals had no remaining reservations; both leg records stayed unchanged after final recovery.

| Run | First leg / hut choice / onward route | Lower arrival: day / daylight / fuel | Final recovery | Final: day / daylight / fuel |
| --- | --- | --- | --- | --- |
| 1 | Widow, short repaired, companion bag / warm / marked | 1 / 0 / 1 | Heated | 1 / 0 / 0 |
| 2 | Widow, short skipped, companion bag / continue / marked + adult pause | 1 / 0 / 1 | Heated | 1 / 0 / 0 |
| 3 | Widow, long skipped, player bag / continue / marked | 1 / 0 / 1 | Heated | 1 / 0 / 0 |
| 4 | Technician, short loaded repaired / warm / marked | 1 / 0 / 1 | Heated | 1 / 0 / 0 |
| 5 | Widow, long skipped, player bag / overnight / service | 2 / 1 / 1 | Heated | 2 / 1 / 0 |
| 6 | Technician, long skipped, player bag / warm then overnight / service | 2 / 1 / 0 | Free cold overnight | 3 / 3 / 0 |
| 7 | Widow, long skipped, player bag / overnight / service + girl alcove rest | 2 / 0 / 1 | Finish without heating | 2 / 0 / 1 |

All final outcomes cleared adult fatigue and the girl's rest need. Runs 1–6 carried her need into the lower-shelter arrival; run 7 paid one unreserved daylight at the alcove instead. The tests distinguish route, adult pause and girl rest charges, last-fuel recovery, zero-daylight admission, duplicate confirmations, stale generations/resources, cancellation and reset. The three report pages and trace output use the accepted records and agree with these totals. The nine CTest cases, pinned source formatter, changed-line source policy and Clang analysis pass.

The editor's Qt accessibility crash still requires the isolated harness to invoke its actual **Build and Run** action. Recording and replay hooks stay in an ignored test fixture. The [editor capture](docs/images/m5-recovery-editor.png) shows the loaded saved World and validated assets; Qt's widget capture does not include the native renderer child. The [warm-recovery Run preview](docs/images/m5-warm-preview.png), [zero-fuel overnight preview](docs/images/m5-cold-preview.png) and [final chapter report](docs/images/m5-chapter-report.png) capture the launched Metal game. These runs establish game accounting and presentation; human comprehension evidence is still pending and the two first-time M4 sessions remain deferred. Indoor lighting qualification remains with Ludus #1723/#1724. The physical sky still uses the saved World instant; the recovery day is an action-budget counter.

## Pinned SDK integration

- [Ludus #1622](https://github.com/The-Ludus-Project/Ludus/issues/1622) tracks reusable crouch and assisted step-up. This game uses a local adapter on the pinned SDK. The game owns bag eligibility and route commitment. The controller checks standing clearance, the traverse path and the landing and reports the outcome.
- Native relative mouse capture is tracked in [Ludus #1603](https://github.com/The-Ludus-Project/Ludus/issues/1603). The game collects Cocoa deltas and releases capture on Escape or focus loss. It passes look deltas to `GameplayCamera` and leaves keyboard processing with Ludus `Input`.
- In a minimal app bundle that calls `WindowManager::Initialize({})` before creating `NSApplication`, the pin returned false after Launch Services started it with two displays and a regular activation policy. The game initializes AppKit first, then attaches the SDK windowing layer.
- A project that calls only `ludus_compile_renderer_shaders` can miss Slang during `project repair` at this pin. The CMake file documents the underlying `ludus_compile_shader` dependency so the pinned scanner provisions Slang.
