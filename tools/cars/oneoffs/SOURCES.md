# The Collection's 48 one-off cars: what they're based on

The cars (`assets/cars/<slug>/`) are drawn by the scripts in this folder with Blender. No downloaded
models, textures or fonts beyond Blender's own, and nothing from an AI image or 3D generator. Names,
badges and plates are made up. The real cars below set the sizes, the engineering and the period details;
none is copied, and no reference photo is stored here.

| Car | Followed for size and period | Figures used |
| --- | --- | --- |
| The Widowmaker, 1961 | Aston Martin DB4 GT Zagato | 4267 x 1557 x 1270 mm, wheelbase 2362 (Wikipedia) |
| Lakefront Special, 1957 | Cadillac Eldorado Brougham | 216.3 x 78.5 x 55.5 in, wheelbase 126; brushed steel roof, four lamps, centre-opening doors (newcadillacdatabase.org, conceptcarz.com) |
| The Night Mayor, 1968 | Dodge Charger | 208 x 76.6 x 53.2 in, wheelbase 117, track 59.5 / 58.5 (Wikipedia, autoevolution.com) |
| Stockyard Bull, 1972 | Chevrolet C10 | wheelbase 115 / 127 in, height 70.5, egg-crate grille (conceptcarz.com, tripsintohistory.com) |
| Blew Island Runner, 1931 | Cadillac 355-A, Packard 833 | wheelbase 134 / 134.5 in, track 57.3 / 59.5, 6.50x19 tyres (conceptcarz.com, Detroit Public Library) |
| Northern Ghost, 1988 | GM EV1 | 169.7 x 69.5 x 50.5 in, wheelbase 98.9, Cd 0.19, rear track ~226 mm narrower (Wikipedia, whichcar.com.au, MoMA) |
| Hustle Street Hustler, 1976 | Chevrolet Nova | 196.7 x 72.2 in, wheelbase 111 (conceptcarz.com) |
| The Ward Boss, 1955 | American sedans of its year | general period knowledge |
| Marcade Flyer, 1964 | Ferrari 250 GT SWB | 4409 x 1651 x 1290 mm, wheelbase 2400, track 1394 / 1387 (conceptcarz.com) |
| The Snowbird, 1979 | Chevrolet K5 Blazer | 184.8 x 79.6 in, wheelbase 106.5 (Wikipedia, ck5.com) |
| Pullmine Parlor, 1926 | Pierce-Arrow 80 and 33, Lincoln L | wheelbase 130 / 138 / 136 in, 33x6 balloon tyres, wood artillery wheels (conceptcarz.com) |
| Corner Kid, 1993 | Honda Civic EG hatchback | 4080 x 1695 x 1345 mm, wheelbase 2570 (carsized.com) |
| Gilt Coast Cabriolet, 1959 | American convertibles of its year | general period knowledge |
| The Fireball, 1970 | Plymouth Superbird | 221 x 76.4 in, wheelbase 115.8, wing 61.4 high, track 59.7 / 58.7 (aerowarriors.com, Wikipedia) |
| Pemberton Bespoke, 2019 | Bugatti Chiron, La Voiture Noire | ~4540 x 2038 x 1212 mm, six exhausts (motor1.com) |
| South Shoar Sleeper, 1984 | Toyota Cressida | 4640 x 1690 x 1420 mm, wheelbase 2645 (carsguide.com.au) |
| Old Post Courier, 1948 | Chevrolet Advance Design 3100 | 196.6 in long, 1.92 m high, wheelbase 116, five-bar grille (carsized.com, Wikipedia) |
| Linkin' Park Ghost, 1966 | Lincoln Continental | 220.9 x 79.7 in, wheelbase 126, track 62.1 / 61 (conceptcarz.com, motor-car.net) |
| Tangle Taxi, 1974 | Checker Marathon | 204.75 x 76 x 62.75 in, wheelbase 120, track 64.45 / 63.31 (The Henry Ford, uniquecarsandparts.com.au) |
| The Magnificent, 1953 | Cadillac Eldorado | 220.8 x 80.1 x 58.5 in, wheelbase 126 (newcadillacdatabase.org) |
| Riverboat, 1962 | Amphicar 770 | 4343 x 1575 x 1524 mm, wheelbase 2134, twin propellers (Wikipedia) |
| Ironside, 1981 | Chevrolet Malibu 9C1 | 4895 x 1837 x 1414 mm, wheelbase 2745, track 1486 / 1467 (cararac.com) |
| The Millennial, 2000 | folded-paper show cars of the late 1990s | general period knowledge |
| Last Run, 1999 | Ford Focus, Dodge Neon sedans | 4362 x 1702 x 1430 mm, wheelbase 2615; 171.8 in, wheelbase 104 (vehiclesizes.com) |

