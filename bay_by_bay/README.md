# Bay by Bay

A small solo tidy-up game on the Redline engine: 365 vehicles (cars, trucks, machines, buses, trailers, ATVs, 37 motorbikes) stand all over a huge parking lot, and each
belongs in the signed section for its kind. First person on foot (no body), third person at the wheel.
Nothing can be damaged. Every section is open from the start. Parking earns points; points buy speed, teleport, highlight, sprint and jump.

- `src/Fleet` loads every car, truck, quad and motorbike that has a pack; a new pack joins by itself.
- `tools/make_packs.py` turns finished vehicles the crime game does not have yet into light packs (`assets/bay/<name>/`, not in git).
- `src/Lot` sizes the sections to fit what is in them and scatters the mess.
- `src/Game` is the rules, `src/World` the lot and camera, `src/Hud` the screen.

Build the `BayByBay` target. Hidden, silent tests: `BayByBay --script "drivetest; crashtest; biketest; parktest"`
(all commands: `Game::command`).
