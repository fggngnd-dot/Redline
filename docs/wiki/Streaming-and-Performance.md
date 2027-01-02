# Streaming and performance

Kaskaw is 20 km across and only a small part of it is in memory at a time. The target is a steady
frame rate on an **NVIDIA RTX 5060 with 8 GB**, with no hitches while driving fast through the city.

## How the world streams

- **Chunks.** The world is a grid of square chunks (156 m in the game: 128 x 128 of them). A chunk
  generator (the game's `World`) turns a chunk's layout into meshes on **background threads**;
  `WorldStreamer` (`engine/include/redline/WorldStreamer.h`) decides what to load, prefers what is in
  front of the camera, and moves finished chunks to the GPU within a per-frame upload budget.
- **Levels of detail.** Each chunk is built at several detail levels and split into layers (near
  detail, mid, far); further chunks get coarser versions, and the switch is a dithered cross-fade
  rather than a pop. Beyond about 2 km the city is drawn from **skyline tiles**, and a horizon mesh of
  the whole island fills the rest out to the far plane.
- **Collision** (`physics/CollisionStreamer.h`) is streamed separately and only near things that move
  (the player, ragdolls, props, cars), in a much smaller radius than the graphics. Traffic and people
  further away run as cheap "ghosts" with no physics.
- **Preloading.** After a cut, a load or a scripted jump, `WorldStreamer::preload` waits until everything
  round the new spot is loaded. **F4** freezes streaming so you can fly up and see exactly what is loaded.
- **Teleports from the dev menu** (and leaving the vehicle showroom) don't wait in one frame: Teo goes
  there at once, the game holds behind a black LOADING screen, and the ground (`CollisionStreamer::warm`)
  and the streets (`WorldStreamer::areaReady`) come in a frame at a time, with 8 ms a frame for GPU copies,
  then the screen fades back in. Before this a teleport froze the game for about a second
  (990 ms in the 12-26 playtest). `--teleport-at N X Z` does one in a test run.
- **Car models** whose light copy has just been read go onto the GPU 4 ms' worth a frame (at least one
  model), not all at once.

## From the air

Height counts like distance (above rooftop level), so from a plane or helicopter the ground's small
things drop out instead of being worked out under you every frame:

- **Grass and undergrowth** are neither grown nor listed when the camera is higher above the ground
  than they reach (64 m and 110 m).
- **Trees**: only the woods the far chunks draw are worked out from up there (along the ground,
  `sqrt(reach^2 - height^2)`), the near blocks' merged meshes aren't built, the next blocks' trees are
  worked out on several cores, and blocks ahead of where you're heading come first.
- **Rocks**: boulders and scree count your height; crags and cliff faces still show from afar.

In the 12-25 playtest the airliner at 1.2-1.9 km spent 10-19 ms a frame listing grass and trees
(about 120 hitches in 2 minutes). On the Linux sim of that flight, grass, trees and rocks dropped from
about 11 ms a frame to 3. The minimap and the volumetric clouds' update now have timers of their own
(`minimap`, `clouds`), so a log shows which one costs what.

## Sun shadows (Direct3D 12)

