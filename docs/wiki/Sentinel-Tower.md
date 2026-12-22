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
renovation): a curved glass vault over a 23 x 26 m atrium, a food hall of six kiosks with long oak
tables under globe lights, an oak stair, offices and co-working on the upper floors, and a 2,800 m2
prairie roof garden with oaks, gravel paths and benches. The Wacker Drive entrance is a white ribbed
terracotta portal; inside, a grand stair with lit risers climbs to the reception gallery under
Shy Town's own artwork, a flock of 420 paper starlings. The Jackson side has a steel wall of tilted
tiles that shiver in the wind and the Skydeck's own entrance.

## Under the street

The site is dug out to 10 m below the street (the real tower's lowest level is 13 m down), so the
lake's water plane is cut away over it (`World::dugBelowSea`, `World::dugNear`).

- **LL1** (5 m down): the food hall's lower level, reached by escalators from the atrium.
- **LL2** (10 m down): the Skydeck museum, as the real one is laid out: dark rooms, an open black
  ceiling with round ducts and track lights, lit by real lamps: the museum code calls `lamp()` for
  each spot, light panel and glowing print, and those lights (`TowerLayout::lamps`, sent to
  `Renderer::localLights` by `TowerView::draw` within 70 m) now light interior rooms too, over the
  room's own light colour (`TowerRoom::light`, here a dim blue-grey). The SHY TOWN letters
  (modelled in Blender, `tools/blender/make_sentinel_letters.py`), each with a photo of the city on
  its face inside a white rim of light, in a black box frame with rounded corners and a red edge
  light, before a sky screen as wide as the sign, under a ceiling of wide glowing panels; an
  architecture corridor that bends away past a big bright skyline screen, its teal counter of glass
  cases each holding a detailed model of one of the city's towers; a photo stage with the two
  antennas full size, a panorama that wraps round floor to ceiling and a printed floor of the city
  seen straight down; a walk-through El car; the ten-foot deep-dish pizza; the Great Fire wall; a
  blues stage; a theatre; gallery walls of prints. Visitors stand about taking pictures while you
  are near (`TowerLayout::visitors`, spawned by `TowerSystem::updateVisitors`).
- Every picture in the museum is a frame the game drew of Shy Town
  (`tools/sentinel/make_museum_prints.py` renders and cuts them into `assets/textures/sentinel/`),
  never a photo or a generated image. They are textures on `Material::Sign` (backlit film).

## Lifts and the Skydeck

- The **Skydeck express**: two cars from LL2 straight to 103 at 8.1 m/s (1,600 ft/min), about a minute
  each way, with real acceleration and jerk limits.
- Sky lobbies at 33/34 and 66/67 for the office banks.
- **Floor 103** as it looks since its 2021 refit: open black ceiling, dark piers with touchscreens,
  a worn grey concrete-look floor, window viewers, a lit transit map and a backlit jump-for-the-camera
  photo of the city, visitors. Real lamps: warm track spots; by day sunlight pooling along the glass
  (`TowerLayout::dayLamps`), after dark the blue cove light washing the piers and ceiling
  (`TowerLayout::nightLamps`); `TowerView::draw` fades them with the time of day.
- **The Ledge**: five glass boxes (3.2 x 1.31 m, 3.05 m high) off the west face, hung on 5.5 m beams;
  you can walk out onto them.

## Checks

`RedlineTowerChecks` tests the setbacks against the real floors, the Skydeck height, the Ledge,
floor lookups down to LL2, an express ride from LL2 to 103 and walking out onto the Ledge. See
[[Headless Checks|Headless-Checks]].
