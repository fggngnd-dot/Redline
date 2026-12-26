# Water and wildlife

![A boat out on Lake Kaskaw](../screenshots/latest/water-boat.jpg)

## Water and boats

`game/src/water/`.

- **One sea** (`Waves.h`, `WaterSystem.h`): one wave function that the physics and both renderers
  evaluate the same way, so a boat rides exactly the wave you see. The sea state comes from the wind
  blowing across the lake: choppier the further it blows and the harder a storm pushes it.
- **Boats** (`Boats.h`, `BoatHull.h`): Jolt rigid bodies held up and pushed about by the water on their
  real hull meshes (the method Just Cause 3 used), with engines, propellers and steering. Thirteen of
  them, from a jet ski and a canoe to a tug and a fireboat, plane, slam, roll in each other's wakes
  (`Wakes.h`), throw spray, take holes from gunfire and blasts, flood and sink. You can walk aboard
  while they move (`BoatDeck.h`), tie up and anchor.
- **Handed-over models** (`BoatPacks.h`, `BoatPackView.h`): six boats are drawn from vvslov's own models
  (Marsh Hen 14, Heron 17, Jubilee 22, Gannet 21 Dual, Sciabola 38, Stormcrow 41), streamed from the
  vehicle packs with three distance versions; their windows stay glass at every distance. Outboards,
  drives, propellers, the wheel, throttle and gear levers and the gauges move with the helm. Their hull,
  weight, power and seats follow the real boats each one is based on, and `RedlineBoatChecks` fails if a
  model's hull, waterline, helm seat or deck drifts from the physics. Without the packs (a clone with no
  access to the private storage) the same boats are drawn from code. Converter:
  `tools/boats/convert_boat.py SRC KEY --slug SLUG --out DIR`, then `tools/vehicles/make_packs.py`.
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
