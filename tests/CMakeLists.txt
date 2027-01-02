# Headless checks (no window needed): build and run RedlinePhysicsChecks.
add_executable(RedlinePhysicsChecks PhysicsChecks.cpp)
target_link_libraries(RedlinePhysicsChecks PRIVATE Redline::Engine)

# Driving tests: every car model on a flat test track (0-100, top speed, brakes, grip, crashes).
add_executable(RedlineDrivingChecks DrivingChecks.cpp ../game/src/OneOffCars.cpp ../game/src/vehicles/DoorCuts.cpp ../game/src/NewSetCars.cpp ../game/src/CarModels.cpp ../game/src/vehicles/WalkInPlan.cpp ../game/src/CarModels.h ../game/src/MeshPack.cpp
    ../game/src/vehicles/Handling.cpp ../game/src/vehicles/Handling.h)
target_link_libraries(RedlineDrivingChecks PRIVATE Redline::Engine)
target_include_directories(RedlineDrivingChecks PRIVATE ${CMAKE_SOURCE_DIR}/game/src) # (vehicles/WalkInPlan.cpp)
target_compile_definitions(RedlineDrivingChecks PRIVATE REDLINE_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

# Traffic and pedestrians on the real island: cars keep to their lanes and stop
# at red lights, people walk and cross, panic spreads, witnesses call the police.
add_executable(RedlineTrafficChecks TrafficChecks.cpp)
target_link_libraries(RedlineTrafficChecks PRIVATE RedlineGame)

# Emergency services: car fire -> fire engine, collapse -> ambulance to hospital,
# shooting -> police and an ambulance staging back, a suspect who gets away.
add_executable(RedlineServicesChecks ServicesChecks.cpp)
target_link_libraries(RedlineServicesChecks PRIVATE RedlineGame)

# Wildlife and hunting in the wild country: animals spawn on land, herds flee,
# a rifle shot kills, skinning makes a pelt, the store buys and sells, and the
# legendary bear turns up by its den.
add_executable(RedlineWildlifeChecks WildlifeChecks.cpp)
target_link_libraries(RedlineWildlifeChecks PRIVATE RedlineGame)

# The minimap and the full map: every place on it, land shapes that match the
# island, GPS routes that stay on the roads, and drawing that stays light.
# The shut schools and the scrapyards: every school has its site, the main school's bus lane is
# clear, the scrapyards hold the old school buses, colleges stay open.
add_executable(RedlineSchoolChecks SchoolChecks.cpp)
target_link_libraries(RedlineSchoolChecks PRIVATE RedlineGame)

add_executable(RedlineMapChecks MapChecks.cpp)
target_link_libraries(RedlineMapChecks PRIVATE RedlineGame)
# The player's body: cores, habits and withdrawal, injuries healing, sickness,
# fitness and weight, the experimental vial, saving.
add_executable(RedlineBodyChecks BodyChecks.cpp)
target_link_libraries(RedlineBodyChecks PRIVATE RedlineGame)

# Animation foundation: the 52-bone skeleton, hand grips, layers and masks,
# additive poses, inertialization and two-bone IK.
add_executable(RedlineAnimChecks AnimChecks.cpp)
target_link_libraries(RedlineAnimChecks PRIVATE RedlineGame)

# Motion capture and active ragdolls: the clips load and loop, locomotion
# blends, and a body shoved, shot or killed staggers, steps, falls and lies right.
add_executable(RedlineMotionChecks MotionChecks.cpp)
target_link_libraries(RedlineMotionChecks PRIVATE RedlineGame)

# Soft-body crash damage: every model into a wall, a lamp post, another car and
# onto its roof; engines, wheels, loose panels, explosions, fuel leaks, cost.
add_executable(RedlineCrashChecks CrashChecks.cpp)
target_link_libraries(RedlineCrashChecks PRIVATE RedlineGame)

# Semis the way a driver uses them: every tractor backed under every standing trailer and driven
# away with it; and no drive either way with the engine off.
add_executable(RedlineCouplingChecks CouplingChecks.cpp)
target_link_libraries(RedlineCouplingChecks PRIVATE RedlineGame)

# The working machines as the player works them: every lever moves what it says, and the tool stops at the
# ground and at a wall instead of going into them.
add_executable(RedlineMachineChecks MachineChecks.cpp)
target_link_libraries(RedlineMachineChecks PRIVATE RedlineGame)

# Stealth and the power grid: substations placed, blackouts and repair crews,
# transformers shot out, the Blackout Sequence, detection meters that fill
# gradually (day vs night, behind, hidden), curious civilians.
add_executable(RedlineStealthChecks StealthChecks.cpp)
target_link_libraries(RedlineStealthChecks PRIVATE RedlineGame)

# Wounds and gore: where bullets land decides what they do, bleeding out,
# severed limbs and crushed heads (by the gore setting), and staged shootings
# on the island (people go down, crawl, stagger off clutching wounds).
add_executable(RedlineGoreChecks GoreChecks.cpp)
target_link_libraries(RedlineGoreChecks PRIVATE RedlineGame)

# The HUD's sums: which way threats are on screen, the edge glow for police
# and callers, damage arrows refreshing and fading, the 3D minimap's buildings.
add_executable(RedlineHudChecks HudChecks.cpp)
target_link_libraries(RedlineHudChecks PRIVATE RedlineGame)

# The hand-built furniture catalogue: parts files, detail levels, doors and
# drawers, solid boxes in a home, and saving pieces by name.
add_executable(RedlineFurnitureChecks FurnitureChecks.cpp)
target_link_libraries(RedlineFurnitureChecks PRIVATE RedlineGame)

# Tries every door, lamp and seat of a furniture folder as a player would.
add_executable(RedlineFurnitureTryout FurnitureTryout.cpp)
target_link_libraries(RedlineFurnitureTryout PRIVATE RedlineGame)

# Hand-to-hand fighting: styles and combos, fight poses, punches landing,
# brawlers hitting back (yellow HUD arrows), disarms, dropped guns going off.
add_executable(RedlineFightChecks FightChecks.cpp)
target_link_libraries(RedlineFightChecks PRIVATE RedlineGame)

# Everyday street life: activity clips, benches, groups, pairs, dogs, workers,
# buskers, arguments that turn into shoves, the hour changing the mix, and
# everyone dropping what they're doing when a shot goes off.
add_executable(RedlineAmbientChecks AmbientChecks.cpp)
target_link_libraries(RedlineAmbientChecks PRIVATE RedlineGame)
# Moving hair: rests still, trails and bounces back, blows downwind, hangs
# heavy when wet, gets messy and settles, never stretches or enters the skull.
add_executable(RedlineHairChecks HairChecks.cpp)
target_link_libraries(RedlineHairChecks PRIVATE RedlineGame)
# Fixes from the first Windows playtest: walking into cars, death and the hospital, panic fading.
add_executable(RedlinePlaytestChecks PlaytestChecks.cpp)
target_link_libraries(RedlinePlaytestChecks PRIVATE RedlineGame)

# Missions and saving: the mission file format, story conditions, every
# mission file's places on the island, the opening mission ("Out") played
# through once per answer to its choice, failing and retrying from a
# checkpoint, and a save written and read back.
add_executable(RedlineMissionChecks MissionChecks.cpp)
target_link_libraries(RedlineMissionChecks PRIVATE RedlineGame)

# Saving and loading (save/): the file format and checksum, every system's
# block, autosave rotation, backups, damaged saves falling back, the
# background writer, old saves still loading, the whole game round-tripping.
add_executable(RedlineSaveChecks SaveChecks.cpp)
target_link_libraries(RedlineSaveChecks PRIVATE RedlineGame)
target_compile_definitions(RedlineSaveChecks PRIVATE REDLINE_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

# How the picture is developed: the filmic curve matches the old look by
# default, time-of-day grades stay sane, weather greys/cools/warms the grade.
add_executable(RedlineLookChecks LookChecks.cpp)
target_link_libraries(RedlineLookChecks PRIVATE RedlineGame)

# Police traffic stops: Kaskaw's traffic law and fines, the record ramping the
# wanted level, the driving watch on real streets, and stops in the simulation
# (pull over for a warning or ticket, flee for stars, felony stop -> booked).
add_executable(RedlineTrafficStopChecks TrafficStopChecks.cpp)
target_link_libraries(RedlineTrafficStopChecks PRIVATE RedlineGame)

# Ending a chase: the geometry of the PIT, spike strips and roadblocks, then
# the real thing downtown (spun round, tyres going down, a block set ahead of
# the suspect by cars that drove there, and boxed in and pulled out of the car).
add_executable(RedlinePursuitChecks PursuitChecks.cpp)
target_link_libraries(RedlinePursuitChecks PRIVATE RedlineGame)

# Recorded sound: every recording the game names loads, engines cover the rev
# range, the demos render cleanly, and no Voice in the code synthesises sound.
add_executable(RedlineSoundChecks SoundChecks.cpp)
target_link_libraries(RedlineSoundChecks PRIVATE RedlineGame)
target_compile_definitions(RedlineSoundChecks PRIVATE REDLINE_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
# City services: the garbage and sweeping calendar, block faces, a garbage
# truck emptying a block's carts, a sweeper, a parking aide's ticket, a tow,
# and your own car towed to the auto pound and bought back.
add_executable(RedlineCityServicesChecks CityServicesChecks.cpp)
target_link_libraries(RedlineCityServicesChecks PRIVATE RedlineGame)
# Street vendors: hours and weather, a paletero's walk, an elotero's corner with customers and
# you buying (E, N), the tamale man's cooler, hot dog and StreetWiser corners, the ice cream truck.
add_executable(RedlineStreetVendorChecks StreetVendorChecks.cpp)
add_executable(RedlineNewsCrewChecks NewsCrewChecks.cpp)
target_link_libraries(RedlineNewsCrewChecks PRIVATE RedlineGame)
target_link_libraries(RedlineStreetVendorChecks PRIVATE RedlineGame)

# Breakable buildings: Voronoi cuts that fill their pieces, houses and walk-ups
# that stand on their own, hold when one wall goes and fall when the ground
# floor does; blasts, demolition, the 200-body budget, rubble, saved ruins.
add_executable(RedlineDestructionChecks DestructionChecks.cpp)
target_link_libraries(RedlineDestructionChecks PRIVATE RedlineGame)

# The cinematic camera: lenses, the operator's springs at any frame rate,
# cuts and blends, the 180-degree line, riding on fast cars, walls, `shot` steps.
add_executable(RedlineCameraChecks CameraChecks.cpp)
target_link_libraries(RedlineCameraChecks PRIVATE RedlineGame)

# Kaskaw's road network: every planned expressway, tollway and highway built
# with curves and grades its design speed allows, trenches and bridges where
# they belong, the named interchanges, and the city's street hierarchy and alleys.
add_executable(RedlineRoadChecks RoadChecks.cpp)
target_link_libraries(RedlineRoadChecks PRIVATE RedlineGame)

# Kaskaw's weather: the same seed gives the same weather, a month of July
# rains believably, storms live and die with lightning and gust fronts,
# squall lines cross the island, lake effect lies downwind, the ground soaks
# and dries, the rain-visibility and road-film physics, saving.
add_executable(RedlineWeatherChecks WeatherChecks.cpp)
target_link_libraries(RedlineWeatherChecks PRIVATE RedlineGame)
add_executable(RedlineStormDamageChecks StormDamageChecks.cpp)
target_link_libraries(RedlineStormDamageChecks PRIVATE RedlineGame)
add_executable(RedlineTornadoChecks TornadoChecks.cpp)
target_link_libraries(RedlineTornadoChecks PRIVATE RedlineGame)
add_executable(RedlineLightningChecks LightningChecks.cpp)
target_link_libraries(RedlineLightningChecks PRIVATE RedlineGame)
add_executable(RedlineHailChecks HailChecks.cpp)
target_link_libraries(RedlineHailChecks PRIVATE RedlineGame)
# Storm damage SD4: flash floods (the water grid, drains, pumps, sewers; cars, wading).
add_executable(RedlineFloodChecks FloodChecks.cpp)
target_link_libraries(RedlineFloodChecks PRIVATE RedlineGame)
# Volumetric clouds C1: the noise, the density, light through cloud, the
# game's weather map and the gameplay questions (in cloud, sight, visibility).
add_executable(RedlineCloudChecks CloudChecks.cpp)
target_link_libraries(RedlineCloudChecks PRIVATE RedlineGame)
add_executable(RedlineWinterChecks WinterChecks.cpp)
target_link_libraries(RedlineWinterChecks PRIVATE RedlineGame)
# Winter S5: ice on the lake, the harbours and the river (growth, loads,
# waves, boats, the mesh, grip; walking out, falling through, climbing out).
add_executable(RedlineIceChecks IceChecks.cpp)
target_link_libraries(RedlineIceChecks PRIVATE RedlineGame)

# Sentinel Tower: lift motion limits, the tower's layout, riding the Skydeck
# express 400 m up, stepping out onto the Ledge's glass, skipping a ride.
add_executable(RedlineTowerChecks TowerChecks.cpp)
target_link_libraries(RedlineTowerChecks PRIVATE RedlineGame)

# Kaskaw's water (water milestone 1): the wind-wave growth law, the sea state
# the waves hold, the height solve and the shaders' copy of the wave formula,
# crests that never loop, sheltered rivers and shores, gales that build over
# minutes, determinism, Lake Kaskaw in a west wind.
add_executable(RedlineWaterChecks WaterChecks.cpp)
target_link_libraries(RedlineWaterChecks PRIVATE RedlineGame)

# Boats (water milestone 2): floats at its draft, rights itself, planes at a
# real centre console's speed and trim, turns and banks the right way, backs
# up, rides a gale, slams, drifts, holds to dock lines and anchor, determinism.
add_executable(RedlineBoatChecks BoatChecks.cpp)
target_link_libraries(RedlineBoatChecks PRIVATE RedlineGame)

# Bikes (fleet F1): bicycles balance their turns, pedal to real speeds,
# brake, stoppie, fall over without a rider and throw the rider in a crash.
add_executable(RedlineBikeChecks BikeChecks.cpp)
target_link_libraries(RedlineBikeChecks PRIVATE RedlineGame)

# Aircraft (fleet A1): the Solstice airliner parks, taxis, takes off inside
# a 3.25 km runway, holds cruise hands off, rolls, yaws and stalls like a 747.
add_executable(RedlineAircraftChecks AircraftChecks.cpp)
target_link_libraries(RedlineAircraftChecks PRIVATE RedlineGame)

# Character packs built in Blender (tools/characters): Teo's pack loads with
# its own shape and skin maps on the shared skeleton.
add_executable(RedlineCharacterChecks CharacterChecks.cpp)
target_link_libraries(RedlineCharacterChecks PRIVATE RedlineGame)

# Street dice: the rules and the money, the odds of thrown dice over thousands of
# real throws (fair and loaded), finding a spot, a whole game joined, shot and
# left, and games going bad: sore losers, robbers, the police, caught cheats.
add_executable(RedlineDiceChecks DiceChecks.cpp)
target_link_libraries(RedlineDiceChecks PRIVATE RedlineGame)
# Valuables (GemProject): the catalogue of gems and loot at real sizes and masses, the
# loot physics (bars, coins, stones, notes that flutter, chains that drape), the haul.
add_executable(RedlineValuablesChecks ValuablesChecks.cpp)
target_link_libraries(RedlineValuablesChecks PRIVATE RedlineGame)
# The State of Kaskaw's shape: the coast, the keys, barrier islands and lake islands.
add_executable(RedlineIslandChecks IslandChecks.cpp)
target_link_libraries(RedlineIslandChecks PRIVATE RedlineGame)

# Kaskaw's trees: the woods come out the same every time, stay off roads,
# water, beaches, cliffs and trails, conifers up the mountains, and the tree
# library's levels of detail get lighter and hand over without gaps.
add_executable(RedlineTreeChecks TreeChecks.cpp)
target_link_libraries(RedlineTreeChecks PRIVATE RedlineGame)
# Teo's phone: calls in and out, texts, missed calls, busy and silent, 911
# sending real units (and tracing false calls), the phone-at-the-wheel ticket,
# the keys while it's up, saving, and its real recorded sounds.
add_executable(RedlinePhoneChecks PhoneChecks.cpp)
target_link_libraries(RedlinePhoneChecks PRIVATE RedlineGame)

# Graphics presets and the minimum card (ui/Settings): which preset a first launch picks for a GTX 1060,
# a 6 GB RTX card, an RTX 5060 Ti; what Low turns off; Ultra unchanged.
add_executable(RedlinePresetChecks PresetChecks.cpp)
target_link_libraries(RedlinePresetChecks PRIVATE RedlineGame)

# Generated interiors (interiors/): every Interior-tier building in Shy Town
# gets a floor plan that passes the building rules (stairs, doors, a window in
# every habitable room, every room reachable, flats complete), its windows line
# up with the facade, the geometry builds, and the block census adds up.
add_executable(RedlineInteriorChecks InteriorChecks.cpp)
target_link_libraries(RedlineInteriorChecks PRIVATE RedlineGame)

# The living city (life/): the census of residents and jobs, day plans that
# follow the hour-by-hour working day, weekends, nights out to closing time,
# game days, beaches by season, crowds by block and hour, and the people on
# the street being residents with homes, names and somewhere to be.
add_executable(RedlineLifeChecks LifeChecks.cpp)
target_link_libraries(RedlineLifeChecks PRIVATE RedlineGame)

# What the residents remember of Teo (living city L3): forgetting, meetings, deeds,
# outfits, the save lines, and people in the street who know him reacting.
add_executable(RedlineMemoryChecks MemoryChecks.cpp)
target_link_libraries(RedlineMemoryChecks PRIVATE RedlineGame)

# Kin, friends and revenge (living city L7): ties, word of a killing, resolve and stages,
# the revenge director, saves, memorials and vigils, avengers in the street, refused service.
add_executable(RedlineRevengeChecks RevengeChecks.cpp)
target_link_libraries(RedlineRevengeChecks PRIVATE RedlineGame)

# Residents' own feuds (living city L13): who's at odds with whom from the census ties, heat,
# words or blows, cooling off and making up, saves, and feuds coming out in the street.
add_executable(RedlineFeudChecks FeudChecks.cpp)
target_link_libraries(RedlineFeudChecks PRIVATE RedlineGame)

# Lives that move on (living city L12): the city's turnover, the dead staying dead, funerals,
# leaving town, quitting, the neighbourhood news, saves, and a funeral in the street.
add_executable(RedlineLifeChangesChecks LifeChangesChecks.cpp)
target_link_libraries(RedlineLifeChangesChecks PRIVATE RedlineGame)

# Detectives working his crimes afterwards (living city L5): case files, evidence,
# heat, sketches, names, warrants, sightings, linked guns, saves, and a street shooting.
add_executable(RedlineInvestigationChecks InvestigationChecks.cpp)
target_link_libraries(RedlineInvestigationChecks PRIVATE RedlineGame)

# Virtual geometry G1: clusters keep every triangle, culling never drops a
# visible one (frustum, facing away, behind occluders), draw ranges stay few,
# and a real downtown chunk: cluster count, build time, what a street camera skips.
add_executable(RedlineClusterChecks ClusterChecks.cpp)
target_link_libraries(RedlineClusterChecks PRIVATE RedlineGame)

# Neon signs: lettering, tube meshes, line lights, flicker sums, chunk removal.
add_executable(RedlineNeonChecks NeonChecks.cpp)
target_link_libraries(RedlineNeonChecks PRIVATE RedlineGame)

# How sound travels (audio A1): ISO 9613-1 air absorption against the standard's
# table, Doppler, direction in the head, the Brown-Duda head model, speakers
# darker behind, walls that block and corners that obstruct, the city far off.
add_executable(RedlineAcousticsChecks AcousticsChecks.cpp)
target_link_libraries(RedlineAcousticsChecks PRIVATE RedlineGame)

# The adaptive score (audio A4/A5): the director, the cue, the player's timing, ducking.
add_executable(RedlineMusicChecks MusicChecks.cpp)
target_link_libraries(RedlineMusicChecks PRIVATE RedlineGame)

# The vehicle controls (VC1): signals that self-cancel and blink at the legal
# rate, auto headlights, the starter, leaving it running, windows, trunk and
# roof rules, the menu's tiles for each kind of car, keys, the switch sounds.
add_executable(RedlineVehicleControlsChecks VehicleControlsChecks.cpp)
target_link_libraries(RedlineVehicleControlsChecks PRIVATE RedlineGame)
# The radio stations (radio R1): the format clock (IDs, ad breaks, no repeats,
# DJ links before the post), streaming from disk, the car radio, the parked
# car still playing, shop radios in 3D, the DJ ducking the record, and every
# shipped station file present and licensed.
add_executable(RedlineRadioChecks RadioChecks.cpp)
target_link_libraries(RedlineRadioChecks PRIVATE RedlineGame)

# Gig apps (DoorDosh, ParcelRun, RideLine): demand by hour, pay (base, peak,
# surge, tips), offers that ping and run out, stars and tips from how a run
# went, streaks and challenges, the low-rating pause, ride smoothness, saving.
add_executable(RedlineGigChecks GigChecks.cpp)
target_link_libraries(RedlineGigChecks PRIVATE RedlineGame)

# Winter S6: breath, winter dress and Teo's body in the cold.
add_executable(RedlineColdChecks ColdChecks.cpp)
target_link_libraries(RedlineColdChecks PRIVATE RedlineGame)

# Bar games (gigs J7): the pool table's physics against real billiards numbers, eight-ball's rules,
# the computer players.
add_executable(RedlinePoolChecks PoolChecks.cpp)
target_link_libraries(RedlinePoolChecks PRIVATE RedlineGame)

# Excavators anyone can drive: climbing in and out, the arm's speeds and chain, slewing,
# digging and dumping, the tracks, the pose kept after leaving.
add_executable(RedlineExcavatorChecks ExcavatorChecks.cpp)
target_link_libraries(RedlineExcavatorChecks PRIVATE RedlineGame)

# Teo's equipment: the catalogue, the kit and its saves, binoculars ranging and
# tagging, the camera, the flashlight's strobe, the lighter, first aid, worn
# things, every hold's grip, and the Blender kit's meshes.
add_executable(RedlineGearChecks GearChecks.cpp)
target_link_libraries(RedlineGearChecks PRIVATE RedlineGame)

# Hitch-free streaming (perf Q1): the range allocator behind the geometry heaps,
# the video memory budget, copies that haven't landed never drawn, the chunk
# cache, the detailed reach under pressure, speed-aware prefetch.
add_executable(RedlineStreamingChecks StreamingChecks.cpp)
target_link_libraries(RedlineStreamingChecks PRIVATE RedlineEngine)

# How finely meshes use their texture sets (layerDensities: the input of texture streaming).
add_executable(RedlineTextureUseChecks TextureUseChecks.cpp)
target_link_libraries(RedlineTextureUseChecks PRIVATE RedlineEngine)

# The --cruise test driver (game/src/RoadCruise.h): keeps to the streets at speed, turns, doesn't wreck the car.
add_executable(RedlineRoadCruiseChecks RoadCruiseChecks.cpp)
target_link_libraries(RedlineRoadCruiseChecks PRIVATE RedlineGame)

# The vehicles' share of video memory (game/src/VehicleMemory.h): oldest unused first, nothing in use, the card's
# own budget lowering it.
add_executable(RedlineVehicleMemoryChecks VehicleMemoryChecks.cpp)
target_link_libraries(RedlineVehicleMemoryChecks PRIVATE RedlineGame)

# The engine's worker threads (redline/Parallel.h): parallelFor and TaskGroup.
add_executable(RedlineParallelChecks ParallelChecks.cpp)
target_link_libraries(RedlineParallelChecks PRIVATE RedlineEngine)

# CPU budgets per game system (perf round 2): busy scenes run headless, each
# system's time per step held to tools/perf/sim_budget.json.
add_executable(RedlineSimBudgetChecks SimBudgetChecks.cpp)
target_link_libraries(RedlineSimBudgetChecks PRIVATE RedlineGame)

# Streaming request lists (research doc "How Rockstar cuts across the map
# instantly"): what a camera needs, far chunks loaded ahead by deadline, the
# .srl file, recording, playing a montage of cross-map cuts, drift.
add_executable(RedlineStreamRequestChecks StreamRequestChecks.cpp)
target_link_libraries(RedlineStreamRequestChecks PRIVATE RedlineEngine)

# The title montage on the real island: shots all over Kaskaw, cameras above
# the ground, and every cut landing with its place loaded (stand-in builder as
# slow as the real one), its streaming request list stable.
add_executable(RedlineTitleMontageChecks TitleMontageChecks.cpp)
target_link_libraries(RedlineTitleMontageChecks PRIVATE RedlineGame)
# Random street events: every line has its voice slot and the recording script
# lists them; the director's timing and odds; and each of the six events (purse
# snatch, mugging, carjacking, collapse, breakdown, foot chase) played to the
# helping end and the darker one, with the money and police reports; saving.
add_executable(RedlineEncounterChecks EncounterChecks.cpp)
target_link_libraries(RedlineEncounterChecks PRIVATE RedlineGame)

# The time travel game: dates, fuel, the coils, the city of a year, and a car
# that comes out on the road at speed in 1955 and back again.
add_executable(RedlineTimeTravelChecks TimeTravelChecks.cpp)
target_link_libraries(RedlineTimeTravelChecks PRIVATE RedlineGame)
# The right things for the year: 1955 takes the car in the air for a flying saucer, points, runs and
# faints, with no phone in anybody's hand and no 2026 money in the till; today they film it.
add_executable(RedlineEraChecks EraChecks.cpp)
target_link_libraries(RedlineEraChecks PRIVATE RedlineGame)

# What he changes in the past: the record of it, the town of every later year, and the newspaper that reports it.
add_executable(RedlinePastChecks PastChecks.cpp)
target_link_libraries(RedlinePastChecks PRIVATE RedlineGame)

# The clothes of the past: both wardrobes load sound, and everyone in 1955 is
# dressed from them for the weather, while today's crowd stays as it was.
add_executable(RedlinePeriodClothesChecks PeriodClothesChecks.cpp)
target_link_libraries(RedlinePeriodClothesChecks PRIVATE RedlineGame)

# Springfield's shops of the past and their neon: who is open in which year,
# and where the signs hang.
add_executable(RedlineShopSignsChecks ShopSignsChecks.cpp)
target_link_libraries(RedlineShopSignsChecks PRIVATE RedlineGame)

# Real light fixtures (Unreal 5.9 study U6): blackbody/sodium/mercury colours,
# white balance, lumens against measured street lighting, dying sodium cycle.
add_executable(RedlinePhotometryChecks PhotometryChecks.cpp)
target_link_libraries(RedlinePhotometryChecks PRIVATE RedlineEngine)

# The island's night sky glow grid (for the clouds): lamps by fixture + windows.
add_executable(RedlineCityGlowChecks CityGlowChecks.cpp)
target_link_libraries(RedlineCityGlowChecks PRIVATE RedlineGame)

# Every vehicle has a class (CarDesign::vehicleClass): the dev menu's SPAWN lists are sorted by it.
add_executable(RedlineVehicleClassChecks VehicleClassChecks.cpp ../game/src/OneOffCars.cpp ../game/src/vehicles/DoorCuts.cpp ../game/src/NewSetCars.cpp ../game/src/CarModels.cpp ../game/src/vehicles/WalkInPlan.cpp ../game/src/MeshPack.cpp
    ../game/src/vehicles/Handling.cpp)
target_link_libraries(RedlineVehicleClassChecks PRIVATE Redline::Engine)
target_include_directories(RedlineVehicleClassChecks PRIVATE ${CMAKE_SOURCE_DIR}/game/src) # (vehicles/WalkInPlan.cpp)
target_compile_definitions(RedlineVehicleClassChecks PRIVATE REDLINE_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

# The vehicle showroom (dev test hall off the map): a place for every vehicle, all standing on its floor.
add_executable(RedlineShowroomChecks ShowroomChecks.cpp)
target_link_libraries(RedlineShowroomChecks PRIVATE RedlineGame)

# Not a check: writes every vehicle in the game as JSON for the wiki's vehicle catalogue (tools/wiki/build_wiki.py).
# The Linux CI job runs it on main and passes the file to the Wiki workflow.
add_executable(RedlineVehicleList VehicleList.cpp)
target_link_libraries(RedlineVehicleList PRIVATE RedlineGame)

# Getting into a car and out of it (CarBoarding.cpp): the door, the duck and sit, no driving
# until he's in, out on his feet beside it; a car, a pickup, a semi tractor.
add_executable(RedlineBoardingChecks BoardingChecks.cpp)
target_link_libraries(RedlineBoardingChecks PRIVATE RedlineGame)

# How cleanly Teo moves on foot: foot skate, pops, hip jerk (MovementChecks.cpp).
add_executable(RedlineMovementChecks MovementChecks.cpp)
target_link_libraries(RedlineMovementChecks PRIVATE RedlineGame)

# Walking about inside the RVs, the coaches and the double-decker (vehicles/WalkIn.h, assets/walk-in/).
add_executable(RedlineWalkInChecks WalkInChecks.cpp)
target_link_libraries(RedlineWalkInChecks PRIVATE RedlineGame)
# Every handed-over car's doors, hood and trunk come away clean from its light body (DoorCuts.h): nothing of the
# fender, sill or seats carried with them, a hinge on the panel's edge.
add_executable(RedlineDoorChecks DoorChecks.cpp)
target_link_libraries(RedlineDoorChecks PRIVATE RedlineGame)

# vvslov's street props (props/StreetKit, fetched from Redline-Environment-Props by cmake/PropPacks.cmake):
# every piece reads with three lighter levels and shared textures, the streets get them new and worn, lamps
# light from their heads, the solid ones keep boxes. Without the files: every prop keeps its older model.
add_executable(RedlineStreetPropChecks StreetPropChecks.cpp)
target_link_libraries(RedlineStreetPropChecks PRIVATE RedlineGame)
