# Physics

Redline's physics is a thin layer over [Jolt Physics](https://github.com/jrouwe/JoltPhysics) 5.7.0
(`engine/include/redline/physics/`), plus several game-side simulations of its own where real-world
behaviour needs more than rigid bodies.

## Engine side

| Header | What it does |
| --- | --- |
| `PhysicsWorld.h` | Bodies, shapes, ray and shape casts, bullet casts, impacts (with relative velocity) for sounds and damage. Layers: static, moving, ragdoll, character, and `PeopleOnly` (shapes only walking characters meet, such as the outline round a parked car's paint) |
| `CharacterController.h` | A walking character on Jolt's `CharacterVirtual`: walls stop it, kerbs and stairs are stepped up, slopes walked, props pushed |
| `Humanoid.h` | A human body at real size: 14 physics bones, real joint limits, and the ragdoll built from them, with muscles (joint motors) so a body can stay alive while it falls; limbs can be severed |
| `Vehicle.h` | Four-wheeled cars and trucks on Jolt's vehicle constraint: springs, tyres with weight transfer, an engine with a torque curve, gearbox, brakes, punctures and flats, and hooks for crash damage (bent hull, wheel alignment, a wheel torn off, lost power) |
| `Coupling.h` | Things that join vehicles: a semi-trailer's kingpin in the tractor's fifth wheel, and riders inside a vehicle |
| `CollisionStreamer.h` | Solid world only near things that move (see [[Streaming and Performance|Streaming-and-Performance]]) |

## Game-side simulations

| Simulation | Where | What's real about it |
| --- | --- | --- |
| Soft-body car crashes | `game/src/vehicles/softbody/` | A node-and-beam lattice per car built from its own shape (crumple zones, a stiff cabin cage, engine on mounts, panels on hinges and latches), solved with XPBD on worker threads at 1/1200 s substeps during the crash pulse. Metal bends past yield and snaps past breaking; the car drives as bent as it looks |
| Active ragdolls | `game/src/motion/ActiveRagdoll` | Shoved, shot or hit people stay physical but keep trying to balance and protect themselves |
| Building destruction | `game/src/destruction/` | Voronoi fracture that fills its pieces, structural support (a building holds when one wall goes and falls when the ground floor does), blast overpressure from TNT-equivalent charges (Hopkinson-Cranz scaling), bridge and El spans |
| Boats | `game/src/water/` | Hulls float on their real shapes on the same waves you see, plane, slam, take on water and sink |
| Bikes | `game/src/bikes/` | Bicycles balance their turns, pedal to real speeds, stoppie and throw their rider |
| Hair and cloth | `game/src/HairSim`, `ClothSim` | Guide bones on springs with wind, rain and mess |
| Dice, pool, darts | `game/src/dice/`, `activities/` | The dice are actually thrown and read from the face that lands up; pool balls roll and spin |
| The body in the cold | `game/src/weather/BodyCold` | A heat balance of the body in watts per square metre of skin |

Every one of these has a headless check program that plays it forward and checks the numbers (see
[[Headless Checks|Headless-Checks]]); most also check that the same input gives the same result.

## Real-physics rule

Anything that moves in real life gets near-real physics: clothing, jewellery, flags, hair, loose
panels, debris. When you add something that would move, give it physics, not an animation.
