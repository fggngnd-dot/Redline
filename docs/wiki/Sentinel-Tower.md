# Sentinel Tower

![Sentinel Tower over the Loop](../screenshots/latest/wheelies-tower.jpg)

Sentinel Tower is Shy Town's tallest building, built 1:1 with its real-life model (Chicago's
Willis Tower, ex-Sears) at its real size, inside and out. The names, signs, exhibits and artworks are
Shy Town's own. Code: [`WheeliesTower.cpp`](../../game/src/buildings/WheeliesTower.cpp) (the tower,
its floors and lifts), [`SentinelBase.cpp`](../../game/src/buildings/SentinelBase.cpp) (the base
building, the basement and the museum), [`TowerDraw.h`](../../game/src/buildings/TowerDraw.h)
(shared drawing helpers). The code still calls it `WheeliesTower`; everything the player sees says
Sentinel.

## The tower

- **Nine square tubes**, each 22.86 m (75 ft) across, in a 3 x 3 bundle on a 68.6 m square. They stop
  where the real ones do: the north-west and south-east tubes at floor 50, the north-east and
  south-west at 66, the north, east and south at 90, and the west and centre tubes run on to 108.
  The roof is at 442 m and the Skydeck (floor 103) at 412 m.
- **Skin**: black anodised aluminium with bronze glass, a column every 15 ft, and dark louvre bands
  at the mechanical floors (29-32, 64-65, 88-89, 104-108).
- **Antennas**: two white masts on the roof, the west one to 527 m and the east to 520 m, with
  lightning spikes and strobes.
- **Window washers**: six robot rigs on the setbacks (two at 50, two at 66, one at 90, one on top).

## The base: The Ledger

