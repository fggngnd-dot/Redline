# Bay by Bay

A small solo tidy-up game on the Redline engine: 218 vehicles (cars, trucks, ATVs, 37 motorbikes) stand all over a huge parking lot, and each
belongs in the signed section for its kind. First person on foot (no body), third person at the wheel.
Nothing can be damaged. Every section is open from the start. Parking earns points; points buy speed, teleport, highlight, sprint and jump.

- `src/Fleet` loads every car, truck, quad and motorbike that has a pack; a new pack joins by itself.
- `src/Lot` sizes the sections to fit what is in them and scatters the mess.
- `src/Game` is the rules, `src/World` the lot and camera, `src/Hud` the screen.

Build the `BayByBay` target. Hidden, silent tests: `BayByBay --script "drivetest; crashtest; biketest; parktest"`
(all commands: `Game::command`).
