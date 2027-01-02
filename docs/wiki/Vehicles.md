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
- **The Collection's one-offs** (`tools/cars/oneoffs/`, `game/src/OneOffCars.cpp`): 48 cars from 1926 to
  2024 (the second 24 are each make's family, a car an era: Garland, Calloway, Halden, Kessick, Holloway,
  Sorano, Voltaic and Packwood keep their make's three cues from generation to generation), each modelled in Blender from Python scripts at 500,000 to 870,000 triangles, with every door,
  hood, trunk, wheel, brake and the steering wheel a separate piece on its own hinge. A light copy (a 58k
  body, a far body, light wheels) is always loaded: it's what you see past 15 m, what casts the shadow and
  what a crash bends. The full car is read on a worker thread within 35 m (the nearest eight at most) and let go 20 seconds after you
  leave. `--one-offs` holds a car show of them (`--open-up` opens every door and lid); `SOURCES.md` there says what each is based on.
- **Finding the Collection** (`game/src/buildings/Collection.cpp`): every one of the 48 is unique and waits at
  one fixed spot of its own, picked from its story (`OneOff::Spot`): at a **kerb** on a street, at the kerb
  outside a modelled **landmark** or place (the Ironside outside the 1st District station, the Calloway Sovereign
  Eight outside Union Lake Bank), in the gate bay of a fenced **yard** in the Stockyards or Steel Harbor, or
  inside a **garage** with its roll-up door open (the room behind it is part of the building and its collision,
  so you drive straight out). Where the story's place isn't a modelled building, a sign at the spot says what
  it is ("COACH HOUSE" over a door, "UNION PACKING CO." at a yard gate, "HOTEL AMBASSADEUR VALET" at a kerb).
  Some wait under a dust cover that comes off when you walk up. No two share a street, a yard or a building;
  parked cars and street furniture keep clear of their kerbs and ways out. Drive one into Marina Towers and
  it's yours for good (story flag `collection.<id>`), parked in its own bay. None of them is ever in traffic.
- **Marina Towers' big-vehicle garage** (`game/src/buildings/MarinaGarage.*`): one level dug under the plaza
  between the two cobs, 5.5 m clear (4.9 m under its beams), for what the spirals can't take: buses, semis with
  their trailers, RVs, fire engines, the city's trucks. The way in is a two-way ramp off the east street (6.2 m
  down over 67 m, at most 14%, eased at both ends so long overhangs don't scrape). Inside: 12 pull-through bays
  5 x 26 m (a semi with a 53 ft trailer drives in from the north aisle and out onto the south one; the traffic
  goes one way round: west along the north aisle, east along the south one), 5 long bays along the south wall,
  a drive-through wash bay, a workshop corner, stairs up to the plaza, and both cobs' lifts stop there. Anything
  left standing in a bay is kept (save lines `biggarage ...`, a semi with its trailer) and back when you return.
  The Collection's cars too long for a petal bay (over 6.2 m or 2.45 m wide) have their plaqued bays down
  here, and the school bus has its own yellow bay. Drive a big vehicle into the towers' drive-in and you're
  told to take the ramp. Dev flag `--marina-garage` fills a few bays for pictures.
- **Cabins at the detail raise's level** (first: the Halden Brawler 440; the rest follow in batches): the
  seats, dash, console, door cards and floor are sculpted from closed lofted parts (`tools/cars/oneoffs/eracab.py`
  for production cars, `supercab.py` for supercars) with stitched seams, a door sill plate with the car's name and
  lit dials. Trim needs no UVs: a pack marks each cabin vertex with a trim code in `uv.x` (`uv.y` -1 = inside) and
  the lit shaders lay it on in the car's own frame: 1-6 are real scans (leather, worn leather, suede, carpet,
  vinyl, cloth; credited in `assets/CREDITS.md`), 7 moulded plastic, 8 soft-touch, 9 brushed metal, 10 mesh,
  11 carbon fibre (the last five drawn by the shader). A handed-over pack made before the converter set the inside
  mark gets it as it loads (`markCarInside` in `game/src/OneOffCars.cpp`, the same rule as `convert.py`'s
  `mark_inside`: above the sill, inside the body's outline, away from the wheel arches), so road mud stays off its
  seats, dash and door cards. A pack that carries marks already keeps them, and the rule still runs on what it
  left unmarked (a detail-raised cabin marks only what it trims: without the rule, chrome dash lettering and a
  truck's fuel tank took road grime as if outside). The fraction of the code is how worn by hands it is (a
  steering rim). In a car or at its open door the exposure opens up, as a camera's does looking into a cabin
  (`REDLINE_NO_CABIN_EXPOSURE=1` to compare). Up close a car may take 1.9M triangles and 80 MB on the GPU
  (`RedlineDrivingChecks`); `check_seats.py` checks the seats and the cabin from inside.
- **Traffic cars' cabins** (the eight everyday cars: Serene, Pace, Brawler, Trailmaster, G-1500, Kestrel,
  Rhenwald R5, Arc) keep vvslov's own dash, colours and layout; `tools/cars/newset/recab.py SLUG IN OUT`
  re-trims a handed-over near pack in place: it codes every cabin triangle by where it sits (seat cloth or
  leather, carpet floor, headliner cloth, moulded or soft-touch dash, the make's leather, gloss or satin band),
  sews stitching along the seats' real seams (pleats pressed into one panel stay bare), and adds floor mats with
  bound edges, seat belts on the B-pillar with their buckles, screws and switch arrows on the door cards, a
  clutch and a manual shifter where the car has one, the make's own wheel shape and instrument light colour,
  then bakes ambient occlusion over the cabin. Only `<slug>.near.carpack` changes (about 1 MB more each); the
  light pack is the one the game reads today (the intake keeps the same cabin zipped with its newer far bodies).
  The second batch does the same for the city's working cars and cabs: Checkered Metro Cab, Redfield Marshal,
  Serene Hybrid Cab, Haven Access Cab, Brawler and Trailmaster Pursuit, Haulmate ambulance, Garrity parcel van,
  Haulmate Passenger and G-1500 Ridgeback. Its spec keys: `tint` (keeps a glossy dark plastic's colour under a
  matte code), `front_bench`, `rear_seat` (the patrol cars' moulded prisoner bench), `floor` (a van's floor sits
  far below its seats), `dash_fill` (closes the heavy vans' gap between dash top and cowl) and `gear`: a two-way
  radio head with its hand mic and curly cord, a clipboard of job sheets, a parcel scanner in its cradle, each
  found against the cab's own dash by a ray from the seats. Light roof linings take the suede scan's fine nap.
  The vans keep their glossy rubber floors (`keep_floor`) and get ribbed rubber mats (`mat_code`, since carpet
  mats read black in a deep footwell's shade); the heavy vans get a closed step well with a ribbed aluminium
  threshold plate (`step_well`) and a rounded two-piece column cover (`column_cover`). Before it writes a pack,
  `recab.py` counts each part's triangles outside the cabin box against the original and refuses (exit 2) if
  any are missing; `recab.py SLUG ORIG FINISHED --check` runs the same test on a finished pack. (An early
  cleanup step had taken grille slats and nose pieces off nine cars; every batch 1 and 2 zip was rebuilt.)
  The third batch covers the vans, buses and work trucks: Haulmate work van, Garrity 3500 prisoner transport,
  Excess 3500 removal van, Mister Melty soft-serve step van, Pelicant sweeper, Arrogant XT pumper, Roadhog 590,
  Barecat armoured car, the Metroline 40 city bus and the Vision school bus. New spec keys: `z0`/`z1`/`roof`
  (a bus's saloon zone; `z1` keeps a cab-over truck's bonnet out of the cabin), `seat_rgb` (bus passenger seats
  picked by colour), `dials` (moves a dark panel that hid the dial faces behind it), `clip_at`/`clip_paper`
  (where the clipboard sits and its paper's tone), `dash_top_dy`/`dash_top_even` (one even tone across a van's
  low dash top, which had a stair-stepped darker patch), `footwell_wall` (off for a floor that runs flat to the
  windscreen), `dash_low` and `toe_board` (the under-dash and toe board carpeted or grained instead of moulded,
  which took the shader's kick scuffs in jagged pale patches).
  The fifth batch covers the city's work trucks: the Xpeditious rear packer, Overhand 28 front loader,
  Sidewinder 28 recycling truck, Workstir patcher, Snowstir 7400 plow, G-650 rollback, Skyline 107 ladder truck,
  Econo-Lie kennel van and G-750 bucket truck (built on today's light packs; versions on the far-body zips wait in
  Redline-Vehicles for the far-body loader). New spec
  key: `card_insert` (off: one finish over the whole door card, with no lighter "insert" picked out by colour; on
  the work cabs that cut the card's pale strip into a sawtooth).
  The sixth batch covers the next most-seen traffic: the two box vans in everyday traffic (G-650 Mover 26, Hikari
  16) and the seven supercars parked at the kerb in the wealthy districts that weren't raised yet (Vesper GT8,
  Kestrel V10, E-One, Serafino V12, Cuneo 512, Apex GT3 R, Stormhawk 66). The Apex GT3 R race car keeps its bare
  grey floor (`keep_floor`) with ribbed rubber mats; the E-One's white door cards take `card_insert` off.
- **Supercars' own engine bays** (batch 4): about twenty of vvslov's supercars shared one stand-in engine (a dark
  block, two red coil-overs across it). `tools/cars/newset/rebay.py SLUG IN OUT --parts P` finds the stand-in by
  its coils, takes it out and builds the car's own engine in its place (flat-six and flat-twelve air-cooled, V6 to
  W16, an electric drive unit; the Halcyon Turbine keeps vvslov's own turbines) with the bay kit around it (`tools/cars/oneoffs/midbay.py`: turbos or collectors,
  intercoolers, coolant header, harness, transaxle). Modern V engines get open throttle trumpets on a carbon tray
  (naturally aspirated V10s and V12s) or a carbon cover with the maker's badge, polished runners, coil packs and a
  strut brace in the maker's own finish (`brace_look`: Falke titanium, Lancet carbon, Serafino polished alloy,
  Valdoro gold, Vargr black flat bar, Minato gunmetal, Halcyon brushed alloy, Sovrano chrome flat bar); where vvslov painted the stand-in's cam covers (the Umbra's orange, the
  Stormhawks' blue) the new ones are painted the same, and his red pushrod coil-overs stay where he put them.
  His own bay pieces around the stand-in (tube frames, boxes, light strips) come back wherever the new engine
  leaves room. Every piece must clear the body and stay under the shut lid (the lid and any engine glass count),
  and nothing reaches back to the tail. `tools/cars/newset/seatdrop.py` fits the seats to the seated driver: it lowers a low car's front
  seats (frame to the floor, cushion pressed thinner, hips down in the `.parts`), lays the backs back about the
  cushion seam as far as the bulkhead allows (`--recline`), and brings the wheel back level on a longer column
  shroud (`--reach`, up to 18 cm, the `.parts` steering pivot with it); the backrest angle it ends at is written
  as `seat_back SEAT DEG` in the `.parts`. Where a head still meets the roof, `--sink` presses a shallow seat
  well into the floor pan and the underbody together (never below the car's lowest point; `--cushion-keep` lets a cushion press thinner than half), and `--liner-up`
  lifts the roof lining over the front seats toward the roof skin; no roof is raised. Headrest pads and
  harness slots lay back with their seat. Bare metal inside a car (`uv.y` -1) gets a small share of the cabin's
  daylight lift as a sheen in its own grey, mostly on its upward faces.
  A car no driver fits in is redesigned, never given a bubble or an add-on (vvslov, 12-31). The first is the
  Falke K12 (`tools/cars/newset/k12_rework.py`): its wheel rim sat on the driver's thighs, so the seated pose
  lifted him into the roof. The greenhouse is raised 20 cm in one smooth warp (the roof at 1.13 m, just over
  the 1.10 m rear wing, so the top of his hair clears it sitting upright or in the seated pose; the nose,
  doors, door mirrors and wing as they were), the roll cage's roof bars rise
  with it and spread out to the side glass, the sun visors fold up against the new lining, and the wheel with
  its column and shroud moves 8 cm up and 5 cm forward. So the front doesn't look squashed under the taller
  roof, the front wings and nose then rise 7 cm in one smooth stretch (`k12_nose.py`; the top of the front arch
  stays, so it still hugs the tyre). The middle and far bodies carry the same roof and nose.
- **Period cars**: the time travel game's Springfield is parked and driven by the year. Seven made-up
  cars of the 1940s and 50s (chrome bumpers, eggcrate grilles, whitewalls, bench seats): the Garland
  Crestway, Crestway Sport Coupe, Crestway Estate, Fleetway and Hauler, the Halden Custom and the Regent
  Sovereign. Their bodies are vvslov's models (converted by `tools/cars/newset/convert.py`, full pieces up
  close: doors, hood, trunk, wipers, needles), read from Redline-Vehicles over the first versions, which
  `tools/cars/period/build_period_car.py` still builds in Blender from the measurements in `models.py` (used
  without access to the packs). They are judged by their day in `RedlineDrivingChecks` (drums, bias-ply tyres,
  a two-speed automatic);
  `periodCarModel` picks one by what was sold and how old it would be. The crime game lists them (and
  AEON) only so its hidden time car can work; `everydayCar` keeps them out of its streets, jobs and missions.
  The police and ambulance crews get theirs from `serviceCarModel`: black and white with one turning red
  beacon and a mechanical siren before 1980, today's light bars after. Equipment and lettering: `service.py`.
  A handed-over emergency vehicle's flashing lamps (`lamp_beacon_red` / `_blue` in its file, the `beacon`
  boxes in its `.parts`) light on the lamps' own faces (`ServiceView::lightBar`), found in its body and its
  work pieces inside each box: a box is drawn lit only when no faces are found and it is lamp-sized (35 cm).
  Lighting the whole box made a fire truck's row of side LEDs one glowing slab down its flank.
- **The time car** (AEON, the Aeon One): vvslov's rebuilt Hourglass, 850,000 triangles up close, read from
  Redline-Vehicles (`vehicles/aeon/`) over the first build in `assets/cars/aeon/`, with the same hinges and
  keys; its gullwing doors, reactor lid and (new) hood open (`--open-up`). `game/src/timetravel/TimeCarParts.cpp`
  moves its pieces.
- **Old Shy Town's traffic** (`PeriodTraffic.cpp`, crime game in 1871 and 1926): red and cream electric
  streetcars under the trolley wire (horse cars on the rails before 1893), 1920s tourers, sedans and
  trucks, delivery wagons and buggies with trotting horses. They run on a clock timetable down the
  streets, one block at a time, and are solid near Teo; 1920s cars stand parked at the kerbs. In 1871 the
  lake schooners moor along the river and the harbour piers (`PeriodHarbour.cpp`). In 1926 the police
  drive a black Halden Eight squad car (1924-1931: running boards, a mechanical siren, gold POLICE
  lettering, no beacon, `halden-eight-police`), and from 1906 on mounted officers ride in the traffic
  (`PeriodKind::Mounted`); Shy Town's mounted squad did not exist yet in 1871. Horses walk four-beat and trot in diagonal pairs on
  legs that bend at the knee and hock, and rest a hind leg when they stand.
- **Heavy trucks and trailers** (vvslov's handed-over set, converted by `tools/cars/newset/heavy.py`,
  checked by `check_heavy.py`): the Overland 590 tractor and its three Tollgate trailers (Longbox 53 van,
  Vessel 9000 tanker, Plank 48 flatbed), the Ironhead Quarry Dump, Stonebridge Mixer 10, Liftway 40 Boom
  Truck, Ardent Defense Troop Carrier and Bastion Rampart, about 720,000 triangles each up close. Twin
  tyres, tandems and lift axles are drawn as they are; the physics carries a tandem as one axle pair.
  Each truck's working parts move on its **job controls** (`Car::work`, stepped in `CarSystem::stepWork`;
  a crew or a mission sets one by name in `Car::jobs`):
  - **Hooking up a trailer**: back the tractor straight under a standing trailer (within about 20 degrees
    and half a metre of its line). The plate slides in under the trailer's nose, the jaws lock once the
    kingpin is over the slot, and the landing legs wind up; then drive away with it. A standing trailer's
    legs hold its kingpin plate just over the highest fifth wheel of any tractor, so every tractor fits
    under every trailer (`CarSystem::stepCoupling`, `CarSystem::couple`). Before, a trailer put down on
    its own stood on its wound-up leg stubs, nose down 30 cm, too low for any tractor.
    `RedlineCouplingChecks` backs every tractor under every trailer and pulls away with it, and times
    each tractor bobtail and at 80,000 lb (0-80 km/h about 13 s and 45 s, governed at 108 km/h);
  - fifth wheel rocking under the trailer, landing legs wound down whenever a trailer stands alone,
    trailer back doors (lock rods first) on `cargo`, a tanker's hatches on `loading`;
  - dump truck: the trunk switch tips the body (`hoist`) once the roll tarp (`tarp`) has rolled off, the
    ram follows the body by vvslov's table, the tailgate hangs plumb; once the body is well up the load
    empties from the top down (`fill`, about 15 s) and pours off the floor's end in a loose stream with
    dust, and the truck gets lighter (`Vehicle::setLoad`); the tarp closes over a load whenever the body
    is down;
  - mixer: the drum turns on its tilted axis (3 rpm carrying, 12 rpm backwards to pour) with the rollers
    under it; the trunk switch unfolds the chute, swings it to the kerb and lowers it (`chute`), and the
    concrete runs down the chute and off its lip (8 yd in about three minutes); the pusher axle lifts its
    wheels and squeezes its air bags when the drum is empty (`lift`);
  - what they pour stays on the road for 15 minutes (`CarSystem::heaps`, drawn by
    `vehicles/HeavyLoadView`): stone as a cone at its angle of repose, solid to cars (a Jolt convex hull,
    made once the tipping truck has pulled clear of it), concrete as a wet grey pool;
  - clearance and marker lamps (Lamp kind 7) light amber and red with the headlights, a trailer's from the
    tractor's plug;
  - boom truck: `outriggers` out then down, `boom` up past 27 degrees before `slew` swings it, `reach`
    slides the sections and pays off the rope, the hook hangs plumb, all in a safe order;
  - troop carrier: tailgate with its folding stays and the canvas flap (trunk), gun ring and hatches
    (`gunner`), brush guard drops before the hood lifts; Rampart: ram down then out (`assault`), turret
    and hatch (`gunner`), every gun port on `gunports`.
  `--heavy-work hoist=0.8,tarp=0` (or `REDLINE_HEAVY_WORK`) sets job controls on every heavy truck at once.
  Heavy trucks are governed at 110 km/h like fleet trucks (`governed_speed` in the handling file, m/s;
  0 = none), and spawn clean (no chrome pitting). `--engine-on` starts the `--drive` car's engine and
  puts its lights on, for night stills.
