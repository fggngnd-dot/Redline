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
  shards), leaving scorch, spalling and fragment pocks (`BlastMarks.h`) and **craters** sized from field
  data (`Craters.h`).
- **Fire** room by room (`BuildingFire.h`, a zone model tuned to full-scale fire tests) and up framed
  towers floor by floor (`TowerFire.h`), with the fire department coming.
- **Skyscrapers** (`Skyscrapers.h`): any framed tower of 5+ storeys can come down, whole or in part.
  The tower is a coarse structure graph (storeys by bay columns) whose columns carry the weight above
  with real reserves; bombs (calibrated to the Oklahoma City bombing), crashes and fire weaken them, and
  a failed column throws its load on its neighbours. The city draws its own mesh until the first
  failure; then the floors over it fall as one block and crush through the rest (a crush front, not
  thousands of bodies), leaning toward the side that went, sometimes leaving the core standing for a
  while. Corners, single bays and one face are the common partial collapses. Chunks are thrown off the
  faces (420 moving at most, frozen when still), every crushed storey jets dust and a surge rolls a few
  hundred metres down the streets; the pile and the ruin are saved. `--skyscraper FRAME
  whole|corner|side|slot`, `--skyscraper-storey K`, dev WORLD buttons.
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

Goal: everything breakable at 60 fps. Next for skyscrapers: micro-shards and GPU rubble, towers
falling onto their neighbours, several at once across the city, and rebuilding tower ruins.

Checks: `RedlineDestructionChecks`, `RedlineTowerChecks`. Flags: `--blast-at`, `--charge`,
`--blast-spot`, `--crash-demo` and more on [[Command-Line Flags|Command-Line-Flags]]; dev menu
WORLD has buttons to bring buildings down.
