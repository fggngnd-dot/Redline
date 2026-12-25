# Mara: handoff to the main game

For the Claude who puts Mara into the main game. Written 2026-12-24, against
`main` at `9f33caa2`.

**Branch:** `claude/project-thread-kapupb`. It holds Mara **and all of Teo's
package** (`claude/project-thread-ii85rx`), so one merge brings both. Read
[TEO-HANDOFF.md](TEO-HANDOFF.md) first: Mara stands on his body, hair, face and
shader work, and everything in that note applies here too.

vvslov has approved her. **Leave her face, lips and smile exactly as they are.**

## What she is

A second character pack, `mara`, beside `teo2`:

- `assets/characters/mara/` (71 MB): `mara.char`, `mara.body` and her texture sets.
- `tools/characters/sculpt/`: the Python that makes her (`person.py`,
  `REDLINE_PERSON=mara`; `build.sh` runs every step). The game never needs it.
- She wears a black bomber, rust top, jeans and trainers as part of her own mesh.

See her: `RedlineSandbox --player-pack mara`. That option is the only way to
play her so far. There is no menu or story switch, and she is not a pedestrian:
her size, walk and hands are wired up for the player only.

**Teo stays the default player** unless vvslov says otherwise.

## What she needs beyond Teo's package

| Piece | Where |
| --- | --- |
| Her size: 1.70 m, 59 kg, narrower shoulders | `HumanoidRig` (third argument), `Simulation` constructor, `characterBuild()` in `HumanDetail.*` |
| Her walk, and quicker steps at a jog | `Player::stroll`, `Player.cpp` |
| Jacket and trouser hems that stay outside what is under them | `findHem`, `findLegHems`, `keepHem` in `ClothSim.*`; called from `OwnBody.cpp` and `main.cpp` |
| Softer empty hands | the `looseHands` block in `main.cpp`, after `playerGrips.pose` |
| Resting lids and mouth, no fold lines round the mouth | `FaceSim.*`, `SkinDetail.cpp` |
| No contact shadows on her skin up close | `MeshInstance::params.w = -1`, `D3D12Shaders.inl` |

All of it is switched on by lines in `mara.char`. Without those lines the
defaults are the old values, so Teo and everyone else stay as they were.

## Conflicts with `main`

A trial merge (not kept, resolved or compiled) conflicts in the **same 15
files** as Teo's package. Follow the table in his note. Only `main.cpp` has
lines of hers inside the conflicts:

| Place in `game/src/main.cpp` | What to do |
| --- | --- |
| `playerHands = playerGrips.pose(...)` | Keep `main`'s `drawLap` line, but declare `playerHands` **without `const`**: her hands change it just below. |
| After the cloth update | Keep `main`'s `drawLap`, then `keepHem`, then `updateFolds`, in that order. |
| Where the player's mesh is drawn | As in Teo's note, plus `if (!build.skinContact) instances.back().params.w = -1.0f;` right after the player's own mesh is pushed, before the strand hair. |

If Teo is already in `main` by then, merge this branch the same way: only her
part is left to join.

**Problems git will not report**

- **Her `params.w = -1` against `main`'s smoke fade.** Near the end of the frame
  `main.cpp` loops over `instances` with `const int flags = int(in.params.w);`
  and fades puffs that are close to the camera. As an int, -1 has every bit set,
  so she would be taken for smoke and her `params.x` scaled. Skip negative
  values there: `flags < 0 ||`. The other readers of the flags on `main` that I
  found clamp or round -1 to 0. Check any added since.
- `characterPackNames()` loads `mara` at every start, played or not: 10 texture
  sets, about 107 MB of video memory. This branch logs 178 sets (1,901 MB); the
  cap is 256. Recount after merging. To load her only when she is played, leave
  her off the list unless `--player-pack mara` is given.
- Her rig is shorter than 1.78 m. `main` has code this branch has never seen:
  check her in cars, on stairs, at counters, holding weapons and on the phone.

## Known small flaws

- In strong sun her black jacket looks charcoal (the cloth sheen is the same for everyone).
- The left sleeve's top seam is slightly rough up close.
- Her right trouser hem is slightly ragged where it meets the shoe.

## Not done or not checked

- She has not been run inside today's `main`.
- Frame rate has not been measured. DLSS does not start on this older base, so
  look at her hair and face with it on after merging.
- Driving, swimming, fighting and indoors were not looked at with her.
- Her clothes are part of her mesh: `--outfit`, changing clothes and haircuts do nothing.
- She has no voice, and no part in the story yet. Both are vvslov's to choose.
- The OpenGL renderer and Linux were not run.

## Checks on this branch

On vvslov's PC (Windows, x64 Release, Direct3D 12) on 2026-12-24, after Teo's
package was merged in (it changed no game code or character files here):

- The build is up to date with the source. `RedlineCharacterChecks`,
  `RedlineHairChecks` and `RedlineMotionChecks` pass.
- Hidden runs load `mara` and draw her standing, walking, talking, smiling, up
  close and at night. `teo2` was drawn standing.
- `teo2` is byte for byte the one in Teo's package.

After merging, run the same three checks, and look at her and at Teo standing,
walking, talking, smiling and at night. On vvslov's PC always pass `--hidden`:
no game windows may open on their screen.
