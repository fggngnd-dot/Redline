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
- **The Neverglades**: a swamp along the whole south coast (sawgrass, sloughs, tree islands, cypress
  domes, mangroves) and the Thousand-ish Islands off its south-west lobe (`Island::glades`).
- **Kaskaw International Airport (KIA)**: the state's hub, on Miami International's scale, on a fill
  pad at the glades' north edge grown out over the head of Loose Change Bay (`kAirportBoxes` in
  `game/src/Island.h`, `game/src/airport/`). Four runways, 09C/27C (4 km), 09L/27R (3.25 km),
  09R/27L (2.25 km) and 10/28 (2.62 km); taxiways A to F; 132 gates in Terminals 1, 2 (International)
  and 3 and the South Terminal; a cargo city, four maintenance hangars (doors 128 by 26 m), three
  fire stations, a fuel farm and four landside gates. `World::airport()` gives runways, gates,
  hangars and the taxi graph to the aircraft.
  Off each end of every runway the approach is kept clear out to 3 km: a fan from 150 m each side of
  the centre line, widening 15 %, under a surface rising 1 in 50 (`airportApproachSurface` in
  `Island.h`). The ground is eased down beneath it into low saddles, never cut, and no tree grows
  through it: under the approach the ground is mown grass, and the woods either side thin out and
  step down to scrub along an uneven edge (`approachClearing` in `wild/WildCountry.cpp`).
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

- **Landmarks**: [[Sentinel Tower|Sentinel-Tower]] (the tallest, built 1:1 with its real model), Streeter Tower, Herald Tower, the Clocktower Building,
  the Board of Trade, Union Station, Marina Towers ("the corncobs"), Navel Pier with its wheel, the
  museum campus (the Field Museum, the aquarium and the Shy Town Planetarium), Millennial Park, the
  ballparks and arenas. Pemberton Tower belongs to the story's villain.
- **Buildings** are true-scale and detailed close up (fire escapes, cornices, shop interiors, roofs
  with water tanks), with the distance drawn from skyline tiles. Some have walkable floors and lifts
  (`game/src/buildings/`); hand-built places you can enter, rob or buy live in `game/src/places/`.
- **Furnishing a home.** The home shop also sells hand-built furniture from `assets/furniture/`: pick a colour or finish, place
  it, and it is saved with the home. E works the door, drawer, tap, lamp or television you look at, or sits you down.
  Cushions give, desk chairs turn, rocking chairs rock, cinema seats tip up. How a piece is made: `docs/FURNITURE.md`.
- **Street furniture** (`game/src/props/StreetKit.*`): vvslov's own Blender street props, from the private
  Redline-Environment-Props (fetched by `cmake/PropPacks.cmake` with your GitHub sign-in; the list is
  `assets/props/street-pieces.txt`, `tools/props/make_manifest.py` turns it into `street-props.tsv`). Cobra-head
  lamps with their light out over the road (long arms downtown, the old twin-pipe sodium arm in the
  industrial districts, cast-iron acorn posts round the parks), the city hydrant, litter bins, benches,
  meters, bike racks, newsracks, City Post boxes, payphones, dumpsters, bag piles, manhole covers and the
  telephone and transformer boxes. Each stands new or worn by its district (the Loop kept, the industrial
  side tired), in three levels of detail, with its own collision boxes. Also the street's bigger pieces:
  mast-arm traffic signals on the corner poles (the heritage arm on some Loop junctions), each lens drawn lit
  or dark with the light cycle, walk and don't-walk on the pole; stop signs at the quiet all-way corners, most on
  a post with the corner's two street names; the cross street's name hanging from each signal arm; and the
  wooden power poles (a transformer on some), with `PowerLines.cpp` hanging its wires from the model's own
  hang points. The names are printed on one sheet, `assets/props/street-names.png`, by
  `tools/props/print_street_names.py` with the props project's sign lettering (run it again when a street in
  `services/Places.cpp` is renamed). The pieces share their texture sets (41 for all of them in both states,
  plus the name sheet), so they need the 512-place texture arrays; without the files or with 256 places every
  prop, signal and pole keeps its older model. `RedlineStreetPropChecks` checks them
  (`REDLINE_STREETKIT_NEAR="X Z"` lists the ones near a spot).
