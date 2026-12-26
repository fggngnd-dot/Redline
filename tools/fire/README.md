# Car fire flipbooks

The flames of a burning car (game/src/services/ServiceView.cpp) are drawn from
real fire simulations: Blender's Mantaflow gas solver with fire (fuel burning
into flame, heat lifting it, soot left behind, vorticity curling it), at a
high resolution. Each simulation is then
ray-marched from the side into a looping flipbook: 32 frames of 256 x 512 in
one 2048 x 2048 texture set, in `assets/textures/fire/`:

| file | channels |
| --- | --- |
| `fire_NAME_color.png` | the flame's own light (sRGB). Soot draws nothing here |
| `fire_NAME_mask.png` | R cover (flame + soot), G how much of that is flame, B soot |
| `fire_NAME_motion.png` | RG where each pixel has moved by the next frame (optical flow, 0.5 = still), as a unit vector |
| `fire_NAME.json` | frame count, layout, the motion scale, the brightness it was scaled by |

The game blends two frames along the motion, so the fire flows instead of
stepping; the loop's last 12 frames are crossfaded into the frames before
it, so it repeats without a jump.

The five simulations (`SIMS` in `bake_fire.py`):

- `engine`: a big rolling fire out of an engine bay or a cabin
- `licks`: tongues out of a window or a wheel arch
- `small`: small flames on the ground or round a tyre
- `wisps`: a pulsing source, so flames tear off and rise away
- `plume`: the smoke column over a fire (6 m wide, rendered with `--smoke`).
  Its colour texture holds no light of its own but how much of the sun (R),
  the sky (G) and the fire below (B) reaches each pixel through the soot, so
  the game can light it by day, by night and from the flames. It ran 2.4x
  fast in Blender (`time_scale`) and plays back at its true speed.

Every fire uses them: car fires (ServiceView), fuel pools and the gas
station kiosk (FuelView), explosions (ExplosionFx) and burning buildings
(DestructionView). The flames are cards from `fx::drawFireCard`; the smoke
is a column of separate round puffs from `fx::drawSmokeColumn`
(`game/src/fx/SmokeColumn.h`): each born just over the flames at its own
time, with its own size, turn and speed, growing and drifting apart as it
rises, leaning with the wind, lit like a lumpy ball from the sun's side by
the shader. Under a roof the puffs roll outward along it. (The `plume`
bake's stacked cards came first; the puffs replaced them because stacked
cards read as a banded tube from above. The plume layer still carries the
puffs' soot colour; the stacked-card shader path is kept for comparison.)
`REDLINE_FX_PUFFS=1` brings back the old round puffs for comparison.

## Making them again

Needs Blender 4.x (`blender` on the PATH), Python 3 with numpy, OpenCV
(`opencv-python-headless`) and Pillow.

    tools/fire/bake.sh engine /tmp/fire assets/textures/fire
    tools/fire/bake.sh engine /tmp/fire /tmp/fire-preview --preview   # quick look: preview_engine.png

Each takes 10-40 minutes on four cores. The results are committed, so a
build never needs Blender. On Ubuntu's own `blender` package Mantaflow
aborts on start: build `manta_shim.c` (instructions inside) and pass it as
`MANTA_SHIM=...`. Blender 4.0's gas bake also sometimes fails on a fresh
cache, so `bake.sh` retries.

Everything here is made by these scripts: no photographs, footage or
generated images.
