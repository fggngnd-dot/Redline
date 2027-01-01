# Bay by Bay

A small solo game on the Redline engine, with two modes and no body of your own.

**Tidy up:** 413 vehicles (cars, trucks, tanks, machines, buses, ATVs, 37 motorbikes) stand all over a huge parking lot, and each
belongs in the signed section for its kind. First person on foot (no body), third person at the wheel.
Nothing can be damaged. Every section is open from the start. Parking earns points; points buy speed, teleport, highlight, sprint and jump.

**Testing arena:** every vehicle, and 23 trailers, on a 2.3 km racetrack, a stunt park, an obstacle course, off-road ground and hill climbs, a work yard and a truck yard.
Boost, free camera, lap times, working arms and beds, and hitches: a trailer goes on what it fits (ball, pickup bed, fifth wheel, tug pin), by backing onto it or with X. F1 lists the keys.
Enter (gamepad: hold LB and press Y) shows everything a vehicle can do, one thing after another: lights, steering, suspension, wheels, doors, lids, booms, buckets, rams, and a trailer on its hitch after it. It goes on in the free camera (C); Space stops time there, Enter again or driving off ends it.

Rule for the arena map: nothing in it is built by game code. Every model is made in Blender by `tools/make_arena.py` with CC0 Poly Haven textures
(see `assets/CREDITS.md`); `src/Arena` only reads, draws and moves it. Make it again with
`python tools/make_arena.py <assets folder> <output folder> [--blend]` and put `arena.pack` and `arena.txt` in `assets/arena/` (not in git).

- `src/Fleet` loads every car, truck, quad and motorbike that has a pack; a new pack joins by itself.
- `tools/make_packs.py` turns finished vehicles the crime game does not have yet into light packs (`assets/bay/<name>/`, not in git).
- `tools/make_shows.py` takes the same vehicles apart for the demonstration (`<name>.show.carpack` and `.show.txt`, beside the pack); `src/Show.cpp` plays it.
  `--originals` and `--service` take the army vehicles, pickups, one-offs and city trucks from the vehicle library. Tanks get treads that roll,
  and turrets, guns, launchers and cranes become levers in the arena. Guns don't fire.
- `src/Lot` sizes the sections to fit what is in them and scatters the mess.
- `src/Game` is the rules, `src/World` the lot and camera, `src/Hud` the screen.
- `src/Arena` is the arena (map, hitches, arms, laps), `src/ArenaView` its camera, picture and menus.

Build the `BayByBay` target. Hidden, silent tests: `BayByBay --script "drivetest; crashtest; biketest; parktest"`
(all commands: `Game::command`), and `BayByBay --arena --script "spawntest 0 1; towtest; worktest; laptest 80"` (`Arena::command`).
