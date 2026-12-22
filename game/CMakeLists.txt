# The game's code (the world, people, cars, traffic...) as a library, so the
# headless checks in tests/ can run the same simulation without a window.
add_library(RedlineGame STATIC
    src/HumanBody.cpp
    src/HumanBody.h
    # Story: missions from data files, the story's flags, saving and loading
    # Cinematic camera: a virtual operator on a real rig with a real lens
    src/camera/ActionBeats.cpp
    src/camera/ActionBeats.h
    src/camera/CinematicCamera.cpp
    src/camera/CinematicCamera.h
    src/camera/CinematicDriving.cpp
    src/camera/CinematicDriving.h
    src/camera/Shot.h
    src/camera/Trauma.cpp
    src/camera/Trauma.h
    src/story/MissionScript.cpp
    src/story/MissionScript.h
    src/story/Missions.cpp
    src/story/Missions.h
    src/story/MissionView.cpp
    src/story/MissionView.h
    src/story/MissionVoice.cpp
    src/story/MissionVoice.h
    src/story/SaveGame.cpp
    src/story/SaveGame.h
    src/story/StoryState.cpp
    src/story/StoryState.h
    src/Animation.cpp
    src/Animation.h
    # Motion capture and active ragdolls
    # Hand-to-hand fighting
    src/fight/FightPose.cpp
    src/fight/FightPose.h
    src/fight/FightSystem.cpp
    src/fight/FightSystem.h
    src/fight/Styles.cpp
    src/fight/Impact.cpp
    src/fight/Impact.h
    src/fight/Styles.h
    src/fight/FightView.cpp
    src/fight/FightView.h
    src/motion/Activities.cpp
    src/motion/Hands.cpp
    src/motion/Emotes.cpp
    src/motion/Activities.h
    src/motion/Hands.h
    src/motion/Emotes.h
    src/motion/ActiveRagdoll.cpp
    src/motion/ActiveRagdoll.h
    src/motion/ClimbAboard.cpp
    src/motion/ClimbAboard.h
    src/motion/GetUp.cpp
    src/motion/GetUp.h
    src/motion/Motion.cpp
    src/motion/Motion.h
    src/CarAudio.cpp
    src/WorldAudio.cpp
    src/acoustics/SceneAcoustics.cpp
    src/music/MusicDirector.cpp
    src/music/GameMusic.cpp
    src/CarAudio.h
    src/WorldAudio.h
    src/acoustics/SceneAcoustics.h
    src/music/MusicDirector.h
    src/music/GameMusic.h
    src/CarModels.cpp
    src/CarModels.h
    src/Cars.cpp
    src/Cars.h
    src/ChaseCamera.cpp
    src/ChaseCamera.h
    src/CrowdMeshes.cpp
    src/CrowdMeshes.h
    src/CharacterMeshes.cpp
    src/CharacterMeshes.h
    src/Player.cpp
    src/Player.h
    src/Ambient.cpp
    src/AmbientScene.h
    src/AmbientView.cpp
    src/AmbientView.h
    src/Pedestrians.cpp
    src/Pedestrians.h
    src/Props.cpp
    src/Props.h
    src/Random.h
    src/GroundMeshes.cpp
    src/GroundMeshes.h
    src/Island.cpp
    src/IslandShape.cpp
    src/coast/CoastFeatures.cpp
    src/coast/CoastHouses.cpp
    src/Island.h
    src/Landmarks.cpp
    src/buildings/Buildings.cpp
    src/buildings/Buildings.h
    src/buildings/Catalog.cpp
    src/buildings/Catalog.h
    src/buildings/Elevator.cpp
    src/buildings/MarinaPity.cpp
    src/buildings/Collection.cpp
    src/buildings/CollectionView.cpp
    src/buildings/MarinaPity.h
    src/buildings/Collection.h
    src/buildings/CollectionView.h
    src/buildings/Elevator.h
    src/buildings/TowerSystem.cpp
    src/buildings/TowerSystem.h
    src/buildings/TowerView.cpp
    src/buildings/TowerView.h
    src/buildings/WheeliesTower.cpp
    src/buildings/WheeliesTower.h
    src/Landmarks.h
    src/ShyTown.cpp
    src/springfield/Houses.cpp
    src/springfield/Square.cpp
    src/springfield/Square.h
    src/springfield/Houses.h
    src/springfield/HouseSurfaces.cpp
    src/springfield/HouseSurfaces.h
    src/springfield/Springfield.cpp
    src/springfield/Springfield.h
    src/ShyTown.h
    src/Signs.cpp
    src/NeonDemo.cpp
    src/Signs.h
    src/Simulation.cpp
    src/ExcavatorRide.cpp
    src/Simulation.h
    src/Streets.cpp
    src/Streets.h
    src/StreetProps.cpp
    src/StreetProps.h
    src/Surfaces.cpp
    src/Foliage.cpp
    src/Grass.cpp
    src/trees/Impostors.cpp
    src/trees/Impostors.h
    src/trees/Species.cpp
    src/trees/Species.h
    src/trees/TreeSpots.cpp
    src/trees/Rocks.cpp
    src/trees/Coast.cpp
    src/trees/CoastPlants.cpp
    src/trees/Rocks.h
    src/trees/Undergrowth.cpp
    src/trees/Undergrowth.h
    src/trees/TreeSpots.h
    src/trees/TreeField.cpp
    src/trees/TreeField.h
    src/Clutter.cpp
    src/HolidayDecor.cpp
    src/PorchFlags.cpp
    src/PorchFlags.h
    src/HolidayDecor.h
    src/memory/Memory.cpp
    src/memory/Memory.h
    src/memory/Social.cpp
    src/memory/Social.h
    src/memory/Ties.cpp
    src/memory/Ties.h
    src/memory/Revenge.cpp
    src/memory/Revenge.h
    src/investigation/Cases.cpp
    src/investigation/Cases.h
    src/investigation/SceneView.cpp
    src/investigation/SceneView.h
    src/life/Census.cpp
    src/life/Census.h
    src/life/Life.cpp
    src/life/Life.h
    src/life/Names.cpp
    src/life/Names.h
    src/life/Routine.cpp
    src/life/Routine.h
    src/Population.cpp
    src/ScenarioPoints.cpp
    src/ShockingEvents.cpp
    src/Shocks.cpp
    src/Decals.cpp
    src/Rain.cpp
    src/Rain.h
    src/Bench.cpp
    src/LiveStats.cpp
    src/Occluders.cpp
    src/Bench.h
    src/PowerLines.cpp
    src/IndustrialYards.cpp
    src/HairSim.cpp
    src/ClothSim.cpp
    src/FaceSim.cpp
    src/CharacterGrime.cpp
    src/Tattoos.cpp
    src/HumanDetail.cpp
    src/Weather.cpp
    # Kaskaw's weather: regimes, storm cells, lightning, the ground's water.
    src/weather/SunPath.cpp
    src/weather/SunPath.h
    src/weather/Holidays.cpp
    src/weather/Holidays.h
    src/weather/FlagCloth.cpp
    src/weather/FlagCloth.h
    src/weather/CarSnow.cpp
    src/weather/CarSnow.h
    src/weather/Fireworks.cpp
    src/weather/Fireworks.h
    src/weather/FireworksView.cpp
    src/weather/FireworksView.h
    src/weather/WeatherSystem.cpp
    src/weather/CloudSky.cpp
    src/weather/Seasons.cpp
    src/weather/RoadGrip.cpp
    src/weather/IceMesh.cpp
    src/weather/LakeIce.cpp
    src/weather/Breath.cpp
    src/weather/BodyCold.cpp
    src/weather/LakeIceView.cpp
    src/weather/SnowTracks.cpp
    src/weather/SnowTrackView.cpp
    src/weather/WeatherSystem.h
    src/water/BoatDeck.cpp
    src/MeshPack.cpp
    src/water/BoatDeck.h
    src/bikes/BikeAudio.cpp
    src/bikes/BikeAudio.h
    src/bikes/BikeMeshes.cpp
    src/bikes/BikeMeshes.h
    src/bikes/BikeSim.cpp
    src/bikes/Bikes.cpp
    src/bikes/Bikes.h
    src/water/BoatHull.cpp
    src/water/BoatHull.h
    src/water/BoatSpray.cpp
    src/water/BoatSpray.h
    src/water/BoatMeshes.cpp
    src/water/BoatMeshes.h
    src/water/Boats.cpp
    src/water/Boats.h
    src/water/BoatAudio.cpp
    src/water/BoatAudio.h
    src/water/Swimmer.cpp
    src/water/Swimmer.h
    src/water/WaterSystem.cpp
    src/water/WaterSystem.h
    src/water/Wakes.cpp
    src/water/Wakes.h
    src/water/Waves.cpp
    src/water/Waves.h
    src/Surfaces.h
    src/TrafficLights.cpp
    src/TrafficLights.h
    src/Traffic.cpp
    src/Traffic.h
    src/ThirdPersonCamera.cpp
    src/ThirdPersonCamera.h
    src/World.cpp
    src/World.h
    src/WorldMeshes.cpp
    src/WorldMeshes.h
    # The handling file: every car's tuning and tyre curves as text, hot-reloaded.
    src/vehicles/Handling.cpp
    src/vehicles/Handling.h
    src/vehicles/VehicleControls.cpp
    src/vehicles/VehicleControls.h
    src/vehicles/VehicleAudio.cpp
    src/vehicles/VehicleAudio.h
    src/vehicles/VehicleInput.cpp
    src/vehicles/VehicleInput.h
    src/vehicles/Occupants.cpp
    src/vehicles/Occupants.h
    # Soft-body crash damage: node-and-beam car structures, crumpling, loose panels.
    src/vehicles/softbody/NodeBeam.cpp
    src/vehicles/softbody/NodeBeam.h
    src/vehicles/softbody/CarStructure.cpp
    src/vehicles/softbody/CarStructure.h
    src/vehicles/softbody/CrashSystem.cpp
    src/vehicles/softbody/CrashSystem.h
    src/vehicles/softbody/DamageView.cpp
    src/vehicles/softbody/DamageView.h
    src/vehicles/softbody/Skin.h
    src/vehicles/softbody/WorkerPool.cpp
    src/vehicles/softbody/WorkerPool.h
    # The emergency services: police, ambulances, the fire department.
    src/services/DispatchRadio.cpp
    src/services/DispatchRadio.h
    src/services/Places.cpp
    src/services/Places.h
    src/services/RadioEditor.cpp
    src/services/RadioScript.cpp
    src/services/K9.cpp
    src/services/RadioScript.h
    src/services/AirSupport.cpp
    src/services/AirSupport.h
    src/services/HelicopterModel.cpp
    src/services/HelicopterModel.h
    src/services/PursuitTactics.cpp
    src/services/PursuitTactics.h
    src/services/K9.h
    src/services/Services.cpp
    src/services/Services.h
    src/services/TrafficLaw.cpp
    src/services/TrafficLaw.h
    src/services/TrafficStops.cpp
    src/services/TrafficStopView.cpp
    src/services/TrafficStopView.h
    src/services/Stations.cpp
    src/services/Stations.h
    src/services/Wanted.cpp
    src/services/ServiceView.cpp
    src/services/ServiceView.h
    src/services/Wanted.h
    # Weapons and fighting
    src/combat/Combat.cpp
    src/combat/Combat.h
    src/combat/CombatEvents.h
    src/combat/CombatView.cpp
    src/combat/CombatView.h
    src/combat/GunAudio.cpp
    src/combat/GunAudio.h
    src/combat/TargetDummies.cpp
    src/combat/TargetDummies.h
    src/combat/WeaponMeshes.cpp
    src/combat/WeaponMeshes.h
    src/combat/WeaponPose.cpp
    src/combat/WeaponPose.h
    src/combat/Weapons.cpp
    src/combat/Weapons.h
    # Hand-built businesses and homes
    src/places/Furniture.cpp
    src/places/Furniture.h
    src/places/PlaceArt.cpp
    src/places/PlaceArt.h
    src/places/PlaceCatalog.cpp
    src/places/PlaceCatalog.h
    src/places/PlaceDesign.cpp
    src/places/PlaceDesign.h
    src/gear/Entry.cpp
    src/gear/Entry.h
    src/gear/Gear.cpp
    src/gear/Gear.h
    src/gear/Detector.cpp
    src/gear/Detector.h
    src/gear/GearKit.cpp
    src/gear/GearKit.h
    src/gear/GearPose.cpp
    src/gear/GearPose.h
    src/gear/GearProps.cpp
    src/gear/GearProps.h
    src/gear/GearSystem.cpp
    src/gear/GearSystem.h
    src/gear/GearView.cpp
    src/gear/GearView.h
    src/phone/Phone.cpp
    src/phone/Phone.h
    src/phone/PhoneContent.cpp
    src/phone/PhoneContent.h
    src/phone/PhoneProp.cpp
    src/phone/PhoneProp.h
    src/phone/PhoneView.cpp
    src/phone/PhoneView.h
    src/phone/PhoneWorld.cpp
    src/phone/PhoneWorld.h
    src/places/PlaceSystem.cpp
    src/places/PlaceSystem.h
    src/places/PlacesView.cpp
    src/places/PlacesView.h
    # Wounds, blood and gore
    # Destruction: pre-fractured buildings held up by a bond graph, falling pieces, rubble and dust
    src/destruction/BuildingFire.cpp
    src/destruction/BuildingFire.h
    src/destruction/Convex.cpp
    src/destruction/Convex.h
    src/destruction/Structure.cpp
    src/destruction/Blast.cpp
    src/destruction/GlassSystem.cpp
    src/destruction/PropKnocks.cpp
    src/destruction/Spans.cpp
    src/destruction/Craters.cpp
    src/destruction/Facades.cpp
    src/destruction/TowerFire.cpp
    src/destruction/Spans.h
    src/destruction/Craters.h
    src/destruction/GlassView.cpp
    src/destruction/BlastMarks.cpp
    src/destruction/Structure.h
    src/destruction/DestructionSystem.cpp
    src/destruction/DestructionSystem.h
    src/destruction/DestructionView.cpp
    src/destruction/DestructionView.h
    src/fuel/Forecourt.cpp
    src/fuel/Forecourt.h
    src/fuel/FuelSystem.cpp
    src/fuel/FuelSystem.h
    src/fuel/FuelView.cpp
    src/fuel/FuelView.h
    src/fx/ExplosionFx.cpp
    src/fx/ExplosionFx.h
    src/destruction/HeroBake.cpp
    src/destruction/HeroBake.h
    src/destruction/HeroModels.cpp
    src/destruction/HeroModels.h
    src/destruction/HeroSystem.cpp
    src/destruction/HeroSystem.h
    src/destruction/HeroView.cpp
    src/destruction/HeroView.h
    src/construction/Construction.cpp
    src/construction/Construction.h
    src/construction/ConstructionView.cpp
    src/construction/ConstructionView.h
    src/nuclear/Plant.cpp
    src/nuclear/Plant.h
    src/nuclear/Reactor.cpp
    src/nuclear/NuclearView.h
    src/nuclear/NuclearView.cpp
    src/nuclear/Reactor.h
    src/damage/BloodEvents.h
    src/damage/Scene.cpp
    src/damage/Scene.h
    src/damage/WoundPoses.cpp
    src/damage/WoundPoses.h
    src/damage/Wounds.cpp
    src/damage/Wounds.h
    src/gigs/GigApps.cpp
    src/gigs/GigApps.h
    src/gigs/GigBoard.cpp
    src/gigs/GigBoard.h
    src/gigs/GigJobs.cpp
    src/gigs/GigJobs.h
    src/gigs/GigRide.cpp
    src/gigs/GigSession.cpp
    src/gigs/Bounty.cpp
    src/gigs/Repo.cpp
    src/gigs/GigSession.h
    src/gigs/GigRide.h
    src/gore/BodyGore.cpp
    src/gore/BodyGore.h
    src/gore/GoreDemo.cpp
    src/gore/GoreDemo.h
    src/gore/GoreSettings.cpp
    src/gore/GoreSettings.h
    src/gore/GoreView.cpp
    src/gore/GoreView.h
    # Wild country, wildlife and hunting
    src/wild/WildCountry.cpp
    src/wild/WildCountry.h
    src/hunting/Hunting.cpp
    src/hunting/Hunting.h
    src/hunting/HuntingView.cpp
    src/hunting/HuntingView.h
    src/wildlife/AnimalBody.cpp
    src/wildlife/AnimalPack.cpp
    src/wildlife/AnimalBody.h
    src/wildlife/AnimalMeshes.cpp
    src/wildlife/AnimalMeshes.h
    src/wildlife/AnimalRagdoll.cpp
    src/wildlife/AnimalRagdoll.h
    src/wildlife/Critters.cpp
    src/wildlife/Critters.h
    src/wildlife/Species.cpp
    src/wildlife/Species.h
    src/wildlife/Wildlife.cpp
    src/wildlife/Wildlife.h
    # The minimap and the full-screen map
    src/map/MapGeometry.cpp
    src/map/MapGeometry.h
    src/map/MapPainter.cpp
    src/map/MapPainter.h
    src/map/MapPlaceData.cpp
    src/map/MapPlaces.cpp
    src/map/MapPlaces.h
    src/map/MapRoute.cpp
    src/map/MapRoute.h
    src/roads/LandRouter.cpp
    src/roads/LandRouter.h
    src/roads/RoadMeshes.cpp
    src/roads/RoadMeshes.h
    src/roads/RoadNetwork.cpp
    src/roads/RoadNetwork.h
    src/roads/RoadPlan.cpp
    src/map/MapUi.cpp
    src/hud/Hud.cpp
    src/hud/Hud.h
    src/hud/HudLogic.cpp
    src/hud/HudLogic.h
    src/map/MapUi.h
    # Front end: title screen, menus, settings, accessibility, dev menu
    src/ui/Captions.cpp
    src/ui/Captions.h
    src/ui/Controls.cpp
    src/ui/EmoteWheel.cpp
    src/ui/VehicleMenu.cpp
    src/ui/VehicleMenu.h
    src/ui/Controls.h
    src/ui/DevMenu.cpp
    src/ui/DevMenu.h
    src/ui/FrontEnd.cpp
    src/ui/FrontEnd.h
    src/ui/Logo.cpp
    src/ui/Logo.h
    src/ui/MenuAudio.cpp
    src/ui/MenuAudio.h
    src/ui/Settings.cpp
    src/ui/Settings.h
    src/ui/Theme.cpp
    src/ui/Theme.h
    src/ui/TitleScene.cpp
    src/ui/TitleScene.h
    src/ui/Widgets.cpp
    src/ui/Widgets.h
    # The player's body: cores, food, sleep, habits, sickness, injuries, grooming
    src/body/Body.cpp
    src/body/Body.h
    src/body/BodyShops.cpp
    src/body/BodyShops.h
    src/body/BodyView.cpp
    src/body/BodyView.h
    src/body/Consumables.cpp
    src/body/Consumables.h
    # The city's crews: garbage trucks, street sweepers, parking aides, tow trucks, the impound.
    src/city/CityAudio.cpp
    src/city/CityAudio.h
    src/city/CitySchedule.cpp
    src/city/CitySchedule.h
    src/city/CityServices.cpp
    src/city/RoadCrews.cpp
    src/city/LineCrews.cpp
    src/city/ConstructionCrews.cpp
    src/city/Excavators.cpp
    src/city/CoronerCrews.cpp
    src/city/MailCarriers.cpp
    src/city/SchoolBuses.cpp
    src/city/SnowPlows.cpp
    src/city/SnowPlowView.cpp
    src/city/SnowBans.cpp
    src/city/Landscapers.cpp
    src/city/StreetVendors.cpp
    src/city/NewsCrews.cpp
    src/city/NewsView.cpp
    src/city/OpenHydrants.cpp
    src/city/OpenHydrants.h
    src/city/CityServices.h
    src/city/CityView.cpp
    src/city/CityView.h
    # Street dice: craps on the kerb with real thrown dice.
    # Valuables (GemProject): gems, bullion, coins, jewelry, cash, papers; loot physics, the haul
    src/valuables/LootAudio.cpp
    src/valuables/LootAudio.h
    src/valuables/LootPhysics.cpp
    src/valuables/LootPhysics.h
    src/valuables/LootSystem.cpp
    src/valuables/LootSystem.h
    src/valuables/LootView.cpp
    src/valuables/LootView.h
    src/valuables/Valuables.cpp
    src/valuables/Valuables.h
    src/dice/Craps.cpp
    src/dice/Craps.h
    src/dice/DiceAudio.cpp
    src/dice/DiceAudio.h
    src/dice/DicePlayer.cpp
    src/dice/DicePose.cpp
    src/dice/DicePose.h
    src/dice/DiceSim.cpp
    src/dice/DiceSites.cpp
    src/dice/DiceSystem.cpp
    src/dice/DiceSystem.h
    src/dice/DiceTable.h
    src/dice/DiceTrouble.cpp
    src/dice/DiceView.cpp
    src/activities/PoolPhysics.cpp
    src/activities/EightBall.cpp
    src/activities/Pool.cpp
    src/activities/PoolView.cpp
    src/activities/PoolAudio.cpp
    src/activities/Darts.cpp
    src/activities/BarDarts.cpp
    src/activities/Shuffleboard.cpp
    src/activities/BarShuffle.cpp
    src/activities/ShuffleView.cpp
    src/activities/BarDice.cpp
    src/activities/BarDiceView.cpp
    src/activities/Sites.cpp
    src/activities/Cornhole.cpp
    src/activities/BarCornhole.cpp
    src/activities/CornholeView.cpp
    src/activities/Chess.cpp
    src/activities/ParkChess.cpp
    src/activities/ChessView.cpp
    src/activities/MiniGolf.cpp
    src/activities/GolfRound.cpp
    src/activities/GolfView.cpp
    src/activities/Batting.cpp
    src/activities/BattingCage.cpp
    src/activities/Karts.cpp
    src/activities/Raceway.cpp
    src/activities/KartView.cpp
    src/activities/Skate.cpp
    src/activities/SkateSession.cpp
    src/activities/SkateView.cpp
    src/activities/CageView.cpp
    src/activities/DartsView.cpp
    src/dice/DiceView.h
    src/dice/DicePhysics.cpp
    src/dice/DicePhysics.h
    # Random street events: snatches, muggings, carjackings, collapses, breakdowns, foot chases.
    src/encounters/Encounters.cpp
    src/encounters/Encounters.h
    src/encounters/EncounterLines.cpp
    src/encounters/EncounterLines.h
    src/encounters/EncounterSim.cpp
    src/encounters/EncounterUtil.h
    src/encounters/EncountersMore.cpp
    src/encounters/EncounterView.cpp
    src/encounters/EncounterView.h
    src/encounters/EncounterAudio.cpp
    src/encounters/EncounterAudio.h
    # Power: substations, district blackouts, the Blackout Sequence.
    src/power/PowerGrid.cpp
    src/power/PowerGrid.h
    src/power/PowerView.cpp
    src/power/PowerView.h
    src/power/Substations.cpp
    src/power/Substations.h
    src/power/Yard.cpp
    src/power/Yard.h
    # Stealth: detection meters, sneaking, takedowns, hiding.
    src/stealth/Stealth.cpp
    src/stealth/Stealth.h
    src/stealth/StealthPoses.cpp
    src/stealth/StealthPoses.h
    src/stealth/StealthView.cpp
    src/stealth/StealthView.h
    # The time travel game: dates, speed and fuel; the dash, the coils, looking for fuel
    src/timetravel/HoverDrive.cpp
    src/timetravel/HoverDrive.h
    src/timetravel/TimeCarParts.cpp
    src/timetravel/TimeCarParts.h
    src/timetravel/TimeCircuits.cpp
    src/timetravel/TimePanel.cpp
    src/timetravel/TimePanel.h
    src/timetravel/TimeCircuits.h
    src/timetravel/TimeTravelGame.cpp
    src/timetravel/TimeTravelGame.h
)
target_link_libraries(RedlineGame PUBLIC Redline::Engine)
target_include_directories(RedlineGame PUBLIC src)

