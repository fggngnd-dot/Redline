# Destruction

![An El bent knocked out: the spans either side lie across the street](../screenshots/latest/el-span-down.jpg)

`game/src/destruction/`. Things break the way real ones do, and stay broken until someone fixes them.

- **Breakable buildings** (`DestructionSystem.h`, `Structure.h`, `Convex.h`). A house or walk-up stands
  as part of the baked city until something hits it hard; then it wakes and is cut into convex pieces
  (wall piers, spandrels, floor slabs, Voronoi shards) joined by bonds. It holds when one wall goes and
  falls when the ground floor does. "Author the pieces, simulate only the fall." Falling pieces have a
  body budget; rubble and dust stay; ruins are saved.
- **Big buildings that stay up** (`Facades.h`): a blast or a truck takes a bay out of a tower or shop
  block and leaves the frame standing, the gutted, sooted room open to the street.
- **Blasts** (`Blast.h`): peak overpressure from the charge's TNT-equivalent mass by Hopkinson-Cranz
  scaling, breaking windows across the city (`GlassSystem.h`: every pane on every building, falling as
  shards: up to 40 a pane, a fifth of them long daggers of plate glass, coming to rest flat and catching
  the sky piece by piece), leaving scorch, spalling and fragment pocks (`BlastMarks.h`) and **craters** sized from field
  data (`Craters.h`). Scorch is a ragged, near-black patch breaking into soft streaks, each mark turned so
  they point away from the blast.
- **Fire** room by room (`BuildingFire.h`, a zone model tuned to full-scale fire tests) and up framed
  towers floor by floor (`TowerFire.h`), with the fire department coming.
- **Heat from fires** (`fire/FireHeat.h`): every burning car (each spot of it that has caught), building
  and fuel fire radiates heat, about 2 MW from a car fully alight, falling off with the square of the
  distance (`Simulation::fireHeatAt`, kW/m²). A car next to a fire soaks it up face by face: past about
  12.5 kW/m² its paint blisters and chars on the side facing the fire, the lamps at the corners on that side burst (about 10 s that close), and
  after two minutes over 28 kW/m² it catches too (a car 1.2 m beside a burning one: charred in
  about 7 s, alight in about two minutes, so the fire engine usually gets there first). Teo and people round a fire take the same heat. Ordinary drivers stop
  4 m short of a burning car or pass it 2 m wide; fire engines still drive right up to it.
- **Bridges and the El** (`Spans.h`): deck spans and El bents that come down and lie across the street.
- **Hero collapses** (`HeroSystem.h`, baked offline by `tools/bake/`): Kaskaw Point's 150 m cooling
  towers and vent stack, old smokestacks and water towers, falling the way real ones fail.
- **Kaskaw Point** (`game/src/nuclear/`): the reactor can be pushed into a meltdown of the sealed
  Unit 0.
- **Street furniture** that cars knock over (`PropKnocks.h`): meters, mailboxes, hydrants, benches and
  lamp posts. Gas stations can go up (`game/src/fuel/`).
- **Rebuilding** (`game/src/construction/`): a collapsed or burnt building becomes a construction site
  that goes through the whole job over in-game days: fencing, demolition, a frame, a hoist, a finished
  building.

![A wrecked walk-up going back up](../screenshots/latest/walk-up-rebuild.jpg)

Goal: whole skyscrapers coming down dynamically, everything breakable, at 60 fps.

Checks: `RedlineDestructionChecks`, `RedlineTowerChecks`. Flags: `--blast-at`, `--blast-age S` (the blast's look starts S seconds old, to see its cloud late on), `--charge`,
`--blast-spot`, `--crash-demo`, `--cook-off-at` (the car nearest the camera goes up) and more on [[Command-Line Flags|Command-Line-Flags]]; dev menu
WORLD has buttons to bring buildings down.
