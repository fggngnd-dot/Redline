# Game systems

The game is one fixed-rate simulation (`game/src/Simulation.cpp`) that owns every system. Each system
lives in its own folder under `game/src/`, keeps its rules separate from its drawing (a `*System` or
plain class for the simulation, a `*View` for what you see and hear), saves itself through the save
game, and has a headless check program in `tests/`.

Sizes and every header's own description are on the [[Source Map|Source-Map]]; the checks are listed
on [[Headless Checks|Headless-Checks]].

## The world and the city

| Folder | What it is | Page |
| --- | --- | --- |
| `World`, `Island`, `IslandShape`, `ShyTown`, `WorldMeshes`, `GroundMeshes`, `Landmarks` (top level) | The island, Shy Town's districts and blocks, and the geometry of each chunk | [[The World|The-World]] |
| `roads/` | Expressways and highways routed over the land, ramps and interchanges | [[The World|The-World]] |
| `coast/`, `wild/`, `trees/` | Sea cliffs, arches and keys; the wild country; trees, undergrowth, rocks, coast plants and impostors far off | [[The World|The-World]], [[Water and Wildlife|Water-and-Wildlife]] |
| `buildings/`, `places/` | Buildings with walkable floors and lifts; hand-built places to enter, rob or buy, with furniture | [[The World|The-World]] |
| `power/`, `nuclear/` | Substations and blackouts; Kaskaw Point and its reactor | [[The World|The-World]], [[Destruction]] |
| `city/` | City crews: garbage, sweepers, parking tickets, tows and the impound, potholes, line trucks, open hydrants | [[People and the Living City|People-and-the-Living-City]] |
| `Traffic`, `TrafficLights`, `Streets`, `Pedestrians`, `Population`, `Ambient`, `ShockingEvents`, `ScenarioPoints` | Traffic, people on the street and what they do and react to | [[People and the Living City|People-and-the-Living-City]] |
| `life/`, `memory/` | Residents with homes, jobs and routines; what people remember about Teo and how word gets round | [[People and the Living City|People-and-the-Living-City]] |
| `weather/`, `Weather`, `Rain`, `fx/` | Weather, seasons, snow and ice, holidays, fireworks, the sun's path, explosions | [[Weather and Seasons|Weather-and-Seasons]] |

## Crime, combat and the law

| Folder | What it is | Page |
| --- | --- | --- |
| `combat/` | Weapons, aiming, shooting, what bullets do | [[Police, Crime and Combat|Police-Crime-and-Combat]] |
| `fight/` | Hand-to-hand: martial-art styles, combos, the ground game, disarms | [[Police, Crime and Combat|Police-Crime-and-Combat]] |
| `damage/`, `gore/` | The wound model and how blood and wounds are drawn (with a gore setting) | [[Police, Crime and Combat|Police-Crime-and-Combat]] |
| `services/` | Police, ambulances, fire, dispatch, the wanted level, K9, Air One, traffic stops, pursuit tactics, the radio | [[Police, Crime and Combat|Police-Crime-and-Combat]] |
| `stealth/` | Detection meters, sneaking, takedowns, cameras | [[Police, Crime and Combat|Police-Crime-and-Combat]] |
| `investigation/` | Detectives' case files and crime scenes after the fact | [[Police, Crime and Combat|Police-Crime-and-Combat]] |
| `destruction/`, `construction/` | Buildings, glass, bridges and the El breaking and burning; wrecked sites being rebuilt | [[Destruction]] |
| `valuables/`, `fuel/` | Loot that spills and scatters; gas stations, fuel and forecourt fires | [[Destruction]], [[Teo's Life|Teos-Life]] |

## Vehicles, water and animals

| Folder | What it is | Page |
| --- | --- | --- |
| `CarModels`, `Cars`, `CarAudio`, `ChaseCamera`, `vehicles/`, `vehicles/softbody/` | Car models built in code, handling file, driving, in-car controls, soft-body crashes | [[Vehicles]] |
| `bikes/` | Bicycles, share bikes, scooters and motorbikes | [[Vehicles]] |
| `water/` | Waves, boats, wakes, spray, swimming | [[Water and Wildlife|Water-and-Wildlife]] |
| `wildlife/`, `hunting/` | Animals, birds, snakes, packs, hunting and pelts | [[Water and Wildlife|Water-and-Wildlife]] |

## Teo

| Folder | What it is | Page |
| --- | --- | --- |
| `Player`, `ThirdPersonCamera`, `Animation`, `motion/`, `camera/` | Moving on foot, ragdolls, the cameras | [[Animation and Characters|Animation-and-Characters]] |
| `HumanBody`, `HumanDetail`, `CharacterMeshes`, `CrowdMeshes`, `HairSim`, `ClothSim`, `FaceSim`, `Tattoos`, `CharacterGrime` | Bodies, faces, hair, clothes, tattoos and dirt | [[Animation and Characters|Animation-and-Characters]] |
| `body/` | Food, sleep, habits, fitness, injuries, sickness, stress | [[Teo's Life|Teos-Life]] |
| `phone/` | The Plumm Ego: calls, texts, 911, camera, photos | [[Teo's Life|Teos-Life]] |
| `gear/` | Binoculars, flashlight, masks, break-in tools, the metal detector | [[Teo's Life|Teos-Life]] |
| `hud/`, `map/`, `ui/` | The HUD, the minimap and full map, menus, settings, the dev menu, captions | [[Teo's Life|Teos-Life]] |

## Things to do

| Folder | What it is | Page |
| --- | --- | --- |
| `story/` | Missions as data files, story state, saving and loading | [[Story, Jobs and Activities|Story-Jobs-and-Activities]] |
| `gigs/` | Gig apps, bounty hunting, repo jobs | [[Story, Jobs and Activities|Story-Jobs-and-Activities]] |
| `encounters/` | Random street events | [[Story, Jobs and Activities|Story-Jobs-and-Activities]] |
| `dice/`, `activities/` | Street dice, pool, darts, bags, shuffleboard, chess, batting cages, mini golf and golf, karts, skating | [[Story, Jobs and Activities|Story-Jobs-and-Activities]] |
| `music/`, `acoustics/` | The adaptive score; how sounds reach you in the world | [[Audio]] |

## Patterns every system follows

- **Rules apart from drawing.** The simulation part has no rendering in it, so a check program can run
  it with no window. The `*View` reads it and draws.
- **Deterministic where it can be.** Same seed, same input, same result, so a check can replay it and
  a bug can be reproduced.
- **Real-world numbers.** Speeds, sizes, prices, timings and physics come from real measurements, and
  the header says where from.
- **Saved.** Anything the player changes is written to the save game and read back.
- **A flag to stage it.** Most systems have command-line flags that set up a scene for screenshots and
  testing (see [[Command-Line Flags|Command-Line-Flags]]) and a dev-menu tab or button.
