# The Collection's 24 one-off cars: what they're based on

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