- **Building access** comes in tiers: plain exteriors, roof-only, back-garage-only, and plenty of
  unique full interiors, each with its own layout, products and exterior.
- **Generated interiors** (`game/src/interiors/`): every interior-tier building gets a real floor plan
  (flats, shops, offices, hotels), furniture, a household's clutter, people at home and at work,
  locking doors and lifts. Each building has a condition (derelict, run-down, worn, kept, smart,
  luxury, or burnt out) that sets its paint, finishes, wear marks, who lives there and whether the
  power is on. Inside, only the rooms you can see through doorways and windows are drawn (rooms and
  portals). When no window or open door in view shows the outside, the street's cars and people
  aren't posed or drawn and only the building and a 25 m margin cast sun shadows (same picture; in a
  two-flat's upstairs hall the shadow maps drew 1,165 draws and 3.1M triangles instead of 5,443 and
  11.6M). Deep inside (no window or street door in this room or the next, none within 5 m, nothing
  of the outside on screen) for 3 s, the outside streams down: the world's detailed level reaches only
  40 m and the rest drops to the mid level, the detailed meshes moving to the video memory cache the
  budget can take back (a two-flat's back room: 238 MB of world meshes down to 192, same picture). It
  lifts at once a room before a way out, so the street is back before it shows.
  `REDLINE_NO_INDOOR_STREAMING=1` keeps it off, `REDLINE_INDOOR_LOG=1` logs the rooms and reach,
  `REDLINE_INDOOR_SETTLE=S` changes the 3 s.
  From the street (portals P3), a near building's furniture, fittings, props and people are drawn
  only in the rooms its windows, glazed street doors and open doors on screen show, and a few rooms
  on through them (in front of a shop: 215 fewer pieces sent to the renderer and 6% fewer shadow
  draws, same picture; `REDLINE_NO_PORTALS_OUTSIDE=1` off). Lifts more than 80 m from the player
  stand still and carry on where they were (`REDLINE_ALL_LIFTS_LIVE=1` runs them all). The
  interiors layer (shop fittings, building insides) reaches 60 m at Low world detail and 100 m at
  Medium (150 m at High and Ultra).
  `REDLINE_NO_PORTALS=1` turns portals off, `REDLINE_PORTAL_ALL_CASTERS=1` only the shadow cut.
- **Portal files** (hand-built interiors with no generated floor plan: a Blender model, a landmark's
  insides): a small text file beside the model, in the model's own space (metres, +Y up), read by
  `interiors/PortalFile.h` into the same graph the generated buildings use:

  ```
  # redline portals 1
  cell lobby   -6 0 -4   6 4.2 4      # a room: an axis-aligned box, min x y z then max x y z
  cell lobby    6 0 -1   9 4.2 1      # more boxes with the same name: the room is their union
  cell stair   -8 0 -4  -6 12 -1
  court yard   10 0 -4  18 20 4       # open to the sky: seeing into it counts as seeing outside
  portal lobby outside  -1 0 -4  1 0 -4  1 2.4 -4  -1 2.4 -4  door front   # 4 corners round the opening
  portal lobby outside   3 1 4   5 1 4   5 2.6 4   3 2.6 4   window
  portal lobby stair    -6 0 -3 -6 0 -2 -6 2.1 -2 -6 2.1 -3
  ```

  A portal joins two cells, or a cell and `outside`. `door NAME` ties it to a door leaf, so it
  blocks the view while that door is shut; leave glazed doors without a name. Make openings a few
  centimetres bigger than the hole: a portal that is too big only shows more, one that is too small
  hides what's behind it. Errors name the line. Sandbox flags: `--interior N`, `--interior-floor F`, `--interior-use hotel|offices|...`,
  `--interior-upkeep luxury|rundown|burnt|...`.
- **Hand-built pieces in generated rooms** (`interiors/HandBuilt.cpp`): with the private furniture packs
  installed, about half the furniture in generated rooms is hand-built, picked by room, building, wealth
  and trade: floor mattresses and crates in squats, laminate in motels, hotel sets in hotels, four-posters and bombe chests in kept homes. The room layout is the
  same either way; without the packs the built-in pieces stand in. People sit on each piece's own seats
  (legs placed by code to the seat and the floor or a stool's footring), sleep under covers sized to its
  mattress, and open their wardrobes and drawers now and then; E opens the door or drawer Teo looks at
  (`interiors/PieceUse.cpp`).
- **Seats fit the people on them**: every seat's height is measured off its model (`furnitureSeat`,
  held to the files by FurnitureChecks; hand-built pieces carry their own seat points). Sitting, the
  legs follow how real people sit: shins near upright, feet a touch forward, the thigh taking up the rest,
  so knees come out at 85-130 degrees on everything from a bean bag to a drafting stool. On a stool the
  heels go on its ring about 0.48 m under the seat. Bars are 1.05 m high, with the top running 0.22 m out
  over a recessed front and a brass foot rail, and stools stand out far enough for the knees to go under.
  InteriorChecks sits short, middling and tall people on every seat height in the game and checks their
  knees, their feet and the clearance under a table.
- **One style per home** (`HandBuilt.cpp` `styleFor`): each flat, and each hotel, office or warehouse as a
  whole, rolls one style (classic, glam, mid-century, modern, rustic or industrial) weighted by its use and
  upkeep, so a room looks furnished by one person. Pieces of that style come first, then near ones
  (classic with glam or rustic, modern with mid-century or industrial...). Run-down homes mix half the time.
  Hotel rooms get the TV across from the bed, a wardrobe or luggage rack, a lamp and a lounge chair;
  windows in hotel rooms and most kept living rooms and bedrooms get curtains on a rod (sill length over
  a radiator). Some workshops are motor workshops: bays with jobs on stands, jacks, tool chests and benches.
  Decor follows the household (an arcade cabinet for a gamer, a piano for a musician, an aquarium for pets).
- **Shut schools** (`game/src/schools/`): Redline has no children. The school money went missing,
  the families left and the city never sold the buildings, so every grade and high school still
  stands on the map, shut for good: plywood over the ground floor windows, broken or grimy glass
  above, chains and padlocks through the door handles, faded stone letters, weeds through the
  asphalt and the lawn, no one inside and no lights at night. **Steinhaus High** is the big one to
  walk round: three storeys of brick and limestone, a gym wing, a monument sign and an empty
  flagpole, the drive down its east side (the old bus lane), the fenced empty lot behind where the
  playground was (the equipment taken out by city order, its footings cut off, the city's notice on
  the fence) and a school bus dumped along the back fence. Ravenwood Tech High's clock tower stopped
  at 3:47; Ag Science High's barn stands empty. The Children's Museum is boarded the same way.
  Colleges and universities stay open with adult students. There are no playgrounds, no school bus
  runs and no crossing guards; the buses rust in rows in the **scrapyards** (Ashby Scrap & Metal,
  Cisney Salvage & Crusher and the rest), beside stacks of crushed cars, hulks and a magnet crane.
  People walking past a shut school now and then say something about it.
- **Power**: eleven substations each feed a district or a county (`game/src/power/`). Knock one out and
  its streets, windows, signs and traffic lights go dark until a crew fixes it.
- **The map**: the minimap and the full map (**M**) know about 900 places, with filters, info cards,
  rob tiers and a GPS route over the real streets (`game/src/map/`).
  The full map draws every building's footprint; **V** tilts it into 3D and the buildings rise at
  their real heights. The whole state shows from the start, with no fog of war (Settings >
  Gameplay: Map colours, Open map in 3D). The **BRIEF** tab (Tab) logs dialogue, help and
  objectives with filters; **PROGRESS** shows the 100% checklist and the stats (`save/Completion.h`, `save/Stats.h`) (`map/MapScreen.cpp`).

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

## Shy Town in other years

`WorldSettings::year` builds the city as it stood in a past year (0 is today, with everything). The time
travel game uses it for Springfield; the crime game's hidden time car goes to Shy Town in 1926 and 1871
(start there with `--year 1926` or `--year 1871`). The rules follow the real city Shy Town is based on,
with sources in `game/src/ShyTown.cpp`:

| What | Rule |
|---|---|
| Landmarks | each appears from its real model's opening year (`shytown::landmarkYear`) |
| Heights | about 4-7 storeys before 1885; 10-15 from the 1893 limit; from 1923 a 22-storey cornice line with the odd occupied tower of 30-40; 45 from 1930; no limit from 1969 |
| Setbacks | from the 1923 zoning to 1956, every building of 14 storeys or more steps back above its cornice |
| Glass | no glass curtain walls before 1957 |
| Wood | before 1872 most buildings are clapboard (wood frame, three storeys at most) on 25-30 ft lots, shoulder to shoulder, except the business core (density 0.7 and up, `shytown::businessCore`): there they are 4-5 storey brick and stone fronts with cornices, cast-iron shopfronts and painted roof signs, and no iron fire escapes before 1880; the streets are dark trodden mud (`kMudStreetTone` over Poly Haven's brown_mud_03) and the plank sidewalks stand higher on timber kerbs, with hitching posts and wagons left at the kerb |
| Street lamps | gas lanterns before 1885, then incandescent globes, mercury from 1960, sodium from 1980 |
| The street | signals, meters, payphones, mailboxes and the rest by year, the same rules as Springfield's past (`springfield/StreetDressing.cpp`); no painted lines before 1935 (`GroundMeshes.cpp`); no parked cars before 1900; tall cast-iron post hydrants before 1900; no litter baskets, benches or letter boxes before 1885; no tar-sealed cracks, spray tags or gum before their years (`Decals.cpp`) |
| Streetcars | rails down about one street in three from 1859 (horse cars; one in six, 1871) to 1958, with trolley wire on span wires from 1893 (`PeriodStreets.cpp`) |
| Shops | canvas awnings, hanging signs on brackets and dressed display windows before 1960; each era letters its own independent shops, no chains (`Signs.cpp`) |
| Soot | before 1955 the coal city's brick and stone are darker, flat roofs are black tar, and roofs carry chimneys and water tanks instead of air conditioning |
| Yards | no chain-link industrial yards before 1950, and no substation yards or gas forecourts before 1960 (Shy Town; Springfield keeps its own) |
| The L | from 1892 |
| Roads | the lakefront drive from 1880, state highways from 1918, expressways from 1951, tollways from 1958 |

| People | busier sidewalks than today's city (up to 300 people, filled in at once on arrival, thickest near Teo and at the corners: `PedestrianSystem::packed`); 1926: men in hats, drop-waist dresses and cloche hats, police in tunics with a peaked cap and star; 1871: floor-length skirts and bodices, police in double-breasted frock coats and tall helmets (`timetravel/PeriodClothes.cpp`) |
| The river in 1871 | lumber yards with board-end stacks, warehouses, grain elevators, sidings with freight cars and mud along the banks (`PeriodHarbour.cpp`) |
| Traffic | no modern cars or parked cars; streetcars, 1920s motor cars and trucks, horse wagons and buggies run on a timetable instead (`PeriodTraffic.cpp`); downtown each block holds a jam, six cars or four teams nose to tail up to the crossing and streetcars in pairs |
| Radio and city | the car radio is silent in the past (no stations yet); no street trash containers before 1965; today's city crews (garbage and tow trucks, paper sellers) stay home |
| The harbour | before 1885: timber piers at the river's mouth with a light on the north one, wharves on the lake shore, schooners moored along the river and at anchor, lumber yards on the open river banks, and planked dock faces on piles instead of river walls (`PeriodHarbour.cpp`) |

**The hidden time car.** In the crime game AEON stands parked at a kerb by the river, under the L
(`timetravel/TimeCarEgg.cpp`). Sitting at its wheel wakes its keypad: from then on it jumps like the
time travel game's car, between today and Shy Town in 1860-1871 (the wooden city before the fire) or
1872-1959 (the 1926 city). Missions and story saves stay in today's city.

The checks are in `tests/TimeTravelChecks.cpp` ("Shy Town in 1926 and 1871", "Streetcars, motor cars
and horses", "The lakefront before the fire", "The hidden time car").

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
