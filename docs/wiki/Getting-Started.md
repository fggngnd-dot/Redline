# Getting started

Redline builds from a fresh clone in Visual Studio on Windows with no extra setup: every library,
texture, model and tool it needs is downloaded the first time you build. CI proves this on every pull
request (see [[Testing and CI|Testing-and-CI]]). The full step-by-step guide with a test checklist for
an RTX 5060 is [docs/WINDOWS.md](../WINDOWS.md); this page is the short version.

## What you need

| | |
| --- | --- |
| **Windows 10 or 11, 64-bit** | Linux works too (OpenGL renderer), see below |
| **Visual Studio Community 2022 or newer** | Free. Tick the **Desktop development with C++** workload; it includes CMake and Ninja |
| **Git for Windows** | <https://git-scm.com/download/win> |
| **A recent graphics driver** | Direct3D 12 needs one. Target card: NVIDIA RTX 5060 (8 GB) |
| **GitHub's command line tool, signed in** (for vvslov's vehicles) | `winget install --id GitHub.cli`, then `gh auth login` once with an account that has access to Redline-Vehicles, then configure again. Without it the game still builds and runs, with the repository's own cars |
| **An internet connection for the first build** | It downloads libraries, about 175 MB of CC0 textures and models, sounds, the DXC shader compiler and NVIDIA Streamline (for DLSS) |

## Build and play

```
git clone https://github.com/fggngnd-dot/Redline.git
```

1. Visual Studio → **Open a local folder** → the `Redline` folder.
2. Wait for the **Output** window to say *CMake generation finished* (a few minutes the first time).
3. Toolbar: configuration **x64 Release**, startup item **RedlineSandbox.exe**.
4. **Build → Build All** (Ctrl+Shift+B).
5. **Ctrl+F5** (*Start Without Debugging*) to play.

> **Play with Ctrl+F5, not F5.** F5 attaches the debugger, and any break (including Windows turning
> F12 into a debugger break) freezes the game window. Use F5 only to chase a crash.

To update: `git pull` in the `Redline` folder, then Ctrl+F5 again; Visual Studio rebuilds what changed.

From a terminal instead ("Developer PowerShell for VS", in the `Redline` folder):

```
cmake --preset x64-release
cmake --build out/build/x64-release      # or: cmake --build --preset x64-release
out\build\x64-release\bin\RedlineSandbox.exe
```

## Jump straight to a feature

