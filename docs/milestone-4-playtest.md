# Milestone 4 solo playtest

Use the refuge-to-hut slice to find out whether players understand the shutter, the bag handoff, and the route tradeoff. Record the first playthrough of at least two people who have never played the slice. [Dolomites Survival #9](https://github.com/The-Ludus-Project/Dolomites-Survival/issues/9)

## Prepare one build

Use the same game commit, authored World, and pinned arm64 macOS Development SDK for both sessions. Follow the [build instructions](../README.md#build-and-launch), then smoke-test both routes in the native game. Run the test preset for the room, trail, World ledge, and World lighting checks.

```sh
git rev-parse HEAD
"$LUDUS_TOOLS/scripts/ludus" project check . --tools "$LUDUS_TOOLS" --sdk "$LUDUS_SDK_PREFIX"
"$LUDUS_TOOLS/scripts/ludus" project build .
ctest --preset ludus-local-macos-clang-development --output-on-failure
```

Keep the whole application bundle together. For a recorded session, launch it from the logged-in Mac with the optional playtest trace. Use a fresh log and a fresh launch for each participant. Pass an absolute path to the built bundle. The example changes the working directory to the log directory so the app loads its bundled World.

```sh
playtest_app="$PWD/out/build/macos-clang-development/Dolomites_Survival.app"
playtest_notes="$(mktemp -d)"
(cd "$playtest_notes" && "$playtest_app/Contents/MacOS/Dolomites_Survival" --trace-playtest > widow-run.log 2>&1)
# Use technician-run.log for the second session.
```

Lines beginning with `playtest` show changes to cord and shutter state, the current bag holder, route selection, resource totals, and arrival. Timestamps are in simulation seconds. Use a stopwatch for actual elapsed time. For an editor launch, add `--trace-playtest` to the local test copy’s Run arguments and collect the editor Output log. The trace goes to local output.

## Observe the first run

Assign the Widow to one participant and the Technician to the other. Ask the player to select that profile and play until they feel they have finished. Let the game supply the controls and goals. If they ask for help, record the moment and what they tried. Mark any assistance and finish the run if they want to continue.

- At the refuge, record when they notice the gust, what they try, and whether they connect the shutter outcome to fuel.
- At the fork, record what they infer about each route, whether they recognize the short ledge’s requirement for their profile, and how they interpret the bag offer and confirmation.
- At the hut, record whether they recognize both characters have arrived and whether the displayed bag holder, daylight, fuel, and rest match their expectations.

## Ask after play

Ask these before showing the trace or explaining the rules.

1. Where did you think you were going? What told you that you were done?
2. Why did you choose your route? What would you do differently with the other character?
3. Who had the bag at the end? What did asking for help or keeping the bag mean for your character?
4. What changed your fuel, daylight, or who needed a rest? Was there a choice that felt obvious, or a point where you were just waiting?

## Record and retest

Copy one row per participant into the issue or a local notes file. Use participant labels such as P1 and P2.

| Participant and profile | Wall time and assistance | Shutter choice and understanding | Bag holder and route rationale | Arrival, daylight, fuel and rest understood | Confusion, waiting or obvious choice |
| --- | --- | --- | --- | --- | --- |
| | | | | | |

Record the game commit, SDK revision, and links to any resulting bugs with the notes. If players miss a choice, clarify the cue where they stalled. If they recognize the choices but see one clear winner, adjust the cost or consequence they reported. Repeat the affected sequence with fresh players after a pacing or tradeoff change before expanding the chapter.
