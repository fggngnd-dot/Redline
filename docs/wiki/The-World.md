# The world

![The skyline at night across Lake Kaskaw](../screenshots/latest/night-skyline.jpg)

Redline takes place in the **State of Kaskaw**, a whole state on its own big island, inspired by
Chicago and Illinois but always its own place. Everything is at true real-world scale: a city block,
a lane, a door, a mountain.

## The island

- **20 km across** (128 x 128 chunks of 156 m: `chunksPerSide` in `game/src/World.h`), with open sea
  round it. The island's heights, coast, rivers and lakes come from `game/src/Island.cpp` and
  `IslandShape.cpp`.
- **Six counties**, each with a county seat: **Crook County** (Shy Town), **Lark**, **Carver**,
  **Ironwood**, **Briar** and **Saltmarsh** (`kCountyNames` in `game/src/World.cpp`).
- **Towns**: Wrenfield, Millbrook, Cedar Falls, Pike's Landing, Fairhaven, Garnet, Redwater, Port
  Halcyon and Sable Creek on the main island, and Deadbolt, Kitty Squawk and Dam Fine on islands off
  the coast. The towns up in the mountains sit in valleys of their own that open to the low country.
- **The Ironback Mountains** in the west (snowy tops, tarns, an abandoned mine, hunting country), wild
  woods and hiking trails (`game/src/wild/`), farmland, prairie and marsh.
- **The coast**: sea cliffs and bluffs, sea arches and a sea cave you can take a boat into, beaches,
  keys and barrier islands (`game/src/coast/`).
- **Lake Kaskaw**, the great lake Shy Town sits on, one shared sea for boats, swimming, waves and
  winter ice.
- **Kaskaw Point Nuclear Generating Station** on the Saltmarsh shore, whose cooling towers can fall and
  whose sealed Unit 0 can melt down (`game/src/nuclear/`).
- **Roads**: expressways, tollways and highways that follow the land as it lies, with ramps and
  interchanges, routed by a search that keeps every road within its grade (`game/src/roads/`).
  **Shift+F5** jumps to the next one.

## The states across the water

![Misery on the horizon from Kaskaw's west coast](../screenshots/latest/misery-across-strait.jpg)

Kaskaw has a neighbour island state on each side, about **8 km of open water** away, so boats and
aircraft have somewhere to go:

- **Misery** to the west: limestone plateau and bluffs, the wide **Big Muddy** river with its delta
  farms (the Heel) in the south-east, and the city of **St. Lose** at the river's mouth.
- **Mittengan** to the east: a mitten-shaped main island with a thumb and a bay, glacial ridges and
  kettle lakes, the tall sand **Dune Wall** on its west shore, and a rugged northern island,
  **the Upper**. Its big city is **Debtroit** (`World::debtroitBlock`, being built): on the flat bed of
  an old glacial lake on the south shore, a downtown of stone and coloured brick towers just in from
  the water, mid-rises up the main avenue inland, works along the shore, brick two-flats round the
  core and bungalow streets beyond, where about a fifth of the house lots, and some whole blocks,
  have gone back to grass (`World::prairie`). Its downtown keeps a half-wheel plan like Detroit's
  (Judge Woodward's 1807 plan, of which only the downtown half-hexagon was built): Founders Square at
  the foot of Main Line Avenue, Circus Park a kilometre inland, and four avenues fanning out from the
  circus on the slant across the street grid, plus Shore Avenue along the water (`cityAvenues` in
  `roads/RoadNetwork.cpp`). An avenue runs through the blocks it crosses (`RouteSpec::throughBlocks`):
  the buildings stand in wedges either side, and its surface rides over the block paving, easing
  down at each crossing street. Its skyline: **Harbor Center** on the waterfront (a 222 m glass
  cylinder ringed by four 159 m towers on a podium with a glass winter garden), **Beacon Tower** (172 m
  of stepped limestone, its red beacon and globe glowing at night), **Bankers' Hall** (orange brick,
  two uneven spires), **Spire Center** (185 m of granite under twin spires) and, up the avenue at the
  uptown centre, the **Gilded Building** under its green-tile roof (`World::placeDebtroitLandmarks`,
  `Landmarks.cpp`). Its waterfront is a concrete seawall with a rail, not a beach: the walk
  stands about a metre over the water and the lake is deep right at the wall (`World::seawall`,
  `seawall()` in `GroundMeshes.cpp`). Circus Park is a half-round park in two halves either side of Main Line
  Avenue, a fountain in each; out west in the old station quarter stands **Central Station** (a
  Beaux-Arts waiting hall under three great arched windows, an 18-storey office tower behind), out
  east the open-air **Market Sheds**, and east of the avenue between the circus and downtown **The
  Ballpark** and the covered **Harbor Dome**, an old brick warehouse kept in its side. Round
  downtown runs **the Loop**, a one-way elevated line on a concrete guideway over the streets
  (about 2.6 km, the longest rectangle of open streets round the core; glass-walled stations now
  and then; `World::layDebtroitLoop`, drawn by `guidewayStrip` in `GroundMeshes.cpp`). Its columns
  stand in the parking lane, so nobody parks under it and the sidewalks stay clear; a station every
  fourth block, a two-car train waiting at each until the trains run (S7). Where an avenue takes a
  lot, what's left becomes a little lawn with trees or a car park, and half of Debtroit's empty
  works yards have gone back to meadow, with brick heaps and a chain-link fence (`vacantLot`).
  Circus Park and the lawn before Central Station have flower beds, shrubs, clipped hedges and
  slatted benches; people come to sit on the benches and stand at the fountains' rims (each
  landmark's `landmarkSpots` become scenario points, `scenarioPointsForBlock`, and the crowd fills
  about half of them while the park is in reach).

