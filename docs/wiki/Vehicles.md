# Vehicles

![Driving, chase camera](../screenshots/latest/chase-cam.jpg)

Every vehicle made for the game, with pictures and facts, is in the [[Vehicle Catalogue|Vehicle-Catalogue]]. This page is about how they drive and break.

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
  `periodCarModel` picks one by what was sold and how old it would be. The crime game lists them (and
  AEON) only so its hidden time car can work; `everydayCar` keeps them out of its streets, jobs and missions.
  The police and ambulance crews get theirs from `serviceCarModel`: black and white with one turning red
  beacon and a mechanical siren before 1980, today's light bars after. Equipment and lettering: `service.py`.
- **Old Shy Town's traffic** (`PeriodTraffic.cpp`, crime game in 1871 and 1926): red and cream electric
  streetcars under the trolley wire (horse cars on the rails before 1893), 1920s tourers, sedans and
  trucks, delivery wagons and buggies with trotting horses. They run on a clock timetable down the
  streets, one block at a time, and are solid near Teo; 1920s cars stand parked at the kerbs. In 1871 the
  lake schooners moor along the river and the harbour piers (`PeriodHarbour.cpp`). In 1926 the police
  drive a black Halden Eight squad car (1924-1931: running boards, a mechanical siren, gold POLICE
  lettering, no beacon, `halden-eight-police`), and from 1906 on mounted officers ride in the traffic
  (`PeriodKind::Mounted`); Shy Town's mounted squad did not exist yet in 1871. Horses walk four-beat and trot in diagonal pairs on
  legs that bend at the knee and hock, and rest a hind leg when they stand.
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

## Adding a car

1. Add its shape and details in `game/src/CarModels.cpp` (or a Blender design in `tools/cars/designs/`
   built with `build_car.py`, committing the outputs so a fresh clone needs no Blender).
2. Add its handling section to `assets/handling/handling.txt`.
3. `RedlineDrivingChecks` drives every model on a test track (0-100, top speed, brakes, grip) and
   `RedlineCrashChecks` crashes every model into a wall: both must pass.
   `tools/cars/check_pack.py` reads every built pack back, and `tools/cars/check_wheels.py` sweeps
   each tyre through full steering lock, full bump and full droop: no tyre may touch its body, and
   its top must tuck under the fender lip. Rear wheels may be bigger than the fronts
   (`CarDesign::rearWheelRadius`/`rearTyreWidth`, staggered like many supercars).
4. Give it a plain, made-up make and model name (no real brands, no puns), as one generation of a
   family in [[Vehicle Families|Vehicle-Families]]. See [[Contributing]].
5. Add a README shot.

The standard for cars is as close to real life as possible: real depth and style, see-through grilles
showing what's behind them, real tread, a full modelled interior.