Weights, power and gearing (`catalogue.py`) come from general knowledge of the same cars.

## The second 24: make families (`specs_f.py`)

Each make keeps three cues from generation to generation (the cars thread's family tree,
`docs/wiki/Vehicle-Families.md`), and every other line changes with the era. The real cars named here set
the size and kind of car only, from general period knowledge; no figures or shapes are copied.

| Make | Its three cues | Cars | Kind of car followed for size |
| --- | --- | --- | --- |
| Garland | egg-crate grille, flat-topped wings, block letters | Wrecker 1946, Ambulance 1959, Step Van 1985 | late-1940s one-ton wreckers with a hand-cranked boom; 1959 high-roof ambulances; 1980s walk-in step vans |
| Calloway | wide-toothed grille, twin bullets, bullet mascot | Sovereign Eight 1938, Regatta 1971, Sovereign Stretch 1989 | late-1930s formal sedans with sidemounts; early-1970s personal-luxury hardtops; late-1980s coachbuilt stretch limousines |
| Halden | full-width black grille with sunk lamps, bonnet scoop, lace stripes | Lakeshore 1958, Brawler SX 1987, Brawler 440 2009 | 1958 V8 hardtops; mid-1980s square fastback pony cars; late-2000s retro muscle coupes |
| Kessick Motor Works | twin lamps, jet-pod tail lamps, waterline chrome | Shoreline 1949, Wayfarer 1973, Voyager 1978 | late-1940s wood-bodied wagons; 1970s pickups with slide-in campers; late-1970s Class A motorhomes |
| Holloway Coachworks | faired lamps, cut-off tail, side pipes | Twelve-Fifty 1952, Spectre V12 1977, Twelve-Fifty R 1997 | early-1950s open sports-racers; late-1970s mid-engined wedges; late-1990s road-legal track cars |
| Sorano | slim slot grille, paired round tail lamps, mesh wheels | Komachi 1977, Tenbin 1990, Kaze RS 2008 | 1970s small Japanese hatchbacks; cab-over kei trucks (3.4 m class); 2000s rear-drive drift coupes |
| Voltaic | half-covered rear wheels, glass canopy tail, light blades | Spark 1957, Current 1994, Arc 2024 | 1950s bubble cars; 1990s one-box electric vans; 2020s electric grand tourers |
| Packwood | upright radiator shell with the winged mascot, separate wings, two-tone belt | Carlisle 1940, Clermont 1962, Ashgrove 1972 | 1940 eight-cylinder sedans with running boards; early-1960s town cars with a divider; early-1970s coachbuilt hearses with landau bars |

Working parts on these too: every car has its `engine` and `exhaust` pieces; the Wrecker's boom hook is a
`winch` point, the Step Van, the Wayfarer and the Voyager carry a `hitch`.

## Style

Straight creases, flat glass and square arches wherever the year allows (`edges.py`). Cars that were round
in their own day stay round: The Widowmaker, Marcade Flyer, The Ward Boss, The Magnificent, Tangle Taxi,
Northern Ghost, Pullmine Parlor, Blew Island Runner and Old Post Courier.

## Rebuild

`pip install bpy numpy scipy opencv-python`, then

    python build.py --out DIR --look front,rear      # pictures
    python build.py --out DIR --pack                 # packs, measurements and .blend files (about a minute a car)
    python catalogue.py --built DIR                  # game/src/OneOffCars.inc

Copy each `DIR/<slug>/` over `assets/cars/<slug>/`. In a `.blend`, frames 1 to 60 open the doors, hood and
trunk, frames 70 to 120 shut them, and the wheels roll.