Each has its own **towns** (seven in Misery, eight in Mittengan; Debtroit comes later and has land
kept clear for it) and its own **counties** (five in Misery, with Riverfront County round St. Lose;
six in Mittengan, the Upper being one). A county grows out from its towns over the ground, so its
border falls where the climb or a river makes the going hard, along ridges and rivers, like real
county lines (`World::growStateCounties`). The pause map draws county borders dashed, so they never
read as roads, and the name in its corner is the county under the cursor. A town settles on the nearest low, open, dry ground
to where the plan puts it (a valley floor, a river's bottoms, a coastal plain: `World::settleTown`),
so the hills only ease down round its streets, never get cut. Town streets are laid on the same grid
as Kaskaw's, but a town thins out at its edge into loose houses on their own yards, some of its blocks
are two long (`World::mergeTownBlocks`), its streets cross its river on bridges with railings, and a
street runs along the river's bank, bending with it (`riverDrives`). Country roads join the towns;
any that would end in a field, or never reach a town, aren't built (`World::pruneCountryStubs`).
Two-lane **state highways** join the towns (`stateHighways` in `roads/RoadNetwork.cpp`): the
cheapest network over each island, counting the climb as well as the distance, so it keeps to the
valleys. They follow the land, climbing Misery's plateau by switchbacks at 55 km/h (or a short
tunnel), with cut banks and embankments at natural slopes. Where the land has no way for a link,
the network is worked out again without it, so every town is still joined.

**St. Lose** (`World::cityBlock`) is laid out the way river cities on the Mississippi grew, St. Louis
above all: a downtown of brick and terracotta, ten to twenty floors with the odd tower past thirty,
on the right bank back from a park on the levee, where **The River Arch** stands (a 192 m stainless
catenary on the real arch's published curve, our own model) with a walk on its axis, broad
stairs down the levee to the water and two sternwheel riverboats, each at its own landing stage
with a gangway, well apart along the wharf. Up the hill on
the same axis stands **The Old Courthouse** (a Greek Revival cross under an iron dome), so from
across the river the arch frames its dome. Wharf Street and Ferry Street run along both banks. Then
Midtown round it; warehouses at The
Landing up the bank and the North Bank Yards across the water; then the red-brick flats and corner
shops of Old Brick, a great park upstream (Mound Park) and bungalow streets on the edge. Only the
low ground at the mouth is brought to street level (`Island::FlatArea::lowOnly`); the bluffs round
it keep their shape and their woods. The city doesn't end in a hard line of full blocks: a block on
its own (a strip of low ground along the shore) is left as country, and the edge blocks thin into
houses on yards with their sheds and trees (`World::cityEdges`). Where an edge block looks out on open
country its houses stop at a ragged line of their own, some way into the block. A few of the main streets
run on into the country as lanes, only where the ground is dry and gentle enough, with one to three houses
a block set back on their own footings (`World::laneHouses`). Every eighth street bridges the Big
Muddy. The place name shows
the quarter ("St. Lose - Downtown").

Each has its own woods and ground cover (`trees/Species.cpp` `chooseSpecies` / `coniferShare`):
Misery is oak and hickory with red cedar on its glades and cottonwood in the bottoms; Mittengan has
northern woods (sugar maple, birch, white pine) with **jack pine** on its sand, and spruce on the
Upper. The Dune Wall's crests and lake face are open sand with marram grass (`StateGround::dune`,
`Island::dune`, seen by the coast's plants as foredune). Open, gentle farm country everywhere is a
patchwork of fields, near and far.

How it works (`game/src/states/`):

- Each state is **its own World**, 20 km square, in its own local metres; `StateAtlas` places them
  side by side in double precision, so nothing is ever far from its origin.
- The **pause map** zooms out to show all three islands with their names and towns: a light
  outline of each other state is worked out at start-up (a fraction of a second, a few MB).
- Once you're within 9 km of a strait, the state across it is built in the background (about
  140 MB; Misery takes ~5 s, Mittengan ~3 s on a desktop's cores) and its horizon mesh is drawn out
  across the water. Coming fast (a jet, the fly camera flat out), the build starts as far out as
  your speed toward the strait needs to have it done before you get there. If it still isn't
  built when you reach the midline, the crossing waits in a thickening sea haze until it is, then
  swaps (the game never stops); `--slow-state-build S` makes the build slow on purpose to try this.
- Crossing the strait's midline (plus 300 m, so turning round doesn't flicker) swaps that state in:
  your boat, car or swim carries over with its speed, the sea, waves and clouds carry on, and
  "WELCOME TO ..." shows. Wanted level and any mission in progress stay behind. The swap itself
  takes about 0.01 s: the new state's places, census and map are made on other threads while it
  waits across the strait, and its lake ice settles on a worker afterwards.