- **City service vehicles and the city's own trucks** (vvslov's Round 1 sets, converted by
  `tools/cars/newset/service.py`, which builds on `heavy.py`; checked by `check_heavy.py`). The 14 Redline service
  trucks replace the old drawn ones under the same numbers and names: ambulance, pumper, packer, sweeper, rollback,
  patcher, bucket truck, kennel van, removal van, mail truck, school bus, plow, ice cream van and the news live
  trucks (one per station). New ones take catalogue numbers 170-219 (240-263 are the pickups below, 264-279 the military set); numbers up to
  170 that no set has filled yet are hidden placeholders, and a vehicle whose pack is missing keeps its number the
  same way. So far: 170-175 the Garrity 3500 Parcel and Prisoner Transport vans, the Garland Haulmate work and
  passenger vans, the G-650 Mover 26 box truck with its liftgate and the Kazehara Hikari 16 cab-over; 176 the
  Prairie Coach Metroline 40 city bus; 177 the Hollis Sidewinder 28 side loader; 178 the Hollis Overhand 28 front
  loader; 179 the Halberd Skyline 107 aerial ladder truck.
  `service.py`'s tables say what each truck's parts do. `JOBS` puts each piece on a job control, with a table where
  one control runs a sequence: the side loader's `cart` cycle reaches out, grips, lifts and empties a cart; the
  front loader's `bin` cycle lays its forks flat, lifts the bin over the cab and tips it; `pack` and `eject` run
  the packers. `PATCH` fills in moves a file leaves unmeasured (the ladder's three 7.35 m fly sections, 107 ft
  in all). `REST` moves a piece's resting place (the plow's stowed wing rests 7 degrees out, clear of its back
  tyre). `TUCK` moves small loose chassis parts out of the steered tyres' way (the city bus's air spring brackets,
  so it keeps its full 42 degree lock). `LOCK` and `BUMP` cap the lock and bump where the tyres would otherwise
  touch. Tandems get a third axle.
  Other piece drivers: `aim:` (a ram's barrel and rod point at each other's pins), `level` (a bucket stays level),
  `spin_*` job controls (turn round and round at the rpm a crew sets), and `kneel` (`.parts` `kneel 0.1`: the
  bus lets its front kerb corner down on its suspension). `rear_steer 1` steers the back axle (the sweeper,
  `VehicleSettings::rearSteer`).
  Crews drive these parts (`CityServices::workParts`, `EmergencyServices::workParts`): the packer's tippers and
  blade, the sweeper's brooms, the rollback's bed and winch, the patcher's augers, the line crew's outriggers and
  booms, the plow's blade, wing and spreader, the school bus's stop arm, the ice cream van's counter, the news
  masts aimed at the story, the city bus's kneel, doors and ramp, the pumper's pump and hoses, the ambulance's
  cot, and the aerial at building fires (outriggers set, ladder raised and run out to the worst room's windows).
- **Pickups, off-roaders and utility trucks** (vvslov's Round 1 trucks set, 24, catalogue numbers 240-263; converted
  by `tools/cars/newset/trucks.py` on top of `service.py`, checked by `check_heavy.py`). Everyday ones: the Harlan
  Bandera 84 (lifted 1984 4x4) and Bandera HD (dually diesel), Dustwolf Hundred (1956) and Thunder (1993 street
  truck), Kazehara Yamaneko 4WD, Voltra Haul (electric), Minato Pixel Hako (kei truck), Harlan Cayuse 71 and Talus,
  Nordlund Kodiak B2. These turn up in traffic (about 1 car in 12, `pickupModelAt`, weighted by
  `CarDesign::pickupShare`) and at the kerb (1 in 16), read in on demand. To buy or find only: the Dustwolf Baja
  trophy truck and R6 six-wheeler, Harlan Gila rock racer and Mawler monster truck, Nordlund Kodiak A1 (1952),
  Fjell Raid rally truck and Fjell Expedition camper, the Harlan Drudge army trucks (Drudge, Drudge Six, Drudge II,
  Drudge Shield), the Redfield Interstate 89 sleeper tractor and Interstate COE car hauler, and the Kazehara Hikari
  show truck. `trucks.py`'s tables: `MASS` (from the real truck each was studied from), `LOCK`, `DRIVE` (the file's
  drive word where its shafts say otherwise), `CLEAR` (how far each one's tyres rise before they touch anything:
  under 9 cm, the body is lifted off its axles by the difference), `HUBS` (hubs drawn on a beam axle end at the
  tyre) and `SQUEEZE` (loose parts drawn in from a steered tyre's path). Engines, gearboxes, top speeds and
  centres of mass are in `addTruckSet` (`NewSetCars.cpp`); the drive axles come from the pack's `drive` line.
  Before 1975 they run on bias-ply grip. The steering's tie rods and drag links slide with the wheels
  (`steerslide`). `--show-only N --doors-open 1` stills it with its doors, hood and trunk or tailgate open.
- **Semis** (vvslov's Round 1 semis set, catalogue numbers 180-206, `addSemiSet` in `NewSetCars.cpp`): twenty
  tractors from the 1939 Corliss Parade 39 streamliner to the 2026 Voltra Longhaul electric (Redfield Interstate
  54, 78, Showline, Outback road train and Slipstream; Harlan Bullock 65, Bullock Heavy, Yardhand yard spotter and
  Wildfire jet truck; Nordlund Fjell V8, Torp and GP race truck; Corliss Panorama 74; Hartwin Fernzug 73;
  Montresca Autostrada; Ashcombe Drayman 59; Kazehara Kaido; Armorique Phare) and seven trailers (the Parade 39's
  own, Tollgate Coldbox 53 reefer, Lowline 55 lowboy, Boxframe 40 container chassis, Sidecast 23 side tipper and
  Autorack 8 car hauler, Hartwin Planwagen 136 curtainsider). The files are LOD0 models of about 2 million
  triangles with no game section: `tools/cars/newset/semis_prep.py` (Blender's Python) thins each to the close-up
  limit, centres it, names its pieces, gives its LEDs the game's lamp materials by where they sit and reads its
  axles, tyres, lock, seats, kingpin and the trailers' points off the model; `semis.py` converts it (tractors
  through `service.py`, trailers through `heavy.py`) with its tables: `LOCK`, `CLEAR` (tyre rise; under 9 cm the
  body goes up off its axles by the difference), `STRETCH` (rear fender skirts eased out off a tyre's shoulder),
  `DRIVERS` (what each piece answers to) and the files' own poses for how far each piece of a group goes. A
  cab-over's cab tilts on the hood switch, its front panel first; luggage lockers stay on the trunk; a pusher
  axle (Bullock Heavy) lifts when it runs without a trailer; a third drive axle (Outback) or a tri-axle trailer's
  middle axle rolls on its own; a trailer's poses (the reefer's sliding tandem, the lowboy's neck and outriggers,
  the tipper's tub, the hauler's decks and ramps) are its job controls. The jet truck's thrust drives its back
  wheels (held to 250 km/h).
- **Military, wheeled** (vvslov's Round 1 military set, catalogue numbers 264-272, `addMilitarySet` in
  `NewSetCars.cpp`; the set's tracked vehicles follow at 273-279, its four aircraft go to the aircraft work):
  the Harlan Packrat Cargo, Gunner and Skylance 4x4s, Bastion Outrider, Harlan Haymaker Six 6x6, Harlan Ironback 8x8
  with its crane, Corvane Volley 6x6 rocket launcher, Severnik Bobr amphibious 8x8 and Corvane Palisade 8x8. The
  files come with a game section of their own, not centred: `tools/cars/newset/military_prep.py` thins each like
  the semis, centres it, renames its wheels by axle (a second steered axle is `F2`) and turns its lenses into lamps by
  colour and where they sit; `military.py` converts it through `service.py` with `CLEAR`, `LOCK` and the families of
  what each piece answers to. Doors and the hood are the game's own; tailgates, ramps, lockers and the troops' roof
  hatches are the trunk switch, and so are the crew's hatches, the weapon mounts, the Ironback's crane and the
  Bobr's wave board (job controls `hatches`, `aim`, `firing`, `crane`, `swimming`: a crew or mission sets each).
  Suspension arms swing with their wheels, beam axles roll with theirs, and a second steered axle's wheels turn on
  their own knuckles. Front wheels on geared hubs steer about their kingpin (`kingpin` in the `.parts`), not their
  own centre, as the model's tie rods and arms expect. Hydraulic rams come in pairs that aim at each other's pins
  (`aim:<partner>`), so the rod stays in its barrel however far the launcher, cab or crane goes (and stretches when it
  is too short); tie rods and drag links slide with the steering, drop arms swing with it, and the Ironback's hook
  hangs plumb (`level`). Their paint is flat army paint, no car clear coat (`Paint` uv.x 3, or -3 for a fixed colour:
  `convert.FLAT_PAINT`, set while `military.py` converts).
- **Military, tracked** (catalogue numbers 273-279, in `addMilitarySet`): the Corvane Redoubt Mk I (1944), Rhenwald
  Keiler (1943), Severnik Rosomakha (1943) and Corvane Redoubt VI (2008) tanks, the Ardent Drover tracked carrier
  (1962) and the Ardent Sabreur infantry fighting vehicle (1988). Last comes the Corvane Bastille (1958, 279), a 480-tonne rolling fortress on three
  track units a side with a crew of 20, held to 12 km/h (`tools/cars/newset/bastille_prep.py` finds each unit's loop
  from its track and readies it as `tracked_prep.py` does; its units' own king-pin steering stays still, so it turns by
  skid steering, slowly: `pivotDegreesPerSecond` 8). Its light copy (what the game draws past ~9 m from the hull) is its
  own full model's hull and turret, not thinned a second time (`bastille_prep.py --lod1`, 450k): the handover's
  150k copy broke into shards and gaps over 20 m of flat plates, and a second thinning took the tops off thin strips
  such as the stern step's grating, the floor walked to its door.
  `tools/cars/newset/tracked_prep.py` renames the first and last road wheels of each side `wheel_F`/`wheel_R` (the
  four physics wheels) and the rest `roadwheel_N`, splits each track into its shoes and writes the loop they run
  round; `military.py` converts it as for the wheeled ones (`tracked 1` and `track_length` in the `.parts`).
  They drive with `VehicleSettings::skidSteer` (`physics/Vehicle.cpp`; a crawler is `tracked`): no wheel steering. The steering asks for a turn
  rate, which the tracks give as a twist on the hull: on the spot full lock turns it where it stands (one track
  forward, one back), and under way the turn is wider the faster it goes. The tracks' sideways grip eases as they're
  steered, and the brakes are sized for the vehicle's own weight. Each side's sprocket, idler and road wheels spin
  with that side's track, and the shoes run round the loop at the track's speed.
- **Driving** on Jolt's vehicle constraint (`physics/Vehicle.h`): springs, tyres with weight transfer,
  a torque curve, gearbox and brakes; road grip changes with rain, snow, slush and ice.
- **vvslov's everyday cars** (the first 24, `addRealisticCars` in `game/src/NewSetCars.cpp`): 23 cars from the
  1932 Redfield Coyle 32 hot rod to today's, every piece modelled, in traffic and at the kerbs like any car
  (the 24th, a modern limousine, is the **Regent Laureate**). The first Ronin GTR-6 is the **Kazehara Kensei**
  (vvslov kept both Ronins; the other comes with the true-to-life set). The lightest two (Minato Pixel 660, Coyle 32)
  have softer crumple zones (`CarDesign::crumple`), so they fold as far as a normal car in the same crash.
- **City cars** (`addCityCars`): the Checkered Metro Cab, Hoshida Serene Hybrid Cab and Hoshida Haven Access
  Cab drive as taxis in traffic (the Access Cab's sliding rear doors run out and back along their track,
  `PiecePart::path`); the **Garland Trailmaster Pursuit** is a police SUV only, beside the Brawler Pursuit on
  patrol (about 1 in 3). The Collection's 1974 **Tangle Taxi** waits under a dust cover in the gate bay of a
  fenced yard behind its "TANGLE CAB CO." sign, and the cover comes off when you walk up to it.
- **True-to-life cars** (`addTrueToLifeCars`, catalogue 133-152): 20 of vvslov's cars built to real dimensions,
  from the 1957 Corliss La Reina 57 and 1963 Lindau Eins to the 2008 Redfield Marshal, each with its own
  handling from its real counterpart. They come from vvslov's corrected models (12-25: the rear seat panel
  leans with the seats, the door windows hang under the doors, inward trim turned round). The grey **Kazehara Ronin GTR-6** is the true-to-life Ronin (the first-24
  one is the Kensei). The Marshal is a police car: it shares today's patrols with the Brawler Pursuit and the
  Trailmaster Pursuit, one car in three. The Valdoro Falcata and Branchia count as supercars. Their files
  come in a plain form (no game block); `tools/cars/newset/handover.py` writes it, `thin.py` brings each near
  model to the game's budget by thinning only hidden kit, and `convert.py` moves arch lips and hidden inner
  panels a few millimetres where a tyre or a lid would touch them (`STEER_CLEAR`, `LID_CLEAR`).
- **True-to-life cars, groups 2 and 3** (`addTrueToLifeCars2`, catalogue 280-299, and `addTrueToLifeCars3`,
  300-319): vvslov's other 40 true-to-life cars, made the same way. Group 2 runs from the 1963 Montresca Pulce to
  the 2007 Minato Zephyr R mk1 (the Ronin GTR-6 Final, the Baron 3S mk3, the Rampart 454, the Harlan Cayuse Wagon
  among them); group 3 from the 1934 Redfield Coyle 34 Sedan to the 2021 Kazehara Itachi, with the Ashcombe Croft
  90 and Hoshida Tableland off-roaders, the Harlan Cottonmouth and Cottonmouth II V10s, the Corliss Halyard Aft
  and the Kazehara Raijin V10 (a supercar). Many are later or earlier cars of a line already in the game (the
  Ronin GTR-6 mk2 after the Final, the La Reina SS after the 57 and 64, the Zephyr VT before the VT-R). The
  handoff's plain "Rampart" GTO is the **Corliss Rampart 400** here, because the military Rampart truck has the
  name. Each set's packs are listed in `assets/vehicle-lists/true-to-life-2.txt` and `true-to-life-3.txt`.
- **Airport set, its cars** (`addAirportSetCars`, catalogue 320-324): the 1996 Garland Homeward and 2023 Hoshida
  Fernway minivans (sliding back doors), the 1995 Hoshida Thimble and 2022 Pembrey Tuppence hatchbacks in everyday
  traffic, and the Garland Trailmaster Pathlight, the airport's yellow-and-black follow-me car with its FOLLOW ME
  roof sign, which never joins town traffic. Its four planes are the aircraft thread's. Packs in
  `assets/vehicle-lists/airport-set.txt`.
- **Airport set, its ground machines** (`addAirportSetMachines`, catalogue 325-334, class "Airport ground
  machines" in the dev menu's VEHICLES tab, never in town traffic): the Kessel Towline 25 baggage tug, Beltline 75
  belt loader and Uplift 15 container loader; the Garland G-550 Gangway stair truck and G-550 Bluewater lavatory
  truck; the G-750 Galley Lift catering truck, Tarmac Refueler and Frostbreaker de-icer; the Prairie Coach
  Concourse 40 apron bus; and the Kazehara Hikari Helpmate medical lift. Each is held to its real airside speed
  (16 km/h for the container loader up to 60 for the apron bus, 105 for the road-going trucks). The tug's
  baggage carts are towed vehicles of their own (below).
- **Kessel Groundswell 90 power cart** (catalogue 335, Airport class): the towed ground power unit. It is a full
  trailer on a drawbar (`VehicleSettings::dolly`, `CarDesign::drawbar`): it stands on its own two axles, the drawbar's
  eye drops over the pin at the tug's tail, and its front axle turns on a turntable like a castor, pointed the way
  the axle is being pulled (`Vehicle::tow`). Spawning or driving either one (the dev menu's VEHICLES tab, "Put me in
  it, on the road", or `--drive`) brings the tug with the cart behind it. `RedlineDrivingChecks` ("The airport's tug
  and power cart") pulls it straight and round full lock: it follows in line, its front wheels turn, it stays
  upright and the drawbar stays on the pin.
- **Kessel Towline Baggage Cart** (catalogue 336, Airport class): cut from the tug's file as a towed vehicle, the
  same drawbar trailer as the power cart, with a pin at its own tail (`CarDesign::rearPinZ`, `train 3`). The tug
  comes with three of them, each cart's drawbar on the pin of the cart ahead (`Car::towing`, `CarSystem::spawnRig`
  chains them); spawning or driving the cart brings the tug and the whole train. The coupling's collision table
  holds a train: each link frees only its own pair. `RedlineCouplingChecks` ("A baggage train") pulls it straight
  and round full lock: the carts run in line, every wheel stays down and every drawbar stays on its pin.
  `RedlineDrivingChecks` judges a machine governed under 70 km/h at its own speed: it reaches most of that
  speed, stops from it as briskly as a car does from 100, turns a steady 0.3 g and is swung round from 15 km/h.
  The tug's and belt loader's back axles are bolted to the frame, as on the real machines, so their wheels hang
  only a few centimetres (a `droop` line in the `.parts`, read by the game and `check_heavy.py`).
- **"Any kind" set, its cars and buses** (`addAnyKindVehicles`, catalogue 340-345, `assets/vehicle-lists/any-kind.txt`):
  the 1957 Pip 200 bubble car (a 200 cc scooter single, the whole front its door), the Scuderia Volante 67 (a 1967
  three-litre grand prix car) and Volante Corse Volante 26 (a 2026 one), the Volante Corse Salt Spear land-speed
  streamliner (geared for about 750 km/h, 6 degrees of lock), the 1954 Alder Road Duchess open-platform double-decker
  and the 1937 Grassland Silverliner highway coach. None of them in town traffic: dev menu, showroom and driving
  only. The two racers have no windscreen (`openCockpit`); the Duchess is held to its real 55 km/h. The Pip's
  handling row gives it a scooter's flywheel and 10 inch wheels (`engine_inertia`, `wheel_mass` in
  `assets/handling/handling.txt`): a car's would have eaten its 13 Nm. The set's boats and rail go to their own
  threads; its working machines are below.
- **RVs and campers** (`addRvs`, catalogue 360-379, `assets/vehicle-lists/rvs.txt`, class "RVs & campers"):
  vvslov's set of 20, fifteen that drive themselves and five you tow: the 1978 Harlan Nomad Hightop and
  2025 Hollweg Fernweh 4x4 camper vans, the 1963 Lindau Wander and 2022 Wander E pop-top vans, the 2016 Minato Hako
  kei camper, the 1986 Harlan Bandera pickup camper, the 1974 Halloran Brightwater 74 class A and 2024 Cresthaven
  31 class C motorhomes, and the 1937 Redfield House Car on four wheels; the 1975 Redfield Pathway 26 (front-wheel
  drive, tandem rear wheels), the 2025 Halloran Brightwater 34 class A, the 2026 Ostrander Meridienne 45 and 2020
  Nocturne diesel coaches (tag axle), the 1996 Halloran Second Bell school-bus conversion and the 2023 Nordlund
  Fjell Polar 6x6 expedition truck on more. The nine small ones are converted from its game copy (at most 850k
  triangles) by `tools/cars/newset/anykind.py` and `convert.py`, the six big ones by `anykind.py`, `service.py` (a third
  axle from the file's `rear2` wheels; steering rods that are part of the body folded away from the tyres) and
  `heavy.py`, with engines, gearboxes and governors like the real ones; handling from its research sheet and the real
  vehicle it studied, with the steering lock its real turning circle allows. The vans' sliding doors run out
  and back along one track with their carriage (`path` in the `.parts`), the back doors open with the boot. Judged
  by `RedlineDrivingChecks` as vans and trucks. You can walk about inside them (see "Walking about inside an RV or
  coach" below).
- **Towed trailers** (catalogue 375-379, same list and class): the 1961 Larkmoor Skylight 26 aluminium caravan, the
  1947 Larkmoor Dewdrop teardrop (single axle), the 2023 Halloran Payload 28 toy hauler and the 1984 Halloran
  Pop-Top 10 folding camper, all on a ball hitch, and the 2025 Halloran Summit Ridge 40 fifth wheel, whose pin box
  rides on a plate in the pickup's bed (`CarDesign::hitch`: 1 ball, 2 bed plate). They come hitched behind a
  Garland G-1500 pickup (`towPartner`, `towPoint`: the ball 16 cm behind its bumper, the bed plate just ahead of
  its back axle), from the dev menu, "Put me in it", `--drive` and a lone car show. Converted by `anykind.py` with
  each one's coupler written in (`TRAILER`; a single axle's wheels are drawn once, `singleAxle`), with about 12% of
  the weight on a ball and 20% on a bed plate, brakes on the trailer's own wheels, and a jack under the tongue it
  stands on when unhitched.
  - **Unhitching**: stand by the coupler with the rig still and press **F** ("F: unhitch it"): it stands on its
    jack. **Hitching**: back the pickup straight onto it (within about 20 degrees and half a metre), as with a
    semi; a pair you've just unhitched doesn't hitch again until it has been driven apart.
  - **The Pop-Top folds**: packed for the road its roof sits on the box; unhitched, **F at its front** winds it up
    for camp (the roof lifts on its four posts, the bunks slide out with their tents) and F again packs it down
    (the door shuts first). Its door stays shut while it's packed (`camp` in its walk-in plan, its pieces' job
    control `work:camp`; `--work-all 1` shows every car's work controls set).
  - `RedlineCouplingChecks` hitches each one, pulls away to 80 km/h, stops, turns on full lock and backs onto it.
- **Working machines** (`addAnyKindMachines`, catalogue 380-405, `assets/vehicle-lists/machines.txt`, class Work):
  the building, farm, forest, airport, fire, snow and military machines and the moon rover from vvslov's any-kind set. Ten are Grizzard building machines.
  Two run on tracks, the GX33 excavator and the Ox dozer. The
  other eight run on wheels: the L90 wheel loader, the Colossus haul truck, the R12 roller, the F50 forklift, the
  G14 grader, the AT60 all-terrain crane, the B3 backhoe loader and the Highlegs straddle carrier. They are
  converted by `tools/cars/newset/anykind.py` and `machine.py`. Each machine's `MACHINES` entry names its levers,
  the pieces that follow them, its rams (they aim at their partner pin), its tool tips and its steering. On the
  wheeled ones the tyres are moving pieces (`wheels_hidden 1`), carried by four hidden physics wheels at the first
  and last axle.
  - **Wear and dirt** (vvslov 12-28): every machine looks used, not abandoned, with vvslov's colours and markings
    kept. `tools/cars/newset/wear.py` bakes it into the packs (`wear 1` in the `.parts`). Brown earth and pale dust
    gather in corners, track links and along the lower edges, and tyres carry mud between the lugs and up the
    sidewall. Grease sits round the pins, and steps and handles are scuffed. Buckets, blades, forks and track shoes
    are scraped to mid-grey steel, bright only at the lip and teeth tips. The paint is chipped off over the lower
    third of the faces that push the earth, such as a dozer blade's front and a bucket's inside and underside. The
    game keeps the baked paint grime (`CarModelData::bakedGrime`) and gives each machine its own dirt and age
    (`CarDesign::workDirt`, `workAge`). Looked-after machines stay clean: the ice resurfacer, the 1934 fire engine
    and the steam traction engine. Snow machines get pale salt dust, and the moon rover gets grey dust.
  - **Driving**: the tracked machines steer by driving one track faster than the other (`VehicleSettings::tracked`).
    The wheeled ones are geared to their own governed top speed, which runs from 11 km/h (roller) to 70 km/h
    (crane). Their brakes are scaled to their weight.
  - **Levers**: up to six, shown on screen for the first 10 s after you get in: **I / K** lift, **Q / E** swing,
    **T / G** reach, **Shift+I / K** tilt, **Shift+Q / E** second swing, **Shift+T / G** second reach. Which
    lever moves what depends on the machine: the excavator's boom, stick, bucket and house, the dozer's blade and
    ripper, the loader's arm and bucket, the haul truck's bed, the forklift's forks, mast tilt and fork spread, the
    grader's blade (lift, turn, shift, pitch) and ripper, the crane's boom, swing, telescope and outriggers, the
    backhoe's loader arm and bucket and its digging boom, stick, bucket and swing, and the straddle carrier's
    spreader, side shift, 20/40 ft reach and twistlocks. The roller has none: it just drives. The `.parts` lines are `lever N name`, `lever_range N lo hi`
    and `swing_wraps` (a house that turns all the way round). The lever keys don't clash with the driving keys.
    The body panel (**I**) and the test collapse (**K**) are off in a machine, and **Z** stays the turn signal.
  - **Tools stop where they hit**: each `tip piece x y z` corner is swept from where it was to where the lever
    would take it (`CarSystem::stepWork`). A bucket, blade or fork that would go into the ground, a wall or a parked
    car stops there instead. A corner that starts in the ground can still lift out. `RedlineMachineChecks` moves
    every lever both ways, then lowers each tool onto the ground and into a wall.
  - **Farm and forest** (390-394): the 1951 Hartland 40 row-crop tractor on its narrow front, the 2025 Hartland 900
    tractor, the Hartland Harvester combine, the Grizzard Timberjaw 8 forest harvester and the 1922 Hartland Traction 8
    steam traction engine. The tractors' three-point hitch is on I / K (the 900's front hitch on T / G). The combine's
    header is on I / K, its reel on Shift+I / K, its unloading auger on Q / E and its grain tank covers on T / G. The
    combine steers by its back wheels. The harvester's crane works like an excavator's: swing, boom and jib, with
    the head's tilt, its grip and the jib's extension on the Shift keys. The tractors and the steam engine drive
    their big back wheels and the combine its big front ones, so axles with different tyres don't fight. The steam
    engine's motion turns with its engine: its crankshaft, flywheel and governor spin, and its crosshead, connecting
    rod and valve gear follow it round (`PieceDriver::Crank`, a table over one turn made by `machine.py`'s `crank` from
    the file's quarter-turn poses). Its sound is real steam traction engines (`engines/steam`): one chuffing steadily on
    the spot at a steam rally and two driving past, two beats a turn as a compound engine exhausts. The horn key
    blows its chime whistle (`CarDesign::whistle`).
  - **Airport, fire and the rink** (395-398): the Watchfire Firebreak 6x6 airport crash tender (two water turrets,
    roof and bumper, each turning and aiming on a lever pair; a six-speed automatic to 115 km/h), the 1934 Watchfire
    Imperial 1000 open-cab pumper (its windscreen folds flat, its spotlight swings), the Boreas Glaze electric ice
    resurfacer (conditioner, snow tank and edger brush) and the Kessel Pushline 40 pushback tug (handed over as the
    Grizzard Skidder T40 and given the airport set's make: its deck lettering and cab badge are redrawn in Kessel's by
    `tools/cars/newset/rebadge.py`). The tug's cab rises 72 cm on I / K, and the driver's seat rises with it
    (`seat_on` follows a sliding piece too). T / G lifts and drops its front and back hitch pins. Its `.parts` names
    `point towbar`, where a tow bar's eye sits in the front hitch jaw under the pin (0, 0.475, 4.13 in the car's
    frame), for the plane hitch to attach to. All four of its wheels steer: the physics steers the front pair to the
    lock that gives the same turn. It doesn't push a plane yet, and the turrets don't spray water yet.
  - **Snow, war and the moon** (399-404): the 1956 Boreas Longnight polar crawler (four tracked pontoons on two
    axles that steer opposite ways; its searchlight on Q / E), the 2022 Boreas 600 snow groomer on two wide tracks
    (blade lift, turn, tilt and wings, its tiller and side finishers), the 1948 Boreas Coach snow coach (skis in
    front, tracks behind; only the tracks drive), the 1942 Corvane M-Half half-track (gun ring, gun and windscreen
    armour on the levers), the 1943 Corvane Duckling amphibious truck (windscreen and surf shield; it drives into the
    water and floats, below) and the 2034 Selene moon rover (six wheels, the outer pairs steering opposite
    ways; its arm works like an excavator's, its gripper and solar wings on the Shift keys). Where the drawn tracks
    or skis don't say where the physics stands, the `MACHINES` entry gives it (`axles`, or `crawler` for a tracked
    one with no track path).
  - **The Duckling in the water**: once water reaches its hull, the boats' own hull model holds it up
    (`water::hullForces` on a `HullShape` for its 4.7 m steel hull: `vehicles/Amphibian.cpp`). Its propeller drives it
    at about 9 km/h on the throttle (the brake backs it), and its rudder steers with the wheel. On land the water
    leaves it alone. `RedlineMachineChecks` floats it in a 1.4 m lake, drives it and turns it. Nothing in the boats'
    code changed for it.
  - **The Ermine snowmobile** (405): the 2025 Boreas Ermine 850, ridden astride like a quad and listed with them.
    Its skis steer and its track drives (`VehicleSettings::snowRunner`). The game tells it how much of what's under
    each ski and the track is snow or ice (`WheelSurface::snow`, from the weather). On packed snow it does 118 km/h
    and its skis bite. On bare road the skis skate, so it turns about half as hard on the same lock, the track's slide
    rails drag, and it's held to 35 km/h (`bareSpeed`). `RedlineDrivingChecks` rides it flat out and through a turn
    on each.
  - **Walking inside a machine**: the Longnight (its two bunks, in by the back door), the Selene (its cabin and bunk,
    in by the side hatch), the snow coach (its benches, stooped under a 1.64 m roof) and the M-Half's open troop bay
    (its benches, in by the back door) have walk-in plans like the RVs'. `tools/cars/walkin.py` takes a cabin's
    ceiling from `ROOF` when a roof rack or mast sits over it, and its seats and bunks from `SPOTS` when the
    cushions read wrongly.
  - `--seat-view` (with `--drive` and `--fly-at`) puts the camera at the driver's eyes. `REDLINE_HEAVY_WORK=arm_lift=0.5,...`
    poses a still.
- **Luxury pack** (`addLuxuryCars`, catalogue 220-239): 20 of vvslov's luxury cars from the 1931 Regent Sovereign I
  limousine to the 2025 Voltra Lumen, with the Corliss Grand Avenue stretch limousine, the Hartwin Salon executive
  van and big SUVs among them, all in the Luxury class. They sit beside the older Regent Sovereign (1954), the
  Regent Laureate and the Voltaic Lumen, which stay.
- **Loading**: the handed-over everyday cars' light copies (the realistic set, the city cars but the patrol
  SUV, the true-to-life cars and the luxury pack) are read when one is about to appear, as the supercars' and
  heavy trucks' are (`CarDesign::lazyLight`). Until then such a model carries no meshes at all, not even a
  stand-in body, and neither does a catalogue number held for a later block (slug `reserved`). Code that needs
  one's meshes now calls `carpacks::loadNow`.
- **Distance versions and glass**: a handed-over car draws its full body under 14 m, its middle body with the
  clear glass out to 60 m (`kCarMidReach` in `main.cpp`), and its far body past that, whose windows are tinted car
  glass that reflects the sky. Packs made before 12-26 carried a solid black copy of the windows in the middle body
  and black paint in the far one; the game drops and retints those as it reads the pack (`clearSolidGlass` in
  `OneOffCars.cpp`), and the converters (`opaque(..., "drop")` for the middle body) no longer write them.
- **Doors, hood and trunk**: up close a car's real panels swing on its pack's hinges. Past that, and on a dented
  or crashed car, they're cut from its lighter body: `vehicles/DoorCuts` matches each triangle of the light,
  glass and far bodies to the real door, hood or trunk it belongs to in the full pack (handed-over cars by their
  `.parts`, Collection cars by their named pieces and hinges). `softbody/DamageView` swings exactly those triangles
  on the same hinges, so a door no longer carries bits of fender, sill or seat, and it doesn't jump at 9 m. With a
  door open, the full car shows out to 20 m. A wreck's doors still on their hinges open too, and a torn-off door
  is the real door. `RedlineDoorChecks` fails a panel that gets no triangles, reaches more than 3 cm past its own
  piece, or turns on a hinge more than 15 cm off it. It also lists the models it can't check (the old drawn police
  cars and ambulance, and the time car, which use the generic door boxes). Car show: `--doors-open F`, `--show-shot`.
