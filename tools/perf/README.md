# Frame-time regression checks

Every pull request and every push to `main` runs two fixed benchmark scenes
on the Linux CI job (OpenGL, software renderer) and one on the Windows job
(Direct3D 12, WARP), then compares them with [`baseline.json`](baseline.json)
using [`check_perf.py`](check_perf.py).

| What | How it is checked | Why |
|---|---|---|
| Work counters: draw calls, triangles, shadow-map triangles, reflection-probe triangles, meshes drawn and submitted, instanced batches | Warn above +10%, **fail above +25%** (probe and submit counts: +15% / +35-40%) | Same camera, same seed: these are exactly equal run to run, so any change is the code's. They are what costs GPU time on a real card. |
| Meshes uploaded during the measured frames | Warn / fail when they grow a lot | Uploads after warm-up are what hitches are made of. |
| CPU time per section (simulation, streaming, draw list, occlusion, trees, clutter...) | **Warn only** above +35% and +0.4 ms | Shared CI machines are noisy (the same run twice can differ by 2x in a section). `--fail-on-cpu` makes them fail on a quiet machine. |
| Render / present / GPU time | Not compared | CI's GPUs are software renderers. Real frame times come from `9-benchmark.bat` on a real PC (`bin\logs\bench-history.csv`). |

The Direct3D 12 run only warns (WARP).

## When a change is meant to cost more

New content (more buildings, more cars) legitimately raises the counters. Then:

1. Take the JSON the CI log prints under *Frame-time regression check*
   (`--- perf/street.txt.json` ...), or run the scene yourself:

   ```
   RedlineSandbox --skip-menu --mute --noradio --novsync --frames 14 --warmup 4 \
     --bench perf/street.txt --bench-label street --fly-at 0 --camera 1012 3.5 -530 -61 -12
   ```

2. `python3 tools/perf/check_perf.py --update perf/street.txt.json` (and the
   other scenes), commit `baseline.json`, and say why in the pull request.

Scenes: `street` (`--camera 1012 3.5 -530 -61 -12`, downtown at street level),
`aerial` (`--camera 700 140 200 20 -8`, the skyline from above), and on
Windows `on-foot-noon` (the default start).

## Raising the baseline

A pull request that changes `baseline.json` also runs the **Perf baseline** check
(`check_baseline_change.py`): if any work counter in any scene grows by more than 10% against
the base branch, the check fails unless the PR description has a line starting
`Perf baseline:` that says what got heavier and why it's worth it. Editing the description
re-runs it. (Added 12-25 after a PR raised the street's triangles by a third with CI green.)
