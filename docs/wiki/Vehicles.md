# Vehicles

![Driving, chase camera](../screenshots/latest/chase-cam.jpg)

## Cars

- **Models built in code** (`game/src/CarModels.cpp`) at true size from each model's body sections:
  shut lines with real panel gaps, light clusters with projector bowls and LED guides, see-through
  mesh grilles, number plates, door handles, tinted glass with a modelled cabin behind it, tyres with
  tread, a deep clear coat. Some models are built in Blender by `tools/cars/build_car.py` into
  `assets/cars/<model>/`. Cars wear and get dirty (age and dirt levels: faded paint, rust at the arches,
  mud on the tyres).
- **Driving** on Jolt's vehicle constraint (`physics/Vehicle.h`): springs, tyres with weight transfer,
  a torque curve, gearbox and brakes; road grip changes with rain, snow, slush and ice.
- **The handling file** (`assets/handling/handling.txt`): every car's engine, gears, brakes, springs,
  grip, drag, tyres and crash strength as plain text. Edit and save it while the game runs and every
  car of that model drives with the change within a second.
- **Soft-body crashes** (`vehicles/softbody/`): a node-and-beam structure per car, crumple zones and a
  cabin cage, panels on hinges and latches that pop, hang or tear off, wheels knocked out of line or
  torn off, a split radiator that overheats the engine, snapped drive shafts, leaking fuel that can
  catch, glass that crazes and falls out. A crash takes about 1 ms on a worker thread. See
  [[Physics]].
- **Sound** from real engine recordings, retuned to the exact rpm (see [[Audio]]).
- **In the car**: signals that cancel themselves, hazards, headlights (automatic at night), horn,
  ducking behind the wheel, the radio, the cinematic camera (hold **N**) and the vehicle controls
  (`vehicles/VehicleControls.h`): engine, windows, trunk, hood, roof, locks, sirens, cruise control.
- **Traffic** (`Traffic.cpp`): cars keep their lanes, stop at red lights, give way to sirens, and are
  only full physics near you; further out they are cheap "ghosts".

## Badges and logos

Every make has its own badge, drawn in code by `tools/badges/` (no image files, no generated art):
one mark per make that it keeps through the decades, restyled for each era it was on sale, the way
real badges went:

| Era | Years | How it's made |
|---|---|---|
| Pre-war | to 1945 | Enamel in a pressed metal rim with a row of beads, a scroll with the make's name |
| Jet age | 1946-69 | Heavy chrome with spears out of both sides |
| Plastic | 1970-89 | The mark in the make's colour on black plastic, a chrome pinstripe |
| Jewel | 1990-2014 | Deep-bevelled chrome over enamel |
| Today | 2015 on | Flat: each make keeps its colour, goes gloss black, becomes a bare chrome line, or lights up (EVs) |

Each make also has a round wheel centre cap (also the horn button) and lettering for its models in
its own face (chrome scripts in the 1950s-60s). The faces are SIL Open Font License fonts, turned
into outlines when the badges are built, so the game never ships the fonts.

- **In the game**: `vehicles/Badges.h` loads `assets/cars/badges/<make>.badges` and
  `badges::append(mesh, make, year, kind, centre, normal, up, width)` puts a badge, cap or lettering on
  a car. `--badge-wall` (or dev menu WORLD > "Badge wall here") puts every make's badges on a board.
- **In the Blender builders**: `tools/badges/badges.py` (numpy only) does the same for
  `tools/cars/build_car.py` and the collection's one-offs: `badges.place(part, make, year, kind, ...)`.
- **Rebuilding**: `pip install shapely fonttools mapbox_earcut`, `python3 tools/badges/get_fonts.py`,
  `python3 tools/badges/build.py`. `tools/badges/sheet.py OUT --png` draws a contact sheet of every
  make; `preview3d.py` renders the built packs in 3D.
- **A new make** goes in `tools/badges/makes.py` with `@make(...)`: its mark in code, its colour, its
  lettering face and its look today. Keep it clearly unlike any real maker's badge or another game's.

## Bikes and scooters

`game/src/bikes/`: bicycles that balance their turns, pedal to real speeds, brake, stoppie, bunny hop
and throw their rider in a crash; share bikes at docks; rental e-scooters ridden standing on the deck.

## Boats

Twelve boats, from a jet ski and a canoe to a tug and a fireboat, float on their real hull shapes. See
[[Water and Wildlife|Water-and-Wildlife]].

## Adding a car

1. Add its shape and details in `game/src/CarModels.cpp` (or a Blender design in `tools/cars/designs/`
   built with `build_car.py`, committing the outputs so a fresh clone needs no Blender).
2. Add its handling section to `assets/handling/handling.txt`.
3. `RedlineDrivingChecks` drives every model on a test track (0-100, top speed, brakes, grip) and
   `RedlineCrashChecks` crashes every model into a wall: both must pass.
4. Give it a plain, made-up make and model name (no real brands, no puns), from the make's family in
   the family tree. See [[Contributing]].
5. Put its make's badge on the nose and tail and its lettering on the tail (`badges::append` or
   `badges.place`); add the model to `tools/badges/models.py` and rebuild the badges.
6. Add a README shot.

The standard for cars is as close to real life as possible: real depth and style, see-through grilles
showing what's behind them, real tread, a full modelled interior.
