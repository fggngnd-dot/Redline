# Cellars and bunkers

![The Halloway Hill bunker's hall with the generator running](../screenshots/latest/bunker-hall-lit.jpg)

Kaskaw has places under the ground: a storm cellar on many farms and one Cold War fallout bunker
out in the country. You can walk down into them, shut yourself in and hide there. Code:
[`game/src/underground/`](../../game/src/underground/). Sentinel Tower's basement and Skydeck
museum are part of the tower (see [[Sentinel Tower|Sentinel-Tower]]). Basements under houses will
hook into the interiors code once its `basementStair(plan)` hook lands.

## The places

- **Farm storm cellars** (219 on the island): a concrete vault under a grassed mound beside
  the farmhouse, reached down eight steps under two slanted wooden doors. Inside: benches, five
  shelves of preserves, water jugs, a battery radio and a kerosene lantern hanging from the arch.
  Most hold a coffee can of rainy-day money; some hold a couple of old coins too. Shut the doors
  and a tornado can't reach you.
- **The Halloway Hill bunker** (one, out past Fairhaven, only from 1962 on): a concrete headhouse
  with a fallout-shelter sign, a radio mast and a vent stack. Inside, two flights of stairs go 9 m
  down to a blast door, then a decontamination room, a corrugated culvert tunnel and the hall (nine
  bunks, mess table, kitchen, water drums). Off the hall are the generator room, the radio room,
  the stores (shelves, a cage and a safe with gold and silver) and an escape crawlway to a ladder
  that comes up through a hatch in the woods. The hatch only opens from below.

## Using them

| Key | What it does |
| --- | --- |
| **E** at the cellar doors | Opens or shuts both doors. From inside you pull them shut by the rope. |
| **E** at a door, the blast door or the hatch | Opens or shuts it. The blast door swings slowly. |
| **E** at the lantern | Lights it or puts it out. |
| **E** at the generator | Starts or stops the diesel. The tubes flicker on room by room. |
| **E** at a ladder | Climbs up or down it. |

- **Dark**: the places are dark unless their own lights are on: daylight down the steps while
  the doors are open, the lantern, or the bunker's tubes once the generator runs. With the
  generator off, only small red battery lamps glow.
- **Hiding**: police can't spot you while you're shut in, or anywhere past the bunker's
  tunnel (`Simulation::setPlayerConcealed`).
- **Shelter**: `UndergroundSystem::sheltered()` is true while you're inside with every way in
  shut. It's there for the storm code (tornadoes, hail, flying debris) to ask.
- **Sound**: doors, the blast door's swing and its locking bars, the hatch, the lighter, the
  diesel cranking and idling. The weather and wildlife stay up top, and gunshots ring like a small
  room, or like a stairwell in the bunker's shaft and tunnel.
- **Saving**: doors left open or shut, the lantern, the generator and the hatch once opened are
  saved (`underground` lines). Money taken stays taken.

## How it works

- `Underground.h/.cpp`: the site registry. Each site has rooms, cuts (holes in the ground),
  doors, lamps, ladders and loot spots, all in the site's own frame. `sitesInBlock`,
  `sitesNear`, `siteAround`, `dugDepth` and `keepClear` answer questions about it. Cellars go next to
  the farmhouse (`farmsteadIn` in `WorldMeshes`). The bunker looks outward from Fairhaven for a
  level, quiet rural block away from roads and points of interest.
- `UndergroundMeshes.cpp`: the geometry. `buildChunk` cuts the ground's triangles out over each cut
  (`carveGround`), then builds the sites on top, so the hole is real in the drawn mesh and in the
  collision. Inside surfaces are `Material::Plain`, lit only by the site's own indoor volumes.
  (`Material::Interior` would always be lit as a room with its lights on.)
- `UndergroundSystem.cpp`: doors (with a solid physics box while shut), prompts, lights,
  the generator, loot, sounds and saving. `UndergroundView.cpp` draws the door leaves, the glow and
  the prompt.
- Grass, trees, bushes and rocks keep off the cuts (`keepClear`); trees also keep 8 m back from the
  bunker's headhouse and hatch, a cleared yard. The fell-through rescue allows for a site's depth.
- The props are a Blender kit, `tools/blender/make_underground_kit.py` (output committed in
  `assets/models/underground/`, so building needs no Blender): 17.5-gallon shelter water drums,
  sealed cracker tins, a nailed ration crate, a medical carton, four kinds of #10 can, eight kinds of
  quart canning jar, a cold-blast kerosene lantern (its lit globe and flame are separate nodes for
  the glow), the standby diesel set with readable gauges, the fallout shelter sign and the
  headhouse's steel door, and the cellar's battery weather radio. All our own designs at real sizes from photos of the real things; the
  markings (Kaskaw Civil Defense) are invented. `prop()` in `UndergroundMeshes.cpp` places one; if
  the kit is missing the older plain shapes are drawn instead. Rebuild it with the `bpy` wheel or
  Blender: `python tools/blender/make_underground_kit.py -- assets/models/underground`
  (`--preview sheet.png` renders a studio shot of each item).

## Checks and flags

`RedlineUndergroundChecks` covers:

- the sites, and that no ground is left over the holes;
- Teo walking down the cellar steps and back out;
- shut doors and the blast door stopping him;
- shelter and hiding;
- the generator;
- save and load.

Sandbox flags:

- `--ug-at cellar|bunker`: start in front of the nearest one.
- `--ug-open`: every door open.
- `--ug-lit`: lantern lit and generator running.

**Not yet**: map markers, flooding, NPCs who use the cellars in a storm, basements under houses.