After an x64 Release build, `tools\windows\` has double-click shortcuts:

| Shortcut | What you see |
| --- | --- |
| `1-play.bat` | The normal game, from the title screen |
| `2-crash-demo.bat` | Soft-body cars smashing into a barrier |
| `3-blackout-night.bat` | A substation trips at night and its district goes dark |
| `4-police-k9.bat` | Two wanted stars: hide, and a police dog follows your trail |
| `5-hud-test.bat` | The HUD test pattern |
| `6-wild-grass.bat` | Wild country, grass and every animal in a row |
| `7-night-rain.bat` | Night on wet streets |
| `8-opengl-compare.bat` | The same game on the OpenGL renderer |
| `9-benchmark.bat` | A 40-second fly-through and a speed report |
| `18-benchmark-ship.bat` | The same benchmark on the x64 Ship build (link-time + profile-guided optimisation) |
| `10-story-out.bat` ... `14-act-one-finale.bat` | Story missions (see [[Story, Jobs and Activities|Story-Jobs-and-Activities]]) |
| `15-phone.bat`, `16-phone-camera.bat`, `17-gig-apps.bat`, `17-neon-wall.bat` | Teo's phone, its camera, gig apps, a wall of neon |
| `run.bat` | Any flags you like, e.g. `run.bat --skip-menu --time 1` |

Every flag the game takes is listed on [[Command-Line Flags|Command-Line-Flags]]. In game, the
**dev menu** (the **~** key) teleports, spawns cars and animals, changes time and weather, runs stress
tests and turns on debug views. See [[Controls]].

## Build options

Set these in `CMakePresets.json` or with `-D` when configuring:

| Option | Default | What it does |
| --- | --- | --- |
| `REDLINE_DOWNLOAD_ASSETS` | `ON` | Download the CC0 textures and models listed in `assets/assets.txt` |
| `REDLINE_DOWNLOAD_FURNITURE` | `ON` | Fetch the hand-built furniture. It is private: run `gh auth login` once with an account that has access. Without it the game uses its built-in furniture |
| `REDLINE_D3D12` | `ON` | Build the Direct3D 12 renderer (Windows only) |
| `REDLINE_DXC` | `ON` | Download DXC and compile D3D12 shaders as Shader Model 6 |
| `REDLINE_DOWNLOAD_VEHICLES` | `ON` | Download vvslov's vehicles listed in `assets/vehicles.txt` and `assets/vehicle-lists/*.txt` from the private Redline-Vehicles (needs `gh auth login`) |
| `REDLINE_VEHICLE_PACKS_DIR` | empty | Use a local folder of vehicle packs (`<slug>/`) instead of downloading them |
| `REDLINE_DLSS` | `ON` | Download NVIDIA Streamline and offer DLSS on RTX cards (never committed: NVIDIA's licence) |
| `REDLINE_LTO` | `OFF` (`ON` in `x64-ship`) | Link-time optimisation: the engine, the game and `main.cpp` optimised as one program |
| `REDLINE_PGO` | `OFF` (`AUTO` in `x64-ship`) | Profile-guided optimisation: `GEN` builds with counters for `tools/pgo/train.ps1`, `USE` links with the profile, `AUTO` uses it when there is one |
| `REDLINE_BUILD_CHECKS` | `ON` (`OFF` with LTO) | Build the headless checks in `tests/` and the bake tools |
| `REDLINE_SHARE_ASSETS_FROM` | empty | Another build's `bin/assets` to link to instead of downloading a second copy (`x64-ship` shares `x64-release`'s) |

Presets: `x64-release` (play), `x64-ship` (the fastest game, see below), `x64-debug` (step through code), `unix-release` (Linux and macOS). `x64-release` builds RelWithDebInfo with full inlining (`/Ob2`) on MSVC.

### The fastest build: x64 Ship

`x64-ship` is `x64-release` with link-time optimisation (`/GL` + `/LTCG`) and, once trained,
profile-guided optimisation. It builds in its own folder (`out\build\x64-ship`), skips the headless
checks (with link-time optimisation each of them would redo the whole-program step) and shares
`x64-release`'s downloaded assets through a folder link, so build `x64-release` once first.

1. Visual Studio: pick **x64 Ship** in the configuration list and build. This is already link-time optimised.
2. Train the profile once (about 10 minutes; the game opens three times, runs by itself and closes):
   `powershell -ExecutionPolicy Bypass -File tools\pgo\train.ps1` from the repository folder.
   It builds a copy with counters, plays a fly-through, a drive and a night in the rain, and links the game
   again with what it measured (`out\build\x64-ship\pgo\RedlineSandbox.pgd`).
3. From then on just build x64 Ship as usual: the profile keeps being used. Code changed since the training
   is optimised without it, so train again after a big update.

`tools\windows\18-benchmark-ship.bat` runs the same benchmark as `9-benchmark.bat` on this build, to
compare the two; `set REDLINE_BUILD=x64-ship` before `run.bat` plays it.

## Linux

```
sudo apt install build-essential cmake ninja-build libxrandr-dev libxinerama-dev libxcursor-dev \
    libxi-dev libgl-dev libxkbcommon-dev
cmake --preset unix-release -DGLFW_BUILD_WAYLAND=OFF
cmake --build out/build/unix-release
out/build/unix-release/bin/RedlineSandbox
```

Linux uses the OpenGL 3.3 renderer. It is what the README shots job and the Linux CI job run (with
Mesa's software renderer, so a frame takes seconds there).

## Where things go on your PC

| What | Where |
| --- | --- |
| Settings | `%APPDATA%\Redline\settings.ini` (`~/.config/redline/settings.ini` elsewhere) |
| Saves | `%APPDATA%\Redline\saves` |
| Phone photos | `%APPDATA%\Redline\Photos` |
| Log | `bin\logs\redline.log` (and `redline-previous.log`) |
| Live performance stats | `bin\logs\live-stats.csv`, one line a second |
| Crash reports | `bin\crashes\crash-<date>-<time>.txt` + `.dmp` |
| Shader, pipeline and texture caches | `bin\cache` (delete any time to start fresh) |

Something wrong? See [[Troubleshooting]].
