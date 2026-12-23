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
- **The Collection's one-offs** (`tools/cars/oneoffs/`, `game/src/OneOffCars.cpp`): 24 cars from 1926 to
  2019, each modelled in Blender from Python scripts at 500,000 to 870,000 triangles, with every door,
  hood, trunk, wheel, brake and the steering wheel a separate piece on its own hinge. A light copy (a 58k
  body, a far body, light wheels) is always loaded: it's what you see past 15 m, what casts the shadow and
  what a crash bends. The full car is read on a worker thread within 35 m (the nearest eight at most) and let go 20 seconds after you
  leave. `--one-offs` holds a car show of them (`--open-up` opens every door and lid); `SOURCES.md` there says what each is based on.
- **The custom cars** (`tools/cars/custom/`): 24 more, from the Redfield Coyle 32 hot rod to the electric Voltra E-One, modelled
  outside the game in Blender from Python scripts at about 860,000 triangles, brought in by the reworked vehicles' importer and
  loaded the same way. `tools/cars/custom/catalogue.py` holds their names and driving numbers (estimates, near the class of car
  each is sized on). They are in the game's list but nobody drives them in the city yet: `--custom-cars` holds a car show of
  them and `--drive 61` to `84` puts you in one.
- **Reworked vehicles** (`tools/cars/reworked/`): everyday cars and trailers getting full Blender models in place
  of the ones built in code, at the same detail as The Collection and loaded the same way. In so far: the Hoshida
  Serene, Sorano Pace, Garland Trailmaster, G-1500 and G-1500 Ridgeback, Halden Brawler, Rhenwald R5, Voltaic Arc, Albrecht 920 Kestrel, the Halden
  Brawler Pursuit police car (its roof bar's own lamps flash), the Varenna Fulmine (its doors swing up), the Garland G-650 rollback,
  the ComEdy bucket truck, the Overland 590 sleeper tractor and its box trailer, tanker and flatbed, and the city's
  working trucks and vans: school bus, street sweeper, snow plow, pothole patcher, refuse packer, fire pumper, ambulance,
  kennel van, removal van, mail truck, Mister Melty's ice cream van, the four stations' news trucks and the contractors' dump truck, concrete mixer and boom truck, and the National Guard's Ardent troop carrier and Bastion Rampart armoured car (its door ram, turret and roof hatch work).
  Their equipment works on its own joints from two tiles in the vehicle menu, back doors and equipment: the plow and its
  wing drop, the brooms swing out and spin, the packer packs and lifts its tailgate, the mast or dish goes up, the bus
  swings out its stop arm (its red lamps flash), the arrow board, ladder rack, kennels and serving window open, the dump body tips on its ram, the mixer's drum turns and its chute unfolds, the
  boom truck stands on its outriggers and raises its crane. Which
  piece moves how is in `<model>.gear`, written by `tools/cars/reworked/gear.py`.
  Their wipers sweep in the rain while the engine runs, faster the harder it falls and now and then in a drizzle: head, arm and
  blade each move on their own pivot, so the rubber follows the curve of the glass (`vehicles/Wipers.h`, `tools/cars/reworked/wipers.py`).
  A trailer's landing legs wind down when it's dropped and each axle rides its own bumps; the pickup's solid rear
  axle lifts and tilts with its wheels, and its tailgate drops. `--drive N` puts you in one, `--open-up` opens it all,
  the bucket truck's booms, rams and outriggers do the line crews' work (`city/Boom.h`; `--drive 15 --boom-up 1` shows it),
  the rollback's bed slides back and tips its tail to the road from the vehicle menu's **Bed** tile (stopped, engine on),
  taking a car on its deck with it, and `--semi 0|1|2 --drop-trailer` leaves the trailer standing by the tractor.
- **The time car**, the Aeon Hourglass: 850,000 triangles up close, gullwing doors, a hood and reactor lid that open, wheels that
  fold flat into thrusters, a keypad and lever you press, and either of its two reactors (`timetravel/TimeCarParts.cpp`,
  `tools/cars/reworked/import_hourglass.py`).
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

## Adding a one-off

Write its spec in `tools/cars/oneoffs/specs_*.py` and its driving numbers in `catalogue.py`, build it with
`build.py --pack`, copy the packs to `assets/cars/<slug>/` and run `catalogue.py` (it writes
`game/src/OneOffCars.inc`). The slug must be the maker and name, lower case with dashes, so The Collection finds it.

Before it goes in, run `check_fit.py`: it sweeps each tyre through full lock, bump and droop (the cars'
own `tools/cars/check_wheels.py`) using the car's steering lock and suspension travel from `wheelfit.json`.
Each one-off's `.json` also carries `pivots` (`engine` about its crank, `exhaust` at its front hanger: both are
separate meshes that shake) and `points` (`tow_front`, `tow_rear`, four `jack_points`, plus `hitch` and `winch`
where the car has one), in the game frame: nose +Z, left +X, ground at y = 0.

## Bringing in a reworked vehicle

`python tools/cars/reworked/import_vehicle.py <folder> <key> --slug <slug>` turns a finished vehicle (`<key>.glb`,
`<key>_lods.glb` and `<key>.json`, nose +Z, separate named pieces) into the two packs in `assets/cars/<slug>/`, measures
it for the catalogue (`game/src/ReworkedCars.inc`: size, axles, seats, engine, hinges, exhaust tips) and numbers its
licence plates. The game draws only the front of a surface, so the importer turns any part built inside out the right
way round and refuses a vehicle whose tyres still face inward. Then run `RedlineDrivingChecks` and `RedlineCrashChecks`.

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