The three-storey annex wrapped round the tower's south and west sides (on the model of the 2017-22
renovation): a curved glass vault over a 23 x 26 m atrium, laid out as the real hall and seen best
from the gallery on the tower's face, looking south. The well down to the lower level is at the
near end, its rail bent across the far corners, with dark cafe tables below it. Looking south, the
bakery's two-storey oak pavilion stands on the right facing you, with an open aisle between it and
the oak stair coming down from the south gallery; rows of long oak tables fill the left; counters
run under the tower's gallery; the long view ends at a two-storey glass wall on Jackson in a black
steel grid with three revolving doors, a planted strip of grass and young trees outside it. A mural
wall on the east gallery carries a print of the city's skyline (drawn in code, no copied artwork),
and the hall's name hangs on a black band in front of the east columns. The floor is polished concrete (`Surfaces::polished`, made in code: soft clouds of grey and a low,
uneven roughness for a soft sheen). Warm oak soffits under the galleries are set with downlights
(real lamps, as in the museum); glazed offices round the void at levels 2 and 3 (the window
shader's rooms) sit behind grey coated glass with roller blinds part down. Each counter has a
quartz top, a lit glass case, lit menu boards and its kitchen line; there are high tables with
stools, cafe tables and planters; and a crowd on every level while you are near
(`TowerLayout::visitors`: about ninety, the near rows full at lunch, queues at the counters, people
walking through with trays and coffee, people at the rails). The oak is `Surfaces::oak` (the CC0 `wood_floor` set, shared with the
places). Upstairs: offices and co-working, and a 2,800 m2 prairie roof garden with oaks, gravel paths
and benches. The Wacker Drive entrance is open across the west tube's whole face, five bays between
the tube's black columns, under a black spandrel with the tower's name, up two broad granite steps.
Inside, a cross beam spans all five bays with a row of windows over it; three flights of dark granite treads whose risers
glow as even panels climb the middle bays between glass balustrades with brass-capped rails (the
outer flights split by a centre rail) to a travertine wall (its outer bays dark grey panels in black frames with a lit slot at the head) under Shy Town's own sculpture, a cloud of
some 6,000 hanging discs (about 13 m by 5 m, 2 m deep) shading from graphite to white; the outer bays have planters on the
gallery's edge and slim, pale sea-green wayfinding totems. Street lights wash the steel at night.
The Franklin Street entrance in the east tube is the tenants' everyday way in: stone piers and an
air-curtain header at the doors, a travertine security desk with its screens, a line of ten speed
gates (nine lanes, the middle one wide) with glass balustrades to the walls, stone benches, and the
core's east face in the same travertine with the lit tenant directory, the tower's name and the
banks' floor signs over the way into the lift lobby. The whole street floor has a honed stone floor
in 4 ft squares and its columns cased in stone (`lobbyColumn`); every lift door has a hall lantern
(green up, amber down) and, on the lobby floors, a plate of the floors it serves. On the Wacker
gallery the tenants' lounge has a rug, a softly lit stretched ceiling and a drape of fine metal
chain. (The real Franklin entrance is about 6 ft below the plaza; ours stays level with the street.)
The Jackson side has a steel wall of tilted tiles
that shiver in the wind and the Skydeck's own entrance.

## Under the street

The site is dug out to 10 m below the street (the real tower's lowest level is 13 m down), so the
lake's water plane is cut away over it (`World::dugBelowSea`, `World::dugNear`).

- **LL1** (5 m down): the food hall's lower level, reached by escalators from the atrium.
- **LL2** (10 m down): the Skydeck museum, as the real one is laid out: dark rooms, an open black
  ceiling with round ducts and track lights, lit by real lamps: the museum code calls `lamp()` for
  each spot, light panel and glowing print, and those lights (`TowerLayout::lamps`, sent to
  `Renderer::localLights` by `TowerView::draw` within 70 m) now light interior rooms too, over the
  room's own light colour (`TowerRoom::light`, here a dim blue-grey). Each floor's tubes are joined into as few room boxes as cover them, and
  each lift car is a room of its own while it moves, so the renderer's short list of indoor rooms
  never drops the one you stand in. The SHY TOWN letters
  (modelled in Blender, `tools/blender/make_sentinel_letters.py`), each with a photo of the city on
  its face inside a white rim of light, in a black box frame with rounded corners and a red edge
  light, before a sky screen as wide as the sign, under a ceiling of wide glowing panels; an
  architecture corridor that bends away past a big bright skyline screen, its teal counter of glass
  cases each holding a detailed model of one of the city's towers; a photo stage with the two
  antennas full size, a panorama that wraps round floor to ceiling and a printed floor of the city
  seen straight down; a walk-through El car; the ten-foot deep-dish pizza; the Great Fire wall; a
  blues stage; a theatre; gallery walls of prints; a dark tunnel over the glowing river (raised
  bridge leaves against bands of rippling light, "The River Runs Backward"); a comedy club's stage
  before old brick; a full-size street to pose on (a greystone and two brick three-flats with their
  stoops, a street lamp, a ballpark's ivy wall and scoreboard); and the Skydeck Lounge at the end
  of the walk (two teal leather sofas across a walnut table, armchairs, brass reading lamps, a
  bench under three lit prints; it was a children's soft play until Redline dropped children). Floor 103 has a sequin wall of loose gold and silver discs facing the express
  lifts. The museum floor is polished concrete (`Surfaces::polished`) with saw cuts every 4.5 m,
  the exhibits' light and the track lights' pools baked into its vertices, paler down the
  visitors' route and darker along the walls. Visitors stand about taking pictures while you
  are near (`TowerLayout::visitors`, spawned by `TowerSystem::updateVisitors`).
- Every picture in the museum is a frame the game drew of Shy Town
  (`tools/sentinel/make_museum_prints.py` renders and cuts them into `assets/textures/sentinel/`),
  never a photo or a generated image. The Wacker lounge's 6 m print is its own sheet
  (`lounge.jpg`: two frames from 190 m east of the tower, one per row; `make_museum_prints.py BIN lounge`
  remakes only it). They are textures on `Material::Sign` (backlit film).

## Lifts and the Skydeck

- The **Skydeck express**: two cars from LL2 straight to 103 at 8.1 m/s (1,600 ft/min), about a minute
  each way, with real acceleration and jerk limits.
- Sky lobbies at 33/34 and 66/67 for the office banks.
- **Floor 103** as it looks since its 2021 refit: open black ceiling, dark piers with touchscreens,
  a worn, mottled grey concrete-look floor, brushed-steel coin telescopes (rounded heads on curved arms), a lit
  transit map and a backlit jump-for-the-camera photo of the city, visitors. The east bay, past the
  exhibit wall and looking out over the lake and the downtown towers, is a lounge for events: a
  dropped ceiling of white tiles, a white bar with a back bar against the exhibit wall (a dark
  cabinet, a mirror, two lit glass shelves of green, amber and clear bottles), cocktail tables in floor-length cloths. After dark
  teal uplights glow at every pier's head. On this floor only, the
  facade's light fins stop at slim mullions and the column covers go shallow, so the glass reads
  wide and clear from inside. Real lamps: warm pools under the track spots; by day sunlight pooling along the glass
  (`TowerLayout::dayLamps`), after dark blue lamps along the window heads and low at every pier, running down
  the column covers and out across the floor
  (`TowerLayout::nightLamps`); `TowerView::draw` fades them with the time of day (the day cycle's own
  light when it runs, so `--hour 21` without `--time` shows dusk with the cove light on).
- **The Ledge**: five boxes of blue-green laminated glass (3.2 x 1.31 m, 3.05 m high) off the west
  face, with slim brushed-steel angles along their edges, rows of bolt heads, and two slim beams
  over the glass roof; you can walk out onto them.

## Checks

`RedlineTowerChecks` tests the setbacks against the real floors, the Skydeck height, the Ledge,
floor lookups down to LL2, an express ride from LL2 to 103 and walking out onto the Ledge. See
[[Headless Checks|Headless-Checks]].

## Indoor light and air

Every lit room of the tower is an indoor volume for the renderer (at most 16 a frame, nearest
first). Lift cars only take a slot when you are in or right beside one (two at most), so the
lobby you stand in always keeps its own: a room left out is lit as outdoors (snow on the floor,
black floor reflections). Indoors, in this tower and every other building, nobody's breath and no
exhaust shows in the cold. Polished floors indoors reflect only what is on screen, fading out
with distance (a miss shows the floor as it is, never the outdoor sky). A sill closes the 12 cm
running gap between a lift car and the landing.

