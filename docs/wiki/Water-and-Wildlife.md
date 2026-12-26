# Water and wildlife

![A boat out on Lake Kaskaw](../screenshots/latest/water-boat.jpg)

## Water and boats

`game/src/water/`.

- **One sea** (`Waves.h`, `WaterSystem.h`): one wave function that the physics and both renderers
  evaluate the same way, so a boat rides exactly the wave you see. The sea state comes from the wind
  blowing across the lake: choppier the further it blows and the harder a storm pushes it.
- **Boats** (`Boats.h`, `BoatHull.h`): Jolt rigid bodies held up and pushed about by the water on their
  real hull meshes (the method Just Cause 3 used), with engines, propellers and steering. Twenty-three of
  them, from a jet ski and a canoe to a tug, an airboat, a sailing yacht and a 37 m motor yacht, plane, slam, roll in each other's wakes
  (`Wakes.h`), throw spray, take holes from gunfire and blasts, flood and sink. You can walk aboard
  while they move (`BoatDeck.h`), tie up and anchor.
- **Handed-over models** (`BoatPacks.h`, `BoatPackView.h`): eighteen boats are drawn from vvslov's own models
  (Marsh Hen 14, Heron 17, Jubilee 22, Gannet 21 Dual, Sciabola 38, Stormcrow 41; Breezeway 19 bowrider,
  Cormorant 23 cuddy, Tideway 21 centre console, Ondina 23 runabout, Lanzon 25 launch, Libeccio 33
  limousine tender, Solenne 40 sailing yacht, Fulgore 118 motor yacht; Skagen Bulwark harbour tug, Skagen
  Sentry RIB 85 rescue boat, Corvane River Cat 31 river patrol boat, Bayou Craft Glade Runner 17 airboat),
  streamed from the
  vehicle packs with three distance versions; their windows stay glass at every distance. Outboards,
  drives, propellers, the wheel, throttle and gear levers and the gauges move with the helm. Their hull,
  weight, power and seats follow the real boats each one is based on, and `RedlineBoatChecks` fails if a
  model's hull, waterline, helm seat or deck drifts from the physics. Without the packs (a clone with no
  access to the private storage) the same boats are drawn from code. Sailing yachts carry their fin keel
  in `BoatDesign::keel` (the physics' hull is the canoe body). The tug's two thrusters swing to push where
  they point (`BoatDesign::azimuth`); the airboat's propeller and rudders work in the air
  (`BoatDesign::airProp`): it steers only in its own wash and slides sideways. Only the nearest three boats
  within 60 m have their full model on the graphics card (`BoatPackView::kMaxFull`); `RedlineBoatChecks pack`
  prints each model's cost and fails if Navel Pier's boats pass 350 MB at its busiest spot. Converter:
  `tools/boats/convert_boat.py SRC KEY --slug SLUG --out DIR`, then `tools/vehicles/make_packs.py`.
- **Walking inside them** (`BoatWalk.cpp`): near the player each of these boats also gets its model's
  fixed body (LOD1 with its windows; doors and the companionway hatch left out so their openings stay
  open; deck hatches, swim platforms and steps kept) as a mesh only people feel, set onto the boat every
  step with its speed, so Teo walks the cabins, saloons, stairs and decks while she runs. Inside the hull's
  box he passes through the plain deck shape, and his rigid copy is kept clear of the hull.
  `RedlineBoatChecks walk` stands him at every helm, cabin, saloon and deck point a model has and checks
  the floor and that he rides along under way (cuddy and V-berth cabins have sitting headroom only).
- **Navel Pier marina**: nine boats along the south wall, and eight more along the north promenade (the
  batch 2 boats, the Solenne and the Fulgore at the deep end). All of them turn up in lake traffic too. The
  Glade Runner ties up on the shore nearest the Saltmarsh airboat tours and the River Cat nearest Pike's
  Landing's fuel dock (the lake shore, until the swamp and river water are in the ground).
- **Teo's boats**: every boat he takes the helm of is his. A save keeps each one where he left it (tied
  up at a dock, at anchor or adrift) and puts him back at the helm if he saved there (save block
  `boats`: `owned <uid> <model key> <damage> <fuel> world x y z yaw <tied|anchor|adrift> [home ...]
  [aboard]`). A marina boat he took out is the same boat on load, not a second copy.
- **Swimming** (`Swimmer.h`): float, tread water, swim, dive and run out of breath, shoved about by
  waves and wakes.
- Every engine, splash and slap of water is a real recording.

## Wildlife and hunting

![Spruce and pine woods in the Ironback foothills](../screenshots/latest/ironback-forest.jpg)

`game/src/wildlife/`, `game/src/hunting/`, `game/src/wild/`.

- **A dense roster**: deer, elk, wolves, bears, boar, foxes, coyotes, rabbits, bison and more, with
  exotic species in the back country, plus flocks of birds and snakes (`Critters.h`). Each species is
  data (`Species.h`): size, look, gaits, habitat, behaviour, pelt value.
- **Bodies** built from each species' real proportions, a smooth loft of fur over muscle, or sculpted
  in Blender (`tools/wildlife/`); they walk, trot and gallop, go limp as real ragdolls when shot or hit.
- **Behaviour**: herds graze at the woods' edge and flee, packs work the mountains, legendary animals
  by their dens; real calls carry as far as they would outdoors.
- **Hunting**: seasons and a licence, wind and scent, the hunter's eye (hold **C**), skinning, pelts
  graded by how clean the shot was, the outdoors store.

Checks: `RedlineWaterChecks`, `RedlineBoatChecks`, `RedlineWildlifeChecks`, `RedlineTreeChecks`.
