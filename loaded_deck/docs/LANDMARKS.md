# The landmarks

Ten places of Tokyo as they stood in September 1964, near and far, in one file.

- `assets/models/tokyo_landmarks.gltf` + `.bin`, with its pictures in `assets/models/landmark_textures/`
- `assets/models/tokyo_landmarks.json`: size on the ground, outline, height, place on the map, hinges, clock faces, blank sign places, and how sure each number is
- made by `tools/blender/make_tokyo_landmarks.py` (with `landmark_kit.py`)

All of it is modelled in code for this game and its surfaces are painted by code. No scans,
no downloaded models or pictures, no real brands or emblems. Every sign is blank.

## Build and check

    blender -b --factory-startup -P loaded_deck/tools/blender/make_tokyo_landmarks.py -- loaded_deck/assets/models
    cmake --build <build> --target LandmarkChecks
    <build>/bin/LandmarkChecks loaded_deck/assets/models

Made with Blender 5.2; a full build takes about ten minutes. `--only a,b` builds some (and
writes no model), `--preview <folder>` renders them, `--backfaces` shows faces seen from the
wrong side in magenta. `LandmarkChecks` reads the file with the engine's own loader.

## Parts

Each landmark is a node, and its far version is `<name>_far`. Load with `loadGltfParts`.

| Node | What it is |
|---|---|
| `tower` | the 333 m tower with its one deck; `tower.bulbs` is an optional festival outline |
| `clock_store` | the granite store with the clock tower; `.hand_hour`, `.hand_minute` |
| `glass_cylinder` | the glass drum on the corner, empty neon drum on top |
| `round_theatre` | the round-fronted picture palace |
| `kabuki_theatre` | the kabuki house |
| `tsukiji_temple` | the temple at Tsukiji |
| `lift_bridge` | the lifting bridge; `.leaf_w`, `.leaf_e` move |
| `brick_viaduct` | 10 m of railway arches; `.shop`, `.shop.lit`, `.mast`, `.wires`, `.end` |
| `expressway` | 30 m of raised expressway on one pier |
| `expressway_shops` | 12 m of the Ginza road with shops under it; `.end` |

### What the game has to do

- **Glass and light.** The loader gives a whole file one `Material` and drops emission, so
  dark panes are in `<name>.glass` and everything that shines is in `<name>.lit`. Set the
  material of those parts after loading. `glass_cylinder.glass` is see-through; the other
  `.glass` parts are dark windows.
- **Moving parts.** The loader places every part where it stands, so to turn one, turn it
  about its pivot from the json.
  - Bridge: `leaves.pivots`, about +z, `leaf_w` by plus and `leaf_e` by minus the angle, to
    70 degrees in about 70 seconds.
  - Clock: the hands are drawn once, on the front face, at twelve. Turn them clockwise about
    `clock.dials[0]`, and repeat them for the other three with `clock.yaws`.
- **Place.** `place` is x, z and yaw in city metres. A yaw of 0 faces south (+z), and the
  front looks along (sin yaw, cos yaw).
- **Clear the ground.** The city's own buildings on these outlines have to go. The tower
  stands on four feet and one building (`clear`); the rest under it is open.
- **Water.** On the bridge y = 0 is the road, and the river should lie at about -5.5.
- **Runs.** Viaduct and expressway bays join end to end along x (`repeat`). Their ends are
  open: close a run with `.end` where there is one, or run it out of sight.

## How true it is

Measured or published: the tower's height and the spread of its legs, every footprint except the
round theatre's, the bridge's length, width and spans, the temple's width and height, the
store's roof, and the cylinder's height.

Estimated from photographs: the tower's outline between those points, the theatres' heights
and depths, the arches and deck of the viaduct, and both expressway bays. The round theatre's
place is close but not exact, because its site was rebuilt.

- The tower's deck is about 120 to 125 m above the ground. It got its outline lights later,
  so on an ordinary night here it is dark but for the deck and the red lamps.
- Footprints were measured from OpenStreetMap, (c) OpenStreetMap contributors, ODbL.
