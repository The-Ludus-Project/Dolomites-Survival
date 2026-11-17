# Milestone 5 chapter design

Proposed on November 17, 2026 for [Dolomites Survival #10](https://github.com/The-Ludus-Project/Dolomites-Survival/issues/10).

The next chapter follows the playable adult, the Lebanese companion, and the local Italian girl from the refuge through the maintenance hut to a lower shelter. The player chooses either the Widow or the Technician. The girl recognizes part of the path and needs the adults to listen when she is tired. Asking for help and choosing where to recover should change the next leg.

This is the repository design for M5. The personal *Multilingual Survival Game Context* owns the broader cast and setting, and the *Dolomites Survival Prototype Brief* owns the milestone sequence. Both describe the girl as game controlled and the descent as a fictional route inspired by Lagazuoi. The route, costs, recovery choices, and cue timing below are proposed implementation decisions. Confirm or adjust them using the pending [M4 observations](milestone-4-playtest.md).

## Chapter foundation and girl conversations (#22–#23)

The chapter foundation adds the saved second-leg World, three-person regrouping, resource reservations, two accepted-arrival records, and full restart. The girl's confirmed landmark exchange now admits the marked line, with repeat and demonstrate kept separate from acceptance. One explicit overnight cold rest prevents a daylight admission dead end; the other shelter and girl recovery choices remain #24. The runtime ledger survives a leg transition and valid binding reload, and is cleared by chapter restart. It is not a persistent save file.

The separate follower standing slots prevent arrival at a shared anchor from placing the companion inside the player's camera. The girl's first-leg bypass and second-leg movements use the public collision controller with distinct waypoint cursors. The companion now uses collision-aware walking and step queries too. Hold/regroup cancels pending commands and actor arrivals, then resumes each cursor without teleporting. Navigation-mesh detours, crowd avoidance and shared action adoption remain later engine work.

The girl waits at the alcove until the player confirms rest here or recovery at the lower shelter. Rest here spends only unreserved daylight; deferral carries her need and the distinct optional-rest charge into the completed-leg record. Richer lower-shelter recovery and the full outcome report remain #24. The maintenance overnight key is N, keeping G demonstration free of resource effects. The first-time M4 sessions are still deferred.

## Playable sequence

1. **Refuge to maintenance hut.** Begin with the existing shutter encounter, cord, bag, and two routes. Introduce the girl beside the adults. She follows the selected route, uses an authored safe passage beside the assisted ledge, and waits at regroup points. The first arrival report appears when all three are inside the maintenance hut.
2. **Listen and choose shelter use.** The girl points through the maintenance hut window at a recognizable lower marker and repeats its shape on the wall map. The player can ask her to show it, repeat, or leave the conversation. An adult verifies the marker against the map. The hut offers warm recovery, continuing with the current load, and an overnight cold rest. The player sees costs before confirming.
3. **Maintenance hut to lower shelter.** The verified marker opens a shorter marked line. A broad signed service path also reaches the shelter. Partway along either line, the girl signals that she needs to stop and points to a sheltered alcove. The player can take a brief rest there or acknowledge her and agree to rest at the lower shelter. She stays with an adult on both branches.
4. **Regroup at the lower shelter.** All three must arrive before the report advances. Show the complete chapter ledger and the condition of each person. If the girl still needs warmth, choose a heated recovery or an overnight cold rest. End with the group sheltered and the next departure condition visible.

The target first chapter run is about ten to fifteen minutes, subject to M4 pacing findings. A rest advances authored state after confirmation. The player keeps first-person look control through cues, rest, and reports.

## The girl's actions and communication

The girl has a distinct stable World identity, a following adult, her own waypoint cursor, and a small cue state. Her name and exact age remain open in the broader design.

| Beat | What the player can observe | Confirmed consequence |
| --- | --- | --- |
| Leaving the refuge | She waits beside the adult who is ready and gestures toward the trail | Follow that adult along the selected route |
| Maintenance hut landmark | She points to a particular marker and matches it to the map | Verify the marked line and add its route cue |
| Request to repeat or demonstrate | Repeat the line or point at the same marker again | Replay presentation |
| Alcove on the next leg | She slows, indicates tiredness, and points at the nearby shelter | Rest here, or agree to recover at the lower shelter |
| Lower shelter | Her posture and response reflect whether the alcove rest happened | Complete recovery if it is still needed |

Use a short authored Italian line, gesture, and readable intent prompt for each cue. The confirmation describes what the adult agrees to do. Each playable profile can respond in its own voice while using the same choices and costs. The intent prompt must be understandable through the demonstrated object or action. Broader subtitle and vocabulary rules remain a design question.

The existing bag exchange remains available between the two adults at safe regroup points. The girl has her own interaction target. Pointing, repeating, demonstrating, and dismissing a conversation leave bag ownership and resources intact. Confirmations bind to the shown actor and choice. If the actor, chapter phase, target, or run changes, cancel the pending confirmation and show the current choices again.

Authored follow routes keep the girl near an adult and provide a landing she can reach on each first-leg route. A blocked mover stops and exposes the obstruction. Regroup cues let the player bring the group together. Arrival requires all three occupants, and an obsolete arrival from an interrupted route cannot advance the chapter.

## State carried between legs

The maintenance hut arrival becomes a chapter transition. It reads the accepted first-leg result and retains it in a completed-leg record. Departure creates the next leg from that state.

| State | At the maintenance hut | On the next leg |
| --- | --- | --- |
| Playable profile | Widow or Technician selected at the refuge | Same profile |
| Bag holder | Exactly one adult holds the existing bag | Same holder until a confirmed handoff |
| Shutter and cord | Repaired or fuel spent, with cord on shelf, carried, or used | Retained as history with no second shutter charge |
| Fuel | Two after repair, one after skipping | Subtract only confirmed heating costs |
| Day index and daylight | Day 1 with the remaining first-leg daylight | Continue that day, or advance explicitly after overnight rest |
| Adult rest needs | Preserve which adult arrived needing rest | Warm or overnight recovery clears them; continuing adds a next-leg pause |
| Landmark verification | Starts unverified at the first hut | Controls admission to the marked line |
| Girl's rest need | Raised at the alcove cue | Cleared by alcove rest or lower-shelter recovery |
| Completed-leg ledger | Route, holder, resources, rest, and resolved encounters | Append the next leg once |

Use stable actor, route, waypoint, and encounter IDs. Keep resource changes and completion records at the accepted simulation tick. Every charged action has a run, leg, and action identity, so repeated input and re-entered triggers produce one outcome. Reject a choice whose preconditions changed while its confirmation was open.

Restart resets the whole chapter to the refuge, including all actors, the bag, cues, routes, day, resources, encounter resolutions, pending choices, and the ledger. App relaunch begins a fresh chapter. In-memory chapter state is sufficient for this milestone.

## Recovery and resource rules

The current first leg starts with three daylight and two fuel. Its short route costs one daylight, its long route costs two, and a missed shutter spends one fuel. Keep these rules in the same owner used by the existing game.

All numbers below are tuning defaults. The UI shows the resulting day, daylight, fuel, and rest state before a decision commits. Daylight is an action budget. Waiting in a planning conversation spends no resource.

| Maintenance hut choice | Fuel | Daylight | Adult condition at departure |
| --- | --- | --- | --- |
| Warm recovery | Spend one | Spend one on the current day | Clear both adults' rest needs |
| Continue with current load | Keep current amount | Keep current amount | Retain rest needs |
| Overnight cold rest | Keep current amount | Advance day by one and set daylight to three | Clear both adults' rest needs |

Warm recovery requires at least one fuel and one daylight. A party with too little daylight to take either onward route can choose overnight rest. Show why departure is unavailable and offer that rest on the same surface. Overnight rest starts a new day and records the delay. The preview and final report show its one-calendar-day cost alongside saved fuel; the chapter's goal is to reach the lower shelter that day when the group can manage it.

| Next-leg action | Cost and outcome |
| --- | --- |
| Marked line | One daylight; requires verified landmark |
| Signed service path | Two daylight; available with its daylight cost |
| Continuing with an adult who needs rest | Add one daylight to the chosen route's cost for a compulsory sheltered pause; clear both adult rest needs when that pause completes |
| Rest at the girl's alcove | Spend one additional daylight and clear her rest need |
| Agree to recover at the lower shelter | Keep daylight and retain her rest need |
| Heat the lower shelter when she needs recovery | Spend one fuel and clear her rest need |
| Overnight cold rest at the lower shelter | Advance day by one, set daylight to three, and clear rest needs |

Reserve the selected route cost, including the adult pause, when admitting departure. Capture both costs in the leg record. Charge and release the reserved pause portion when the adult pause completes, then charge and release the base route portion on arrival. Clearing fatigue during the pause preserves the captured route cost. The alcove rest is available only if one extra daylight remains after reserving arrival. The mandatory adult pause and the girl's optional rest have separate ledger entries. Prompt the player to defer her recovery when an alcove rest would consume the reserved arrival budget.

Fuel and daylight stay nonnegative. At zero fuel the cold overnight option remains available. At zero daylight the group rests at its current safe shelter before departure. A player can recover from spending the last fuel at the maintenance hut by using the overnight option at the lower shelter. These are abstract prototype recovery rules, subject to playtesting.

### Example chapter outcomes

These examples assume the player defers the girl's alcove rest. Lower-shelter totals precede her final recovery choice.

| First leg and shutter | Maintenance hut choice | Onward route | At lower shelter |
| --- | --- | --- | --- |
| Widow, short, repair; companion tired | Warm recovery | Verified marked line | Day 1, zero daylight, one fuel; adults recovered, girl needs recovery |
| Widow, short, skip; companion tired | Continue | Verified marked line plus adult pause | Day 1, zero daylight, one fuel; adults recovered, girl needs recovery |
| Widow, long, skip; bag with player | Continue | Verified marked line | Day 1, zero daylight, one fuel; girl needs recovery |
| Technician, short loaded, repair; player tired | Warm recovery | Verified marked line | Day 1, zero daylight, one fuel; adults recovered, girl needs recovery |
| Widow, long, skip; bag with player | Overnight cold rest | Signed service path | Day 2, one daylight, one fuel; girl needs recovery |
| Technician, long, skip; bag with player | Warm recovery, then overnight cold rest | Signed service path | Day 2, one daylight, zero fuel; cold overnight recovery remains available |

The final row verifies that spending the last fuel still permits completion. Compare the first two rows after lower-shelter heating to check that the shutter history and the distinct costs are explained by the ledger even when final totals match.

## World authoring and Run

Extend the existing editable trail World with the maintenance hut interior, map and marker, lower shelter, two onward paths, alcove, and girl spawn. Keep them inside the current playable 600 × 600 m patch. The 18 × 18 km landscape supplies the backdrop.

Add game bindings for the girl's identity, route and regroup markers, interaction anchors, arrival volumes, and recovery locations. Reuse the World transform as the source for presentation and collision. Route references must resolve against the saved World. On invalid or missing references, name the offending role and offer the author the relevant World or binding file to repair.

The maintenance hut map and marked line must remain legible under the authored Sun, Moon, and Atmosphere. Use the player's selected profile in the same saved World. Move the lower-shelter arrival marker and one alcove obstruction in the editor, save, and confirm that Run uses their new positions for visible cues, collision, and arrival.

## Engine dependencies and adoption

The chapter can begin with the game's existing public-SDK adapters and small authored state machines. The shared engine cards below own their reusable versions. Promote them for this named consumer and verify their public installed SDK fixtures before adoption.

| Ludus issue | M5 consumer and acceptance fixture | Dependency treatment |
| --- | --- | --- |
| [#1623 native waypoint actions](https://github.com/The-Ludus-Project/Ludus/issues/1623) | Companion and girl follow distinct routes simultaneously; obstruction, cancel, regroup, reset, and stale arrival target the correct actor | Shared action is blocked by [#1213 native agent actions](https://github.com/The-Ludus-Project/Ludus/issues/1213). Game fallback uses bounded per-actor waypoint state and collision-aware motion |
| [#1624 authored dialogue choices](https://github.com/The-Ludus-Project/Ludus/issues/1624) | Girl's landmark and rest exchanges plus adult bag exchange use repeat, demonstrate, dismissal, and confirmed commands without cross-target commits | Shared runner is blocked by [#1212 addressed commands](https://github.com/The-Ludus-Project/Ludus/issues/1212). Game fallback uses authored choice data with explicit identity and preconditions |
| [#1622 crouch and assisted step-up](https://github.com/The-Ludus-Project/Ludus/issues/1622) and [#1603 macOS input](https://github.com/The-Ludus-Project/Ludus/issues/1603) | Both adult profiles, the first-leg ledge, blocked standing, active mouse look, and focus release | Adoption remains in [Dolomites #17](https://github.com/The-Ludus-Project/Dolomites-Survival/issues/17) with the current adapters until qualification |
| [#1198 terrain pages](https://github.com/The-Ludus-Project/Ludus/issues/1198), [#1199 terrain renderer](https://github.com/The-Ludus-Project/Ludus/issues/1199), and [#1604 native cooked World player](https://github.com/The-Ludus-Project/Ludus/issues/1604) | The same saved placement supplies rendered terrain, ground collision, and markers in editor and Run | Adoption remains in [Dolomites #16](https://github.com/The-Ludus-Project/Dolomites-Survival/issues/16); the existing game reader can support the chapter |
| [#1723 directional shadow coverage](https://github.com/The-Ludus-Project/Ludus/issues/1723) and [#1724 sky visibility](https://github.com/The-Ludus-Project/Ludus/issues/1724) | Roofs and openings shape direct and diffuse light with the whole landscape present; stove and map cues remain readable | Visual qualification before claims about indoor lighting. Choose a qualified SDK and recook shaders for integration |
| [#1606 day–night cycle](https://github.com/The-Ludus-Project/Ludus/issues/1606) | A future advancing physical sky can follow the chapter's day index | Adopt when an advancing sky is required. The initial chapter uses discrete day transitions and an authored sky instant |

Record real prerequisites using GitHub Blocked by. The chapter's implementation cards depend on each other where their inputs require it. Shared waypoint and dialogue SDK adoption has the engine prerequisites above. The existing M5 implementation card is blocked by [M4 #9](https://github.com/The-Ludus-Project/Dolomites-Survival/issues/9), which is In Validation with its player sessions deferred. This design can be reviewed while those sessions are pending.

### Implementation order

| Card | Deliverable | Blocked by |
| --- | --- | --- |
| [#22 chapter carryover and editable second leg](https://github.com/The-Ludus-Project/Dolomites-Survival/issues/22) | Lower-shelter World, leg transitions, reserved costs, and chapter reset | Merged design; #9 remains tuning evidence |
| [#23 girl and readable signals](https://github.com/The-Ludus-Project/Dolomites-Survival/issues/23) | Independent follower, marker verification, alcove cue, and three-person arrival | #22 chapter and World bindings |
| [#24 recovery consequences](https://github.com/The-Ludus-Project/Dolomites-Survival/issues/24) | Shelter choices, fatigue, ledger, recovery paths, and native acceptance matrix | #22 chapter state and #23 girl cue outcomes |
| [#25 shared SDK adoption](https://github.com/The-Ludus-Project/Dolomites-Survival/issues/25) | Replace game adapters after public-SDK qualification | Ludus #1623 and #1624 |

Cards #22–#24 are the implementation children of #10. Card #25 tracks subsequent shared-engine adoption. The cards have priority P2. #22 is merged; #23 is merged; #24 adds confirmed recovery, cost breakdowns and the chapter outcome, while #25 remains subsequent shared-engine adoption. The maintainer authorized #22 while the two fresh M4 player sessions remain deferred.

## Acceptance and evidence

- Both profiles finish one uninterrupted refuge → maintenance hut → lower shelter run with the girl and adult companion through ordinary input. First-leg route, shutter, bag ownership, daylight, fuel, and fatigue match the accepted M4 rules at the first hut.
- Acknowledging and verifying the girl's marker changes the available onward route. Dismissing the exchange leaves the signed service path usable. Repeat and demonstrate replay the cue, and both preserve all resources and bag ownership.
- Resting at the alcove clears the girl's need and spends one daylight. Deferring it carries the need to the lower shelter, whose fuel or overnight recovery visibly resolves it. Confirming either choice twice charges once.
- Cover the six example outcomes, the alcove-rest branch with a remaining arrival budget, both first-leg bag holders, blocked departure, zero fuel, and overnight rollover. Resource arithmetic and a completed-leg record agree.
- A pending girl choice cannot hand over the bag. Moving out of reach, resetting, interrupting a route, or changing chapter phase invalidates pending commands and stale arrivals. The two followers keep independent targets and completion state.
- Move the lower-shelter arrival marker and an alcove obstruction in the editor and verify changed visuals, collision, and arrival in native Run. Both routes remain completable.
- Restart twice after different chapter outcomes. All actors and resources return to the same opening state, with one bag, one girl, and an empty ledger.
- Capture build and SDK revisions, native Run logs, matching editor and Run images, chosen costs, and observed completion times. Record whether the player understood why the next leg changed and what listening to the girl did.

The design is ready for review when each outcome above has an implementable state transition and a backlog owner. M5 runtime completion requires the corresponding native evidence. Fold in M4 observations and repeat the affected player test after changing a tradeoff.
