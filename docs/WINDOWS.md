# Testing Redline on your Windows PC

A short, step-by-step guide for building the game on your own PC, plus a
checklist of what to look at on the RTX 5060. Every change to `main` is
already built and tested on a Windows machine in the cloud (the **Build and
test** check on GitHub; see the end of this page), so the build itself should
just work. What the cloud can't check is how it looks and runs on a real
graphics card: that's what the checklist is for.

## 1. One-time setup (skip what you already have)

1. **Visual Studio Community 2022** (free): <https://visualstudio.microsoft.com/vs/community/>.
   In the installer tick **Desktop development with C++**. Nothing else is needed.
2. **Git for Windows**: <https://git-scm.com/download/win> (Next through the installer).
3. **Latest NVIDIA driver** for the RTX 5060 (GeForce Experience / NVIDIA app,
   or <https://www.nvidia.com/drivers>). Direct3D 12 needs a recent one.

## 2. Get the code (or update it)

First time, in **Command Prompt**:

```
git clone https://github.com/fggngnd-dot/Redline.git
```

Already have it? Update instead:

```
cd Redline
git pull
```

## 3. Build in Visual Studio

1. Open Visual Studio → **Open a local folder** → pick the `Redline` folder.
2. Wait for the **Output** window to say *CMake generation finished*. The
   first time it downloads libraries, about 175 MB of textures and about
   330 MB of radio voices, the 53 MB shader compiler (DXC, for Shader Model 6) and NVIDIA Streamline for
   DLSS (a 276 MB download from NVIDIA's GitHub, about 67 MB kept), so give it a few minutes. Streamline
   is never in the repository (NVIDIA's licence); each build fetches it from NVIDIA. Without it the game
   still builds and simply offers no DLSS.
   - If it stops with a download error: **Project → Delete Cache and Reconfigure**.
3. Toolbar: configuration **x64 Release**, startup item **RedlineSandbox.exe**.
4. **Build → Build All** (Ctrl+Shift+B). The first build takes several minutes.
5. Press **Ctrl+F5** (*Debug → Start Without Debugging*) to play.

After a `git pull`, just press Ctrl+F5 again; Visual Studio rebuilds what changed.

> **Play with Ctrl+F5, not F5.** Plain F5 attaches the debugger. Then any
> stop in the debugger (a breakpoint, an error, or pressing **F12**, which
> Windows always turns into "break into the debugger") freezes the game
> window. Use plain F5 only when you are hunting a crash.
>
> If the game ever seems stuck: press **Alt+Tab** or **Ctrl+Alt+Del** (the
> game lets go of the mouse as soon as it loses focus, and its full-screen
> window is never "always on top", so Task Manager comes in front). If
> Visual Studio shows *Break mode*, press **Shift+F5** to stop the game.

## 4. Jump straight to a feature

Two ways, use whichever is quicker.

### A. Double-click a shortcut

After building x64 Release, open the `Redline\tools\windows` folder in
File Explorer and double-click one of these:

| Shortcut | What you see |
| --- | --- |
| `1-play.bat` | The normal game, starting at the title screen |
| `2-crash-demo.bat` | Cars smash into a concrete barrier by the start (soft-body damage, smoke) |
| `3-blackout-night.bat` | Night; a substation trips and its district goes dark, then a crew fixes it |
| `4-police-k9.bat` | 2 wanted stars. Hide and stay hidden: dispatch sends a police dog that follows your trail |
| `5-hud-test.bat` | The HUD test pattern: police glow, a caller, damage arrows, 3D minimap |
| `6-wild-grass.bat` | Wild country: grass, wildflowers, every animal posing in a row |
| `7-night-rain.bat` | Night with wet streets (reflections, city lights) |
| `8-opengl-compare.bat` | The same game on the older OpenGL renderer, to compare if something looks wrong |
| `10-story-out.bat` | The story from the start: the opening mission "Out" (also **STORY MODE** on the main menu) |
| `14-act-one-finale.bat` | Act 1 finale (as if "Loose Ends" were done): "Pop's Truck" starts at Pop's taco truck, then "The Two-Flat" (fire and collapse) starts from its blip |
| `13-act-two.bat` | Act 2 "The Climb" (as if Act 1 were done): "The Regulars" starts at Gus Varrano's club; then "Paper Trail", "Lantern Night", "Fallout" and "Tank Farm" follow from their blips |
| `12-act-one.bat` | Act 1 after "Out" (as if you ran from the bank): the "Calle 26" mission starts at Pop's taco truck |
| `11-side-jobs.bat` | Side jobs unlocked (as if "Out" were done): Esc → **JOBS** for DoorDosh and RideLine gigs, the "A" blip by the jail for Augie Brandt's bail bonds, the "M" blip downtown for Mabel |
| `9-benchmark.bat` | 40-second fly-through of Shy Town, then a speed report (`benchmark.txt`, with CPU and GPU time per section, a stutter line and the worst 10 hitches with their causes; `benchmark.txt.json` for scripts; every run also adds a line to `bin\logs\bench-history.csv`, so you can see how each update changed the speed on your PC): paste it into the chat |
| `18-benchmark-ship.bat` | The same benchmark on the **x64 Ship** build (link-time + profile-guided optimisation; see the wiki's Getting Started page, tools\pgo\train.ps1): run both and paste both reports |

`run.bat` takes any flags, e.g. `run.bat --skip-menu --time 1`. The full list
of flags is at the top of `game/src/main.cpp`.

### B. The dev menu (~ key, in game)

Press the **~** key (also marked **`**, top left, under Esc) while playing
(on a gamepad: hold **Back** and press **Start**).
**Q / E** switch tabs, arrows or mouse pick, Enter to press, **R** resets a
value, ~ or Esc closes it. (It used to be F12, which clashes with the
debugger; F12 now does nothing in the game.)

| Tab | Useful things in it |
| --- | --- |
| **TELEPORT** | Pick a town, landmark or wild-country place and go there; *Back to the start*; *Fly camera here*; *Go to the vehicle showroom* |
| **VEHICLES** | Every vehicle on a list for its class (*Spawn in front of me: Supercars* and so on), *Put me in it, on the road*, *Drive a semi from here*, bicycles and scooters (*Ride it from here*), boats (*Take it out off Navel Pier*), *Go to the showroom* (every vehicle at once in a hall off the map) |
| **SPAWN** | An animal, every species in a row, *Every weapon, full ammo*, *Infinite ammo*, range dummies, a hunting licence, crates and barrels |
| **PLAYER** | *God mode*, *Infinite stamina*, *No injuries*, *No addiction or sickness*, *Max cores*, *All of the above*, *Heal me*, *HUD test pattern*, *Minimap 3D buildings*, test hits (*punched from the left*, *shot from behind*) |
| **STORY** | Start any mission, *Start a new story*, *Give up this mission*, *Autoplay the mission* (teleports through each objective), *Reload mission files*, *Forget every story flag*, *Autosave now* |
| **WORLD** | *Time of day*, *Time scale*, *Wet streets*, traffic / pedestrians / wildlife on or off, *Detection meters*, *Go to the nearest substation*, *Black out this district*, *Blow up its substation*, *Restore all power*, *Freeze streaming* |
| **STRESS TESTS** | *Fly-through benchmark*, *Heavy shootout*, *Car pile-up*, *Body pile-up*, *Explosion chain*, *Night rain, every light on*, *Stop and reset stress test* (stops the test, puts time/weather/traffic back, clears the world), *Clear world* (wrecks, fires, props, bodies, blood, police and wanted level gone; power back on), *Live stats file* |
| **DEBUG** | Shadows, reflections, bloom, ambient occlusion, wireframe, *Performance stats* |

Handy keys any time: **F5** next town/landmark, **F7** next time of day,
**F6** wet streets, **V** fly camera, **M** map. The window's title bar shows
the FPS and video memory used.

## 5. Checklist for the RTX 5060

Tick what works; for anything that doesn't, take a screenshot (Win+Shift+S)
and copy the console text into the chat.

**Start-up**
- [ ] The console says `Renderer: Direct3D 12 on NVIDIA GeForce RTX 5060` (not "Falling back to OpenGL").
- [ ] No "texture missing" / "model missing" warnings in the console.
- [ ] Title screen music plays; menus work with mouse, keyboard and (if you have one) a gamepad.

**Looks (Direct3D 12)**
- [ ] Streets at noon, golden hour, dusk and night (F7): shadows, sky, clouds, fog look right, nothing flickers or is black.
- [ ] Wet streets (F6): reflections and puddles, city lights at night (`7-night-rain.bat`).
- [ ] Wild grass and wildflowers (`6-wild-grass.bat`): grass fades out smoothly in the distance, no hard edge.
- [ ] Distant skyline from the lake or the mountains (TELEPORT tab).
- [ ] Shop interiors and glass windows (walk into the shop in front of you at the start).

**Speed**
- [ ] FPS in the title bar while walking and driving downtown. Note the number.
- [ ] STRESS TESTS → *Fly-through benchmark*: note the FPS it reports.
- [ ] While playing, `out\build\x64-release\bin\logs\live-stats.csv` gets one line a second (FPS, frame-time percentiles, CPU and GPU ms per pass, draws, triangles, VRAM, people, cars, physics bodies, position, heading, stress test). Last session's copy: `live-stats-previous.csv`. Turn off with `--no-live-stats` or the dev menu.
- [ ] Any frame slower than 50 ms writes a `hitch N ms: ...` line to the log and to `live-stats.csv` (event column) naming what the frame was spent on (simulation, streaming, draw list: people / cars / combat / gore / debris, render, present, gpu wait, area preload) and any meshes built for the first time that frame. `live-stats.csv` also counts frames over 33 / 50 / 100 ms each second and the meshes uploaded. `REDLINE_HITCH_MS=30` lowers the bar.
- [ ] Shader + pipeline cache: building in Visual Studio ends with a `Redline shader bake: 30 shaders baked ...` line (every Direct3D 12 shader compiled into `bin\cache\d3d12-shaders`). The first launch then logs `Shaders + pipelines ready in N ms` with the shader cache all hits; the second launch also has the pipeline library as hits and should be much faster. After an NVIDIA driver update it rebuilds the pipeline library by itself once. The same folder keeps every texture set once it has been decoded and compressed (`bin\cache\textures`, about 1.3 GB at the default 2048 px): the first launch after a fresh clone builds them as before, every later launch reads them back (on the cloud test machine: 56 s down to 3 s). The log line `Texture cache: N of 125 sets read back` says how it went. Delete `bin\cache` any time to start fresh (for example after trying other texture sizes); `REDLINE_NO_CACHE=1` turns the caches off.
- [ ] **DLSS** (new): Settings → Graphics → **NVIDIA DLSS** (default *Quality*). The log says `DLSS: ready (Streamline 2.14.16, DLSS 310.x)`; if it says anything else (driver too old, hardware-accelerated GPU scheduling off...), paste that line. With the F12 stats corner on, the **Upscaler** line shows `DLSS Quality, 1707x960 -> 2560x1440` (render size -> window), and the GPU ms line has a `DLSS` pass (about 0.5-1 ms at 1440p). Check, at each mode (DLAA, Quality, Balanced, Performance, Ultra Performance): (1) the picture is sharp and steady standing still: no shaking, no "screen door", fine textures (signs, number plates) crisp; (2) turning the camera fast and driving past things leaves no smears or ghost trails, the sky and clouds included; (3) thin wires, fences and grass don't crawl. If everything shimmers or shakes slightly standing still, the jitter direction is off: try `set REDLINE_DLSS_JITTER_SIGN=1,-1` (the old setting before 12-25; also `1,1` and `-1,-1`; the default is `-1,1`) before starting and say which one is steady. Smoke, flames, rain and snow are drawn into a layer of their own and laid over DLSS's picture (they have no motion of their own, so DLSS smeared them): check a car fire or falling snow for a square smudge round it; `set REDLINE_DLSS_PARTICLE_LAYER=0` puts them back into DLSS's input to compare. If textures flicker or moiré, try `set REDLINE_DLSS_MIP_BIAS=-0.5` (default is about -1.6 at Quality). `--dlss off|dlaa|quality|balanced|performance|ultra` sets it from the command line; `REDLINE_NO_DLSS=1` never loads NVIDIA's DLLs. Compare FPS against *Off* (temporal AA) in the same spot with `9-benchmark.bat`: the report and its JSON now name the upscaler.
- [ ] **DLSS Frame Generation + Reflex** (new): Settings → Graphics → **DLSS Frame Generation** (*2x*; 3x and 4x need an RTX 50, which your 5060 Ti is) and **NVIDIA Reflex** (*On*). Switching Frame Generation on or off blinks the window once (the swap chain is made again, NVIDIA's rule); the log says `Swap chain remade for DLSS Frame Generation`. The F12 corner has a **Frame Gen** line: `2x (up to 4x), N frames shown, Reflex on`; it says `paused` in menus and the pause screen (on purpose). Turn vsync **off** for the first try (Frame Generation paces frames itself; NVIDIA recommends driver-level vsync with G-Sync instead). Check: (1) the FPS counter in the NVIDIA overlay or PresentMon roughly doubles/triples; (2) the HUD, minimap and text stay sharp while driving fast (no wobbling letters: that is the HUD-alpha layer working); (3) no flashing on camera cuts, opening the map, or resizing the window; (4) motion blur feels the same as without it. If anything breaks, the log has a `DLSS Frame Generation failed (...)` line: paste it. Flags: `--frame-gen 1-4` (frames shown per drawn one, 1 = off), `--reflex 0|1|2`.
- [ ] **Crash reports** (new): the game now keeps a log at `bin\logs\redline.log` (the run before as `redline-previous.log`), and if it ever crashes it writes `bin\crashes\crash-<date>-<time>.txt` (what happened, the call stack with function names and lines, your graphics card, Windows version, memory, where you were in the world, the last 200 log lines) plus a `.dmp` minidump, and shows a box saying where. Graphics-card crashes ("device removed") also write `gpu-crash-<time>.txt` with which GPU work was running (Windows' DRED breadcrumbs). Nothing is sent anywhere. Try it: dev menu (`~`) → STRESS TESTS → **Crash test**: the game closes with the message box, and the report names `redline::crash::test` near the top of the call stack. Next launch, the log's first line says the last run crashed. To open a dump: Visual Studio → File → Open → the `.dmp` → *Debug with Native Only* (with the build's PDBs). When you hit a real crash, send the `crash-*.txt` (and the `.dmp` if asked).
- [ ] **Hitch-free streaming + video memory budget** (new): drive fast down a long street (any fast car, 150+ km/h) and fly low over downtown (`V`). The city should be built ahead of you, with no frame spikes when new blocks appear and no grey gaps. With the `~` dev menu open, the stats list has two new lines. **VRAM** shows usage against Windows' budget (about 7.4 GB on an 8 GB card) and the *target* under it. It also shows how much streamed geometry sits in its heaps, what is uploading, and copies in flight. **Streaming** shows *holes* (chunks near you with nothing drawn: should stay 0 except the first second), the worst main-thread *upload* in ms (should stay under ~1 ms; it used to be 10-50 ms per new chunk), copies waiting, the *cache* of blocks you just left, and *detail reach* (100% unless the card is nearly full). Drive away from a spot and back again: the blocks come back at once (cache *hits* go up). `bin\logs\live-stats.csv` gets the same numbers each second (columns `stream_*`, `geometry_*`, `copies_in_flight`, `copy_waits`). If `copy_waits` is ever above 0, or anything flickers or shows garbage triangles as blocks appear, paste the log. `set REDLINE_NO_COPY_QUEUE=1` turns the new path off, for comparison.
- [ ] **DirectStorage texture loading** (new): the console / `bin\logs\redline.log` says **DirectStorage: ready (GDeflate)** at start (`dstorage.dll` and `dstoragecore.dll` sit next to the game after CMake configure). The *first* start after this update builds the new cache: a line **DirectStorage cache: N texture sets saved (... MB, GDeflate to ... MB)** (a few extra seconds, once; the files go to `bin\cache\textures-d3d12`, about 0.9 GB). From the *second* start: **Texture cache: ... N left to the renderer's own cache** and **Textures: ... N by DirectStorage (... MB read, ... s), 0 from the CPU**. Please paste both lines from the second start, and the *ready in* seconds next to it. Every surface must look exactly as before (no black, garbled or blocky textures, right mip levels far away). `set REDLINE_NO_DIRECTSTORAGE=1` loads the old way, for comparison. If it ever warns *reading those textures on the CPU instead*, paste the line.
- [ ] **Multithreaded command recording + async compute** (new): with the `~` dev menu's stats open, a **Command recording** line shows how long the frame took to record (ms), how many command lists it was sent as (6-8), *shadows + probe on workers*, and *cluster culling on async compute*. Drive and fly downtown. Shadows, the reflection probe (reflections in windows and car paint) and the city itself must look exactly as before, with no flicker, no missing shadow cascade for a frame, and no holes in walls or roads when you spin the camera. Compare FPS and the *render* CPU time with `set REDLINE_NO_PARALLEL_RECORD=1` (everything recorded on one thread) and `set REDLINE_NO_ASYNC_COMPUTE=1` (culling back on the graphics queue). Same picture all ways. `live-stats.csv` columns `record_ms`, `command_lists`, `async_compute`.
- [ ] **CPU: Teo's body on worker threads** (new): Teo's skinning, grime and vertex packing now run on several cores. He must look the same, with no torn or jittering body, hair or clothes, especially while running and in cars. Compare with `set REDLINE_NO_PARALLEL=1`. In the benchmark report the *draw list* CPU time should be clearly lower than before (the `dl: Teo: ...` lines break it down).
- [ ] `9-benchmark.bat`: paste the report it prints (FPS, draw calls, CPU time per section).
- [ ] ~ → DEBUG → *Performance stats*: the corner shows draw calls, how many are instanced, and CPU ms per section.
- [ ] Same corner: a **GPU ms** line (time per pass on the graphics card: shadows, scene, ambient occl., ...) and an **Occlusion** line (meshes hidden behind buildings). Both new; if either is missing, say so.
- [ ] Settings → Graphics → *Temporal anti-aliasing* (on by default): edges and far windows should stop shimmering when you drive. Look for smearing behind moving cars or people (then try it off and say which looks better).
- [ ] `bin\logs` / the console says **Shaders: Shader Model 6.0 (DXC …)** at start (needs `dxcompiler.dll` + `dxil.dll` next to the game; set `REDLINE_SHADER_COMPILER=fxc` to force the old Shader Model 5.0 path and compare). Same picture both ways.
- [ ] Settings → Graphics → *Ray-traced shading (experimental)*: the console says **Ray tracing available (DXR 1.1)**; shade under parked cars, in doorways and under awnings gets deeper and stays put when you turn the camera (screen-space AO fades at screen edges). Note the frame-rate cost.
- [ ] ~ → STRESS TESTS → turn *Occlusion culling* off and on while looking down a street: nothing should pop in or vanish, only the triangle count changes.
- [ ] Virtual geometry G1 (clusters): ~ → DEBUG → *Performance stats* shows a **Clusters** line (how many pieces of the city were drawn, skipped off screen, facing away or hidden, and the triangles saved). ~ → STRESS TESTS → turn *Cluster culling* off and on downtown: nothing may pop, flicker or show holes, only the triangle count and FPS change. Note the FPS both ways (`--no-clusters` turns it off from the start).
- [ ] Virtual geometry G2 (GPU cluster culling, on by default): *Performance stats* shows a **GPU clusters** line (pieces drawn in the first and second pass, skipped off screen, facing away or hidden). Spin the camera fast round a street corner and run out from behind a building: nothing may be missing for a frame (no holes or late pop-in of walls or road). ~ → STRESS TESTS → *GPU cluster culling* off = the CPU culls instead: same picture; note the FPS and the GPU **scene** time both ways (`--no-gpu-culling` starts with it off).
- [ ] Virtual geometry G3 (detail levels, on by default): the first launch after updating is a little slower to fill in the city (each chunk's simpler levels are built once, then kept in `cache/geometry` next to the game, a few hundred MB at most); the second launch should stream as fast as before. Fly up over downtown (V) and look across the city: no holes, dark blotches or wobbling walls on the buildings, nothing that changes when you move slowly towards a tower. ~ → STRESS TESTS → *Cluster detail levels* off = the original triangles everywhere: the picture must look the same; note FPS and the GPU **scene** time both ways (`--no-cluster-lod` starts with it off). *Performance stats* → Clusters shows "other level" (pieces drawn at another level instead).
- [ ] Neon signs (`tools/windows/17-neon-wall.bat`, or ~ → WORLD → *Neon wall here*): at night on a wet street the wall at the end of the block shows glowing glass tubes in their colours (not washed white), a gold marquee with two rows of chasing bulbs, a red "NO" that mostly stays dark and struggles on in fits (with a faint electric fizz), a flickering Q in LIQUORS, a dead W in PAWN (pale glass, unlit), a buzzing EAT (walk up close: a thin transformer buzz). The wet road in front carries long coloured streaks of each sign. Walk 100 m away: the letters stay readable lines of light, they don't break up into dots. Note the FPS with the wall in view.
- [ ] Video memory in the title bar stays under the budget (8 GB card).
- [ ] V-sync on and off (Settings → Display): no tearing with it on, higher FPS with it off.

**Features**
- [ ] Crash demo (`2-crash-demo.bat`): cars crumple, panels hang off, smoke rises.
- [ ] Blackout (`3-blackout-night.bat`): the district's windows and street lights go out, then come back.
- [ ] Police dog (`4-police-k9.bat`): hide, wait; the K9 unit arrives and the handler talks on the radio.
- [ ] Police radio calls show as subtitles over real radio key-up, static and squelch (no synthetic voices); call log with **O**.
- [ ] HUD (`5-hud-test.bat`): bars top left, stars and money top right, compass, minimap, edge glows, damage arrows.
- [ ] Reflections: parked cars, shop windows and wet streets mirror the buildings and street around them (not just the sky). The dev menu (~) DEBUG > *Scene probe* turns it off to compare; the stats show "Reflection probe: N faces" and the GPU line a "reflection probe" time.
- [ ] Full map (**M**): drag, zoom with the wheel, right-click for a waypoint.
- [ ] Sound: footsteps, car engines, gunshots, crashes (all through your speakers/headset).
- [ ] Gamepad: driving and on foot, rumble.

**Story, missions and saving**
- [ ] Main menu → **STORY MODE**: "Out" starts at Crook County Jail with cutscene bars, a title card and Ozzie's phone call (voiced, subtitles).
- [ ] The objective shows along the bottom, a gold route on the minimap, a gold ring and light on the ground where you're going.
- [ ] Steal any car, drive to the Mill Ave garages, get in Teo's own car, pick up Ozzie and Roz (blue arrows over them; they walk to the car and get in).
- [ ] At the bank: wait, then the choice (press **1**, **2** or **3** before the bar runs out). The police come; lose them; drop the crew off; **MISSION PASSED** and the money.
- [ ] Wreck the car or get killed mid-mission: **MISSION FAILED**, **Enter** retries from the last checkpoint, **Backspace** gives up.
- [ ] Pause → **SAVE GAME** to a slot, then **LOAD GAME** it back: same place, money, weapons. (Saving is refused during a mission or while wanted.)
- [ ] Quit and restart: the main menu shows **CONTINUE**, which loads the newest save. Saves live in `%APPDATA%\Redline\saves`.

**Act 1 after "Out"** (`12-act-one.bat`)
- [ ] The "C" blip by the La Villita soccer park: Pop at his taco truck says something different depending on how "Out" went; Chuy rides with you to take back a lowrider; the choice at the end (join / not yet / never).
- [ ] Then the "Loose Ends" blip at the Mill Ave garages: a phone call from the teller (if you ran), Ozzie warning about Unit 9 (if you shot), or reporter Lena Shaw (if you took a hostage). The getaway car ends in the crusher.
- [ ] Gamepad: the d-pad picks a choice (left 1, up 2, right 3, down 4); after MISSION FAILED, A retries and Y gives up.
- [ ] Voices: Chuy, Pop and the teller sound different from Ozzie, Teo and Roz (they're pitched versions of the same voices).

**Cinematic camera** (`10-story-out.bat`, `14-act-one-finale.bat`, `13-act-two.bat`)
- [ ] Cutscenes look shot on a moving camera: a slow crane shot outside the jail in "Out", then a handheld close-up on Teo during Ozzie's call. Gentle sway, never jittery.
- [ ] Talk scenes without hand-placed shots cut between the speakers over each other's shoulder, and the people stay on the same sides of the screen.
- [ ] Faces are sharp and the background is soft in close-ups (depth of field; Settings > Graphics > Depth of field turns it off). 2.39:1 bars, a little film grain.
- [ ] "The Two-Flat": the building's fall is shown from across the street, then the camera glides back. "Tank Farm": the blast from down the street. "Fallout" (Combine, tail missed): close shots of Roz and Teo before she is shot.
- [ ] Settings > Gameplay > Camera shake at 0 stops the sway (and Accessibility > Reduce motion turns off all shake and action cameras).
- [ ] Shake: a blast, a building coming down or the propane tank going up shakes the camera (a far blast a moment after you see it); a hard crash jolts it; a little road buzz above ~90 km/h.
- [ ] Action cameras (Settings > Gameplay: Off / Rare / On): bring down a building (dev menu WORLD) or ram a car at speed and the camera cuts to it for a second or two, sometimes in slow motion, then comes back. Moving the mouse, clicking or Space ends it early. Never twice within 20 s.
- [ ] Hold **N** while driving: the cinematic camera cuts between angles on your car every 4-8 s; let go to get the normal camera back. The car should keep crossing the screen the same way.

**Act 1 finale** (`14-act-one-finale.bat`)
- [ ] "Pop's Truck": drive Pop home. A Civic follows you; look back at it for a second or two (camera on it, closer than ~70 m) and "SPOTTED" shows with a blip on it.
- [ ] "The Two-Flat": Pop's building is on fire when you get there. Get Mrs. Ruiz and the kid out the door before the timer runs out, get clear, and the building comes down. Catch the arsonist, then choose who deals with him.

**Act 2, "The Climb"** (`13-act-two.bat`)
- [ ] "The Regulars": Gus Varrano at the 11th Ward Regulars Club sends you to Bridgehill Hardware; the building next door comes down (a real collapse) before you go in. Lean on the owner, pay him off yourself, or tip him off. Roz calls after.
- [ ] "Paper Trail": Roz goes into the Rivermark Grand Hotel while a countdown runs; sometimes hotel security comes to the car. She comes out with the Redline Plan and the cops on you. Keep it or sell it to Gus.
- [ ] "Lantern Night" (at night): drive Nicky to the Merchants' Association Hall. Burn it (a building nearby should catch fire and the fire dept come) or warn Auntie Mei Lun and fight Nicky.
- [ ] "Paper Trail": a grey Trailmaster (Unit 9) follows you after the cops; look back to spot it.
- [ ] "Fallout": if you burned the hall, a grey Trailmaster tails you to the Bronze Hill Rec Center. Spot it and ram it and Roz lives (then leaves for the FBI); miss it and she is shot. If you warned Mei, the scrap yard blows up, Chuy is shot and you fight two Combine men.
- [ ] "Tank Farm": fight the two guards at the Rapid Fuel on 79th, set the pumps on fire, then blow it now or clear the street first; get clear before the propane tank goes up.

**Side jobs** (`11-side-jobs.bat`)
- [ ] Esc → **JOBS**: DoorDosh "Hot food run" and RideLine "Pick up a fare". Each run picks new places and a new stranger.
- [ ] DoorDosh: a countdown under the compass once the food's picked up; late = failed, early = a bigger tip.
- [ ] RideLine: the fare walks to your car and talks; one kind is in a hurry (timer + tip), one has a "package".
- [ ] Brandt Bail Bonds ("A" blip, for Augie, down the block from Crook County Jail): the skip gives up, runs (chase them on foot and grab them) or fights (put them down). Bring them to the jail in any car for $2,400, or dead for $600.
- [ ] "Two-Wheel Mabel" (the "M" blip at the Printers Row Diner): take or refuse her bet, drive her old car through her route against her times without wrecking it.

### Tuning cars (handling file)

Every car's engine, gears, brakes, springs, grip, drag and tyres are in `assets\handling\handling.txt` in your clone. Open it in any text editor while the game runs, change a number (say `engine_torque` under `[car Halden Brawler]`), and save: within a second every car of that model drives with it, yours included. Mistakes (a typo'd key, a word where a number goes) are listed in the log and the line is skipped. Mass, centre of mass, suspension travel and `drive` apply to cars spawned after the change. Tyres are the `[tyre ...]` sections: grip against slip, so a car's tyre can be swapped with one line (`tyre = performance`). Dev menu > WORLD > Reload handling reads it again by hand. Changes are kept by git like any other file.

- [ ] Edit `engine_torque` for the car you're driving, save: it pulls harder at once (a toast says HANDLING RELOADED).

**Crash strength.** Each car also has `crumple_strength` (how hard its front and rear crumple zones are to fold) and `cabin_strength` (how well the cabin holds its shape around you). 1 = as built, 2 = twice as stiff. They apply to cars that haven't crashed yet.

**Crash damage that reaches the drivetrain.** A hard enough hit now does more than dent the car. A message tells you each one once:
- a split radiator leaks coolant (steam from the bonnet); keep driving and after about two minutes the engine overheats and loses power, then seizes;
- an engine shoved back into the gearbox strips the top gears and makes the clutch slip;
- a wheel knocked far out of line snaps its drive shaft (a front-wheel-drive car with a front shaft gone just revs; an all-wheel-drive one limps on the other axle);
- front wheels pushed back bend the steering (less lock);
- the footwell or pillars pushed in hurt your legs (a broken leg is possible), on top of the usual crash bruises.

- [ ] Hit a wall nose first at about 60 km/h, then drive on: steam, "Radiator's split", and after a couple of minutes "Engine's overheating" and less pull.
- [ ] Clip a front corner hard in a front-wheel-drive car: "A drive shaft snapped", and the engine revs without moving.

**Street clutter and weather fog (perf step 8).** City gutters now have litter (paper, cups, cans, bottles, bags, takeaway boxes, cigarette butts, drifts of leaves), with a little on the sidewalks. There's more downtown and in the industrial south, and less in the bungalow streets. When the wind picks up, loose sheets of paper and cups blow along the street. The fog follows the sky: grey days are hazier, rain thickens the haze, and low cloud comes down onto the Ironback Mountains in a downpour. At night or dusk, and most after rain, mist lies in the low ground. `--no-clutter` turns the litter off.

- [ ] Walk a downtown street: litter along the kerbs, nothing floating or sunk into the road, and paper skittering in a gust.
- [ ] `--time 3 --wet`: a low mist in the streets with halos round the lamps.

**Who's out, where and when (perf step 9).** How busy the sidewalks are, who is out and what they get up to now follow a population table by kind of district and hour, in `assets/population/population.txt`. Office workers fill downtown in the morning and at lunch, older people keep to the neighbourhoods and parks in the day, joggers come out early and after work, the industrial streets empty at night, and the whole city thins out after midnight. Edit the file while the game runs and the streets change within a second (or dev menu WORLD > Reload population). Streets also have scenario points, worked out from the street furniture and shop fronts: people walking by step over to make a call at a payphone, read the papers, post a letter, feed a meter, look in a shop window or sit on a bench (they sit down properly now), have a smoke by the dumpsters in working hours, or a smoke and a beer outside the diners and corner stores at night. People also step aside for an ambulance that wants to get through, and wait at the crossing for a siren.

- [ ] Stand on a downtown corner at 8-9 AM and again at 3 AM: a busy, suited crowd, then a few stragglers.
- [ ] Watch a payphone, a bench or a shop window for a minute: someone stops to use it, then walks on.
- [ ] Change `people=` for `[downtown]` in the file while playing: the streets fill or empty.

**People react to what happens around them (perf step 10).** Things worth noticing now go out to everyone nearby: a crash, a horn, a siren, a car on fire, a fight, someone lying hurt or dead, a car driving on the sidewalk, a flashy car going by, Teo running past or flailing on the ground. Each person picks how to react by the kind of person they are: a glance, stopping to watch, filming it on their phone, a remark (shown as a subtitle), backing away or running. Nosy people walk over to someone who's hurt and call it in. People already sitting or busy only look up. On foot, **H** greets whoever is nearest in front of Teo, and **Shift+H** needles them instead: older people shrug it off, timid people back away, most people get cold or insult him back, and a hothead needled twice squares up for a fist fight. H is still the horn in a car.

- [ ] Crash a car on a busy street: people stop, film, comment, and some back away.
- [ ] Walk up to someone and press H: they answer (subtitle at the bottom).
- [ ] Press Shift+H at the same person twice: they insult Teo back, back off, or start a fight.

**Weather (weather overhaul W1).** Kaskaw now has weather of its own. Each day has a kind of weather for the whole island (fair, overcast, showers, a rainy front, thunderstorms, a squall line, fog, lake effect in the cold months, a tropical storm in late summer), changing every so often and always easing through cloud before rain. Storms are places: a thunderstorm is a few kilometres across, grows, pours with lightning and a gust front ahead of it, drifts east with the wind and dies away, so one side of the island can be stormy while the other is sunny. Storms like to start over the Ironbacks in the afternoon. The streets soak in rain and dry out afterwards. The weather clock runs 8x game time (a storm lasts 4-8 minutes of play). Dev menu WORLD: *Weather* (pick one), *Thunderstorm on me*, *Supercell on me*, *Skip an hour of weather*, *Hold the weather still*; *Rain* now forces rain on top of the weather. Flags: `--weather thunderstorms` (or fair, rainy, squall, fog, lake, tropical...), `--storm-here`, `--supercell-here`, `--weather-speed S`, `--weather-freeze`, `--weather-skip S`, `--month M`.

- [ ] Dev menu WORLD > *Thunderstorm on me*: it gets dark and pours within seconds, lightning flickers, the trees thrash, and over a few minutes the storm drifts off east and the sun comes back while the road stays wet.
- [ ] Leave the game running on *Thunderstorms* for 10 minutes: storms come and go by themselves.
- [ ] Save in a storm, load: still storming in the same place.

**Storm sky and rain murk (weather overhaul W2).** Under a storm the sky closes into one low, dark blue-grey dome like a real thunderstorm (green only under a strong supercell, the sky before a tornado: `--supercell-here`), the cloud base drops to a few hundred metres and storm towers reach 7+ km. Rain now hides the distance by how hard it falls (about 800 m of sight at 50 mm/h, like the storm reference; things 150 m off are half gone), in grey, so you can still see the road ahead. In a downpour the road runs with a sheen of water and puddles; wet grass and trees only darken (no more frosty white leaves). Steady rain gets a milder grey deck. Lightning lights the cloud from inside. Rain streaks are fainter: in heavy rain you see murk and colour more than drops.

- [ ] *Thunderstorm on me* on a country road: dark blue-grey (green only with *Supercell on me*), utility poles fading out by ~150-300 m, road shiny with water, no white leaves, no shadows.
- [ ] *Weather: Rainy*: a grey deck, wet road with puddles, distance a bit soft but clear.
- [ ] Look up in a storm: a low, dark, lumpy cloud base (Direct3D 12 shaders are only checked by the WARP CI frames so far).

**Rain sheets and spray (weather overhaul W3).** Heavy rain comes in sheets: curtains of heavier and lighter rain that the wind sweeps past, so the murk shifts and drifts instead of sitting still. Rain bouncing off the ground hangs as a low splash mist over roads and fields further off. Cars near you throw up grey spray behind their tyres on wet roads (more on flooded roads, more the faster they go).

- [ ] In a storm, watch down a long road for 20 seconds: patches of heavier rain drift across with the wind.
- [ ] Drive at 60+ km/h on a soaked road in a storm: spray plumes behind the wheels; none on a dry road.

**Weather sounds (weather overhaul W4).** All real recordings (Freesound CC0): a gentle residential rain, a heavy city downpour, rain on the leaves among trees, rain drumming on the roof while you're in a car, rain at the window indoors, storm wind that rises with the wind speed, and thunder for every lightning flash, arriving late by the distance (a sharp crack close by, a long roll far off). Heavy rain quiets the birds.

- [ ] *Thunderstorm on me*: count the seconds between a flash and its thunder; far flashes rumble low and late, close ones crack almost at once.
- [ ] Get in a car in the rain: the rain becomes drumming on the roof. Walk into a building: rain at the window.
- [ ] Rain, then fair weather: the rain sound fades out as the storm moves off.

## 6. The automatic Windows check

Every pull request and every change to `main` runs **Build and test** on
GitHub (see the *Actions* tab of the repository). On a Windows machine with
Visual Studio it:

1. configures exactly like Visual Studio does (`x64-release` preset) from a fresh clone, downloading the textures and voices;
2. builds everything with MSVC;
3. runs every `Redline*Checks.exe` test program (physics, driving, traffic, services, wildlife, map, body, motion, crashes, stealth, gore, HUD);
4. starts the game on Direct3D 12 with Microsoft's software renderer (WARP, since the cloud machine has no graphics card) and saves screenshots of a few scenes: download them from the run's **windows-frames-1**, **windows-frames-2** and **windows-frames-3** artifacts.

A Linux job builds and runs the same tests with GCC.

What it can't tell you: real speed, how the NVIDIA driver behaves, sound
through real speakers, and gamepads. That's what the checklist above is for.