- **Supercars**: vvslov's 24, from the 1937 Sovrano Type A to the 2027 Voltra E-Two, including the period racers (Falke K12 and C86, Minato Hayate R4) made road-legal. They are rare: about 1 car in 40 in
  traffic and 1 in 150 parked, and only in the wealthy districts. Every one can be spawned from the dev
  menu (**~**, VEHICLES, Supercars).
  Their light copies aren't loaded at start (`game/src/CarPacks.cpp`): the first time one is picked for
  traffic or a kerb, its pack is read on a worker (an everyday car stands in until it's in, so nothing
  hitches), and it's let go a minute after the last car of that model has gone. A dev spawn or a car show
  reads it at once (about 30 ms). That saves about 14 MB of memory and 11 MB of video memory per supercar.
  The heavy trucks and their trailers load the same way, including a crew's truck made straight into
  traffic (`Simulation::step` asks for the light copy of every model on the road).
- **Where vvslov's vehicles are kept**: not in this repository. Every handed-over vehicle lives in the private
  repository **Redline-Vehicles**: the models and Blender scripts it was made from (`models/`, `scripts/`) and the
  game packs converted from them, one zip a vehicle in `packs/` (its `GAME-PACKS.md` lists them). This
  repository keeps only the lists, `assets/vehicles.txt` (the sets from before 12-25) and one small file a set from
  then on in `assets/vehicle-lists/` (`<zip> <sha256> <bytes>` a line; one file a set, so two pull requests that
  bring in different sets never edit the same lines), and `cmake/VehiclePacks.cmake` downloads what they list into `bin/assets/vehicles/<slug>/` with your own GitHub sign-in (see
  [Getting Started](Getting-Started)). The game reads a car's files from there first, then from `assets/cars/`.
  Without access a vehicle falls back to the car this repository has under its name, and the supercars are left
  out (their catalogue numbers stay, hidden). CI reads them with the secret `REDLINE_PACKS_TOKEN` and fails its
  configure step on Redline's own branches if any is missing.
  The game downloads them from Redline-Vehicles' `main` branch (`REDLINE_VEHICLES_REF`).
  To add or rebuild one: convert it into `assets/cars/<slug>/` (`tools/cars/newset/convert.py` or `heavy.py`;
  the converter turns parts built inside out and doubles thin sheets seen from both sides, since the game draws
  only a triangle's front, with `tools/cars/newset/facing.py`: it needs Blender's Python module; it leaves out the
  lone one- or two-triangle flecks that thinning leaves, and never doubles a sheet onto a lining lying under it),
  check it (`check.py`, `check_heavy.py`; with `REDLINE_VEHICLE_PACKS=<folder>` they read packs from another
  folder; `check.py` also looks round from every seat and from all round outside (through the glass into the
  cabin, the showroom's view) the way the game draws, with `inside.py`, and fails a vehicle more than 2%
  see-through from a seat, or 1% looking up at the roof and pillars, or 2% from outside; `reface.py` runs the
  facing fix over a finished pack, which is how 43 vehicles converted before it were fixed on 12-25), then `python3 tools/vehicles/make_packs.py <packs folder> --out <zips> --slugs <slug> --write-list --set <set>`
  (a rebuilt vehicle takes its new line in whichever list has it; a new one goes in `assets/vehicle-lists/<set>.txt`),
  add the new zip to Redline-Vehicles' `packs/` (never over an old one: a rebuilt vehicle has a new name) and its
  `GAME-PACKS.md`, push that, then commit the list here. Configure with
  `-DREDLINE_VEHICLE_PACKS_DIR=<folder>` to use your local packs without downloading.
- **Launch control** on cars that have it (`launch_rpm` in the handling file): stop, hold the brake and
  the throttle together, and the engine holds at the launch rpm; let go of the brake to launch. Traction
  control holds each driven wheel near its best slip and counts the engine's and wheels' spinning weight.
  Cars without it still do a throttle-and-brake burnout.
- **Stability control**: when a car's tail steps out past a few degrees (more at low speed), it turns
  the car back straight and eases the throttle, as real stability control does by braking one wheel.
  Powerful cars no longer spin on snow under full throttle, and a fast lane change on a wet or snowy road
  stays in line. The handbrake switches it off for that moment, so handbrake turns and drifts still work.
  Trailers and cars with fewer than three wheels on the ground are left alone.
- **Braking to a stop**: once the engine is down near idle under the brakes, the clutch lets go (as a
  torque converter does, or a driver dipping the clutch), so the engine no longer pushes the car on
  against its brakes. Lighter braking at higher revs keeps its engine braking.
- **Engine braking**: off the throttle in gear, or with the engine stalled or switched off, the engine
  drags the car down through its wheels: about a tenth of its pull, more at high revs, at most 0.08 g.
  From 170 km/h a coasting car loses about 17 km/h in 4 seconds, and keeps going straight.
- **Engine off, no drive**: until the engine is running (not started yet, stalled or switched off),
  neither pedal drives the car. The throttle does nothing, and the brake key only brakes instead of
  backing up (`DriverInput::noPower`).
- **Teo at the wheel**: in a car he sits in the driver's seat with his hands on the wheel, turning it with the
  front wheels and looking into the turn (the same pose as traffic's drivers, `vehicles/Occupants`), and you
  see him through the glass. He is hidden only while ducking. Inside a car the wind leaves his hair and clothes alone.
- **Nobody at the wheel**: a car whose driver is thrown out or jumps at speed rolls on in gear with its
  brakes off until it has all but stopped, then its parking brake goes on. (It used to pull the
  handbrake at once, which locked the back wheels at speed and spun it round.)
- **Wipers** on handed-over cars run in rain and snow while the engine does: 45 strokes a minute, 65
  in a downpour, one every 4 seconds in a drizzle. Switched off mid-stroke they finish it and park
  (`game/src/vehicles/Wipers.h`).
- **Nose lift** (`lift_front`, `lift_rear`, `lift_kmh`): low supercars raise their body 3.5 to 4.5 cm
  below 50 km/h, slowly, as the real ones do for kerbs and speed bumps, and lower it again above.
- **Suspension travel** is fitted to each car's own arches, so a tyre never goes through the body at
  full bump, full lock or hanging. `extra_droop` lets a wheel hang past the spring's free length
  (positive) or stops it short on a droop strap (negative) where the arch is tight.
  `RedlineDrivingChecks` drives every handed-over car over a 7.5 cm speed hump at 30 km/h, a 9 cm
  parking-lot bump at 8 km/h and a 15 cm driveway kerb cut at 8 km/h: the wheels stay down, the springs
  don't slam their stops, and the drawn underbody never touches (`tools/cars/newset/underbody.py`).
- **Kerb strikes** (`physics/Vehicle.cpp`, `PhysicsWorld::setSoftUnderside`): hitting a kerb fast gives a
  hard jolt or a small hop, never a launch. Before this, an 18 cm kerb at 180 km/h threw cars 4-8 m into
  the air (vvslov's playtest at the Sentinel Tower plaza). Three things caused it, and each is fixed:
  - A tyre meeting a kerb's corner was pushed along the corner's slanted normal, against a rigid bump
    stop. Now the wheel tester spots corners and pushes along the kerb's top. The climb reaches the
    spring at no more than 2.5 m/s, and the sidewall gives first. A wheel that gets past a hollow kerb's
    face and under its top looks again from 30 cm higher.
  - The body's floor met the kerb's edge like a ski ramp. Now a low floor sliding over a ledge is a
    scrape: Jolt lets it through, and the car pushes back with the force its floor could take, plus drag.
  - Crash damage pulled the body down into the kerb. Now a crushed floor's shift is sideways only.
  A tyre struck square at more than 16 m/s pinches and leaks, and at more than 25 m/s it bursts.
  `RedlineDrivingChecks` runs six kinds of car into an 18 cm kerb at 180 km/h, square and at 30 degrees.
- **The handling file** (`assets/handling/handling.txt`): every car's engine, gears, brakes, springs,
  grip, drag, tyres and crash strength as plain text. Edit and save it while the game runs and every
  car of that model drives with the change within a second.
- **Soft-body crashes** (`vehicles/softbody/`): a node-and-beam structure per car, crumple zones and a
  cabin cage, panels on hinges and latches that pop, hang or tear off, wheels knocked out of line or
  torn off, a split radiator that overheats the engine, snapped drive shafts, leaking fuel that can
  catch, glass that crazes and falls out. A crash takes about 1 ms on a worker thread. See
  [[Physics]]. Each panel is cut from the car's own mesh (`softbody::pieceOfTriangles`): every triangle is sorted
  by where it sits, then each separate bit of mesh goes whole with the piece that holds most of it. That covers
  trim, hinges, handles, mirrors, badges and lamps (anything under 0.6 m across), and panels cut from the skin
  that lie inside their part's zone. So nothing stays half on the car and half on a panel that came off.
  `RedlineCrashChecks` checks every model for small bits split between pieces.
- **Damage only where it's hit**: a crash bends metal from the contact inward, as far as the crush can
  reach. That's about 1 m plus 5 cm for every m/s of the hit, up to 3 m, and longer on trucks. Past that,
  the structure stays springy for that hit and settles back afterwards. So a car rear-ended at 70 km/h
  gets no dents, folds, chipped paint, smashed headlamps or popped latches at the front. (Before, the
  jolt alone folded the far crumple zone.) A re-bend of the drawn body redoes only the vertices whose
  nodes or dents changed since the last one. A car's pieces, when the start-up thread hasn't cut them yet
  (and always for a handed-over car), are cut on a thread of their own at its first hit (it shows as it was
  for a frame or two meanwhile). First bends and the meshes of thrown panels wait for room in the frame's
  budgets, so a blast among eight cars costs at most ~35 ms in any frame instead of ~470 ms in one. Where the
  metal folded hard the paint cracks and scrapes off: the vertices carry how much (paint uv.y 2..3), and the
  paint shader breaks it into ragged bare steel with scorched, crazed paint round it. Folded paint loses
  its clear coat's mirror, and bare steel is dull and scored, so a crumpled silver car doesn't read as
  liquid chrome. A dent bends only the skin near it: the light body's long triangles (some 2-3 m on
  handed-over cars) are split to 25 cm when the pieces are cut, and a long beam marks a fold only at
  the end that actually moved. `RedlineCrashChecks` hits a front corner and checks that nothing 2.5 m
  or more from it changes, in shape or in shading (across each triangle, as the shaders blend it). A
  panel that flies off has a back and closed edges, and comes away buckled and scraped, scorched if
  the car cooked off. A handed-over car throws its own door (window opening and all), hood and trunk lid,
  cut where its real panels are (DoorCuts); a model without separate panels throws a cut-out slab. A car's own cook-off throws its doors, lids and bumpers but only bulges the
  shell, which sits there heat-browned, ash-grey and rusting. Radiator steam stays pale and thin
  while there's coolant to boil off; dark smoke comes only once the engine cooks dry.
  `--crash-demo N close` puts the camera a few metres from the barrier hit.
- **Engine bays**: when a hit car's hood is no longer shut, the bay under it is the car's own. Within
  20 m, while its full model is held (`OneOffDetail::bay`), the body triangles under the hood are cut
  out of it once and drawn moving with the engine as the nose is pushed in. Further off, or for a car
  without a full model, a shaded stand-in is drawn (engine, battery, air box), with a finned radiator
  and fan only when the car's own body has no cooling stack. The front bumper piece takes only its outer
  skin (within 9 cm of the car's outline), so the radiator, condenser and fans stay with the car when it
  comes off.
- **Wrecks keep their pieces**: panels and wheels that come off are real physics bodies that fly, tumble
  and stay lying where they land. Up to 160 are kept, and up to 260 while all of them are in view. Past that,
  the oldest one out of sight goes first, so you never see a piece vanish. Wrecks work the same way: 10 are
  kept, and up to 24 while all of them are in view (`CrashSystem::inSight`, which follows the camera). A
  car or truck going up throws only its own pieces (panels in its paint, wheels, glass, lamp and trim bits).
  Other blasts (charges, tanks) throw thin torn sheets of steel (`fx/ExplosionFx`), which land on the
  ground under them however high they went off and lie there for 4 minutes. Spilled fuel spreads in uneven
  lobes.
- **Car fires** (`services/Services.cpp`, drawn in `services/ServiceView.cpp`): a fire starts in the engine
  bay and spreads in order to the grille, front arches, windscreen, side windows, roof and back
  (`carFireSpots`). Each spot chars the paint round it (brown blisters, then soot, ash and rust), crazes
  the glass, and the tyres sag and burn down to the rims. After about a minute and a half the whole car has
  gone up (`Dent::gutted`): the shell turns to ash, rust and soot and the glass is gone. The flames are flipbooks baked from real fire
  simulations (`tools/fire/`): upright cards facing the camera, bending together with the wind, soft where
  they meet the car and the road, with heat shimmer above and a soot column on top. Its flickering orange light on the street is at full strength only at night: by day the sun drowns most of it (about an eighth is left). Sandbox flags:
  `--car-fire-at N`, `--car-fire-age S` (jump to S seconds alight), `--car-fire-out` (the burnt-out shell), `--car-fires N` (the nearest N cars at once).
- **Glass and bits on the road** (`softbody::Shard`): a hard hit, a blast, a panel tearing off or a
  wheel torn away sprays the small stuff. That's side glass in ~1 cm pebbles (tempered glass breaks that way),
  headlamp, tail-lamp and indicator lens, black grille and bumper plastic, flakes of paint and bits of metal.
  Which bits depends on where the car was hit: lamps at the ends, glass and trim along the sides. They carry
  the car's momentum and the hit's push, bounce back off a wall instead of flying through it, skip once
  and lie still where they land. Up to 2,400 stay (3,600 while all of them are in view), drawn within 70 m as
  one instanced mesh per kind. Torn-off wheels keep turning and roll off down the road.
- **Sound** from real engine recordings, retuned to the exact rpm (see [[Audio]]).
- **In the car**: signals that cancel themselves, hazards, headlights (automatic at night), horn,
  ducking behind the wheel, the radio, the cinematic camera (hold **N**) and the vehicle controls
  (`vehicles/VehicleControls.h`): engine, windows, trunk, hood, roof, locks, sirens, cruise control.
- **Traffic** (`Traffic.cpp`): cars keep their lanes, stop at red lights, give way to sirens, and are
  only full physics near you; further out they are cheap "ghosts".

## Bikes and scooters

`game/src/bikes/`: bicycles that balance their turns, pedal to real speeds, brake, stoppie, bunny hop
and throw their rider in a crash; share bikes at docks; rental e-scooters ridden standing on the deck.
Getting off looks for room at each side and behind; the bike itself doesn't count (a kick scooter's stem
reaches past the rider's hips), only walls, props and other vehicles.

## Motorbikes

vvslov's Round 1 bikes set: 19 two-wheelers (sport bikes, nakeds, a café racer, an electric, tourers,
adventure bikes, a supermoto, two motocross bikes, cruisers and the Rondine 150 scooter), each modelled
part by part. `tools/bikes/convert_bike.py SRC KEY --slug SLUG` turns a model into three files in
`assets/vehicles/<slug>/`: `<slug>.near.bikepack` (the full bike up close), `<slug>.bikepack` (three lighter
copies for further away) and `<slug>.bike` (sizes, wheels, the seat, and how each piece moves).
`bikes/BikePackView.cpp` draws them: the bars and fork turn about the steering head, the fork slides on
its springs, the swingarm follows the back wheel, the levers and pedals move with the brakes, clutch and
gears, and a parked bike leans on its side stand. `bikes/BikeRoster.cpp` gives each one the engine,
gearbox, weight and brakes of its real class; `RedlineBikeChecks` times each from 0 to 100 km/h and to its
top speed against that class. The Motorcycles-01 set adds 18 more (`addMotorcyclesOne`, catalogue numbers
44-61): the Montresca Merlo RC, Nottola 1200, Perno 985 (hub-steered), Sentiero 800 and Rondine Postino 125
delivery scooter; the Kazehara Arashi 1000R (2009), Arashi 1000N and Arashi 600; the Minato Sabaku 650
dual-sport; the Ironwake Halfmile 1200, Drifter II, Stub 1200, Girder 132, Stillwater E, Barnacle rat bike and
Longbow; the Voltra Kiir electric superbike and the Orlo Tiger Beetle turbine bike (it rides on the
direct-drive path and borrows the electric whine until a recorded turbine is cut). The set's Kestren Updraft
flying bike is not in the game. Motorbikes park along the kerb. Keys on a motorbike: **C** / **Z** gear up
and down, **Shift** tuck, **G** the police bike's siren. vvslov's bikes replace nine of the older drawn ones
(Lucca 125 by the Rondine 150, Raiden 1000 by the Arashi 1000R, Bestia 937 by the Nightjar 900, Prairie 1868 by
the Highwayman ST, Alpen T 1250 by the Reise 1300 X, Takara MX 450 by the Stelvar MX 450, SR Volt by the
Arashi E, Tora 400 by the Merlo RC, Enduro 300 by the Sabaku 650; the police RT 1250 and the Pup 125 mini bike
have no match and stay drawn): an old bike's number gives its replacement (`bikes::currentBike`), and the dev menu lists only
the new one. Without the packs (a clone that can't reach Redline-Vehicles) the older drawn motorbikes stand in.

## Quads, the trike and the side-by-side

The Ironwake Triad trike, the Tarrock Bandit 350 and Bandit 700R sport quads, the Tarrock Packhorse 570
utility quad and the Tarrock Sidewinder Turbo side-by-side are cars to the game (catalogue numbers
165-169, `addSmallVehicles` in `NewSetCars.cpp`), converted by `tools/cars/newset/small.py`. They're
ridden astride (`CarDesign::astride`): the rider's hands stay on the grips as the bars turn, feet on the
pegs or footboards. The trike's one front wheel stands for the physics' front pair. Their wishbones,
trailing arms and camber links swing with their own wheel, a sport quad's swingarm follows its solid rear
axle, and the engines use the motorbikes' recordings. `RedlineDrivingChecks` judges them by their own
class (`CarDesign::powersport`): 0-80 km/h, a top speed between a utility quad's and a touring trike's,
a steady half-g bend without lifting a wheel. A quad rolls well before a car would, as real ones do.
Like a real three-wheeler's stability system, roll-over mitigation (`VehicleSettings::lateralLimitG`: the trike
0.5 g, the quads 0.7 g) holds the bars to a turn they can take at the speed they're going, so a full-key
lane change at 110 km/h on a dry road neither tips nor spins them; the driving checks try exactly that.

## Aircraft

`game/src/aircraft/`. The first is vvslov's **Kestren Aerospace Solstice**, a four-engine wide-body airliner
(the class of a 747-400) with a party lounge on its upper deck: a lit dance floor that changes to the
beat, a mirror ball, a bar and low seats. `tools/aircraft/convert_aircraft.py SRC KEY --slug SLUG` turns a
handed-over model into `assets/vehicles/<slug>/`: `<slug>.near.airpack` (the full model, its dance-floor tiles
split out, and `collide@0`, the cabin you walk in), `<slug>.airpack` (three lighter copies), `<slug>.air` (how
each piece moves, the seats and lamps, the cabin's box, the painted skins) and the livery's own colour,
normal and ORM textures (2048 px, real texture layers, not baked to vertex colours). Bare polished metal
is cleaned up on the way (the handed-over skins paint their polish as hard white specks that read as
blotches in daylight): specks become soft scuffed metal and the metal gets a small roughness floor. Packs
already converted: `convert_aircraft.py --polish assets/vehicles/<slug>`.

- **Flight** (`aircraft/FlightModel.cpp`): stability derivatives for a 747 from NASA CR-2144 (the numbers
  JSBSim and FlightGear use): lift, drag and pitching moment with the angle of attack and its rate, the
  elevator, pitch rate; side force, roll and yaw from sideslip, roll and yaw rate, ailerons, flight spoilers
  and rudder. Flap detents 1, 5, 10, 20, 25 and 30 with their placard speeds, slats, a stall that drops the
  nose, Mach drag past 0.84, the ISA atmosphere and four engines that spool in about 5 s, with reversers.
- **Gear**: five legs (nose, two wing gear, two body gear) as oleo springs and dampers, brakes with
  anti-skid, tyres that grip sideways, the nosewheel tiller and pedal steering; the gear and its doors fold
  in sequence. Parked with the brake set a tyre's patch is held where it stopped.
- **Walking through it**: the cabin is its own body set onto the aircraft every step, and whoever stands in
  it is carried by the aircraft's move, so Teo can walk from the cockpit to the lounge while it flies. The
  airstairs roll up to door 1L when it's parked with the brake on.
- **The crew's pilot** (`aircraft/Pilot.cpp`): flies it for you, hands free. It lines up and takes off, flies
  a route of waypoints, joins the runway's centreline 20 km out and comes down a 3 degree glide path with the
  flaps and gear out on schedule, flares, lands, reverses, brakes and stops on the runway. It moves only the
  controls a person would, so the aircraft flies by the same flight model. The tour (**Y** in the cabin in the
  air, or the dev menu's "Pilot flies you round Kaskaw") goes over every town and the city in order round the
  island, round and round. Sit in the captain's seat to take the controls; **Y** (or getting up in the air)
  hands them back and the pilot carries on from wherever it is. While Teo walks about the cabin it keeps the
  wings near level and the turns gentle, and holds its height. Standing still in a flying cabin, Teo keeps his
  place on the floor through the turns (he doesn't slide down a banked floor); taking the tour, he starts in a
  first class seat where there is one. Up close in a cabin the camera goes to his eyes. Take-offs and landings on the tour come with Kaskaw International's
  runways.
- **Crashes**: an aircraft that stops dead (over 15 m/s of speed gone in one physics step, which no landing
  does) or hits water faster than 30 m/s is wrecked: its engines and its pilot stop, and anyone aboard (at the
  controls, in a seat or on their feet in the cabin) is wasted. `REDLINE_AIR_ONLY=crash` dives the Solstice
  into the lake to check it.
- **Gate to gate** (scheduled flights, for the airport's boarding): `Simulation::parkAtStand` parks an
  aircraft with its nose wheel on a gate's stop mark, door shut; `AircraftSystem::doorWorld` says where its
  boarding door is (sill at the skin, the way out, size, height over the apron) for a jet bridge.
  `Simulation::startFlight` hands it to the crew's pilot on a `FlightPlan` with `pushback` points (a tug at the
  nose wheel pushes it back tail first at a walking pace, `FlightInput::tug`), `taxiOut` points to the
  runway, the route, the landing, and `taxiIn` onto the arrival gate's mark (`arrivalStand`,
  `arrivalNoseWheel`, `arrivalFacing`: a 60 m straight lead-in). Once it stops there, `Aircraft::arrivedAt`
  names the gate and `Simulation::takeAircraftArrivals()` reports it once; anyone aboard hears the pilot.
- **Sound**: real jet recordings, outside and in the cabin by phase (taxi, take-off roll, climb, cruise,
  touchdown and reversers); see [[Audio]].
- **Keys at the controls** (sit in the captain's seat with **F**): **W** / **S** push and pull, **A** / **D**
  roll (and the tiller while taxiing), **Q** / **E** rudder, **Shift** / **Ctrl** thrust up and down (held),
  **Space** brakes, **P** parking brake, **G** gear, **X** / **Z** flaps a detent down / up, **B** speed brake
  (on the ground: arms the ground spoilers), **R** held: reverse thrust. **F** stands up again (the pilot
  only once it's stopped, or in the air to walk back).
- **Kestren Aerospace Zephyrine**: an eight-seat business jet (the class of a Learjet 45), two turbofans on
  the tail and a T-tail. Its numbers are the Learjet's: 28.95 m^2 of wing, flaps 8, 20 and 40 (placards 250,
  200 and 150 kt), two 15.6 kN engines, and the stability derivatives Roskam gives for the Learjet 24 (roll
  power eased to a 45's ~70 deg/s). Three legs, a hull of its own pieces (`AircraftDesign::hull`) and a
  two-part door at the front left whose lower half folds down onto the ground as its steps (no stair truck:
  `airstairs = false`). The cabin is 1.5 m high inside, too low to stand up in, so it's sat in rather than
  walked through: **F** at its door climbs aboard into the pilot's seat; in the air **F** goes back to a
  cabin seat while the crew's pilot flies, and **F** in the cabin comes forward to the controls again;
  stopped on the ground **F** climbs out by the door. Every other key, the pilot and the tour work as above.
- **Orlo Rotorcraft Lacewing**: a twin-turbine light helicopter (the class of an AW109) with a five-blade
  11 m rotor, a tail rotor, retracting wheels and an eight-seat cabin. It flies by its own rotor model
  (`aircraft/Rotorcraft.cpp`): the rotor comes up to speed over ~20 s once someone is at the controls; thrust
  follows the collective, the air's density, climb inflow, translational lift past ~10 m/s and ground effect
  near the ground; the cyclic tilts the disc (with blowback as it gathers speed) and the hub's stiffness and
  the thrust's lever arm pitch and roll the fuselage; the pedals work the tail rotor, the fin weathervanes it
  in forward flight. **Shift** / **Ctrl** raise and lower the collective (held), **W** / **S** / **A** / **D**
  the cyclic, **Q** / **E** the pedals, **G** the wheels; boarding is as the Zephyrine's (**F** at its front
  left door). The crew's pilot flies it too: it hovers up off the spot, flies the heli tour over the towns
  at 300 m and the city at 700 m at ~70 m/s, comes back, slows to a hover over the spot and sets it down gently,
  then shuts the rotor down. Sound: its rotor and turbines are a real recorded helicopter (the same CC0
  recording as the city's helicopters), by rotor speed and collective, quieter from inside.
- **The Helicopters-01 set** (vvslov's, 12-25): seventeen more helicopters, all flown, boarded and kept like
  the Lacewing (seats only: **F** at the pilot's door climbs aboard; the keys are the Lacewing's). Orlo
  Rotorcraft: the **Deathwatch** (stealth scout, tail fan in the fin, retracting wheels), **Ladybird** (light
  five-seat single, skids), **Stonefly** (mountain utility single, skids), **Midge** (one-seat ultralight,
  two-stroke, skids), **Goliath Beetle** (armoured attack twin, tail wheel), **Katydid** (stretched seven-seat
  single, skids), **Cranefly** (the heavy flying crane, six blades), **Hawkmoth** (executive twin, ringed tail
  fan, retracting wheels), **June Bug** (classic two-blade troop slick, skids), **Luna Moth** (modern twin with
  swept blades, tilted tail fan), **Bumblebee** (1952 nose-engine rescue transport, four wheels), **Carpenter
  Bee** (1954 tail-wheel workhorse, folding tail) and **Titan Beetle** (1955 twin-piston giant, its main legs
  folding into the engine pods). Kestren Aerospace (the files say "Vvslov Aircraft"; re-exported with Kestren
  badges and lettering): the **Shoebill** (1940 transport with two rotors on outriggers, reworked with a
  helicopter's tail), the **Wryneck** (1942 scout, two meshing rotors, no tail rotor), the **Dipper** (1943
  two-seat fabric helicopter) and the **Phalarope** (1946 four-seater, called "Sandpiper" in the files; renamed
  for the Sandpiper 8 boat). Their numbers (`aircraft/Helicopters.cpp`) are each type's own: weights, power,
  rotor size and speed and top speed from the maker's table, gear, hubs, doors and seats from the model; the
  rest (`helicopterFlight` in `aircraft/Rotorcraft.cpp`) is the Lacewing's scaled by momentum theory and size:
  the thrust to spare from power over the hover's, the inflow through the disc, inertias by mass and length,
  the hub's stiffness (next to none for a two-blade teetering rotor; twins roll by their collectives' difference),
  the rotor's damping on the new inertias, drag from the top speed. Skids are four sliding contact points
  (`AircraftDesign::Leg::skid`); twin rotors turn opposite ways; tail fans, cooling fans and drive shafts turn
  with the rotor. `RedlineAircraftChecks` runs every one through the Lacewing's checks (parking level, start-up,
  lift-off, hover, forward flight at its own type's speed, roll, yaw, the crew's pilot's route and landing on
  its spot, boarding): `REDLINE_AIR_ONLY=helis`, or one by its slug (`orlo-cranefly`). Each seat faces the way
  it's built: club seats and seats named "facing_back" face aft, and the seats measured on each model (rays from
  the seat find its backrest: `kSeatFacing` in `aircraft/Aircraft.cpp`) face across or aft: the troop benches of
  the Titan Beetle, Bumblebee and Carpenter Bee face the aisle, the June Bug's door seat faces out of the door,
  the Cranefly's and Wryneck's observers face aft. In a seat with no room behind it the camera looks from Teo's
  eyes, the way his seat faces.
- **Vvslov Aircraft Whinchat**: a four-seat high-wing light single (the class of a Cessna 172S) on fixed
  tricycle wheels, a 180 hp flat-four on a two-blade propeller. Its numbers are the 172's: 16.2 m^2 of wing,
  flaps 10, 20 and 30 (placards 110 and 85 kt), the stability derivatives and inertias Roskam gives for the
  172, a propeller's pull (2.4 kN standing) that falls away with speed as the engine's power and the
  propeller's efficiency allow (`FlightSpec::propPower`), ~124 kt flat out and a ~50 kt clean stall. **G**
  does nothing (its wheels never fold, `fixedGear`). Boarded by **F** at its left door like the Zephyrine,
  the crew's pilot flies it on a pattern scaled to its speed (it joins final a few km out, not 20). Sound: a
  real recorded light aircraft's flat-six outside and its cabin in flight inside.
- **Vvslov Aircraft Goldcrest**: a two-seat aerobatic monoplane (the class of an Extra 300L), a 300 hp flat-six
  on a three-blade propeller, a symmetrical-section wing of 10.7 m^2, no flaps, and a taildragger: it sits 8.4
  deg nose up on two main wheels and a steerable tail wheel (`FlightSpec::tailwheel`), and **A**/**D** turn it
  on the tail wheel. Its stick moves the surfaces at once (`surfaceRate`), so it rolls ~350 deg/s, pulls
  round a loop at 4-6 g, tops out near 185 kt and stalls at ~57 kt. Nobody publishes its derivatives, so they
  are estimates from its size (named in `goldcrestFlight()`). Teo climbs in over the left wing root under the
  side-hinged canopy; the pilot in command sits in the back seat. The crew's pilot lifts its tail on the
  take-off roll, wheel-lands it and holds the stick back once it's slow. Sound: the light aircraft recordings.
- **Kestren Aerospace Leeward**: a 154-seat single-aisle airliner (the class of a 737-800) in Coastline
  colours, built for Kaskaw International's Terminal 1 gates: 34.3 m of wing (35.8 m over the winglets), 38.8 m
  long, two 121 kN turbofans, flaps 1-40 on the 737's detents and placards, spoilers and reversers. Its
  numbers are estimates from that class (named in `leewardFlight()`): it lifts off at ~165 kt with flaps 5
  and approaches at ~147 kt. It parks level on its oleos with the L1 door's sill 2.56 m over the apron (0.99
  m behind the nose wheel, 1.80 m left of the centreline, where Terminal 1's jet bridges dock). Walk it from
  the flight deck down the aisle to the rear galley: inside any aircraft cabin Teo turns his shoulders in
  (his walking capsule narrows to 0.22 m), as people do between seat backs ~0.6 m apart. Sit in any seat
  with **F**; the captain's seat flies it, and **Y** has the crew's pilot take it round Kaskaw. Sound: the
  airliner recordings.
- **Kestren Aerospace Flurry**: a 76-seat regional jet (the class of an Embraer 175) in Birchway colours, four
  abreast with a 2+1 first cabin: 26 m of wing (29 m over the winglets), 31.7 m long, two 63 kN turbofans
  under the wings, a low tailplane, flaps on the regional jets' six notches (7 to 37 deg). Its numbers are
  estimates from that class (`flurryFlight()`): it lifts off at ~150 kt with flaps 20 and approaches at ~135
  kt. Door L1's sill is ~2.3 m over the apron, 0.85 m behind the nose wheel. Walkable from the flight deck to
  the rear galley like the Leeward; any seat with **F**, the captain's flies it, **Y** for the tour.
- **Kestren Aerospace Brambling**: a 48-seat twin turboprop (the class of an ATR 42) in Harbor Hop colours,
  high wing and T-tail, four abreast: 24.6 m of wing, two 1.8 MW turboprops with six-blade propellers, flaps
  0/15/25/35. Its numbers are estimates from that class (`bramblingFlight()`): it lifts off at ~115 kt with
  flaps 15, approaches at ~110 kt, and stops on the runway with its propellers in reverse pitch. You board by
  the rear left door (sill ~1.1 m over the apron; parked, a set of stairs stands at it) and can walk from there
  through the cabin and the forward baggage room to the flight deck; any seat with **F**, the captain's flies
  it, **Y** for the tour. Sound: for now the light-aircraft propeller recordings (a real turboprop recording
  is still to find).
- **Kestren Aerospace Cloudbreak**: a wide-body twin freighter (the class of a 767-300F) in Strata Cargo
  colours: 47.6 m of wing (49 m over the winglets), 54.9 m long, two 273 kN turbofans, flaps 1/5/15/20/25/30,
  four-wheel main bogies. Its numbers are estimates from that class (`cloudbreakFlight()`): it lifts off at
  ~160 kt with flaps 15 at 140 t and approaches at ~150 kt. Parked, the 3.4 m cargo door ahead of the wing on the left
  swings up with the crew door L1 (sill ~4.1 m over the apron, stairs at it). Walk from the
  flight deck through the crew area and the crash wall's door onto the main deck, down the lane along the
  left side past the pallets and containers; the crew area's seat with **F**, the captain's flies it, **Y**
  for the tour. Sound: the airliner recordings.
- **Kestren Aerospace Cumulus**: an advertising blimp (the class of a Goodyear GZ-20A) with a night sign
  down both sides, a pilot and a passenger seat in its gondola. It floats on 5,740 m^3 of helium, flown ~100 kg
  heavy as real blimps are (`aircraft/Airship.cpp`): the gas lifts the same up to its pressure height (2,300 m)
  and less above it; the hull drags along and across itself, gives a little lift with its angle to the air and
  carries the Munk moment that turns a long body broadside; the four fins steady it and their elevators and
  rudders steer it; the gas lifts at the envelope's centre, well above the gondola, so it hangs level like a
  pendulum. Two piston engines push it on reversible propellers to ~80 km/h (48 km/h cruise). Keys at the
  controls: **W** / **S** the elevator wheel, **A** / **D** and **Q** / **E** the rudders, **Shift** / **Ctrl**
  the throttles, **R** held with the throttles closed: reverse pitch (in the air too). Parked with nobody
  flying it, it's moored by the nose to a mast and swings round it with the wind; anyone taking the controls
  casts it off. **F** at its gondola door climbs aboard, as the Zephyrine. The crew's pilot gives blimp rides:
  it casts off, climbs away nose-up, flies the tour low and slow (300 m over the towns), comes back on a long
  shallow approach, reverses its propellers onto its wheel and goes back on a mast. Sound: a light aircraft's
  real recorded flat-six outside, idling and run up, and its cabin in flight inside the gondola (CC0).
- **Planes-01** (vvslov's set of 19, lettered Kestren Aerospace, plus the
  Marrable Brothers No. 1 of 1903). Each is flown by the same sizer (`aircraft/Planes.cpp`, `planeFlight`):
  its real class's wing, weight, power or thrust and top speed on the nearest flown yardstick (the Whinchat for
  light singles and twins, the Brambling for heavy turboprops, the Zephyrine for light jets, the Cloudbreak for
  heavy jets). Light planes: Wheatear (a Cessna 310's class), Whimbrel (Navajo), Stonechat (T-6 Texan II),
  Turnstone (Beech 18, tail wheel), Redstart (a raced Bearcat), Sanderling (H-1 racer), Godwit (Long-EZ
  canard), Dabchick (ICON A5 amphibian), Treecreeper (Quicksilver ultralight), Hoopoe (X-19, flown with its
  propellers forward), Whitethroat (Me 163 rocket plane), the No. 1 (flown lying prone in its hip cradle).
  Jets: Graupel (T-45 trainer, two seats in tandem), Foehn (Vampire, twin tail booms), Hoarfrost (MiG-15
  class), Afterglow (HondaJet class, its club seat facing aft). Heavies: Overcast (An-124 class, four
  turbofans with reversers, 12 wheel legs), Permafrost (An-12 class, four turboprops) and Downburst (Tu-160
  class swing-wing bomber: its outer wings spread slow and sweep back past Mach 0.5). The small ones are
  boarded with **F** at the door straight into the pilot's seat. The three heavies are walked in: **F** at
  the door climbs its own ladder or steps onto the floor inside (and **F** by the door inside climbs back
  down). The Overcast's model had no way up from the hold to its flight deck, so a steel stair was added up
  the hold's centre line through a stairwell cut in the deck beside the flight deck's doorway, with a guard
  rail round it; the Permafrost gets steel steps from its crew door up to the flight deck (where its model
  had a row of rungs), and its hold is walkable back to the ramp; the Downburst's belly hatch opens into a
  well under the crew pod, and steps in the well lead up into it (the pilots sit past the navigators'
  console, reached from behind it). These are drawn and walked on like the rest of the model
  (`convert_aircraft.py` "cut" and "add"). Navigation lamps are sized to the aircraft: a few centimetres
  at a trainer's wingtip, the full 28 cm globe on an airliner.
- `RedlineAircraftChecks`: parked it stands still and level; at idle it creeps; it taxis and turns; with flaps
  20 and full thrust it lifts off at 140-180 kt inside 3 km without a tail strike and climbs; trimmed it
  holds cruise hands off; it rolls, yaws and pitches the way it's flown; held level at idle it stalls near
  a real 1 g stall speed and drops its nose; every run is the same; parked and unstarted it is quiet,
  at take-off thrust it is heard outside and roars in the cabin, and it fades out 4.5 km off; the crew's
  pilot takes off, flies a route in order, gives the controls to Teo and takes them back, and lands on the
  centreline in the touchdown zone at under 3 m/s of sink and stops on the runway. The Zephyrine: parks level
  on its three legs with its door down, creeps and brakes, lifts off on flaps 8 inside 1.5 km at 105-145 kt,
  rolls 30-100 deg in a second, stalls clean at 100-140 kt, the pilot lands it the same way, and in the game
  Teo climbs aboard, goes back to the cabin in flight, comes forward again and climbs out. The Lacewing:
  parks level on three wheels with its rotor still and quiet, spins up in under 30 s, stays down with the
  collective down and lifts off with it up, hovers on the spot, flies forward at 50+ m/s with its nose down,
  rolls and turns on the pedals, and the crew's pilot flies its route and sets it down on the spot. The Cumulus:
  moors level on its wheel with its nose in the mast's cup and swings into a breeze, is quiet moored, sinks
  slowly when stopped (flown heavy), reaches ~80 km/h, climbs nose-up on the elevators, turns slowly on the
  rudders, stops and backs up on reversed propellers, and the pilot's blimp ride casts off, flies its route,
  lands by its spot gently and moors again; in the game Teo climbs aboard by its door. The Whinchat: parks
  level on its wheels, creeps at idle, lifts off on flaps 10 at 47-66 kt inside 500 m and climbs at a light
  single's rate, holds height hands off, rolls 20-80 deg in a second, stalls clean near 48 kt, and the pilot
  lands it on the centreline in the touchdown zone. The Goldcrest: sits nose up on its tail wheel, turns on it, takes off
  tail up inside 400 m, climbs at 1,600-3,700 ft/min, rolls 250-400 deg/s, loops without stalling, stalls near
  57 kt, and the pilot flies it round and lands it.
- Test flags: `--aircraft MODEL` parks one 60 m ahead (`--aircraft-at X Z YAW` to place it),
  `--aircraft-seat seat_captain` (or `seat_first`, `seat_lounge`, `seat_economy`; the Zephyrine's `seat_pilot`,
  `seat_copilot`, `seat_cabin_front`, `seat_cabin_aft`), `--aircraft-stand X Y Z`
  (standing in the cabin, aircraft frame), `--aircraft-fly ALT SPEED` (in the air at the controls),
  `--flight-throttle F`, `--flight-flaps N`, `--aircraft-pilot` (the crew's pilot flies the tour).

## Boats

Twenty-five boats, from a jet ski and a canoe to a tug, an airboat, a hovercraft, a submarine, a sailing yacht and a 37 m motor yacht,
float on their real hull shapes. Twenty are vvslov's own models: Bayou Craft Marsh Hen 14 (tin boat), Halcyon
Heron 17 (flats skiff), Bayou Craft Jubilee 22 (deck boat), Halcyon Gannet 21 Dual (dual console), Marisol
Sciabola 38 and Halcyon Stormcrow 41 (go-fast catamarans), Kessick Breezeway 19 (bowrider), Halcyon
Cormorant 23 (cuddy cabin), Halcyon Tideway 21 (centre console), Marisol Ondina 23 (runabout), Marisol
Lanzon 25 (fishing launch), Marisol Libeccio Limousine 33 (yacht tender), Marisol Solenne 40 (sailing
yacht), Marisol Fulgore 118 (motor yacht), Skagen Bulwark (harbour tug), Skagen Sentry RIB 85 (rescue
boat), Corvane River Cat 31 (river patrol boat), Bayou Craft Glade Runner 17 (airboat), Skagen Skirl H6
(hovercraft) and Abyssal Nautilid 3 (submarine: Ctrl dives, Space rises). Their cabins, saloons and decks can be walked while they
move. Any boat Teo takes the helm of is his and stays where he leaves it after a
reload. See [[Water and Wildlife|Water-and-Wildlife]].

## Walking into a vehicle

A vehicle's own collision shape (`CarModelData::physics.hullPoints`) is what it drives, crashes and is
pushed with, and it sits a little inside the drawn body. So that people on foot stop at the paint (no
legs inside a door, nobody stepping over a quad), every still or crawling vehicle within 12 m of the
player also gets a second shape that only walkers feel: the outline of its drawn body, wheels and crash
shape seen from above, standing from near the ground to 0.75 m above the body's lowest point
(`game/src/vehicles/CarFences.*`, physics layer `PeopleOnly`). Driving, crashes and getting in and out
don't see it, and it costs a few distance checks a step. `RedlineShowroomChecks` walks a person into
every vehicle in the catalogue from the front, the side and the back, and fails if their legs go more
than 4 cm into the body or they end up on or past it.

## Getting in and out

Teo walks to the nearer door (round the car's end if he is past it), opens it, ducks or climbs in,
sits and pulls it shut; out, he opens it, climbs down and swings it shut behind him
(`game/src/CarBoarding.cpp`, about 2 s each way). The seat sits under each cab's window line, so he is
seen at the wheel of tall cabs, vans and semis too (`seatHipY` in `CarModels.cpp`). Pressing F while
the vehicle still rolls under 14 m/s (about 50 km/h) brakes it to a stop first and then he climbs out;
F again on the way, or F faster than that, is a jump out. A scooter or bike that tips over at walking
pace puts his foot down and he steps off instead of being thrown. `RedlineBoardingChecks` times all
of it in a car, a pickup and a semi tractor, from standing and from rolling at 30 km/h.

## Walking about inside an RV or coach

The RVs and campers, the two coaches (the Grassland Silverliner and the Alder Road Duchess) have an inside you can
use (`game/src/vehicles/WalkIn.*`, `WalkInPlan.cpp`, `WalkInSim.cpp`; it copies the aircraft cabins' pattern, which
stay in `aircraft/`). Each has a plan in `assets/walk-in/<slug>.walk`, worked out from its packs by
`tools/cars/walkin.py PACKS SLUGS --sheet`: the box it can be stood in, its floor, its side door (two-leaf doors
too), the step or ramp up to it, the driver's seat, the seats, the beds and the lockers, fridges and drawers.

- **F at the door** opens or shuts it; walk in up its step. Near a seat, a bed, a locker or the wheel, F sits you
  down, lays you down, opens or shuts it, or takes the wheel; F again gets you up, inside. At the wheel of one you
  can stand up in, F gets you up behind the seat instead of out of the cab. Sitting on a bench or a row of seats,
  **Left / Right** shifts you to the seat beside you (a coach's window seat past the aisle one).
- **Y at the wheel**: a driver takes over (`TrafficSystem::adopt`: it joins the nearest road the way it faces and
  drives on like traffic, never turned into a ghost) and you get up into the back. While they drive, **Y** stops
  or drives on, and **F at the wheel** takes it back. You walk about, sit and lie down while it moves: the cabin
  carries you with it.
- The cabin is a walkers-only shape (`PeopleOnly`) made on a worker from the vehicle's light body, glass and fixed
  fittings once you're near (about 0.1 s), with the door opening, the way in and anything over the doorway cut
  out. It's carried with the vehicle every step, so nothing falls through, and the camera stays inside its walls.
- **Lower than Teo is tall** (the House Car's 1.67 m, the Duchess's top deck at 1.72 m): he stoops. His walking
  capsule shrinks to the roof over him and just ahead of him (`Player::setHeadroom`,
  `CharacterController::setHeight`, down to 1.35 m) and grows back only where there's room. A plan's `headroom`
  turns it on.
- **The camera inside** stands well over his right shoulder, so he's beside the aisle rather than in it. Where
  there's no room to stand back 1.6 m (a double-decker's aisle, a van), or anything (a luggage rack, a pole) would
  come within 40 cm of it, it moves to his eyes, and back out as
  soon as there's room (`ThirdPersonCamera`, `closeIn` + `walls`). Its near clip comes in to 4 cm so poles and
  seat backs right by the eye aren't cut away.
- **The Duchess** (an open-platform double-decker) has no door: you walk onto its open back platform (`opening`),
  along its lower deck, and **F at the foot of its stairs** carries you up the tight spiral to the top deck (`deck`,
  `stairs`; the turn is 28 cm wide, too tight for a walker's capsule); F at the top brings you down. Its driver
  sits in a cab of his own (`nowheel`).
- **Too low to walk in** (the Wander, the Wander E and the Hako, about 1.3 m inside, and the Dewdrop teardrop,
  whose floor is its bed): F at the door puts you on the seat nearest it, Left / Right moves you along, and F again
  climbs out.
- **The towed trailers**: walk in while it's hitched or standing on its jack, and ride along inside while the
  pickup tows it. A caravan's doorway lower than Teo (the Skylight's 1.58 m) has him stoop through it (`doorway`).
  Whoever walks about inside a hitched trailer is kept clear of both the trailer's and the pickup's own collision
  shapes (the coupling's collision group keeps a place for riders, `physics/Coupling.cpp`), so stepping in never
  shoves it. The Pop-Top is walked only set up for camp.
- **The military carriers and the Bastille**: the Ardent Drover, the Ardent Sabreur and the Corvane Palisade 8x8
  (by their rear ramp doors) and the Severnik Bobr (by its lower left hatch) have troop bays too low to stand in:
  F at the door puts you on the troop bench nearest it (the plan's seats are the file's own `seat_left_N` /
  `seat_right_N`, facing across the bay), Left / Right moves you along. The tanks' crew hatches aren't walked.
  The Corvane Bastille's main deck is walked end to end: **F at the foot of the ladder** on its stern climbs it
  onto the step by the rear door (`ladder` in its plan: foot outside, top inside; F at the top climbs back down),
  the bulkhead doors inside (`usedoor`: driving cab, gun deck, machinery room) swing open as you come to them and
  shut behind you, their raised sills are cut out of what you walk on, and **F at the stairs** behind the gun deck
  climbs to the keep deck above (`deck`, `stairs`). In the driving cab sit in the second driver's, the radio
  operator's and the navigator's seats, or take the wheel. Its lower deck and its bridge aren't walked yet.
- Not yet: cooking, the shower, the planes moving over to this code (after the aircraft thread's planes-01).

`RedlineWalkInChecks` takes every vehicle with a plan through all of it on the showroom's flat floor (in through
the door, up onto the floor, dropped every metre along it, each seat and bed, a locker, the wheel, driven off and
turned with you inside, back out onto the ground; a double-decker's stairs up and down, each deck, stooping under a
low roof; a towed trailer stands hitched to its pickup, is unhitched with F and, the Pop-Top, set up for camp, then
hitched again and towed off), then the Meridienne on a downtown street with a driver at the wheel.

## The vehicle showroom

A dev test hall with every vehicle in the game standing in it at once, row by row by class (cars by
`CarDesign::vehicleClass`, then bicycles and scooters, then motorbikes), each one real and drivable,
and the boats at the back up on cradles fitted to each hull (on show only: there's no water in there).
A plaque in front of each one gives its name as the dev menu lists it and its class or style.
Only the places within about 75 m of you are filled at a time: the cars arrive a couple a frame as you
walk the hall (their packs read ahead on a worker) and the ones 100 m behind you go, so opening it
doesn't hitch or fill the video memory. When you leave, every pack it read is let go the next moment
(in memory and on the card), not a minute later.
It is not on the map: it only exists while you are in it, hung high over the open lake, and it goes
away (with its vehicles) once you leave it. Dev menu TELEPORT or VEHICLES > *Go to the showroom*;
VEHICLES also has *Showroom row* + *Go to that row*, *Put every showroom vehicle back* and *Leave the
showroom* (takes you back to where you were). From the command line: `--vehicle-showroom [ROW]`.

Inside counts as indoors: whatever the weather outside, the floor is dry concrete at full grip, with no
snow tracks, puffs or drag. The minimap shows the place you'll go back to when you leave, marked
*S*, since the hall itself is off the map.

The layout is worked out from the catalogues each time it opens, so a new vehicle shows up by itself.
Rows wrap past 150 m, rows are as deep as their longest vehicle and the roof clears the tallest one,
so big trucks, RVs, aircraft and the fireboat fit. Code:
`game/src/showroom/VehicleShowroom.*`; `RedlineShowroomChecks` checks that every vehicle has a place,
nothing overlaps and the hall opens and closes cleanly.

## Adding a one-off

Write its spec in `tools/cars/oneoffs/specs_*.py` and its driving numbers in `catalogue.py`, build it with
`build.py --pack`, copy the packs to `assets/cars/<slug>/` and run `catalogue.py` (it writes
`game/src/OneOffCars.inc`). The slug must be the maker and name, lower case with dashes, so The Collection finds it.

Before it goes in, run `check_fit.py`: it sweeps each tyre through full lock, bump and droop (the cars'
own `tools/cars/check_wheels.py`) using the car's steering lock and suspension travel from `wheelfit.json`.
Each one-off's `.json` also carries `pivots` (`engine` about its crank, `exhaust` at its front hanger: both are
separate meshes that shake) and `points` (`tow_front`, `tow_rear`, four `jack_points`, plus `hitch` and `winch`
where the car has one), in the game frame: nose +Z, left +X, ground at y = 0.

Then run `check_swing.py`: it swings every door, hood and trunk through its whole opening in steps and fails
the car if any part goes more than 8 mm into the body, the glass, the engine or another panel, and it checks
that a driver's head clears the roof and glass by 20 mm and the torso clears the steering wheel. The builder
already puts each door on a two-hinge axis that leans with the skin, cuts the far edge's inner layers back on
the arc they sweep (a real door's angled shut face), and hangs hoods and trunks so their hinge lip lifts clear;
the `hinges` in the `.json` are those fitted axes. `build.py <id> --look bay` renders the engine bay with the hood up.

## Adding a car

1. Add its shape and details in `game/src/CarModels.cpp` (or a Blender design in `tools/cars/designs/`
   built with `build_car.py`, committing the outputs so a fresh clone needs no Blender).
2. Give it a class: `d.vehicleClass = VehicleClass::...` (`game/src/CarModels.h`: Compact, Sedan, Sports,
   Muscle, Supercar, Classic, Luxury, OffRoad, Pickup, Van, Emergency, Transit, CityService, Work, Military,
   SemiTractor, Trailer, Collection, Motorcycle, Quad, Aircraft, Special, Airport, Camper). The dev menu's VEHICLES tab lists
   every vehicle under its class, and `RedlineVehicleClassChecks` fails on an entry without one (or with one
   that disagrees with its flags: a trailer not on Trailers, a police car not on Emergency, and so on).
   An entry copied from another keeps the other's class, so set it again.
3. Add its handling section to `assets/handling/handling.txt`.
4. `RedlineDrivingChecks` drives every model on a test track (0-100, top speed, brakes, grip) and
   `RedlineCrashChecks` crashes every model into a wall: both must pass.
   `tools/cars/check_pack.py` reads every built pack back, and `tools/cars/check_wheels.py` sweeps
   each tyre through full steering lock, full bump and full droop: no tyre may touch its body, and
   its top must tuck under the fender lip. Rear wheels may be bigger than the fronts
   (`CarDesign::rearWheelRadius`/`rearTyreWidth`, staggered like many supercars).
5. Give it a plain, made-up make and model name (no real brands, no puns), as one generation of a
   family in [[Vehicle Families|Vehicle-Families]]. See [[Contributing]].
6. Add a README shot.

The standard for cars is as close to real life as possible: real depth and style, see-through grilles
showing what's behind them, real tread, a full modelled interior.
