# Lagazuoi surroundings

`lagazuoi-surroundings-18km.glb` is a static landscape mesh spanning 18 × 18 km around the upper Lagazuoi station. It covers the Falzarego and Valparola passes, Scotoni and the approach to Armentarola, and the terrain around Conturines, the Tofane, and Cinque Torri. [Lagazuoi panorama](https://lagazuoi.it/EN/Discover-Elements-of-the-landscape-page38-The-panorama) · [Winter map](https://lagazuoi.it/Pdf20/web_SkitourLagazuoi.pdf)

## Placement

- Preview it with **World → Import scene…** in an editor World. The mesh is already in metres. Use unit scale and zero rotation.
- The central 600 × 600 m opening fits [the 1 m summit](Lagazuoi%20terrain.md). Give the GLB the same position as the central terrain. The origin is UTM zone 32N easting 730725, northing 5157085. Positive X is grid east, positive Z is grid south, and Y is metres above the shared 2,282 m datum.
- The trail World places the surrounding landscape at `(34, −464, −41)` m, the same origin as the playable summit. **Run** draws it as indexed scenery with a 14 km far plane. The playable summit, trail decks, ledge, and hut supply collision.

## Geometry and source

The ground mesh uses 10 m samples up to 900 m from the origin along the X or Z axes, 30 m samples out to 2.7 km, and 90 m samples out to 9 km. The transitions have matching vertices along their shared edges. The source mesh retains the legacy 10 m opening. The generator replaces that edge with the surveyed summit samples, splitting the adjacent triangles and sharing the summit normals. The cooked outer mesh has 98,600 vertices and 191,120 triangles.

The trail World imports `lagazuoi-winter-environment.glb`. To rebuild this source GLB, run `python3 authoring/build_lagazuoi_landscape.py` from the project root. It reads the original DEM mesh, the 1 m MASE survey and World placement, and `lagazuoi-patch-albedo.png`, the exported editor terrain color at the authored 114 m local snow line. The bake matches the normals at the join, extends the editor color into the first 60 m of the surrounding landscape, and paints snow, exposed rock, and lower-elevation vegetation using altitude and slope. The snow and vegetation distributions are authored approximations. [Lagazuoi natural environment](https://lagazuoi.it/EN/Discover-Elements-of-the-landscape-page2-Nature)

Terrain data from Tarquini, S., Isola, I., Favalli, M., Battistini, A., & Dotta, G. (2023). *TINITALY, a digital elevation model of Italy with a 10 meters cell size* (Version 1.1). Istituto Nazionale di Geofisica e Vulcanologia (INGV). Cropped and converted to a triangulated mesh. [Dataset DOI](https://doi.org/10.13127/tinitaly/1.1) · [North tile](https://tinitaly.pi.ingv.it/data_1.1/w51570_s10/w51570_s10.zip) · [South tile](https://tinitaly.pi.ingv.it/data_1.1/w51070_s10/w51070_s10.zip) · [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)

## Winter valley woodland and alpine dressing (#12)

The wooded western slopes toward Scotoni/Armentarola now contain 1,500 original procedural trees: 1,081 layered evergreen conifers and 419 leafless winter larches. They sit on the source DEM at 1,780–2,160 m elevation, with at least 7 m between roots and open scree gaps between authored patches. The elevation band and density are art direction, not a surveyed tree inventory. Lagazuoi's description of its treeless summit informs the alpine separation; the European Commission JRC's [European Atlas entry for European larch](https://ies-ows.jrc.ec.europa.eu/efdac/download/Atlas/pdf/Larix_decidua.pdf) informs the larch/conifer mix. The small snow pads preserve green crowns instead of painting every tree white.

The entire central 600 m summit patch stays free of trees. Another 115 low groups add limestone scree, bleached grass and cushion silhouettes beside the playable ridge, at most 0.38 m tall. Placement excludes World X/Z rectangles `[-6.5, 6.5] × [-24, 14]` and `[-16, 16] × [-58, -21]`, plus each group's radius and a 1 m margin. These protect both first-leg routes, the ledge, refuge, hut and the wider onward paths/lower shelter. Dressing has no collision component. The generator places the ridge groups on the graded 1 m surface.

Edit the policy in [lagazuoi_vegetation.py](../../authoring/lagazuoi_vegetation.py), then run the landscape generator above. It writes the GLB and [placement manifest](lagazuoi-vegetation.json) with seed `20261117`, roots, species, sizes, exclusions and geometry counts. Run `python3 tests/vegetation_tests.py` to check spacing, elevation, clearance, geometry and deterministic regeneration. The same six checks run through CTest as `dolomites_vegetation`.

After regenerating the GLB, publish it through the pinned SDK's `scene_cook::ImportScene` with project root as the catalog destination, `assets/terrain` as the source directory, `SourceOrigin="assets/terrain/lagazuoi-winter-environment.glb"` and `SourceEntry="lagazuoi-winter-environment.glb"`. Preserve these values so the existing scene/mesh identities remain stable. Commit the resulting catalog and referenced object blobs together with the source GLB and manifest. The World entity **Lagazuoi valley woodland and alpine dressing** uses the existing detail mesh at `(34, −464, −41)` m. The trees are baked into that mesh; individual tree editing, wind, streaming and distance LOD remain future work. [Ludus #1639](https://github.com/The-Ludus-Project/Ludus/issues/1639) tracks reusable density-weighted mesh scatter and is a future adoption option.

## Historical editor and Run verification for the 10 m summit

The captures and timings below document the earlier vegetation change. They predate the 1 m summit and its route placement.

The following captures use the saved World and the same 1280 × 720 camera in the interactive editor and launched Metal game. Both use vertical FOV 1.13 radians, near plane 0.06 m and far plane 14 km. Valley eye/target: `(-1740, -620, -950)` / `(-2250, -785, -1800)` m. Ridge eye/target: `(7, 4, 5)` / `(0, 0, -16)` m. The ridge view keeps the fork, ledge approach and hut readable; woodland stays in the valley.

| View | Editor before | Editor after | Run before | Run after |
| --- | --- | --- | --- | --- |
| Western valley | [Before](../../docs/images/vegetation-before-valley-editor.png) | [After](../../docs/images/vegetation-after-valley-editor.png) | [Before](../../docs/images/vegetation-before-valley-run.png) | [After](../../docs/images/vegetation-after-valley-run.png) |
| Playable ridge | [Before](../../docs/images/vegetation-before-ridge-editor.png) | [After](../../docs/images/vegetation-after-ridge-editor.png) | [Before](../../docs/images/vegetation-before-ridge-run.png) | [After](../../docs/images/vegetation-after-ridge-run.png) |

The editor's Qt accessibility failure still requires an isolated harness using the real World workspace and **Build and Run** action. Editor images use the viewport's native GPU screenshot API; Run images preserve the presented graph's display-encoded RGBA8 export, read back after measurement. These are current GPU frames, not offline scene exports. The harness fixes the camera and hides the game HUD only in ignored comparison fixtures. The editor is built from Ludus `0b4c13e0fa42b1ef830267fab21bb09751598d56`; native Run uses the pinned Development SDK `cbd847a7cf90e3301be169186d75d43cba7572ec`, Clang 23.1.3. Editor manual EV100 is 13.380822; the game retains its authored ToneMap multiplier 0.01. Geometry/camera agreement is verified; differing renderer revisions and exposure controls do not establish pixel-identical lighting. Indoor shadow qualification remains separate engine work.

Two additional ordinary-control native replays used the editor's **Build and Run** action with the new assets and normal simulation:

| Replay | First-leg hut arrival | Onward leg and finish |
| --- | --- | --- |
| Widow, repaired shutter, short route, companion carries bag | Day 1, fuel 2, daylight 2 | Warm hut recovery, marked line; lower arrival fuel 1/daylight 0, heated finish fuel 0; both adults and girl recovered |
| Widow, skipped shutter, long route, player carries bag | Day 1, fuel 1, daylight 1 | Overnight hut recovery, service path and girl alcove rest; day 2 lower arrival/finish fuel 1/daylight 0; all recovered |

The two replays presented four shelter arrivals, two finishes and all six report pages. The intervening chapter restart restored fuel 2/daylight 3, cleared the ledger and recovery state, and the second route completed. The editor reported a clean runtime exit. All ten CTest cases passed, including existing moved-ledge, moved-chapter and lighting tests. Human comprehension sessions remain deferred.

## Historical vegetation frame costs

Measured on an Apple M5 with 8 GPU cores, macOS 26.6, arm64 macOS Development SDK pinned above. Baseline is game commit `f947f94041da6942bdc80343ff726d0977af7709`. Each fixed camera has three alternating before/after pairs, 120 presented warmup frames and 300 completed RHI GPU frame probes per run. The editor is hidden during native measurements; no other verification build/test runs overlap the samples. Readback happens afterwards. Simulation is held at the camera and HUD text is hidden in both fixtures; ordinary route replays are separate. This measures full native rendering, not foliage alone or shipping gameplay FPS.

| Camera | GPU mean before → after (ms) | GPU p95 before → after (ms) | CPU Draw before → after (ms) |
| --- | --- | --- | --- |
| Valley | 12.270 → 12.218 | 13.991 → 14.024 | 2.822 → 2.787 |
| Ridge | 11.833 → 12.557 | 13.718 → 14.239 | 3.077 → 2.478 |

Table entries are medians of the three run means (or run p95s). CPU time is wall time around Draw preparation/submission, including waits; it is not additive to GPU time. Paired mean GPU deltas were valley `−0.052, +0.050, +0.038` ms and ridge `+0.084, +0.794, +0.553` ms. The valley difference is within variation; the ridge's median paired increase is 0.553 ms. Variation prevents interpreting lower CPU timings as an optimization. Editor Stats are on-demand/cold samples and are excluded from this steady-state comparison. [All per-run counts and costs](../../docs/lagazuoi-vegetation-frame-costs.json)

The combined landscape-detail batch remains **one draw**, with **14 scene draws total** before and after. That batch grows from 3,288 vertices/1,096 triangles to 355,857 vertices/118,619 triangles. It uses one opaque material; no per-tree draw calls or alpha-cutout layers were added. The single large batch trades fine-grained culling/LOD for low submission count, so these two viewpoints and this GPU do not establish a general performance budget.
