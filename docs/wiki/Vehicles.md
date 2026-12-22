# Vehicles

![Driving, chase camera](../screenshots/latest/chase-cam.jpg)

## Cars

- **Models built in code** (`game/src/CarModels.cpp`) at true size from each model's body sections:
  shut lines with real panel gaps, light clusters with projector bowls and LED guides, see-through
  mesh grilles, number plates, door handles, tinted glass with a modelled cabin behind it, tyres with
  tread, a deep clear coat. Some models are built in Blender by `tools/cars/build_car.py` into
  `assets/cars/<model>/`. Cars wear and get dirty (age and dirt levels: faded paint, rust at the arches,
  mud on the tyres).
- **The Collection's one-offs** (`tools/cars/oneoffs/`, `game/src/OneOffCars.cpp`): 24 cars from 1926 to
  2019, each modelled in Blender from Python scripts at 500,000 to 870,000 triangles, with every door,
  hood, trunk, wheel, brake and the steering wheel a separate piece on its own hinge. A light copy (a 58k
  body, a far body, light wheels) is always loaded: it's what you see past 15 m, what casts the shadow and
  what a crash bends. The full car is read on a worker thread within 35 m (the nearest eight at most) and let go 20 seconds after you
  leave. `--one-offs` holds a car show of them (`--open-up` opens every door and lid); `SOURCES.md` there says what each is based on.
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

## Bikes and scooters

`game/src/bikes/`: bicycles that balance their turns, pedal to real speeds, brake, stoppie, bunny hop
and throw their rider in a crash; share bikes at docks; rental e-scooters ridden standing on the deck.

## Boats

Twelve boats, from a jet ski and a canoe to a tug and a fireboat, float on their real hull shapes. See
[[Water and Wildlife|Water-and-Wildlife]].

## Adding a one-off

Write its spec in `tools/cars/oneoffs/specs_*.py` and its driving numbers in `catalogue.py`, build it with
`build.py --pack`, copy the packs to `assets/cars/<slug>/` and run `catalogue.py` (it writes
`game/src/OneOffCars.inc`). The slug must be the maker and name, lower case with dashes, so The Collection finds it.

Before it goes in, run `check_fit.py`: it sweeps each tyre through full lock, bump and droop (the cars'
own `tools/cars/check_wheels.py`) using the car's steering lock and suspension travel from `wheelfit.json`.
Each one-off's `.json` also carries `pivots` (`engine` about its crank, `exhaust` at its front hanger: both are
separate meshes that shake) and `points` (`tow_front`, `tow_rear`, four `jack_points`, plus `hitch` and `winch`
where the car has one), in the game frame: nose +Z, left +X, ground at y = 0.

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
