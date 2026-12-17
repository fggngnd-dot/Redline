# Redline

Redline is an in-house game engine, written from scratch in C++, for an
original open-world crime game (working title also **Redline**). It is being
built one milestone at a time, and every milestone is something you can run
and look at.

![Wet streets at dusk, Direct3D 12](docs/screenshots/d3d12-wet-dusk.jpg)
![Night, Direct3D 12](docs/screenshots/d3d12-night.jpg)
![The city of Marlow Bay from above](docs/screenshots/city-aerial.jpg)
![Down an avenue](docs/screenshots/street.jpg)
![Walk up to a shop](docs/screenshots/shop-front.jpg)
![...and straight inside, no loading screen](docs/screenshots/shop-inside.jpg)
![Farmland and a small town in another county](docs/screenshots/countryside.jpg)

## Milestone 3: a Direct3D 12 renderer

On Windows the game now draws with **Direct3D 12**, the graphics API modern
PC games use. The old OpenGL renderer stays as a fallback: if Direct3D 12
can't start, the game says why in the console and carries on with OpenGL.
The title bar shows which one is running.

What the new renderer adds:

- **Physically based lighting** (GGX), the same model modern games use, so
  glass, wet asphalt and concrete each respond to light like the real thing.
- **HDR** (high dynamic range) with a filmic tone curve, a lens vignette and
  **bloom**: bright windows and signs glow.
- **Four shadow cascades**: sharp shadows at your feet, still there 900 m away.
- **Screen-space reflections**: glass towers and puddles reflect the street.
- **Wet streets** (F6) and **four times of day** (F7): noon, golden hour,
  dusk and night, when office and apartment lights come on.
- **FXAA** anti-aliasing, reversed-Z depth (no flicker on distant buildings),
  camera-relative rendering (precise anywhere on the map).
- The title bar shows video memory use against what Windows allows the game.

Streaming, the map and the shops are unchanged. Run with `--opengl` to compare
against the old renderer.

## Milestone 2: a big open world that streams in around you

The world is now about **76 km²** (8.7 km across, roughly the size people
quote for Red Dead Redemption 2's map). It's split into **five counties**.
The middle one holds the big city, **Marlow Bay**, with a downtown of
towers; the others each have a county town and a couple of small towns, with
suburbs, farmland, woods and long country roads between them. Every seed
makes a different world (names included).

Nothing like all of that fits in memory or on screen at once, so the world is
cut into **chunks** (squares of 156 m, four city blocks each). As you fly,
the chunks near you are built on background threads and handed to the
graphics card a few at a time, so the frame rate doesn't stutter, and chunks
you've left behind are thrown away. Each chunk comes in two levels of detail:
everything (cars, lamps, road markings, trees) within about 450 m, and just
the big shapes out to the horizon.

**Shops you can go into.** Some ground-floor shops (corner stores, diners and
clothing stores, each with a lit sign) have a real doorway. Fly through it
and you're inside: shelves, fridges, counters, booths, clothes racks. There
is no loading screen, because the inside is just another part of the world
that streams in when you're within 150 m. You start the sandbox standing
outside one.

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
| F3 | Generate a brand-new random world |
| F4 | Freeze streaming. Then fly up high to see exactly what's loaded around you. Press again to unfreeze. |
| F5 | Jump to the next town (cycles through every city and town) |
| F6 | Wet streets on/off (Direct3D 12) |
| F7 | Next time of day: noon, golden hour, dusk, night |
| F8 | Reflections on/off (Direct3D 12) |
| F9 | Anti-aliasing on/off (Direct3D 12) |

The title bar shows frames per second, which **county and town** you're in,
how many chunks are loaded (and how much graphics memory they use), how many
are still loading, and how many triangles are drawn.

Tips: hold **Shift** and scroll the **mouse wheel** up to cross the map fast
and watch it stream in. The shop doorway is right in front of you when the
sandbox starts: press W to walk in.

### If something goes wrong

- **"Direct3D 12 could not start"** in the console: the game falls back to
  OpenGL by itself. Updating the graphics driver usually fixes it. Copy the
  message into the chat so it can be fixed.
- **The picture looks wrong with Direct3D 12**: run with `--opengl` to
  compare (in Visual Studio: right-click RedlineSandbox.exe → *Add Debug
  Configuration*, add `"args": ["--opengl"]`), and send a screenshot.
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
    Window.h         OS window (with an OpenGL context if asked), keyboard and mouse
    Graphics.h       Opens a window + the best renderer (Direct3D 12, else OpenGL)
    Renderer.h       What every renderer offers; lighting and time-of-day settings
    Mesh.h           Geometry on the GPU; materials (facade, glass, asphalt, interior, ...)
    MeshBuilder.h    Build geometry out of boxes, quads and triangles
    WorldStreamer.h  Loads/unloads world chunks around the camera on background threads
    Frustum.h        Skips drawing things that are off screen
    FlyCamera.h      Free-fly camera
  src/               Engine implementation
    d3d12/           Direct3D 12 renderer (D3D12Shaders.inl holds its HLSL shaders)
    gl/              OpenGL 3.3 renderer, the fallback (GLShaders.inl holds its GLSL)
game/                Redline Sandbox, the test game built on the engine
  src/main.cpp           Main loop and controls
  src/World.cpp          The map's layout: counties, cities, towns, what's on each block
  src/WorldMeshes.cpp    Turns one chunk of the layout into geometry (incl. shop interiors)
cmake/Dependencies.cmake Downloads GLFW (windows/input) and GLM (maths)
```

The engine has no game-specific code in it, so the same library can power
the heist spin-off and the time-travel game later.

## Roadmap

1. ✅ **Window, renderer and a lit city block you can fly around**
2. ✅ **A 76 km² world of counties, cities and towns that streams in around you, with
   shops you can walk into**
3. ✅ **A Direct3D 12 renderer: physically based lighting, HDR, cascaded shadows,
   reflections, bloom, wet streets and times of day** (this milestone)
   Next for graphics: real textures, ambient occlusion, street lights and a
   moving sun, car paint, temporal anti-aliasing
4. Physics: a walkable character with ragdolls, then cars with real weight and handling
5. Traffic, pedestrians, sound and missions

To change the map size, edit `chunksPerSide` in `game/src/World.h`.
