# Testing and CI

Redline is built so that most of it can be checked with no graphics card and no person at the
keyboard. Every pull request is built and tested on a fresh Windows machine exactly the way Visual
Studio builds it, and on Linux.

## The workflows

| Workflow | When | What it does |
| --- | --- | --- |
| **Build and test** (`.github/workflows/windows.yml`) | Every pull request and every push to `main` | **Windows**: configure with the `x64-release` preset from a fresh clone (downloading assets, DXC and Streamline), build with MSVC, run every headless check, draw Direct3D 12 frames with Windows' software renderer (WARP) and upload them as the `windows-d3d12-frames` artifact, crash on purpose and check the crash report and minidump. **Linux**: build with GCC, run every check, run the frame-time regression check, check crash reports |
| **README pictures** (`readme-check.yml`) | Pull requests touching the README, `docs/` or the shot tools | `tools/readme/check_images.py`: only the game's own renders, nothing from reference footage or other games, no AI image metadata |
| **README shots** (`readme-shots.yml`) | Daily, on shot-list changes, or by hand | Draws every shot in `tools/readme/shots/*.txt` from `main` and rewrites the README gallery |
| **Wiki** (`wiki.yml`) | Pushes to `main`, every six hours, or by hand | Builds this wiki from `docs/wiki/` and the code, and pushes it |

## Visual Studio 2022 string limit

Visual Studio 2022 (MSVC 19.4x) refuses a string literal piece over 16,380 bytes, or adjacent pieces
joining to over 65,535 (C2026); the CI runner's newer compiler doesn't, so the Linux job runs
`python3 tools/ci/check_literals.py` first. Long shader sources (`kCommon`, `kScene`, `kLitFragment`...)
are `inline const std::string`s joined from ~12 KB pieces; after editing one, if the check fails,
`python3 tools/ci/check_literals.py --fix` cuts it again at line ends (the text stays the same).

## Headless checks

Each `tests/*Checks.cpp` is its own program (`Redline<Name>Checks`) that builds a piece of the game
with no window, plays it forward and checks the outcome, exiting non-zero on failure. The full list,
with what each one covers, is on [[Headless Checks|Headless-Checks]].

```
cmake --build out/build/x64-release --target RedlineMapChecks
out\build\x64-release\bin\RedlineMapChecks.exe
```

On Windows, CI splits them between two jobs side by side (`checks-1` and `checks-2`: the long ones,
then the rest by name, dealt out in turn, so MissionChecks and AircraftChecks land in different halves;
the crash-report test runs in `checks-2`). Each runs them four at a time, longest first; the ones that time
themselves (CPU budgets, streaming, parallel jobs) run alone so a busy runner can't fail them. On Linux, `tools/ci/run_checks.sh` does
this (run it from the build's `bin` folder; `JOBS=N` sets how many at once). On the runner it runs every
check inside one memory cap (`MEMORY_CAP`, default `13G` of the runner's 16 GB, through `sudo systemd-run --scope`),
so a check that runs out of memory is killed alone with exit 137 and its log, instead of taking the runner down with
no logs at all. Locally, without password-less sudo and systemd, it runs as before; `MEMORY_CAP=off` turns it off. Put a check that measures
time or fails under load in the "alone" list of both `run_checks.sh` and the Windows job.

Good checks:

- **Test behaviour, not code.** "A garbage truck empties every cart on the block and moves on", "the
  dice come out fair over 24,000 throws", "a walk-up holds when one wall goes and falls when the
  ground floor does".
- **Deterministic.** Seeded, so a failure reproduces. Many check that the same input gives the same
  result twice.
- **Real numbers.** Compare against real-world data where there is some (0-100 times, air absorption
  tables, blast curves).
- **Never skip or loosen a check to get green.** If one is flaky, fix the flakiness (and say so in the
  pull request).

## Frames and performance

- **D3D12 frames on WARP** catch shader and pipeline breakage before anyone opens Visual Studio. WARP is
  slow (seconds a frame), so keep scenes short.
- **Frame-time regression check** (`tools/perf/check_perf.py` against `tools/perf/baseline.json`):
  exactly repeatable work counters fail above +25%; CPU times only warn. It also holds every benchmark
  scene to the memory budgets in `tools/perf/memory_budget.json`: meshes on the card (counted by the engine,
  so CI holds it on any renderer) fail past 1,600 MB, and on a real graphics card (9-benchmark.bat) the card's
  total, with what Windows moved out to system RAM, fails past 6 GB. See
  [[Streaming and Performance|Streaming-and-Performance]].
- **Perf baseline** (`tools/perf/check_baseline_change.py`, on pull requests that change
  `baseline.json`): fails when a work counter grows more than 10% against the base branch, unless
  the description has a `Perf baseline:` line saying why. Without it, `check_perf.py --update` let
  a PR make the game heavier with CI green.

## What CI can't tell you

Real speed on a real GPU, how the NVIDIA driver behaves, DLSS, sound through real speakers, gamepads,
and how it feels. Every pull request lists what is **untested on Windows** so it can be tried on the
real PC (an RTX 5060), using the checklist in [docs/WINDOWS.md](../WINDOWS.md).

## Running things locally in the cloud or on Linux

- Build with the `unix-release` preset (`-DGLFW_BUILD_WAYLAND=OFF` on headless machines).
- Screenshots without a GPU: run under Xvfb with `LIBGL_ALWAYS_SOFTWARE=1` and
  `--screenshot-at N file.bmp` (or `--pause-at N`), with `--warmup` to let streaming settle.
- If GitHub archive downloads are blocked, configure with
  `-DFETCHCONTENT_SOURCE_DIR_JOLTPHYSICS=<a git clone of JoltPhysics v5.7.0>`.
