# Engine overview

The Redline engine is a C++20 library (`RedlineEngine`, used as `Redline::Engine`) with **no game code
in it**, so the same library could power another game later. The game (`RedlineGame`, a static
library, plus the `RedlineSandbox` executable) and the 50+ headless check programs link against it.

```
engine/                     the engine library
  include/redline/          public headers: the only thing a game may use
    physics/                Jolt-based physics: world, character, ragdolls, vehicles, couplings
    anim/                   skeleton, motion-capture clips, pose blending and IK
  src/
    d3d12/                  Direct3D 12 renderer (the main one) + HLSL shaders, DXC, Streamline (DLSS)
    gl/                     OpenGL 3.3 renderer (fallback, Linux, CI shots) + GLSL shaders
    audio/                  miniaudio mixer, sound bank, acoustics, reverb, adaptive music
    physics/  anim/  platform/
  third_party/              stb_image, stb_dxt, stb_truetype (public domain), cgltf (MIT)
game/
  src/main.cpp              RedlineSandbox: the main loop, input, command-line flags
  src/Simulation.cpp        the fixed-rate simulation that owns every game system
  src/<system>/             one folder per system (see Game Systems)
tests/                      Redline*Checks: headless checks, no window needed
tools/                      Blender scripts, asset builders, README shots, perf checks, this wiki
cmake/                      dependency and asset downloads, shader bake, DLSS SDK
```

A folder-by-folder map with sizes is on [[Source Map|Source-Map]].

## Third-party libraries

All fetched by CMake at configure time (`cmake/Dependencies.cmake` and friends), pinned by version or
hash, so a fresh clone builds with nothing preinstalled but Visual Studio.

| Library | Used for | Licence |
| --- | --- | --- |
| [GLFW 3.4](https://www.glfw.org/) | Windows, input, gamepads | zlib |
| [GLM 1.0.1](https://github.com/g-truc/glm) | Maths | MIT |
| [Jolt Physics 5.7.0](https://github.com/jrouwe/JoltPhysics) | Rigid bodies, collision, constraints, character, ragdolls, vehicles | MIT |
| [miniaudio 0.11.22](https://miniaud.io/) | Audio output and decoding (FLAC); its header is kept in `engine/third_party/miniaudio/`, not downloaded | Public domain / MIT-0 |
| [DXC](https://github.com/microsoft/DirectXShaderCompiler) | Shader Model 6 compiler for Direct3D 12 | NCSA / MIT |
| [NVIDIA Streamline](https://github.com/NVIDIAGameWorks/Streamline) | DLSS, Frame Generation, Reflex (downloaded per build, never committed) | NVIDIA RTX SDK licence |
| stb_image, stb_dxt, stb_truetype | Images, BC texture compression, fonts | Public domain |
| [cgltf](https://github.com/jkuhlmann/cgltf) | glTF 2.0 models | MIT |

## The pieces

| Area | Headers | Page |
| --- | --- | --- |
| Windows, input, gamepads | `Window.h` | [[Controls]] |
| Rendering | `Graphics.h`, `Renderer.h`, `Mesh.h`, `MeshBuilder.h`, `Textures.h`, `Model.h`, `Skinning.h`, `Neon.h`, `Overlay.h`, `Font.h`, `Clusters.h`, `Occlusion.h`, `Frustum.h` | [[Rendering]] |
| World streaming and caches | `WorldStreamer.h`, `physics/CollisionStreamer.h`, `DiskCache.h`, `ShaderBake.h`, `Profiler.h` | [[Streaming and Performance|Streaming-and-Performance]] |
| Physics | `physics/PhysicsWorld.h`, `CharacterController.h`, `Humanoid.h`, `Vehicle.h`, `Coupling.h` | [[Physics]] |
| Animation | `anim/Skeleton.h`, `anim/MotionClip.h`, `anim/PoseBlend.h`, `Skinning.h` | [[Animation and Characters|Animation-and-Characters]] |
| Sound | `Audio.h`, `SoundBank.h`, `Acoustics.h`, `Reverb.h`, `Music.h`, `Speech.h` | [[Audio]] |
| Reliability | `Crash.h` (crash reports and minidumps), `Log.h` | [[Troubleshooting]] |

## How a frame runs

1. **Input.** `Window` polls GLFW; the game asks it about *actions* (rebindable, see [[Controls]]),
   never raw keys.
2. **Simulation.** `Simulation` steps at a fixed rate: physics (Jolt), the player, traffic, people,
   police, weather, destruction and every other system, each a class in its own folder that the
   simulation owns. Heavy jobs (soft-body crash solves, building fractures) run on worker threads and
   are applied on a later step, so the result is the same every time (deterministic).
3. **Streaming.** `WorldStreamer` loads and unloads world chunks round the camera on background
   threads, at the right level of detail; `CollisionStreamer` keeps solid ground only near things that
   move.
4. **Gathering draws.** Each system adds what it wants drawn (`MeshInstance`: a mesh, a transform, a
   few parameters and flags), plus lights, blackout areas, decals and the 2D overlay (HUD, menus,
   phone).
5. **Rendering.** The renderer culls (frustum, occlusion, clusters, on the CPU or GPU), draws shadows,
   the scene, glass and effects, then the post chain (TAA or DLSS, bloom, tone map and grade, lens
   effects) and the overlay.
6. **Sound.** Every voice is positioned through `Acoustics` (distance, air, walls, Doppler, which ear)
   and the reverb of the space you're in.

## Conventions

- **Metres, Y up.** True real-world scale everywhere (a door is 2.1 m, a lane 3.5 m).
- **World coordinates**: X east, Z south (yaw 0 looks north along -Z, yaw 90 east along +X).
- **Plain English in comments.** Headers open with a comment saying what the thing is and why, often
  with the real-world reference it is built from. The [[Source Map|Source-Map]] quotes them.
- **No game code in `engine/`.** If the engine needs to know about something game-specific, it takes
  it as data or a callback.