# Redline Sandbox: a test bed that uses the engine. Walk (or fly) around a generated world.
# main.cpp is the whole program for both games, compiled once.
add_library(RedlineMain OBJECT src/main.cpp src/RedlineMain.h)
target_link_libraries(RedlineMain PUBLIC RedlineGame)
add_executable(RedlineSandbox src/programs/RedlineSandbox.cpp)
target_link_libraries(RedlineSandbox PRIVATE RedlineMain)
# The time travel game: the same engine, city, cars and physics, in any year.
add_executable(RedlineTimeTravel src/programs/RedlineTimeTravel.cpp)
target_link_libraries(RedlineTimeTravel PRIVATE RedlineMain)

foreach(_target RedlineGame RedlineMain RedlineSandbox RedlineTimeTravel)
    if(MSVC)
        target_compile_options(${_target} PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(${_target} PRIVATE -Wall -Wextra)
    endif()
endforeach()

# The handling file is read from the repository while it exists (a build of a
# local clone), so tuning a car there is live and kept by git.
target_compile_definitions(RedlineGame PRIVATE REDLINE_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

# Bakes the hero collapses (destruction/HeroModels.h) into assets/collapses/ (run by hand, results committed).
add_executable(RedlineBakeHeroes ${CMAKE_SOURCE_DIR}/tools/bake/BakeHeroes.cpp)
target_link_libraries(RedlineBakeHeroes PRIVATE RedlineGame)
set_target_properties(RedlineBakeHeroes PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# Compiles every Direct3D 12 shader into bin/cache after each build (Windows
# with DXC), so the first launch reads them instead of compiling. Only shaders
# whose source changed are compiled again; it never fails the build.
if(REDLINE_SHADER_BAKE)
    add_executable(RedlineShaderBake ${CMAKE_SOURCE_DIR}/tools/shaderbake/ShaderBake.cpp)
    target_link_libraries(RedlineShaderBake PRIVATE RedlineEngine)
    set_target_properties(RedlineShaderBake PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    add_dependencies(RedlineSandbox RedlineShaderBake)
    add_custom_command(TARGET RedlineSandbox POST_BUILD
        COMMAND $<TARGET_FILE:RedlineShaderBake>
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
        COMMENT "Baking Direct3D 12 shaders into bin/cache"
        VERBATIM)
endif()

# Wildlife W2: dumps a species' code-built body for tools/wildlife/build_animal.py (Blender).
add_executable(RedlineAnimalGuide ${CMAKE_SOURCE_DIR}/tools/wildlife/AnimalGuide.cpp)
target_link_libraries(RedlineAnimalGuide PRIVATE RedlineGame)
target_include_directories(RedlineAnimalGuide PRIVATE ${CMAKE_SOURCE_DIR}/game/src)
set_target_properties(RedlineAnimalGuide PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
