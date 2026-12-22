# Cellars and bunkers

![The Halloway Hill bunker's hall with the generator running](../screenshots/latest/bunker-hall-lit.jpg)

Kaskaw has places under the ground: a storm cellar on many farms, one Cold War fallout bunker
out in the country, and in Shy Town the cellars of Kelly's Tap with a Prohibition speakeasy
hidden behind them. You can walk down into them, shut yourself in and hide there. Code:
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
- **Kelly's Tap** (Pilsner, Shy Town; there from 1911 on): a corner tavern's cellars, 2.7 m under
  the street and below the lake's level. A pair of diamond-plate steel doors in the sidewalk opens
  over a steep stair into the vault under the pavement (brick jack arches on steel beams, glass
  prism lights set in the sidewalk letting the day in). Through the foundation wall: the beer
  cellar (two tiers of kegs, cast-iron columns, an oak-panelled walk-in cooler, copper beer lines
  clipped under the joists up to the taps, a slop sink and hose, a floor drain, a sack truck), the
  boiler room (a sectional cast-iron boiler with lagged steam mains and valves, the coal chute and
  heap, ash cans, a tool board over the bench, a hot-water and an expansion tank) and the
  storeroom, its shelves a jumble of cases, sacks, tins and bottles under a film of dust.
  One of the storeroom's shelf units swings out on hidden hinges (the one clue: the arcs its free
  end has scraped in the floor's grime): behind it a brick passage, a
  plank-and-steel door with a peephole (walnut-panelled on the room side), and the speakeasy (a
  mahogany bar, its edge rubbed pale and its top ringed by wet glasses, cork coasters, a brass foot
  rail; glass tumblers drying on a towel; back bar with a mirror and bottles, booths and café
  tables each with a little shaded lamp, an upright piano under a gilt mirror, three oils on the
  striped paper above a walnut wainscot, a pressed-tin ceiling). The three mirrors show the room
  behind you, fixed and a little soft, like old silvered glass; the paintings are brushed stroke
  by stroke and varnished. Both come from one picture sheet,
  `assets/textures/underground/speakeasy.jpg`, made by `tools/underground/make_speakeasy_sheet.py`
  (mirrors: the game's own renders of the room, flipped and softened; paintings: painted in code).
  Run it again after changing the room so the reflections match. A low panelled door at the back opens on a coal tunnel that runs 30 m under the next
  lot to a ladder and a coal hole in the sidewalk of the next street, which only opens from below.
  The till and the piano player's tips hold some cash; a cash box in the storeroom holds old coins.
  The interiors code dresses the bar upstairs (`--interior 9`); its stairs down will meet the
  storeroom once its `basementStair(plan)` hook lands.
- **The freight tunnels under The Ring** (downtown Shy Town, 12 m down): a loop of small
  egg-shaped concrete bores (2 m wide, 2.4 m high, poured in 1.5 m rings, lime-washed pale with
  soot over the wire) under Lake Shore Thrive, Fairbanks Account Court, Rush-Hour Street, Garfield
  Cat Boulevard, Pershing-It Road and Thirty-Fifth-ish Street. The track is set in the concrete
  floor with a trolley wire overhead and a caged bulb every 8 m. Eight junctions sit under the
  street crossings, each a groin vault where the bores' barrels cross, with the streets
  hand-painted (unevenly, worn, a drip or two) in the lunettes over the mouths and the crossing's
  name on a blank wall or over a door; dead-end stubs are bricked up behind buffer stops
  ("- CLOSED"). Off the loop: a car spur leaving the main line both ways through hand-thrown
  switches; a train waiting under Thirty-Fifth-ish Street (electric locomotive, a coal car, a crate
  car and a car of sacks); three steel bulkhead doors (handwheel and dogs) into the dry-goods
  store's subbasement (racks of cloth on the bolt, hat boxes, trunks, crates, a roll of carpet),
  the newspaper's paper store (rolls of newsprint) and the hotel's coal cellar (a coal bunker
  under its hopper), each with the way up into the building bricked over; and an adit to a
  ladder under a round cast-iron manhole lid in Pershing-It Road's eastbound lane, east of
  Rush-Hour Street. While the lid is off, traffic steers round the hole. Our own take on the old
  Chicago freight tunnels; the names and layout are Shy Town's. They don't reach Kelly's Tap
  (Pilsner is about 750 m away).
- **The Kestrel Point battery** (the lakefront park south of the harbour, there from 1958 on): an
  abandoned Cold War air-defence missile magazine, given up in 1974. On top, inside what's left of
  a barbed-wire fence (leaning posts, cut strands, a KEEP OUT sign by the gap): a cracked, mossy
  concrete apron with two pairs of flush steel elevator doors, one leaf seized half open over its
  shaft, and a squat concrete headhouse, its steel door left open, with the army's stencil and
  later graffiti. A switchback stair goes 7 m down, past the explorers' battery lanterns, to a
  passage and a blast door rusted half open. The magazine is 16 by 28 m and 5 m high: dark and wet,
  steel beams overhead, rails in the floor between the two elevator platforms and the storage line,
  empty missile cradles (one knocked onto its side), a rusted tug, standing water, rust and lime
  run down the walls, a fallen conduit. The day falls down the open shaft in a pale column. The
  only other light is the explorers' own: an LED work lamp on a tripod aimed down the hall, and
  their camp by the door (a mattress, a sleeping bag, a crate, cans, candle wax). Off the hall: the
  ready room (stripped bunk frames, lockers standing and fallen, a table, the duty board) and the
  pump room (two sump pumps that lost to the lake, the standby diesel, a sump pit with an
  ammunition can someone missed). Up top the fence is real chain-link with three barbed strands,
  cut through in two places with the mesh rolled back; thin lines of moss follow the apron's joints and its branching cracks, rain
  stains sit in its hollows, and a bent guard rail with a missing length rings the open shaft. The
  graffiti is sprayed by different hands (each leans and drifts its own way, uneven outlines,
  overspray, runs), with later tags written over earlier ones. The afternoon light slants down the
  open shaft as a soft slab and lands as a bright patch on the floor; the work lamp points level
  down the hall. The cradles are I-beam rails
  on raked stands with saddles, cracked pads and bolts; the camp has a quilted mattress, a rumpled
  sleeping bag, a pack, a slatted crate with the lantern on it, spray cans and crushed cans.
  Puddles are smooth dark water with a soft wet margin that catches the light. Steel threshold plates sit in the doorways. Our
  own site and name: no real battery's layout, markings or emblems.

## Using them

| Key | What it does |
| --- | --- |
| **E** at the cellar doors | Opens or shuts both doors. From inside you pull them shut by the rope. |
| **E** at a door, the blast door or the hatch | Opens or shuts it. The blast door swings slowly. |
| **E** at the lantern | Lights it or puts it out. |
| **E** at the generator | Starts or stops the diesel. The tubes flicker on room by room. |
| **E** at a ladder | Climbs up or down it. |
| **E** at the sidewalk doors | Lifts or shuts both leaves. From the stair you can pull them shut overhead. |
| **E** at Kelly's Tap's shelf unit | Pulls it out on its hidden hinges, or swings it back. |

- **Dark**: the places are dark unless their own lights are on: daylight down the steps while
  the doors are open, the lantern, or the bunker's tubes once the generator runs. With the
  generator off, only small red battery lamps glow.
- **Hiding**: police can't spot you while you're shut in, anywhere past the bunker's
  tunnel, or in the speakeasy and its passage while the shelf is swung back
  (`Simulation::setPlayerConcealed`; a site's `secretDoor` and `hiddenFrom`).
- **Lights in town**: Kelly's Tap is on the mains: bare bulbs in the cellars, amber sconces,
  green-shaded pendants (their light goes down only: `Lamp::shaded`) and table lamps in the
  speakeasy, always on.
- **Under a roof**: with the camera in a room under a roof (`UndergroundSystem::underRoof`; not a
  stair well open to the sky) no rain, snow, blowing leaves or litter is drawn round it, and the
  lens's ghosts are off (a bare bulb in a dark cellar threw them across the floor).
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
- The city's sites are few and placed by hand (`UndergroundCity.cpp`, `citySite(world, kind)`):
  Kelly's Tap is found by its lot and checked (an ordinary town lot, as big as the plan, front on
  the street). Their cuts go through the sidewalk too (`Site::paved`). Their rooms lie below the
  lake's level, so `World::dugBelowSea` and `dugNear` ask `underground::deepBelowSea/deepNear`:
  the sea plane gets a hole over them and nobody swims there. Chunk collision keeps flat floors
  and stair treads inside these rooms (other flat plain triangles below street level are taken
  for road paint and left out).
- The battery (`UndergroundBattery.cpp`) looks along the lakefront park blocks (`BlockKind::Shore`)
  for a level spot clear of the beach (30 m) and Shore Parkway, nearest a mark south of the
  harbour. It is a city site, so its rooms get the sea plane's hole. Its light comes from
  `LightKind::Daylight` (spots straight down an open shaft, scaled by the day) and its explorers'
  lamps (`LightKind::Bulb`: the shaded one is the work lamp's beam). Its apron sits 12 cm above
  the park: a flat plain face lower than 10 cm is taken for road paint by the chunk collision.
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
  (`--preview sheet.png` renders a studio shot of each item). With `--kit city` it builds the city
  cellars' kit instead (`city_kit.gltf`): wooden quarter-barrel kegs (on their side and upright), a
  1910s round-top sectional boiler, a brass cash register, an upright piano and six kinds of liquor
  bottle with plain labels (no names or marks).

## Checks and flags

`RedlineUndergroundChecks` covers:

- the sites, and that no ground is left over the holes;
- Teo walking down the cellar steps and back out;
- Kelly's Tap: placed, below the lake's level with a hole in the sea plane over it, no pavement
  left over its stair; walking down the sidewalk stair and through the cellars, the shelf stopping
  him until it's pulled, hidden from police behind it, dry, and out through the coal tunnel;
- the freight tunnels: eight junctions placed, below the lake's level with the sea plane cut over
  them, a manhole and ladder up to the street; walking a bore from one junction to the next, and
  a bulkhead door stopping him until it's opened onto the dry-goods store's subbasement;
- the battery: placed in a lakefront park block, below the lake's level with the sea plane cut,
  daylight down the shaft; walking in at the headhouse, down both flights, along the passage into
  the magazine and through to the ready room, dry;
- shut doors and the blast door stopping him;
- shelter and hiding;
- the generator;
- save and load.

Sandbox flags:

- `--ug-at cellar|bunker|speakeasy|freight|battery`: start in front of the nearest cellar, the bunker, beside Kelly's Tap's sidewalk doors, on the freight tunnels' manhole, or on the battery's apron.
- `--ug-open`: every door open.
- `--ug-lit`: lantern lit and generator running.

**Not yet**: map markers, flooding, NPCs who use the cellars in a storm, basements under houses, people drinking in the speakeasy, trains running in the freight tunnels.