The sun's shadow is five cascades, 2048 x 2048 each, out to about 900 m. The first is a **close
cascade** that covers only the first 8 m along the view (about 1 cm a shadow pixel instead of the next
slice's 5 cm): it keeps shadows sharp on Teo, on faces, inside rooms and inside a car's cabin. Each
cascade fades into the next over the last fifth of its slice, so no line shows where they meet, and
the close one and the first slice draw real meshes (the rest use stand-ins). OpenGL, which has one big
shadow map, keeps the same close cascade beside it as a second 2048 map (`REDLINE_NO_CLOSE_SHADOWS=1`
turns it off, to compare). Two things keep them cheap:

- **Solid casters draw depth only.** Only meshes with leaf or hair cards (whose outline cuts holes in
  the shadow) run a pixel shader in the cascades; everything else uses a pipeline with none, so the
  GPU keeps its fast depth-only path. `REDLINE_NO_SOLID_SHADOWS=1` puts the cut-out shader back on
  every caster, to compare.
- **Far cascades are kept between redraws.** The nearest three (the close one and the first two
  slices) are drawn every frame, the fourth every 2nd frame and the furthest every 4th, each kept with the light matrix it was drawn with. Any cascade
  is redrawn at once when the camera moves it more than 1% of its width, the sun turns about a quarter
  of a degree, or the shadow map changes size. `REDLINE_SHADOW_EVERY_FRAME=1` redraws all five every
  frame.
- **Wheels cast a plain drum.** A car wheel's shadow comes from a 64-triangle drum of its size, not
  the wheel itself (the far wheel alone is about 1,400 triangles, the near one 35,000): spokes, treads
  and lettering never show in a shadow, and most of it falls under the car. This also holds for
  OpenGL's single shadow map.

## Reflection probe

Reflections come from a small cube (128 x 128 a face) drawn round the camera, one face a frame. Each
face draws only the clusters of a mesh inside its own 90-degree view, and skips anything under 8 of
its pixels. `REDLINE_PROBE_MIN_PIXELS=N` changes that size, and `REDLINE_NO_PROBE_CLUSTERS=1` draws
meshes whole, to compare. `--no-probe` turns the probe off, leaving reflections of the sky only.

## Vehicles' share of video memory

Every vehicle model is in the game at once (300 car models on 28 December, plus boats and aircraft), but only
the few near the camera need their detailed meshes on the card:

- **Near bodies on demand.** A car model's near body (and its glass) only shows within 32 m, so it goes on the
  card when a car of that model comes within 92 m (from the copy kept in RAM, a few milliseconds of uploads a
  frame) and the far or mid body draws until then. Before this, every model's near body stayed on the card for
  good: 1.2 GB in the cloud run. A car swaps between its detail steps (near body at 32 m; detailed wheels and
  a Blender car's full cabin at 14 m) only once it is 1.5 m past the line, so a camera swaying on the line
  doesn't flick its wheels back and forth between the two wheel models (vvslov's 12-29 playtest).
- **Shared parts.** A wheel, tyre, caliper or pane of glass that several models have exactly alike is one mesh
  on the card (976 MB of wheels, tyres and glass were 220 MB of different ones).
- **One budget, oldest first** (`game/src/VehicleMemory.h`). Cars' near bodies and light packs, boats and
  aircraft all count in one share of the card, 1024 MB by default (`graphics.vehicle_memory_mb` in
  `settings.ini`). When it is over, the sets nothing has used for longest go first; anything used in the last
  3 s stays (it is on screen or about to be), and anything unused for 2 minutes goes anyway. On Direct3D 12 it
  is also a category of the card's own budget, so a full card lowers the vehicles' share before the world's
  detail drops.
- **Bent cars let go.** A crashed car keeps its own bent copies of its body and glass (one in video memory,
  more in RAM for the bends). Once it has been more than 32 m away for 8 s, the bent near body and glass go;
  the far body still shows the damage, and the near copies are bent again from the saved damage if you
  come back.
- **Geometry heaps given back** (Direct3D 12). Meshes live in 256 MB blocks of video memory. After loading,
  a block can sit almost empty yet stay held by a few meshes. Every quarter second the game looks for a block
  at most a quarter full; when the others have room, its meshes move across on the copy queue (24 MB a round,
  never stalling a frame), and the empty block goes back to the driver. The log says `Geometry heaps:
  emptying heap N to give it back`. `REDLINE_NO_COMPACTION=1` turns it off. A block left empty (after a
  teleport, say) goes back after 4 seconds. When the blocks are nearly full (under 48 MB free), the next one is
  made ahead, in a frame of its own, rather than in the frame whose meshes need it; that spare isn't given back
  while the others stay nearly full. A block that takes over 5 ms to make is logged (`Streaming: a geometry heap
  took N ms to make`), and so is any frame whose submit takes 50 ms or more (`Slow submit:`, with the video
  memory, the budget and the heaps at that moment).
- **Car and aircraft models share those blocks** (Direct3D 12). A model put on the card during play (a car's
  near body or full-detail cabin, an aircraft's pack) goes into the same blocks as the streamed city, copied on
  the copy queue. It used to get two buffers of its own and, past 128 MB in a frame, a wait for the GPU: a
  120-136 ms frame each time a car's full model came in. `REDLINE_OLD_MESH_UPLOADS=1` goes back to that.

## Textures by distance

At 2048 px every texture set takes about 10.7 MB, and three quarters of that is its top mip. That mip only shows
on surfaces within a few metres of the camera. So on Direct3D 12, when the card has tiled resources (tier 2,
every recent NVIDIA, AMD and Intel card), a set's top mip is on the card only while something close needs it:

- **What's wanted** (`engine/include/redline/TextureUse.h`). Every other frame, the game works out for each
  drawn mesh how finely it uses each of its sets (Mesh::layerDensity: uv per metre, and the box round that
  set's own triangles), how far that box is from the camera, and so the finest mip a pixel there reads. It
  looks 1.5 s ahead along the camera's speed, so a fast drive asks for the next street's sets early.
- **What's kept.** Every set's mips from 1 down stay on the card all the time (~2.7 MB a set). A wanted top mip
  is read back from the texture cache on a worker thread and copied in ahead of a frame. It fades in over a
  third of a second, through a per-set clamp on the finest mip the shaders may read, so it sharpens instead
  of popping. Ten seconds after nothing wanted it, it fades out and its memory goes back to the pool.
- **Inside the budget.** The pool is a category of the card's memory budget (`textures: top mips`). When the
  card runs short, the sets wanted longest ago fade back to mip 1 first.

Measured in the cloud with the screen taken as 1440p: the sports-car showroom wants 7 of 204 sets' top mips,
Terminal 1 at the airport 6, and downtown on foot 14. That is 0.6-0.7 GB instead of 2.2 GB.
The log's `Texture use:` lines say how many are wanted and held.

The texture cache keeps each set's top mip apart from the rest (cache version 2, rebuilt once). Without
DirectStorage it is kept uncompressed, so streaming still works. `REDLINE_NO_TEXTURE_STREAMING=1` or
`--no-texture-streaming` keeps every mip on the card as before. `--texture-use 2048` logs the wanted sets on
any renderer, `--texture-use-height 1440` measures as if the screen were 1440 px tall, and the list comes at exit.

## Test drives

`--drive 0 --cruise 90` puts you in a car that drives itself through the city at 90 km/h: right-hand lane,
straight on at most junctions and a turn every four (right, then left), slowing for its turns and stopping for
cars in its way (parked ones too), passing (or turning round in) a jammed junction; before it pulls out round
a stopped car it backs up until that car is 7 m ahead. It logs `Cruise: ... km/h at x z, N
junctions passed` every 5 s. Use it to measure a fast drive the same way on any machine (video memory,
streaming, pop-in). `RedlineRoadCruiseChecks` drives it 90 s downtown at noon and checks it keeps to the
streets without a wreck.

## Caches

Everything slow to redo at each launch is kept in `bin\cache` (`DiskCache.h`): compiled Direct3D 12
shaders (baked at build time), the driver's pipeline library, OpenGL program binaries and every decoded
and compressed texture set (about 1.3 GB at 2048 px). A first launch after a fresh clone builds them;
later launches read them back (56 s down to 3 s on the test machine). Delete the folder any time, or
set `REDLINE_NO_CACHE=1`.

## Measuring

| Tool | What it gives you |
| --- | --- |
| Title bar | FPS, chunks loaded, video memory, triangles |
| Dev menu → DEBUG → *Performance stats* | Draw calls (and how many instanced), CPU ms per section, GPU ms per pass, occlusion and cluster culling counts, the upscaler |
| `bin\logs\live-stats.csv` | One line a second while you play: FPS, frame-time percentiles, CPU and GPU ms per pass, draws, triangles, VRAM, people, cars, bodies, position. On Direct3D 12 also `vram_in_system_ram_mb` (video memory Windows has moved out to system RAM, read over PCIe: it makes every pass slow per triangle), `geometry_dedicated_mb` and `meshes_drawn_after_free`. `effect_puffs`, `effect_dropped` and `effect_screens` show smoke, spray and fire: how many puffs were drawn, how many the effect budget left out, and how many screens of overdraw they covered (the budget is 5, see `game/src/fx/EffectBudget.h`); `effect_detail` is the share of smoke puffs and flame cards drawn (it drops below 1 when effects run over budget, far fires first, so the budget seldom has to leave anything out). `--no-live-stats` turns it off |
| `Video memory:` lines in `bin\logs\redline.log` | At 10 s, every 30 s, whenever the total climbs 200 MB, and at exit: what the card holds and what Windows moved out to system RAM, then meshes by kind (cars' near and far bodies, wheels, full-detail cars, boats, aircraft, motorcycles, world chunks by level, and anything else by the loading stage or frame section that made it), textures, render targets, ray tracing, and the rest (DLSS, the driver, free space in the geometry heaps). The same numbers are live-stats columns `vram_meshes_mb`, `vram_textures_mb`, `vram_targets_mb`, `vram_raytracing_mb` and `vram_mesh_kinds`. The `Cars on the card:` line at loading says how much the cars keep for good and which models are biggest |
| Exit report in `bin\logs\redline.log` | When the game closes: the slowest frame, chunks loaded, and a `Memory:` line with the game's RAM peak (working set) and the most video memory one frame used, against Windows' budget. CI prints it for every scene, so a feature's memory cost shows in its pull request |
| Hitch log | Every frame over 50 ms (`REDLINE_HITCH_MS`) logs what it was spent on (the top 6 sections; `REDLINE_HITCH_SECTIONS=N` for more) and any mesh built for the first time. A deliberate wait is named: `area preload`, `collision preload`. On Direct3D 12 the frame's `render` time is split further into `render: gather`, `render: DLSS`, `render: frame generation`, `render: side lists` and `render: submit`. The first game frames count too (marked `game frame 0`, `1`, `2`). A hitch that spent 80 ms or more in `gpu wait` is followed by four `gpu:` lines (Direct3D 12): the card's time for each of the next frames with its six slowest passes, and the video memory, budget and system RAM share then. The pass times come back a few frames late, so one of those lines is the slow frame's own. A slow pass points at the GPU work, and an even spread with memory near the budget points at Windows paging. Test runs (`--frames`) leave it off unless `REDLINE_HITCH_MS` is set |
| First frames after loading | The loading screen stays over the game's first frames (up to 3, until one draws in under 100 ms): after a game update the graphics driver can take seconds to get new shaders ready on the first frame, and a loading screen at 100% doesn't look like a hang. The log says how long: `Loading: first frames drawn behind the loading screen in N ms`. DLSS sets itself up on its first frame (the first launch after an update: about 10 s on an RTX 5060 Ti), which happens behind the loading screen: `Loading: the slowest loading frame took N ms` says so when it's over half a second. Test runs show none of this unless `REDLINE_LOADING_SCREEN=1`; without it they still draw one DLSS frame before the game's first |
| `9-benchmark.bat` (`--bench-flythrough`) | A 40 s fly-through of Shy Town: average and worst frames, CPU and GPU per section, the worst 10 hitches with causes, a JSON copy, and a line in `bin\logs\bench-history.csv` for comparing builds on the same PC |
| Dev menu → STRESS TESTS | Shootouts, pile-ups, explosion chains, night rain with every light on |
| Volumetric clouds off (`--no-clouds`, or Dev menu → STRESS TESTS → *Volumetric clouds*) | Draws the old flat cloud layer instead of the ray-marched clouds and their shadow map, to see what they cost. Settings → Graphics → *Clouds* picks Low, Medium (default) or High: 48, 72 or 110 march steps, High adding the small scraps between heaps. `--cloud-quality 0-3` overrides it for one run (3 = 160 steps) |
| Smoke volumes off (`--no-smoke-volumes`, or Dev menu → STRESS TESTS → *Smoke volumes*) | Blasts, building dust and fire columns go back to camera-facing puff cards instead of the half-size ray-marched smoke pass, to see what it costs. Its steps follow the *Clouds* setting (16 / 24 / 32) and it marches at most the 16 volumes that look biggest |

## Performance checks in CI

Every pull request runs fixed benchmark scenes and compares them with `tools/perf/baseline.json`
(`tools/perf/check_perf.py`, explained in [tools/perf/README.md](../../tools/perf/README.md)). The
work counters (draw calls, triangles, shadow and probe triangles, uploads) are exactly repeatable, so
they **fail** a pull request that grows them by more than 25% without updating the baseline; CPU
times only warn, because CI machines are noisy. Real GPU timings come from players' PCs.

Some checks time themselves (CPU budgets, streaming, parallel jobs) and run alone on the CI machine so
a busy runner can't fail them. See [[Testing and CI|Testing-and-CI]].

## Habits that keep it smooth

- Build meshes once and reuse them; never upload in the middle of play if it can be done while
  loading.
- Put heavy simulation on worker threads and apply the results on a later step.
- Give anything that scales with the scene a budget and a distance (how many crash solves start per
  step, how many falling pieces, how many people get full detail).
- When a pull request legitimately costs more, say so and update the baseline in the same pull
  request.

## Graphics presets and the minimum card

The minimum card is a **GTX 1050 2 GB** (a laptop: about 720p drawn, Minimum, 30 fps is the aim); a **GTX 1060
6 GB** runs Low at 1080p; the **RTX 5060 / 5060 Ti** is about the top the game is tuned for (Ultra). On a first
launch (no `settings.ini` yet) the game reads the card and picks the preset itself (`ui::presetForGpu`); after
that it is the player's choice in Settings → Graphics.

| Card | First-launch preset |
|---|---|
| Under 3 GB (GTX 1050 2 GB, the minimum) | Minimum |
| Under 7 GB, no RTX (GTX 1060 6 GB) | Low |
| Under 7 GB with RTX, or 7 GB+ without DLSS (RTX 2060, GTX 1070/1080) | Medium |
| RTX with 7 GB or more (RTX 5060, 5060 Ti) | Ultra |
| Memory not known (OpenGL) | High |

**Minimum** draws at 50% and upscales (AMD FSR where it's built in), with 512 px textures, short shadows, low
clouds and world detail, no ambient occlusion, screen-space reflections, volumetric light or lens effects, and a
192 MB vehicle budget. More of it is coming for 2 GB cards (smaller shadow maps and cloud targets, a flat cloud
layer, fewer people and cars, less system RAM).
**Low** draws at 77% and upscales, with 1024 px textures, short shadows, low clouds, no ambient occlusion,
screen-space reflections, volumetric light or lens effects, subtle local exposure and a 512 MB vehicle budget.
**Medium** is native size, 1024 px textures, a 768 MB vehicle budget. **High** and **Ultra** are the look the game
was built on. NVIDIA DLSS, Frame Generation and ray-traced shading are greyed out in the menu on cards that
can't run them.

The preset is saved as `graphics.quality` (0 Minimum .. 4 Ultra, 5 Custom). Files from before Minimum came in
have `graphics.preset`, one lower; they load on the same preset. A saved preset (not Custom) is put on
again at every start, so when a preset's settings change in an update, players on it get the new ones.

To try a smaller card on a big one: `--gpu-profile 1050` pretends the card is a GTX 1050 2 GB (the video memory
budget capped at 1,640 MB) and `--gpu-profile 1060` a GTX 1060 6 GB (5,632 MB); neither has DLSS, Frame
Generation or ray tracing, and the memory budget shrinks things as it would there. `--preset 0..4` runs on
Minimum/Low/Medium/High/Ultra for that run only. Textures are built once while loading, at the preset's size; a card
under 3 GB gets 1024 px at most, since 2048 px sets take about 2.7 GB. On a card under 3 GB the game
also keeps memory lean whatever the preset: geometry heaps are made only when a mesh needs room (none made
ahead), one handed-over boat at a time has its full model and none is drawn past 300 m, Teo's hair is only its
light copy (every tenth strand), and the streets with simple buildings reach 320 m instead of 450. Shadow maps are 1024 px a side there,
with the far cascades redrawn every 2-8 frames; at the lowest cloud setting the flat cloud layer stands in for the
volumetric clouds; about a third of the people and moving cars are out; and smoke, fire and spray get two screens of
cover a frame instead of five. Full detail reaches 70 m at the lowest world detail, shadows 200 m, Teo draws his light
body close up, and one handed-over car at a time gets its full-detail model. Trees change level sooner, don't cross-fade and cast their distant shape in
every shadow cascade; the far cascades also wait until the view has moved 5% of their width before they are
redrawn, and leave out anything smaller than about ten of their pixels. A near car body is read in 4-15 m before it is
needed instead of 60, cars wear their light wheels even close up, and a car's full detail is read only once
it has been near for 3 s. Trees, undergrowth and grass are lit with a plant-only build of the scene shader
(bark, foliage and leaf cards only; `REDLINE_PLANT_SHADER=1/0` forces it on or off on any card). Minimum itself draws at 50% with no
depth of field. `tests/PresetChecks.cpp` checks the choices.
