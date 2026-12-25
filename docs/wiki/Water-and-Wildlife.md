# Water and wildlife

![A boat out on Lake Kaskaw](../screenshots/latest/water-boat.jpg)

## Water and boats

`game/src/water/`.

- **One sea** (`Waves.h`, `WaterSystem.h`): one wave function that the physics and both renderers
  evaluate the same way, so a boat rides exactly the wave you see. The sea state comes from the wind
  blowing across the lake: choppier the further it blows and the harder a storm pushes it.
- **Boats** (`Boats.h`, `BoatHull.h`): Jolt rigid bodies held up and pushed about by the water on their
  real hull meshes (the method Just Cause 3 used), with engines, propellers and steering. Twelve of
  them, from a jet ski and a canoe to a tug and a fireboat, plane, slam, roll in each other's wakes
  (`Wakes.h`), throw spray, take holes from gunfire and blasts, flood and sink. You can walk aboard
  while they move (`BoatDeck.h`), tie up and anchor.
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
