# Redline

Redline is an in-house game engine, written from scratch in C++, for an
original open-world crime game (working title also **Redline**). It is being
built one milestone at a time, and every milestone is something you can run
and look at.

![Street level](docs/screenshots/street.jpg)
![From above](docs/screenshots/aerial.jpg)

## Milestone 1: fly through a city

A window that shows a procedurally generated downtown grid: roads with lane
markings and zebra crossings, raised sidewalks, buildings that get taller
toward the centre (brick, stucco, glass towers with stepped tops), street
lamps, trees, parks and parked cars. It's lit by a sun with real-time shadows,
a sky and distance haze. You fly around it with a free camera.

## How to build and run on Windows

You only need two things installed. Everything else (the windowing library
and the maths library) is downloaded automatically the first time you build.

### One-time setup

1. **Visual Studio Community** (2022 or newer, free):
   <https://visualstudio.microsoft.com/vs/community/>.
   In the installer, tick the **"Desktop development with C++"** workload.
   That's all; it already includes CMake.
2. **Git for Windows**: <https://git-scm.com/download/win>
   (just click Next through the installer).

### Get the code

Open **Command Prompt** (or PowerShell) and run:

```
git clone https://github.com/fggngnd-dot/Redline.git
```

That makes a `Redline` folder in your current folder (usually
`C:\Users\<you>\Redline`).

### Build and run

1. Start Visual Studio. On the start screen pick **"Open a local folder"**
   (or later: **File → Open → Folder…**) and choose the `Redline` folder.
2. Wait for Visual Studio to set up the project. The first time takes a minute
   or two because it downloads the libraries. When it's ready, the **Output**
   window at the bottom says *"CMake generation finished"*.
3. In the toolbar at the top:
   - set the configuration dropdown to **"x64 Release"** (it runs much faster
     than Debug);
   - set the green ▶ button's dropdown (*Select Startup Item*) to
     **RedlineSandbox.exe**.
4. Press **F5** (or click the green ▶). It compiles, then a window opens with
   the city.

To get updates later: in Command Prompt, `cd Redline` then `git pull`, and
press F5 again in Visual Studio.

### Controls

| Input | Action |
| --- | --- |
| Left click in the window | Grab the mouse so moving it looks around |
| Esc | Let go of the mouse |
| W A S D | Fly forward / left / back / right |
| E or Space | Fly up |
| Q or Ctrl | Fly down |
| Shift (hold) | Fly 5× faster |
| Mouse wheel | Change flying speed |
| F1 | Wireframe on/off (see the triangles) |
| F2 | Shadows on/off |
| F3 | Generate a brand-new random city |

The title bar shows frames per second and how many triangles are drawn.

### If something goes wrong

- **"Could not create a window with OpenGL 3.3"**: update your graphics
  driver (NVIDIA, AMD or Intel website). Any graphics card from the last ten
  years supports OpenGL 3.3.
- **CMake fails while downloading**: the first build needs an internet
  connection. Check you're online, then in Visual Studio use
  **Project → Delete Cache and Reconfigure**.
- **RedlineSandbox.exe isn't in the startup dropdown**: wait until CMake
  generation has finished, or use **Project → Configure Cache**.

### Building from a terminal instead (optional)

From **"Developer PowerShell for VS"** in the `Redline` folder:

```
cmake --preset x64-release
cmake --build out/build/x64-release
out\build\x64-release\bin\RedlineSandbox.exe
```

On Linux or macOS use the `unix-release` preset instead (Linux also needs the
X11 development packages; see GLFW's docs).

## How the code is laid out

```
engine/              The Redline engine: a reusable library. Future games link to this.
  include/redline/   Public headers (what a game is allowed to use)
    Window.h         OS window, OpenGL context, keyboard and mouse
    Renderer.h       Sun lighting, shadow map, sky, fog, tone mapping
    Mesh.h           Geometry on the GPU; materials (facade, glass, asphalt, ...)
    MeshBuilder.h    Build geometry out of boxes and quads
    FlyCamera.h      Free-fly camera
    Shader.h         GPU programs
    GL.h             Redline's own OpenGL function loader
  src/               Engine implementation (Shaders.inl holds the GLSL shaders)
game/                Redline Sandbox, the test game built on the engine
  src/main.cpp           Main loop and controls
  src/CityGenerator.cpp  Builds the city from a seed
cmake/Dependencies.cmake Downloads GLFW (windows/input) and GLM (maths)
```

The engine has no game-specific code in it, so the same library can power
the heist spin-off and the time-travel game later.

## Roadmap

1. ✅ **Window, renderer and a lit city block you can fly around** (this milestone)
2. Chunked city streaming: a much bigger city loaded in pieces around the player
3. A walkable character, then cars with driving physics
4. Traffic, pedestrians and missions
