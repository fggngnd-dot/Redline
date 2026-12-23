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
- **Furnishing a home.** The home shop also sells hand-built furniture from `assets/furniture/`: pick a colour or finish, place
  it, and it is saved with the home. E works the door, drawer, tap, lamp or television you look at, or sits you down.
  Cushions give, desk chairs turn, rocking chairs rock, cinema seats tip up. How a piece is made: `docs/FURNITURE.md`.
- **Building access** comes in tiers: plain exteriors, roof-only, back-garage-only, and plenty of
  unique full interiors, each with its own layout, products and exterior.
- **Generated interiors** (`game/src/interiors/`): every interior-tier building gets a real floor plan
  (flats, shops, offices, hotels), furniture, a household's clutter, people at home and at work,
  locking doors and lifts. Each building has a condition (derelict, run-down, worn, kept, smart,
  luxury, or burnt out) that sets its paint, finishes, wear marks, who lives there and whether the
  power is on. Inside, only the rooms you can see through doorways and windows are drawn (rooms and
  portals). Sandbox flags: `--interior N`, `--interior-floor F`, `--interior-use hotel|offices|...`,
  `--interior-upkeep luxury|rundown|burnt|...`.
- **Hand-built pieces in generated rooms** (`interiors/HandBuilt.cpp`): with the private furniture packs
  installed, about half the furniture in generated rooms is hand-built, picked by room, building, wealth
  and trade: floor mattresses and crates in squats, laminate in motels, hotel sets in hotels, bunk and
  race-car beds in children's rooms, four-posters and bombe chests in kept homes. The room layout is the
  same either way; without the packs the built-in pieces stand in. People sit on each piece's own seats
  (legs placed by code to the seat and the floor or a stool's footring), sleep under covers sized to its
  mattress, and open their wardrobes and drawers now and then; E opens the door or drawer Teo looks at
  (`interiors/PieceUse.cpp`).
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
