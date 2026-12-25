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

The four simulations (`SIMS` in `bake_fire.py`):

- `engine`: a big rolling fire out of an engine bay or a cabin
- `licks`: tongues out of a window or a wheel arch
- `small`: small flames on the ground or round a tyre
- `wisps`: a pulsing source, so flames tear off and rise away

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
