# Water and wildlife

![A boat out on Lake Kaskaw](../screenshots/latest/water-boat.jpg)

## Water and boats

`game/src/water/`.

- **One sea** (`Waves.h`, `WaterSystem.h`): one wave function that the physics and both renderers
  evaluate the same way, so a boat rides exactly the wave you see. The sea state comes from the wind
  blowing across the lake: choppier the further it blows and the harder a storm pushes it.
- **Boats** (`Boats.h`, `BoatHull.h`): Jolt rigid bodies held up and pushed about by the water on their
  real hull meshes (the method Just Cause 3 used), with engines, propellers and steering. Thirty-one of
  them, from a jet ski and a canoe to tugs, an airboat, a hovercraft, a submarine, a sailing yacht, a 37 m motor yacht, a car ferry and a 230 m lake freighter, plane, slam, roll in each other's wakes
  (`Wakes.h`), throw spray, take holes from gunfire and blasts, flood and sink. You can walk aboard
  while they move (`BoatDeck.h`), tie up and anchor.
- **Handed-over models** (`BoatPacks.h`, `BoatPackView.h`): every boat is drawn from vvslov's own models
  (Marsh Hen 14, Heron 17, Jubilee 22, Gannet 21 Dual, Sciabola 38, Stormcrow 41; Breezeway 19 bowrider,
  Cormorant 23 cuddy, Tideway 21 centre console, Ondina 23 runabout, Lanzon 25 launch, Libeccio 33
  limousine tender, Solenne 40 sailing yacht, Fulgore 118 motor yacht; Skagen Bulwark harbour tug, Skagen
  Sentry RIB 85 rescue boat, Corvane River Cat 31 river patrol boat, Bayou Craft Glade Runner 17 airboat, Skagen Skirl H6 hovercraft,
  Abyssal Nautilid 3 submarine; and the lake work boats of 01-01: Halcyon Skua 3 jet ski, Pell Portage 16 canoe, Marisol
  Maestrale 42 express cruiser, Pell Crosstown 43 water taxi, Skagen Cascade 90 fireboat, Skagen Warden 25 police RIB,
  Skagen Kystvagt 45 coast guard boat, Skagen Isbjorn 28 ice-class tug, Pell Riverlight 98 river tour boat, Skagen
  Fjordland 62 car ferry and the Ironport 730 laker Halvor Brandt),
  streamed from the
  vehicle packs with three distance versions; their windows stay glass at every distance. Outboards,
  drives, propellers, the wheel, throttle and gear levers and the gauges move with the helm. Their hull,
  weight, power and seats follow the real boats each one is based on, and `RedlineBoatChecks` fails if a
  model's hull, waterline, helm seat or deck drifts from the physics. Nothing of a boat is built in code
  (vvslov's rule, 01-02): a clone with no access to the private storage floats and sails the boats but draws none
  of them. Old saves that name a boat by its old name (`wave-weasel`, `gold-coast-42` ...) load the boat in its
  place. The transom runs dry by its own Froude number (speed over the square root of g times its depth), so a
  runabout's clears past ~5 m/s and a laden ship's never does; a ship's fair entry takes a fifth of a small boat's
  panel push fore and aft (`HydroTuning::fairShare`). Sailing yachts carry their fin keel
  in `BoatDesign::keel` (the physics' hull is the canoe body). The tug's two thrusters swing to push where
  they point (`BoatDesign::azimuth`); the airboat's propeller and rudders work in the air
  (`BoatDesign::airProp`): it steers only in its own wash and slides sideways. The hovercraft rides a cushion
  (`BoatDesign::hover`): with the engine running its lift fan holds the skirt a few cm clear of water or ground
  alike, so it drives up a beach and on over land, and slides wide in turns; stopped, it floats on its raft. The
  submarine (`BoatDesign::submarine`) dives on its main ballast tanks: **Ctrl** floods them and the vertical
  thrusters take it down, let go it holds its depth, **Space** brings it up and blows the tanks near the top. Its
  sphere stays dry, so Teo stays at the helm under water, and the hatch won't open until it has surfaced.
  `RedlineBoatChecks hover` and `RedlineBoatChecks sub` drive them. Only the nearest three boats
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
  Landing's fuel dock (the lake shore, until the swamp and river water are in the ground), the Skirl off Elm
  Street Beach and the Nautilid by the Deep Lake Divers dock.
- **Teo's boats**: every boat he takes the helm of is his. A save keeps each one where he left it (tied
  up at a dock, at anchor or adrift) and puts him back at the helm if he saved there (save block
  `boats`: `owned <uid> <model key> <damage> <fuel> world x y z yaw <tied|anchor|adrift> [home ...]
  [aboard]`). A marina boat he took out is the same boat on load, not a second copy.
- **Boats through the year** (`BoatSeasons.h`, `SimBoatSeasons.cpp`): the lake freezes in winter, so
  boats are for the warm months, the way Shy Town's real harbours run (slips let 1 May to 31 October).
  Every slip at Navel Pier, the coast piers and out of town is a berth with its own two dates: out
  through October (a few stragglers into mid November while the water stays open), back in from late
  April through May once the ice is out and the water is over 4 C. Ice in a slip always keeps its boat
  out. Trailerable boats (up to 8.7 m) go onto the Tollgate Slipway 24 trailer in the harbour's winter
  yard (rows of trailers on open parkland or the lakefront by each harbour); the big ones (cruisers,
  yachts, the water taxi, the River Cat) are laid up away and the canoe is racked in a garage. The Bulwark
  tug, the fireboat and the hovercraft work all year where the water is open. Boats come and go where
  the player can't see (over 260 m away), or all at once when the date jumps (a new game, a load).
  Trailers with their boats stand in the world within 150 m of the player (the boat's weight on the
  trailer's axles, the two not pushing each other); a trailer backed into the water far enough floats
  its boat off. Lake traffic only goes out in season. **Teo's boats never freeze in**: ice round one he
  left in the water and the harbour hauls it out onto a trailer in the nearest yard and tells him;
  frozen in at the helm for 12 s, it hauls him and the boat out together. In spring the yard puts his
  boat back at its own slip. Save lines `... yard` (on a trailer) and `... laidup`. Without the
  Slipway's pack the trailerable boats are laid up away too. `RedlineBoatChecks season` runs a year.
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
