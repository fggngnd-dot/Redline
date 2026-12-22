# Vehicles

![Driving, chase camera](../screenshots/latest/chase-cam.jpg)

## Cars

- **Models built in code** (`game/src/CarModels.cpp`) at true size from each model's body sections:
  shut lines with real panel gaps, light clusters with projector bowls and LED guides, see-through
  mesh grilles, number plates, door handles, tinted glass with a modelled cabin behind it, tyres with
  tread, a deep clear coat. Some models are built in Blender by `tools/cars/build_car.py` into
  `assets/cars/<model>/`. Cars wear and get dirty (age and dirt levels: faded paint, rust at the arches,
  mud on the tyres).
- **Period cars**: the time travel game's Springfield is parked and driven by the year. Seven made-up
  cars of the 1940s and 50s (chrome bumpers, eggcrate grilles, whitewalls, bench seats) are built in
  Blender by `tools/cars/period/build_period_car.py` from the measurements in `models.py`;
  `periodCarModel` picks one by what was sold and how old it would be. The crime game never lists them.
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

## The neon room and customizing

Every vehicle menu stands on one set: the **neon room** (`game/src/showroom/NeonRoom.*`). A dark navy
hall, a tunnel of hand-bent neon frames (mint and pink-purple in turn, real tubes with their own line
lights), a glossy floor their light streaks across, and the vehicle parked at three-quarters. It's
real 3D: the camera orbits and moves in on the part being changed. It sizes itself to the vehicle
(a bike, a car, a semi, later boats, aircraft and the UFO); nothing of the city is drawn while it
shows. It's lit like a photo stage: three white soft boxes (in front of the nose, off the side the
camera sees, overhead) so paint shows its true colour, a dim key for the shadow under the vehicle, and
a mint and a pink fill low on either side. The headlamps glow but throw only a faint pool, and the
screen-space bounce light, scene probe, lens effects and auto exposure are off in there. On Direct3D
12 the floor also mirrors the vehicle (screen-space reflections); OpenGL has only the streaks. Used by:

- **Customizing** (`showroom/CustomizeMenu.*`, dev menu **SPAWN > Customize my car**): paint
  (16 colours), solid or metallic, wear, grime, lights. Highlighting a row previews it on the car;
  **Enter** keeps it, **Backspace** puts the page back. Drag the mouse or **Q / E** (right stick) to
  turn round the car, the wheel (**LB / RB**) to zoom, **R** to reset the view. Redline Customs adds
  its parts, wheels and prices to the same menu.
- **The dev menu** (see [[Controls]]): the car picked on SPAWN, or the car or bike you're on.

Test flags: `--neon-room [MODEL]` (default the semi tractor), `--neon-room-bike MODEL`,
`--neon-room-paint N` (the paint chart's colour N: 0 white, 1 black), `--neon-room-side left|right`,
`--neon-room-orbit DEG`, `--neon-room-zoom F`, `--customize F [PAGE ROW]`. Checks:
`RedlineShowroomChecks`.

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
4. Give it a plain, made-up make and model name (no real brands, no puns). See [[Contributing]].
5. Add a README shot.

The standard for cars is as close to real life as possible: real depth and style, see-through grilles
showing what's behind them, real tread, a full modelled interior.
