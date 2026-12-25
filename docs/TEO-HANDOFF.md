# Teo's new body: handoff to the main game

For the Claude who puts Teo into the main game. Written 2026-12-24, against
`main` at `e19929fc`.

> **Update:** Mara is finished now. Her branch, `claude/project-thread-kapupb`,
> holds all of this as well. To put both in, merge that one and read
> [MARA-HANDOFF.md](MARA-HANDOFF.md) after this note.

**Branch:** `claude/project-thread-ii85rx`. It is Teo's finished work
(`claude/project-thread-ka2xic` at `4cca9cc7`) plus Teo's part of the
shoelace fix from `f3a0a976`. Mara, the second character, is not in it: don't
merge `claude/project-thread-kapupb` for Teo's sake.

It has not been merged with `main`. 15 files conflict, listed below.

## What he is

A character pack called `teo2`, beside the old `teo`:

- `assets/characters/teo2/` (72 MB): `teo2.char`, `teo2.body` (mesh, bones,
  32 expressions, every hair) and his texture sets.
- `tools/characters/sculpt/`: the Python that makes him. The game never needs it.
- He wears jeans, tee, bomber and trainers as part of his own mesh.

See him: `RedlineSandbox --player-pack teo2`. Without that option the branch
still plays the old Teo.

**To make him the default**, change `m_playerLook` in `game/src/Simulation.h`
(`l.pack = "teo"`) and do what the `--player-pack` block in `main.cpp` does:
set the hair colour from the pack (`hairColour`), `groom = true`, and clear the
outfit. Keep the old `teo` pack: street people wear its clothes when the
`street` wardrobe is missing, and `RedlineCharacterChecks` tests it.

## What the main game needs for him to look right

| Piece | Where |
| --- | --- |
| Reading the pack | `OwnBody.*`, `HumanBody.*`, `HumanDetail.*`; `*.body` in `cmake/RepoAssets.cmake` |
| Strand hair (GPU skinned) | `HairStrands.*`, `HairSim.*`, the strand code in both shader files, the strand mesh in `main.cpp` |
| Wrinkles, blood flow, thin skin | `SkinDetail.*`, `skindetail::` in `Mesh.h`, `colour.w` in `packVertices` |
| Face, eyes, talking | `FaceSim.*`, `VoiceFace.*` |
| Jacket folds | `findFolds` / `updateFolds` in `ClothSim.*`, `clothFold` in the shaders |
| No smearing as he moves | `Mesh::trackMotion`, `MeshInstance::previousBones`, vertex slot 3 (`MOVED`), `TaaPS` |
| Stance, walk, jog, stops, turns | `Player.cpp`, `Motion.cpp` |
| Skin, hair, eye and cloth light | `D3D12Shaders.inl`, `GLShaders.inl` |

## What else these changes affect

**Everybody on foot**
- Walks and idles stand on the ground with straighter knees (they hovered
  about 5 cm); runs come down about 10 cm (`Motion.cpp`).
- Hair travels with the head instead of being combed back by a steady walk
  (`HairSim.cpp`).
- Skin: softer sun shadows, no street mirrored in skin seen edge-on, no shine
  in pores. Clothes take their surroundings as a broad wash.
- Street people wear a new wardrobe, `street` (shirts, chinos, shorts,
  sweatshirts), instead of Teo's old clothes (`Pedestrians.cpp`).

**The player, whichever pack he wears**
- Standing, arm swing, jog, stops and turning (`Player.cpp`). Where he goes is
  unchanged.

**The whole picture (Direct3D 12)**
- Normal maps were lit inside out; that is fixed, so relief on every surface changes.
- Temporal anti-aliasing follows moving things, and its blend and sharpening changed.
- The surface buffer is 32-bit floats and the motion buffer has four channels:
  more video memory.
- Town lawns no longer draw as flat neon green. `main` has its own fix.

**The old `teo` pack** was rebaked (skin, clothes, brows), so he looks a little different too.

**Also on the branch, not needed for Teo**
- `heroine` (24 MB, vvslov's own character; some of her clothes are CC BY and
  credited in `assets/CREDITS.md`) and `street` (25 MB). Both load at start-up.
  To leave them out, take them off the list in `characterPackNames()`
  (`HumanDetail.cpp`); street people then go back to Teo's old clothes. Drop
  their README shots as well.
- `--hidden`: runs with no window. Useful for tests on vvslov's PC.

## Conflicts with `main`