- Saves record which state you're in (`state` line) and keep each other state's homes, furniture
  and stored cars (`elsewhere` lines).
- No Kaskaw mission starts in another state. Debtroit and the ferries and airports come
  in later milestones. The pause map's key lists only the kinds of place a state has.

Try it: `RedlineSandbox --state misery` (or `mittengan`), `--state-at X Z` to start at a spot in it
(with `--boat` on the water to start at the helm), `--no-states` to leave them out.
`RedlineStateChecks` checks the atlas, borders, straits and both islands' ground.

## Shy Town

![A Shy Town street at noon](../screenshots/latest/street-noon.jpg)

Shy Town is the big city on the lake: its downtown is **The Ring** (the Loop), inside the El loop,
cut by the **Kessick River**. It is built from the Shy Town map draft (`game/src/ShyTown.cpp`): 37
districts (The Ring, Rivermark, The Mile, Gold Shore, Lantern Quarter, La Villita, Pilsner, Stockyards,
Bronze Hill, Southfield, Steel Harbor, West Gate, Wicker Row, Beverly Chills and more), blocks 64 m across with 14 m streets, El lines in their
colours, bridges, river walls and a lakeshore.

- **Landmarks**: Sentinel Tower (the tallest), Streeter Tower, Herald Tower, the Clocktower Building,
  the Board of Trade, Union Station, Marina Towers ("the corncobs"), Navel Pier with its wheel, the
  museum campus (the Field Museum, the aquarium and the Shy Town Planetarium), Millennial Park, the
  ballparks and arenas. Pemberton Tower belongs to the story's villain.
- **Buildings** are true-scale and detailed close up (fire escapes, cornices, shop interiors, roofs
  with water tanks), with the distance drawn from skyline tiles. Some have walkable floors and lifts
  (`game/src/buildings/`); hand-built places you can enter, rob or buy live in `game/src/places/`.
- **Building access** comes in tiers: plain exteriors, roof-only, back-garage-only, and plenty of
  unique full interiors, each with its own layout, products and exterior.
- **Power**: eleven substations each feed a district or a county (`game/src/power/`). Knock one out and
  its streets, windows, signs and traffic lights go dark until a crew fixes it.
- **The map**: the minimap and the full map (**M**) know about 900 places, with filters, info cards,
  rob tiers and a GPS route over the real streets (`game/src/map/`).

## Springfield, Missouri

The time travel game (`RedlineTimeTravel`) has a town of its own: Springfield, on its real street grid,
rebuilt for the year you are in (`game/src/springfield/`).

- **Houses, the public square, street furniture, signals and road paint** all follow the year.
- **Shops** (`ShopSigns.cpp`): until 1984 the streets have 48 shops of their own, most of them real and long
  closed, each only in the years it was open. Commercial Street has its own. Before 1970 a long downtown
  building is a row of them.
- **Neon** (`redline/Neon.h`): from 1930 to 1967 many hang a two-faced sign of bent glass over the pavement,
  lit from 5 PM to 10:30, cafes and taverns to 1 AM.
- **Radio**: the dial follows the year. Nothing but static before 1932, four AM stations in 1955, FM ones from
  1975. In a car, tap U for the next station or hold U for the Radio page. The stations are the `sgf_*` folders in
  `assets/sounds/stations`, written by `tools/music/springfield.py` (do not edit them by hand).
- What is known and what is guessed: [SOURCES.md](../springfield/SOURCES.md).

## Names

The house naming rule (vvslov, December 2026):

- **Puns and parodies only** for food, snacks, drinks, pharmacies, ads and commercials, and for cities,
  towns and places (Shy Town, Crook County, Navel Pier, Portly's, 7-Elevated, Drunkin' Donuts,
  Wallgreed). Radio station names keep their puns too.
- **Everything else gets a plain, made-up name**: cars, guns, banks, gas stations, gear, apps, TV
  channels, landmarks and buildings, people. No real brands, and no puns on real people's names.
- Code identifiers (enum values, file names like `WheeliesTower.cpp`) may still carry older names; what
  the player sees follows the rule.

## Changing the world

- Map size: `chunksPerSide` in `game/src/World.h`. Districts and places come from the map draft;
  `tools/make_map_places.py` regenerates `game/src/map/MapPlaceData.cpp` from it.
- **Natural terrain**: no carved cut-outs in mountains for towns; the land stays natural, and the map
  grows if something needs room.
- Every map or district change is mirrored in the "Kaskaw and Shy Town map" design page kept with the
  project.