From a trial merge that was not kept, resolved or compiled.

| File | What to do |
| --- | --- |
| `engine/.../Parallel.h`, `Parallel.cpp` | Both sides wrote a thread pool. Keep `main`'s. Turn Teo's `parallelRanges(count, grain, f)` into a small wrapper over `parallelFor`, or change its callers. |
| `engine/src/Skinning.cpp`, `game/src/CharacterGrime.cpp` | The same loops made parallel twice. Keep `main`'s. |
| `engine/include/redline/Mesh.h`, `engine/src/Mesh.cpp` | Keep both: `main`'s `resident()`, prepared uploads and live-mesh list, and Teo's `trackMotion()`. |
| `D3D12Renderer.h` | Keep both sets of declarations. |
| `D3D12Renderer.cpp` | `updateVertices`: keep `main`'s `packVerticesParallel`, then Teo's motion code after it. `drawBatches`: keep `main`'s version, which takes a command list, and add Teo's slot 3 binding **on that command list**, reset at its end. |
| `D3D12Shaders.inl` | Three places. Vertex outputs: keep both. Indoor light: keep `main`'s `localLightsOf` line, then Teo's `strandRibbon` block, which must still replace the colour for hair. `TaaPS`: see below. |
| `GLShaders.inl` | Vertex outputs and inputs: keep both. |
| `game/src/main.cpp` | Window title and `.visible = !opt.hidden`: keep both. Teo's drawing block: keep `main`'s `drawLap` lines and add `updateFolds`, `applySkinDetail`, `trackMotion` and the strand mesh. |
| `game/src/HumanDetail.cpp` | Keep `main`'s `fifties_*` packs and Teo's `bodyFile` branch and `bakeSkinDetail()` (after every pack is registered). Both sides added wardrobe-only packs: keep one. |
| `game/src/WorldMeshes.cpp` | Same lawn fix twice. Keep `main`'s. |
| `assets/CREDITS.md`, `tools/readme/shots/30-people.txt` | Keep both sides' lines. |

**`TaaPS` needs a decision by eye.** `main` (#292) blends 0.9 to 0.8 and gives
back detail only where the history agrees, to stop pale grain. Teo's version
blends 0.95 to 0.85 and sharpens only the new frame, so his hair and skin stay
sharp. Check both his hair in motion and #292's bright surfaces.

**Problems git will not report**
- `engine/CMakeLists.txt` merges cleanly but lists `src/Parallel.cpp` twice.
- `main` records shadow cascades on worker threads. Anything that binds vertex
  slot 3 must do it per command list.
- Textures: `main` logged 155 sets (1,655 MB) in its last release run here;
  this branch logs 163 (1,741 MB) from an older base. The cap is 256 sets, and
  a set past it is left out with only a warning. Check the count and the 8 GB
  budget after merging.

## Known small flaws

- Standing still, a thin strip of his right hem is caught in his laces.
- In one walking frame there is a tiny white speck on the hem.

## Not done or not checked

- Frame rate has not been measured since the last hair and shader changes.
- He has only been seen with temporal anti-aliasing. DLSS fails to start on this
  older base (`eUseFrameBasedResourceTagging`; fixed on `main` in `b6b165e2`), so
  check his hair and face with DLSS on after merging.
- Indoors was checked in one room only (the corner store).
- Street people running with the lowered runs were checked in code, not seen.
- His clothes are part of his mesh, so `--outfit` and changing clothes do
  nothing to him, and neither do haircuts. Tattoos on him were not checked.
- He has no recorded lines in the repo; vvslov has still to choose his voice.
  `VoiceFace` stays idle until there are takes in `assets/voice/teo`.

## Checks on this branch

Built from this branch on vvslov's PC (Windows, x64 Release, Direct3D 12) on 2026-12-24:

- `RedlineCharacterChecks`, `RedlineHairChecks` and `RedlineMotionChecks` pass.
- Hidden runs load `teo2` and draw him standing, up close, at the feet and walking.
- Against `4cca9cc7`, only his two shoelace meshes differ in `teo2.body`.
- The shoelace scripts (`shoes.py`, `wardrobe.py --relace`) were carried over by
  hand and only checked to compile; the finished `teo2.body` was not rebuilt with them.
- The OpenGL renderer and Linux were not run.

After merging, run the same three checks again and look at him on foot, in the
jog, talking, indoors and at night. On vvslov's PC always pass `--hidden`:
no game windows may open on their screen.
