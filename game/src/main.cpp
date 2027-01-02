// Redline Sandbox: walk, run and fall over in a streamed open world.
//
// Controls
//   Left click        grab the mouse (then move it to look around)
//   Esc               let go of the mouse
//   V                 switch between on foot and the fly camera
//
// On foot
//   W A S D           move (the camera decides which way is forward)
//   Shift             sprint          Ctrl        walk
//   Space             jump            Mouse wheel camera distance
//   R                 go limp (ragdoll); press again to get up (with a gun in hand: reload)
//   G                 drop a prop in front of you
//   B                 a blast a few metres ahead (knocks props and you flying)
//   F                 get into the nearest car (any parked car will do; one in
//                     traffic: you pull the driver out, and they run for help)
//   X                 put the weapon away / take it out again (people panic at a gun)
//
// Weapons
//   Right mouse       aim over the shoulder     Left mouse  fire / swing / punch
//   R                 reload                    Tab (hold)  weapon wheel: move the mouse, let go
//   1-7, Q / E        pick a weapon / previous / next (E acts instead where a prompt shows)
//   T                 a row of range dummies to practise on
//
// Places (Portly's, 7-Elevated, Union Lake Bank HQ, two homes for sale)
//   P                 go to the next place's front door
//   E                 the action on screen (hold it to empty a till, crack a safe...)
//   Point a gun at a cashier or teller to start a hold-up
//   Furniture mode (in a home you own): N / M browse, Shift + N / M colour, Z / C turn, Enter buy, Backspace sell back, E done
//   Y                 refill ammo
//   Driving: hold the right mouse to aim a pistol or SMG out of the window, left mouse to fire
//
// Driving
//   W / S             accelerate / brake (hold S when stopped to reverse)
//   A / D             steer           Space       handbrake (slides the back out)
//   F                 get out (at speed: jump out and tumble)
//   H                 horn            L           headlights on/off
//   Mouse             look around (swings back behind the car)
//
// Fly camera
//   W A S D           fly forward / left / back / right
//   E or Space        fly up          Q or Ctrl   fly down
//   Shift             fly faster      Mouse wheel change base speed
//   V                 land the player on the ground below the camera
//
// Any time
//   F1                wireframe on/off
//   F2                shadows on/off
//   F3                build a new random world
//   F4                freeze / unfreeze streaming (fly up to see what's loaded)
//   F5                jump to the next town
//   F6                wet streets on/off (rain look, Direct3D 12)
//   F7                next time of day (noon, golden hour, dusk, night)
//   F8                reflections on/off (Direct3D 12)
//   F9                anti-aliasing on/off (Direct3D 12)
//   F10               traffic and people on/off
//   F11               quicksave (Shift+F11 twice: load the quicksave); rebindable as "quicksave"

#include "CarAudio.h"
#include "WorldAudio.h"
#include "music/GameMusic.h"
#include "ui/VehicleMenu.h"
#include "timetravel/Era.h"
#include "timetravel/PeriodClothes.h"
#include "timetravel/TimeCarEgg.h"
#include "PeriodHarbour.h"
#include "showroom/VehicleShowroom.h"
#include "PeriodTraffic.h"
#include "timetravel/TimeTravelGame.h"
#include "RedlineMain.h"
#include "vehicles/VehicleAudio.h"
#include "vehicles/VehicleInput.h"
#include "vehicles/WalkIn.h"
#include "vehicles/Wipers.h"
#include "radio/GameRadio.h"
#include "acoustics/SceneAcoustics.h"
#include "weather/CarSnow.h"
#include "weather/SunPath.h"
#include "weather/WeatherSystem.h"
#include "CarModels.h"
#include "OneOffCars.h"
#include "Cars.h"
#include "CarPacks.h"
#include "VehicleMemory.h"
#include "RoadCruise.h"
#include "ChaseCamera.h"
#include "camera/CameraHandoff.h"
#include "hud/DeathScreen.h"
#include "hud/WeaponGrid.h"
#include "hud/Popups.h"
#include "hud/ScreenMoments.h"
#include "bikes/BikeAudio.h"
#include "bikes/BikeMeshes.h"
#include "bikes/BikePackView.h"
#include "aircraft/AircraftView.h"
#include "water/BoatPackView.h"
#include "water/BoatAudio.h"
#include "aircraft/AircraftAudio.h"
#include "water/BoatMeshes.h"
#include "water/BoatSpray.h"
#include "camera/ActionBeats.h"
#include "camera/CinematicCamera.h"
#include "camera/CinematicDriving.h"
#include "camera/Trauma.h"
#include "CharacterMeshes.h"
#include "AmbientView.h"
#include "CrowdMeshes.h"
#include "ui/LoadingScreen.h"
#include "HumanDetail.h"
#include "Weather.h"
#include "weather/Seasons.h"
#include "weather/LakeIceView.h"
#include "weather/Breath.h"
#include "weather/SnowTrackView.h"
#include "hunting/HuntingView.h"
#include "wild/WildCountry.h"
#include "wildlife/AnimalMeshes.h"
#include "TrafficLights.h"
#include "Decals.h"
#include "destruction/DestructionView.h"
#include "fuel/FuelView.h"
#include "schools/SchoolsView.h"
#include "fx/EffectBudget.h"
#include "fx/FireFlipbooks.h"
#include "fx/ExplosionFx.h"
#include "fx/SmokeColumn.h"
#include "nuclear/NuclearView.h"
#include "construction/ConstructionView.h"
#include "destruction/HeroView.h"
#include "Rain.h"
#include "HumanBody.h"
#include "BodyLod.h"
#include "CpuBody.h"
#include "Props.h"
#include "Simulation.h"
#include "life/Life.h"
#include "memory/Memory.h"
#include "memory/Social.h"
#include "investigation/Cases.h"
#include "memory/Revenge.h"
#include "memory/Feuds.h"
#include "investigation/SceneView.h"
#include "Population.h"
#include "vehicles/Handling.h"
#include "StreetProps.h"
#include "furniture/FurnitureStock.h"
#include "furniture/FurnitureRoom.h"
#include "props/StreetKit.h"
#include "PowerLines.h"
#include "weather/Felled.h"
#include "Surfaces.h"
#include "ThirdPersonCamera.h"
#include "World.h"
#include "roads/RoadNetwork.h"
#include "WorldMeshes.h"
#include "WorldStreaming.h"
#include "redline/StreamRequests.h"
#include "GroundMeshes.h"
#include "Clutter.h"
#include "HolidayDecor.h"
#include "PorchFlags.h"
#include "weather/FireworksView.h"
#include "weather/Holidays.h"
#include "Grass.h"
#include "trees/TreeField.h"
#include "weather/StormDamageView.h"
#include "weather/FloodView.h"
#include "trees/Impostors.h"
#include "trees/Rocks.h"
#include "trees/Undergrowth.h"
#include "ClothSim.h"
#include "FaceSim.h"
#include "VoiceFace.h"
#include "SkinDetail.h"
#include "CharacterGrime.h"
#include "Tattoos.h"
#include "HairSim.h"
#include "motion/Hands.h"
#include "Occluders.h"
#include "Bench.h"
#include "LiveStats.h"
#include "Signs.h"
#include "combat/CombatView.h"
#include "ui/Controls.h"
#include "ui/EmoteWheel.h"
#include "ui/FrontEnd.h"
#include "ui/Settings.h"
#include "wild/WildCountry.h"
#include "wildlife/Species.h"
#include "places/Furniture.h"
#include "interiors/HandBuilt.h"
#include "interiors/Business.h"
#include "interiors/FixtureKit.h"
#include "interiors/Furnish.h"
#include "places/PlaceArt.h"
#include "places/PlaceDesign.h"
#include "places/PlaceSystem.h"
#include "body/BodyShops.h"
#include "body/BodyView.h"
#include "places/PlacesView.h"
#include "buildings/Buildings.h"
#include "buildings/TowerSystem.h"
#include "buildings/TowerView.h"
#include "buildings/Collection.h"
#include "buildings/MarinaGarage.h"
#include "buildings/CollectionView.h"
#include "interiors/IndoorStreaming.h"
#include "interiors/InteriorSystem.h"
#include "interiors/Occupants.h"
#include "interiors/PieceUse.h"
#include "interiors/Wear.h"
#include "interiors/TheLean.h"
#include "power/PowerView.h"
#include "power/Yard.h"
#include "stealth/StealthView.h"
#include "fight/FightView.h"
#include "services/DispatchRadio.h"
#include "springfield/HouseSurfaces.h"
#include "services/Places.h"
#include "services/ServiceView.h"
#include "city/CityAudio.h"
#include "city/CityView.h"
#include "dice/DiceAudio.h"
#include "dice/DiceView.h"
#include "activities/Pool.h"
#include "activities/PoolView.h"
#include "activities/PoolAudio.h"
#include "activities/BarDarts.h"
#include "activities/DartsView.h"
#include "activities/BarShuffle.h"
#include "activities/ShuffleView.h"
#include "activities/BarDice.h"
#include "activities/BarDiceView.h"
#include "activities/BarCornhole.h"
#include "activities/CornholeView.h"
#include "activities/ParkChess.h"
#include "activities/ChessView.h"
#include "activities/GolfRound.h"
#include "activities/GolfView.h"
#include "activities/BattingCage.h"
#include "activities/CageView.h"
#include "activities/KartView.h"
#include "activities/Raceway.h"
#include "activities/SkateSession.h"
#include "activities/SkateView.h"
#include "vehicles/HeavyLoadView.h"
#include "encounters/EncounterAudio.h"
#include "encounters/EncounterLines.h"
#include "encounters/EncounterView.h"
#include "valuables/LootAudio.h"
#include "valuables/LootSystem.h"
#include "valuables/LootView.h"
#include "services/TrafficStopView.h"
#include "vehicles/softbody/DamageView.h"
#include "gore/GoreDemo.h"
#include "gore/GoreSettings.h"
#include "gore/GoreView.h"

#include <redline/Audio.h>
#include <redline/Crash.h>
#include <redline/FlyCamera.h>
#include <redline/Frustum.h>
#include <redline/Profiler.h>
#include <redline/MeshBuilder.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <redline/Graphics.h>
#include <redline/Log.h>
#include <redline/Renderer.h>
#include <redline/TextureUse.h>
#include <redline/Skinning.h>
#include <redline/Window.h>
#include <redline/WorldStreamer.h>
#include <redline/VideoMemoryBudget.h>
#include <redline/ProcessMemory.h>
#include "map/MapFog.h"
#include "map/MapUi.h"
#include "hud/Hud.h"
#include "story/MissionView.h"
#include "story/MissionVoice.h"
#include "phone/Phone.h"
#include "phone/PhoneContent.h"
#include "phone/PhoneProp.h"
#include "phone/PhoneView.h"
#include "gigs/GigSession.h"
#include "gigs/Bounty.h"
#include "gigs/Repo.h"
#include "gear/GearView.h"
#include "phone/PhoneWorld.h"
#include "story/Missions.h"
#include "save/GameSave.h"
#include "save/SaveStore.h"
#include "save/Completion.h"
#include "save/StatsTracker.h"
#include "story/SaveGame.h"
#include "story/StoryState.h"
#include "NeonDemo.h"
#include "springfield/ShopSigns.h"

#include <algorithm>
#include <atomic>
#include <thread>
#include <tuple>
#include <bit>
#include <chrono>
#include <ctime>
#include <future>
#include <cmath>
#include <limits>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <cctype>
#include <cstring>
#include <functional>
#include <exception>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <unordered_map>
#include <unordered_set>

namespace {

// A sample of the police radio, written to a WAV: a robbery call read out in
// full, units answering, a pursuit, and background traffic talking over it,
// all in the game's own words and voices.
bool writeRadioDemo(const std::string& path)
{
    using sandbox::RadioLine;
    using sandbox::RadioVoice;
    using sandbox::Trait;
    sandbox::SuspectDescription d;
    const float t = 10.0f;
    d.set(Trait::Sex, "male", 0.95f, t);
    d.set(Trait::Age, "twenties", 0.8f, t);
    d.set(Trait::Build, "medium build", 0.9f, t);
    d.set(Trait::Height, "5'10\"", 0.8f, t);
    d.set(Trait::Hair, "short dark brown hair", 0.9f, t);
    d.set(Trait::FacialHair, "stubble", 0.7f, t);
    d.set(Trait::Top, "black bomber jacket", 0.95f, t);
    d.set(Trait::Shirt, "white T-shirt", 0.9f, t);
    d.set(Trait::Bottoms, "blue jeans", 0.9f, t);
    d.set(Trait::Shoes, "white sneakers", 0.35f, t);
    d.set(Trait::Carrying, "black duffel bag", 0.95f, t);
    d.set(Trait::Weapon, "handgun", 0.9f, t);
    sandbox::SuspectDescription car = d;
    car.inCar = true;
    car.set(Trait::Vehicle, "Hoshida Serene", 0.9f, t);
    car.set(Trait::VehicleColour, "silver", 0.95f, t);
    car.set(Trait::Plate, "7KX", 0.8f, t);
    car.set(Trait::Heading, "north", 1.0f, t);
    car.set(Trait::Street, "Michigain Avenue|Madcap Street", 1.0f, t);

    auto line = [](RadioVoice v, uint32_t speaker, std::string who, std::string text, bool overlap = false) {
        RadioLine l;
        l.voice = v;
        l.speaker = speaker;
        l.who = std::move(who);
        l.text = std::move(text);
        l.overlap = overlap;
        return l;
    };
    const std::vector<RadioLine> script = {
        line(RadioVoice::Dispatcher, 0, "Dispatch",
             sandbox::radio::crimeCall("silent alarm: armed robbery at Union Lake Bank", "Michigain Avenue and Madcap Street, The Ring", d, t, 3)),
        // One voice on the scanner (vvslov): she retells the units herself.
        line(RadioVoice::Dispatcher, 0, "Dispatch", sandbox::radio::relayed("Squad 12", "Squad 12, show me responding from Shy Town P.D. 1st District.")),
        line(RadioVoice::Dispatcher, 0, "Dispatch", "Unit 41, copy, you're out on a traffic stop, Wacky Drive near Wells Street.", true),
        line(RadioVoice::Dispatcher, 0, "Dispatch",
             sandbox::radio::relayed("Squad 13", "Squad 13, I'm in pursuit of a silver Hoshida Serene, northbound on Michigain Avenue toward Madcap Street. Requesting backup.")),
        line(RadioVoice::Dispatcher, 0, "Dispatch", sandbox::radio::descriptionUpdate(car, t, 5)),
        line(RadioVoice::Dispatcher, 0, "Dispatch",
             sandbox::radio::relayed("Squad 13", "Squad 13, still in pursuit, now westbound on Madcap Street approaching Wells Street, speeds about 60.")),
    };
    sandbox::SpeechEngine engine;
    redline::log::info("Radio demo voice: " + engine.backend());
    const float rate = 22050.0f;
    std::vector<float> mixBuf;
    size_t cursor = 0; // where the main channel is free again
    uint32_t seed = 1;
    for (const RadioLine& l : script) {
        std::vector<float> speech;
        float r = rate;
        if (!engine.speak(l, speech, r))
            speech.assign(size_t(rate * 0.3f), 0.0f);
        if (r != rate) { // resample to the demo's rate
            std::vector<float> res(size_t(double(speech.size()) * rate / r));
            for (size_t i = 0; i < res.size(); ++i) {
                const double x = double(i) * r / rate;
                const size_t k = std::min(size_t(x), speech.size() - 1), k1 = std::min(k + 1, speech.size() - 1);
                const float f = float(x - double(k));
                res[i] = speech[k] * (1.0f - f) + speech[k1] * f;
            }
            speech.swap(res);
        }
        const std::vector<float> tx = sandbox::radioTransmission(speech, rate, seed++, l.voice);
        // Background traffic starts 2 s into whatever's playing; the main channel waits its turn.
        const size_t start = l.overlap ? (cursor > size_t(rate * 4.0f) ? cursor - size_t(rate * 4.0f) : 0) : cursor;
        if (mixBuf.size() < start + tx.size())
            mixBuf.resize(start + tx.size(), 0.0f);
        for (size_t i = 0; i < tx.size(); ++i)
            mixBuf[start + i] += tx[i] * (l.overlap ? 0.45f : 1.0f);
        if (!l.overlap)
            cursor = start + tx.size() + size_t(rate * 0.35f);
    }
    std::vector<float> stereo(mixBuf.size() * 2);
    for (size_t i = 0; i < mixBuf.size(); ++i)
        stereo[i * 2] = stereo[i * 2 + 1] = std::clamp(mixBuf[i], -1.0f, 1.0f);
    return redline::audio::writeWav(path, stereo, int(rate));
}

// Optional command-line flags, handy for screenshots and testing:
//   --camera x y z yaw pitch   start the camera here
//   --fov DEG                  ... with this lens, degrees top to bottom (38 = about 60 across at 16:9)
//   --camera-fov DEG           the --camera view's vertical field of view (default 70), to match a photo's lens
//   --frames N                 quit after N frames
//   --seed N                   world seed
//   --autopilot S              fly straight ahead at S metres per second
//   --opengl / --d3d12         pick the renderer (default: Direct3D 12 on Windows)
//   --require-d3d12            quit with an error if Direct3D 12 can't start (instead of falling back to OpenGL)
//   --screenshot-at N FILE     save frame N (HUD included) as a .bmp (repeat for more frames)
//   (env REDLINE_D3D12_WARP=1 draws with Windows' software renderer: build servers with no graphics card)
//   --time N                   time of day: 0 noon, 1 golden hour, 2 dusk, 3 night
//   --wet                      start with rain-wet streets
//   --drying H                 a heavy shower ended H hours ago: everything drying since (puddles, damp brick, drops on glass)
//   --rain R                   falling rain, 0..1 (wets the streets; ripples in the puddles), whatever the weather
//   --weather NAME             start in this weather: fair, overcast, showery, rainy, thunderstorms,
//                              squall, fog, lake, tropical (screenshots without it: fair, held still)
//   --storm-here               a mature thunderstorm over the player at the start (--supercell-here: a supercell)
//   --weather-speed S          the weather clock runs S x game time (default 8); --weather-freeze holds it still
//   --weather-skip S           run the weather S seconds forward before the first frame
//   --gust X Z SPEED [R]       storm damage: a downburst of SPEED m/s at world X Z (radius R m, default 220) for three minutes
//   --fell-tree FRAME          storm damage: at FRAME the nearest tree to the player comes down (lands at once)
//   --fell-pole FRAME          storm damage: at FRAME the nearest utility pole comes down with its wires (lands at once)
//   --tornado X Z EF [SECS]    a tornado (EF 0-5) touches down at world X Z under a supercell, warned for, lasting SECS
//   --hail MM                  hail of MM mm (19 quarters, 44 golf balls, 70 baseballs) everywhere, whatever the weather
//   --flood [MM]               a flash flood: the sewers this full (ground storage, default 110 mm) under a cloudburst
//   --flood-cut-pumps          ... and the expressway trench pumps lose power
//   --strike X Z [KA]          a lightning flash comes down at world X Z (peak current KA, default rolled): it finds the
//                              tallest thing in reach; with --screenshot-at it strikes the frame before the first shot
//                              (default: as long as its rating's track), moving east-north-east
//   --sirens                   sound the outdoor warning sirens from the start (the monthly test)
//   --month M                  the month the weather plays to, 1..12 (default: the season setting;
//                              screenshots: July)
//   --date MM-DD               a fixed date instead (winter S1), e.g. --date 01-20
//   --snow D                   start with D metres of snow on the ground wherever it is cold enough,
//                              roads plowed and salted (0.05 a dusting, 0.15 a storm, 0.4 a big one)
//   --road-snow MM             then leave MM (water) of packed snow on the roads, unplowed (Snow Command's
//                              plows come for it; 6 is about 2-3 inches)
//   --cold C                   push the temperature C degrees (negative: a cold snap)
//   --ice CM                   CM centimetres of ice on the sheltered lake shore, harbours and river
//                              (tapering out to open water); 0 clears it. Default: whatever a typical
//                              winter has made by the date (none from spring to late autumn)
//   --tracks-demo X Z          lay a sample of tracks in the snow round (X, Z): boots, deer, tyres, a body, birds
//   --sea WIND [FROM]          force the wind over the water (m/s; FROM = compass bearing it blows
//                              from, default 280) and start with the sea it would have built
//   --boat [MODEL]             start at the helm of a boat at the Navel Pier marina (W/S throttle,
//                              A/D wheel, F steps off onto a dock or the shore); --throttle/--steer drive it.
//                              MODEL = 0..11 or part of its name (e.g. tug, taxi, canoe): one not tied up
//                              in the marina waits in open water off the end of the pier
//   --no-boat-traffic          no boats out on the lake round the player
//   --swim                     with --player-at out on the lake: start in the water, swimming
//   --boat-holes N             with --boat: N rifle rounds fired down through its cockpit at the start
//                              (out through the bottom: it takes on water and, given time, sinks)
//   --ray-tracing              ray-traced ambient occlusion (Direct3D 12 + DXR 1.1 card)
//   --no-vrs                   no variable rate shading (Direct3D 12, VRS Tier 2 cards), to compare
//   --shadows N                the Shadows setting for this run only (0 off .. 4), not saved
//   --render-scale S           draw the world at S x the window's pixels (0.5..1), then upscale
//   --police-lights S          brightness of the light bars' wash on the street (1 = normal, 0..3)
//   --reflection-strength S    how strongly glass/water/paint mirror (1 = true to life, 0..2)
//   --grime S / --no-grime     weathering strength on walls and pavement (1 = normal)
//   --grime-look L             Teo soaked, sweaty, dirty or bloodied at once: wet, rain, sweat, dirt, mud, blood, beaten, all
//   --outfit a,b,c             what Teo wears from his pack (tee, jeans, bomber, trainers)
//   --tattoo D S               ink on Teo (repeatable): design D (0-8, body::tattooDesigns), spot S (0-9, body::BodySpot)
//   --novsync                  don't wait for the monitor (shows the real FPS)
//   --fly                      start with the fly camera instead of on foot
//   --view yaw pitch distance  on-foot camera angle (degrees) and distance
//   --walk S                   on foot: keep moving forward (S: 1 walk, 2 jog, 3 sprint)
//   --walk-turn F / --walk-stop F  with --walk and --player-cam: turn right, or let go, at frame F
//   --ragdoll-at N             on foot: go limp at frame N
//   --shove-at N S             shove the person --ped-cam frames, sideways at S m/s worth (active ragdoll)
//   --shoot-ped-at N SEV       shoot the person --ped-cam frames in the chest (SEV 0..1; over 0.55 the legs give out)
//   --shove-player-at N S      shove the player sideways at S m/s worth (stagger, or down)
//   (env REDLINE_FRAME_LOG=1 prints "[frame] N" after each frame is shown: for frame-sequence screenshots)
//   --blast-at N               set off a blast at frame N
//   --charge KG                ...as a high-explosive charge of KG kg TNT (grenade 0.25, rocket 0.7, car bomb 200)
//   --blast-age S              ...its look starts S seconds old (to see its cloud late on without minutes of frames)
//   --noprops                  don't put props around the start
//   --fall H                   start on foot H metres up in the air (tests hard landings)
//   --pause-at N               freeze the simulation at frame N (keeps drawing; for screenshots)
//   --player-cam N D A H [L]   from frame N, frame Teo: camera D m away, A degrees round from his front, H m up,
//                              looking at L m up (default 1.62: his face; screenshots of the character)
//   --hair-strands N           real hairs grown through the player's groom (default 40000; 0 = the groom alone)
//   --say "LINE"               he says a line there is a take of (assets/voice/teo; again for more, one after another)
//   --face MOOD                hold Teo's face in a mood (pain, anger, fear, effort, talk, out; screenshots of C3)
//   --runtime-body             Teo without his Blender-built character pack (the body made at startup)
//   --textures N               texture size in pixels (512, 1024, 2048; 0 = flat colours only)
//   --occupied-car M|time           a car of model M at the kerb by the start with people sitting in it
//   --doors-open F             ... with its doors held open F (0..1); the car show's cars too
//   --show-shot                the car show's cars each take a bullet in the rear bumper (a wreck from then on)
//   --car-dirt F               ... that dirty (0 just washed .. 1 filthy)
//   --car-age N                ... that worn (0 showroom .. 3 rust bucket)
//   --scissor-doors            every car's doors swing up and forward (supercar doors, for a look)
//   --drive M                  start at the wheel of car model M (its number or slug) on the road by the start
//   --engine-on                ... with its engine running and its lights on (stills)
//   --throttle T --steer S     hold the pedal (0..1) and the wheel (-1 left .. 1 right) while driving
//   --texture-use SIZE         log which texture sets come close enough for their top mip (as SIZE px sets) every
//                              30 s, and the list at exit (--texture-use-bias B: the mip bias assumed, default -1;
//                              --texture-use-height H: as if the screen were H pixels tall)
//   --no-texture-streaming     Direct3D 12: keep every texture set's top mip on the card (as REDLINE_NO_TEXTURE_STREAMING=1)
//   --cruise KMH               (with --drive) the car drives itself along the streets at KMH, turning every few
//                              blocks and slowing for turns and cars ahead (fast-drive measurements)
//   --brake-at N               stamp on the brakes from frame N
//   --boost-at N               the dev menu's car boost on, held down from frame N
//   --handbrake-at N           pull the handbrake from frame N for a second
//   --enter-at N[,N...]        press F at frame N (get into the nearest car / out)
//   --fly-at N                 test runs: switch to the fly camera (placed by --camera) at frame N
//   --interior-use NAME        start in the first building used as NAME ("hotel", "office"...), as --interior N
//   --warmup N                 test runs: simulate the first N frames without drawing them
//   --settle S                 test runs: S seconds go by on the street before the fourth frame, with nothing drawn (much
//                              faster than --warmup: only the simulation runs)
//   --bench FILE               benchmark: after the warm-up, time every frame and write a report to FILE
//   --bench-label TEXT         ... naming the scene in the report
//   --bench-flythrough         ... over the dev menu's 40 s fly-through of Shy Town, then quit
//   --no-instancing            one draw call per copy of a mesh (to measure what instancing saves)
//   --no-taa                   FXAA instead of temporal anti-aliasing
//   --no-probe                 reflections show only the sky (no scene probe; to compare)
//   --no-bounce                screen-space bounce light off (to compare its grain)
//   --no-live-stats            don't write bin/logs/live-stats.csv (one line of stats a second while playing)
//   --no-occlusion             don't skip meshes hidden behind buildings (to measure what it saves)
//   --no-clusters              draw every mesh whole: no per-cluster culling (virtual geometry G1; to compare)
//   --no-gpu-culling           Direct3D 12: cull clusters on the CPU (G1) instead of the GPU (G2, two-pass Hi-Z)
//   --no-auto-exposure         fixed exposure per time of day (no eye adaptation)
//   --strong-colours           the punchier tone curve from before, to compare (it clipped strong colours)
//   --no-grade                 the plain filmic curve, no colour grade per time of day/weather (to compare)
//   --motion-blur S            motion blur strength (0 off; default: the setting)
//   --film-look F              film-style highlights 0..1 (0 = the old per-channel tone curve; default: the setting)
//   --pbr-range                PBR range check debug view (implausible base colours painted red/yellow/blue/magenta)
//   --debug-view N             2: red = lit as outdoors, green = indoors, blue = lamps in the light grid's cluster
//                              (Direct3D 12); 3: the ambient occlusion alone (Direct3D 12)
//                              4: the meshes' own normals, 5: the normals the light uses, 6: material colours
//                              (blue paint, yellow bare metal, grey plain, red lamp, cyan car glass)
//   --no-lens                  no lens dirt, colour fringing or ghosts
//   --no-volumetrics           no sun shafts or lamp halos (volumetric light)
//   --dof F A                  depth of field focused at F metres, aperture A (blur pixels at 1080p)
//   --world-detail M           full building detail (modelled windows) within M metres (default: the setting; 450 = before)
//   --cpu-skinning             bend people's bodies on the CPU instead of the GPU (to compare)
//   --no-anim-lod              work out every person's pose every step, however far away
//   --showroom                 line every car model up along the street by the start
//   --furniture-room NAME      the hand-built furniture in a test room: a group, one piece (all its variants), all, or empty
//   --furniture-copies N       ... N of each       --furniture-open T   ... doors and drawers open (0..1)
//   --furniture-view A H Z     ... seen A degrees round from the front, H m up, Z = distance (1 fits it all)
//   --furniture-folder PATH    ... read from this folder instead of assets/furniture
//   --place-room N             stand the camera in a corner of place N's largest room
//   --indoor-key K             how bright rooms settle (default 0.24; the street at noon is 0.4)
//   --furnish A,B:VARIANT      with --place-room: that home holds these catalogue pieces instead of its own
//   --sit-on N                 with --furnish: Teo sits on the Nth piece (0 = the first)
//   --furnish-file PATH        ... lay the home of --place-room out from this file (PlaceSystem::showLayout)
//   --visit                    ... and start as Teo standing in it, instead of a camera
//   --furniture-bench          show and hide the furniture by turns, log what it costs the GPU, then quit
//   --furniture-shoot FOLDER   photograph each piece of --furniture-room from all round, log its GPU time, then quit
//   --hidden                   no window on the screen (for pictures and tests)
//   --one-offs                 a car show: The Collection's one-off cars, parked at an angle
//   --vehicle-showroom [ROW]   start in the vehicle showroom (every vehicle, off the map), at that row if named
//   --teleport-at N X Z        at frame N, the dev menu teleport to X Z (closes the vehicle showroom first)
//   --open-up                  ... with every door, hood and trunk open
//   --city-crew K N            at frame N send a city crew to where you stand: 0 garbage truck, 1 street sweeper,
//                              2 parking aide, 3 tow truck for the nearest parked car, 4 pothole crew, 5 animal control
//                              for the nearest dog left on its own, 6 ComEdy line crew, 7 rat baiter, 8 the nearest building site's crew,
//                              9 the medical examiner for the nearest body, 10 a mail carrier, 11 a school bus,
//                              12 a landscaping crew, 13 a Snow Command plow-spreader, 14-19 a street vendor: paletero,
//                              elotero, tamale man, hot dog cart, StreetWiser seller, Mister Melty ice cream truck (city/CityServices.h)
//                              20 a TV news live truck (at the nearest story, or where you stand), 21 the news helicopter,
//                              22 an excavator parked 9 m ahead, 23 one 4 m ahead that Teo climbs into (then raises the arm)
//   --go X Z                   put the player on foot at X Z (world metres) at frame 2
//   --city-cam F WHO D A H     from frame F, a screenshot camera on the newest city crew: WHO 0 its truck, 1 its
//                              first worker; D metres away, A degrees round from its front, H metres up
//   --crash-demo N [close]     crash test scene by the start: at frame N, cars hit a concrete barrier, each
//                              other (offset head-on) and one rolls (screenshots of the soft-body damage);
//                              `close`: the camera stands 4-5 m from where the first car hits the barrier
//   --aurora A / --clouds C    force the northern lights (0..1) / cloud cover (0 clear .. 1 overcast)
//   --lineup A,B,C [D H]       stand these people looks in a row by the start, camera D m away at H m (screenshots)
//   --emote E FRAME            Teo starts emote E (motion/Emotes.h order) at FRAME
//   --phone FRAME              Teo takes his phone out at FRAME
//   --phone-app NAME           ... and opens home|contacts|911|yapp|thread|settings|camera|selfie|gallery|photo|doordosh|amazoom|lyfted
//   --gig APP                  goes online in a gig app at frame 2 (doordosh|amazoom|lyfted|all); an offer pings soon after
//   --gig-accept N             accepts the offer showing at frame N (the run starts)
//   --bounty-board N           opens Brandt Bail Bonds' board of skip files at frame N (gigs/Bounty.h)
//   --bounty-take N            takes the picked skip file at frame N (the hunt starts)
//   --repo-board N             opens Hook & Crook Recovery's clipboard of repo orders at frame N (gigs/Repo.h)
//   --repo-take N              takes the picked repo order at frame N
//   --tow-demo N               parks a rollback with a car on its deck 9 m ahead of Teo at frame N
//                              (thread: Ma's texts)
//   --phone-shoot FRAME        the phone's camera takes a photo at FRAME (with --phone-app camera or selfie)
//   --phone-then APP FRAME     switch the phone to APP (gallery, photo, camera...) at FRAME, e.g. after --phone-shoot
//   --phone-pose N             the selfie pose (phone::SelfiePose: 0 smile, 1 peace, 2 thumbs up, 3 point, 4 tough, 5 wave)
//   --phone-filter N           the camera filter (phone::photoFilters order)
//   --phone-ring FRAME         Ma calls at FRAME (--phone-answer: he picks up a second later)
//   --phone-911 KIND FRAME     Teo calls 911 at FRAME: 1 police, 2 ambulance, 3 fire
//   --lineup-grips G           the lineup holds its hands up showing grips (person i: grip G + i, anim/Skeleton.h)
//   --wind X Z                 force the wind for everyone's hair (metres per second, east and south)
//   --hidden                   no window on the screen: for automatic pictures and timing
//   --mute                     no sound
//   --audio-demo FILE.wav      write every engine, a tyre slide and a crash to a WAV file, then quit
//   --gun-audio-demo FILE.wav  write every gun, reload and impact sound to a WAV file, then quit
//   --acoustics-demo FILE.wav  write the 3D sound demo (siren passing, steps circling, a shot behind a wall), then quit
//   --acoustics-demo-phones FILE.wav  the same through the headphone head model
//   --pathing-demo FILE.wav    audio A6: round a corner, through a shop door, a helicopter overhead
//   --pathing-demo-phones FILE.wav  the same on headphones (the measured KEMAR head)
//   --music-demo FILE.wav  audio A4/A8: the score following a scripted day (exploring, stealth, a fist fight, car and foot chases, a gunfight, wasted, night and storm exploring)
//   --sound-gaps-demo FILE.wav  audio A3: wet road, spray, flat tyre, roller shutter, vault job, tills, new animals
//   --weapon N                 start holding weapon N (0 fists, 1 knife, 2 bat, 3 pistol, 4 SMG, 5 rifle, 6 shotgun,
//                              7 hunting rifle, 8 bow; the last two are bought at Ironback Outdoor, given here for testing)
//   --aim                      hold the aim button
//   --fire-at N --fire-for M   pull the trigger at frame N, holding it for M frames (default 1)
//   --dummies                  stand a row of range dummies ahead at the start
//   --wheel-at N               open the weapon wheel from frame N (for screenshots)
//   --icon-sheet               every weapon-grid pictogram on one sheet (art check)
//   --grid-at F [SLOT] [TAB]   hold the weapon grid open from frame F, pointing at SLOT (0 handguns, clockwise
//                              to 7 throwables), TAB 1 = ITEMS; gives every weapon and a few pocket items first
//   --vehicle-menu F PAGE TILE the vehicle menu open from frame F on a page (0 radio, 1 vehicle, 2 drive), tile picked
//   --vehicle-command F NAME   work a car switch at frame F (signal_left, hazards, lights, high_beams, windows...; repeat)
//   --orbit A D H              with --fly-at: put the fly camera D m from the player, A degrees round
//                              from straight ahead of them (90 = their left), H m up, looking at them
//   --notraffic / --nopeople   empty streets
//   --no-life                  street people are random strangers, not the city's residents
//   --crime-scene F            at frame F a shooting 2 m ahead of Teo, gone quiet: tape, evidence tents, detectives
//   --memorial F               at frame F a street memorial 2.5 m ahead of Teo (candles, flowers, balloons) and a vigil
//   --funeral F                at frame F a funeral outside the church nearest Teo's block; Teo moved to watch it
//   --feud F                   at frame F the two residents nearest Teo fall out over a parking spot (words); --feud-blows F: it comes to fists
//   --noambient                people only walk (no benches, groups, buskers, phones, dogs...)
//   --loot-demo N              at frame N, a spread of valuables (gems, bullion, coins, jewelry, cash, papers) on the ground
//                              in front of Teo, settling under the loot physics; --loot-demo-kind ID puts down one kind only
//   --dice N M                 at frame N, a dice game at the nearest good spot with Teo beside it; M: 0 just watching,
//                              1 he gets in and plays by himself, 2 a sore loser swings at him, 3 he walks away and gets
//                              jumped, 4 the police scatter it, 5 the same as 1 on a stoop
//   --dice-cam D A H           with --dice: the camera D m from the pit, A degrees round from the street, H m up
//   --encounter KIND N         at frame N, a street event near Teo (purse_snatch, mugging, carjack, collapse,
//                              breakdown, foot_chase), whatever the hour; --encounter-cam D H frames it
//   --no-encounters            no random street events (also REDLINE_NO_ENCOUNTERS=1)
//   --write-encounter-script F every street event line with its voice slot, as a recording script, then quit
//   --hour H                   the hour (0-24) people live by (default: from the time of day)
//   --scene K N                at frame N, set up a street-life scene near the player and point
//                              --ped-cam at it: 0 bench, 1 group, 2 loner, 3 worker, 4 argument,
//                              5 busker, 6 park game, 7 sitting on the grass, 8 window washer
//   --pistol                   start with the pistol in hand (same as --weapon 3)
//   --clock S                  start the traffic lights' clock at S seconds
//   --wanted N                 at frame 2, somebody calls the police on you (N stars, 1-5)
//   --car-fire-at N            set the nearest car on fire at frame N (the fire department comes)
//   --cook-off-at N            the car nearest the camera goes up at frame N (its tank cooking off: a car blast)
//   --car-fires N              with --car-fire-at: set the nearest N cars on fire (frame cost of a burning row)
//   --car-fire-age S           ...and jump it to S seconds alight (scorched, tyres gone; no blast past 100)
//   --car-fire-out             ...and put it out right after: the burnt-out shell
//   --heat-test N              at frame N: two cars parked side by side 1.2 m apart, 6 m ahead of Teo; the near one alight
//                              (past its blast), no fire engines (traffic keeps back): the other chars on the side facing it, its
//                              lamps on that side burst, and it catches ~2 min on
//   --injure-at N              at frame N the nearest person collapses, hurt (an ambulance comes)
//   --gore L                   how much gore: off, reduced or full (the default)
//   --gore-demo S F            at frame F stand people in front of the player and wound them (gore/GoreDemo.h):
//                              1 street shooting, 2 walking wounded, 3 blast, 4 hit by a car
//   --gore-cam F D A H         from frame F, frame the --gore-demo scene from D m away, A degrees round from
//                              straight at the row, H m up
//   --gore-focus N             with --gore-cam: frame the demo's Nth person (0..) instead of the middle
//   --service-cam F W D A H    from frame F, frame the first emergency responder of kind W
//                              (0 police car, 1 ambulance, 2 fire engine, 3 officer, 4 paramedic,
//                              5 firefighter, 6 police dog) from D m away, A degrees round from its front, H m up
//   --no-patrols               no police cars come (only K9, fire and EMS): for K9 screenshots with --wanted;
//                              also no patrol cars on the streets
//   --roadblock F N            at frame F, two police cars stand across the road N junctions ahead (drive first: --drive)
//   --air F                    at frame F the police helicopter is overhead (with --wanted 3 or more it stays)
//   --air-cam D A H            film it from D metres, A degrees off its nose, H metres above it
//   --army-air F               at frame F the National Guard's gunship is overhead (--air-cam films it instead)
//   --army-roadblock F N       at frame F a Guard roadblock stands N junctions ahead (--roadblock-cam films it)
//   --speed-trap F N           at frame F, a patrol car sits with its radar on N junctions ahead
//   --roadblock-spikes         with --roadblock: a spike strip already out in front of it
//   --roadblock-cam D A H L    with --roadblock: film it from D metres, A degrees off the way you'd come,
//                              H metres up, looking at a point L metres in front of it
//   --traffic-stop F           at frame F a patrol car pulls in behind the player's car and lights it up (drive first: --drive)
//   --felony-stop F            the same, but the car comes back stolen (a high-risk stop)
//   --no-dash-cam              stay on the normal camera when pulled over
//   --noservices               no police, ambulances or fire engines
//   --noradio                  no police radio sound (dispatch callouts)
//   --carry                    start carrying a black duffel bag (as after a bank job)
//   --subtitles                start with subtitles on (the radio's words, the call log and what the police know; U toggles)
//   --radio-demo FILE.wav      write a sample dispatcher callout through the radio to a WAV file, then quit
//   --stations-demo FILE.wav   write a minute of the car radio (across the dial, then out past a shop radio), then quit
//   --nowildlife               no animals or birds
//   --poi K D                  start on foot D m in front of wild-country place K, facing it (0 Ironback Outdoor
//                              (D < 0: at its counter), 1 trailhead, 2 hunting stand, 3 cabin, 4 mine, 5 plane crash,
//                              6 Bigfoot crossing, 7 bear den, 8 elk meadow)
//   --fell-trees FRAME         bring down ~14 trees 45 m ahead of the view at FRAME (they fall for real, across the view)
//   --player-at X Z YAW        start on foot at X Z facing YAW degrees (0 = north)
//   --player-from H            with --player-at: drop the player from height H (inside a building, on the Ledge)
//   --animals D                frame 1: every species posing in rows D m ahead (screenshots)
//   --animals-page N           with --animals: one row only (0 small, 1 woods/hills, 2 big game, 3 exotic hunters, 4 exotic giants)
//   --snake K D                frame 1: a snake of kind K (0 rattler .. 5 cobra) D m ahead
//   --birds K N D              frame 1: a flock of N birds of kind K (0..19) landed D m ahead
//   --herd S N D               frame 1: a group of N of species S (0 deer, 1 elk, 2 wolf, 3 coyote, 4 bear,
//                              5 fox, 6 rabbit, 7 boar) D m ahead
//   --legend I D               frame 1: legendary animal I (0 Old Ironjaw, 1 the Kessick Ghost) D m ahead
//   --sense                    hold the hunter's eye (C)
//   --press-e-at N             press E at frame N (hold it with --hold-e-from N)
//   --store-pick-at N K        at the counter: pick menu line K (1-8) at frame N
//   --licence                  start with a hunting licence
//   --pose                     animals spawned by these flags stand still for the camera
//   --look-at-animal           keep the on-foot camera turned toward the nearest animal (screenshots)
//   --mission ID               start a mission at frame 2 (e.g. out); --new-story: the story from the beginning
//   --mission-autoplay         play the mission like a very fast player (teleports to each objective)
//   --choose N                 answer mission choices with option N (0: wait at the choice, for screenshots)
//   --skip-menu                straight into the game (test runs with --frames, --pause-at, --camera... skip it anyway)
//   --title-at SECONDS         with --menu title/main: the title montage from that moment (0 to ~91 s)
//   --srl-out FILE             write the title montage's streaming request list (.srl; tools/srl/draw_srl.py draws it)
//   --menu SCREEN              screenshots of the front end: intro, title, main, settings, pause, credits, dev
//   --settings-tab N           with --menu settings: which tab (0 display .. 6 accessibility)
//   --menu-row N               with --menu: move the selection down N rows
//   --menu-time S              with --menu intro: start the intro S seconds in
//   --menu-audio-demo FILE.wav write the logo sting and a minute of the menu theme to a WAV file, then quit
//   --world-audio-demo FILE.wav write every ambience bed, footsteps on each surface, the El and the animals, then quit
//   --settings-file PATH       read and write settings here instead of the usual place
//   --substation N D           start on foot D m in front of substation N's gate (0-10), facing it
//   --blackout N               at frame 3, substation N trips (its district goes dark; a crew comes to fix it)
//   --blow N                   at frame 3, substation N's transformers blow up (fire, longer repair)
//   --crouch                   start crouched (sneaking)
//   --map-at N                 open the full map at frame N
//   --map-view X Z PX          with --map-at: centre the map on world X Z at PX pixels per metre
//   --map-cursor X Y           the map's cursor at these screen pixels (screenshots)
//   --waypoint X Z             start with a waypoint here (world metres)
//   --popup-demo F             at frame F: pop-up samples (a workout toast with its ring, a hunger toast,
//                              "Engine damaged") and a hard-landing flash (hud/Popups.h, hud/ScreenMoments.h)
//   --die-at F                 at frame F Teo's health runs out: the death screen (hud/DeathScreen.h)
//   --hud-demo                 the HUD's test pattern: police glow behind you, a caller to your right,
//                              and a gun and a fist damage arrow (every 3 s)
//   --minimap-3d               start with the minimap's 3D buildings on
struct Options {
    float camFov = -1.0f;    // --fov / --camera-fov DEG: the --camera lens, degrees top to bottom (default 70)
    std::string interiorUse; // --interior-use NAME: --interior of the first building used as NAME (buildings::useName: "hotel")
    int interior = -1;       // --interior N: start just inside the N-th building with a real interior (from the Loop out)
    int interiorFloor = 0;   // --interior-floor F: ... on its F-th floor's stair landing
    std::string interiorUpkeep; // --interior-upkeep derelict|rundown|worn|kept|smart|luxury|burnt|empty: that building's condition, overridden
    int leanAt = -1;         // --lean-at N: Handcuff 94's Lean tips out at frame N (screenshots)
    bool marinaGarage = false; // --marina-garage: buses, a semi and its trailer, a fire engine parked in Marina Towers' big-vehicle garage (screenshots)
    int liftCall = -1;       // --lift-call F: the lifts round you come to stop F and hold their doors open (screenshots)
    // The time travel game (RedlineTimeTravel): a date as typed on the dash, MMDDYYYY or MMDDYYYYHHMM.
    int year = 0;          // --year Y: the crime game's Shy Town as it stood that year (0 = today; ShyTown.h)
    std::string did;       // --did LIST: what he has already changed, "shop:19551105,tree:19551105,wreck.heers:19551105"
    bool paper = false;    // --paper: the newspaper held up
    std::string startDate; // --start-date D: the game begins on that day, in that year's city
    long hoverAt = -1;     // --hover-at F: X pressed on that frame (up on the thrusters)
    float hovering = -1.0f; // --hovering M: in the time car from the start, already hovering that high (metres)
    long climbAt = -1;     // --climb-at F: and climbing from that one
    std::string jumpTo;    // --jump-to D: Teo at the wheel at 104 mph, that date set (screenshots, testing)
    std::string panel;  // --panel KEYS: the time car's dash panel, up close
    int collectionFound = 0; // --collection N: the first N of The Collection count as found (screenshots, testing)
    bool hudDemo = false;
    long popupDemo = -1; // --popup-demo F
    long dieAt = -1;     // --die-at F
    bool minimap3d = false;
    bool hasCamera = false;
    float cam[5] = {};
    long frames = -1;
    uint64_t seed = 1987;
    float autopilot = 0.0f;
    redline::GraphicsApi api = redline::GraphicsApi::Auto;
    bool requireD3D12 = false;                             // --require-d3d12
    std::vector<std::pair<long, std::string>> screenshots; // --screenshot-at N FILE
    int timeOfDay = 0;
    bool wet = false;
    bool vsync = true;
    bool fly = false;
    bool hasView = false;
    float view[3] = {};
    int walk = 0;
    int walkTurn = -1;
    int walkStop = -1;
    long ragdollAt = -1;
    long blastAt = -1;
    // --takeover-at FRAME fly|pilot [SLUG]: what the dev menu's "Fly it from here" / "Pilot flies you round Kaskaw"
    // do, at that frame (an aircraft 600 m over Teo); then Y at +6 frames (hand over / take back), out of the seat
    // at +12 and Y again at +18 (close together: the CI's software renderer takes 20-50 s a frame here). (The 12-26 crash: a plane taken over in a street full of parked cars.)
    long takeoverAt = -1;
    bool takeoverPilot = false;
    std::string takeoverModel = "kestren-solstice";
    float chargeKg = 0.0f;   // --charge KG: the B-key / --blast-at blast is a high-explosive charge (kg TNT)
    long knockProps = -1; // --knock-props FRAME: knocks over the street furniture round Teo then (as a car would)
    std::optional<glm::vec2> blastSpot; // --blast-spot X Z: the --blast-at / B blast goes off there instead
    std::optional<glm::vec2> smokeTest; // --smoke-test X Z: fixed smoke volumes there (a cloud, a fireball, a column)
    std::optional<glm::vec2> puffTest; // --puff-test X Z: a fixed row of smoke puffs there (GL vs D3D12 comparison)
    float blastAhead = 3.5f; // --blast-ahead M: how far in front of Teo the B-key / --blast-at blast goes off
    long demolishAt = -1;      // --demolish FRAME: bring down the nearest breakable building
    long heroAt = -1;          // --hero-collapse FRAME: bring down the nearest hero structure (cooling tower, stack, water tower)
    float heroSkip = 0.0f;     // --hero-skip S: ... and run it S seconds on at once
    long spanAt = -1;          // --span-collapse FRAME bridge|el: bring down the nearest bridge deck or El bent (within 300 m)
    bool spanBridge = true;
    long skyscraperAt = -1;    // --skyscraper FRAME HOW: bring down the nearest tower of 10+ storeys (whole|corner|side|slot)
    std::string skyscraperHow = "whole";
    int skyscraperStorey = -1; // --skyscraper-storey K: the storey whose columns go (default: see bringDownNearest)
    long craterAt = -1;        // --crater FRAME X Z KG: a high-explosive charge on the ground there (for crater shots)
    glm::vec2 craterSpot{0.0f};
    float craterKg = 20.0f;
    int craterStage = 0;
    long facadeAt = -1;        // --facade-blast FRAME KG: a car bomb at the kerb by the nearest tall building (camera put across the street)
    float facadeKg = 200.0f;       // --crater-stage S: then the city's response at once (0 open, 1 coned, 2 plated, 3 patched)
    long rebuildAt = -1;       // --rebuild FRAME STAGE: the nearest building wrecked and its rebuild at STAGE (0 debris .. 6 finishing)
    int rebuildStage = 0;
    bool rebuildGas = false;   // --rebuild-gas FRAME STAGE: the same for the nearest gas station
    float buildSpeed = 1.0f;   // --build-speed S: construction work S times faster
    long pumpFireAt = -1;      // --pump-fire FRAME: knock over the nearest gas pump and light the spill
    long meltdownAt = -1;      // --meltdown FRAME: Unit 0 at Kaskaw Point loses offsite power
    float meltdownSpeed = 12.0f; // --meltdown-speed S: how much faster than real the reactor runs
    float meltdownSkip = 0.0f;   // --meltdown-skip S: at --meltdown, run the reactor S of its seconds ahead at once
    long houseFireAt = -1;     // --house-fire FRAME: set the nearest breakable building on fire
    long fellTreeAt = -1;      // --fell-tree FRAME (storm damage)
    long fellPoleAt = -1;      // --fell-pole FRAME
    bool gust = false;         // --gust X Z SPEED [R]
    bool tornado = false;      // --tornado X Z EF [SECS]
    float tornadoAt[4] = {0.0f, 0.0f, 2.0f, -1.0f};
    bool strike = false;       // --strike X Z [KA]
    float hail = -1.0f;        // --hail MM
    float flood = -1.0f;       // --flood [STORAGE]: sewers this full (mm of ground storage) and a cloudburst
    bool floodNoPumps = false; // --flood-cut-pumps: the trench pump stations lose power
    float strikeAt[3] = {0.0f, 0.0f, -1.0f};
    bool sirens = false;       // --sirens
    float gustAt[4] = {0.0f, 0.0f, 45.0f, 220.0f};
    long fellAt = -1;          // --fell-trees FRAME: bring down the trees 45 m ahead of the view (falling across it)
    long towerFireAt = -1;      // --tower-fire FRAME STOREY: the nearest framed building catches on that storey (+ --hero-skip S)
    int towerFireFloor = 2;
    float fireTimeScale = 1.0f; // --fire-speed S: building fires grow S times faster (screenshots)
    bool props = true;
    long pauseAt = -1;
    long mapAt = -1;           // --map-at: open the full map at this frame
    bool hasMapView = false;   // --map-view X Z PIXELS_PER_METRE
    float mapView[3] = {};
    bool map3d = false;        // --map-3d: open it tilted
    bool mapNoFog = false;     // --map-no-fog: (the map has no fog any more; kept so old command lines run)
    bool mapReveal = false;    // --map-reveal: (the same)
    int mapTheme = -1;         // --map-theme 0..2: Day, Pale, Night
    float mapYaw = 0.0f;       // --map-yaw RADIANS: the 3D view turned
    int mapTab = 0;            // --map-tab N: open on a page (0 MAP, 1 BRIEF)
    bool hasMapCursor = false; // --map-cursor X Y (screen pixels, for screenshots)
    float mapCursor[2] = {};
    bool hasWaypoint = false;  // --waypoint X Z (world metres)
    float waypoint[2] = {};
    float fall = 0.0f;
    int textureSize = 2048;
    bool runtimeBody = false;
    std::string playerPack;     // --player-pack NAME: play as another character pack (e.g. heroine), wearing its whole wardrobe
    int drive = -1;
    bool engineOn = false; // --engine-on: the car driven with --drive has its engine running and lights on (stills)
    int semi = 0; // --semi K: the trailer behind a tractor driven with --drive (0 dry van, 1 tanker, 2 flatbed)
    int occupiedCar = -1; // --occupied-car M: a car of model M at the kerb with people sitting in it
    float doorsOpen = 0.0f; // --doors-open F: that car's doors held this far open (0..1)
    float workAll = -1.0f;  // --work-all F: every car's job controls held there (a camper set up, a dump body up)
    bool showShot = false;  // --show-shot: the car show's cars take a bullet each (drawn as wrecks)
    float carDirt = -1.0f;  // --car-dirt F: that car's road grime (0 clean .. 1 filthy)
    int carAge = -1;        // --car-age N: that car's wear (0 showroom .. 3 rust bucket)
    bool scissorDoors = false; // --scissor-doors: every model's doors swing up (a look at supercar doors)
    float throttle = 0.0f;
    int textureUseSize = 0;  // --texture-use SIZE: log which texture sets want their top mip (as SIZE px sets)
    int textureUseHeight = 0;     // --texture-use-height H: as if the screen were H pixels tall
    float textureUseBias = -0.5f; // (the upscaler samples its smaller picture ~0.5 mip sharper than the screen's)
    bool noTextureStreaming = false; // --no-texture-streaming (also REDLINE_NO_TEXTURE_STREAMING=1)
    float cruiseKmh = 0.0f; // --cruise KMH: the car drives itself along the streets at this speed (RoadCruise.h)
    float dive = 0.0f; // --dive F: a submarine's dive control held (+1 down .. -1 up), for tests and pictures
    float steer = 0.0f;
    // --lever N V (N 0 lift, 1 swing, 2 reach, 3 tilt, 4 swing2, 5 reach2; V -1..1), from --levers-from F: a machine's levers held (stills, checks).
    std::vector<std::pair<int, float>> levers;
    long leversFrom = 0;
    bool seatView = false; // --seat-view: with --drive and --fly-at F, from frame F the camera at the driver's eyes
    long brakeAt = -1;
    long boostAt = -1;                 // --boost-at N: the dev boost on and held from frame N (driving checks)
    long handbrakeAt = -1;
    long tyresAt = -1;   // --tyres-at F MASK STATE: at frame F, the player's car's wheels in MASK (1 FL, 2 FR, 4 RL, 8 RR)
    int tyresMask = 0;   //   go to STATE (1 leaking, 2 flat, 3 shredding, 4 bare rim): screenshots of hurt tyres
    int tyresState = 0;
    std::vector<long> enterAt; // --enter-at F[,F...]: frames F is pressed (screenshots of getting in and out)
    float settle = 0.0f; // --settle S: seconds simulated before the fourth frame
    long warmup = 0;
    std::string benchPath, benchLabel; // --bench FILE [--bench-label TEXT]
    std::string srlOut;                // --srl-out FILE: the title montage's streaming request list
    float titleAt = -1.0f;             // --title-at SECONDS: the title montage from there
    bool benchFlythrough = false;      // --bench-flythrough
    bool instancing = true;            // --no-instancing: one draw call per copy (to compare)
    bool temporalAA = true;            // --no-taa: FXAA instead of temporal anti-aliasing
    bool probe = true;                 // --no-probe: reflections of the sky only
    bool bounce = true;                // --no-bounce: screen-space bounce light off
    bool clutter = true;               // --no-clutter: no street litter or wind-blown paper
    bool liveStats = true;             // --no-live-stats: no bin/logs/live-stats.csv
    bool occlusion = true;             // --no-occlusion: draw what's hidden behind buildings too (to compare)
    bool clusters = true;              // --no-clusters: draw every mesh whole (no per-cluster culling; to compare)
    bool pbrRange = false;             // --pbr-range: PBR range check debug view (Renderer::debugView 1)
    int debugView = 0;                 // --debug-view N: 2 indoors/outdoors + light grid, 3 ambient occlusion alone, 4-6 normals and materials
    bool gpuCulling = true;            // --no-gpu-culling: clusters culled on the CPU even on Direct3D 12
    bool neonDemo = false;             // --neon-demo: a wall of neon signs ahead of the player (redline/Neon.h)
    bool autoExposure = true;          // --no-auto-exposure
    bool grade = true;                 // --no-grade
    bool strongColours = false;        // --strong-colours
    float filmLook = -1.0f;            // --film-look F (0 old per-channel curve .. 1; below 0: the setting)
    float motionBlur = -1.0f;          // --motion-blur S (below 0: the setting)
    bool lens = true;                  // --no-lens
    bool volumetrics = true;           // --no-volumetrics
    bool grime = true;                 // --no-grime
    float rain = 0.0f;                 // --rain R (0..1)
    float drying = -1.0f;              // --drying H: a heavy shower ended H hours ago (wetness W5)
    std::string weather;               // --weather NAME
    int stormHere = 0;                 // --storm-here (1), --supercell-here (2)
    float seaWind = -1.0f;             // --sea WIND [FROM]
    bool boat = false;                 // --boat
    std::string boatModel;             // --boat MODEL
    std::string aircraft;              // --aircraft MODEL: an aircraft parked at --aircraft-at (or ahead of the player)
    glm::vec3 aircraftAt{0.0f};        // --aircraft-at X Z YAW (degrees, 0 = nose to +Z)
    bool aircraftAtSet = false;
    std::string aircraftSeat;          // --aircraft-seat NAME: sat in it (seat_captain: flying it)
    glm::vec3 aircraftStand{0.0f};     // --aircraft-stand X Y Z: standing in its cabin there (aircraft frame)
    bool aircraftStandSet = false;
    glm::vec2 aircraftFly{0.0f};       // --aircraft-fly ALT SPEED: in the air instead, at the controls
    float aircraftCam[5] = {0, 0, 0, 0, 0}; // --aircraft-cam X Y Z YAW PITCH: a camera riding with the aircraft
    bool aircraftCamSet = false;           //   (its frame, metres; yaw from the nose, + right; degrees)
    bool aircraftPilot = false;        // --aircraft-pilot: the crew's pilot flies it (a tour round Kaskaw)
    float flightThrottle = -1.0f;      // --flight-throttle F: the thrust levers set there at the start
    int flightFlaps = -1;              // --flight-flaps N: flap detent at the start
    bool bike = false;                 // --bike [MODEL]: on a bike (bikes/), by number or name
    std::string bikeModel;
    bool bikeDocks = true;             // --no-bike-docks
    float bikeLean = 0.0f;             // --bike-lean F: hold the rider's weight back (-) or forward (+)
    bool bikeSiren = false;            // --bike-siren: a police bike's lights and siren on from the start
    int bikeHopAt = -1;                // --bike-hop-at N: bunny hop at frame N
    long bikeCam = -1;                 // --bike-cam F dist angle height: from frame F, a screenshot camera on the player's bike
    float bikeCamDistance = 3.0f, bikeCamAngle = 90.0f, bikeCamHeight = 1.2f;
    bool boatTraffic = true;           // --no-boat-traffic
    int boatHoles = 0;                 // --boat-holes N
    bool swim = false;                 // --swim
    float seaFrom = 280.0f;
    float weatherSpeed = -1.0f;        // --weather-speed S
    bool weatherFreeze = false;        // --weather-freeze
    float weatherSkip = 0.0f;          // --weather-skip S
    int month = 0;                     // --month M
    float date = -1.0f;                // --date MM-DD (day of the year)
    float snow = -1.0f;                // --snow D (metres)
    float puddles = -1.0f;             // --puddles P (0..1 standing water, frozen if cold)
    float frost = -1.0f;               // --frost F (0..1 hoar frost, for screenshots)
    float mud = -1.0f;                 // --mud M (0..1 spring mud season on unpaved ground, for screenshots)
    float leaves = -1.0f;              // --leaves L (0..1 fallen leaves on the ground, autumn S11 screenshots)
    float greenRiver = -1.0f;          // --green-river G (0..1: the St. Patrick's dye in the river, S12 screenshots)
    float fireworks = -1.0f;           // --fireworks S: start a lakefront show now, S seconds already under way (S12)
    float roadSnow = -1.0f;            // --road-snow MM
    float ice = -1.0f;                 // --ice CM
    float iceRun = -1.0f;              // --ice-run M (spring S9: the rivers broken up, floes M thick, jams at the mouths)
    float cold = 0.0f;                 // --cold C
    bool timeGiven = false;            // --time N: a fixed lighting preset (no day-night cycle)
    float hydrants = -1.0f;            // --hydrants R (summer S10: open every hydrant within R m of the player, for screenshots)
    bool tracksDemo = false;           // --tracks-demo X Z
    glm::vec2 tracksDemoAt{0.0f};
    float renderScale = 0.0f;          // --render-scale S (0.5..1; 0 = the setting)
    std::string crashTest;             // --crash-test segv|abort|throw|divide|stack: crash on purpose at frame 3
    int frameGen = -1;                 // --frame-gen 1-4 (frames shown per rendered one; 1 = off); -1 = the setting
    int reflex = -1;                   // --reflex 0|1|2; -1 = the setting
    int gpuProfile = 0;                // --gpu-profile 1060: run as a GTX 1060 6 GB (no DLSS, Frame Generation or ray tracing; 5.5 GB budget)
    int preset = -1;                   // --preset 0..3: this run on the Low/Medium/High/Ultra preset (not saved)
    int dlss = -1;                     // --dlss off|dlaa|quality|balanced|performance|ultra (or 0-5); -1 = the setting
    float policeLights = 1.0f;         // --police-lights S: light bars' wash (1 = normal)
    float reflectionStrength = -1.0f;  // --reflection-strength S (0..2; -1 = the setting)
    int localExposure = -1;            // --local-exposure N (0 off .. 3 strong; -1 = the setting)
    bool showLocalExposure = false;    // --show-local-exposure: heat map of what local exposure lifts (blue) and pulls down (red)
    bool rayTracing = false;           // --ray-tracing (ray-traced AO, Direct3D 12 + DXR only)
    bool noVrs = false;                // --no-vrs: no variable rate shading this run (to compare)
    float grimeStrength = 1.0f;        // --grime S
    float dofFocus = 0.0f, dofAperture = 0.0f; // --dof F A
    bool gpuSkinning = true;           // --cpu-skinning: bend people's bodies on the CPU (to compare)
    bool animationLod = true;          // --no-anim-lod: work out every pose every step
    float worldDetail = -1.0f;         // --world-detail M: full building detail this far (default: the setting)
    long flyAt = -1;
    long landAt = -1; // --land-at N: leave the fly camera at frame N (as if V was pressed)
    long teleportAt = -1; // --teleport-at N X Z: the dev menu's teleport at frame N (leaves the showroom too)
    glm::vec2 teleportTo{0.0f};
    bool showroom = false;
    std::string furnitureRoom;  // --furniture-room NAME: the catalogue's test room
    int furnitureCopies = 1;    // --furniture-copies N
    float furnitureOpen = 0.0f; // --furniture-open T
    float furnitureView[3] = {25.0f, 1.5f, 1.0f}; // --furniture-view ANGLE HEIGHT ZOOM
    std::string furnitureFolder; // --furniture-folder PATH: look there instead of assets/furniture
    int placeRoom = -1;         // --place-room N
    float indoorKey = 0.24f;    // --indoor-key K
    std::vector<std::string> furnish; // --furnish A,B:VARIANT
    int sitOn = -1;                   // --sit-on N
    std::string furnishFile;          // --furnish-file PATH (PlaceSystem::showLayout)
    bool visit = false;               // --visit
    bool furnitureBench = false; // --furniture-bench
    std::string furnitureShoot; // --furniture-shoot FOLDER: photograph each piece there, then quit
    bool vehicleShowroom = false; // --vehicle-showroom [ROW]
    std::string vehicleShowroomRow;
    bool oneOffRow = false; // --one-offs: a car show, only The Collection's cars
    bool oneOffOpen = false; // --open-up: with every door, hood and trunk open
    float openDoors = -1.0f; // --open-doors F: the car show's doors this far open (0..1), lids shut
    bool newSetRow = false;  // --new-set: the same show, of vvslov's handed-over cars (NewSetCars.h)
    int showOnly = -1;       // --show-only N: the car show holds only catalogue model N, out in the open
    std::string showSlug;    // --show-slug S: the same, for the model with that slug (numbers move with the time car)
    int walkInDeck = 0;                         // --walk-in-deck N: on its Nth deck over the floor (a double-decker's top)
    float walkInZ = -1000.0f, walkInYaw = 0.0f; // --walk-in Z YAW: Teo stands inside the lone show vehicle, on its floor
    float walkInX = 0.0f, walkInY = -1000.0f;   // --walk-in-at X Y: off the middle (+X left) and at this height (a platform)
                                                // down its middle at Z (its frame, m), facing YAW (degrees, 0 = its nose)
    int showPaint = -1;      // --show-paint N: the car show's cars in paint pick N
    glm::vec3 showColour{-1.0f}; // --show-colour R G B (sRGB 0..1): the car show's cars in this paint
    bool showLights = false;     // --show-lights: the car show's cars with their ignition and lamps on
    float aurora = -1.0f, cloudCover = -1.0f, cirrus = -1.0f; // screenshots: force the northern lights / cloud cover
    bool volumetricClouds = true; // --no-clouds: the flat sky layer instead of the volumetric cloud pass
    bool volumetricSmoke = true;  // --no-smoke-volumes: blasts and fire columns as puff cards (the old way)
    float cloudBanks = -1.0f;     // --cloud-banks A: force the evening cloud banks round the island (0..1)
    bool intoCloud = false;       // --into-cloud: at frame 10 move the --camera into the nearest thick cloud (screenshots)
    float lowDeck = -1.0f;        // --low-deck A: a low stratus deck round the towers (C3)
    float lensWater = -1.0f, lensStreak = 0.0f; // --lens-water A [S]: force water on the lens (screenshots)
    int cloudFlight = -1;         // --cloud-flight N: a shot on a straight flight through a big cloud's heart: 0 entering, 1 deep in it, 2 breaking out
    int shadows = -1;              // --shadows 0-4: the Shadows setting for this run only (-1: the setting's own)
    int cloudQuality = -1;         // --cloud-quality 0-3: march steps 48/72/110/160 (-1: the Clouds setting) // screenshots: force the northern lights / cloud cover
    std::vector<int> lineup;
    bool wind = false;              // --wind: forced wind for hair
    glm::vec3 windVector{0.0f};
    float lineupDistance = 4.0f, lineupHeight = 1.5f;
    int lineupGrips = -1;
    bool hidden = false;               // --hidden: no window on the screen (automatic pictures and timing)
    bool mute = false;
    std::string audioDemo;
    std::string gunAudioDemo;
    std::string acousticsDemo;
    bool acousticsDemoPhones = false;
    bool pathingDemo = false; // --pathing-demo: the audio A6 demo instead
    std::string soundGapsDemo;
    std::string musicDemo;
    std::string radioDemo;
    std::string stationsDemo;
    bool radio = true;
    bool subtitles = false;
    bool carry = false;
    int weapon = -1;
    bool aim = false;
    long fireAt = -1;
    long fireFor = 1;
    // Fighting (screenshots and tests): a scenario at a frame, the style, scripted presses.
    int fightDemo = 0;
    long fightDemoAt = -1;
    int fightStyle = -1;
    long punchAt = -1, punchFor = 1, kickAt = -1, kickFor = 1, grabAt = -1, grabFor = 1, guardAt = -1, guardFor = 1;
    bool dummies = false;
    int place = -1;         // --place N: start at a place's front door
    long poolDemoAt = -1;   // --pool-demo F: at frame F, a game of pool at the nearest table (Teo to break)
    long dartsDemoAt = -1;  // --darts-demo F: at frame F, a leg of 301 at the nearest board (Teo to throw)
    long dartsThrowAt = -1; // --darts-throw F: Teo throws at frames F, F+60, F+120
    long shuffleDemoAt = -1;  // --shuffle-demo F: at frame F, a game of shuffleboard (Teo to shoot)
    long shuffleShootAt = -1; // --shuffle-shoot F: Teo's swing held for frames [F-N, F) (N from --shuffle-power)
    int shuffleHold = 20;     // --shuffle-power N: frames the swing is held
    long barDiceDemoAt = -1;  // --bar-dice-demo F: at frame F, bar dice with the bartender (Teo's second shake to come)
    long golfDemoAt = -1, golfDemoHole = 1; // --golf-demo F H: at frame F, Bogey Bay mini golf on the tee of hole H
    long golfPuttAt = -1;     // --golf-putt F: let go of the putter at frame F (held from F-50: ~70% on the meter)
    long cageDemoAt = -1, cageDemoCage = 3; // --cage-demo F C: at frame F, batting in cage C (0-4: 40-75 mph)
    long cageSwingAt = -1;   // --cage-swing F: swing at frame F
    long skateDemoAt = -1, skateDemoLine = 0; // --skate-demo F L: at frame F, a scripted line at the Grindhouse (SkateSession::demo)
    long kartDemoAt = -1, kartDemoSeconds = 0; // --kart-demo F S: at frame F, a race at Lead Foot Raceway S seconds in (0: on the grid)
    long chessDemoAt = -1;    // --chess-demo F: at frame F, blitz with a park hustler (Teo holding the f3 knight)
    long bagsDemoAt = -1;     // --bags-demo F: at frame F, a game of bags at the beer garden (Teo to toss)
    long bagsTossAt = -1;     // --bags-toss F: Teo's swing held for frames [F-48, F) (let go at the top)
    long poolShootAt = -1;  // --pool-shoot F: Teo lets the break go at frame F (full power)
    float poolAim = 0.0f;   // --pool-aim A: turn Teo's aim by A radians first
    bool freshGame = false; // --fresh: don't load the saved game
    std::string mission;    // --mission ID
    bool newStory = false;  // --new-story
    std::vector<std::pair<std::string, int>> storyFlags; // --story-set KEY VALUE (screenshots, tests)
    bool missionAutoplay = false;
    int missionAnswer = 0;  // --choose N
    bool ownHomes = false;  // --own-homes: every home already bought (screenshots)
    std::string bodyCommands; // --body "drunk 6;break leg": body dev commands at frame 2
    int vendor = -1;          // --vendor N: stand at a body vendor's counter (frame 3)
    int vendorPick = -1;      // --vendor-pick N: highlight row N of its menu
    bool bodyPanel = false;   // --body-panel: the body / pocket panel open
    bool nobody = false;      // --nobody: no body simulation
    long wheelAt = -1;
    long gridAt = -1;   // --grid-at F SLOT TAB
    bool iconSheet = false; // --icon-sheet
    int gridSlot = 6;
    int gridTab = 0;
    // --vehicle-menu F PAGE TILE: the vehicle menu open from frame F (page 0 radio, 1 vehicle, 2 drive) on a tile.
    long vehicleMenuAt = -1;
    int vehicleMenuPage = 1, vehicleMenuTile = 0;
    // --vehicle-command F NAME (repeatable): work a switch at frame F (signal_left, hazards, lights, windows... see commandName).
    std::vector<std::pair<long, std::string>> vehicleCommands;
    int emote = -1;
    long emoteAt = -1;
    long phoneAt = -1, phoneRingAt = -1, phone911At = -1;
    int phone911 = 0;
    bool phoneAnswer = false;
    std::string phoneApp;
    std::string gigApp;      // --gig APP
    long gigAcceptAt = -1;   // --gig-accept N
    long bountyBoardAt = -1; // --bounty-board N
    long bountyTakeAt = -1;  // --bounty-take N
    long repoBoardAt = -1;   // --repo-board N
    long repoTakeAt = -1;    // --repo-take N
    long towDemoAt = -1;     // --tow-demo N
    long phoneShootAt = -1;
    std::string phoneThenApp;
    long phoneThenAt = -1;
    int phonePose = -1, phoneFilter = -1;
    bool hasOrbit = false;
    float orbit[3] = {0, 0, 0};
    bool traffic = true;
    bool parked = true;
    bool people = true;
    bool life = true;
    int crimeScene = -1;
    int memorial = -1; // frame: a memorial 2.5 m ahead with a vigil round it
    int funeral = -1;  // frame: a funeral at the church nearest Teo's block, Teo across the street
    int feud = -1;     // frame: two residents near Teo fall out (memory/Feuds.h)
    bool feudBlows = false;
    float clock = 0.0f;
    long pedCam = -1;           // from this frame, the fly camera frames a pedestrian (screenshots)
    std::string faceMood;       // --face: hold this expression
    std::vector<std::string> say; // --say: lines he says (assets/voice/teo)
    int hairStrands = 40000;    // --hair-strands N: Teo's real hairs grown through his groom (0 = the groom alone)
    bool skinDetail = true;     // --no-skin-detail: no expression wrinkles, blood flow or light through skin (before/after shots)
    std::string outfit;         // --outfit a,b,c | none: what Teo wears (his pack's garments)
    std::string grimeLook;      // --grime-look wet|rain|sweat|dirt|mud|blood|beaten|all: show him soaked, sweaty, dirty, bloodied
    std::vector<std::pair<int, int>> tattoos; // --tattoo DESIGN SPOT (repeatable): ink on him (body::tattooDesigns, body::BodySpot)
    long playerCam = -1;        // from this frame, the fly camera frames Teo (--player-cam)
    float playerCamDistance = 0.6f, playerCamAngle = 0.0f, playerCamHeight = 1.62f, playerCamLook = 1.62f;
    float playerCamFov = 0.0f; // --player-cam-fov: a long lens for face close-ups (0 = the usual)
    bool ambient = true;        // street life (Ambient.cpp)
    float hour = -1.0f;         // < 0: from the time of day
    int sceneKind = -1;
    long sceneAt = 0;
    long shoveAt = -1, shootPedAt = -1, shovePlayerAt = -1; // active ragdoll demos
    float shoveStrength = 2.0f, shootSeverity = 0.4f, shovePlayerStrength = 2.0f;
    float pedCamDistance = 4.0f, pedCamAngle = 30.0f, pedCamHeight = 1.6f;
    long animalCam = -1;        // from this frame, the fly camera frames the nearest animal (screenshots)
    float animalCamDistance = 3.0f, animalCamAngle = 60.0f, animalCamHeight = 1.0f;
    int wanted = 0;
    long carFireAt = -1;
    long heatTest = -1;
    long cookOffAt = -1; // --cook-off-at F: at frame F the car nearest the camera goes up (pictures of a car blast)
    int carFires = 1;         // --car-fires N: how many cars --car-fire-at sets alight (the nearest N)
    float carFireAge = -1.0f; // --car-fire-age: seconds alight to jump to, the frame after it catches
    bool carFireOut = false;
    // Equipment (gear/): --gear-all owns everything; --gear KEY puts it in his hands (or on him) at
    // --gear-at F (default 2); --gear-raise F holds the right mouse from F (binoculars/camera up,
    // flashlight pointed); --gear-use F clicks it once; --gear-wheel F holds the gear wheel open;
    // --gear-mask K wears mask K (0 balaclava, 1 hockey, 2 bandana, 3 clown).
    bool gearAll = false;
    std::string gearPick;
    long gearAt = 2, gearRaise = -1, gearUse = -1, gearWheel = -1;
    int gearMask = -1;
    float gearLook[2] = {0.0f, 0.0f}; // --gear-look YAW PITCH: the follow camera from --gear-at (screenshots)
    bool hasGearLook = false;
    long crashDemo = -1;
    bool crashClose = false; // --crash-demo N close: the camera a few metres from the barrier hit
    int cityCrew = -1;   // --city-crew K N: 0 garbage truck, 1 sweeper, 2 parking aide, 3 tow the nearest car, 4 pothole crew, 5 animal control, 6 line crew, 7 rat baiter, 8 building site crew, 9 medical examiner, 10 mail carrier, 11 school bus, 12 landscapers, 13 snow plow, 14-19 street vendors (paletero, elotero, tamale man, hot dog, StreetWiser, ice cream truck), 20 TV news live truck, 21 news helicopter, 22 park an excavator ahead, 23 park one and climb in (then raises the boom)
    long cityCrewAt = -1;
    long lootDemoAt = -1; // --loot-demo N
    std::string lootDemoKind; // --loot-demo-kind ID
    long diceAt = -1;    // --dice N M
    int diceMode = 0;
    bool hasDiceCam = false;
    float diceCam[3] = {4.0f, 25.0f, 1.8f}; // --dice-cam D A H
    std::string encounterKind; // --encounter KIND N
    long encounterAt = -1;
    bool hasEncounterCam = false;
    float encounterCam[2] = {9.0f, 3.0f}; // --encounter-cam D H
    bool noEncounters = false;
    std::string writeEncounterScript;
    bool hasGo = false;  // --go X Z: put the player here at frame 2 (screenshots)
    float goX = 0.0f, goZ = 0.0f;
    long cityCam = -1;   // --city-cam F WHO D A H: from frame F, frame the newest city crew (WHO 0 its truck, 1 its first worker)
    int cityCamWho = 0;
    float cityCamDistance = 9.0f, cityCamAngle = 30.0f, cityCamHeight = 2.5f;
    long injureAt = -1;
    int goreLevel = -1; // --gore: overrides the menu setting
    int goreDemo = 0;
    long goreDemoAt = -1;
    long goreCam = -1;
    float goreCamDistance = 6.0f, goreCamAngle = 0.0f, goreCamHeight = 1.7f;
    int goreFocus = -1;
    long serviceCam = -1;
    int serviceCamWho = 0;
    bool noHud = false;
    bool noPatrols = false;
    long trafficStopAt = -1;
    long roadblockAt = -1;
    long airAt = -1;
    long armyAirAt = -1, armyBlockAt = -1; // six stars: Guard Six overhead / a Guard roadblock ahead, at that frame
    int armyBlockBlocks = 3;
    bool airCam = false;
    float airCamAt[3] = {16.0f, 35.0f, -2.0f};
    long trapAt = -1;
    int trapBlocks = 1;
    int roadblockBlocks = 2;
    bool roadblockSpikes = false;
    bool roadblockCam = false;
    float roadblockCamAt[4] = {14.0f, 20.0f, 2.2f, 4.0f};
    bool felonyStop = false;
    bool dashCam = true;
    float serviceCamDistance = 8.0f, serviceCamAngle = 30.0f, serviceCamHeight = 2.0f;
    bool services = true;
    bool wildlife = true;
    int poi = -1;
    float poiDistance = 20.0f;
    int substation = -1;      // --substation N D
    float substationDistance = 12.0f;
    int blackout = -1, blow = -1; // --blackout N, --blow N
    bool crouch = false;          // --crouch
    bool hasPlayerAt = false;
    float playerAt[3] = {};
    float playerFrom = -1.0f; // --player-from H: drop the player from this height (default from high above)
    float animals = -1.0f;
    int herdSpecies = -1, herdCount = 0;
    int animalsPage = -1;
    int snakeKind = -1, birdKind = -1, birdCount = 0;
    float snakeDistance = 0.0f, birdDistance = 0.0f;
    float herdDistance = 40.0f;
    int legend = -1;
    float legendDistance = 40.0f;
    bool sense = false;
    long pressEAt = -1, holdEFrom = -1;
    long storePickAt = -1;
    int storePick = 0;
    bool licence = false;
    bool pose = false;
    bool lookAtAnimal = false;
    bool skipMenu = false;
    std::string menu;
    int settingsTab = 0;
    int menuRow = 0;
    float menuTime = 0.0f;
    std::string menuAudioDemo;
    std::string worldAudioDemo;
    std::string settingsFile;
    std::string writeHandling; // --write-handling FILE: every car's built-in handling as a handling file, then quit
    std::string writePopulation; // --write-population FILE: the built-in population table as a file, then quit
    std::string exportCarDesigns; // --export-car-designs DIR: every everyday car's measurements (tools/cars), then quit
    int greetAt = -1;            // --greet-at N: say hello to the person in front at frame N (screenshots)
    bool greetNeedle = false;    // --needle-at N: needle them instead
    std::string devTest;   // --dev-test LABEL FRAME: press a dev menu button (screenshots)
    long devTestAt = -1;
};

Options parseOptions(int argc, char** argv)
{
    Options o;
    for (int i = 1; i < argc; ++i) {
        // The interiors' flags, ahead of the main chain: MSVC refuses an else-if chain
        // nested past 128 blocks (C1061), so new groups of flags go in their own block.
        {
            bool interiorFlag = true;
            if (!std::strcmp(argv[i], "--interior") && i + 1 < argc)
                o.interior = std::atoi(argv[++i]);
            else if (!std::strcmp(argv[i], "--lean-at") && i + 1 < argc)
                o.leanAt = std::atoi(argv[++i]);
            else if (!std::strcmp(argv[i], "--marina-garage"))
                o.marinaGarage = true;
            else if (!std::strcmp(argv[i], "--lift-call") && i + 1 < argc)
                o.liftCall = std::atoi(argv[++i]);
            else if (!std::strcmp(argv[i], "--interior-floor") && i + 1 < argc)
                o.interiorFloor = std::atoi(argv[++i]);
            else if (!std::strcmp(argv[i], "--interior-use") && i + 1 < argc)
                o.interiorUse = argv[++i];
            else if (!std::strcmp(argv[i], "--fov") && i + 1 < argc)
                o.camFov = std::strtof(argv[++i], nullptr);
            else if (!std::strcmp(argv[i], "--interior-upkeep") && i + 1 < argc)
                o.interiorUpkeep = argv[++i];
            else
                interiorFlag = false;
            if (interiorFlag)
                continue;
        }
        bool matched = true;
        if (!std::strcmp(argv[i], "--camera") && i + 5 < argc) {
            for (float& v : o.cam) v = std::strtof(argv[++i], nullptr);
            o.hasCamera = true;
        } else if (!std::strcmp(argv[i], "--seat-view")) {
            o.seatView = true;
        } else if (!std::strcmp(argv[i], "--camera-fov") && i + 1 < argc) {
            o.camFov = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) {
            o.frames = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) {
            o.seed = std::strtoull(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--autopilot") && i + 1 < argc) {
            o.autopilot = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--opengl")) {
            o.api = redline::GraphicsApi::OpenGL;
        } else if (!std::strcmp(argv[i], "--d3d12")) {
            o.api = redline::GraphicsApi::Direct3D12;
        } else if (!std::strcmp(argv[i], "--require-d3d12")) {
            o.api = redline::GraphicsApi::Direct3D12;
            o.requireD3D12 = true;
        } else if (!std::strcmp(argv[i], "--screenshot-at") && i + 2 < argc) {
            const long at = std::strtol(argv[++i], nullptr, 10);
            o.screenshots.emplace_back(at, argv[++i]);
        } else if (!std::strcmp(argv[i], "--time") && i + 1 < argc) {
            o.timeOfDay = int(std::strtol(argv[++i], nullptr, 10));
            o.timeGiven = true;
        } else if (!std::strcmp(argv[i], "--wet")) {
            o.wet = true;
        } else if (!std::strcmp(argv[i], "--drying") && i + 1 < argc) {
            o.drying = std::max(0.0f, std::strtof(argv[++i], nullptr));
        } else if (!std::strcmp(argv[i], "--wind") && i + 2 < argc) {
            o.wind = true;
            o.windVector.x = std::strtof(argv[++i], nullptr);
            o.windVector.z = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--novsync")) {
            o.vsync = false;
        } else if (!std::strcmp(argv[i], "--fly")) {
            o.fly = true;
        } else if (!std::strcmp(argv[i], "--view") && i + 3 < argc) {
            for (float& v : o.view) v = std::strtof(argv[++i], nullptr);
            o.hasView = true;
        } else if (!std::strcmp(argv[i], "--walk") && i + 1 < argc) {
            o.walk = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--walk-turn") && i + 1 < argc) { // with --walk: turn right at this frame
            o.walkTurn = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--walk-stop") && i + 1 < argc) { // with --walk: let go at this frame
            o.walkStop = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--ragdoll-at") && i + 1 < argc) {
            o.ragdollAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--takeover-at") && i + 2 < argc) {
            o.takeoverAt = std::strtol(argv[++i], nullptr, 10);
            o.takeoverPilot = !std::strcmp(argv[++i], "pilot");
            if (i + 1 < argc && argv[i + 1][0] != '-')
                o.takeoverModel = argv[++i];
        } else if (!std::strcmp(argv[i], "--blast-at") && i + 1 < argc) {
            o.blastAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--blast-age") && i + 1 < argc) {
            sandbox::fx::ExplosionFx::testAge = std::clamp(std::strtof(argv[++i], nullptr), 0.0f, 600.0f);
        } else if (!std::strcmp(argv[i], "--charge") && i + 1 < argc) {
            o.chargeKg = std::clamp(std::strtof(argv[++i], nullptr), 0.0f, 2000.0f);
        } else if (!std::strcmp(argv[i], "--knock-props") && i + 1 < argc) {
            o.knockProps = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--smoke-test") && i + 2 < argc) {
            o.smokeTest = glm::vec2(std::strtof(argv[i + 1], nullptr), std::strtof(argv[i + 2], nullptr));
            i += 2;
        } else if (!std::strcmp(argv[i], "--puff-test") && i + 2 < argc) {
            o.puffTest = glm::vec2(std::strtof(argv[i + 1], nullptr), std::strtof(argv[i + 2], nullptr));
            i += 2;
        } else if (!std::strcmp(argv[i], "--blast-spot") && i + 2 < argc) {
            o.blastSpot = glm::vec2(std::strtof(argv[i + 1], nullptr), std::strtof(argv[i + 2], nullptr));
            i += 2;
        } else if (!std::strcmp(argv[i], "--blast-ahead") && i + 1 < argc) {
            o.blastAhead = std::clamp(std::strtof(argv[++i], nullptr), 1.0f, 200.0f);
        } else if (!std::strcmp(argv[i], "--fall") && i + 1 < argc) {
            o.fall = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--pause-at") && i + 1 < argc) {
            o.pauseAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--noprops")) {
            o.props = false;
        } else if (!std::strcmp(argv[i], "--runtime-body")) {
            o.runtimeBody = true;
        } else if (!std::strcmp(argv[i], "--player-pack") && i + 1 < argc) {
            o.playerPack = argv[++i];
        } else if (!std::strcmp(argv[i], "--textures") && i + 1 < argc) {
            o.textureSize = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--engine-on")) {
            o.engineOn = true;
        } else if (!std::strcmp(argv[i], "--drive") && i + 1 < argc) {
            const char* which = argv[++i];
            char* end = nullptr;
            o.drive = int(std::strtol(which, &end, 10));
            if (end == which) { // a slug: pierced-arrogant-xt-pumper
                o.drive = -1;
                const auto& list = sandbox::carCatalogue();
                for (size_t k = 0; k < list.size(); ++k)
                    if (sandbox::carSlug(list[k]) == which)
                        o.drive = int(k);
            }
        } else if (!std::strcmp(argv[i], "--heavy-work") && i + 1 < argc) {
            sandbox::heavyWorkOverride() = argv[++i]; // the heavy trucks' job controls, "hoist=0.85,tarp=0" (Cars.h)
        } else if (!std::strcmp(argv[i], "--show-shot")) {
            o.showShot = true;
        } else if (!std::strcmp(argv[i], "--doors-open") && i + 1 < argc) {
            o.doorsOpen = std::clamp(std::strtof(argv[++i], nullptr), 0.0f, 1.0f);
        } else if (!std::strcmp(argv[i], "--work-all") && i + 1 < argc) {
            o.workAll = std::clamp(std::strtof(argv[++i], nullptr), 0.0f, 1.0f);
        } else if (!std::strcmp(argv[i], "--car-age") && i + 1 < argc) {
            o.carAge = std::clamp(std::atoi(argv[++i]), 0, 3);
        } else if (!std::strcmp(argv[i], "--car-dirt") && i + 1 < argc) {
            o.carDirt = std::clamp(std::strtof(argv[++i], nullptr), 0.0f, 1.0f);
        } else if (!std::strcmp(argv[i], "--scissor-doors")) {
            o.scissorDoors = true;
        } else if (!std::strcmp(argv[i], "--occupied-car") && i + 1 < argc) {
            o.occupiedCar = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--semi") && i + 1 < argc) {
            // A semi: the tractor with trailer K (0 dry van, 1 tanker, 2 flatbed), the player at the wheel.
            o.semi = int(std::strtol(argv[++i], nullptr, 10));
            o.drive = sandbox::carModelWithLivery(sandbox::Livery::SemiTractor);
        } else if (!std::strcmp(argv[i], "--dive") && i + 1 < argc) {
            o.dive = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--lever") && i + 2 < argc) {
            const int n = std::atoi(argv[++i]);
            o.levers.push_back({n, std::strtof(argv[++i], nullptr)});
        } else if (!std::strcmp(argv[i], "--levers-from") && i + 1 < argc) {
            o.leversFrom = std::atol(argv[++i]);
        } else if (!std::strcmp(argv[i], "--throttle") && i + 1 < argc) {
            o.throttle = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--texture-use") && i + 1 < argc) {
            o.textureUseSize = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--no-texture-streaming")) {
            o.noTextureStreaming = true;
#ifdef _WIN32
            _putenv_s("REDLINE_NO_TEXTURE_STREAMING", "1"); // (the renderer reads it when it starts)
#else
            setenv("REDLINE_NO_TEXTURE_STREAMING", "1", 1);
#endif
        } else if (!std::strcmp(argv[i], "--texture-use-height") && i + 1 < argc) {
            o.textureUseHeight = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--texture-use-bias") && i + 1 < argc) {
            o.textureUseBias = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--cruise") && i + 1 < argc) {
            o.cruiseKmh = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--steer") && i + 1 < argc) {
            o.steer = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--brake-at") && i + 1 < argc) {
            o.brakeAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--tyres-at") && i + 3 < argc) {
            o.tyresAt = std::strtol(argv[++i], nullptr, 10);
            o.tyresMask = int(std::strtol(argv[++i], nullptr, 10));
            o.tyresState = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--handbrake-at") && i + 1 < argc) {
            o.handbrakeAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--enter-at") && i + 1 < argc) {
            for (char* p = argv[++i]; *p;) {
                o.enterAt.push_back(std::strtol(p, &p, 10));
                if (*p == ',')
                    ++p;
                else
                    break;
            }
        } else if (!std::strcmp(argv[i], "--fly-at") && i + 1 < argc) {
            o.flyAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--land-at") && i + 1 < argc) {
            o.landAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--teleport-at") && i + 3 < argc) {
            o.teleportAt = std::strtol(argv[++i], nullptr, 10);
            o.teleportTo.x = std::strtof(argv[++i], nullptr);
            o.teleportTo.y = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--bench") && i + 1 < argc) {
            o.benchPath = argv[++i];
        } else if (!std::strcmp(argv[i], "--world-detail") && i + 1 < argc) {
            o.worldDetail = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--cpu-skinning")) {
            o.gpuSkinning = false;
        } else if (!std::strcmp(argv[i], "--no-anim-lod")) {
            o.animationLod = false;
        } else if (!std::strcmp(argv[i], "--no-instancing")) {
            o.instancing = false;
        } else if (!std::strcmp(argv[i], "--no-clutter")) {
            o.clutter = false;
        } else if (!std::strcmp(argv[i], "--no-probe")) {
            o.probe = false;
        } else if (!std::strcmp(argv[i], "--no-bounce")) {
            o.bounce = false;
        } else if (!std::strcmp(argv[i], "--no-live-stats")) {
            o.liveStats = false;
        } else if (!std::strcmp(argv[i], "--no-occlusion")) {
            o.occlusion = false;
        } else if (!std::strcmp(argv[i], "--no-clusters")) {
            o.clusters = false;
        } else if (!std::strcmp(argv[i], "--pbr-range")) {
            o.pbrRange = true;
        } else if (!std::strcmp(argv[i], "--debug-view") && i + 1 < argc) {
            o.debugView = std::clamp(int(std::strtol(argv[++i], nullptr, 10)), 0, 6);
        } else if (!std::strcmp(argv[i], "--no-gpu-culling")) {
            o.gpuCulling = false;
        } else if (!std::strcmp(argv[i], "--neon-demo")) {
            o.neonDemo = true;
        } else if (!std::strcmp(argv[i], "--no-taa")) {
            o.temporalAA = false;
        } else if (!std::strcmp(argv[i], "--no-auto-exposure")) {
            o.autoExposure = false;
        } else if (!std::strcmp(argv[i], "--no-grade")) {
            o.grade = false;
        } else if (!std::strcmp(argv[i], "--strong-colours")) {
            o.strongColours = true;
        } else if (!std::strcmp(argv[i], "--motion-blur") && i + 1 < argc) {
            o.motionBlur = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--film-look") && i + 1 < argc) {
            o.filmLook = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--no-lens")) {
            o.lens = false;
        } else if (!std::strcmp(argv[i], "--no-volumetrics")) {
            o.volumetrics = false;
        } else if (!std::strcmp(argv[i], "--no-grime")) {
            o.grime = false;
        } else if (!std::strcmp(argv[i], "--no-hud")) {
            o.noHud = true; // a clean picture
        } else if (!std::strcmp(argv[i], "--ray-tracing")) {
            o.rayTracing = true;
        } else if (!std::strcmp(argv[i], "--no-vrs")) {
            o.noVrs = true;
        } else if (!std::strcmp(argv[i], "--police-lights") && i + 1 < argc) {
            o.policeLights = std::clamp(std::strtof(argv[++i], nullptr), 0.0f, 3.0f);
        } else if (!std::strcmp(argv[i], "--reflection-strength") && i + 1 < argc) {
            o.reflectionStrength = std::clamp(std::strtof(argv[++i], nullptr), 0.0f, 2.0f);
        } else if (!std::strcmp(argv[i], "--local-exposure") && i + 1 < argc) {
            o.localExposure = std::clamp(std::atoi(argv[++i]), 0, 3);
        } else if (!std::strcmp(argv[i], "--show-local-exposure")) {
            o.showLocalExposure = true;
        } else if (!std::strcmp(argv[i], "--render-scale") && i + 1 < argc) {
            o.renderScale = std::clamp(std::strtof(argv[++i], nullptr), 0.5f, 1.0f);
        } else if (!std::strcmp(argv[i], "--crash-test") && i + 1 < argc) {
            o.crashTest = argv[++i];
        } else if (!std::strcmp(argv[i], "--frame-gen") && i + 1 < argc) {
            o.frameGen = std::clamp(int(std::strtol(argv[++i], nullptr, 10)), 1, 4);
        } else if (!std::strcmp(argv[i], "--reflex") && i + 1 < argc) {
            o.reflex = std::clamp(int(std::strtol(argv[++i], nullptr, 10)), 0, 2);
        } else if (!std::strcmp(argv[i], "--dlss") && i + 1 < argc) {
            static const char* const names[] = {"off", "dlaa", "quality", "balanced", "performance", "ultra"};
            const char* v = argv[++i];
            o.dlss = std::clamp(int(std::strtol(v, nullptr, 10)), 0, 5);
            for (int m = 0; m < 6; ++m)
                if (!std::strcmp(v, names[m]))
                    o.dlss = m;
        } else if (!std::strcmp(argv[i], "--rain") && i + 1 < argc) {
            o.rain = std::clamp(std::strtof(argv[++i], nullptr), 0.0f, 1.0f);
            o.wet = o.rain > 0.0f;
        } else if (!std::strcmp(argv[i], "--grime") && i + 1 < argc) {
            o.grimeStrength = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--dof") && i + 2 < argc) {
            o.dofFocus = std::strtof(argv[++i], nullptr);
            o.dofAperture = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--bench-flythrough")) {
            o.benchFlythrough = true;
        } else if (!std::strcmp(argv[i], "--bench-label") && i + 1 < argc) {
            o.benchLabel = argv[++i];
        } else if (!std::strcmp(argv[i], "--settle") && i + 1 < argc) {
            o.settle = float(std::atof(argv[++i]));
        } else if (!std::strcmp(argv[i], "--warmup") && i + 1 < argc) {
            o.warmup = std::strtol(argv[++i], nullptr, 10);
        } else {
            matched = false;
        }
        // Split into a few chains: MSVC allows at most 128 nested blocks (C1061), and every "else if" nests one.
        if (matched)
            continue;
        matched = true;
        if (!std::strcmp(argv[i], "--lineup") && i + 1 < argc) {
            for (const char* c = argv[++i]; *c;) {
                char* end = nullptr;
                o.lineup.push_back(int(std::strtol(c, &end, 10)));
                c = *end == ',' ? end + 1 : end;
                if (end == c && *c) break;
            }
            if (i + 2 < argc && argv[i + 1][0] != '-') {
                o.lineupDistance = std::strtof(argv[++i], nullptr);
                o.lineupHeight = std::strtof(argv[++i], nullptr);
            }
        } else if (!std::strcmp(argv[i], "--lineup-grips") && i + 1 < argc) {
            o.lineupGrips = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--demolish") && i + 1 < argc) {
            o.demolishAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--meltdown") && i + 1 < argc) {
            o.meltdownAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--meltdown-skip") && i + 1 < argc) {
            o.meltdownSkip = std::max(0.0f, std::strtof(argv[++i], nullptr));
        } else if (!std::strcmp(argv[i], "--meltdown-speed") && i + 1 < argc) {
            o.meltdownSpeed = std::max(0.1f, std::strtof(argv[++i], nullptr));
        } else if (!std::strcmp(argv[i], "--pump-fire") && i + 1 < argc) {
            o.pumpFireAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--tower-fire") && i + 2 < argc) {
            o.towerFireAt = std::strtol(argv[++i], nullptr, 10);
            o.towerFireFloor = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--house-fire") && i + 1 < argc) {
            o.houseFireAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--fire-speed") && i + 1 < argc) {
            o.fireTimeScale = std::max(0.1f, std::strtof(argv[++i], nullptr));
        } else if (!std::strcmp(argv[i], "--aurora") && i + 1 < argc) {
            o.aurora = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--clouds") && i + 1 < argc) {
            o.cloudCover = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--cirrus") && i + 1 < argc) {
            o.cirrus = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--cloud-banks") && i + 1 < argc) {
            o.cloudBanks = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--into-cloud")) {
            o.intoCloud = true;
        } else if (!std::strcmp(argv[i], "--low-deck") && i + 1 < argc) {
            o.lowDeck = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--lens-water") && i + 1 < argc) {
            o.lensWater = std::clamp(std::strtof(argv[++i], nullptr), 0.0f, 1.0f);
            if (i + 1 < argc && argv[i + 1][0] != '-')
                o.lensStreak = std::clamp(std::strtof(argv[++i], nullptr), 0.0f, 1.0f);
        } else if (!std::strcmp(argv[i], "--cloud-flight") && i + 1 < argc) {
            o.cloudFlight = std::clamp(int(std::strtol(argv[++i], nullptr, 10)), 0, 2);
            o.intoCloud = true;
        } else if (!std::strcmp(argv[i], "--no-smoke-volumes")) {
            o.volumetricSmoke = false;
        } else if (!std::strcmp(argv[i], "--no-clouds")) {
            o.volumetricClouds = false;
        } else if (!std::strcmp(argv[i], "--shadows") && i + 1 < argc) {
            o.shadows = std::clamp(int(std::strtol(argv[++i], nullptr, 10)), 0, 4);
        } else if (!std::strcmp(argv[i], "--cloud-quality") && i + 1 < argc) {
            o.cloudQuality = std::clamp(int(std::strtol(argv[++i], nullptr, 10)), 0, 3);
        } else if (!std::strcmp(argv[i], "--vehicle-showroom")) {
            o.vehicleShowroom = true;
            if (i + 1 < argc && argv[i + 1][0] != '-')
                o.vehicleShowroomRow = argv[++i];
        } else if (!std::strcmp(argv[i], "--showroom")) {
            o.showroom = true;
        } else if (!std::strcmp(argv[i], "--one-offs")) {
            o.showroom = o.oneOffRow = true;
        } else if (!std::strcmp(argv[i], "--new-set")) {
            o.showroom = o.oneOffRow = o.newSetRow = true;
        } else if (!std::strcmp(argv[i], "--show-lights")) {
            o.showLights = true;
        } else if (!std::strcmp(argv[i], "--show-only") && i + 1 < argc) {
            o.showOnly = std::atoi(argv[++i]);
        } else if (!std::strcmp(argv[i], "--walk-in-deck") && i + 1 < argc) {
            o.walkInDeck = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--walk-in-at") && i + 2 < argc) {
            o.walkInX = float(std::atof(argv[++i]));
            o.walkInY = float(std::atof(argv[++i]));
        } else if (!std::strcmp(argv[i], "--walk-in") && i + 2 < argc) {
            o.walkInZ = float(std::atof(argv[++i]));
            o.walkInYaw = float(std::atof(argv[++i]));
        } else if (!std::strcmp(argv[i], "--show-slug") && i + 1 < argc) {
            o.showSlug = argv[++i];
        } else if (!std::strcmp(argv[i], "--show-colour") && i + 3 < argc) {
            o.showColour.r = std::strtof(argv[++i], nullptr);
            o.showColour.g = std::strtof(argv[++i], nullptr);
            o.showColour.b = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--show-paint") && i + 1 < argc) {
            o.showPaint = std::atoi(argv[++i]);
        } else if (!std::strcmp(argv[i], "--open-up")) {
            o.oneOffOpen = true;
        } else if (!std::strcmp(argv[i], "--open-doors") && i + 1 < argc) {
            o.openDoors = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--crash-demo") && i + 1 < argc) {
            o.crashDemo = std::strtol(argv[++i], nullptr, 10);
            if (i + 1 < argc && !std::strcmp(argv[i + 1], "close")) {
                o.crashClose = true; // (an option of --crash-demo, not its own flag: MSVC caps an else-if chain)
                ++i;
            }
        } else if (!std::strcmp(argv[i], "--gpu-profile") && i + 1 < argc) {
            o.gpuProfile = int(std::strtol(argv[++i], nullptr, 10));
            if (o.gpuProfile != 1060) {
                std::fprintf(stderr, "--gpu-profile: only 1060 is known (the minimum card)\n");
                o.gpuProfile = 0;
            }
        } else if (!std::strcmp(argv[i], "--preset") && i + 1 < argc) {
            o.preset = std::clamp(int(std::strtol(argv[++i], nullptr, 10)), 0, 3);
        } else if (!std::strcmp(argv[i], "--hidden")) {
            o.hidden = true;
        } else if (!std::strcmp(argv[i], "--mute")) {
            o.mute = true;
        } else if (!std::strcmp(argv[i], "--audio-demo") && i + 1 < argc) {
            o.audioDemo = argv[++i];
        } else if ((!std::strcmp(argv[i], "--acoustics-demo") || !std::strcmp(argv[i], "--acoustics-demo-phones") ||
                    !std::strcmp(argv[i], "--pathing-demo") || !std::strcmp(argv[i], "--pathing-demo-phones") ||
                    !std::strcmp(argv[i], "--sound-gaps-demo") || !std::strcmp(argv[i], "--music-demo")) && i + 1 < argc) {
            // (one branch for these: MSVC's nesting limit, see PR 53)
            if (!std::strcmp(argv[i], "--music-demo")) {
                o.musicDemo = argv[++i];
            } else if (!std::strcmp(argv[i], "--sound-gaps-demo")) {
                o.soundGapsDemo = argv[++i];
            } else {
                o.acousticsDemoPhones = !std::strcmp(argv[i], "--acoustics-demo-phones") || !std::strcmp(argv[i], "--pathing-demo-phones");
                o.pathingDemo = !std::strncmp(argv[i], "--pathing", 9);
                o.acousticsDemo = argv[++i];
            }
        } else if (!std::strcmp(argv[i], "--gun-audio-demo") && i + 1 < argc) {
            o.gunAudioDemo = argv[++i];
        } else if (!std::strcmp(argv[i], "--weapon") && i + 1 < argc) {
            o.weapon = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--notraffic")) {
            o.traffic = false;
        } else if (!std::strcmp(argv[i], "--noparked")) {
            o.parked = false;
        } else if (!std::strcmp(argv[i], "--nopeople")) {
            o.people = false;
        } else if (!std::strcmp(argv[i], "--no-life")) {
            o.life = false;
        } else if (!std::strcmp(argv[i], "--crime-scene") && i + 1 < argc) {
            o.crimeScene = std::atoi(argv[++i]);
        } else if (!std::strcmp(argv[i], "--memorial") && i + 1 < argc) {
            o.memorial = std::atoi(argv[++i]);
        } else if (!std::strcmp(argv[i], "--funeral") && i + 1 < argc) {
            o.funeral = std::atoi(argv[++i]);
        } else if ((!std::strcmp(argv[i], "--feud") || !std::strcmp(argv[i], "--feud-blows")) && i + 1 < argc) {
            o.feudBlows = !std::strcmp(argv[i], "--feud-blows");
            o.feud = std::atoi(argv[++i]);
        } else if (!std::strcmp(argv[i], "--pistol")) {
            o.weapon = 3;
        } else if (!std::strcmp(argv[i], "--aim")) {
            o.aim = true;
        } else if (!std::strcmp(argv[i], "--fire-at") && i + 1 < argc) {
            o.fireAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--fight-demo") && i + 2 < argc) {
            o.fightDemo = std::atoi(argv[++i]);
            o.fightDemoAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--fight-style") && i + 1 < argc) {
            o.fightStyle = std::atoi(argv[++i]);
        } else if ((!std::strcmp(argv[i], "--punch-at") || !std::strcmp(argv[i], "--kick-at") || !std::strcmp(argv[i], "--grab-at") ||
                    !std::strcmp(argv[i], "--guard-at")) && i + 2 < argc) {
            const char k = argv[i][2];
            long& at = k == 'p' ? o.punchAt : k == 'k' ? o.kickAt : k == 'g' && argv[i][3] == 'r' ? o.grabAt : o.guardAt;
            long& len = k == 'p' ? o.punchFor : k == 'k' ? o.kickFor : k == 'g' && argv[i][3] == 'r' ? o.grabFor : o.guardFor;
            at = std::strtol(argv[++i], nullptr, 10);
            len = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--fire-for") && i + 1 < argc) {
            o.fireFor = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--dummies")) {
            o.dummies = true;
        } else if (!std::strcmp(argv[i], "--army-air") && i + 1 < argc) {
            o.armyAirAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--army-roadblock") && i + 2 < argc) {
            o.armyBlockAt = std::strtol(argv[++i], nullptr, 10);
            o.armyBlockBlocks = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--skyscraper") && i + 2 < argc) {
            o.skyscraperAt = std::strtol(argv[++i], nullptr, 10);
            o.skyscraperHow = argv[++i];
        } else if (!std::strcmp(argv[i], "--skyscraper-storey") && i + 1 < argc) {
            o.skyscraperStorey = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--span-collapse") && i + 2 < argc) {
            o.spanAt = std::strtol(argv[++i], nullptr, 10);
            o.spanBridge = !std::strcmp(argv[++i], "bridge");
        } else if (!std::strcmp(argv[i], "--crater") && i + 4 < argc) {
            o.craterAt = std::strtol(argv[++i], nullptr, 10);
            o.craterSpot.x = std::strtof(argv[++i], nullptr);
            o.craterSpot.y = std::strtof(argv[++i], nullptr);
            o.craterKg = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--facade-blast") && i + 2 < argc) {
            o.facadeAt = std::strtol(argv[++i], nullptr, 10);
            o.facadeKg = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--crater-stage") && i + 1 < argc) {
            o.craterStage = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--boost-at") && i + 1 < argc) {
            o.boostAt = std::strtol(argv[++i], nullptr, 10);
        } else {
            matched = false;
        }
        // Two chains, not one: MSVC limits how deeply if/else can nest (C1061).
        if (matched)
            continue;
        if (!std::strcmp(argv[i], "--map-at") && i + 1 < argc) {
            o.mapAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--map-view") && i + 3 < argc) {
            o.hasMapView = true;
            for (float& v : o.mapView)
                v = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--map-3d")) {
            o.map3d = true;
        } else if (!std::strcmp(argv[i], "--map-no-fog")) {
            o.mapNoFog = true;
        } else if (!std::strcmp(argv[i], "--map-reveal")) {
            o.mapReveal = true;
        } else if (!std::strcmp(argv[i], "--map-theme") && i + 1 < argc) {
            const char* t = argv[++i]; // 0..2, or day / pale / night
            o.mapTheme = !std::strcmp(t, "day") ? 0 : !std::strcmp(t, "pale") ? 1 : !std::strcmp(t, "night") ? 2 : int(std::strtol(t, nullptr, 10));
        } else if (!std::strcmp(argv[i], "--map-tab") && i + 1 < argc) {
            o.mapTab = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--map-yaw") && i + 1 < argc) {
            o.mapYaw = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--map-cursor") && i + 2 < argc) {
            o.hasMapCursor = true;
            for (float& v : o.mapCursor)
                v = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--hud-demo")) {
            o.hudDemo = true;
        } else if (!std::strcmp(argv[i], "--die-at") && i + 1 < argc) {
            o.dieAt = std::atol(argv[++i]);
        } else if (!std::strcmp(argv[i], "--popup-demo") && i + 1 < argc) {
            o.popupDemo = std::atol(argv[++i]);
        } else if (!std::strcmp(argv[i], "--minimap-3d")) {
            o.minimap3d = true;
        } else if (!std::strcmp(argv[i], "--waypoint") && i + 2 < argc) {
            o.hasWaypoint = true;
            for (float& v : o.waypoint)
                v = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--pool-demo") && i + 1 < argc) {
            o.poolDemoAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--darts-demo") && i + 1 < argc) {
            o.dartsDemoAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--golf-demo") && i + 2 < argc) {
            o.golfDemoAt = std::strtol(argv[++i], nullptr, 10);
            o.golfDemoHole = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--golf-putt") && i + 1 < argc) {
            o.golfPuttAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--cage-demo") && i + 2 < argc) {
            o.cageDemoAt = std::strtol(argv[++i], nullptr, 10);
            o.cageDemoCage = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--cage-swing") && i + 1 < argc) {
            o.cageSwingAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--skate-demo") && i + 2 < argc) {
            o.skateDemoAt = std::strtol(argv[++i], nullptr, 10);
            o.skateDemoLine = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--kart-demo") && i + 2 < argc) {
            o.kartDemoAt = std::strtol(argv[++i], nullptr, 10);
            o.kartDemoSeconds = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--chess-demo") && i + 1 < argc) {
            o.chessDemoAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--bags-demo") && i + 1 < argc) {
            o.bagsDemoAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--bags-toss") && i + 1 < argc) {
            o.bagsTossAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--bar-dice-demo") && i + 1 < argc) {
            o.barDiceDemoAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--shuffle-demo") && i + 1 < argc) {
            o.shuffleDemoAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--shuffle-shoot") && i + 1 < argc) {
            o.shuffleShootAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--shuffle-power") && i + 1 < argc) {
            o.shuffleHold = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--darts-throw") && i + 1 < argc) {
            o.dartsThrowAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--pool-shoot") && i + 1 < argc) {
            o.poolShootAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--pool-aim") && i + 1 < argc) {
            o.poolAim = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--place") && i + 1 < argc) {
            o.place = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--fresh")) {
            o.freshGame = true;
        } else if (!std::strcmp(argv[i], "--mission") && i + 1 < argc) {
            o.mission = argv[++i];
        } else if (!std::strcmp(argv[i], "--new-story")) {
            o.newStory = true;
        } else if (!std::strcmp(argv[i], "--story-set") && i + 2 < argc) {
            const std::string key = argv[++i];
            o.storyFlags.push_back({key, int(std::strtol(argv[++i], nullptr, 10))});
        } else if (!std::strcmp(argv[i], "--mission-autoplay")) {
            o.missionAutoplay = true;
        } else if (!std::strcmp(argv[i], "--choose") && i + 1 < argc) {
            o.missionAnswer = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--own-homes")) {
            o.ownHomes = true;
        } else if (!std::strcmp(argv[i], "--body") && i + 1 < argc) {
            o.bodyCommands = argv[++i];
        } else if (!std::strcmp(argv[i], "--vendor") && i + 1 < argc) {
            o.vendor = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--vendor-pick") && i + 1 < argc) {
            o.vendorPick = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--body-panel")) {
            o.bodyPanel = true;
        } else if (!std::strcmp(argv[i], "--nobody")) {
            o.nobody = true;
        } else if (!std::strcmp(argv[i], "--orbit") && i + 3 < argc) {
            for (float& v : o.orbit) v = std::strtof(argv[++i], nullptr);
            o.hasOrbit = true;
        } else if (!std::strcmp(argv[i], "--phone") && i + 1 < argc) {
            o.phoneAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--phone-app") && i + 1 < argc) {
            o.phoneApp = argv[++i];
        } else if (!std::strcmp(argv[i], "--gig") && i + 1 < argc) {
            o.gigApp = argv[++i];
        } else if (!std::strcmp(argv[i], "--gig-accept") && i + 1 < argc) {
            o.gigAcceptAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--bounty-board") && i + 1 < argc) {
            o.bountyBoardAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--bounty-take") && i + 1 < argc) {
            o.bountyTakeAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--repo-board") && i + 1 < argc) {
            o.repoBoardAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--repo-take") && i + 1 < argc) {
            o.repoTakeAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--tow-demo") && i + 1 < argc) {
            o.towDemoAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--phone-shoot") && i + 1 < argc) {
            o.phoneShootAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--phone-then") && i + 2 < argc) {
            o.phoneThenApp = argv[++i];
            o.phoneThenAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--phone-pose") && i + 1 < argc) {
            o.phonePose = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--phone-filter") && i + 1 < argc) {
            o.phoneFilter = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--phone-ring") && i + 1 < argc) {
            o.phoneRingAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--phone-answer")) {
            o.phoneAnswer = true;
        } else if (!std::strcmp(argv[i], "--phone-911") && i + 2 < argc) {
            o.phone911 = int(std::strtol(argv[++i], nullptr, 10));
            o.phone911At = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--emote") && i + 2 < argc) {
            o.emote = std::strtol(argv[++i], nullptr, 10);
            o.emoteAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--vehicle-menu") && i + 3 < argc) {
            o.vehicleMenuAt = std::strtol(argv[++i], nullptr, 10);
            o.vehicleMenuPage = int(std::strtol(argv[++i], nullptr, 10));
            o.vehicleMenuTile = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--vehicle-command") && i + 2 < argc) {
            const long at = std::strtol(argv[++i], nullptr, 10);
            o.vehicleCommands.emplace_back(at, argv[++i]);
        } else if (!std::strcmp(argv[i], "--wheel-at") && i + 1 < argc) {
            o.wheelAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--icon-sheet")) {
            o.iconSheet = true;
        } else if (!std::strcmp(argv[i], "--grid-at") && i + 1 < argc) {
            o.gridAt = std::strtol(argv[++i], nullptr, 10);
            if (i + 1 < argc && argv[i + 1][0] != '-')
                o.gridSlot = int(std::strtol(argv[++i], nullptr, 10));
            if (i + 1 < argc && argv[i + 1][0] != '-')
                o.gridTab = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--shove-at") && i + 2 < argc) {
            o.shoveAt = std::strtol(argv[++i], nullptr, 10);
            o.shoveStrength = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--shoot-ped-at") && i + 2 < argc) {
            o.shootPedAt = std::strtol(argv[++i], nullptr, 10);
            o.shootSeverity = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--shove-player-at") && i + 2 < argc) {
            o.shovePlayerAt = std::strtol(argv[++i], nullptr, 10);
            o.shovePlayerStrength = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--noambient")) {
            o.ambient = false;
        } else if (!std::strcmp(argv[i], "--hour") && i + 1 < argc) {
            o.hour = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--scene") && i + 2 < argc) {
            o.sceneKind = int(std::strtol(argv[++i], nullptr, 10));
            o.sceneAt = std::strtol(argv[++i], nullptr, 10);
        } else {
            matched = false;
        }
        // Split into a few chains: MSVC allows at most 128 nested blocks (C1061), and every "else if" nests one.
        if (matched)
            continue;
        matched = true;
        if (!std::strcmp(argv[i], "--furniture-room") && i + 1 < argc) {
            o.furnitureRoom = argv[++i];
        } else if (!std::strcmp(argv[i], "--furniture-copies") && i + 1 < argc) {
            o.furnitureCopies = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--furniture-open") && i + 1 < argc) {
            o.furnitureOpen = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--furniture-view") && i + 3 < argc) {
            for (float& v : o.furnitureView)
                v = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--furniture-folder") && i + 1 < argc) {
            o.furnitureFolder = argv[++i];
        } else if (!std::strcmp(argv[i], "--place-room") && i + 1 < argc) {
            o.placeRoom = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--indoor-key") && i + 1 < argc) {
            o.indoorKey = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--furnish") && i + 1 < argc) {
            std::istringstream ids(argv[++i]);
            for (std::string id; std::getline(ids, id, ',');)
                o.furnish.push_back(id);
        } else if (!std::strcmp(argv[i], "--furnish-file") && i + 1 < argc) {
            o.furnishFile = argv[++i];
        } else if (!std::strcmp(argv[i], "--visit")) {
            o.visit = true;
        } else if (!std::strcmp(argv[i], "--sit-on") && i + 1 < argc) {
            o.sitOn = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--furniture-bench")) {
            o.furnitureBench = true;
            o.frames = 1000000;
        } else if (!std::strcmp(argv[i], "--furniture-shoot") && i + 1 < argc) {
            o.furnitureShoot = argv[++i];
            o.frames = 1000000; // a test run: fixed steps; the shoot itself ends it
        } else {
            matched = false;
        }
        if (matched)
            continue;
        matched = true;
        if (!std::strcmp(argv[i], "--weather") && i + 1 < argc) {
            o.weather = argv[++i];
        } else if (!std::strcmp(argv[i], "--storm-here")) {
            o.stormHere = 1;
        } else if (!std::strcmp(argv[i], "--sea") && i + 1 < argc) {
            o.seaWind = std::max(0.0f, std::strtof(argv[++i], nullptr));
            if (i + 1 < argc && argv[i + 1][0] != '-')
                o.seaFrom = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--swim")) {
            o.swim = true;
        } else if (!std::strcmp(argv[i], "--boat-holes") && i + 1 < argc) {
            o.boatHoles = std::max(std::atoi(argv[++i]), 0);
        } else if (!std::strcmp(argv[i], "--no-boat-traffic")) {
            o.boatTraffic = false;
        } else if (!std::strcmp(argv[i], "--aircraft") && i + 1 < argc) {
            o.aircraft = argv[++i];
        } else if (!std::strcmp(argv[i], "--aircraft-at") && i + 3 < argc) {
            o.aircraftAt.x = std::strtof(argv[++i], nullptr);
            o.aircraftAt.y = std::strtof(argv[++i], nullptr);
            o.aircraftAt.z = std::strtof(argv[++i], nullptr);
            o.aircraftAtSet = true;
        } else if (!std::strcmp(argv[i], "--aircraft-seat") && i + 1 < argc) {
            o.aircraftSeat = argv[++i];
        } else if (!std::strcmp(argv[i], "--aircraft-stand") && i + 3 < argc) {
            o.aircraftStand.x = std::strtof(argv[++i], nullptr);
            o.aircraftStand.y = std::strtof(argv[++i], nullptr);
            o.aircraftStand.z = std::strtof(argv[++i], nullptr);
            o.aircraftStandSet = true;
        } else if (!std::strcmp(argv[i], "--aircraft-fly") && i + 2 < argc) {
            o.aircraftFly.x = std::strtof(argv[++i], nullptr);
            o.aircraftFly.y = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--aircraft-cam") && i + 5 < argc) {
            for (float& v : o.aircraftCam)
                v = std::strtof(argv[++i], nullptr);
            o.aircraftCamSet = true;
        } else if (!std::strcmp(argv[i], "--aircraft-pilot")) {
            o.aircraftPilot = true;
        } else if (!std::strcmp(argv[i], "--flight-throttle") && i + 1 < argc) {
            o.flightThrottle = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--flight-flaps") && i + 1 < argc) {
            o.flightFlaps = std::atoi(argv[++i]);
        } else if (!std::strcmp(argv[i], "--bike")) {
            o.bike = true;
            if (i + 1 < argc && argv[i + 1][0] != '-')
                o.bikeModel = argv[++i];
        } else if (!std::strcmp(argv[i], "--no-bike-docks")) {
            o.bikeDocks = false;
        } else if (!std::strcmp(argv[i], "--bike-siren")) {
            o.bikeSiren = true;
        } else if (!std::strcmp(argv[i], "--bike-lean") && i + 1 < argc) {
            o.bikeLean = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--bike-cam") && i + 4 < argc) {
            o.bikeCam = std::strtol(argv[++i], nullptr, 10);
            o.bikeCamDistance = std::strtof(argv[++i], nullptr);
            o.bikeCamAngle = std::strtof(argv[++i], nullptr);
            o.bikeCamHeight = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--bike-hop-at") && i + 1 < argc) {
            o.bikeHopAt = std::atoi(argv[++i]);
        } else if (!std::strcmp(argv[i], "--boat")) {
            o.boat = true;
            if (i + 1 < argc && argv[i + 1][0] != '-')
                o.boatModel = argv[++i];
        } else if (!std::strcmp(argv[i], "--supercell-here")) {
            o.stormHere = 2;
        } else if (!std::strcmp(argv[i], "--weather-speed") && i + 1 < argc) {
            o.weatherSpeed = std::max(0.0f, std::strtof(argv[++i], nullptr));
        } else if (!std::strcmp(argv[i], "--weather-freeze")) {
            o.weatherFreeze = true;
        } else if (!std::strcmp(argv[i], "--weather-skip") && i + 1 < argc) {
            o.weatherSkip = std::max(0.0f, std::strtof(argv[++i], nullptr));
        } else if (!std::strcmp(argv[i], "--gust") && i + 3 < argc) {
            o.gust = true;
            o.gustAt[0] = std::strtof(argv[++i], nullptr);
            o.gustAt[1] = std::strtof(argv[++i], nullptr);
            o.gustAt[2] = std::strtof(argv[++i], nullptr);
            if (i + 1 < argc && argv[i + 1][0] != '-')
                o.gustAt[3] = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--tornado") && i + 3 < argc) {
            o.tornado = true;
            o.tornadoAt[0] = std::strtof(argv[++i], nullptr);
            o.tornadoAt[1] = std::strtof(argv[++i], nullptr);
            o.tornadoAt[2] = std::strtof(argv[++i], nullptr);
            if (i + 1 < argc && argv[i + 1][0] != '-')
                o.tornadoAt[3] = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--flood")) {
            o.flood = 110.0f;
            if (i + 1 < argc && argv[i + 1][0] != '-')
                o.flood = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--flood-cut-pumps")) {
            o.floodNoPumps = true;
        } else if (!std::strcmp(argv[i], "--hail") && i + 1 < argc) {
            o.hail = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--strike") && i + 2 < argc) {
            o.strike = true;
            o.strikeAt[0] = std::strtof(argv[++i], nullptr);
            o.strikeAt[1] = std::strtof(argv[++i], nullptr);
            if (i + 1 < argc && argv[i + 1][0] != '-')
                o.strikeAt[2] = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--sirens")) {
            o.sirens = true;
        } else if (!std::strcmp(argv[i], "--fell-tree") && i + 1 < argc) {
            o.fellTreeAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--fell-pole") && i + 1 < argc) {
            o.fellPoleAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--month") && i + 1 < argc) {
            o.month = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--date") && i + 1 < argc) {
            if (!sandbox::weather::parseDate(argv[++i], o.date))
                redline::log::warn(std::string("--date: '") + argv[i] + "' isn't a date (try 01-20)");
        } else if (!std::strcmp(argv[i], "--frost") && i + 1 < argc) {
            o.frost = std::clamp(std::strtof(argv[++i], nullptr), 0.0f, 1.0f);
        } else if (!std::strcmp(argv[i], "--puddles") && i + 1 < argc) {
            o.puddles = std::clamp(std::strtof(argv[++i], nullptr), 0.0f, 1.0f);
        } else if (!std::strcmp(argv[i], "--mud") && i + 1 < argc) {
            o.mud = std::clamp(std::strtof(argv[++i], nullptr), 0.0f, 1.0f);
        } else if (!std::strcmp(argv[i], "--snow") && i + 1 < argc) {
            o.snow = std::max(0.0f, std::strtof(argv[++i], nullptr));
        } else if (!std::strcmp(argv[i], "--road-snow") && i + 1 < argc) {
            o.roadSnow = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--ice-run") && i + 1 < argc) {
            o.iceRun = std::clamp(std::strtof(argv[++i], nullptr), 0.0f, 3.0f);
        } else if (!std::strcmp(argv[i], "--ice") && i + 1 < argc) {
            o.ice = std::max(0.0f, std::strtof(argv[++i], nullptr));
        } else if (!std::strcmp(argv[i], "--cold") && i + 1 < argc) {
            o.cold = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--tracks-demo") && i + 2 < argc) {
            o.tracksDemo = true;
            o.tracksDemoAt.x = std::strtof(argv[++i], nullptr);
            o.tracksDemoAt.y = std::strtof(argv[++i], nullptr);
        } else if ((!std::strcmp(argv[i], "--rebuild") || !std::strcmp(argv[i], "--rebuild-gas")) && i + 2 < argc) {
            o.rebuildGas = !std::strcmp(argv[i], "--rebuild-gas");
            o.rebuildAt = std::strtol(argv[++i], nullptr, 10);
            o.rebuildStage = std::clamp(int(std::strtol(argv[++i], nullptr, 10)), 0, 6);
        } else if (!std::strcmp(argv[i], "--hero-collapse") && i + 1 < argc) {
            o.heroAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--hero-skip") && i + 1 < argc) {
            o.heroSkip = std::max(0.0f, std::strtof(argv[++i], nullptr));
        } else if (!std::strcmp(argv[i], "--build-speed") && i + 1 < argc) {
            o.buildSpeed = std::max(0.0f, std::strtof(argv[++i], nullptr));
        } else if (!std::strcmp(argv[i], "--go") && i + 2 < argc) {
            o.goX = std::strtof(argv[++i], nullptr);
            o.goZ = std::strtof(argv[++i], nullptr);
            o.hasGo = true;
        } else if (!std::strcmp(argv[i], "--city-cam") && i + 5 < argc) {
            o.cityCam = std::strtol(argv[++i], nullptr, 10);
            o.cityCamWho = int(std::strtol(argv[++i], nullptr, 10));
            o.cityCamDistance = std::strtof(argv[++i], nullptr);
            o.cityCamAngle = std::strtof(argv[++i], nullptr);
            o.cityCamHeight = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--dice") && i + 2 < argc) {
            o.diceAt = std::strtol(argv[++i], nullptr, 10);
            o.diceMode = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--encounter") && i + 2 < argc) {
            o.encounterKind = argv[++i];
            o.encounterAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--encounter-cam") && i + 2 < argc) {
            o.hasEncounterCam = true;
            for (float& v : o.encounterCam)
                v = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--no-encounters")) {
            o.noEncounters = true;
        } else if (!std::strcmp(argv[i], "--write-encounter-script") && i + 1 < argc) {
            o.writeEncounterScript = argv[++i];
        } else if (!std::strcmp(argv[i], "--loot-demo") && i + 1 < argc) {
            o.lootDemoAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--loot-demo-kind") && i + 1 < argc) {
            o.lootDemoKind = argv[++i];
        } else if (!std::strcmp(argv[i], "--dice-cam") && i + 3 < argc) {
            o.hasDiceCam = true;
            for (float& v : o.diceCam)
                v = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--city-crew") && i + 2 < argc) {
            o.cityCrew = int(std::strtol(argv[++i], nullptr, 10));
            o.cityCrewAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--hair-strands") && i + 1 < argc) {
            o.hairStrands = std::max(0, int(std::strtol(argv[++i], nullptr, 10)));
        } else if (!std::strcmp(argv[i], "--no-skin-detail")) {
            o.skinDetail = false;
        } else if (!std::strcmp(argv[i], "--face") && i + 1 < argc) {
            o.faceMood = argv[++i];
        } else if (!std::strcmp(argv[i], "--say") && i + 1 < argc) {
            o.say.push_back(argv[++i]);
        } else if (!std::strcmp(argv[i], "--outfit") && i + 1 < argc) {
            o.outfit = argv[++i];
        } else if (!std::strcmp(argv[i], "--grime-look") && i + 1 < argc) {
            o.grimeLook = argv[++i];
        } else if (!std::strcmp(argv[i], "--tattoo") && i + 2 < argc) {
            const int design = int(std::strtol(argv[++i], nullptr, 10));
            o.tattoos.push_back({design, int(std::strtol(argv[++i], nullptr, 10))});
        } else if (!std::strcmp(argv[i], "--player-cam-fov") && i + 1 < argc) {
            o.playerCamFov = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--player-cam") && i + 4 < argc) {
            o.playerCam = std::strtol(argv[++i], nullptr, 10);
            o.playerCamDistance = std::strtof(argv[++i], nullptr);
            o.playerCamAngle = std::strtof(argv[++i], nullptr);
            o.playerCamHeight = std::strtof(argv[++i], nullptr);
            if (i + 1 < argc && argv[i + 1][0] != '-')
                o.playerCamLook = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--animal-cam") && i + 4 < argc) {
            o.animalCam = std::strtol(argv[++i], nullptr, 10);
            o.animalCamDistance = std::strtof(argv[++i], nullptr);
            o.animalCamAngle = std::strtof(argv[++i], nullptr);
            o.animalCamHeight = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--ped-cam") && i + 4 < argc) {
            o.pedCam = std::strtol(argv[++i], nullptr, 10);
            o.pedCamDistance = std::strtof(argv[++i], nullptr);
            o.pedCamAngle = std::strtof(argv[++i], nullptr);
            o.pedCamHeight = std::strtof(argv[++i], nullptr);
        } else {
            matched = false;
        }
        // Split into a few chains: MSVC allows at most 128 nested blocks (C1061), and every "else if" nests one.
        if (matched)
            continue;
        if (!std::strcmp(argv[i], "--wanted") && i + 1 < argc) {
            o.wanted = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--gear-all")) {
            o.gearAll = true;
        } else if (!std::strcmp(argv[i], "--gear") && i + 1 < argc) {
            o.gearPick = argv[++i];
            o.gearAll = true;
        } else if (!std::strcmp(argv[i], "--gear-at") && i + 1 < argc) {
            o.gearAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--gear-raise") && i + 1 < argc) {
            o.gearRaise = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--gear-use") && i + 1 < argc) {
            o.gearUse = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--gear-wheel") && i + 1 < argc) {
            o.gearWheel = std::strtol(argv[++i], nullptr, 10);
            o.gearAll = true;
        } else if (!std::strcmp(argv[i], "--gear-look") && i + 2 < argc) {
            o.gearLook[0] = std::strtof(argv[++i], nullptr);
            o.gearLook[1] = std::strtof(argv[++i], nullptr);
            o.hasGearLook = true;
        } else if (!std::strcmp(argv[i], "--gear-mask") && i + 1 < argc) {
            o.gearMask = std::atoi(argv[++i]);
            o.gearAll = true;
        } else if (!std::strcmp(argv[i], "--car-fire-at") && i + 1 < argc) {
            o.carFireAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--cook-off-at") && i + 1 < argc) {
            o.cookOffAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--car-fires") && i + 1 < argc) {
            o.carFires = std::clamp(int(std::strtol(argv[++i], nullptr, 10)), 1, 64);
        } else if (!std::strcmp(argv[i], "--car-fire-age") && i + 1 < argc) {
            o.carFireAge = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--heat-test") && i + 1 < argc) {
            o.heatTest = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--car-fire-out")) {
            o.carFireOut = true;
        } else if (!std::strcmp(argv[i], "--injure-at") && i + 1 < argc) {
            o.injureAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--gore") && i + 1 < argc) {
            sandbox::gore::GoreLevel level;
            if (sandbox::gore::parseGoreLevel(argv[++i], level))
                o.goreLevel = int(level);
        } else if (!std::strcmp(argv[i], "--gore-demo") && i + 2 < argc) {
            o.goreDemo = int(std::strtol(argv[++i], nullptr, 10));
            o.goreDemoAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--gore-focus") && i + 1 < argc) {
            o.goreFocus = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--gore-cam") && i + 4 < argc) {
            o.goreCam = std::strtol(argv[++i], nullptr, 10);
            o.goreCamDistance = std::strtof(argv[++i], nullptr);
            o.goreCamAngle = std::strtof(argv[++i], nullptr);
            o.goreCamHeight = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--service-cam") && i + 5 < argc) {
            o.serviceCam = std::strtol(argv[++i], nullptr, 10);
            o.serviceCamWho = int(std::strtol(argv[++i], nullptr, 10));
            o.serviceCamDistance = std::strtof(argv[++i], nullptr);
            o.serviceCamAngle = std::strtof(argv[++i], nullptr);
            o.serviceCamHeight = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--no-patrols")) {
            o.noPatrols = true;
        } else if (!std::strcmp(argv[i], "--traffic-stop") && i + 1 < argc) {
            o.trafficStopAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--roadblock") && i + 2 < argc) {
            o.roadblockAt = std::strtol(argv[++i], nullptr, 10);
            o.roadblockBlocks = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--air") && i + 1 < argc) {
            o.airAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--air-cam") && i + 3 < argc) {
            o.airCam = true;
            for (float& v : o.airCamAt) v = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--speed-trap") && i + 2 < argc) {
            o.trapAt = std::strtol(argv[++i], nullptr, 10);
            o.trapBlocks = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--roadblock-spikes")) {
            o.roadblockSpikes = true;
        } else if (!std::strcmp(argv[i], "--roadblock-cam") && i + 4 < argc) {
            o.roadblockCam = true;
            for (float& v : o.roadblockCamAt) v = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--felony-stop") && i + 1 < argc) {
            o.trafficStopAt = std::strtol(argv[++i], nullptr, 10);
            o.felonyStop = true;
        } else if (!std::strcmp(argv[i], "--no-dash-cam")) {
            o.dashCam = false;
        } else if (!std::strcmp(argv[i], "--noservices")) {
            o.services = false;
        } else if (!std::strcmp(argv[i], "--collection") && i + 1 < argc) {
            o.collectionFound = std::atoi(argv[++i]);
        } else if (!std::strcmp(argv[i], "--noradio")) {
            o.radio = false;
        } else if (!std::strcmp(argv[i], "--subtitles")) {
            o.subtitles = true;
        } else if (!std::strcmp(argv[i], "--carry")) {
            o.carry = true;
        } else if (!std::strcmp(argv[i], "--radio-demo") && i + 1 < argc) {
            o.radioDemo = argv[++i];
        } else if (!std::strcmp(argv[i], "--stations-demo") && i + 1 < argc) {
            o.stationsDemo = argv[++i];
        } else if (!std::strcmp(argv[i], "--clock") && i + 1 < argc) {
            o.clock = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--nowildlife")) {
            o.wildlife = false;
        } else if (!std::strcmp(argv[i], "--poi") && i + 2 < argc) {
            o.poi = int(std::strtol(argv[++i], nullptr, 10));
            o.poiDistance = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--substation") && i + 2 < argc) {
            o.substation = int(std::strtol(argv[++i], nullptr, 10));
            o.substationDistance = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--blackout") && i + 1 < argc) {
            o.blackout = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--blow") && i + 1 < argc) {
            o.blow = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--crouch")) {
            o.crouch = true;
        } else if (!std::strcmp(argv[i], "--player-at") && i + 3 < argc) {
            for (float& v : o.playerAt) v = std::strtof(argv[++i], nullptr);
            o.hasPlayerAt = true;
        } else if (!std::strcmp(argv[i], "--player-from") && i + 1 < argc) {
            o.playerFrom = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--animals") && i + 1 < argc) {
            o.animals = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--animals-page") && i + 1 < argc) {
            o.animalsPage = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--snake") && i + 2 < argc) {
            o.snakeKind = int(std::strtol(argv[++i], nullptr, 10));
            o.snakeDistance = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--birds") && i + 3 < argc) {
            o.birdKind = int(std::strtol(argv[++i], nullptr, 10));
            o.birdCount = int(std::strtol(argv[++i], nullptr, 10));
            o.birdDistance = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--herd") && i + 3 < argc) {
            o.herdSpecies = int(std::strtol(argv[++i], nullptr, 10));
            o.herdCount = int(std::strtol(argv[++i], nullptr, 10));
            o.herdDistance = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--legend") && i + 2 < argc) {
            o.legend = int(std::strtol(argv[++i], nullptr, 10));
            o.legendDistance = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--sense")) {
            o.sense = true;
        } else if (!std::strcmp(argv[i], "--press-e-at") && i + 1 < argc) {
            o.pressEAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--hold-e-from") && i + 1 < argc) {
            o.holdEFrom = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--store-pick-at") && i + 2 < argc) {
            o.storePickAt = std::strtol(argv[++i], nullptr, 10);
            o.storePick = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--licence")) {
            o.licence = true;
        } else if (!std::strcmp(argv[i], "--pose")) {
            o.pose = true;
        } else if (!std::strcmp(argv[i], "--look-at-animal")) {
            o.lookAtAnimal = true;
        } else if (!std::strcmp(argv[i], "--skip-menu")) {
            o.skipMenu = true;
        } else if (!std::strcmp(argv[i], "--title-at") && i + 1 < argc) {
            o.titleAt = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--srl-out") && i + 1 < argc) {
            o.srlOut = argv[++i];
        } else if (!std::strcmp(argv[i], "--menu") && i + 1 < argc) {
            o.menu = argv[++i];
        } else if (!std::strcmp(argv[i], "--settings-tab") && i + 1 < argc) {
            o.settingsTab = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--menu-row") && i + 1 < argc) {
            o.menuRow = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--menu-time") && i + 1 < argc) {
            o.menuTime = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--menu-audio-demo") && i + 1 < argc) {
            o.menuAudioDemo = argv[++i];
        } else if (!std::strcmp(argv[i], "--world-audio-demo") && i + 1 < argc) {
            o.worldAudioDemo = argv[++i];
        } else if (!std::strcmp(argv[i], "--dev-test") && i + 2 < argc) {
            o.devTest = argv[++i];
            o.devTestAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--write-handling") && i + 1 < argc) {
            o.writeHandling = argv[++i];
        } else if (!std::strcmp(argv[i], "--write-population") && i + 1 < argc) {
            o.writePopulation = argv[++i];
        } else if (!std::strcmp(argv[i], "--export-car-designs") && i + 1 < argc) {
            o.exportCarDesigns = argv[++i];
        } else if (!std::strcmp(argv[i], "--greet-at") && i + 1 < argc) {
            o.greetAt = std::atoi(argv[++i]);
        } else if (!std::strcmp(argv[i], "--needle-at") && i + 1 < argc) {
            o.greetAt = std::atoi(argv[++i]);
            o.greetNeedle = true;
        } else if (!std::strcmp(argv[i], "--settings-file") && i + 1 < argc) {
            o.settingsFile = argv[++i];
        } else if (!std::strcmp(argv[i], "--fell-trees") && i + 1 < argc) {
            o.fellAt = std::strtol(argv[++i], nullptr, 10);
        } else {
            matched = false;
        }
        if (matched)
            continue;
        // Chain 5 (seasons S10+; MSVC's 128 nested blocks).
        if (!std::strcmp(argv[i], "--hydrants") && i + 1 < argc) {
            o.hydrants = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--leaves") && i + 1 < argc) {
            o.leaves = std::clamp(std::strtof(argv[++i], nullptr), 0.0f, 1.0f);
        } else if (!std::strcmp(argv[i], "--green-river") && i + 1 < argc) {
            o.greenRiver = std::clamp(std::strtof(argv[++i], nullptr), 0.0f, 1.0f);
        } else if (!std::strcmp(argv[i], "--fireworks") && i + 1 < argc) {
            o.fireworks = std::max(0.0f, std::strtof(argv[++i], nullptr));
        } else if (!std::strcmp(argv[i], "--year") && i + 1 < argc) {
            o.year = std::clamp(int(std::strtol(argv[++i], nullptr, 10)), 0, 2026);
        } else if (!std::strcmp(argv[i], "--start-date") && i + 1 < argc) {
            o.startDate = argv[++i];
        } else if (!std::strcmp(argv[i], "--did") && i + 1 < argc) {
            o.did = argv[++i];
        } else if (!std::strcmp(argv[i], "--paper")) {
            o.paper = true;
        } else if (!std::strcmp(argv[i], "--jump-to") && i + 1 < argc) {
            o.jumpTo = argv[++i];
        } else if (!std::strcmp(argv[i], "--hover-at") && i + 1 < argc) {
            o.hoverAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--panel") && i + 1 < argc) { // sat in the time car with its panel up, this typed on it
            o.panel = argv[++i];
        } else if (!std::strcmp(argv[i], "--hovering") && i + 1 < argc) {
            o.hovering = std::max(std::strtof(argv[++i], nullptr), 0.0f);
        } else if (!std::strcmp(argv[i], "--climb-at") && i + 1 < argc) {
            o.climbAt = std::strtol(argv[++i], nullptr, 10);
        }
    }
    return o;
}

// Everything that changes when you press F3 for a new world.
struct LoadedWorld {
    std::shared_ptr<const sandbox::World> world;
    std::unique_ptr<redline::Mesh> horizon; // the whole island, coarse, out to the horizon
    std::unique_ptr<redline::Mesh> water;   // the sea, Lake Kaskaw and the rivers
    std::vector<std::unique_ptr<redline::Mesh>> skyline; // every town's buildings, simple, in tiles
};

// Blocks per side of one skyline tile (16 x 78 m = 1.25 km).
constexpr int kSkylineTileBlocks = 16;

// The same before it's on the graphics card: made on any thread (the time
// travel game builds the year that's set on the dash while you drive).
struct WorldData {
    std::shared_ptr<const sandbox::World> world;
    redline::MeshData horizon, water;
    std::vector<redline::MeshData> skyline;
};

// `year`: WorldSettings::year. `known`: that world, if it was made before (only
// its meshes are built again). `threads`: 0 = every core.
WorldData buildWorldData(sandbox::Town town, uint64_t seed, int year, const sandbox::springfield::Changes& changed, std::shared_ptr<const sandbox::World> known,
                         unsigned threads)
{
    WorldData w;
    const unsigned n = threads ? threads : std::max(1u, std::thread::hardware_concurrency());
    {
        const auto t0 = std::chrono::steady_clock::now();
        sandbox::WorldSettings settings;
        settings.seed = seed;
        settings.year = year;
        if (town == sandbox::Town::Springfield)
            settings = sandbox::WorldSettings::springfield(seed, year, changed);
        w.world = known ? std::move(known) : std::make_shared<const sandbox::World>(settings);
        w.horizon = sandbox::buildHorizonTerrain(*w.world);
        w.water = sandbox::buildWaterPlane(*w.world);
        char msg[120];
        std::snprintf(msg, sizeof msg, "Island and horizon built in %.1f s",
                      std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        redline::log::info(msg);
    }
    // The skyline: built on `n` cores at once.
    const auto t0 = std::chrono::steady_clock::now();
    const int tiles = (w.world->blocksPerSide() + kSkylineTileBlocks - 1) / kSkylineTileBlocks;
    std::vector<redline::MeshData> data(size_t(tiles * tiles));
    std::atomic<int> next{0};
    auto work = [&] {
        for (int t = next++; t < tiles * tiles; t = next++) {
            const int tx = t % tiles, tz = t / tiles;
            data[size_t(t)] = sandbox::buildSkylineTile(*w.world, tx * kSkylineTileBlocks, tz * kSkylineTileBlocks,
                                                        (tx + 1) * kSkylineTileBlocks - 1, (tz + 1) * kSkylineTileBlocks - 1);
            redline::buildClusters(data[size_t(t)]); // only the parts of a tile in view get drawn
        }
    };
    std::vector<std::thread> pool;
    for (unsigned i = 1; i < n; ++i)
        pool.emplace_back(work);
    work();
    for (std::thread& t : pool)
        t.join();
    size_t triangles = 0, bytes = 0;
    for (redline::MeshData& d : data)
        if (!d.empty()) {
            triangles += d.indices.size() / 3;
            bytes += d.vertices.size() * sizeof(redline::Vertex) + d.indices.size() * 4;
            w.skyline.push_back(std::move(d));
        }
    char msg[160];
    std::snprintf(msg, sizeof msg, "Skyline: %zu tiles, %.0fk triangles, %.0f MB, built in %.1f s", w.skyline.size(),
                  double(triangles) / 1000.0, double(bytes) / (1024.0 * 1024.0),
                  std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    redline::log::info(msg);
    return w;
}

LoadedWorld uploadWorld(const WorldData& data)
{
    LoadedWorld w;
    w.world = data.world;
    w.horizon = std::make_unique<redline::Mesh>(data.horizon);
    w.water = std::make_unique<redline::Mesh>(data.water);
    for (const redline::MeshData& d : data.skyline)
        w.skyline.push_back(std::make_unique<redline::Mesh>(d));
    return w;
}

LoadedWorld makeWorld(sandbox::Town town, uint64_t seed, int year = 0, const sandbox::springfield::Changes& changed = {})
{
    LoadedWorld w = uploadWorld(buildWorldData(town, seed, year, changed, nullptr, 0));
    const auto& wd = *w.world;
    std::string summary = "World seed " + std::to_string(seed) + ": " + std::to_string(int(wd.sizeMetres())) +
                          " m across (" + std::to_string(int(wd.sizeMetres() * wd.sizeMetres() / 1e6f)) + " km²), " +
                          std::to_string(wd.counties().size()) + " counties";
    redline::log::info(summary);
    for (const sandbox::Settlement& s : wd.settlements())
        redline::log::info("  " + s.name + (s.isCity ? " (city)" : "") + ", " + wd.counties()[size_t(s.county)].name);
    return w;
}

redline::ChunkGenerator chunkGenerator(std::shared_ptr<const sandbox::World> world)
{
    // Runs on background threads. The world layout is read-only, so sharing it is safe.
    return [world](redline::ChunkCoord c, int layer) { return sandbox::buildChunk(*world, c.x, c.z, layer); };
}

// How far the streamed chunks reach (their simple far layer). The horizon mesh takes over beyond.
constexpr float kFarDetailRange = sandbox::kFarDetailRange;
// Cars closer than this get their detailed body (~110k triangles: shut lines, lamps, cabin).
constexpr float kCarDetailDistance = 32.0f;
// Blender-built cars keep their middle body and clear glass out to here (the far body only past it, where a car
// is a few dozen pixels across): at 32 m the swap to the far body's tinted windows and thinner shell showed.
constexpr float kCarMidReach = 60.0f;
constexpr float kCarMidDistance = 14.0f; // Blender-built cars: past this the lighter near body (no cabin details)
constexpr float kCarBoostBurst = 1.0f;     // s: a tap of the dev boost key
// A car model's near body comes onto the card when a car of it is this close (well before kCarDetailDistance: at
// 200 km/h head-on that's still half a second), a few milliseconds of uploads a frame (CarMeshes, VehicleMemory).
constexpr float kCarNearReach = kCarDetailDistance + 60.0f;
constexpr float kCarNearMsPerFrame = 3.0f;
// The skyline takes over from the streamed buildings here: any point nearer
// than kFarDetailRange is always inside a loaded chunk.
constexpr float kSkylineFrom = kFarDetailRange - 40.0f;

redline::StreamerSettings streamerSettings(const sandbox::World& w) { return sandbox::worldStreamerSettings(w); }

// The catalogue's trailer for a pick (0 dry van, 1 tanker, 2 flatbed).
int semiTrailerModel(int pick)
{
    const sandbox::Livery kinds[] = {sandbox::Livery::DryVan, sandbox::Livery::Tanker, sandbox::Livery::Flatbed};
    return sandbox::carModelWithLivery(kinds[std::clamp(pick, 0, 2)]);
}

// A spot in the right-hand lane of the road beside `near`, and the way traffic goes there.
glm::vec3 roadStartNear(const sandbox::World& w, const glm::vec3& near, float& yaw)
{
    const float pitch = w.pitch(), rw = w.roadWidth();
    const int bz = int(std::floor((near.z - w.origin().y) / pitch));
    const float roadZ = w.origin().y + float(bz) * pitch + rw * 0.5f;     // the road along X at this block's low-Z side
    const float roadZ2 = roadZ + pitch;                                     // and the one at its high-Z side
    const float z = std::abs(near.z - roadZ) < std::abs(near.z - roadZ2) ? roadZ : roadZ2;
    yaw = 1.5707963f; // heading +X: right-hand traffic keeps to the +Z half
    return {near.x, 0.0f, z + w.settings().laneWidth * 0.5f};
}

std::string gearName(int gear)
{
    if (gear < 0) return "R";
    if (gear == 0) return "N";
    return std::to_string(gear);
}

std::string placeName(const sandbox::World& w, glm::vec3 p)
{
    const glm::vec2 xz{p.x, p.z};
    std::string name = w.counties()[size_t(w.countyAt(xz))].name;
    if (const sandbox::Settlement* s = w.settlementAt(xz)) {
        name += " - " + s->name;
        if (const sandbox::District* d = w.districtAt(xz))
            name += std::string(" - ") + d->name;
    } else if (sandbox::World::airportAt(xz, 0.0f)) {
        name += " - Kaskaw International Airport"; // (12-28: the PC run's log called it countryside)
    } else if (w.groundHeight(xz) < sandbox::kWaterLevel && !w.roads().dryBelowSea(xz)) {
        name += w.island().inLake(xz) ? " - Lake Kaskaw" : " - open water";
    } else {
        name += " - countryside";
    }
    return name;
}

int run(int argc, char** argv, bool timeTravel)
{
    Options opt = parseOptions(argc, argv);
    if (timeTravel) {
        opt.freshGame = true; // its games are in their own save slots, never the crime game's free-roam file
        sandbox::springfield::addShopNames();
    }
    // The crime game too: its hidden time car goes to old Shy Town (timetravel/TimeCarEgg.h).
    sandbox::addTimeCarToCatalogue();
    sandbox::addPeriodWardrobes();
    if (!opt.writeHandling.empty()) {
        // The values built into CarModels.cpp (no handling file applied), for assets/handling/handling.txt.
        std::vector<sandbox::CarModelData> models;
        for (const sandbox::CarDesign& d : sandbox::carCatalogue())
            models.push_back(sandbox::buildCarModel(d));
        std::FILE* f = std::fopen(opt.writeHandling.c_str(), "wb");
        if (!f)
            return 1;
        const std::string text = sandbox::writeHandling(models);
        std::fwrite(text.data(), 1, text.size(), f);
        std::fclose(f);
        std::printf("Wrote %s (%zu cars)\n", opt.writeHandling.c_str(), models.size());
        return 0;
    }
    if (!opt.exportCarDesigns.empty()) {
        // Every everyday car's measurements for the Blender car builder (tools/cars/build_car.py).
        int n = 0;
        for (const sandbox::CarDesign& d : sandbox::carCatalogue()) {
            if (d.livery != sandbox::Livery::None || d.hidden || d.oneOff)
                continue;
            const std::string path = opt.exportCarDesigns + "/" + sandbox::carSlug(d) + ".json";
            std::FILE* f = std::fopen(path.c_str(), "wb");
            if (!f)
                return 1;
            const std::string text = sandbox::carDesignJson(d);
            std::fwrite(text.data(), 1, text.size(), f);
            std::fclose(f);
            ++n;
        }
        std::printf("Wrote %d car designs to %s\n", n, opt.exportCarDesigns.c_str());
        return 0;
    }
    if (!opt.writePopulation.empty()) {
        // The table built into Population.cpp, for assets/population/population.txt.
        std::FILE* f = std::fopen(opt.writePopulation.c_str(), "wb");
        if (!f)
            return 1;
        const std::string text = sandbox::writePopulation(sandbox::builtInPopulation());
        std::fwrite(text.data(), 1, text.size(), f);
        std::fclose(f);
        std::printf("Wrote %s\n", opt.writePopulation.c_str());
        return 0;
    }
    if (!opt.writeEncounterScript.empty()) {
        // docs/voice/encounters.md: every street event line and the slot its recording goes in.
        std::FILE* f = std::fopen(opt.writeEncounterScript.c_str(), "wb");
        if (!f)
            return 1;
        const std::string text = sandbox::encounters::recordingScript();
        std::fwrite(text.data(), 1, text.size(), f);
        std::fclose(f);
        std::printf("Wrote %s\n", opt.writeEncounterScript.c_str());
        return 0;
    }
    if (!opt.audioDemo.empty()) {
        const bool ok = sandbox::renderCarAudioDemo(opt.audioDemo);
        redline::log::info(ok ? "Wrote " + opt.audioDemo : "Could not write " + opt.audioDemo);
        return ok ? 0 : 1;
    }
    if (!opt.radioDemo.empty()) {
        const bool ok = writeRadioDemo(opt.radioDemo);
        redline::log::info(ok ? "Wrote " + opt.radioDemo : "Could not write " + opt.radioDemo);
        return ok ? 0 : 1;
    }
    if (!opt.stationsDemo.empty()) {
        const bool ok = sandbox::radio::renderRadioDemo(opt.stationsDemo);
        redline::log::info(ok ? "Wrote " + opt.stationsDemo : "Could not write " + opt.stationsDemo);
        return ok ? 0 : 1;
    }
    if (!opt.musicDemo.empty()) {
        const bool ok = sandbox::renderMusicDemo(opt.musicDemo);
        redline::log::info(ok ? "Wrote " + opt.musicDemo : "Could not write " + opt.musicDemo);
        return ok ? 0 : 1;
    }
    if (!opt.soundGapsDemo.empty()) {
        const bool ok = sandbox::renderSoundGapsDemo(opt.soundGapsDemo);
        redline::log::info(ok ? "Wrote " + opt.soundGapsDemo : "Could not write " + opt.soundGapsDemo);
        return ok ? 0 : 1;
    }
    if (!opt.acousticsDemo.empty()) {
        const bool ok = opt.pathingDemo ? sandbox::renderPathingDemo(opt.acousticsDemo, opt.acousticsDemoPhones)
                                        : sandbox::renderAcousticsDemo(opt.acousticsDemo, opt.acousticsDemoPhones);
        redline::log::info(ok ? "Wrote " + opt.acousticsDemo : "Could not write " + opt.acousticsDemo);
        return ok ? 0 : 1;
    }
    if (!opt.gunAudioDemo.empty()) {
        const bool ok = sandbox::combat::renderGunAudioDemo(opt.gunAudioDemo);
        redline::log::info(ok ? "Wrote " + opt.gunAudioDemo : "Could not write " + opt.gunAudioDemo);
        return ok ? 0 : 1;
    }

    if (!opt.menuAudioDemo.empty()) {
        const bool ok = sandbox::ui::renderMenuAudioDemo(opt.menuAudioDemo);
        redline::log::info(ok ? "Wrote " + opt.menuAudioDemo : "Could not write " + opt.menuAudioDemo);
        return ok ? 0 : 1;
    }
    if (!opt.worldAudioDemo.empty()) {
        const bool ok = sandbox::renderWorldAudioDemo(opt.worldAudioDemo);
        redline::log::info(ok ? "Wrote " + opt.worldAudioDemo : "Could not write " + opt.worldAudioDemo);
        return ok ? 0 : 1;
    }

    // The player's settings (menus, controls, accessibility). Test runs leave
    // the window as it is and go straight into the game.
    const bool testRun = opt.frames >= 0 || opt.pauseAt >= 0 || opt.hasCamera || opt.flyAt >= 0 || opt.drive >= 0 ||
                         opt.pedCam >= 0 || opt.animalCam >= 0 || opt.playerCam >= 0 || opt.poi >= 0 || opt.showroom || opt.crashDemo >= 0;
    const bool showMenus = !opt.skipMenu && (!testRun || !opt.menu.empty());
    const std::string settingsFile = opt.settingsFile.empty() ? sandbox::ui::settingsPath() : opt.settingsFile;
    sandbox::ui::GameSettings settings;
    const bool settingsExisted = sandbox::ui::loadSettings(settings, settingsFile);
    if (opt.goreLevel >= 0)
        settings.goreLevel = opt.goreLevel;

    // The window and renderer come first and go last: every mesh lives on
    // the graphics card, so they must all be gone before the renderer is.
    redline::Graphics graphics = redline::createGraphics({.title = timeTravel ? "Redline Time Travel" : "Redline", .vsync = opt.vsync && settings.vsync, .visible = !opt.hidden}, opt.api);
    redline::Window& window = *graphics.window;
    redline::Renderer& renderer = *graphics.renderer;
    {
        // What the card can run: the menus grey out the rest, and a first launch picks its preset from it.
        auto& gpu = sandbox::ui::gpuInfo();
        gpu.name = renderer.adapterName;
        gpu.memoryMB = renderer.adapterMemoryMB;
        gpu.dlss = renderer.dlssSupported;
        gpu.frameGen = renderer.frameGenSupported;
        gpu.rayTracing = renderer.rayTracingHardware;
        if (opt.gpuProfile == 1060) {
            gpu = {"GTX 1060 6 GB (pretend: --gpu-profile 1060)", 6144, false, false, false, true};
            renderer.budgetCapMB = 5632.0f; // what Windows gives a game on a 6 GB card, roughly (the desktop keeps the rest)
        }
        static const char* const presetNames[] = {"Low", "Medium", "High", "Ultra", "Custom"};
        if (!settingsExisted && !testRun) {
            const int p = sandbox::ui::presetForGpu(gpu);
            settings.applyPreset(p);
            sandbox::ui::saveSettings(settings, settingsFile);
            redline::log::info(std::string("First launch: the ") + presetNames[p] + " preset for " +
                               (gpu.name.empty() ? std::string("this graphics card") : gpu.name) +
                               (gpu.memoryMB > 0 ? " (" + std::to_string(gpu.memoryMB) + " MB)" : std::string()));
        }
        if (opt.preset >= 0)
            settings.applyPreset(opt.preset);
        if (gpu.faked || opt.preset >= 0)
            redline::log::info(std::string("Graphics: ") + presetNames[std::clamp(settings.preset, 0, 4)] + " preset on " + gpu.name);
    }
    // The loading screen, from the first moment: the start takes a while
    // (textures, the island, the people, the cars, the streets around Teo),
    // and a window that shows nothing reads as a game that won't start.
    // (Test runs skip it: their frames are counted, and a software renderer takes seconds a frame.)
    // REDLINE_LOADING_SCREEN=1: a test run (--frames) shows the loading screen as a player sees it, the cover
    // over the first frames included (to time a first launch the way it plays).
    sandbox::ui::LoadingScreen loading(window, renderer, !testRun || std::getenv("REDLINE_LOADING_SCREEN") != nullptr);
    loading.stage("Starting up", 0.02f);
    const char* apiName = redline::graphicsApiName(renderer.api());
    // Live stress-test data (bin/logs/live-stats.csv, a line a second; see LiveStats.h).
    sandbox::LiveStats liveStats;
    std::string stressName;   // the dev menu's stress test running (empty = none)
    double stressStart = 0.0; // when it started (window time)
    struct StressSaved {
        bool valid = false; // set by the first test; "Stop and reset" puts these back
        int timeOfDay = 0;
        bool wet = false, traffic = true, people = true;
    } stressSaved;
    if (opt.liveStats && settings.liveStats)
        liveStats.open(sandbox::liveStatsFolder(), apiName, renderer.deviceName());
    if (opt.requireD3D12 && renderer.api() != redline::GraphicsApi::Direct3D12) {
        redline::log::error("--require-d3d12: Direct3D 12 did not start (see above), quitting");
        return 3;
    }

    using TimeOfDay = redline::Environment::TimeOfDay;
    int timeOfDay = std::clamp(opt.timeOfDay, 0, int(TimeOfDay::Count) - 1);
    // Seasons S11: the light follows the sun over the game's date and clock
    // (weather/SunPath.h). A fixed preset instead with --time, for benchmarks
    // (their counters stay comparable) and when one is picked (F7, dev menu, missions).
    bool dayCycle = !opt.timeGiven && opt.benchPath.empty();
    bool wet = opt.wet;
    float rain = opt.rain; // how hard it rains (look step 12): 0 = dry
    redline::Environment environment;
    redline::Environment lightNow;  // the day cycle's light this frame (seasons S11)
    float lastLightHour = -100.0f;
    auto applyEnvironment = [&] {
        environment = redline::Environment::preset(TimeOfDay(timeOfDay));
        environment.fogDensity = 0.0002f; // a light haze: the mountains show 10 km away
        environment.fogEnd = 0.0f;        // no fade-out at the edge of the streamed chunks: the horizon mesh carries on beyond
        environment.wetness = wet ? 1.0f : 0.0f;
        environment.wetFx = glm::vec4(wet ? 1.0f : 0.0f, wet ? 0.7f : 0.0f, 0.0f, wet ? 0.95f : 0.7f);
        environment.rainFx.z = wet ? 0.6f : 0.0f; // puddles in the low spots
        renderer.resetExposure = true; // a new time of day: no slow fade into it
    };
    applyEnvironment();
    renderer.shadowRadius = 260.0f; // OpenGL's single shadow map
    renderer.shadowDistance = 900.0f; // Direct3D 12's cascades

    // Photo-scanned surface textures (downloaded at configure time; see
    // assets/CREDITS.md). They must be registered before any chunk is built.
    loading.stage("Textures, trees and skin", 0.05f);
    redline::TextureLibrary textureLibrary;
    redline::TextureUseMeter textureUse; // --texture-use
    sandbox::registerSurfaces(textureLibrary);
    if (timeTravel)
        sandbox::springfield::registerHouseSurfaces(textureLibrary); // clapboard, slab rock, roof tabs: Springfield's houses
    sandbox::trees::registerImpostors(textureLibrary); // far trees: their pictures, one atlas a season
    // Weathering masks (look step 10): only if the file is there, since a
    // missing file's stand-in would read as dirt everywhere.
    renderer.grimeLayer = opt.grime && redline::fileExists(redline::assetPath("textures/grime/grime_masks.png"))
                              ? sandbox::surfaces().grime : -1;
    renderer.grassLayer = sandbox::surfaces().grassCards; // grass bends from its roots in the wind
    const auto rainDrops = std::make_unique<redline::Mesh>(sandbox::rainMesh(9000));
    const auto wavePatch = std::make_unique<redline::Mesh>(sandbox::buildWavePatch());
    // REDLINE_FX_POISON=1 (a CI check, windows.yml "dlss-fx-poison"): a flame with an
    // overflowing brightness and a smoke puff whose fire glow is +Inf (Inf times 0 = NaN in
    // the shader) hang in front of the camera. Neither may turn into a black or white box.
    std::unique_ptr<redline::Mesh> poisonPuff;
    if (const char* p = std::getenv("REDLINE_FX_POISON"); p && *p == '1') {
        redline::MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, {0.3f, 0.3f, 0.3f}, redline::Material::Plain, 14, 10);
        poisonPuff = std::make_unique<redline::Mesh>(mb.data());
    }
    renderer.grime = opt.grimeStrength;
    sandbox::setSkinDetailEnabled(opt.skinDetail);
    sandbox::registerHumanTextures(textureLibrary); // skin, eyes and hair, baked for the people
    sandbox::registerSigns(textureLibrary); // every parody brand, lettered into texture sheets
    sandbox::registerPlaceSurfaces(textureLibrary); // floors and finishes of the hand-built places
    sandbox::registerPlaceArt(textureLibrary);      // their menus, posters and product labels
    sandbox::dice::registerDiceArt(textureLibrary); // banknotes
    sandbox::fx::registerFireFlipbooks(textureLibrary); // car fires: baked Mantaflow flames (tools/fire)
    sandbox::valuables::catalogue().registerTextures(textureLibrary); // gems and the valuables kit (GemProject)
    sandbox::aircraft::registerAircraftTextures(textureLibrary);       // the aircraft's painted skins
    auto furnitureData = sandbox::loadFurnitureModels(textureLibrary);
    auto streetPropData = sandbox::loadStreetPropModels(textureLibrary);
    sandbox::streetkit::Models streetKit; // vvslov's street props, where they've been fetched (props/StreetKit.h)
    streetKit.load(textureLibrary);
    auto interiorKitData = sandbox::interiors::loadFixtureKit(textureLibrary); // one texture set for the whole kit
    auto clutterKitData = sandbox::interiors::loadClutterKit(textureLibrary);  // and one for the clutter
    // Layers the renderer keeps in a cache of its own (Direct3D 12 + DirectStorage) aren't read here.
    const redline::TextureLibrary::ElsewhereProbe ownTextureCache = [&renderer](const std::string& id) {
        return renderer.hasOwnTextureCache(id);
    };
    sandbox::fx::setFireFlipbooksLoaded(opt.textureSize > 0);
    // The hand-built furniture catalogue: nothing is loaded until it's drawn. Its textures go in spare layers.
    sandbox::furniture::FurnitureStream furnitureStream(sandbox::furniture::scanCatalogue(
        opt.furnitureFolder.empty() ? redline::assetPath("furniture") : opt.furnitureFolder));
    {
        // The ones the game may furnish with by itself join the catalogue before the world is laid out.
        std::vector<std::string> problems;
        int added = sandbox::furniture::addStock(
            furnitureStream.pieces(), opt.furnitureFolder.empty() ? redline::assetPath("furniture") : opt.furnitureFolder, problems);
        // And any seating and bedroom pieces the packs' own lists leave out, for the generated rooms (interiors/HandBuilt.h).
        added += sandbox::furniture::addStock(furnitureStream.pieces(), redline::assetPath("furniture-stock"), problems, true);
        for (const std::string& p : problems)
            redline::log::warn("Furniture stock: " + p);
        if (added > 0)
            redline::log::info("Furniture stock: " + std::to_string(added) + " hand-built pieces, " +
                               std::to_string(sandbox::furniture::stock().size()) + " with their colours, to furnish with");
    }
    auto putTextures = [&](uint32_t size) {
        const redline::TextureSetData sets =
            textureLibrary.build(size, furnitureStream.pieces().empty() ? 0u : sandbox::furniture::FurnitureStream::kLayers, ownTextureCache);
        renderer.setTextures(sets);
        furnitureStream.useLayers(sets.layerCount, sets.spareLayers, sets.size);
    };
    if (opt.textureSize > 0) {
        const auto t0 = std::chrono::steady_clock::now();
        const uint32_t size = std::bit_ceil(uint32_t(std::clamp(opt.textureSize, 64, 4096)));
        putTextures(size);
        // The meter runs for texture streaming (Direct3D 12: top mips on the card only while their surfaces come
        // close), and for --texture-use's report.
        const bool streams = renderer.api() == redline::GraphicsApi::Direct3D12 && !opt.noTextureStreaming;
        if (opt.textureUseSize > 0 || streams) {
            std::vector<float> uvScale;
            std::vector<std::string> names;
            for (size_t i = 0; i < textureLibrary.size(); ++i) {
                uvScale.push_back(1.0f / std::max(textureLibrary.layer(int(i)).tileMetres, 1e-3f));
                names.push_back(textureLibrary.layer(int(i)).name);
            }
            textureUse.setLayers(std::move(uvScale), std::move(names), uint32_t(opt.textureUseSize > 0 ? opt.textureUseSize : int(size)));
            textureUse.setScreenHeight(opt.textureUseHeight);
        }
        char msg[160];
        std::snprintf(msg, sizeof msg, "Textures: %zu sets at %u px, %.0f MB on the GPU, ready in %.1f s",
                      textureLibrary.size(), size, double(renderer.textureBytes()) / (1024.0 * 1024.0),
                      std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        redline::log::info(msg);
    }

    std::vector<redline::GroundOccluder> interiorShade; // the shade the generated rooms' hand-built pieces throw (added each frame)
    std::vector<std::unique_ptr<redline::Mesh>> streetPropMeshes;
    std::vector<std::unique_ptr<redline::Mesh>> streetPropFarMeshes;
    for (const redline::MeshData& d : streetPropData)
        streetPropMeshes.push_back(std::make_unique<redline::Mesh>(d));
    for (int k = 0; k < int(sandbox::StreetPropKind::Count); ++k)
        streetPropFarMeshes.push_back(std::make_unique<redline::Mesh>(sandbox::streetPropSimpleMesh(sandbox::StreetPropKind(k))));
    streetPropData = {};
    // Lights switched off (I10b: lamps by day, and round people asleep): the glowing
    // parts as plain shades and bulbs. Null for pieces with nothing that glows.
    auto switchedOff = [](const redline::MeshData& d) -> std::unique_ptr<redline::Mesh> {
        redline::MeshData off = d;
        bool any = false;
        for (redline::Vertex& v : off.vertices)
            if (int(v.material + 0.5f) == int(redline::Material::Emissive)) {
                v.material = float(redline::Material::Interior);
                v.color = glm::min(v.color, glm::vec3(1.0f)) * 0.82f;
                any = true;
            }
        return any ? std::make_unique<redline::Mesh>(off) : nullptr;
    };
    std::vector<std::unique_ptr<redline::Mesh>> interiorKitMeshes, interiorKitMeshesOff;
    for (const redline::MeshData& d : interiorKitData) {
        interiorKitMeshes.push_back(std::make_unique<redline::Mesh>(d));
        interiorKitMeshesOff.push_back(switchedOff(d));
    }
    interiorKitData = {};
    std::vector<std::unique_ptr<redline::Mesh>> clutterKitMeshes, clutterKitMeshesOff;
    for (const redline::MeshData& d : clutterKitData) {
        clutterKitMeshes.push_back(std::make_unique<redline::Mesh>(d));
        clutterKitMeshesOff.push_back(switchedOff(d));
    }
    clutterKitData = {};
    // Springfield's past has its own (springfield/StreetDressing): set again whenever the year's town changes.
    std::array<std::unique_ptr<redline::Mesh>, size_t(sandbox::StreetPropKind::Count)> periodPropMeshes, periodPropFarMeshes;
    auto dressStreets = [&](const sandbox::World& w) {
        for (int k = 0; k < int(sandbox::StreetPropKind::Count); ++k) {
            redline::MeshData data;
            const auto kind = sandbox::StreetPropKind(k);
            periodPropMeshes[size_t(k)] = sandbox::streetPropMeshFor(w, kind, true, data) ? std::make_unique<redline::Mesh>(data) : nullptr;
            periodPropFarMeshes[size_t(k)] = sandbox::streetPropMeshFor(w, kind, false, data) ? std::make_unique<redline::Mesh>(data) : nullptr;
        }
    };
    auto streetPropMesh = [&](sandbox::StreetPropKind kind, bool near) -> const redline::Mesh* {
        const auto& own = near ? periodPropMeshes : periodPropFarMeshes;
        return own[size_t(kind)] ? own[size_t(kind)].get() : (near ? streetPropMeshes : streetPropFarMeshes)[size_t(kind)].get();
    };
    // One prop's mesh `distance` m away: vvslov's model where one stands there (its level of detail by distance),
    // else the older one of its kind. `shadow`: what its shadow uses.
    auto streetPropMeshAt = [&](const sandbox::StreetProp& p, float distance, const redline::Mesh*& shadow) -> const redline::Mesh* {
        shadow = nullptr;
        if (!periodPropMeshes[size_t(p.kind)])
            if (const redline::Mesh* m = streetKit.mesh(p, distance, &shadow))
                return m;
        const float detail = sandbox::streetPropDetailDistance(p.kind);
        const bool near = distance < detail;
        if (near)
            shadow = streetPropMesh(p.kind, false); // far cascades: the simple one
        return streetPropMesh(p.kind, near);
    };
    // Street furniture of the blocks near the camera, worked out once per block.
    // Also each shop's room, so whoever walks in is lit by its lights, not the sun.
    struct BlockExtras {
        std::vector<sandbox::StreetProp> props;
        std::vector<redline::Bounds> shopRooms;
        std::vector<redline::LocalLight> shopSigns; // each shop's sign glowing over its door (full brightness)
        std::vector<sandbox::ParkedSlot> parked;
        std::unique_ptr<redline::Mesh> decals; // stains, cracks, litter (null: none)
        glm::vec3 centre{0.0f};
        std::vector<sandbox::PoleSite> poles; // the wooden poles along its roads, drawn as vvslov's (props/StreetKit)
    };
    std::map<std::pair<int, int>, BlockExtras> streetPropCache;
    // Neon signs (redline/Neon.h): the buildings code registers them per chunk;
    // --neon-demo / dev menu WORLD > "Neon wall here" puts up a showcase wall.
    redline::neon::SignSet neonSigns;
    constexpr int64_t kStreetNeon = -1001; // the shops' own (springfield/ShopSigns.h), forgotten with streetPropCache
    bool neonDemoPlaced = false;
    // Wild grass and wildflowers around the camera, built a few cells at a time.
    sandbox::GrassField grass;
    // The countryside's trees: copies of a small library of prepared trees (trees/TreeField).
    sandbox::trees::TreeField trees;
    sandbox::trees::UndergrowthField undergrowth; // ferns, shrubs, saplings, fallen leaves
    sandbox::trees::RockField rocks;              // boulders, slabs, crags, scree
    sandbox::ClutterField clutter;
    sandbox::HolidayDecor holidayDecor; // seasons S12: Christmas lights, pumpkins, ofrendas on the houses
    sandbox::PorchFlags porchFlags;     // seasons S12: flags out on the houses, real cloth in the wind
    sandbox::weather::Fireworks fireworks;  // seasons S12: the lakefront shows and the neighbourhoods' own
    sandbox::weather::FireworksView fireworksView;

    loading.stage("Building Kaskaw", 0.22f);
    uint64_t seed = opt.seed;
    // The time travel game's dash, coils and fuel (null: the crime game).
    std::unique_ptr<sandbox::timetravel::TimeTravelGame> tt;
    if (timeTravel) {
        namespace ttr = sandbox::timetravel;
        tt = std::make_unique<ttr::TimeTravelGame>(nullptr);
        std::time_t now = std::time(nullptr);
        std::tm today{};
#if defined(_WIN32)
        localtime_s(&today, &now);
#else
        localtime_r(&now, &today);
#endif
        tt->circuits.present = {today.tm_year + 1900, today.tm_mon + 1, today.tm_mday, 8, 0};
        if (!tt->circuits.present.valid())
            tt->circuits.present = ttr::Date();
        if (!opt.startDate.empty()) {
            ttr::TimeCircuits typed;
            typed.present = tt->circuits.present;
            for (char c : opt.startDate)
                if (c >= '0' && c <= '9')
                    typed.digit(c - '0');
            if (typed.enter() == ttr::Entry::Set)
                tt->circuits.present = typed.destination;
            else
                redline::log::warn("--start-date: no such date '" + opt.startDate + "' (MMDDYYYY or MMDDYYYYHHMM)");
        }
        opt.date = tt->circuits.present.dayOfYear(); // the weather keeps this date, not the computer's
    }
    if (tt) {
        tt->begin(tt->circuits.present);
        if (!opt.did.empty()) // the square's planting bed: World isn't built yet, so by the map's own numbers
            if (!tt->deeds.record.read(opt.did, sandbox::timetravel::treeBed(sandbox::World(sandbox::WorldSettings::springfield(opt.seed, 1953)))))
                redline::log::warn("--did: not all of '" + opt.did + "' makes sense (shop:19551105,tree:19551105,wreck.heers:19551105)");
    }
    const sandbox::Town town = tt ? sandbox::Town::Springfield : sandbox::Town::ShyTown;
    // The city a date gets in this town (Shy Town's own past in the crime game: timetravel/TimeCarEgg.h).
    auto epochOf = [town](int year) { return sandbox::timetravel::epochFor(town, year); };
    // The city now loaded: the year it was last rebuilt, and what he had changed by then (Springfield's deeds;
    // old Shy Town has none).
    using Era = std::pair<int, sandbox::springfield::Changes>;
    auto eraOf = [&tt, epochOf, town](const sandbox::timetravel::Date& d) {
        return Era(epochOf(d.year), town == sandbox::Town::Springfield ? tt->deeds.record.changes(d) : sandbox::springfield::Changes());
    };
    Era worldEra = tt ? eraOf(tt->circuits.present) : Era(opt.year, {});
    int worldYear = worldEra.first; // the city now loaded
    sandbox::timetravel::TimeCarEgg timeCarEgg; // the crime game's hidden time car, until it wakes
    sandbox::PeriodTraffic periodTraffic;       // old Shy Town's streetcars, motor cars and horses
    sandbox::PeriodHarbour periodHarbour;       // and its lakefront before the fire: piers and schooners
    sandbox::showroom::VehicleShowroom vehicleShowroom; // the dev test hall with every vehicle in it (off the map)
    glm::vec3 showroomReturn{0.0f};             // where the player was before going in
    bool showroomReturnSet = false;
    LoadedWorld world = makeWorld(town, seed, worldYear, worldEra.second);
    if (opt.interior >= 0 && !opt.interiorUpkeep.empty()) {
        // Before anything is built: the --interior building in the condition asked for.
        sandbox::interiors::PlacedPlan pp;
        if (sandbox::interiors::InteriorSystem::find(*world.world, opt.interior, pp)) {
            using sandbox::interiors::Upkeep;
            sandbox::interiors::Condition c;
            const std::string& u = opt.interiorUpkeep;
            c.upkeep = u == "derelict" || u == "burnt" ? Upkeep::Derelict : u == "rundown" ? Upkeep::Rundown : u == "worn" ? Upkeep::Worn
                     : u == "smart" ? Upkeep::Smart : u == "luxury" ? Upkeep::Luxury : Upkeep::Kept;
            c.grime = std::clamp(0.95f - 0.19f * float(int(c.upkeep)), 0.0f, 1.0f);
            c.burnt = u == "burnt";
            c.vacant = u == "burnt" || u == "derelict" || u == "empty";
            sandbox::interiors::setConditionOverride(pp.lotSeed, c);
        }
    }
    periodTraffic.load();
    periodHarbour.load();
    // Video memory: what may give some back when the card runs short (the
    // streamer's chunk cache first). Declared first so it outlives them.
    redline::VideoMemoryBudget vram;
    double peakGpuMB = 0.0; // the most video memory the renderer reported in one frame (for the exit report)
    redline::WorldStreamer streamer(streamerSettings(*world.world), chunkGenerator(world.world));
    streamer.useBudget(&vram);
    sandbox::fx::EffectBudgetStats effectBudget; // live stats: smoke/spray/fire overdraw this frame
    float uploadWorstThisSecond = 0.0f; // live stats: worst main-thread chunk upload in the last second

    loading.stage("The city, the lake and the weather", 0.32f);
    // --- The simulation: physics, the player, props ---
    sandbox::Simulation sim(world.world);
    sim.destruction().glass().buildInBackground(true); // a big blast's panes never stall a frame
    sim.holdWhenWasted = true; // wasted: watch the aftermath until Space
    if (opt.props && !world.world->springfield()) // (Shy Town's crates and cones; Springfield starts tidy)
        sim.spawnPlayground();
    if (opt.fall > 0.0f)
        sim.spawnPlayer(sim.player().feet() + glm::vec3(0.0f, opt.fall, 0.0f), sim.player().yaw());
    sim.trafficEnabled = opt.traffic;
    sandbox::setParkedCarsShown(opt.parked);
    sim.blastAhead = opt.blastAhead;
    sim.blastSpot = opt.blastSpot;
    sim.blastChargeKg = opt.chargeKg;
    sim.pedestriansEnabled = opt.people;
    sim.lifeEnabled = opt.life;
    sim.setTime(opt.clock);
    if (tt && !opt.startDate.empty())
        sim.body().setClock(double(tt->circuits.present.hour) + double(tt->circuits.present.minute) / 60.0);

    // People on the streets: every look's body, detailed and light.
    sandbox::CrowdMeshes crowd;
    // Winter S6: everyone dresses for the day's wind chill where Teo is (checked
    // again each new day, when the morning crowd would have chosen their coats).
    auto dressTierNow = [&]() {
        const sandbox::weather::WeatherHere here = sim.weather().at(sim.player().feet());
        const float wind10 = glm::length(glm::vec2(here.wind.x, here.wind.z)) * 1.4f; // head height to 10 m
        // Summer S10: in the heat it's the heat index (humid heat feels hotter).
        if (here.temperature >= 20.0f)
            return sandbox::dressTierFor(sandbox::weather::WeatherSystem::heatIndex(here.temperature, here.humidity));
        return sandbox::dressTierFor(sandbox::windChill(here.temperature, wind10));
    };
    int dressedDay = -1;
    // Blood and gore: sprays, stains, pools, severed limbs (gore/GoreView.h).
    sandbox::gore::GoreView goreView;
    sandbox::weather::SnowTrackView snowTrackView; // winter S3: tracks in the snow
    sandbox::weather::LakeIceView lakeIceView;     // winter S5: ice on the water
    sandbox::weather::BreathSystem breath;         // winter S6: breath and exhaust you can see in the cold
    std::unique_ptr<redline::Mesh> breathPuffMesh;
    sandbox::destruction::DestructionView destructionView;
    sandbox::weather::StormDamageView stormView; // trees, poles and wires a storm brought down
    sandbox::weather::FloodView floodView;       // flash floods (SD4)
    std::unordered_set<uint32_t> weaAlerted;      // tornado warnings this phone has already alerted for
    sandbox::fuel::FuelView fuelView;
    sandbox::schools::SchoolsView schoolsView;
    sandbox::fx::ExplosionFx explosionFx; // flash, sparks, fireball, debris, smoke, scorch (playtest 2)
    sandbox::nuclear::NuclearView nuclearView;
    sandbox::construction::ConstructionView constructionView;
    sandbox::destruction::HeroView heroView;
    sandbox::destruction::SpansView spansView;
    sandbox::destruction::SkyscraperView skyscraperView;
    crowd.gore = &goreView.bodies();
    // Street life: what people hold, their tools and gear, their dogs (AmbientView.h).
    sim.pedestrians().ambient = opt.ambient;
    sandbox::AmbientView ambientView;
    // The hour people live by, for each time-of-day preset (noon, golden hour, dusk, night).
    // By day it's the game clock (the HUD's "Day 1, 08:12"), kept to daylight hours under a noon sky.
    auto peopleHour = [&] {
        static const float hours[] = {12.5f, 17.5f, 20.5f, 23.5f};
        if (opt.hour >= 0.0f)
            return opt.hour;
        if (dayCycle)
            return float(std::fmod(sim.body().clock(), 24.0));
        if (timeOfDay == 0) {
            const float h = float(std::fmod(sim.body().clock(), 24.0));
            return std::clamp(h, 6.0f, 16.9f);
        }
        return hours[std::clamp(timeOfDay, 0, 3)];
    };
    // The season clock (weather/Seasons.h): Settings > Gameplay > Seasons.
    sandbox::weather::SeasonClock seasons;
    int devMonth = 0; // dev menu: 0 = the setting, 1..12 = that month
    seasons.mode = sandbox::weather::SeasonMode(std::clamp(settings.seasonMode, 0, 2));
    seasons.fastGameDaysPerSeason = settings.seasonDays;
    seasons.fixedMonth = settings.seasonMonth + 1;
    // Kaskaw's weather (weather/WeatherSystem): the sky, rain, fog, wind and
    // lightning come from it. Screenshots hold a fair sky still unless --weather says otherwise.
    {
        sandbox::weather::WeatherSystem& wx = sim.weather();
        sandbox::setActiveWeather(&wx);
        // The date (winter S1): the season setting (your computer's date by
        // default), unless --month / --date pin it; screenshots stay in July.
        if (opt.date >= 0.0f) {
            seasons.mode = sandbox::weather::SeasonMode::Fixed;
            seasons.fixedDay = opt.date;
        } else if (opt.month > 0) {
            seasons.mode = sandbox::weather::SeasonMode::Fixed;
            seasons.fixedMonth = opt.month;
        } else if (!opt.screenshots.empty()) {
            seasons.mode = sandbox::weather::SeasonMode::Fixed;
            seasons.fixedMonth = 7;
        }
        wx.setDayOfYear(seasons.dayOfYear(sim.body().clock()));
        sandbox::setStreetTreeMonth(wx.month()); // the city's street trees in season (winter S7)
        if (opt.cold != 0.0f)
            wx.pushAnomaly(opt.cold);
        if (opt.weatherSpeed >= 0.0f)
            wx.timeScale = opt.weatherSpeed;
        sandbox::weather::Regime regime = sandbox::weather::Regime::Fair;
        if (!opt.weather.empty()) {
            if (sandbox::weather::regimeFromName(opt.weather, regime))
                wx.setRegime(regime, true);
            else
                redline::log::warn("--weather: no weather called '" + opt.weather + "' (try fair, rainy, thunderstorms, squall, fog, lake, tropical)");
        } else if (!opt.screenshots.empty()) {
            wx.setRegime(sandbox::weather::Regime::Fair, true);
            wx.frozen = true;
        }
        if (opt.weatherSkip > 0.0f)
            wx.advance(opt.weatherSkip, peopleHour(), sim.player().feet());
        if (opt.weatherFreeze)
            wx.frozen = true;
        if (!opt.weather.empty())
            wx.settleGround();
        if (opt.drying >= 0.0f)
            wx.dryAfterRain(opt.drying, opt.hour >= 0.0f ? opt.hour : peopleHour());
        // Snow on the ground: --snow, or for a new game in winter, what a typical
        // winter day would have lying (a saved game brings its own back).
        if (opt.snow >= 0.0f)
            wx.settleSnow(opt.snow);
        else if (opt.screenshots.empty())
            wx.settleSnow(sandbox::weather::typicalSnowDepth(wx.dayOfYear()));
        if (opt.roadSnow >= 0.0f)
            wx.setRoadSnow(opt.roadSnow);
        // Last night's hoar frost and any frozen puddles (winter S7).
        wx.settleFrost(peopleHour(), opt.puddles, opt.frost);
        // Frost in the soil and the spring's mud (S9).
        wx.settleSoil(opt.mud);
        // The autumn's fallen leaves (S11).
        wx.settleLeaves(opt.leaves);
        // Ice on the water (winter S5): --ice, or what the season has made by now.
        if (opt.ice >= 0.0f)
            sim.lakeIce().force(opt.ice * 0.01f);
        if (opt.iceRun >= 0.0f) {
            if (opt.ice < 0.0f)
                sim.lakeIce().force(0.3f); // the lake still frozen: the run jams against it
            for (const glm::vec2 j : sim.lakeIce().breakUp(opt.iceRun))
                redline::log::info("Ice run: a jam at " + std::to_string(int(j.x)) + " " + std::to_string(int(j.y)));
        }
        else if (sandbox::weather::iceSeason(wx.dayOfYear()))
            sim.lakeIce().settle(wx);
        redline::log::info(sim.lakeIce().describe());
        if (!sim.lakeIce().camps().empty()) {
            const glm::vec3 c = sim.lakeIce().camps().front().pos;
            redline::log::info("Ice fishing: " + std::to_string(sim.lakeIce().camps().size()) + " out on the ice (one at " +
                               std::to_string(int(c.x)) + ", " + std::to_string(int(c.z)) + ")");
        }
        if (opt.tracksDemo) {
            sim.demoTracks({opt.tracksDemoAt.x, 0.0f, opt.tracksDemoAt.y});
            redline::log::info("Tracks demo: " + std::to_string(sim.snowTracks().count()) + " marks in the snow");
        }
    }
    // (After the date and weather are set, so they dress for them.)
    if (opt.people || !opt.lineup.empty()) {
        loading.stage("The people of Shy Town", 0.45f);
        sandbox::setDressYear(world.world->settings().year); // (0 today: their own clothes)
        crowd.load(sim.pedestrians(), dressTierNow());
        dressedDay = int(sim.weather().dayOfYear());
    }
    loading.stage("Teo, his gear and the HUD", 0.6f);
    bool stormPending = opt.stormHere > 0; // placed over the player on the first frame (after --player-at)
    bool seaPending = opt.seaWind >= 0.0f;  // --sea: the waves settle round the first frame's camera
    if (seaPending) {
        const float b = glm::radians(opt.seaFrom);
        sim.water().forceWind(opt.seaWind, {-std::sin(b), std::cos(b)});
    }
    crowd.bonePalette = &renderer.bonePalette; // GPU skinning
    crowd.gpuSkinning = opt.gpuSkinning;
    sim.pedestrians().animationLod = opt.animationLod;
    sandbox::gore::GoreDemo goreDemo(opt.goreDemo, opt.goreDemoAt);
    // Wildlife: every animal build's body, birds, tracks; and the hunting HUD.
    sim.wildlifeEnabled = opt.wildlife;
    // Random street events (encounters/Encounters.h).
    sim.encountersEnabled = !opt.noEncounters && !std::getenv("REDLINE_NO_ENCOUNTERS");
    sandbox::wildlife::AnimalMeshes animalMeshes;
    sandbox::hunting::HuntingView huntingView;
    huntingView.loadHud();
    huntingView.showDate = !timeTravel;
    if (opt.licence)
        sim.hunting().giveLicence();
    // Traffic lights: the pole, and its lamps lit red, amber or green.
    std::unique_ptr<redline::Mesh> trafficLightPole, trafficLightLamps[3];
    glm::vec3 trafficGlowPoint(0.0f);
    auto hangSignals = [&](const sandbox::World& w) {
        trafficLightPole = std::make_unique<redline::Mesh>(sandbox::buildTrafficLightPole(w));
        trafficGlowPoint = sandbox::trafficLightGlowPoint(w);
        for (int i = 0; i < 3; ++i)
            trafficLightLamps[i] = std::make_unique<redline::Mesh>(sandbox::buildTrafficLightLamps(
                w, i == 0 ? sandbox::Signal::Red : i == 1 ? sandbox::Signal::Yellow : sandbox::Signal::Green));
    };
    hangSignals(*world.world);
    dressStreets(*world.world);
    std::vector<sandbox::TrafficLightPlacement> trafficLights;
    std::string policeMessage;
    float policeMessageTime = 0.0f;
    bool shotCam = false; // --ped-cam: the camera is placed by the screenshot helper
    uint32_t pedCamId = 0; // the person --ped-cam follows
    float pedCamFlip = 0.0f; // --ped-cam: looking from the other side (a wall was in the way)

    // The player's body: a realistic skinned human, or (if its files are
    // missing) the simple one-shape-per-bone body.
    redline::SkinnedMeshData humanSkin;
    sandbox::HairRig playerHairRig;  // the player's hair guides (HairSim.h)
    sandbox::HairState playerHair;
    sandbox::ClothRig playerClothRig; // the loose parts of his garments (ClothSim.h)
    sandbox::ClothState playerCloth;
    sandbox::FaceRig playerFaceRig; // his face's blendshapes (FaceSim.h)
    sandbox::FaceState playerFace;
    sandbox::GazeState playerGaze;
    float playerFlush = 0.0f; // blood in his face (effort, anger, pain): SkinDetail.h
    redline::anim::HandGrips playerGrips;
    sandbox::ui::EmoteWheel emoteWheel;
    // In a vehicle: hold U (D-pad left) for the vehicle menu; the direct keys (signals, lights, duck...).
    sandbox::ui::VehicleMenu vehicleMenu;
    sandbox::vehicles::VehicleInput vehicleKeys;
    float sinceGotOut = 99.0f;   // seconds since the player got out of a car (a second press soon after: leave it running)
    bool wasInCar = false;
    int cameraDistancePick = 1;  // the Drive page's camera: 0 close, 1 normal, 2 far
    bool cinematicLatched = false; // the Drive page's cinematic camera (stays on without holding N)
    std::unique_ptr<redline::Mesh> humanMesh;
    sandbox::CharacterGrime playerGrime;   // rain, sweat, dirt and blood on him (C6)
    sandbox::TattooMesh playerTattoos;      // his ink, riding on his skin
    std::unique_ptr<redline::Mesh> tattooMesh;
    bool playerWasDown = false;
    bool grimeForced = false;
    float shelterTimer = 0.0f;
    bool sheltered = false;
    // What the weather, the ground and the effort are doing to him this frame.
    auto grimeInputs = [&](float dt, const glm::vec3& head, const glm::vec3& anchor) {
        const sandbox::Player& pl = sim.player();
        const glm::vec3 feet = pl.feet();
        sandbox::GrimeInputs gi;
        gi.dt = dt;
        const sandbox::weather::WeatherHere here = sim.weather().at(head);
        const sandbox::weather::GroundWater& gw = sim.weather().groundAt(feet);
        // Under a roof, a bridge, an awning or in a car: no rain on him.
        shelterTimer -= dt;
        if (shelterTimer <= 0.0f) {
            shelterTimer = 0.3f;
            const redline::physics::RayHit roof =
                sim.physics().castRay(head + glm::vec3(0.0f, 0.3f, 0.0f), head + glm::vec3(0.0f, 60.0f, 0.0f), true);
            sheltered = roof.hit || sim.playerCar() != nullptr;
        }
        gi.rainRate = sheltered ? 0.0f : std::max(here.rainRate, rain * 12.0f);
        gi.wind = opt.wind ? opt.windVector : sandbox::windAt(head, environment.time);
        gi.temperature = here.temperature;
        gi.sun = sheltered ? 0.0f
                           : std::clamp(environment.sunDirection.y * 2.0f, 0.0f, 1.0f) * (1.0f - here.cloudCover) *
                                 std::clamp(environment.sunIntensity / 2.0f, 0.0f, 1.0f);
        const glm::vec3 vel = pl.velocity();
        const float speed = glm::length(glm::vec2(vel.x, vel.z));
        gi.effort = std::clamp((speed - 3.5f) / 3.0f, 0.0f, 1.0f);
        if (pl.fightStance.mode != sandbox::fight::Stance::Mode::Off)
            gi.effort = std::max(gi.effort, 0.55f);
        if (pl.swimming())
            gi.effort = std::max(gi.effort, 0.5f);
        if (pl.swimming() || feet.y < sandbox::kWaterLevel + 1.5f)
            gi.waterLevel = sim.water().heightAt({feet.x, feet.z}, nullptr, 0.0f, false);
        const bool lying = pl.state() == sandbox::Player::State::Ragdoll || pl.stayDown;
        gi.lying = lying;
        if (lying) {
            const redline::physics::RayHit g = sim.physics().castRay(anchor + glm::vec3(0.0f, 0.5f, 0.0f), anchor - glm::vec3(0.0f, 3.0f, 0.0f), true);
            gi.groundY = g.hit ? g.point.y : feet.y;
        } else {
            gi.groundY = feet.y;
        }
        gi.speed = pl.state() == sandbox::Player::State::OnFoot ? speed : 0.0f;
        gi.groundWet = std::max(gw.wet, std::max(environment.wetness * 0.8f, gw.puddles));
        // What the ground is: dust off pavements, grass stains, sand, grit.
        switch (sandbox::stepSurfaceAt(*world.world, feet, sheltered && sim.playerCar() == nullptr && gw.wet <= 0.0f)) {
        case sandbox::StepSurface::Concrete: gi.groundDirt = 0.25f, gi.groundTint = {0.38f, 0.36f, 0.33f}; break;
        case sandbox::StepSurface::Wood: gi.groundDirt = 0.08f, gi.groundTint = {0.42f, 0.38f, 0.33f}; break;
        case sandbox::StepSurface::Gravel: gi.groundDirt = 0.5f, gi.groundTint = {0.44f, 0.4f, 0.35f}; break;
        case sandbox::StepSurface::Grass: gi.groundDirt = 0.6f, gi.groundTint = {0.3f, 0.31f, 0.17f}; break;
        case sandbox::StepSurface::Sand: gi.groundDirt = 0.75f, gi.groundTint = {0.7f, 0.6f, 0.44f}; break;
        case sandbox::StepSurface::Snow: gi.groundDirt = 0.1f, gi.groundTint = {0.78f, 0.8f, 0.84f}; break;
        case sandbox::StepSurface::Mud: gi.groundDirt = 1.0f, gi.groundTint = {0.2f, 0.15f, 0.1f}; break;
        case sandbox::StepSurface::Leaves: gi.groundDirt = 0.15f, gi.groundTint = {0.4f, 0.28f, 0.14f}; break;
        default: break;
        }
        for (const sandbox::body::Injury& inj : sim.body().injuries())
            gi.bleeding = gi.bleeding || (inj.kind == sandbox::body::InjuryKind::Bleeding && !inj.treated);
        // Back on his feet after being wasted: cleaned up at the hospital.
        if (playerWasDown && !pl.stayDown)
            playerGrime.clean();
        playerWasDown = pl.stayDown;
        return gi;
    };
    // His tattoos: the body's (the parlour's work) plus any --tattoo.
    auto wornTattoos = [&]() {
        std::vector<sandbox::body::Tattoo> t = sim.body().grooming().tattoos;
        for (const auto& [design, spot] : opt.tattoos)
            t.push_back({sandbox::body::BodySpot(std::clamp(spot, 0, int(sandbox::body::BodySpot::Count) - 1)), design});
        return t;
    };
    auto sameTattoos = [](const std::vector<sandbox::body::Tattoo>& a, const std::vector<sandbox::body::Tattoo>& b) {
        if (a.size() != b.size())
            return false;
        for (size_t i = 0; i < a.size(); ++i)
            if (a[i].spot != b[i].spot || a[i].design != b[i].design)
                return false;
        return true;
    };
    // Teo is the sculpted body (assets/characters/teo2, tools/characters/sculpt) unless --player-pack says
    // otherwise; --player-pack teo plays the older MakeHuman-based Teo, and a clone without teo2 falls back to him.
    const std::string playerPack = !opt.playerPack.empty()          ? opt.playerPack
                                   : sandbox::characterPack("teo2") ? std::string("teo2")
                                                                    : std::string();
    if (!playerPack.empty()) {
        if (const sandbox::CharacterPack* p = sandbox::characterPack(playerPack); p && p->valid()) {
            sandbox::CharacterLook look = sim.playerLook();
            look.pack = p->name;
            look.outfit.clear();
            for (const sandbox::Garment& g : p->garments)
                look.outfit.push_back(g.name);
            if (p->hairColour)
                look.hair = *p->hairColour;
            look.groom = true;
            sim.setPlayerLook(look);
        } else {
            redline::log::warn("--player-pack " + playerPack + ": no such character pack");
        }
    }
    if (opt.runtimeBody) {
        sandbox::CharacterLook look = sim.playerLook();
        look.pack.clear();
        sim.setPlayerLook(look);
    }
    if (!opt.outfit.empty()) {
        // --outfit: dress him in these of his pack's garments (e.g. "jeans,trainers": bare-chested).
        sandbox::CharacterLook look = sim.playerLook();
        look.outfit.clear();
        std::string item;
        for (char c : opt.outfit + ",") {
            if (c == ',') {
                if (!item.empty() && item != "none")
                    look.outfit.push_back(item);
                item.clear();
            } else {
                item += c;
            }
        }
        sim.setPlayerLook(look);
    }
    // Strand hair (HairStrands.h): too many vertices to bend on the CPU, so GPU skinning only.
    redline::SkinnedMeshData playerStrandSkin;
    std::unique_ptr<redline::Mesh> playerStrandMesh, playerStrandNoShadow, playerLightStrandMesh;
    {
        sandbox::CharacterLook look = sim.playerLook();
        look.strands = opt.gpuSkinning ? opt.hairStrands : 0;
        sim.setPlayerLook(look);
    }
    sandbox::ShadowStandIn playerShadowStandIn;
    std::unique_ptr<redline::Mesh> playerShadowMesh;
    sandbox::BodyLod playerLod;                  // his light body for the play camera
    std::unique_ptr<redline::Mesh> humanLodMesh;
    std::string playerBodyPin;                   // REDLINE_TEO_BODY: "full", "light" or empty (by the camera)
    bool playerLight = false;                    // drawing the light body now
    sandbox::TattooMesh playerLodTattoos;        // his ink on the light body
    std::unique_ptr<redline::Mesh> lodTattooMesh;
    std::vector<redline::Vertex> playerShadowVertices;
    {
        std::string error;
        if (sandbox::loadHumanBody(sim.rig(), sim.playerLook(), humanSkin, &error, nullptr, &playerHairRig,
                                   &playerClothRig, &playerFaceRig, &playerStrandSkin)) {
            // A lighter body for the play camera (BodyLod.h): its vertices are put first, so the rigs
            // below and the grime work on both. REDLINE_TEO_BODY=full|light pins one (for comparisons).
            {
                const char* pin = std::getenv("REDLINE_TEO_BODY");
                playerBodyPin = pin ? std::string(pin) : std::string();
                if (playerBodyPin != "full")
                    playerLod = sandbox::makeBodyLod(humanSkin, &playerClothRig, &playerFaceRig, sim.rig().height(), 0.25f, 0.002f);
            }
            humanMesh = std::make_unique<redline::Mesh>(humanSkin.bindPose, redline::MeshUsage::Dynamic);
            if (playerLod.valid())
                humanLodMesh = std::make_unique<redline::Mesh>(playerLod.skin.bindPose, redline::MeshUsage::Dynamic);
            // His shadow past the nearest cascade: a 3.5 cm copy made of his own vertices (no second skinning),
            // all of them in the light body, so either body fills it.
            playerShadowStandIn = sandbox::shadowStandIn(playerLod.valid() ? playerLod.skin.bindPose : humanSkin.bindPose, 1.8f, 0.035f);
            if (!playerShadowStandIn.mesh.indices.empty())
                playerShadowMesh = std::make_unique<redline::Mesh>(playerShadowStandIn.mesh, redline::MeshUsage::Dynamic);
            if (!playerStrandSkin.bindPose.indices.empty()) {
                playerStrandMesh = std::make_unique<redline::Mesh>(redline::skinnedMeshData(playerStrandSkin));
                if (playerLod.valid()) {
                    const redline::SkinnedMeshData light = sandbox::lightStrands(playerStrandSkin, 10);
                    if (!light.bindPose.indices.empty()) {
                        playerLightStrandMesh = std::make_unique<redline::Mesh>(redline::skinnedMeshData(light));
                        float widest = 0.0f;
                        for (const redline::Vertex& v : light.bindPose.vertices)
                            widest = std::max(widest, std::abs(v.uv.x));
                        redline::log::info("Player hair, light copy: " + std::to_string(light.bindPose.indices.size() / 3) + " of " +
                                           std::to_string(playerStrandSkin.bindPose.indices.size() / 3) +
                                           " strand triangles (every tenth strand, ten times as wide; widest " +
                                           std::to_string(widest) + ")");
                    }
                }
                // The strands are camera-facing ribbons: in a shadow map they'd be lines
                // of no width. A one-point stand-in keeps them out of the shadow passes.
                redline::SkinnedMeshData none;
                none.inverseBind = playerStrandSkin.inverseBind;
                for (int k = 0; k < 3; ++k) {
                    none.bindPose.vertices.push_back(playerStrandSkin.bindPose.vertices.front());
                    none.weights.push_back(playerStrandSkin.weights.front());
                    none.bindPose.indices.push_back(uint32_t(k));
                }
                none.bindPose.bounds.include(none.bindPose.vertices.front().position);
                playerStrandNoShadow = std::make_unique<redline::Mesh>(redline::skinnedMeshData(none));
            }
            playerGrime.bind(humanSkin);
            playerGrime.setSlices(4); // a quarter of him each frame: wetting and drying take seconds
            char msg[160];
            std::snprintf(msg, sizeof msg, "Player body: %zu triangles, skinned to %d bones; far shadow %zu triangles",
                          humanSkin.bindPose.indices.size() / 3, int(redline::physics::BoneCount),
                          playerShadowStandIn.mesh.indices.size() / 3);
            redline::log::info(msg);
            if (playerFaceRig.valid())
                redline::log::info("Player face: " + std::to_string(playerFaceRig.units.size()) + " expression units");
            if (playerClothRig.valid())
                redline::log::info("Player clothes: " + std::to_string(playerClothRig.guides) + " cloth guides, " +
                                   std::to_string(playerClothRig.vertices.size()) + " loose vertices");
        } else {
            redline::log::warn("Realistic body not loaded, using simple shapes: " + error);
        }
    }
    sandbox::CpuBody teoBody; // his body's frame, posed on a task thread
    struct TeoDraw {
        redline::Mesh* mesh = nullptr; // the body drawn (full or light)
        redline::Mesh* ink = nullptr;  // his tattoos on it
        glm::vec3 anchor{0.0f};
        bool pending = false;          // started this frame, not handed over yet
    } teoDraw;
    glm::vec3 teoAnchorBefore{0.0f}; // last frame's anchor (teoBody.skinned is relative to it)
    std::vector<glm::mat4> playerBonesBefore; // last frame's, for his hair's motion
    std::vector<glm::mat4> boneMatrices(redline::physics::BoneCount);
    std::vector<std::unique_ptr<redline::Mesh>> bodyMeshes;
    if (!humanMesh)
        for (const redline::MeshData& part : sandbox::buildCharacterMeshes(sim.rig(), sim.playerLook()))
            bodyMeshes.push_back(std::make_unique<redline::Mesh>(part));
    // Meshes for each kind of prop.
    std::vector<std::unique_ptr<redline::Mesh>> propMeshes;
    for (int k = 0; k < int(sandbox::PropKind::Count); ++k)
        propMeshes.push_back(std::make_unique<redline::Mesh>(sandbox::propMesh(sandbox::PropKind(k))));
    // Boats (water/): hull and outboard per model.
    struct BoatMeshSet {
        std::unique_ptr<redline::Mesh> hull, engine;
        glm::vec3 pivot{0.0f};
    };
    std::vector<BoatMeshSet> boatMeshes;
    for (size_t m = 0; m < sandbox::water::boatCatalogue().size(); ++m) {
        sandbox::water::BoatMeshes bm = sandbox::water::boatMeshes(int(m));
        boatMeshes.push_back({std::make_unique<redline::Mesh>(bm.hull), std::make_unique<redline::Mesh>(bm.engine), bm.enginePivot});
    }

    // Bikes (bikes/): every moving part its own mesh, per model; and the share-bike dock's bay and kiosk.
    struct BikeMeshSet {
        std::unique_ptr<redline::Mesh> frame, front, bars, rear, wheelFront, wheelRear, crank, pedal, beaconA, beaconB;
        sandbox::bikes::BikeMeshes parts; // pivots and axes (the mesh data inside is dropped after upload)
    };
    std::vector<BikeMeshSet> bikeMeshes;
    for (int m = 0; m < int(sandbox::bikes::BikeModel::Count); ++m) {
        sandbox::bikes::BikeMeshes bm = sandbox::bikes::bikeMeshes(m);
        BikeMeshSet set;
        auto up = [](const redline::MeshData& d) { return d.indices.empty() ? nullptr : std::make_unique<redline::Mesh>(d); };
        set.frame = up(bm.frame);
        set.front = up(bm.front);
        set.bars = up(bm.bars);
        set.rear = up(bm.rear);
        set.wheelFront = up(bm.wheelFront);
        set.wheelRear = up(bm.wheelRear);
        set.crank = up(bm.crank);
        set.pedal = up(bm.pedal);
        set.beaconA = up(bm.beaconA);
        set.beaconB = up(bm.beaconB);
        bm.frame = bm.front = bm.bars = bm.rear = bm.wheelFront = bm.wheelRear = bm.crank = bm.pedal = bm.beaconA = bm.beaconB = {};
        set.parts = std::move(bm);
        bikeMeshes.push_back(std::move(set));
    }
    sandbox::bikes::BikePackView bikePacks; // vvslov's handed-over motorbikes, read as they come near
    // Vehicles' share of the card (VehicleMemory.h): cars' near bodies and light packs, boats, aircraft. Before the
    // views that count in it, so it outlives them.
    sandbox::VehicleMemory vehicleMemory;
    vehicleMemory.setBudgetMB(double(settings.vehicleMemoryMB));
    vehicleMemory.useBudget(&vram);
    {
        // Texture streaming's top mips (Direct3D 12): after the world's spare chunks and the vehicles, before the
        // world's detail (a sharp close-up is what the eye notices first).
        redline::VideoMemoryBudget::Category c;
        c.name = "textures: top mips";
        c.order = 2;
        c.usedMB = [&renderer] { return renderer.streamedTextureMB(); };
        c.shrink = [&renderer](double wantMB) { return renderer.shrinkStreamedTextures(wantMB); };
        vram.add(std::move(c));
    }
    sandbox::aircraft::AircraftView aircraftView; // vvslov's handed-over aircraft (aircraft/)
    aircraftView.useMemory(&vehicleMemory);
    sandbox::water::BoatPackView boatPackView;    // vvslov's handed-over boats (water/BoatPacks.h)
    boatPackView.useMemory(&vehicleMemory);
    std::unique_ptr<redline::Mesh> bikeDockBay, bikeDockKiosk, corralBay, corralEnd;
    {
        const sandbox::bikes::BikeDockMeshes dm = sandbox::bikes::bikeDockMeshes();
        bikeDockBay = std::make_unique<redline::Mesh>(dm.bay);
        bikeDockKiosk = std::make_unique<redline::Mesh>(dm.kiosk);
        const sandbox::bikes::BikeDockMeshes cm = sandbox::bikes::corralMeshes(sandbox::Simulation::kCorralSpacing);
        corralBay = std::make_unique<redline::Mesh>(cm.bay);
        corralEnd = std::make_unique<redline::Mesh>(cm.kiosk);
    }

    // Cars: one set of meshes per model (each car on the street is drawn with
    // its own paint colour), plus a private copy for each dented car.
    struct CarMeshes {
        // body and glass: the near model, on the card only while a car of it is within reach (VehicleMemory below);
        // the rest stays while the model is in (shared between models with the very same part: most wheels).
        std::shared_ptr<redline::Mesh> body, bodyFar, glass, wheel, wheelFar, caliper;
        std::shared_ptr<redline::Mesh> bodyMid; // Blender-built cars: the lighter near body past kCarMidDistance
        std::shared_ptr<redline::Mesh> wheelRim, wheelRimFar, tyreFlat, tyreFlatFar; // hurt tyres (vehicle V1)
        std::shared_ptr<redline::Mesh> wheelRear, wheelRearFar, caliperRear; // one-off cars: back wheels of their own
        std::shared_ptr<redline::Mesh> wheelShadow, wheelRearShadow; // a plain drum the size of the far wheel: its shadow
        // Heavy trucks: their work pieces cut out of the light bodies (CarModelData::lightPieces), posed at any distance.
        struct LightPiece { int part = -1, level = 1; std::shared_ptr<redline::Mesh> mesh; };
        std::vector<LightPiece> lightPieces;
        bool in() const { return bodyFar != nullptr; } // the model is in (a supercar's light copy may still be on its way)
    };
    std::vector<CarMeshes> carMeshes;
    constexpr float kCarUploadMsPerFrame = 4.0f; // time a frame may spend putting newly read car models on the GPU (one at least)
    // (A supercar's meshes come and go with its light copy, CarPacks.h: an empty set until it's in.)
    // A wheel's shadow is a drum of its size (64 triangles): its spokes, treads and lettering never
    // show in one, and most of it falls under the body anyway. The far wheel alone is ~1,400.
    auto wheelShadowOf = [](const redline::MeshData& w) -> std::shared_ptr<redline::Mesh> {
        if (w.vertices.empty())
            return nullptr;
        redline::Bounds b;
        for (const redline::Vertex& v : w.vertices)
            b.include(v.position);
        const glm::vec3 e = b.max - b.min;
        const float radius = 0.5f * std::max(e.y, e.z);
        redline::MeshBuilder mb;
        mb.cylinder(glm::vec3(0.0f, -0.5f * e.x, 0.0f), radius, e.x, glm::vec3(0.05f),
                    redline::Material(int(w.vertices[0].material + 0.5f)), 16);
        // The drum stands on y; the wheel's axle runs along x.
        mb.transformFrom(0, glm::mat3(glm::rotate(glm::mat4(1.0f), -1.5707963f, glm::vec3(0.0f, 0.0f, 1.0f))),
                         0.5f * (b.min + b.max));
        return std::make_shared<redline::Mesh>(mb.data());
    };
    // One mesh on the card for a part that several models share exactly (the same wheel on most of a maker's
    // cars, the same glass on a body's trims): 12-28 cloud run, 976 MB of wheels, tyres and glass were 220 MB
    // of different ones. Found by what the part is made of; held while any model uses it.
    std::unordered_map<uint64_t, std::weak_ptr<redline::Mesh>> sharedCarParts;
    auto sharedPart = [&sharedCarParts](const redline::MeshData& d, uint64_t salt,
                                        const std::function<std::shared_ptr<redline::Mesh>()>& make) -> std::shared_ptr<redline::Mesh> {
        if (d.indices.empty() && d.vertices.empty())
            return nullptr;
        uint64_t h = 0x9E3779B97F4A7C15ull ^ salt ^ (uint64_t(d.vertices.size()) << 32) ^ uint64_t(d.indices.size());
        auto mix = [&h](const void* data, size_t bytes) {
            const unsigned char* c = static_cast<const unsigned char*>(data);
            size_t i = 0;
            for (; i + 8 <= bytes; i += 8) {
                uint64_t w;
                std::memcpy(&w, c + i, 8);
                h = (h ^ w) * 0x100000001B3ull;
                h ^= h >> 29;
            }
            for (; i < bytes; ++i)
                h = (h ^ c[i]) * 0x100000001B3ull;
        };
        mix(d.vertices.data(), d.vertices.size() * sizeof(redline::Vertex));
        mix(d.indices.data(), d.indices.size() * sizeof(uint32_t));
        mix(d.skin.data(), d.skin.size() * sizeof(redline::SkinVertex));
        std::weak_ptr<redline::Mesh>& slot = sharedCarParts[h];
        if (std::shared_ptr<redline::Mesh> m = slot.lock())
            return m;
        std::shared_ptr<redline::Mesh> m = make();
        slot = m;
        return m;
    };
    auto makeCarMeshes = [&wheelShadowOf, &sharedPart](const sandbox::CarModelData& m) {
        CarMeshes cm;
        if (m.body.empty())
            return cm;
        // The memory breakdown tells models kept on the card for good from light packs read in on demand.
        const bool lazy = m.lazyPack;
        auto part = [&](const redline::MeshData& d) {
            return sharedPart(d, 0, [&d] { return std::make_shared<redline::Mesh>(d); });
        };
        {
            redline::MeshKind kind(lazy ? "cars (packs): far bodies" : "cars (kept): far bodies");
            cm.bodyFar = part(m.bodyFar);
            if (!m.bodyMid.empty())
                cm.bodyMid = part(m.bodyMid);
        }
        redline::MeshKind kind(lazy ? "cars (packs): wheels, lights" : "cars (kept): wheels, lights");
        cm.wheel = part(m.wheel);
        cm.wheelFar = part(m.wheelFar);
        cm.wheelShadow = sharedPart(m.wheelFar, 1, [&] { return wheelShadowOf(m.wheelFar); });
        cm.caliper = part(m.caliper);
        if (!m.wheelRear.empty()) {
            cm.wheelRear = part(m.wheelRear);
            cm.wheelRearFar = part(m.wheelRearFar);
            cm.wheelRearShadow = sharedPart(m.wheelRearFar, 1, [&] { return wheelShadowOf(m.wheelRearFar); });
            cm.caliperRear = part(m.caliperRear);
        }
        if (!m.wheelRim.indices.empty()) {
            cm.wheelRim = part(m.wheelRim);
            cm.wheelRimFar = part(m.wheelRimFar);
        }
        if (!m.tyreFlat.indices.empty()) {
            cm.tyreFlat = part(m.tyreFlat);
            cm.tyreFlatFar = part(m.tyreFlatFar);
        }
        for (const auto& lp : m.lightPieces)
            if (lp.part >= 0 && !lp.mesh.indices.empty())
                cm.lightPieces.push_back({lp.part, lp.level, std::make_shared<redline::Mesh>(lp.mesh)});
        return cm;
    };
    // The near model (body and glass: ~5-11 MB a model on the card, 1.2 GB for every model at once) is put on the
    // card when a car of the model comes within kCarNearReach, from the copy kept in RAM, and let go once nothing
    // has needed it for a while and vehicles are over their share of the card (VehicleMemory). Until it is in, the
    // far or mid body draws (past kCarDetailDistance it does anyway), so a car never has a hole.
    std::vector<int> carNearDrops; // models whose near model goes at the next safe point (before the cars are drawn)
    std::vector<std::pair<float, int>> carNearWanted; // (distance, model): near models to put on the card next frame
    const int carNearGroup = vehicleMemory.addGroup("car near bodies", [&carNearDrops](uint64_t model) { carNearDrops.push_back(int(model)); });
    const int carPackGroup = vehicleMemory.addGroup("car light packs", [](uint64_t model) { sandbox::carpacks::letGoSoon(int(model)); });
    auto carNearBytes = [](const CarMeshes& cm) {
        return (cm.body ? cm.body->gpuBytes() : 0) + (cm.glass ? cm.glass->gpuBytes() : 0);
    };
    auto makeCarNear = [&](int model) {
        CarMeshes& cm = carMeshes[size_t(model)];
        const sandbox::CarModelData& m = sim.carModels()[size_t(model)];
        if (cm.body || m.body.empty())
            return;
        redline::MeshKind kind(m.lazyPack ? "cars (packs): near bodies" : "cars (kept): near bodies");
        cm.body = std::make_shared<redline::Mesh>(m.body);
        if (!m.glass.indices.empty())
            cm.glass = sharedPart(m.glass, 0, [&m] { return std::make_shared<redline::Mesh>(m.glass); });
        vehicleMemory.hold(carNearGroup, uint64_t(model), carNearBytes(cm));
    };
    auto dropCarNear = [&](int model) {
        CarMeshes& cm = carMeshes[size_t(model)];
        cm.body.reset();
        cm.glass.reset();
        vehicleMemory.release(carNearGroup, uint64_t(model));
    };
    std::vector<int> carMeshVersions;
    loading.stage("The cars", 0.7f);
    {
        const auto t0 = std::chrono::steady_clock::now();
        size_t triangles = 0;
        // What each model puts on the card now, for the memory log: kept for good (everyday bodies built here,
        // patrol cars) or a light pack read on demand (empty until a car of it is about).
        std::vector<std::pair<size_t, int>> keptBytes;
        size_t keptTotal = 0, packTotal = 0;
        int keptModels = 0, packModels = 0;
        for (const sandbox::CarModelData& m : sim.carModels()) {
            triangles += m.body.indices.size() / 3 + 4 * (m.wheel.indices.size() / 3);
            const size_t before = redline::liveMeshBytes();
            carMeshes.push_back(makeCarMeshes(m));
            carMeshVersions.push_back(m.packVersion);
            const size_t bytes = redline::liveMeshBytes() - before;
            if (m.lazyPack) {
                packTotal += bytes;
                ++packModels;
            } else if (bytes > 0) {
                keptTotal += bytes;
                ++keptModels;
                keptBytes.push_back({bytes, int(carMeshes.size()) - 1});
            }
        }
        {
            std::sort(keptBytes.rbegin(), keptBytes.rend());
            std::string top;
            for (size_t i = 0; i < keptBytes.size() && i < 12; ++i) {
                const sandbox::CarDesign& d = sandbox::carCatalogue()[size_t(keptBytes[i].second)];
                char part[160];
                std::snprintf(part, sizeof part, "%s%s %s %.1f MB", i ? ", " : "", d.make.c_str(), d.model.c_str(),
                              double(keptBytes[i].first) / (1024.0 * 1024.0));
                top += part;
            }
            char msg[360];
            std::snprintf(msg, sizeof msg, "Cars on the card: far bodies and wheels of %d models kept for good, %.0f MB (identical parts "
                          "shared: %zu meshes); %d light packs read on demand (%.0f MB now); near bodies come and go within %.0f MB "
                          "for vehicles. Biggest kept: ",
                          keptModels, double(keptTotal) / (1024.0 * 1024.0), sharedCarParts.size(), packModels,
                          double(packTotal) / (1024.0 * 1024.0), vehicleMemory.budgetMB());
            redline::log::info(msg + top);
        }
        // On the card now: the RAM copies of the parts nothing else reads go.
        const size_t freed = sim.dropUploadedCarMeshes();
        char msg[200];
        std::snprintf(msg, sizeof msg, "Cars: %zu models, about %zuk triangles each up close, ready in %.2f s (%zu MB of mesh copies freed)",
                      carMeshes.size(), triangles / carMeshes.size() / 1000,
                      std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), freed >> 20);
        redline::log::info(msg);
    }
    // The Collection's cars in full detail, read in as you come near one (OneOffCars.h).
    sandbox::OneOffDetail oneOffDetail;
    oneOffDetail.waitForLoads = !opt.screenshots.empty();
    // Winter look: snow on the cars and the banks the plows throw against parked ones.
    sandbox::weather::CarSnowMeshes carSnow(&sim.carModels());
    struct DentedMesh {
        uint32_t version = 0;
        redline::MeshData data;
        std::unique_ptr<redline::Mesh> mesh;
        bool seen = false;
    };
    std::unordered_map<uint32_t, DentedMesh> dentedMeshes;

    // Sound.
    std::unique_ptr<redline::audio::AudioDevice> audio;
    if (opt.mute)
        audio = std::make_unique<redline::audio::AudioDevice>(false);
    else
        audio = std::make_unique<redline::audio::AudioDevice>();
    // How sounds reach the ears: direction, the air, walls in the way (acoustics/SceneAcoustics.h).
    sandbox::SceneAcoustics sceneAcoustics;
    sceneAcoustics.makeCurrent();
    audio->environment().load(redline::audio::SoundBank::shared()); // the recorded spaces (audio A2)
    sandbox::CarAudio carAudio(*audio);
    // Ambience, footsteps, the El, the animals (WorldAudio.h).
    sandbox::WorldAudio worldAudio(*audio);
    // The adaptive score: chases, fights, wanted level (music/GameMusic.h, audio A4).
    sandbox::GameMusic gameMusic(*audio);
    // The radio stations: your car's radio, shop and kiosk radios, the parked car still playing (radio/GameRadio.h).
    sandbox::radio::GameRadio gameRadio(*audio);
    glm::vec3 gameRadioLastCar{0.0f}; // where the player's car was last (its radio plays on there)
    std::vector<sandbox::radio::NewsItem> gameRadioNews; // the newsroom's copy of the police log (radio R5)
    size_t gameRadioNewsSeen = 0;
    int gameRadioYear = 0; // the year on the dial (time travel; 0: not tuned yet)
    // Boat engines, the water on the hull, splashes, swimming (water/BoatAudio.h).
    sandbox::water::BoatAudio boatAudio(*audio);
    // Jet engines outside and in the cabin, touchdowns (aircraft/AircraftAudio.h).
    sandbox::aircraft::AircraftAudio aircraftAudio(*audio);
    // Freewheel, chain, tyres, bells, kickstands and crashes (bikes/BikeAudio.h).
    sandbox::bikes::BikeAudio bikeAudio(*audio);
    sandbox::water::BoatSpray boatSpray; // bow spray and splashes (particles)
    // The city crews at work: packer, brooms, tow beeper/bed/winch, air brakes (city/CityAudio.h).
    sandbox::city::CityAudio cityAudio(*audio);
    sandbox::dice::DiceAudio diceAudio(*audio);
    sandbox::activities::PoolAudio poolAudio(*audio);
    sandbox::encounters::EncounterAudio encounterAudio(*audio); // screams, falls, recorded lines
    sandbox::valuables::LootAudio lootAudio(*audio); // coins, bullion, chains, paper, bags landing and taken
    // Weapons: what you see and hear of them, and the HUD.
    sandbox::combat::CombatView combatView(sim.rig(), *audio);
    if (opt.gpuSkinning)
        combatView.bonePalette = &renderer.bonePalette;
    // Gunshots ring with the space they're fired in (WorldAudio.h: gunTailAt).
    combatView.audio().tailAt = [&](const glm::vec3& p) { return sandbox::gunTailAt(*world.world, p); };
    carAudio.tailAt = combatView.audio().tailAt;
    sandbox::vehicles::VehicleAudio vehicleAudio(*audio);
    float wheelSlow = 1.0f; // the world's speed under the wheels (1 = normal)
    combatView.loadHud(renderer);
    // The front end: title screen, menus, settings, subtitles, dev menu (its fonts share the HUD's image).
    sandbox::ui::FrontEnd frontEnd(window, *audio, settings, *world.world, showMenus);
    frontEnd.loadFonts(renderer);
    // The hand-built places: doors, staff, hold-ups, homes to buy.
    std::unique_ptr<sandbox::PlaceSystem> places;
    std::unique_ptr<sandbox::PlacesView> placesView;
    // Loose valuables (GemProject): gems, bullion, coins, jewelry, cash, papers, and what Teo carries.
    sandbox::valuables::LootSystem loot(sandbox::valuables::catalogue());
    sandbox::valuables::LootView lootView(sandbox::valuables::catalogue());
    lootView.loadHud();
    loot.setWorld(&sim.physics());
    loot.onCash = [&places](int dollars) {
        if (places)
            places->addCash(dollars);
    };
    // Sentinel Tower: its lifts, landing doors, glass and furniture.
    // (One TowerSystem + TowerView per building with lifts.)
    std::vector<std::unique_ptr<sandbox::buildings::TowerSystem>> towers;
    std::vector<std::unique_ptr<sandbox::buildings::TowerView>> towerViews;
    // The Collection: one-off cars in Marina Towers' east cob, and where each waits to be found.
    std::unique_ptr<sandbox::buildings::CollectionSystem> collection;
    // Marina Towers' big-vehicle garage: buses, semis, RVs left in its bays are kept (buildings/MarinaGarage.h).
    std::unique_ptr<sandbox::buildings::MarinaGarageKeeper> bigGarage;
    sandbox::buildings::CollectionView collectionView;
    // Generated interiors: their doors swing, the room you're in is lit as indoors.
    std::unique_ptr<sandbox::interiors::InteriorSystem> interiorSys;
    std::unique_ptr<sandbox::interiors::Occupants> occupants; // the people at home and at work in them (I10b)
    sandbox::interiors::PieceUse pieceUse; // the hand-built pieces' doors and drawers in them
    std::vector<std::unique_ptr<redline::Mesh>> duvetMeshes;  // the covers over whoever's asleep
    float occupantsRefresh = 0.0f;
    std::unique_ptr<sandbox::interiors::TheLean> lean; // Handcuff 94's tilting windows
    std::unique_ptr<redline::Mesh> leanFrame, leanGlass;
    std::map<uint64_t, std::unique_ptr<redline::Mesh>> doorLeafMeshes;
    std::map<uint64_t, std::unique_ptr<redline::Mesh>> liftMeshes; // lift cars and door panels, by shape
    collectionView.loadHud();
    auto towerKeysTaken = [&towers] {
        for (const auto& t : towers)
            if (t->keysTaken())
                return true;
        return false;
    };
    // The minimap and the full map (M): built from the world's layout.
    std::unique_ptr<sandbox::map::MapUi> mapUi;
    // The body: what you eat, smoke and drink, sleep, injuries... and where to get it all.
    std::unique_ptr<sandbox::body::BodyShops> bodyShops;
    sandbox::body::BodyView bodyView;
    bodyView.loadHud();
    emoteWheel.loadHud();
    vehicleMenu.loadHud();
    gameRadio.loadHud();
    // Substations and the power grid; being seen (detection meters, dumpsters, cameras).
    sandbox::power::PowerView powerView;
    sandbox::stealth::StealthView stealthView;
    stealthView.loadHud();
    // Hand-to-hand fighting: weapons in brawlers' hands and on the ground, prompts, combos, shouts.
    sandbox::fight::FightView fightView;
    fightView.loadHud();
    // The main HUD: health/stamina/focus bars, stars and cash, compass, edge glows, damage arrows.
    sandbox::hud::Hud mainHud;
    mainHud.loadFont();
    // Pop-ups: street / district / water pills, the satnav's next turn, the vehicle card, toasts (hud/Popups.h).
    sandbox::hud::PopupView popups;
    popups.loadFont();
    float popupsClock = -1.0f;   // real seconds, last frame
    float waterAge = 10.0f;      // seconds since the water's name was looked up
    std::string waterHere;
    float lastCarDamage = 0.0f;  // for "Engine damaged"
    uint32_t lastDamageCar = 0;
    int lastPopupStars = 0;
    std::vector<std::string> lastNeeds; // body statuses last frame (hunger / tiredness toasts)
    mainHud.demo = opt.hudDemo;
    renderer.instancing = opt.instancing;
    renderer.occlusionCulling = opt.occlusion;
    renderer.clusterCulling = opt.clusters;
    renderer.volumetricClouds = opt.volumetricClouds;
    renderer.volumetricSmoke = opt.volumetricSmoke;
    renderer.debugView = opt.pbrRange ? 1 : opt.debugView;
    renderer.gpuCulling = opt.gpuCulling;
    renderer.autoExposure = opt.autoExposure;
    sandbox::CityOccluders cityOccluders;
    if (opt.minimap3d)
        settings.minimap3d = true;
    // The story: missions from assets/missions, their flags, the cast's voices, saving.
    sandbox::story::StoryState story;
    std::unique_ptr<sandbox::story::MissionSystem> missions;
    sandbox::story::MissionView missionView;
    // One subtitle stack for everything said (ui/Captions.h): missions, the police radio, shouts.
    missionView.captions = &frontEnd.captions();
    fightView.captions = &frontEnd.captions();
    missionView.loadFonts();
    sandbox::story::MissionVoice missionVoice(opt.mute ? nullptr : audio.get());
    sandbox::TeoVoice teoVoice(opt.mute ? nullptr : audio.get()); // his own recorded lines, and the mouth that goes with them
    // TV reporters on the air near you (city/NewsCrews.cpp): the same voices, louder the closer you stand.
    sandbox::story::MissionVoice newsVoice(opt.mute ? nullptr : audio.get());
    uint32_t newsHeard = 0;
    // Teo's phone (phone/Phone.h): Up arrow / D-pad up.
    sandbox::phone::Phone phone;
    sandbox::phone::PhoneView phoneView(opt.mute ? nullptr : audio.get());
    phoneView.setPhotoDirectory(sandbox::phone::photoDirectory());
    phoneView.loadHud();
    sandbox::phone::PhoneProp phoneProp;
    phoneProp.build();
    sandbox::phone::PhoneContext phoneCtx;
    // The gig apps on the phone: DoorDosh, ParcelRun, RideLine (gigs/GigSession.h).
    sandbox::gigs::GigSession gigs;
    gigs.hud.load();
    // Brandt Bail Bonds' board of skip files (gigs/Bounty.h): walking into the office opens it.
    sandbox::gigs::BountyBoard bounty;
    sandbox::gigs::BountyView bountyView;
    bountyView.load();
    bool bountyAsked = false;
    // Hook & Crook Recovery's clipboard of repo orders (gigs/Repo.h): at the yard's office.
    sandbox::gigs::RepoBoard repoBoard;
    sandbox::gigs::RepoView repoView;
    repoView.load();
    bool repoAsked = false;
    gigs.notify = [&phone](const std::string& title, const std::string& text) {
        // A gig app already open on the phone shows its own news: no banner over its header.
        if (phone.out() && sandbox::phone::hostedApp(phone.screen()))
            return;
        phone.notify(title, text);
    };
    auto gigApp = [](sandbox::phone::Screen sc) {
        return sc == sandbox::phone::Screen::DoorDosh  ? sandbox::gigs::App::DoorDosh
               : sc == sandbox::phone::Screen::ParcelRun ? sandbox::gigs::App::ParcelRun
                                                       : sandbox::gigs::App::RideLine;
    };
    auto gigScreen = [](sandbox::gigs::App app) {
        return app == sandbox::gigs::App::DoorDosh  ? sandbox::phone::Screen::DoorDosh
               : app == sandbox::gigs::App::ParcelRun ? sandbox::phone::Screen::ParcelRun
                                                    : sandbox::phone::Screen::RideLine;
    };
    phone.appOpened = [&](sandbox::phone::Screen sc) { gigs.apps.opened(gigApp(sc)); };
    phone.appInput = [&](sandbox::phone::Screen sc, const sandbox::phone::PhoneInput& k) {
        sandbox::gigs::AppKeys keys;
        keys.up = k.up;
        keys.down = k.down;
        keys.left = k.left;
        keys.right = k.right;
        keys.select = k.select;
        keys.back = k.back;
        return missions && gigs.handleApp(gigApp(sc), keys, sim, *missions, story);
    };
    phoneView.drawApp = [&](redline::OverlayCanvas& c, sandbox::phone::Screen sc, glm::vec2 at, glm::vec2 sz, float s, float a) {
        gigs.apps.draw(c, at, sz, s, a, gigApp(sc), gigs.board, gigs.context(), gigs.live());
    };
    // Teo's equipment (gear/): binoculars, flashlight, masks, the duffel... J holds the gear wheel.
    sandbox::gear::GearSystem gearSys;
    sandbox::gear::GearView gearView(opt.mute ? nullptr : audio.get());
    gearView.loadHud();
    gearView.build();
    gearView.fitHead(humanSkin); // masks and headphones sized to his head
    auto giveStarterGear = [&gearSys] {
        // What a man like Teo already has at home: the rest is bought, stolen or fenced.
        using G = sandbox::gear::GearId;
        gearSys.kit() = sandbox::gear::GearKit();
        for (G id : {G::Flashlight, G::Binoculars, G::Duffel, G::Headphones, G::Camera, G::FirstAid, G::Lighter})
            gearSys.kit().give(id);
        gearSys.kit().giveMask(sandbox::gear::MaskKind::Bandana);
    };
    giveStarterGear();
    bool gearPhoto = false; // the photo being captured was taken with the gear camera, not the phone
    uint32_t phoneSerial = 0x50000000u;
    if (opt.phoneAt >= 0 || opt.phoneRingAt >= 0 || opt.phone911At >= 0)
        phone.ambientCalls = false; // test runs: only what the flags ask for
    float playSeconds = 0.0f;
    std::string missionShown; // the mission whose lines were last made ahead of time
    bool missionWasFailed = false;
    int lastHuntCash = -1; // hunting's wallet is kept in step with the main one (PlaceSystem)
    const auto hudClock = std::chrono::steady_clock::now();
    sim.bodyEnabled = !opt.nobody;
    bool travelling = false; // a time jump: Teo keeps what he has on him and how he feels
    auto makePlaces = [&] {
        if (places)
            places->shutdown(sim);
        if (bodyShops)
            bodyShops->shutdown(sim);
        placesView.reset();
        places = std::make_unique<sandbox::PlaceSystem>(*world.world);
        places->setCatalogue(&furnitureStream.pieces());
        bodyShops = std::make_unique<sandbox::body::BodyShops>(*world.world);
        // The map comes first (an older save's explored-area line is read and set aside).
        mapUi = std::make_unique<sandbox::map::MapUi>(*world.world);
        mapUi->loadFont();
        if (opt.hasWaypoint)
            mapUi->setWaypoint({opt.waypoint[0], opt.waypoint[1]});
        if (opt.mapReveal)
            mapUi->fog().revealAll();
        // The body is saved in the same file as the places.
        if (!travelling)
            loot.reset(); // a new game: nothing taken, nothing carried
        bigGarage = std::make_unique<sandbox::buildings::MarinaGarageKeeper>(*world.world); // (before the save loads)
        places->saveExtra = [&sim, &phone, &gigs, &gearSys, &loot, &mapUi, &interiorSys, &bigGarage](std::ostream& f) {
            if (bigGarage)
                bigGarage->save(f);          // big vehicles kept in Marina Towers' garage
            phone.save(f);                   // Teo's phone: texts, settings
            gigs.board.save(f);              // the gig apps: ratings, earnings, streaks
            for (const std::string& l : gearSys.kit().save())
                f << l << "\n";             // his equipment: what he owns, charge, what he has on
            loot.save(f);                    // valuables taken, the haul
            sim.body().save(f);
            sim.grid().save(f);              // the Blackout Sequence's progress
            sim.services().record().save(f); // fines owed, warrants
            sim.destruction().save(f);       // buildings blown open or brought down
            sim.fuel().save(f);              // gas stations burnt out
            sim.reactor().save(f);           // Unit 0 and its fallout
            sim.construction().save(f);      // rebuilds and the city's own building sites
            sim.heroes().save(f);            // cooling towers, stacks and water towers brought down
            sim.spans().save(f);             // bridge decks and El spans brought down
            sim.skyscrapers().save(f);       // towers brought down, whole or in part
            sim.weather().save(f);           // the weather: regime, storm cells, the ground's water
            sim.stormDamage().save(f);       // trees down, poles snapped, wires on the ground, stumps
            if (interiorSys)
                interiorSys->save(f);        // what you've pocketed from people's homes
            sim.memory().save(f);            // what the residents remember of Teo
            sim.cases().save(f);             // the detectives' case files on him
            sim.memorials().save(f);         // candles and flowers where people died
            sim.encounters().save(f);        // street events: how each has gone (helped, took advantage, walked on)
            sim.life().changes().save(f);    // the dead, the leavers, funerals (life/Changes.h)
            sim.feuds().save(f);             // residents' own feuds: how each has gone (memory/Feuds.h)
        };
        places->loadExtra = [&sim, &phone, &gigs, &gearSys, &loot, &mapUi, &interiorSys, &bigGarage](const std::string& line) {
            if (bigGarage && bigGarage->loadLine(line))
                return;
            if (mapUi && mapUi->fog().loadLine(line))
                return; // an older save's fog of war: read so it isn't left over, never shown (the map has no fog)
            if (phone.loadLine(line) || gigs.board.loadLine(line) || gearSys.kit().load(line) || loot.loadLine(line))
                return;
            if (interiorSys && interiorSys->loadLine(line))
                return;
            if (sim.services().record().loadLine(line) || sim.destruction().loadLine(line) || sim.fuel().loadLine(line) ||
                sim.reactor().loadLine(line) || sim.construction().loadLine(line) || sim.heroes().loadLine(line) || sim.spans().loadLine(line) ||
                sim.skyscrapers().loadLine(line) || sim.stormDamage().loadLine(line) ||
                sim.weather().loadLine(line) || sim.memory().loadLine(line) || sim.cases().loadLine(line) || sim.encounters().loadLine(line) ||
                sim.memorials().loadLine(line) || sim.life().changes().loadLine(line) || sim.feuds().loadLine(line))
                return;
            if (!sim.grid().loadLine(line))
                sim.body().loadLine(line);
        };
        if (!travelling)
            sim.body() = sandbox::body::Body();
        interiorSys = std::make_unique<sandbox::interiors::InteriorSystem>(*world.world); // before the save loads
        interiorSys->streamInBackground(true); // furnishing the next blocks never stalls a frame
        interiorSys->setPhysics(&sim.physics()); // shut doors are solid
        if (opt.life) {
            occupants = std::make_unique<sandbox::interiors::Occupants>();
            for (int s = 0; s < sandbox::interiors::Occupants::kDuvetStyles; ++s)
                for (int k = 0; k < sandbox::interiors::Occupants::kDuvetShapes; ++k)
                    duvetMeshes.push_back(std::make_unique<redline::Mesh>(sandbox::interiors::Occupants::duvetMesh(s, k)));
        }
        lean = std::make_unique<sandbox::interiors::TheLean>(*world.world);
        if (lean->present()) {
            lean->setPhysics(&sim.physics());
            leanFrame = std::make_unique<redline::Mesh>(sandbox::interiors::TheLean::frameMesh(lean->unitWidth(), lean->unitHeight()));
            leanGlass = std::make_unique<redline::Mesh>(sandbox::interiors::TheLean::glassMesh(lean->unitWidth(), lean->unitHeight()));
        }
        sim.memory().clear();
        sim.cases().clear();
        sim.memorials().clear();
        sim.life().changes().clear();
        sim.feuds().clear();
        if (!travelling)
            giveStarterGear();
        if (timeTravel)
            places->savePath = "redline_timetravel_save.txt"; // never the crime game's file
        if (opt.gearAll)
            gearSys.kit().giveAll();
        if (opt.ownHomes) {
            places->savePath = "redline_save_screenshots.txt";
            places->ownAllHomes();
        } else if (!opt.freshGame) {
            places->load(places->savePath);
            sim.applyConstructionLots(); // lots mid-rebuild come off the map again
        }
        placesView = std::make_unique<sandbox::PlacesView>(*places, furnitureData);
        placesView->loadHud();
        sim.beforePhysicsStep = nullptr;
        towerViews.clear();
        towers.clear();
        for (const sandbox::buildings::TowerLayout* layout : sandbox::buildings::liftBuildings(*world.world)) {
            towers.push_back(std::make_unique<sandbox::buildings::TowerSystem>(*world.world, sim.physics(), layout));
            towerViews.push_back(std::make_unique<sandbox::buildings::TowerView>(
                *towers.back(), [&placesView](int id) { return placesView ? placesView->furnitureMesh(id) : nullptr; }));
            towerViews.back()->loadHud();
        }
        // Indoors (the towers' floors, the places' rooms): no snow prints there, no rain.
        sim.indoorsAt = [&towers, &places, &vehicleShowroom](const glm::vec3& p) {
            if (vehicleShowroom.isOpen() && vehicleShowroom.contains(p))
                return true; // the dev hall: a dry floor (vvslov 12-26: its cars drove in snow)
            for (const auto& t : towers)
                if (t->inRoom(p))
                    return true;
            return places && places->inRoom(p);
        };
        collection = std::make_unique<sandbox::buildings::CollectionSystem>(*world.world);
        for (int i = 0; i < std::min(opt.collectionFound, int(sandbox::buildings::collection().size())); ++i)
            story.set(sandbox::buildings::collectionKey(sandbox::buildings::collection()[size_t(i)]), 1);
        sim.beforePhysicsStep = [&towers, &interiorSys, &lean, &tt, &sim, &periodTraffic, &periodHarbour](float s) {
            if (tt)
                tt->step(sim, s);
            periodTraffic.step(sim.world(), sim.physics(), sim.player().focus(), double(sim.time()), s);
            periodHarbour.setWorld(sim.world(), sim.physics());
            for (auto& t : towers)
                t->step(s);
            if (lean)
                lean->step(s);
            if (interiorSys)
                interiorSys->lifts().step(s, sim.player().feet()); // the generated buildings' lifts
        };
        if (missions)
            missions->abandon(sim, story);
        missions = std::make_unique<sandbox::story::MissionSystem>(*world.world);
        if (!timeTravel && worldYear == 0) // the crime story stays in the crime game, and in its own day
            missions->load(redline::assetPath("missions"));
    };
    loading.stage("Places, shops and missions", 0.76f);
    makePlaces();
    // Saving: the autosave (slot 0) after a mission, buying a home, sleeping...; slots 1-5 from the pause menu.
    auto storyProgress = [&]() -> std::string {
        if (timeTravel)
            return tt->circuits.present.text();
        if (!missions)
            return "Free roam";
        std::string last;
        int act = 0;
        for (const sandbox::story::Mission& m : missions->missions())
            if (m.kind == sandbox::story::MissionKind::Story && story.get("done." + m.id)) {
                last = m.title;
                act = m.act;
            }
        if (last.empty())
            return story.flags().empty() ? "Free roam" : "Story: just started";
        return "Story: " + last + (act > 0 ? " (Act " + std::to_string(act) + ")" : "") + " done";
    };
    // Every system's part of a save (save/GameSave.h), the slots on disk and
    // the background writer (save/SaveStore.h). Other systems add their own
    // sections to `saves` (see save/SaveRegistry.h).
    sandbox::save::SaveRegistry saves;
    sandbox::save::SessionState saveSession;
    sandbox::save::SaveWriter saveWriter; // (quitting waits for a save still being written)
    {
        sandbox::save::GameRefs refs;
        refs.sim = &sim;
        refs.places = [&places] { return places.get(); };
        refs.story = &story;
        refs.phone = &phone;
        refs.session = &saveSession;
        refs.seasons = &seasons;
        sandbox::save::registerGameSections(saves, refs);
        // The gig apps: ratings, earnings, streaks (gigs/GigBoard).
        saves.addLines(
            "gigs", 1, 1, [&gigs](std::ostream& f) { gigs.board.save(f); },
            [&gigs](const std::string& l, int) { return gigs.board.loadLine(l); }, [&gigs] { gigs.board = {}; },
            sandbox::save::order::People + 50);
        // Valuables taken, the haul (valuables/LootSystem).
        saves.addLines(
            "loot", 1, 1, [&loot](std::ostream& f) { loot.save(f); },
            [&loot](const std::string& l, int) { return loot.loadLine(l); }, [&loot] { loot.reset(); },
            sandbox::save::order::Economy + 40);
        // Teo's equipment (gear/GearKit): what he owns, charges, what he has on.
        saves.addLines(
            "gear", 1, 1,
            [&gearSys](std::ostream& f) {
                for (const std::string& l : gearSys.kit().save())
                    f << l << "\n";
            },
            [&gearSys](const std::string& l, int) { return gearSys.kit().load(l); },
            [&] {
                giveStarterGear();
                if (opt.gearAll)
                    gearSys.kit().giveAll();
            },
            sandbox::save::order::Player - 10);
    }
    // Stats and the 100% checklist (save/Stats.h, save/Completion.h).
    sandbox::save::StatsTracker statsTracker;
    float completionRefreshIn = 0.0f;
    auto refreshCompletionNow = [&] {
        sandbox::save::CompletionSources src;
        src.story = &story;
        src.missions = missions.get();
        src.places = places.get();
        src.hunting = &sim.hunting();
        sandbox::save::refreshCompletion(src);
    };
    // The whole game as a save file's text (fast: the writing happens on the writer's thread).
    auto captureSave = [&] {
        if (tt) { // the time car's year and purse ride in the story flags
            tt->purse.settle(places->cash());
            tt->save(story);
        }
        sandbox::save::stats().add("general.saves");
        refreshCompletionNow();
        saveSession.timeOfDay = timeOfDay;
        saveSession.playSeconds = playSeconds;
        ++saveSession.saveCount;
        const std::string where =
            placeName(*world.world, sim.playerCar() ? sim.playerCar()->current.position : sim.player().feet());
        return sandbox::save::writeArchive(saves.capture(
            sandbox::save::makeMeta(where, storyProgress(), saveSession, places ? places->cash() : 0), sandbox::save::buildName()));
    };
    // Manual slots wait for the write (the menu says whether it worked); the
    // autosave and quicksave are written in the background and toast when done.
    // Each save's picture: the world without the HUD (renderer.captureFrame). The
    // pause menu takes one as it opens (for saves from the menu); the quicksave
    // and autosave ask for one and it's written a frame after them.
    redline::image::Rgba pausePicture;
    bool pictureWanted = false, pictureForPause = false, photoWanted = false;
    std::vector<sandbox::save::SlotId> picturesFor;
    auto requestPicture = [&] {
        renderer.captureFrame = true;
        pictureWanted = true;
    };
    auto saveToSlot = [&](sandbox::save::SlotId slot) {
        std::string why;
        const bool ok = saveWriter.writeNow(slot, captureSave(), &why, pausePicture);
        if (!ok)
            frontEnd.toast("COULDN'T SAVE: " + why);
        return ok;
    };
    // Why saving isn't allowed right now ("" = it is): the pause menu, the quicksave, the timed autosave.
    auto saveBlockedWhy = [&]() -> std::string {
        if (missions && !missions->canSave())
            return "CAN'T SAVE DURING A MISSION";
        if (sim.services().wanted().stars() > 0)
            return "CAN'T SAVE WITH THE POLICE AFTER YOU";
        if (sim.wasted() || sim.busted())
            return "CAN'T SAVE RIGHT NOW";
        return "";
    };
    float lastAutosaveAt = 0.0f; // play time of the last autosave (the timed one waits 10 minutes after any)
    double quickloadArmedUntil = -1.0;
    auto autosave = [&] {
        if (opt.ownHomes || (missions && !missions->canSave()))
            return false;
        lastAutosaveAt = playSeconds;
        places->save(places->savePath); // (the free-roam file that's read at start-up)
        saveWriter.write(sandbox::save::autosaveSlot(0), captureSave());
        picturesFor.push_back(sandbox::save::autosaveSlot(0));
        requestPicture();
        return true;
    };
    auto hookMissions = [&] {
        places->onPersist = autosave;
        missions->setTimeOfDay = [&](int t) {
            dayCycle = false;
            timeOfDay = std::clamp(t, 0, int(TimeOfDay::Count) - 1);
            applyEnvironment();
        };
        missions->giveCash = [&](int d) {
            if (d >= 0)
                places->addCash(d);
            else
                places->spend(std::min(-d, places->cash()));
        };
        missions->autosave = [&] { autosave(); };
        missions->speaking = [&] { return missionVoice.speaking() || teoVoice.speaking(); };
        gigs.pay = [&](int d) { places->addCash(d); };
        gigs.hook(*missions, story, sim);
        missions->openBoard = [&](const sandbox::story::Mission& m) {
            if (m.id == "bail_skip")
                bountyAsked = true;
            else if (m.id == "repo")
                repoAsked = true;
        };
    };
    hookMissions();
    sandbox::ServiceView serviceView;
    serviceView.drawSubtitles = false; // (the shared subtitle stack has them)
    serviceView.banners = false;       // (the death screen says it, in our own words)
    sandbox::city::CityView cityView;
    sandbox::investigation::SceneView sceneView;
    sandbox::dice::DiceView diceView;
    sandbox::activities::BarPool barPool;   // pool in the bars (gigs J7)
    sandbox::activities::PoolView poolView;
    sandbox::activities::BarDarts barDarts; // darts at the oche (gigs J7)
    sandbox::activities::DartsView dartsView;
    sandbox::activities::BarShuffle barShuffle; // table shuffleboard (gigs J7)
    sandbox::activities::ShuffleView shuffleView;
    sandbox::activities::BarDice barDice; // bar dice + Shake of the Day at the counter (gigs J7)
    sandbox::activities::BarDiceView barDiceView;
    sandbox::activities::BarCornhole barCornhole; // bags at the beer garden (gigs J8)
    sandbox::activities::CornholeView cornholeView;
    sandbox::activities::ParkChess parkChess; // blitz with the park hustlers at the lakefront pavilion (gigs J8)
    sandbox::activities::ChessView chessView;
    sandbox::activities::GolfRound golfRound; // Bogey Bay mini golf (gigs J8)
    sandbox::activities::GolfView golfView;
    sandbox::activities::BattingCage battingCage; // Sweet Spot batting cages (gigs J8)
    sandbox::activities::CageView cageView;
    sandbox::activities::Raceway raceway; // Lead Foot Raceway rental karts (gigs J8)
    sandbox::activities::KartView kartView;
    sandbox::activities::SkateSession skate; // the Grindhouse skate plaza (gigs J8)
    sandbox::activities::SkateView skateView;
    sandbox::HeavyLoadView heavyLoadView; // a dump truck's stone and a mixer's concrete pouring, and the heaps they leave
    sandbox::encounters::EncounterView encounterView; // dropped bags, subtitles, the E prompt
    std::vector<sandbox::encounters::Spoken> encounterLines; // this frame's (the HUD and the audio both see them)
    redline::FlyCamera diceCamera; // over the pit while Teo's in a dice game
    diceCamera.nearPlane = 0.08f;
    // Climbing into an excavator and working it: over his shoulder, then the operator's high view.
    redline::FlyCamera exCamera;
    exCamera.nearPlane = 0.08f;
    float exHeading = 0.0f;
    bool wasInExcavator = false;
    // The phone's camera (rear or selfie) when its app is open (phone/Phone.h).
    redline::FlyCamera phoneCamera;
    phoneCamera.nearPlane = 0.04f;
    bool phoneCamNow = false;
    glm::vec3 phoneLensAt(0.0f); // where the phone's lens is (Teo's hand goes just behind it)
    // Traffic stops: the dash cam, the prompt, the citation (services/TrafficStopView.h).
    sandbox::TrafficStopView stopView;
    stopView.dashCamAuto = opt.dashCam;
    redline::FlyCamera dashCamera;
    dashCamera.fovY = 78.0f; // a wide in-car lens
    dashCamera.nearPlane = 0.08f;
    bool patrolsOn = true;
    // Crashed cars: bent bodies, swinging and fallen-off panels, smoke, fuel (vehicles/softbody).
    if (opt.scissorDoors) // (drawing only: the models' doors swing up instead of out)
        for (const sandbox::CarModelData& m : sim.carModels())
            const_cast<sandbox::CarModelData&>(m).scissorDoors = true;
    sandbox::softbody::DamageView damageView(sim.carModels(), sim.cars().crashes());
    // A wreck with its hood sprung or gone shows the car's own engine bay when its full model is held.
    damageView.ownBay = [&](int model, float dist) -> const redline::Mesh* {
        return model >= 0 && size_t(model) < sim.carModels().size() ? oneOffDetail.bay(model, sim.carModels()[size_t(model)], dist) : nullptr;
    };
    // (Torn-off wheels are drawn with their model's wheel mesh, looked up every frame: a supercar's
    // meshes are made again when its pack is read in or let go, so a pointer kept from start-up
    // would point at a freed mesh. That crashed vvslov's game on 12-23 when a Kestrel Terra lost a wheel.)
    std::vector<const redline::Mesh*> debrisWheels;
    // The police radio: her calls as subtitles over real radio key-up, static and squelch (no synthetic voices).
    sandbox::DispatchRadio dispatchRadio(opt.radio && !opt.mute ? audio.get() : nullptr);
    serviceView.subtitles = opt.subtitles;
    if (opt.carry)
        sim.setCarrying("black duffel bag");
    sim.servicesEnabled = opt.services;
    if (opt.weapon >= 0) {
        const auto id = sandbox::combat::WeaponId(std::clamp(opt.weapon, 0, sandbox::combat::kWeaponCount - 1));
        if (!sim.combat().owned(id))
            sim.combat().give(id, sandbox::combat::weaponInfo(id).startAmmo); // (hunting guns: normally bought)
        sim.combat().select(id);
    }

    bool flying = opt.fly || opt.hasCamera || opt.aircraftCamSet;
    redline::FlyCamera camera;
    camera.farPlane = 16000.0f; // the island is 13 km across
    sandbox::ThirdPersonCamera follow;
    follow.dressing = [&world](const glm::vec3& a, const glm::vec3& b, float r) {
        return world.world ? sandbox::streetDressingSweep(*world.world, a, b, r) : 1.0f;
    };
    sandbox::ChaseCamera chase;
    // Getting in and out: the view blends between the shoulder and the chase camera (camera/CameraHandoff.h).
    sandbox::cam::CameraHandoff handoff;
    // Hard landings: one blown-out teal frame settling over 1.2 s (hud/ScreenMoments.h).
    sandbox::hud::ScreenMoments moments;
    sandbox::hud::LandingDetector footLanding, carLanding;
    footLanding.threshold = 9.0f; // about a 4 m drop (a jump off a wall doesn't flash)
    carLanding.threshold = 5.5f;  // about a 1.5 m drop off a crest
    bool landingInCar = false;
    // Killed or arrested: the cut, the slow motion, the red and grey, our own word (hud/DeathScreen.h).
    sandbox::hud::DeathScreen death;
    death.loadFonts();
    // The weapon grid (hud/WeaponGrid.h) replaces the old ring on Tab.
    sandbox::hud::WeaponGrid weaponGrid;
    weaponGrid.loadFonts();
    combatView.externalWheel = true;
    std::vector<sandbox::hud::GearEntry> gridGear;   // Teo's equipment (gear::GearKit::wheelEntries() once it lands)
    std::vector<sandbox::hud::ItemEntry> gridItems;  // pocket items, refreshed each frame
    bool wasDown = false, wasCuffed = false;
    sandbox::CinematicCamera cinema; // cutscene and scripted shots (mission `shot` steps)
    sandbox::CameraTrauma trauma;    // shake from blasts, collapses, crashes (every camera)
    sandbox::ActionBeats beats;      // short cinematic angles on big moments
    sandbox::CinematicDriving driveCam; // hold N while driving: auto-directed angles on the car
    uint32_t chaseCar = 0; // the car the chase camera was last snapped behind
    glm::vec3 lastFollowed{0.0f}; // where the camera's target was last frame
    bool seatEyeView = false; // looking from his eyes in an aircraft's seat (see the camera's eyeView)
    auto faceCameraBehindPlayer = [&] {
        follow.yaw = glm::degrees(sim.player().yaw()) * -1.0f + 180.0f; // look the way the player faces
        follow.pitch = -10.0f;
        follow.snapTo(sim.player().focus());
    };
    auto goToSpawn = [&] {
        glm::vec3 pos, target;
        world.world->findSpawn(pos, target);
        camera.position = pos;
        camera.lookAt(target);
        char where[160];
        std::snprintf(where, sizeof where, "Start: outside a shop at %.1f %.1f %.1f (yaw %.0f)", pos.x, pos.y, pos.z,
                      camera.yaw);
        redline::log::info(where);
    };
    goToSpawn();
    faceCameraBehindPlayer();
    if (opt.hasCamera) {
        camera.position = {opt.cam[0], opt.cam[1], opt.cam[2]};
        camera.yaw = opt.cam[3];
        camera.pitch = opt.cam[4];
        if (opt.camFov > 1.0f)
            camera.fovY = opt.camFov;
    }
    if (opt.hasView) {
        follow.yaw = opt.view[0];
        follow.pitch = opt.view[1];
        follow.distance = opt.view[2];
    }
    bool streamingFrozen = false;
    // --- Settings: applied now, and again whenever the menus change them ---
    int appliedTextures = -1;
    bool appliedDisplay = false;
    // The handling file: reloaded when saved (or from the dev menu), every car retuned on the spot.
    sandbox::HandlingWatch handlingWatch(sandbox::handlingPath());
    auto reloadHandlingNow = [&] {
        if (handlingWatch.path().empty()) {
            frontEnd.toast("NO HANDLING FILE");
            return;
        }
        std::string report;
        if (!sim.reloadHandling(handlingWatch.path(), &report)) {
            redline::log::warn("Couldn't read the handling file " + handlingWatch.path());
            frontEnd.toast("HANDLING FILE UNREADABLE");
            return;
        }
        redline::log::info("Handling reloaded from " + handlingWatch.path() + (report.empty() ? "" : ":\n" + report));
        frontEnd.toast(report.empty() ? "HANDLING RELOADED" : "HANDLING RELOADED, WITH PROBLEMS (SEE LOG)");
    };
    // The population table: reloaded when saved (or from the dev menu).
    sandbox::HandlingWatch populationWatch(sandbox::populationPath());
    auto reloadPopulationNow = [&] {
        std::FILE* f = populationWatch.path().empty() ? nullptr : std::fopen(populationWatch.path().c_str(), "rb");
        if (!f) {
            frontEnd.toast("NO POPULATION FILE");
            return;
        }
        std::string text, report;
        char buf[4096];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0)
            text.append(buf, n);
        std::fclose(f);
        sandbox::PopulationTable table = sandbox::builtInPopulation();
        if (!sandbox::applyPopulation(text, table, &report)) {
            frontEnd.toast("POPULATION FILE UNREADABLE");
            return;
        }
        sandbox::setPopulation(table);
        redline::log::info("Population reloaded from " + populationWatch.path() + (report.empty() ? "" : ":\n" + report));
        frontEnd.toast(report.empty() ? "POPULATION RELOADED" : "POPULATION RELOADED, WITH PROBLEMS (SEE LOG)");
    };
    auto applySettings = [&] {
        serviceView.subtitles = settings.subtitles || opt.subtitles; // the police radio's subtitles follow the menu's
        sandbox::gore::setGoreLevel(sandbox::gore::GoreLevel(settings.goreLevel));
        using namespace sandbox::ui;
        window.setVsync(opt.vsync && settings.vsync);
        window.setBindings(settings.bindings);
        redline::LookSettings look;
        look.mouseSensitivity = settings.mouseSensitivity;
        look.invertMouseY = settings.invertMouseY;
        look.padLookSpeed = settings.padSensitivity;
        look.invertPadY = settings.invertPadY;
        look.padDeadzone = settings.padDeadzone;
        window.setLook(look);
        streamer.setLodRange(sandbox::LayerDetailed, opt.worldDetail >= 0 ? opt.worldDetail : worldDetailDistanceFor(settings.worldDetail));
        // Portals P3: shop and building interiors (seen only through windows from the street) reach
        // 60 m at Low world detail and 100 m at Medium instead of 150 m.
        streamer.setExtraLayerRange(0, interiorsReachFor(settings.worldDetail));
        renderer.cloudQuality = opt.cloudQuality >= 0 ? opt.cloudQuality : std::clamp(settings.clouds, 0, 2);
        renderer.smokeQuality = std::clamp(settings.clouds, 0, 2); // smoke volumes march 16 / 24 / 32 steps with the cloud setting
        const int shadowSetting = opt.shadows >= 0 ? opt.shadows : settings.shadows; // (--shadows: this run only, not saved)
        renderer.shadowsEnabled = shadowSetting > 0;
        renderer.shadowDistance = shadowDistanceFor(shadowSetting);
        renderer.shadowRadius = shadowRadiusFor(shadowSetting);
        renderer.ambientOcclusion = settings.ambientOcclusion;
        renderer.rayTracing = opt.rayTracing || settings.rayTracing;
        renderer.variableRateShading = settings.variableRateShading && !opt.noVrs;
        renderer.reflectionsEnabled = settings.reflections;
        renderer.setLocalExposureLevel(opt.localExposure >= 0 ? opt.localExposure : settings.localExposure);
        renderer.showLocalExposure = opt.showLocalExposure;
        renderer.reflectionStrength = opt.reflectionStrength >= 0.0f ? opt.reflectionStrength : settings.reflectionStrength;
        renderer.bloomEnabled = settings.bloom;
        renderer.antiAliasing = settings.antiAliasing;
        renderer.temporalAA = settings.temporalAA && opt.temporalAA;
        renderer.motionBlurStrength = opt.motionBlur >= 0.0f ? opt.motionBlur : settings.motionBlur;
        renderer.motionBlur = renderer.motionBlurStrength > 0.0f;
        renderer.filmLook = std::clamp(opt.filmLook >= 0.0f ? opt.filmLook : settings.filmHighlights * (opt.strongColours ? 1.0f : 0.25f), 0.0f, 1.0f);
        renderer.lensEffects = settings.lensEffects && opt.lens;
        renderer.renderScale = opt.renderScale > 0.0f ? opt.renderScale : renderScaleFor(settings.renderScale);
        renderer.dlssMode = opt.dlss >= 0 ? opt.dlss : settings.dlss;
        renderer.frameGeneration = opt.frameGen >= 1 ? opt.frameGen : settings.frameGeneration + 1;
        renderer.reflexMode = opt.reflex >= 0 ? opt.reflex : settings.reflex;
        if (sandbox::ui::gpuInfo().faked) { // --gpu-profile: the pretend card has none of these
            renderer.dlssMode = 0;
            renderer.frameGeneration = 1;
            renderer.rayTracing = false;
        }
        vehicleMemory.setBudgetMB(double(settings.vehicleMemoryMB));
        {
            static const float sun = renderer.volumetricSun, lamps = renderer.volumetricLamps;
            const bool on = settings.volumetricLight && opt.volumetrics;
            renderer.volumetricSun = on ? sun : 0.0f;
            renderer.volumetricLamps = on ? lamps : 0.0f;
        }
        renderer.display.brightness = settings.brightness;
        renderer.display.gamma = settings.gamma;
        renderer.display.filmGrain = settings.filmGrain;
        renderer.display.colorblind = settings.colorblind;
        renderer.display.colorblindStrength = settings.colorblindStrength;
        follow.fovY = settings.fov;
        chase.baseFov = settings.fov - 2.0f;
        // Textures: rebuilt only when their quality changes (takes a few seconds), not in test runs that set their own.
        if (opt.textureSize > 0 && opt.textureSize == 2048 && appliedTextures != settings.textureQuality) {
            if (appliedTextures >= 0) {
                const uint32_t px = uint32_t(textureSizeFor(settings.textureQuality));
                putTextures(px);
                redline::log::info("Textures rebuilt at " + std::to_string(px) + " px");
            } else if (settings.textureQuality < 2) {
                putTextures(uint32_t(textureSizeFor(settings.textureQuality)));
            }
            appliedTextures = settings.textureQuality;
        }
        if (!appliedDisplay && !testRun) {
            window.setWindowMode(redline::WindowMode(settings.windowMode), settings.width, settings.height);
            appliedDisplay = true;
        }
    };
    applySettings();
    renderer.sceneProbe = opt.probe;
    if (!opt.bounce)
        renderer.bounceLight = 0.0f;

    // --- The dev menu (` in game): quick tools for playtesting ---
    float devTimeScale = 1.0f;
    bool infiniteAmmo = false;
    bool devCarBoost = opt.boostAt >= 0; // dev menu VEHICLES: "Boost for cars" (its key: Controls, "Boost")
    float carBoostBurst = 0.0f;          // s left of a tapped burst
    struct Scheduled {
        float at;
        std::function<void()> run;
    };
    std::vector<Scheduled> devSchedule; // things a test sets off over the next few seconds
    float devClock = 0.0f;
    struct Benchmark {
        bool running = false;
        float time = 0.0f;
        std::vector<float> frames;
    } bench;
    sandbox::ui::TitleScene benchPath(*world.world, true);
    // The title montage's streaming request list and its player (see the title block in the loop).
    struct TitleList {
        const sandbox::ui::TitleScene* scene = nullptr;
        redline::srl::Sequence sequence;
        redline::srl::Player player;
        bool firstReady = false, saved = false;
        float fov = 70.0f;
    } titleList;
    int devTrailerPick = 0;
    int devCarModel = 0, devSpecies = 0, devTownPick = 0, devLandmarkPick = 0, devPoiPick = 0;
    std::vector<int> devClassPick;       // dev menu VEHICLES: the pick on each class's list (by VehicleClass)
    int devBikePick = 0, devBoatPick = 0, devAircraftPick = 0; // and on the bikes', boats' and aircraft lists
    int devShowroomRow = 0;               // the vehicle showroom's row to go to
    // Helpers the dev menu's buttons call later (so they outlive the block that registers them).
    auto playerAhead = [&](float d) {
        const float y = sim.player().yaw();
        return sim.player().feet() + glm::vec3(std::sin(y), 0.0f, std::cos(y)) * d;
    };
    // How far round a teleport's arrival the streets must be in (as the old blocking preload), and how long a frame
    // may spend putting them on the GPU meanwhile (the screen's black: more than in play, never all of it at once).
    constexpr float kArrivalRadius = 400.0f;
    constexpr float kArrivalUploadMs = 8.0f;
    const float uploadBudgetMs = streamer.settings().uploadBudgetMs;
    struct Arrival {
        bool active = false;
        glm::vec2 at{0.0f};
        float yaw = 0.0f;
        std::string name;
        double started = 0.0;
        float black = 0.0f; // the black screen over it (1 while loading, then fading out)
        long frames = 0;    // frames it took (logged)
        void begin(glm::vec2 where, float y, const std::string& n, double now)
        {
            active = true, at = where, yaw = y, name = n, started = now, black = 1.0f, frames = 0;
        }
    } arrival;
    // A dev menu jump (a teleport, leaving the vehicle showroom) doesn't freeze the frame while the place
    // loads (12-26 night playtest: 990 ms in one frame, 708 meshes and 408 MB): Teo goes there at once, the
    // game holds behind a black screen, and the ground and streets come in a frame at a time (Arrival below).
    auto teleport = [&](glm::vec2 at, const std::string& name) {
        redline::profile::Scope scope("teleport");
        flying = false;
        const float ground = std::max(world.world->groundHeight(at), 0.0f);
        sim.spawnPlayer({at.x, ground + 0.5f, at.y}, sim.player().yaw(), false);
        faceCameraBehindPlayer();
        streamer.jumped(sim.player().focus());
        arrival.begin(at, sim.player().yaw(), name, window.time());
    };
    // Saving, loading and the story from the menus.
    // --- Time travel: another year's city, swapped in under the car ---
    std::map<Era, std::shared_ptr<const sandbox::World>> eras; // kept: layouts worked out once are filed under the world's address
    std::future<WorldData> eraBuild;                           // the destination's city, made while you drive
    Era eraBuilding{-1, {}};
    const bool encountersWanted = sim.encountersEnabled;
    bool paperWasUp = false, paperShown = false; // the newspaper has the keys
    eras[worldEra] = world.world;
    auto buildEra = [&](const Era& era, unsigned threads) {
        const auto it = eras.find(era);
        return buildWorldData(town, seed, era.first, era.second, it != eras.end() ? it->second : nullptr, threads);
    };
    // Puts the simulation in that era's city (its year: WorldSettings::year, 0 and up). Teo keeps his body, gear and loot,
    // and the cash that had been printed by then (timetravel/Purse.h: whoever changes the year settles the purse first).
    auto enterYear = [&](const Era& era) {
        const int year = era.first;
        const auto t0 = std::chrono::steady_clock::now();
        const bool newCity = era != worldEra;
        const int cash = tt->purse.travel(tt->circuits.present.year); // the bills that are good there
        const float health = sim.health();
        if (newCity) {
            WorldData data;
            if (eraBuild.valid()) {
                data = eraBuild.get(); // (waits for it, if it isn't done)
                if (eraBuilding != era)
                    data = buildEra(era, 0);
            } else {
                data = buildEra(era, 0);
            }
            eras[era] = data.world;
            world = uploadWorld(data);
            worldYear = year;
            worldEra = era;
        }
        // The season first: the chunks are built with their street trees in it.
        sandbox::weather::WeatherSystem& wx = sim.weather();
        opt.date = tt->circuits.present.dayOfYear();
        seasons.mode = sandbox::weather::SeasonMode::Fixed;
        seasons.fixedDay = opt.date;
        wx.setDayOfYear(opt.date);
        const bool newLeaves = sandbox::streetTreePhase(wx.month()) != sandbox::streetTreePhase(sandbox::streetTreeMonth());
        sandbox::setStreetTreeMonth(wx.month());
        travelling = true;
        tt->deeds.leave(sim);
        sim.setWorld(world.world);
        if (newCity) {
            frontEnd.setWorld(*world.world);
            benchPath = sandbox::ui::TitleScene(*world.world);
            grass.clear();
            trees.clear();
            undergrowth.clear();
            rocks.clear();
            clutter.clear();
            streetPropCache.clear();
            neonSigns.removeChunk(kStreetNeon);
            dressStreets(*world.world);
            hangSignals(*world.world);
        }
        if (newCity || newLeaves)
            streamer.reset(chunkGenerator(world.world));
        goreView.clear();
        destructionView.clear();
        fuelView.clear();
        schoolsView.clear();
        explosionFx.clear();
        nuclearView.clear();
        constructionView.clear();
        heroView.clear();
        spansView.clear();
        makePlaces();
        hookMissions();
        travelling = false;
        places->addCash(cash - places->cash());
        sim.changeHealth(health - sim.health());
        sim.encountersEnabled = encountersWanted && year == 0; // their lines are today's
        // What that day has on the ground.
        wx.settleSnow(opt.snow >= 0.0f ? opt.snow : sandbox::weather::typicalSnowDepth(wx.dayOfYear()));
        wx.settleFrost(float(tt->circuits.present.hour));
        wx.settleSoil();
        wx.settleLeaves(opt.leaves);
        sim.lakeIce().settle(wx);
        renderer.resetExposure = true;
        tt->enterTown(sim);
        lastLightHour = -100.0f;
        dressedDay = -1; // the crowd dresses for the new day
        char msg[160];
        std::snprintf(msg, sizeof msg, "Time travel: %s, %s city (%d), swapped in %.2f s", tt->circuits.present.text().c_str(),
                      newCity ? "a new" : "the same", year,
                      std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        redline::log::info(msg);
    };
    // The jump itself: everything about the car carries over, and so does its speed.
    auto jumpInTime = [&] {
        const sandbox::Car* car = sim.playerCar();
        tt->purse.settle(places->cash());
        if (!car || !tt->circuits.arrive())
            return;
        const glm::vec3 from = car->current.position;
        const glm::vec3 nose = car->current.rotation * glm::vec3(0, 0, 1);
        float yaw = std::atan2(nose.x, nose.z);
        const float speed = car->vehicle->state().forwardSpeed;
        const int model = car->model, age = car->age;
        const uint32_t pick = car->paintPick;
        const float dirt = car->dirt, damage = car->damage;
        const std::vector<sandbox::Dent> dents = car->dents;
        const bool lights = car->headlights;
        const Era before = worldEra;
        const bool aloft = tt->hover.flying();
        const float rising = car->vehicle->state().velocity.y;
        // The clock only runs forwards: tomorrow at that hour if it's already past it today.
        const auto& date = tt->circuits.present;
        const double hour = double(date.hour) + double(date.minute) / 60.0;
        const double days = std::floor(sim.body().clock() / 24.0);
        enterYear(eraOf(date));
        sim.body().setClock((days + 1.0) * 24.0 + hour);
        glm::vec3 at = sandbox::timetravel::arrivalSpot(*world.world, from, yaw);
        if (aloft)
            at.y = std::max(at.y, from.y); // still up there
        streamer.preload(at, 400.0f);
        if (sandbox::Car* there = sim.spawnCar(model, pick, at, yaw)) {
            there->keep = true;
            there->age = age;
            there->dirt = dirt;
            there->damage = damage;
            there->dents = dents;
            ++there->damageVersion;
            there->headlights = lights;
            tt->carId = there->id;
            glm::vec3 v = glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw)) * speed;
            if (aloft) {
                there->vehicle->teleport(at, glm::angleAxis(yaw, glm::vec3(0, 1, 0)));
                there->vehicle->afterPhysics();
                tt->hover.setFlying(at.y);
                v.y = rising;
            }
            sim.physics().bodies().SetLinearAndAngularVelocity(there->vehicle->body(), redline::physics::toJolt(v),
                                                               redline::physics::toJolt(glm::vec3(0.0f)));
            there->vehicle->rollWheelsAt(speed);
            there->vehicle->gearFor(speed);
            there->vehicle->afterPhysics(); // it knows it's moving before he's in it: arriving isn't a crash
            sim.putPlayerInCar(*there);
        }
        tt->arrived(worldEra != before);
    };
    // A new game: today, a full reactor, and the car at the kerb outside.
    auto beginTimeTravel = [&](bool fresh) {
        if (fresh) {
            const sandbox::timetravel::Date start = tt->home;
            tt->circuits = {};
            tt->circuits.present = start;
            tt->begin(start);
            enterYear(eraOf(start));
        }
        places->addCash(tt->purse.begin(tt->circuits.present.year) - places->cash());
        tt->saucerDay = 0;
        sim.body().setClock(double(tt->circuits.present.hour) + double(tt->circuits.present.minute) / 60.0); // (a new Teo wakes at 8)
        tt->placeCar(sim, sim.player().feet());
    };
    if (tt) {
        tt->setAudio(audio.get());
        tt->load();
        tt->home = tt->circuits.present;
        tt->flags = [&story](const std::string& key) { return story.get(key); };
        tt->enterTown(sim);
        sim.encountersEnabled = encountersWanted && worldYear == 0;
        beginTimeTravel(false);
    }

    // The crime game's time car wakes (Teo at its wheel, or a save made after he was) or goes back to sleep.
    sandbox::weather::SeasonMode seasonsBefore = seasons.mode;
    float dateBefore = opt.date;
    auto wakeTimeCar = [&](uint32_t carId) {
        namespace ttr = sandbox::timetravel;
        seasonsBefore = seasons.mode;
        dateBefore = opt.date;
        ttr::setFirstYear(ttr::kShyTownFirstYear);
        tt = std::make_unique<ttr::TimeTravelGame>(audio.get());
        tt->load();
        tt->circuits.present = ttr::todayAt(sim.weather().dayOfYear(), float(std::fmod(sim.body().clock(), 24.0)));
        tt->home = tt->circuits.present;
        tt->carId = carId;
    };
    auto sleepTimeCar = [&] {
        if (!tt || timeTravel)
            return;
        if (worldYear != 0) {
            tt->circuits.present = tt->home;
            enterYear(Era(0, {}));
        }
        if (sandbox::Car* car = sim.cars().byId(tt->carId); car && car != sim.playerCar())
            sim.cars().remove(car);
        tt.reset();
        timeCarEgg.reset();
        sandbox::timetravel::setFirstYear(sandbox::timetravel::kFirstYear);
        seasons.mode = seasonsBefore; // the calendar is the settings' again
        opt.date = dateBefore;
    };
    auto loadSlot = [&](sandbox::save::SlotId slot) {
        saveWriter.flush(); // a save still being written lands first
        sandbox::save::LoadedSave loaded;
        if (!sandbox::save::loadSlotFile(slot, loaded))
            return false;
        // The time car's year first: a save only says where in it Teo was.
        {
            sandbox::story::StoryState saved;
            if (loaded.archive.isLegacy()) {
                for (const std::string& line : loaded.archive.legacy)
                    saved.loadLine(line);
            } else if (const sandbox::save::Section* sec = loaded.archive.find("story")) {
                for (const std::string& line : sec->lines)
                    saved.loadLine(line);
            }
            if (!timeTravel && saved.get("tt.present_day") == 0)
                sleepTimeCar(); // saved before the car woke
            else if (!timeTravel && !tt)
                wakeTimeCar(0);
            if (tt) {
                tt->restore(saved);
                enterYear(eraOf(tt->circuits.present));
            }
        }
        missions->abandon(sim, story);
        missionVoice.stop();
        const sandbox::save::LoadReport report = saves.apply(loaded.archive);
        if (tt)
            tt->placeCar(sim, sim.player().feet());
        statsTracker.reset();
        completionRefreshIn = 0.0f;
        playSeconds = saveSession.playSeconds;
        timeOfDay = std::clamp(saveSession.timeOfDay, 0, int(TimeOfDay::Count) - 1);
        applyEnvironment();
        flying = false;
        faceCameraBehindPlayer();
        streamer.preload(sim.player().focus(), 400.0f);
        if (loaded.fromBackup)
            frontEnd.toast("THAT SAVE WAS DAMAGED: LOADED ITS BACKUP");
        else if (!report.tooNew.empty())
            frontEnd.toast("MADE BY A NEWER REDLINE: SOME PROGRESS IS KEPT BUT NOT SHOWN");
        return true;
    };
    auto newStory = [&] {
        missions->abandon(sim, story);
        missionVoice.stop();
        saves.resetAll(); // every system back to a new game: money, homes, the world, the story
        sim.applyConstructionLots();
        saveSession = sandbox::save::SessionState{};
        statsTracker.reset();
        completionRefreshIn = 0.0f;
        playSeconds = 0.0f;
        flying = false;
        sleepTimeCar();
        if (tt) {
            beginTimeTravel(true);
            faceCameraBehindPlayer();
            streamer.preload(sim.player().focus(), 400.0f);
            return;
        }
        if (!missions->start(sim, story, "out"))
            frontEnd.toast("THE STORY'S MISSION FILES ARE MISSING");
    };
    {
        sandbox::ui::GameHooks hooks;
        // The menu's rows are save::allSlots() in order: autosaves, quicksave, slots 1-12.
        hooks.slots = [] {
            std::vector<sandbox::ui::SaveSlotView> out;
            for (const sandbox::save::SlotId id : sandbox::save::allSlots()) {
                const sandbox::save::SlotInfo sum = sandbox::save::readSlotInfo(id);
                sandbox::ui::SaveSlotView v;
                v.title = sandbox::save::slotTitle(id);
                v.exists = sum.exists;
                v.readOnly = id.kind != sandbox::save::SlotKind::Manual; // the game's own (autosaves, quicksave)
                if (sum.exists) {
                    std::error_code ec;
                    if (std::filesystem::exists(sandbox::save::thumbFile(id), ec))
                        v.picture = sandbox::save::thumbFile(id);
                    std::string d = sum.place;
                    for (const std::string& part : {sum.progress, sum.when, sandbox::save::playTimeText(sum.playSeconds)})
                        if (!part.empty())
                            d += (d.empty() ? "" : "  |  ") + part;
                    if (sum.newer)
                        d += "  |  NEWER VERSION";
                    if (sum.damaged)
                        d = sum.fromBackup ? "DAMAGED: LOADS ITS BACKUP  |  " + d : "DAMAGED: CAN'T BE LOADED";
                    for (char& ch : d)
                        ch = char(std::toupper(static_cast<unsigned char>(ch)));
                    v.detail = d;
                }
                out.push_back(v);
            }
            return out;
        };
        auto slotAt = [](int row) {
            const std::vector<sandbox::save::SlotId> all = sandbox::save::allSlots();
            return all[size_t(std::clamp(row, 0, int(all.size()) - 1))];
        };
        hooks.save = [&, slotAt](int row) { return saveToSlot(slotAt(row)); };
        hooks.load = [&, slotAt](int row) { return loadSlot(slotAt(row)); };
        hooks.picturesTaken = [&] { phoneView.forgetPictures(); };
        hooks.deleteSave = [&, slotAt](int row) {
            saveWriter.flush(); // nothing half-written behind the delete
            return sandbox::save::deleteSlot(slotAt(row));
        };
        hooks.saveBlocked = saveBlockedWhy;
        hooks.newStory = [&] { newStory(); };
        hooks.continueSlot = [] {
            const std::optional<sandbox::save::SlotId> newest = sandbox::save::newestSlot();
            if (!newest)
                return -1;
            const std::vector<sandbox::save::SlotId> all = sandbox::save::allSlots();
            return int(std::find(all.begin(), all.end(), *newest) - all.begin());
        };
        hooks.jobs = [&] {
            std::vector<sandbox::ui::JobView> out;
            if (!missions)
                return out;
            for (int i : missions->phoneJobs(story)) {
                const sandbox::story::Mission& m = missions->missions()[size_t(i)];
                sandbox::ui::JobView v;
                v.id = m.id;
                std::string app = m.app;
                for (char& ch : app)
                    ch = char(std::toupper(static_cast<unsigned char>(ch)));
                v.title = app + "  |  " + m.title;
                const int done = story.get("jobs." + m.id);
                v.detail = m.blurb + (done > 0 ? "  (done " + std::to_string(done) + "x)" : "");
                out.push_back(v);
            }
            return out;
        };
        hooks.jobsBlocked = [&]() -> std::string {
            if (missions && missions->active())
                return "FINISH THE MISSION YOU'RE ON FIRST";
            if (sim.services().wanted().stars() > 0)
                return "NO GIGS WITH THE POLICE AFTER YOU";
            if (sim.wasted() || sim.busted())
                return "NOT RIGHT NOW";
            return "";
        };
        hooks.startJob = [&](const std::string& id) { return missions && missions->start(sim, story, id); };
        frontEnd.setGameHooks(std::move(hooks));
    }
    // Dev menu: the story.
    int devMissionPick = 0, devMissionAnswer = 3;
    bool devMissionAutoplay = false;
    {
        sandbox::ui::DevMenu& dev = frontEnd.dev();
        std::vector<std::string> names;
        for (const sandbox::story::Mission& m : missions->missions())
            names.push_back(m.title + " (" + sandbox::story::kindName(m.kind) + ")");
        if (names.empty())
            names.push_back("(no mission files found)");
        dev.addHeader("STORY", "MISSIONS");
        dev.addChoice("STORY", "Mission", "Every mission in assets/missions.", names, [&] { return devMissionPick; },
                      [&](int v) { devMissionPick = v; });
        dev.addButton("STORY", "Start that mission", "Takes you to where it starts and starts it.", [&] {
            if (devMissionPick < int(missions->missions().size()))
            {
                missions->goToStart(sim, missions->missions()[size_t(devMissionPick)].id);
                missions->start(sim, story, missions->missions()[size_t(devMissionPick)].id);
            }
        });
        dev.addButton("STORY", "Start a new story", "Clears every story flag and starts the opening mission.", [&] { newStory(); });
        dev.addButton("STORY", "Give up this mission", "", [&] {
            missions->abandon(sim, story);
            missionVoice.stop();
        });
        dev.addToggle("STORY", "Autoplay the mission", "Plays it like a very fast player: teleports to each objective.",
                      [&] { return devMissionAutoplay; }, [&](bool v) { devMissionAutoplay = v; });
        dev.addChoice("STORY", "Autoplay answers", "Which option autoplay picks at a choice.", {"Wait", "Option 1", "Option 2", "Option 3"},
                      [&] { return devMissionAnswer; }, [&](int v) { devMissionAnswer = v; });
        dev.addButton("STORY", "Reload mission files", "Reads assets/missions again (edit a .mission, reload, replay).", [&] {
            missions->abandon(sim, story);
            missions->load(redline::assetPath("missions"));
            frontEnd.dev().notify(std::to_string(missions->missions().size()) + " missions, " +
                                  std::to_string(missions->errors().size()) + " problems (see the log)");
        });
        dev.addButton("STORY", "Forget every story flag", "Done missions, choices, loyalty: all gone.", [&] {
            missions->abandon(sim, story);
            story.clear();
        });
        dev.addButton("STORY", "Autosave now", "", [&] { autosave(); });
    }
    {
        sandbox::ui::DevMenu& dev = frontEnd.dev();
        // The vehicle showroom (showroom/VehicleShowroom.h): a hall off the map with every vehicle in it.
        // Going in opens it (and remembers where you were); leaving, or teleporting anywhere else, closes it.
        auto enterShowroom = [&](const std::string& row) {
            if (!vehicleShowroom.isOpen()) {
                showroomReturn = sim.player().feet();
                showroomReturnSet = true;
            }
            const int n = vehicleShowroom.open(sim);
            glm::vec3 at = vehicleShowroom.entrance();
            float yaw = vehicleShowroom.entranceYaw();
            if (!row.empty())
                vehicleShowroom.rowSpot(row, at, yaw);
            flying = false;
            sim.spawnPlayer(at, yaw);
            faceCameraBehindPlayer();
            frontEnd.dev().notify(row.empty() ? "In the vehicle showroom: " + std::to_string(n) + " vehicles" : "Showroom: " + row);
        };
        auto leaveShowroom = [&] {
            if (!vehicleShowroom.isOpen())
                return;
            glm::vec3 back = showroomReturn;
            if (!showroomReturnSet) {
                glm::vec3 target;
                world.world->findSpawn(back, target);
            }
            vehicleShowroom.close(sim);
            teleport({back.x, back.z}, "where you were");
        };
        // World: places.
        {
            std::vector<std::string> towns, sights;
            for (const sandbox::Settlement& t : world.world->settlements())
                towns.push_back(t.name);
            for (const sandbox::LandmarkPlacement& l : world.world->landmarks())
                sights.push_back(l.name);
            dev.addHeader("TELEPORT", "PLACES");
            dev.addChoice("TELEPORT", "Town", "Pick a town, then press Go below.", towns, [&] { return devTownPick; }, [&](int v) { devTownPick = v; });
            dev.addButton("TELEPORT", "Go to that town", "", [&] {
                const auto& t = world.world->settlements();
                if (!t.empty()) {
                    const sandbox::Settlement& s = t[size_t(devTownPick) % t.size()];
                    teleport(s.centre + glm::vec2(3.0f, 3.0f), s.name);
                }
            });
            dev.addChoice("TELEPORT", "Landmark", "Shy Town's landmarks.", sights, [&] { return devLandmarkPick; }, [&](int v) { devLandmarkPick = v; });
            dev.addButton("TELEPORT", "Go to that landmark", "", [&] {
                const auto& l = world.world->landmarks();
                if (!l.empty()) {
                    const sandbox::LandmarkPlacement& p = l[size_t(devLandmarkPick) % l.size()];
                    teleport({p.min.x - 6.0f, p.centre.y}, p.name);
                }
            });
            dev.addChoice("TELEPORT", "Wild country", "Hunting grounds and places in the Ironback Mountains.",
                          {"Ironback Outdoor store", "Trailhead", "Hunting stand", "Cabin", "Old mine", "Plane crash", "Bigfoot crossing", "Bear den", "Elk meadow"},
                          [&] { return devPoiPick; }, [&](int v) { devPoiPick = v; });
            dev.addButton("TELEPORT", "Go to that place", "", [&] {
                const auto& wc = sandbox::wild::wildCountry(*world.world);
                if (const sandbox::wild::Poi* p = wc.find(sandbox::wild::PoiKind(devPoiPick))) {
                    const glm::vec2 front(std::sin(p->yaw), std::cos(p->yaw));
                    teleport(p->position + front * 15.0f, p->name);
                }
            });
            dev.addButton("TELEPORT", "Back to the start", "Outside the shop downtown where the game starts.", [&] {
                glm::vec3 pos, target;
                world.world->findSpawn(pos, target);
                teleport({pos.x, pos.z}, "the start");
            });
            dev.addHeader("TELEPORT", "VEHICLE SHOWROOM");
            dev.addButton("TELEPORT", "Go to the vehicle showroom", "A hall off the map with every vehicle in the game, row by row by class, all drivable.",
                          [&, enterShowroom] { enterShowroom(""); });
            dev.addButton("TELEPORT", "Leave the showroom", "Back to where you were before you went in.", [&, leaveShowroom] { leaveShowroom(); });
            dev.addButton("TELEPORT", "Fly camera here", "Same as V: fly around, V again to land.", [&] {
                flying = true;
                camera.position = follow.position();
                camera.yaw = follow.yaw;
                camera.pitch = follow.pitch;
            });
        }
        // Spawning.
        {
            // VEHICLES: a list for each class (CarDesign::vehicleClass, tests/VehicleClassChecks.cpp), then
            // bikes and scooters, boats, and the semi's trailer. Hidden entries (packs missing, placeholders) stay off.
            const auto& cat = sandbox::carCatalogue();
            auto vehicleName = [&cat](int m) { return cat[size_t(m)].make + " " + cat[size_t(m)].model; };
            auto spawnVehicle = [&, vehicleName](int model) {
                devCarModel = model;
                if (const int cart = sandbox::drawbarPartner(model); cart >= 0) { // the airport's tug comes with its cart, and the cart with its tug
                    const bool isCart = sandbox::carCatalogue()[size_t(model)].physics.trailer;
                    sim.spawnRig(isCart ? cart : model, isCart ? model : cart, uint32_t(std::rand()), playerAhead(10.0f), sim.player().yaw() + 1.5708f);
                } else if (sim.carModels()[size_t(model)].tractor) // a tractor comes with a trailer on
                    sim.spawnRig(model, semiTrailerModel(devTrailerPick), uint32_t(std::rand()), playerAhead(14.0f), sim.player().yaw() + 1.5708f);
                else
                    sim.cars().spawn(model, uint32_t(std::rand()), playerAhead(6.0f) + glm::vec3(0.0f, 0.4f, 0.0f), sim.player().yaw() + 1.5708f);
                frontEnd.dev().notify("Spawned a " + vehicleName(model));
            };
            dev.addToggle("VEHICLES", "Boost for cars",
                          "The Boost key (Left Alt; change it in Settings > Controls, In vehicles) shoves the car you drive forward: "
                          "a tap gives a burst of about a second, holding it keeps it going. Testing only.",
                          [&] { return devCarBoost; }, [&](bool v) { devCarBoost = v; carBoostBurst = 0.0f; });
            dev.addHeader("VEHICLES", "SHOWROOM");
            dev.addButton("VEHICLES", "Go to the showroom", "A hall off the map with every vehicle in the game, row by row by class, all drivable.",
                          [&, enterShowroom] { enterShowroom(""); });
            {
                std::vector<std::string> rows;
                for (const sandbox::showroom::ShowroomRow& r : sandbox::showroom::layoutShowroom().rows)
                    if (rows.empty() || r.name.find(" (") == std::string::npos)
                        rows.push_back(r.name);
                dev.addChoice("VEHICLES", "Showroom row", "", rows, [&] { return devShowroomRow; }, [&](int v) { devShowroomRow = v; });
                dev.addButton("VEHICLES", "Go to that row", "In the showroom, in front of that row.", [&, rows, enterShowroom] {
                    if (!rows.empty())
                        enterShowroom(rows[size_t(devShowroomRow) % rows.size()]);
                });
            }
            dev.addButton("VEHICLES", "Put every showroom vehicle back", "As new and in its place (driven off, crashed or burnt out).", [&] {
                const int n = vehicleShowroom.reset(sim);
                frontEnd.dev().notify(vehicleShowroom.isOpen() ? std::to_string(n) + " vehicles back in place" : "The showroom isn't open");
            });
            dev.addButton("VEHICLES", "Leave the showroom", "Back to where you were before you went in.", [&, leaveShowroom] { leaveShowroom(); });
            dev.addHeader("VEHICLES", "ANY CLASS");
            dev.addButton("VEHICLES", "Put me in it, on the road", "The last vehicle picked or spawned below, at the wheel in the nearest lane.", [&] {
                float yaw = 0.0f;
                const glm::vec3 at = roadStartNear(*world.world, sim.player().feet(), yaw);
                const int model = devCarModel % int(sim.carModels().size());
                if (const int partner = sandbox::drawbarPartner(model); partner >= 0) { // at the tug's wheel, the cart behind
                    const bool isCart = sandbox::carCatalogue()[size_t(model)].physics.trailer;
                    sim.spawnPlayerInRig(isCart ? partner : model, isCart ? model : partner, at, yaw);
                } else
                    sim.spawnPlayerInCar(model, at, yaw);
                flying = false;
            });
            devClassPick.assign(size_t(sandbox::VehicleClass::Count), 0);
            for (int c = 1; c < int(sandbox::VehicleClass::Count); ++c) {
                std::vector<int> models;
                std::vector<std::string> names;
                for (size_t m = 0; m < cat.size(); ++m)
                    if (int(cat[m].vehicleClass) == c && !cat[m].hidden && cat[m].slug != "reserved") {
                        models.push_back(int(m));
                        names.push_back(vehicleName(int(m)));
                    }
                if (models.empty())
                    continue;
                const std::string name = sandbox::vehicleClassName(sandbox::VehicleClass(c));
                std::string upper = name;
                for (char& ch : upper)
                    ch = char(std::toupper(static_cast<unsigned char>(ch)));
                dev.addHeader("VEHICLES", upper + " (" + std::to_string(models.size()) + ")");
                dev.addChoice("VEHICLES", name, "", names, [&, c] { return devClassPick[size_t(c)]; },
                              [&, c, models](int v) {
                                  devClassPick[size_t(c)] = v;
                                  devCarModel = models[size_t(v) % models.size()];
                              });
                dev.addButton("VEHICLES", "Spawn in front of me: " + name, "", [&, c, models, spawnVehicle] {
                    spawnVehicle(models[size_t(devClassPick[size_t(c)]) % models.size()]);
                });
                if (c == int(sandbox::VehicleClass::SemiTractor)) {
                    dev.addChoice("VEHICLES", "Semi's trailer", "What a tractor pulls when it's spawned.", {"53 ft dry van", "Fuel tanker (part full)", "Flatbed (lumber)"},
                                  [&] { return devTrailerPick; }, [&](int v) { devTrailerPick = v; });
                    dev.addButton("VEHICLES", "Drive a semi from here", "A tractor and the trailer above, in the nearest lane.", [&] {
                        float yaw = 0.0f;
                        const glm::vec3 at = roadStartNear(*world.world, sim.player().feet(), yaw);
                        sim.spawnPlayerInRig(sandbox::carModelWithLivery(sandbox::Livery::SemiTractor), semiTrailerModel(devTrailerPick), at, yaw);
                        flying = false;
                    });
                    dev.addButton("VEHICLES", "Drop the trailer", "Pulls the fifth wheel's release: the trailer stands on its landing gear.", [&] {
                        const sandbox::Car* pc = sim.playerCar();
                        if (sandbox::Car* car = pc ? sim.cars().byId(pc->id) : nullptr; car && car->hitch) {
                            sim.cars().uncouple(*car);
                            frontEnd.dev().notify("Trailer dropped");
                        }
                    });
                }
            }
            {
                const auto& bikes = sandbox::bikes::bikeCatalogue();
                std::vector<std::string> names;
                std::vector<int> ids; // (an old drawn bike that one of vvslov's has replaced isn't listed)
                for (size_t i = 0; i < bikes.size(); ++i)
                    if (!sandbox::bikes::replacedBike(int(i))) {
                        names.push_back(sandbox::bikes::displayName(bikes[i]) + " (" + bikes[i].style + ")");
                        ids.push_back(int(i));
                    }
                if (!names.empty()) {
                    dev.addHeader("VEHICLES", "BICYCLES & SCOOTERS (" + std::to_string(names.size()) + ")");
                    dev.addChoice("VEHICLES", "Bicycles & scooters", "", names, [&] { return devBikePick; }, [&](int v) { devBikePick = v; });
                    dev.addButton("VEHICLES", "Ride it from here", "The bike or scooter above, next to you, and you on it.", [&, names, ids] {
                        const int pick = devBikePick % int(names.size());
                        if (sandbox::bikes::Bike* b = sim.bikeNearPlayer(ids[size_t(pick)])) {
                            sim.putPlayerOnBike(*b);
                            flying = false;
                            frontEnd.dev().notify("On a " + names[size_t(pick)]);
                        }
                    });
                }
            }
            {
                const auto& boats = sandbox::water::boatCatalogue();
                std::vector<std::string> names;
                for (const auto& d : boats)
                    names.push_back(d.name + " (" + d.style + ")");
                if (!names.empty()) {
                    dev.addHeader("VEHICLES", "BOATS (" + std::to_string(names.size()) + ")");
                    dev.addChoice("VEHICLES", "Boats", "", names, [&] { return devBoatPick; }, [&](int v) { devBoatPick = v; });
                    dev.addButton("VEHICLES", "Take it out off Navel Pier", "The boat above in open water off the pier's end, you at the helm.", [&, names] {
                        const int model = devBoatPick % int(names.size());
                        if (sandbox::water::Boat* b = sim.boatOffPier(model)) {
                            sim.putPlayerInBoat(*b);
                            flying = false;
                            frontEnd.dev().notify("At the helm of the " + names[size_t(model)]);
                        } else {
                            frontEnd.dev().notify("No Navel Pier on this map");
                        }
                    });
                }
            }
            {
                const auto& planes = sandbox::aircraft::aircraftCatalogue();
                std::vector<std::string> names;
                std::vector<int> models;
                for (size_t i = 0; i < planes.size(); ++i)
                    if (sandbox::aircraft::aircraftAvailable(int(i))) {
                        names.push_back(planes[i].name);
                        models.push_back(int(i));
                    }
                if (!names.empty()) {
                    dev.addHeader("VEHICLES", "AIRCRAFT (" + std::to_string(names.size()) + ")");
                    dev.addChoice("VEHICLES", "Aircraft", "", names, [&] { return devAircraftPick; }, [&](int v) { devAircraftPick = v; });
                    // In the air 600 m over where you stand, flying the way you face at 250 kt, trimmed.
                    auto inTheAir = [&, models]() -> sandbox::aircraft::Aircraft* {
                        const int model = models[size_t(devAircraftPick) % models.size()];
                        const glm::vec3 me = sim.player().feet();
                        sandbox::aircraft::Aircraft* a =
                            sim.aircraft().spawnFlying(model, me + glm::vec3(0.0f, 600.0f, 0.0f), sim.player().yaw(),
                                                         std::min(130.0f, sandbox::aircraft::aircraftCatalogue()[size_t(model)].flight->cruiseSpeed));
                        if (a) {
                            a->state.throttleLever = 0.6f;
                            a->state.n1.fill(0.6f);
                            streamer.preload(a->position, 600.0f);
                            // Its whole model, cabin and all, before he's put in it (a moment's wait on the menu):
                            // taken over at once, he sat for a second or two in the far model's bare white shell.
                            aircraftView.prefetch(a->model);
                        }
                        return a;
                    };
                    dev.addButton("VEHICLES", "Fly it from here", "In the air 600 m up, you at the controls (W/S pitch, A/D roll, Shift/Ctrl thrust, G gear, X/Z flaps).",
                                  [&, inTheAir, names] {
                                      if (sandbox::aircraft::Aircraft* a = inTheAir()) {
                                          sim.putPlayerInCockpit(*a);
                                          flying = false;
                                          frontEnd.dev().notify("Flying the " + sim.aircraft().design(*a).name);
                                      }
                                  });
                    dev.addButton("VEHICLES", "Ride in its cabin", "In the air 600 m up, standing in the cabin (the Solstice: its lounge; a small one: sat in it). F takes a seat.",
                                  [&, inTheAir] {
                                      if (sandbox::aircraft::Aircraft* a = inTheAir()) {
                                          const sandbox::aircraft::AirPackInfo* info = sim.aircraft().info(*a);
                                          const glm::vec3* lounge = info ? info->point("seat_lounge") : nullptr;
                                          const glm::vec3 at = lounge ? glm::vec3(0.0f, lounge->y - 1.4f, lounge->z - 1.5f) : glm::vec3(0.0f, 0.0f, 0.0f);
                                          if (sim.aircraft().walkable(*a))
                                              sim.standPlayerInAircraft(*a, at, 0.0f);
                                          else // (too low to stand in: sat in the cabin)
                                              sim.seatPlayerInAircraft(*a, sim.aircraft().passengerSeat(*a));
                                          flying = false;
                                          frontEnd.dev().notify("Aboard the " + sim.aircraft().design(*a).name);
                                      }
                                  });
                    dev.addButton("VEHICLES", "Pilot flies you round Kaskaw",
                                  "In the air 600 m up, in a first class seat while the crew's pilot flies a tour over every town and the city. "
                                  "Get up and walk about; take the captain's seat to fly yourself, Y hands back.",
                                  [&, inTheAir] {
                                      if (sandbox::aircraft::Aircraft* a = inTheAir()) {
                                          sim.askPilot(*a);
                                          const sandbox::aircraft::AirPackInfo* info = sim.aircraft().info(*a);
                                          sim.seatPlayerInAircraft(*a, info && info->point("seat_first") ? std::string("seat_first") : sim.aircraft().passengerSeat(*a));
                                          flying = false;
                                          frontEnd.dev().notify("Touring Kaskaw in the " + sim.aircraft().design(*a).name);
                                      }
                                  });
                }
            }
            dev.addHeader("SPAWN", "WEAPONS");
            dev.addButton("SPAWN", "Every weapon, full ammo", "", [&] {
                for (int w = 0; w < sandbox::combat::kWeaponCount; ++w) {
                    const auto id = sandbox::combat::WeaponId(w);
                    sim.combat().give(id, sandbox::combat::weaponInfo(id).startAmmo * 4);
                }
                frontEnd.dev().notify("Every weapon added");
            });
            dev.addToggle("SPAWN", "Infinite ammo", "Magazines refill as you fire.", [&] { return infiniteAmmo; }, [&](bool v) { infiniteAmmo = v; });
            dev.addButton("SPAWN", "Range dummies", "Same as T: people to practise on.", [&] { sim.combat().dummies().spawnRow(sim.player().feet(), sim.player().yaw(), 9.0f, 4); });
            dev.addButton("SPAWN", "Hunting licence", "", [&] { sim.hunting().giveLicence(); frontEnd.dev().notify("Licence in your pocket"); });
            std::vector<std::string> species;
            for (int i = 0; i < sandbox::wildlife::kSpeciesCount; ++i)
                species.push_back(sandbox::wildlife::species(i).name);
            dev.addHeader("SPAWN", "STREET LIFE");
            {
                static const char* sceneNames[] = {"People on a bench", "Friends chatting", "Someone on their own",
                                                   "Someone at work", "An argument", "A busker and a crowd",
                                                   "Frisbee or catch (parks)", "Sitting on the grass (parks)", "Window washer"};
                for (int k = 0; k < 9; ++k)
                    dev.addButton("SPAWN", sceneNames[k], "Set up nearby (on the closest block where it fits).", [&, k] {
                        if (!sim.pedestrians().spawnSceneAt(*world.world, k, sim.player().feet()))
                            frontEnd.dev().notify("Nowhere for that nearby");
                    });
            }
            dev.addHeader("SPAWN", "ANIMALS");
            dev.addChoice("SPAWN", "Animal", "", species, [&] { return devSpecies; }, [&](int v) { devSpecies = v; });
            dev.addButton("SPAWN", "Spawn a group 25 m ahead", "", [&] {
                const glm::vec3 at = playerAhead(25.0f);
                sim.wildlife().spawnGroup(*world.world, sandbox::wildlife::SpeciesId(devSpecies % sandbox::wildlife::kSpeciesCount), {at.x, at.z}, 4);
            });
            {
                static const char* pageNames[] = {"Small animals in a row", "Woods and hills animals in a row",
                                                  "Big game in a row", "Big Ernie's hunters in a row", "Big Ernie's giants in a row"};
                for (int pg = 0; pg < 5; ++pg)
                    dev.addButton("SPAWN", pageNames[pg], "Posing side on, about 20 m ahead.", [&, pg] {
                        const float y = sim.player().yaw();
                        sim.wildlife().spawnShowcase(*world.world, playerAhead(20.0f), std::atan2(-std::sin(y), -std::cos(y)), pg);
                    });
            }
            {
                std::vector<std::string> snakes, birds;
                for (int i = 0; i < sandbox::wildlife::kSnakeKindCount; ++i)
                    snakes.push_back(sandbox::wildlife::snakeName(sandbox::wildlife::SnakeKind(i)));
                for (int i = 0; i < sandbox::wildlife::kBirdKindCount; ++i)
                    birds.push_back(sandbox::wildlife::birdName(sandbox::wildlife::BirdKind(i)));
                static int devSnake = 0, devBird = 0;
                dev.addChoice("SPAWN", "Snake", "", snakes, [&] { return devSnake; }, [&](int v) { devSnake = v; });
                dev.addButton("SPAWN", "Put the snake 6 m ahead", "", [&] {
                    const glm::vec3 at = playerAhead(6.0f);
                    sim.wildlife().spawnSnake(*world.world, sandbox::wildlife::SnakeKind(devSnake % sandbox::wildlife::kSnakeKindCount), {at.x, at.z},
                                              sim.player().yaw() + 1.5f);
                });
                dev.addChoice("SPAWN", "Bird", "", birds, [&] { return devBird; }, [&](int v) { devBird = v; });
                dev.addButton("SPAWN", "A flock 20 m ahead", "", [&] {
                    const glm::vec3 at = playerAhead(20.0f);
                    const auto k = sandbox::wildlife::BirdKind(devBird % sandbox::wildlife::kBirdKindCount);
                    const auto& bi = sandbox::wildlife::birdInfo(k);
                    sim.wildlife().spawnFlock(*world.world, k, {at.x, at.z}, std::max(bi.flockMin, 3), true);
                });
            }
            dev.addHeader("SPAWN", "PROPS");
            dev.addButton("SPAWN", "A heap of crates and barrels", "", [&] {
                for (int i = 0; i < 24; ++i) {
                    const glm::vec3 at = playerAhead(5.0f) + glm::vec3(float(i % 4) * 0.7f - 1.0f, 1.0f + float(i / 4) * 0.9f, float(i % 3) * 0.5f);
                    sim.spawnProp(sandbox::PropKind(i % int(sandbox::PropKind::Count)), at, float(i));
                }
            });
        }
        // Hand-to-hand fighting.
        {
            using W = sandbox::combat::WeaponId;
            dev.addHeader("PLAYER", "FIGHTING");
            dev.addButton("PLAYER", "Next fighting style", "Same as the 0 key: boxing, Muay Thai, Krav Maga, BJJ, MMA...", [&] {
                sim.fight().setStyle(sandbox::fight::StyleId((int(sim.fight().style()) + 1) % sandbox::fight::kStyleCount));
                frontEnd.dev().notify(std::string("Fighting style: ") + sandbox::fight::styleInfo(sim.fight().style()).name);
            });
            dev.addButton("PLAYER", "Start a street fight nearby", "Two strangers argue, then trade blows. A crowd gathers.", [&] {
                frontEnd.dev().notify(sim.startStreetFight() ? "Street fight started" : "Nobody around to fight");
            });
            dev.addButton("PLAYER", "Bar brawl here", "Everyone near you piles in; some come for you.", [&] {
                frontEnd.dev().notify(std::to_string(sim.startBrawl(6)) + " people brawling");
            });
            dev.addButton("PLAYER", "Someone picks a fight with me", "", [&] { sim.pickFight(0); });
            dev.addButton("PLAYER", "...with a knife", "Hold F close to them to take it off them.", [&] { sim.pickFight(uint8_t(W::Knife)); });
            dev.addButton("PLAYER", "...with a bat", "", [&] { sim.pickFight(uint8_t(W::Bat)); });
            dev.addButton("PLAYER", "...with a pistol", "A mugger with a gun. Get close and hold F.", [&] { sim.pickFight(uint8_t(W::Pistol)); });
            dev.addToggle("PLAYER", "Street fights on their own", "Strangers fight each other now and then.",
                          [&] { return sim.fight().ambient; }, [&](bool v) { sim.fight().ambient = v; });
        }
        // The HUD's own tests: arrows and edge glows without a fight.
        {
            dev.addHeader("PLAYER", "HUD");
            dev.addButton("PLAYER", "Test: shot from behind", "A red damage arrow from someone behind you and to the right.", [&] {
                const glm::vec3 me = sim.player().feet();
                const float yaw = sim.player().yaw();
                const glm::vec3 fwd(std::sin(yaw), 0.0f, std::cos(yaw)), right(-fwd.z, 0.0f, fwd.x);
                sim.noteAttack({me - fwd * 14.0f - right * 7.0f + glm::vec3(0.0f, 1.4f, 0.0f), sandbox::hud::AttackKind::Gun, 10.0f, 0x7fff0101u});
            });
            dev.addButton("PLAYER", "Test: punched from the left", "A yellow damage arrow from someone on your left.", [&] {
                const glm::vec3 me = sim.player().feet();
                const float yaw = sim.player().yaw();
                const glm::vec3 fwd(std::sin(yaw), 0.0f, std::cos(yaw)), right(-fwd.z, 0.0f, fwd.x);
                sim.noteAttack({me + right * 1.2f + glm::vec3(0.0f, 1.4f, 0.0f), sandbox::hud::AttackKind::Melee, 4.0f, 0x7fff0102u});
            });
            dev.addToggle("PLAYER", "HUD test pattern", "Police glow behind you, a caller to your right, and both damage arrows every few seconds.",
                          [&] { return mainHud.demo; }, [&](bool v) { mainHud.demo = v; });
            dev.addToggle("PLAYER", "Minimap 3D buildings", "Same as the comma key.",
                          [&] { return settings.minimap3d; }, [&](bool v) { settings.minimap3d = v; });
        }
        // The player: god mode and body cheats (body/Body.h Cheats).
        {
            dev.addHeader("PLAYER", "CHEATS");
            dev.addToggle("PLAYER", "God mode", "Nothing hurts or kills you: gunfire, falls, crashes, animals, overdoses.",
                          [&] { return sim.godMode; }, [&](bool v) { sim.godMode = v; });
            dev.addToggle("PLAYER", "Infinite stamina", "Stamina and focus bars always full; never winded.",
                          [&] { return sim.body().cheats.infiniteStamina; }, [&](bool v) { sim.body().cheats.infiniteStamina = v; });
            dev.addToggle("PLAYER", "No injuries", "No broken bones, bleeding or scars; clears the ones you have.",
                          [&] { return sim.body().cheats.noInjuries; }, [&](bool v) { sim.body().cheats.noInjuries = v; });
            dev.addToggle("PLAYER", "No addiction or sickness", "No highs, hangovers, cravings, withdrawal or food poisoning.",
                          [&] { return sim.body().cheats.noSubstances; }, [&](bool v) { sim.body().cheats.noSubstances = v; });
            dev.addToggle("PLAYER", "Max cores", "Health, stamina and focus cores held at 100: no need to eat or sleep.",
                          [&] { return sim.body().cheats.maxCores; }, [&](bool v) { sim.body().cheats.maxCores = v; });
            dev.addButton("PLAYER", "All of the above", "Turns every cheat on.", [&] {
                sim.godMode = true;
                sandbox::body::Body::Cheats& c = sim.body().cheats;
                c.infiniteStamina = c.noInjuries = c.noSubstances = c.maxCores = true;
                sim.changeHealth(100.0f);
                frontEnd.dev().notify("God mode and every body cheat on");
            });
            dev.addButton("PLAYER", "Heal me", "Full health, injuries treated, sober.", [&] {
                sim.body().devCommand("heal");
                sim.changeHealth(100.0f);
                frontEnd.dev().notify("Healed");
            });
        }
        // World state.
        {
            dev.addHeader("WORLD", "TIME AND WEATHER");
            dev.addChoice("WORLD", "Time of day", "", {"Noon", "Golden hour", "Dusk", "Night", "Follow the clock"},
                          [&] { return dayCycle ? 4 : timeOfDay; },
                          [&](int v) {
                              dayCycle = v == 4;
                              if (!dayCycle)
                                  timeOfDay = v;
                              applyEnvironment();
                          });
            dev.addToggle("WORLD", "Wet streets", "The look after rain (Direct3D 12 shows puddles).", [&] { return wet; }, [&](bool v) { wet = v; applyEnvironment(); });
            dev.addButton("WORLD", "Neon wall here", "A wall of neon signs 13 m ahead: marquee chaser, failing and flickering tubes, line lights on the street.", [&] {
                sandbox::buildNeonDemo(neonSigns, sim.player().feet(), sim.player().yaw());
                frontEnd.dev().notify("Neon wall put up ahead");
            });
            dev.addButton("WORLD", "Take the neon wall down", "", [&] { neonSigns.removeChunk(sandbox::kNeonDemoKey); });
            {
                static const std::vector<std::string> regimes = [] {
                    std::vector<std::string> v;
                    for (int r = 0; r < int(sandbox::weather::Regime::Count); ++r)
                        v.push_back(sandbox::weather::regimeName(sandbox::weather::Regime(r)));
                    return v;
                }();
                dev.addChoice("WORLD", "Weather", "Kaskaw's weather right now (changes the whole island at once; storms then come and go by themselves).",
                              regimes, [&] { return int(sim.weather().regime()); },
                              [&](int v) {
                                  sim.weather().setRegime(sandbox::weather::Regime(v), true);
                                  sim.weather().settleGround();
                              });
                dev.addButton("WORLD", "Thunderstorm on me", "A mature thunderstorm right overhead: heavy rain, lightning, a gust front.", [&] {
                    const glm::vec3 f = sim.player().feet();
                    sim.weather().spawnStorm({f.x, f.z}, sandbox::weather::CellKind::Thunderstorm, 0.8f);
                });
                dev.addButton("WORLD", "Supercell on me", "A severe, green-black supercell overhead.", [&] {
                    const glm::vec3 f = sim.player().feet();
                    sim.weather().spawnStorm({f.x, f.z}, sandbox::weather::CellKind::Supercell, 0.95f);
                });
                // Winter (S1): the date, snow on the ground, cold snaps.
                dev.addChoice("WORLD", "Month", "The time of year the weather plays to (Settings: the Seasons setting).",
                              {"Settings", "January", "February", "March", "April", "May", "June", "July", "August", "September", "October",
                               "November", "December"},
                              [&] { return devMonth; }, [&](int v) { devMonth = v; });
                dev.addChoice("WORLD", "Snow on the ground", "Puts snow down wherever it's cold enough, with the roads plowed and salted.",
                              {"Leave it", "None", "A dusting (2 cm)", "A storm's worth (15 cm)", "A big one (40 cm)"}, [] { return 0; },
                              [&](int v) {
                                  static const float depths[] = {0.0f, 0.0f, 0.02f, 0.15f, 0.4f};
                                  if (v > 0)
                                      sim.weather().settleSnow(depths[std::clamp(v, 0, 4)]);
                              });
                // Winter S5: the ice on the water.
                dev.addChoice("WORLD", "Lake ice", "Ice on the sheltered shore, the harbours and the river (tapering out over open water).",
                              {"Leave it", "The season's own", "None", "Thin (4 cm)", "Walkable (12 cm)", "Drive on it (35 cm)"},
                              [] { return 0; },
                              [&](int v) {
                                  static const float cm[] = {0.0f, 0.0f, 0.0f, 4.0f, 12.0f, 35.0f};
                                  if (v == 1)
                                      sim.lakeIce().settle(sim.weather());
                                  else if (v >= 2)
                                      sim.lakeIce().force(cm[std::clamp(v, 0, 5)] * 0.01f);
                                  redline::log::info(sim.lakeIce().describe());
                              });
                dev.addButton("WORLD", "Break the ice here", "Breaks a hole in the ice where you stand (or in front of the camera).", [&] {
                    const glm::vec3 p = sim.player().feet();
                    sim.lakeIce().breakAt({p.x, p.z}, 1.6f);
                });
                dev.addButton("WORLD", "Cold snap", "Arctic air: 8 C colder for a couple of days.", [&] { sim.weather().pushAnomaly(-8.0f); });
                dev.addButton("WORLD", "Thaw", "A mild spell: 8 C warmer for a couple of days.", [&] { sim.weather().pushAnomaly(8.0f); });
                dev.addButton("WORLD", "Fireworks show", "Start a ten-minute fireworks show off the barge east of the river mouth (S12).",
                              [&] { fireworks.startShow(600.0f); });
                dev.addButton("WORLD", "Blizzard", "A north-west gale with heavy snow, right now (colder, too).", [&] {
                    sim.weather().pushAnomaly(-6.0f);
                    sim.weather().setRegime(sandbox::weather::Regime::Blizzard, true);
                });
                dev.addButton("WORLD", "Skip an hour of weather", "Runs the weather an hour forward (storms move on, the ground dries or soaks).",
                              [&] { sim.weather().advance(3600.0f, peopleHour(), sim.player().feet()); });
                dev.addToggle("WORLD", "Hold the weather still", "Stops the weather where it is (storms stay put).",
                              [&] { return sim.weather().frozen; }, [&](bool v) { sim.weather().frozen = v; });
                // The waves (water/): the weather's wind builds them; these force a sea for testing.
                dev.addChoice("WORLD", "Sea", "The wind over the water: the weather's own, or a forced breeze, gale or storm from the west.",
                              {"Weather's own", "Calm", "Breeze (8 m/s)", "Gale (18 m/s)", "Storm (28 m/s)"},
                              [&] {
                                  const float f = sim.water().forcedWind();
                                  return f < 0.0f ? 0 : f < 1.0f ? 1 : f < 12.0f ? 2 : f < 23.0f ? 3 : 4;
                              },
                              [&](int v) {
                                  static const float speeds[] = {-1.0f, 0.0f, 8.0f, 18.0f, 28.0f};
                                  const float b = glm::radians(280.0f);
                                  sim.water().forceWind(speeds[v], {-std::sin(b), std::cos(b)});
                              });
            }
            dev.addChoice("WORLD", "Rain", "Forces falling rain whatever the weather (wets the streets).", {"Weather's own", "Light", "Steady", "Downpour"},
                          [&] { return rain <= 0.0f ? 0 : rain < 0.5f ? 1 : rain < 0.9f ? 2 : 3; },
                          [&](int v) {
                              rain = v == 0 ? 0.0f : v == 1 ? 0.3f : v == 2 ? 0.65f : 1.0f;
                              if (rain > 0.0f) wet = true;
                              applyEnvironment();
                          });
            dev.addHeader("WORLD", "LIFE");
            dev.addToggle("WORLD", "Residents (living city)", "People on the street are Shy Town's residents on their day: home, work, lunch, bars, church, the beach, game days. Off: random strangers.",
                          [&] { return sim.lifeEnabled; }, [&](bool v) { sim.lifeEnabled = v; });
            dev.addButton("WORLD", "What's on today", "The city's calendar for today: markets, block parties, parades, the marathon, the air show.", [&] {
                const auto& lifeSys = sim.life();
                std::string s;
                for (const auto& e : lifeSys.happenings(lifeSys.day())) {
                    char line[160];
                    std::snprintf(line, sizeof line, "%s%s %d:%02d-%d:%02d", s.empty() ? "" : "; ", e.name.c_str(), int(e.start),
                                  int(e.start * 60.0f) % 60, int(e.end), int(e.end * 60.0f) % 60);
                    s += line;
                }
                frontEnd.dev().notify(s.empty() ? "Nothing special on today" : s);
            });
            dev.addButton("WORLD", "Who remembers me", "How many residents remember Teo, and the ones who know him best or like him least.", [&] {
                const auto& mem = sim.memory();
                const double now = sim.body().clock();
                int known = 0, names = 0, grudges = 0, afraid = 0;
                for (const auto& [id, m] : mem.all()) {
                    known += m.recall(now) > 0.5f;
                    names += m.knowsName;
                    grudges += m.attitude < -0.4f;
                    afraid += m.fear > 0.5f;
                }
                const glm::vec3 me = sim.player().feet();
                const auto& here = sim.reputation().at(sim.life().census(), world.world->blockX(me.x), world.world->blockZ(me.z));
                char buf[260];
                std::snprintf(buf, sizeof buf,
                              "%zu remember you (%d would know you now), %d know your name, %d can't stand you, %d are afraid of you. "
                              "Round here: standing %+.2f, known %.0f%%",
                              mem.size(), known, names, grudges, afraid, double(here.standing), double(here.fame * 100.0f));
                frontEnd.dev().notify(buf);
            });
            dev.addButton("WORLD", "Everyone forgets me", "Wipe what the residents remember of Teo.", [&] { sim.memory().clear(); });
            dev.addButton("WORLD", "Case files", "The detectives' open cases on Teo: how hot each is, what's in it, how sure they are.", [&] {
                const double now = sim.body().clock();
                const auto open = sim.cases().openCases();
                std::string s;
                int shown = 0;
                for (auto it = open.rbegin(); it != open.rend() && shown < 6; ++it, ++shown) {
                    const auto& c = **it;
                    int statements = 0, cameras = 0, other = 0;
                    for (const auto& e : c.evidence)
                        (e.kind == sandbox::investigation::EvidenceKind::Statement ? statements
                         : e.kind == sandbox::investigation::EvidenceKind::Camera  ? cameras
                                                                                    : other) += 1;
                    static const char* kHeat[] = {"hot", "warm", "cold"};
                    char line[260];
                    std::snprintf(line, sizeof line, "#%u %s (%s, %.0f h ago): %d statements, %d cameras, %d other; %.0f%% sure%s%s%s. ", c.id,
                                  sandbox::investigation::crimeName(c.kind), kHeat[int(c.heat(now))], now - c.opened, statements, cameras,
                                  other, double(c.confidence * 100.0f), c.sketched ? ", sketch out" : "", c.named ? ", named" : "",
                                  c.warrant ? ", WARRANT" : "");
                    s += line;
                }
                frontEnd.dev().notify(s.empty() ? "No open cases on you" : std::to_string(open.size()) + " open: " + s);
            });
            dev.addButton("WORLD", "Stage a crime scene", "A shooting 8 m ahead, called in and gone quiet: police tape, evidence tents, and detectives come to canvass.", [&] {
                const float yaw = sim.player().yaw();
                sim.stageCrimeScene(sim.player().feet() + glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw)) * 8.0f);
            });
            dev.addButton("WORLD", "Who wants revenge", "The residents who most want to settle it with Teo: what he did, how far they'd go, who'd come with them.", [&] {
                const double now = sim.body().clock();
                const auto& census = sim.life().census();
                std::vector<std::pair<float, uint32_t>> top;
                for (const auto& [id, m] : sim.memory().all()) {
                    const float r = sandbox::memory::revengeResolve(m, sandbox::memory::nerveOf(census, id), now);
                    if (r > 0.05f)
                        top.push_back({r, id});
                }
                std::sort(top.begin(), top.end(), [](auto& a, auto& b) { return a.first > b.first; });
                std::string s = std::to_string(top.size()) + " hold it against you. ";
                for (size_t k = 0; k < top.size() && k < 5; ++k) {
                    const auto* m = sim.memory().find(top[k].second);
                    char line[200];
                    std::snprintf(line, sizeof line, "%s: %s (%.0f%%, %d tries)%s. ", census.resident(top[k].second).name().c_str(),
                                  sandbox::memory::revengeStageName(sandbox::memory::revengeStage(top[k].first)), double(top[k].first * 100.0f),
                                  int(m->revengeTries), m->lost ? (std::string(", for ") + census.resident(m->lost).name()).c_str() : "");
                    s += line;
                }
                frontEnd.dev().notify(s);
            });
            dev.addButton("WORLD", "Send someone for revenge", "Whoever most wants revenge on Teo comes at him now, with friends if they'd bring them.", [&] {
                if (!sim.sendAvenger())
                    frontEnd.dev().notify("Nobody hates you enough to come for you (yet)");
            });
            dev.addButton("WORLD", "Stage a memorial", "A street memorial 3 m ahead (candles, flowers, a photo, balloons), and the family's vigil round it.", [&] {
                const float yaw = sim.player().yaw();
                if (sim.stageMemorial(sim.player().feet() + glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw)) * 3.0f, yaw + 3.14159f, true) < 0)
                    frontEnd.dev().notify("Nobody lives near enough here to be mourned");
            });
            dev.addButton("WORLD", "Neighbourhood news", "How lives round here have moved on in the last month: who moved, new jobs, babies, the dead, funerals, who left town.", [&] {
                const auto& census = sim.life().census();
                const glm::vec3 me = sim.player().feet();
                const double now = sim.body().clock();
                const auto news = sim.life().changes().news(census, now - 24.0 * 30.0, now, world.world->blockX(me.x), world.world->blockZ(me.z), 3);
                std::string s = std::to_string(news.size()) + " things in the last month round here. ";
                for (size_t k = 0; k < news.size() && k < 8; ++k) {
                    char line[160];
                    std::snprintf(line, sizeof line, "%s %s (%.0f days ago). ", census.baseResident(news[k].who).name().c_str(),
                                  sandbox::life::lifeEventName(news[k].kind), (now - news[k].when) / 24.0);
                    s += line;
                }
                char tot[120];
                std::snprintf(tot, sizeof tot, "City-wide: %d dead, %d left town.", sim.life().changes().deaths(), sim.life().changes().leavers(now));
                frontEnd.dev().notify(s + tot);
            });
            dev.addButton("WORLD", "Hold a funeral", "Someone from this block is buried this morning: family and friends gather outside the nearest church.", [&] {
                const glm::vec3 me = sim.player().feet();
                const auto& census = sim.life().census();
                const uint32_t id = census.residentOn(world.world->blockX(me.x), world.world->blockZ(me.z), 1);
                if (!id || sim.holdFuneral(id) < 0)
                    frontEnd.dev().notify("Nobody from here to bury (no homes on this block)");
            });
            dev.addButton("WORLD", "Feuds round here", "Who out on the street near you is at odds with whom, over what, and how hot it is.", [&] {
                const double now = sim.body().clock();
                const auto& census = sim.life().census();
                std::string s;
                int n = 0;
                for (const auto& pp : sim.pedestrians().people())
                    if (pp->resident && glm::length(pp->position - sim.player().feet()) < 120.0f)
                        for (const auto& fd : sim.feuds().feudsOf(pp->resident, now)) {
                            if (n++ >= 8)
                                break;
                            char buf[200];
                            std::snprintf(buf, sizeof buf, "%s vs %s: %s, heat %.2f%s\n", census.resident(fd.a).name().c_str(), census.resident(fd.b).name().c_str(),
                                          sandbox::memory::feudCauseName(fd.cause), double(fd.heat), fd.settled ? " (made up)" : "");
                            s += buf;
                        }
                frontEnd.dev().notify(n ? s : std::string("Nobody out here is feuding with anyone else out here"));
            });
            dev.addButton("WORLD", "Start an argument here", "The two residents nearest you fall out over a parking spot: words across the sidewalk.",
                          [&] { if (!sim.stageFeud(false)) frontEnd.dev().notify("Not two residents out near you"); });
            dev.addButton("WORLD", "Start a feud fight here", "The two residents nearest you have it out over money they owe: it comes to fists.",
                          [&] { if (!sim.stageFeud(true)) frontEnd.dev().notify("Not two residents out near you"); });
            dev.addButton("WORLD", "Close my cases", "Every case on Teo closed (the detectives give up).", [&] { sim.cases().closeAll(); });
            dev.addToggle("WORLD", "Patrol cars", "Police cruisers drive around near you and pull you over for what they see (speeding, red lights, the wrong side, the sidewalk, crashes, no lights at night).",
                          [&] { return patrolsOn; }, [&](bool v) { patrolsOn = v; });
            dev.addButton("WORLD", "Get pulled over", "In a car: a patrol car pulls in behind and lights you up. Stop for the ticket, or floor it.",
                          [&] { sim.services().requestTrafficStop(false); });
            dev.addButton("WORLD", "Felony stop (stolen car)", "In a car: it comes back stolen. Guns out behind the doors, commands over the PA.",
                          [&] { sim.services().requestTrafficStop(true); });
            dev.addToggle("WORLD", "Chase tactics", "Police end chases: the PIT from 2 stars, spike strips from 3, roadblocks from 4. Off: they only follow.",
                          [&] { return sim.services().tactics; }, [&](bool v) { sim.services().tactics = v; });
            dev.addToggle("WORLD", "Police helicopter", "Air One comes out from 3 stars. Lose it under a roof; at night, stay out of its beam.",
                          [&] { return sim.services().airSupport; }, [&](bool v) { sim.services().airSupport = v; });
            dev.addButton("WORLD", "Helicopter overhead", "Air One over you right now (it goes home unless you're wanted).",
                          [&] { sim.services().requestAir(); });
            dev.addButton("WORLD", "Speed trap ahead", "A patrol car with its radar on, two junctions ahead.",
                          [&] { sim.services().requestSpeedTrap(2); });
            dev.addButton("WORLD", "Roadblock ahead", "Two cruisers across the road three junctions ahead, with an officer ready to throw spikes.",
                          [&] { sim.services().requestRoadblock(3, 2); });
            dev.addButton("WORLD", "Guard roadblock ahead", "Six stars: three National Guard trucks across the road three junctions ahead, rifles up.",
                          [&] { sim.services().requestRoadblock(3, 3, true); });
            dev.addButton("WORLD", "Guard gunship overhead", "Guard Six over you right now, door gunner and all (it goes home unless you're at six stars).",
                          [&] { sim.services().requestArmyAir(); });
            dev.addToggle("WORLD", "Dash cam at stops", "Cut to the patrol car's dash cam when you're pulled over (C switches during a stop).",
                          [&] { return stopView.dashCamAuto; }, [&](bool v) { stopView.dashCamAuto = v; });
            dev.addButton("WORLD", "Clear my record", "No warrants, no fines owed, no stolen cars on the hot sheet, a clean slate.",
                          [&] { sim.services().record().clear(); sim.services().wanted().notoriety = 0.0f; });
            dev.addToggle("WORLD", "Traffic", "", [&] { return sim.trafficEnabled; }, [&](bool v) { sim.trafficEnabled = v; });
            dev.addToggle("WORLD", "Pedestrians", "", [&] { return sim.pedestriansEnabled; }, [&](bool v) {
                sim.pedestriansEnabled = v;
                if (v && !crowd.loaded())
                    crowd.load(sim.pedestrians(), dressTierNow());
            });
            dev.addToggle("WORLD", "Wildlife", "", [&] { return sim.wildlifeEnabled; }, [&](bool v) { sim.wildlifeEnabled = v; });
            dev.addHeader("WORLD", "POWER AND STEALTH");
            auto nearestStation = [&]() -> int {
                const glm::vec3 me = sim.player().feet();
                const int feeder = sim.grid().feederOf({me.x, me.z});
                if (feeder >= 0)
                    return feeder;
                int best = -1;
                float bestD = 1e30f;
                for (const auto& st : sim.grid().substations()) {
                    const float d = glm::length(st.site->centre - glm::vec2(me.x, me.z));
                    if (d < bestD)
                        bestD = d, best = st.index;
                }
                return best;
            };
            dev.addButton("WORLD", "Bring down the nearest building",
                          "Charges cut the ground floor of the nearest house or small walk-up (within 40 m): it comes down for good.", [&] {
                              const glm::vec3 at = sim.playerCar() ? sim.playerCar()->current.position : sim.player().feet();
                              if (sim.destruction().demolishNear(at, 40.0f, 1.0f) >= 0)
                                  frontEnd.dev().notify("Building coming down");
                              else
                                  frontEnd.dev().notify("No breakable building within 40 m (houses and walk-ups up to 4 floors)");
                          });
            dev.addButton("WORLD", "Blow down the nearest tree",
                          "The nearest street, park or wild tree (within 60 m) gives way and falls away from you, as a storm "
                          "gust would take it: across a road it blocks traffic, across the wires it brings them down.", [&] {
                              const glm::vec3 me = sim.playerCar() ? sim.playerCar()->current.position : sim.player().feet();
                              frontEnd.dev().notify(sim.stormDamage().fellNearestTree(me, 60.0f) ? "Timber!" : "No tree within 60 m");
                          });
            dev.addButton("WORLD", "Bring down the nearest power pole",
                          "The nearest utility pole (within 120 m) snaps at the ground line: its wires come down live, arcing, "
                          "and the streets it feeds go dark until the line crew comes.", [&] {
                              const glm::vec3 me = sim.playerCar() ? sim.playerCar()->current.position : sim.player().feet();
                              frontEnd.dev().notify(sim.stormDamage().fellNearestPole(me, 120.0f) ? "Pole down: wires live on the ground"
                                                                                                  : "No utility pole within 120 m");
                          });
            dev.addButton("WORLD", "Downburst on me (50 m/s, 3 min)",
                          "A storm's downburst right here: 50 m/s (110 mph) straight-line winds for three minutes over 250 m. "
                          "Most trees near its middle come down, a few poles too.", [&] {
                              const glm::vec3 me = sim.playerCar() ? sim.playerCar()->current.position : sim.player().feet();
                              sandbox::weather::ForcedGust g;
                              g.centre = {me.x, me.z};
                              g.radius = 250.0f;
                              g.speed = 50.0f;
                              const glm::vec3 w = sim.weather().windAt(me);
                              g.dir = glm::length(glm::vec2(w.x, w.z)) > 0.5f ? glm::normalize(glm::vec2(w.x, w.z)) : glm::vec2(1.0f, 0.0f);
                              sim.stormDamage().addGust(g);
                              frontEnd.dev().notify("Downburst: 50 m/s for three minutes");
                          });
            dev.addButton("WORLD", "Tornado touches down 700 m west of me (EF2)",
                          "A supercell builds overhead, the warning goes out (phone alert, sirens) and an EF2 tornado drops "
                          "700 m to the west, heading east-north-east toward you at 30 mph.", [&] {
                              const glm::vec3 me = sim.playerCar() ? sim.playerCar()->current.position : sim.player().feet();
                              const glm::vec2 at(me.x - 700.0f, me.z + 200.0f);
                              sim.weather().spawnSupercellOver(at, 0.95f, glm::vec2(13.0f, -4.0f));
                              sim.stormDamage().tornadoes().spawn(at, 2, glm::vec2(13.0f, -4.0f), true);
                              frontEnd.dev().notify("Tornado on the ground: EF2, 700 m west");
                          });
            dev.addChoice("WORLD", "Hail", "Hail everywhere, whatever the weather: cars dent, windscreens crack, people run for cover.",
                          {"The storms decide", "Peas (10 mm)", "Quarters (25 mm)", "Golf balls (44 mm)", "Baseballs (70 mm)"},
                          [&] {
                              const float h = sim.weather().hailOverride;
                              return h < 0.0f ? 0 : h < 15.0f ? 1 : h < 35.0f ? 2 : h < 60.0f ? 3 : 4;
                          },
                          [&](int v) {
                              static const float sizes[] = {-1.0f, 10.0f, 25.0f, 44.0f, 70.0f};
                              sim.weather().hailOverride = sizes[std::clamp(v, 0, 4)];
                          });
            dev.addChoice("WORLD", "Flash flood",
                          "The sewers this full under a cloudburst: streets fill kerb to kerb, the sunk expressway "
                          "becomes a lake, manhole lids lift. Cars that drive in drown their engines.",
                          {"The storms decide", "Sewers full (60 mm)", "Overwhelmed (90 mm)", "Hundred-year storm (130 mm)", "+ pumps lose power"},
                          [&] {
                              const float s = sim.floods().storageOverride;
                              return s < 0.0f ? 0 : s < 75.0f ? 1 : s < 110.0f ? 2 : sim.floods().pumpsPowered ? 3 : 4;
                          },
                          [&](int v) {
                              static const float full[] = {-1.0f, 60.0f, 90.0f, 130.0f, 130.0f};
                              sandbox::weather::FloodField& F = sim.floods();
                              F.storageOverride = full[std::clamp(v, 0, 4)];
                              F.rainOverride = v == 0 ? -1.0f : 90.0f;
                              if (v == 4)
                                  F.pumpsPowered = [](glm::vec2) { return false; };
                              else
                                  F.pumpsPowered = [&sim](glm::vec2 p) { return sim.grid().powered(p); };
                          });
            dev.addButton("WORLD", "Lightning strikes near me",
                          "A ground flash comes down 40-150 m away: it takes the tallest thing in reach (a tree, a pole, a roof, "
                          "maybe you). Trees split or burn, transformers blow, houses can catch.", [&] {
                              const glm::vec3 me = sim.playerCar() ? sim.playerCar()->current.position : sim.player().feet();
                              static uint32_t roll = 0x51f15e;
                              roll = roll * 1664525u + 1013904223u;
                              const float a = float(roll >> 8 & 1023u) * (6.2832f / 1024.0f), d = 40.0f + float(roll >> 20 & 127u) * 0.86f;
                              sim.weather().forceGroundFlash(me + glm::vec3(std::cos(a) * d, 0.0f, std::sin(a) * d), 1.0f);
                              frontEnd.dev().notify("Lightning!");
                          });
            dev.addButton("WORLD", "Tornado warning here (radar-indicated)",
                          "A supercell with rotation overhead and a tornado warning for it: phones alert, sirens sound. "
                          "Whether it drops a tornado is up to the storm (about three in ten do).", [&] {
                              const glm::vec3 me = sim.playerCar() ? sim.playerCar()->current.position : sim.player().feet();
                              sim.weather().spawnStorm(glm::vec2(me.x - 2500.0f, me.z), sandbox::weather::CellKind::Supercell, 0.9f);
                              sim.stormDamage().tornadoes().warn(glm::vec2(me.x - 2500.0f, me.z), glm::vec2(13.0f, -4.0f));
                              frontEnd.dev().notify("Tornado warning issued");
                          });
            dev.addButton("WORLD", "Sound the tornado sirens (test)", "Every outdoor warning siren in the city, three minutes, like the monthly test.",
                          [&] {
                              sim.stormDamage().tornadoes().soundSirens(-1, sandbox::weather::TornadoSystem::kSirenSeconds, true);
                              frontEnd.dev().notify("Sirens sounding");
                          });
            dev.addButton("WORLD", "Set the nearest building on fire",
                          "A fire starts in the nearest room of the nearest house or walk-up (within 40 m). It grows room by room; "
                          "the fire department comes when someone calls it in.", [&] {
                              if (sim.setNearestBuildingOnFire(40.0f))
                                  frontEnd.dev().notify("Fire started: smoke alarm in ~20 s, flashover in ~3-5 min");
                              else
                                  frontEnd.dev().notify("No breakable building within 40 m (houses and walk-ups up to 4 floors)");
                          });
            dev.addButton("WORLD", "Set the nearest tall building on fire",
                          "Lights the third storey of the nearest framed building within 100 m (offices, towers, flats over shops, lofts). "
                          "With sprinklers it stays in one room; without, it climbs floor by floor out of the windows until the "
                          "fire department's standpipe attack gets on it.", [&] {
                              if (sim.setNearestTowerOnFire(100.0f, 2))
                                  frontEnd.dev().notify("Tower fire started: flashover in ~3-7 min unless the sprinklers get it");
                              else
                                  frontEnd.dev().notify("No framed building within 100 m");
                          });
            dev.addButton("WORLD", "Set the nearest gas pump on fire",
                          "Knocks over the nearest gas pump (within 80 m) with its shear valve failed and lights the spill. "
                          "Propane cylinders vent and may rocket; a station with a bulk propane tank can BLEVE in 8-20 min "
                          "unless the fire department cools it.", [&] {
                              const int st = sim.setNearestPumpOnFire(80.0f);
                              if (st >= 0)
                                  frontEnd.dev().notify("Pump fire at " + sim.fuel().world().fuelSites()[size_t(st)].name);
                              else
                                  frontEnd.dev().notify("No gas station within 80 m");
                          });
            dev.addButton("WORLD", "Bring down the nearest tower or stack",
                          "The nearest hero structure within 400 m (Kaskaw Point's cooling towers and vent stack, the industrial "
                          "districts' smokestacks and water towers) gives way at its foot and comes down, away from you.", [&] {
                              const std::string name = sim.bringDownNearestHero(400.0f);
                              frontEnd.dev().notify(name.empty() ? "No tower, stack or water tower within 400 m" : "Coming down: " + name);
                          });
            dev.addButton("WORLD", "Bring down the nearest bridge",
                          "The deck of the nearest bridge within 300 m breaks where you are and folds into the river (the El "
                          "goes with it if it runs over).", [&] {
                              const std::string what = sim.bringDownNearestSpan(300.0f, true);
                              frontEnd.dev().notify(what.empty() ? "No bridge within 300 m" : "Coming down: " + what);
                          });
            dev.addButton("WORLD", "Bring down the nearest El span",
                          "The El bent (pair of columns) nearest you within 300 m gives way: the spans either side drop onto the street.", [&] {
                              const std::string what = sim.bringDownNearestSpan(300.0f, false);
                              frontEnd.dev().notify(what.empty() ? "No El within 300 m" : "Coming down: " + what);
                          });
            for (const auto& [how, label, what] : std::initializer_list<std::tuple<const char*, const char*, const char*>>{
                     {"whole", "Bring down the nearest skyscraper",
                      "Every column of one storey a third of the way up the nearest tower of 10+ storeys (within 400 m) "
                      "gives way: the floors over it drop and crush their way down to a pile a fifth of its height. "
                      "Get well back."},
                     {"corner", "Take a corner off the nearest skyscraper",
                      "The corner bay columns at the foot of the nearest tower go: that corner comes down storey by "
                      "storey, the rest stands."},
                     {"side", "Bring the nearest skyscraper down sideways",
                      "One whole face's columns go: the tower leans that way as it comes down."},
                     {"slot", "Cut one bay out of the nearest skyscraper",
                      "One column line at the foot of the nearest tower goes (like a truck bomb): its bay falls, the "
                      "neighbours carry twice the load and may follow."}})
                dev.addButton("WORLD", label, what, [&sim, &frontEnd, how = std::string(how)] {
                    const std::string name = sim.bringDownNearestSkyscraper(400.0f, how);
                    frontEnd.dev().notify(name.empty() ? "No tower of 10+ storeys within 400 m" : name);
                });
            dev.addButton("WORLD", "Rebuild: next stage at the nearest site",
                          "The nearest construction site (within 80 m) finishes its stage now: debris hauled, fence up, "
                          "foundation, frame, enclosed, finishing, open. Wrecked buildings and gas stations go through all of it.", [&] {
                              if (!sim.finishNearestConstructionStage(80.0f))
                                  frontEnd.dev().notify("No construction site within 80 m");
                          });
            dev.addButton("WORLD", "Start the Unit 0 meltdown",
                          "Kaskaw Point's Unit 0 loses offsite power: scram, diesels, station blackout, the core uncovered (~3 h), "
                          "fuel damage (~4 h), a hydrogen explosion, the plume. Runs 12x real time. Open the cooling valve at Unit 0's "
                          "annex door (E) to stop it.", [&] {
                              sim.reactor().unseal();
                              sim.reactor().startAccident();
                              frontEnd.dev().notify("Unit 0: loss of offsite power");
                          });
            dev.addButton("WORLD", "Skip the meltdown ahead 30 minutes", "Runs Unit 0's reactor 30 minutes of its time forward at once.", [&] {
                sim.reactor().advance(1800.0f);
                frontEnd.dev().notify(std::string("Unit 0: ") + sandbox::nuclear::phaseName(sim.reactor().phase()));
            });
            dev.addButton("WORLD", "Knock over the street furniture here", "Meters, newspaper boxes, hydrants, lamp posts within 14 m, as a car would.", [&] {
                redline::log::info("Knocked over " + std::to_string(sim.knockPropsNear(14.0f)) + " pieces of street furniture");
            });
            dev.addButton("WORLD", "Blast a hole in the nearest building", "A strong blast against its nearest wall.", [&] {
                const glm::vec3 at = sim.playerCar() ? sim.playerCar()->current.position : sim.player().feet();
                const int i = sim.destruction().wakeNear(at, 40.0f);
                if (i < 0) {
                    frontEnd.dev().notify("No breakable building within 40 m");
                    return;
                }
                const auto& sp = sim.destruction().structures()[size_t(i)].structure->spec();
                const glm::vec2 near{std::clamp(at.x, sp.lo.x, sp.hi.x), std::clamp(at.z, sp.lo.y, sp.hi.y)};
                sim.blastAt({near.x, sp.baseY + 1.5f, near.y}, 7.0f, 1.0f);
            });
            dev.addButton("WORLD", "Reload handling", "Reads the handling file again (assets/handling/handling.txt): every car's engine, gears, brakes, springs, grip and tyres. It also reloads by itself when the file is saved.", [&] {
                reloadHandlingNow();
            });
            dev.addButton("WORLD", "Reload population", "Reads the population table again (assets/population/population.txt): how busy the streets are, who is out and what they get up to, by district and hour. It also reloads by itself when the file is saved.", [&] {
                reloadPopulationNow();
            });
            dev.addButton("WORLD", "Black out this district", "Trips the substation that feeds where you stand; a repair crew drives out.", [&, nearestStation] {
                const int n = nearestStation();
                if (n >= 0) {
                    sim.grid().knockOut(n, false, sim.time());
                    frontEnd.dev().notify(std::string("Power out: ") + sim.grid().substations()[size_t(n)].def->district);
                }
            });
            dev.addButton("WORLD", "Blow up its substation", "The transformers explode and burn: a longer outage.", [&, nearestStation] {
                const int n = nearestStation();
                if (n >= 0) {
                    sim.grid().knockOut(n, true, sim.time());
                    frontEnd.dev().notify(std::string("Substation blown: ") + sim.grid().substations()[size_t(n)].def->name);
                }
            });
            dev.addButton("WORLD", "Restore all power", "", [&] {
                for (const auto& st : sim.grid().substations())
                    sim.grid().restore(st.index, sim.time());
                frontEnd.dev().notify("Power restored everywhere");
            });
            // Gig apps (gigs/GigSession.h).
            for (int a = 0; a < sandbox::gigs::kAppCount; ++a) {
                const sandbox::gigs::App app = sandbox::gigs::App(a);
                dev.addToggle("GIGS", std::string(sandbox::gigs::appName(app)) + " online", "Offers ping on Teo's phone while he's free.",
                              [&gigs, app] { return gigs.board.online(app); },
                              [&gigs, app](bool v) { v ? gigs.goOnline(app) : gigs.board.setOnline(app, false, gigs.context()); });
            }
            dev.addButton("GIGS", "Ping an offer now", "For whichever app is online.", [&] {
                gigs.board.forceOfferSoon();
                frontEnd.dev().notify(gigs.board.anyOnline() ? "An offer is on its way" : "Go online in an app first");
            });
            dev.addButton("GIGS", "Accept the offer", "Starts the run on the card.", [&] {
                frontEnd.dev().notify(missions && gigs.acceptOffer(sim, *missions, story) ? "Run started" : "No offer showing");
            });
            // Street dice (dice/DiceSystem.h).
            dev.addToggle("STREET DICE", "Dice games", "Craps on the corners and stoops, afternoon to small hours, never in the rain.",
                          [&] { return sim.diceEnabled; }, [&](bool v) { sim.diceEnabled = v; });
            dev.addButton("STREET DICE", "Start a dice game", "At the nearest good stretch of wall, whatever the hour.", [&] {
                frontEnd.dev().notify(sim.startDiceGame(120.0f) ? "Dice game on: follow the die on the map" : "No good wall near here");
            });
            dev.addButton("STREET DICE", "Go to the nearest game", "", [&] {
                const sandbox::dice::Game* best = nullptr;
                for (const auto& g : sim.dice().games())
                    if (g->phase != sandbox::dice::Game::Phase::Over &&
                        (!best || glm::length(g->site.wall - sim.player().feet()) < glm::length(best->site.wall - sim.player().feet())))
                        best = g.get();
                if (!best || sim.playerCar()) {
                    frontEnd.dev().notify(best ? "Get out of the car first" : "No game on: start one");
                    return;
                }
                const glm::vec3 p = best->site.toWorld({2.0f, 0.0f, 2.6f});
                sim.dropPlayerAt(p.x, p.z, best->site.yawToward({2.0f, 0.0f, 2.6f}, {0.0f, 0.0f, 0.5f}), best->site.wall.y + 2.0f);
                faceCameraBehindPlayer();
            });
            dev.addButton("STREET DICE", "Cops!", "Scatters the nearest game.", [&] {
                frontEnd.dev().notify(sim.scatterDiceGame() ? "Everybody runs" : "No game on");
            });
            dev.addButton("STREET DICE", "Next hand: sore loser", "Somebody in your game swings at you after the next decided hand.", [&] {
                sim.dice().forceSore = true;
                frontEnd.dev().notify("Somebody's about to lose it");
            });
            dev.addButton("STREET DICE", "Walk away: get jumped", "The next time you leave a game, you're followed.", [&] {
                sim.dice().forceJump = true;
                frontEnd.dev().notify("Watch your back when you leave");
            });
            dev.addButton("STREET DICE", "Give me loaded dice", "Use them when it's your throw.", [&] {
                sim.dice().giveLoadedDice();
                frontEnd.dev().notify("A crooked pair in your pocket");
            });
            // Random street events (encounters/Encounters.h).
            dev.addToggle("WORLD", "Street events", "Purse snatches, muggings, carjackings, people collapsing, breakdowns, foot chases: now and then, near you.",
                          [&] { return sim.encountersEnabled; }, [&](bool v) { sim.encountersEnabled = v; });
            for (int k = 0; k < sandbox::encounters::kKinds; ++k) {
                const auto kind = sandbox::encounters::Kind(k);
                const sandbox::encounters::KindInfo& info = sandbox::encounters::kindInfo(kind);
                dev.addButton("STREET EVENTS", std::string("Start: ") + info.name, "Near you now, whatever the hour.", [&, kind] {
                    frontEnd.dev().notify(sim.startEncounter(kind, uint64_t(sim.time() * 1000.0f) + 7919u) ? std::string(sandbox::encounters::kindInfo(kind).name) + " starting near you"
                                                                                            : "Nobody near here to stage it with");
                });
            }
            dev.addButton("STREET EVENTS", "Skip the wait", "No quiet gap, no cooldowns: the next one can start at once.", [&] {
                sim.encounters().resetCooldowns();
                frontEnd.dev().notify("Cooldowns cleared");
            });
            dev.addButton("STREET EVENTS", "How it's gone", "Helped / took advantage / walked on, for each kind.", [&] {
                const auto& t = sim.encounters().tally();
                std::string text = std::to_string(t.started) + " so far, goodwill " + std::to_string(t.goodwill) + ".";
                for (int k = 0; k < sandbox::encounters::kKinds; ++k) {
                    const auto& o = t.outcomes[size_t(k)];
                    using O = sandbox::encounters::Outcome;
                    text += std::string("  ") + sandbox::encounters::kindInfo(sandbox::encounters::Kind(k)).name + " " +
                            std::to_string(o[size_t(O::Helped)]) + "/" + std::to_string(o[size_t(O::Exploited)]) + "/" + std::to_string(o[size_t(O::Ignored)]);
                }
                frontEnd.dev().notify(text);
            });
            dev.addButton("STREET EVENTS", "End them all", "Everyone involved goes back to the street.", [&] {
                sim.encounters().clear(&sim);
                frontEnd.dev().notify("Street events cleared");
            });
            // City services (city/CityServices.h): garbage, sweeping, parking tickets, tows, the impound.
            dev.addToggle("CITY SERVICES", "City crews", "Garbage trucks, street sweepers, parking aides, tow trucks, pothole crews and animal control.",
                          [&] { return sim.cityEnabled; }, [&](bool v) { sim.cityEnabled = v; });
            dev.addButton("CITY SERVICES", "Send a garbage truck", "To the nearest block with carts out (or any houses, off pickup day).", [&] {
                frontEnd.dev().notify(sim.sendCityCrew(sandbox::city::CrewKind::Garbage) ? "Garbage truck on its way" : "No houses near here");
            });
            dev.addButton("CITY SERVICES", "Send a street sweeper", "Sweeps the street face nearest you.", [&] {
                frontEnd.dev().notify(sim.sendCityCrew(sandbox::city::CrewKind::Sweeper) ? "Sweeper on its way" : "No street here");
            });
            dev.addButton("CITY SERVICES", "Send a snow plow", "Snow Command: a plow-spreader works the streets round you, blade down and salt flying.", [&] {
                frontEnd.dev().notify(sim.sendCityCrew(sandbox::city::CrewKind::SnowPlow) ? "Snow plow on its way" : "No street here");
            });
            dev.addButton("CITY SERVICES", "Send a parking aide", "Walks the nearest street writing street-cleaning tickets.", [&] {
                frontEnd.dev().notify(sim.sendCityCrew(sandbox::city::CrewKind::ParkingAide) ? "Parking aide on foot nearby" : "No street here");
            });
            dev.addButton("CITY SERVICES", "Send a pothole crew", "Dept. of Transportation fills the nearest open pothole (cones, a flagger, hot patch).", [&] {
                frontEnd.dev().notify(sim.sendCityCrew(sandbox::city::CrewKind::Pothole) ? "Pothole crew on its way" : "No street here");
            });
            dev.addButton("CITY SERVICES", "Send animal control", "For the nearest dog whose owner is dead or down.", [&] {
                frontEnd.dev().notify(sim.sendCityCrew(sandbox::city::CrewKind::AnimalControl) ? "Animal Care & Control on its way"
                                                                                              : "No dog on its own near here");
            });
            dev.addButton("CITY SERVICES", "Send a ComEdy line crew", "A bucket truck to the nearest street pole: outriggers, the lineman up in the bucket.", [&] {
                frontEnd.dev().notify(sim.sendCityCrew(sandbox::city::CrewKind::LineCrew) ? "ComEdy line crew on its way"
                                                                                         : "No street poles near here (industrial and bungalow streets)");
            });
            dev.addButton("CITY SERVICES", "Send the rat baiter", "Bureau of Rodent Control baits the burrows on the rattiest block near you.", [&] {
                frontEnd.dev().notify(sim.sendCityCrew(sandbox::city::CrewKind::Rodent) ? "Rat baiter on the way" : "No rat burrows near here");
            });
            dev.addButton("CITY SERVICES", "Send the building site crew", "Whatever the nearest building site's stage still needs: excavator, dump truck, ready-mix, boom truck, builders.", [&] {
                frontEnd.dev().notify(sim.sendCityCrew(sandbox::city::CrewKind::Construction) ? "Site crew on the way" : "No building site near here");
            });
            dev.addButton("CITY SERVICES", "Send the medical examiner", "The removal van for the nearest body: photographed, bagged, wheeled to the van on the cot.", [&] {
                frontEnd.dev().notify(sim.sendCityCrew(sandbox::city::CrewKind::Coroner) ? "The medical examiner's van is on its way" : "No body near here");
            });
            dev.addButton("CITY SERVICES", "Send a mail carrier", "The U.S. Mail truck to the nearest house block: the carrier walks each side.", [&] {
                frontEnd.dev().notify(sim.sendCityCrew(sandbox::city::CrewKind::Mail) ? "Mail carrier on the way" : "No houses near here");
            });
            dev.addButton("CITY SERVICES", "Send a school bus", "A yellow bus runs its stops on the house blocks near you: ambers, stop arm, reds; traffic waits.", [&] {
                frontEnd.dev().notify(sim.sendCityCrew(sandbox::city::CrewKind::SchoolBus) ? "School bus on its run" : "No house blocks near here");
            });
            dev.addButton("CITY SERVICES", "Send a landscaping crew", "Pickup and trailer to a house nearby: mowing round the house, edging, blowing the walk (in the fall: raking, blowing and bagging the leaves).", [&] {
                frontEnd.dev().notify(sim.sendCityCrew(sandbox::city::CrewKind::Landscaper) ? "Landscapers on the way" : "No yards near here");
            });
            for (int k = 0; k < int(sandbox::city::VendorKind::Count); ++k) {
                static const char* const what[] = {
                    "A paletero pushes a paleta cart round the block, ringing the bells: paletas and ice cream bars.",
                    "An elote cart and umbrella on the nearest corner: elote, esquites, champurrado.",
                    "The tamale man walks the block with a red cooler of hot tamales.",
                    "A steel hot dog cart under an umbrella on the corner: dragged through the garden.",
                    "A StreetWiser vendor on the corner, holding this week's issue up.",
                    "Mister Melty's ice cream truck plays its tune round the house blocks and stops at the kerb.",
                };
                const auto kind = sandbox::city::VendorKind(k);
                std::string label = std::string("Send a ") + sandbox::city::vendorName(kind);
                dev.addButton("CITY SERVICES", label, what[k], [&, kind] {
                    frontEnd.dev().notify(sim.sendStreetVendor(kind) ? std::string(sandbox::city::vendorName(kind)) + " on the way"
                                                                    : std::string("Nowhere for a ") + sandbox::city::vendorName(kind) + " near here");
                });
            }
            dev.addButton("CITY SERVICES", "Send a TV news live truck",
                          "A station's live truck parks up the street: mast up, the photographer sets up the shot, the reporter goes live with "
                          "you behind them. Walk into the shot to get on TV.",
                          [&] { frontEnd.dev().notify(sim.sendNewsVan() ? "A live truck is on its way" : "No street for a live truck near here"); });
            dev.addButton("CITY SERVICES", "Send the news helicopter",
                          "The stations' pool helicopter circles high overhead with its camera on you. Wanted, the police watch its pictures.",
                          [&] { frontEnd.dev().notify(sim.sendNewsChopper() ? "The news helicopter is up" : "The news helicopter can't go up now"); });
            dev.addButton("CITY SERVICES", "Park an excavator here",
                          "A Cattypillar 320 set down in front of you, bucket on the ground. F at its cab door climbs in: the mouse (or the left "
                          "stick) moves the arm and slews the cab, left/right mouse button (RB/LB) curl and open the bucket, W/S/A/D (triggers, "
                          "right stick) drive the tracks.",
                          [&] { sim.parkExcavatorAhead(); frontEnd.dev().notify("An excavator, parked in front of you"); });
            dev.addButton("CITY SERVICES", "Tow the nearest parked car", "", [&] {
                frontEnd.dev().notify(sim.towNearestCar() ? "Tow truck on its way" : "No parked car within 60 m");
            });
            dev.addButton("CITY SERVICES", "Go to the nearest auto pound", "", [&] {
                const auto& lots = sandbox::city::impoundLots(*world.world);
                const glm::vec3 me = sim.player().feet();
                const sandbox::city::ImpoundLot* best = nullptr;
                for (const auto& l : lots)
                    if (!best || glm::length(l.gate - glm::vec2(me.x, me.z)) < glm::length(best->gate - glm::vec2(me.x, me.z)))
                        best = &l;
                if (best)
                    teleport(best->gate + glm::vec2(2.0f, 2.0f), best->name);
            });
            dev.addToggle("WORLD", "Detection meters", "Off: people and police see you the instant you're in view (the old way).",
                          [&] { return sim.stealthEnabled; }, [&](bool v) { sim.stealthEnabled = v; });
            dev.addButton("WORLD", "Go to the nearest substation", "", [&, nearestStation] {
                const int n = nearestStation();
                if (n >= 0) {
                    const auto& st = sim.grid().substations()[size_t(n)];
                    const glm::vec3 p = sandbox::power::yardToWorld(*world.world, *st.site,
                                                                     sandbox::power::yardLayout().gate + glm::vec3(0.0f, 0.0f, 10.0f));
                    teleport({p.x, p.z}, st.def->name);
                }
            });
            dev.addHeader("WORLD", "SIMULATION");
            dev.addSlider("WORLD", "Time scale", "Slows everything down or speeds it up (physics too).", 0.1f, 2.0f, 0.1f,
                          [&] { return devTimeScale; }, [&](float v) { devTimeScale = v; }, [](float v) { char b[16]; std::snprintf(b, sizeof b, "x%.1f", double(v)); return std::string(b); });
            dev.addToggle("WORLD", "Freeze streaming", "Same as F4: fly up to see what's loaded.", [&] { return streamingFrozen; }, [&](bool v) { streamingFrozen = v; });
        }
        // Debug views.
        {
            dev.addToggle("DEBUG", "Performance stats", "FPS, frame-time graph, draw calls, triangles, streaming, physics.", [&] { return frontEnd.dev().showStats; },
                          [&](bool v) { frontEnd.dev().showStats = v; });
            dev.addToggle("DEBUG", "Wireframe", "Same as F1.", [&] { return renderer.wireframe; }, [&](bool v) { renderer.wireframe = v; });
            dev.addToggle("DEBUG", "Shadows", "", [&] { return renderer.shadowsEnabled; }, [&](bool v) { renderer.shadowsEnabled = v; });
            dev.addToggle("DEBUG", "Ambient occlusion", "", [&] { return renderer.ambientOcclusion; }, [&](bool v) { renderer.ambientOcclusion = v; });
            dev.addToggle("DEBUG", "Ray-traced AO", "", [&] { return renderer.rayTracing; }, [&](bool v) { renderer.rayTracing = v; });
            dev.addToggle("DEBUG", "Variable rate shading", "", [&] { return renderer.variableRateShading; }, [&](bool v) { renderer.variableRateShading = v; });
            dev.addToggle("DEBUG", "PBR range check",
                          "Paints surfaces by base colour: red too dark for any real surface, yellow only for tyres/coal/black paint, "
                          "blue brighter than snow, magenta a metal too dark; the rest in grey.",
                          [&] { return renderer.debugView == 1; }, [&](bool v) { renderer.debugView = v ? 1 : 0; });
            dev.addToggle("DEBUG", "Indoors / outdoors view",
                          "Flat colours: red where a surface is lit as outdoors (sun, shadows), green where it takes a room's light; "
                          "blue for how many lamps the light grid gives it (Direct3D 12).",
                          [&] { return renderer.debugView == 2; }, [&](bool v) { renderer.debugView = v ? 2 : 0; });
            dev.addToggle("DEBUG", "Ambient occlusion view", "Only the ambient occlusion: white open, black shut (Direct3D 12).",
                          [&] { return renderer.debugView == 3; }, [&](bool v) { renderer.debugView = v ? 3 : 0; });
            dev.addToggle("DEBUG", "Auto exposure", "The picture adapts to bright and dark scenes, like your eyes.",
                          [&] { return renderer.autoExposure; }, [&](bool v) { renderer.autoExposure = v; });
            dev.addToggle("DEBUG", "Reflections", "", [&] { return renderer.reflectionsEnabled; }, [&](bool v) { renderer.reflectionsEnabled = v; });
            dev.addToggle("DEBUG", "Local exposure", "", [&] { return renderer.localExposure; }, [&](bool v) { renderer.localExposure = v; });
            dev.addToggle("DEBUG", "Local exposure heat map", "", [&] { return renderer.showLocalExposure; }, [&](bool v) { renderer.showLocalExposure = v; });
            dev.addToggle("DEBUG", "Scene probe", "Reflections show the streets and buildings around you (a small cube drawn around the camera). Off = only the sky.",
                          [&] { return renderer.sceneProbe; }, [&](bool v) { renderer.sceneProbe = v; });
            dev.addToggle("DEBUG", "Bloom", "", [&] { return renderer.bloomEnabled; }, [&](bool v) { renderer.bloomEnabled = v; });
        }
        // Stress tests: each one turns the stats on so you can watch the frame time.
        {
            auto stress = [&](const std::string& name) {
                if (!stressSaved.valid)
                    stressSaved = {true, timeOfDay, wet, sim.trafficEnabled, sim.pedestriansEnabled};
                if (!stressName.empty())
                    liveStats.mark(window.time(), "stress stop: " + stressName);
                stressName = name;
                stressStart = window.time();
                liveStats.mark(window.time(), "stress start: " + name);
                frontEnd.dev().showStats = true;
                frontEnd.dev().notify(name + ": watch the frame time");
                frontEnd.dev().setOpen(false);
                window.setInputSuspended(false);
                window.setCursorCaptured(true);
                devSchedule.clear();
                devClock = 0.0f;
            };
            dev.addHeader("STRESS TESTS", "PHYSICS");
            dev.addButton("STRESS TESTS", "Body pile-up", "32 people dropped from up to 20 m onto one spot: ragdolls landing on ragdolls.", [&, stress] {
                stress("Body pile-up");
                const glm::vec3 base = playerAhead(8.0f);
                for (int i = 0; i < int(sandbox::combat::TargetDummies::kMax); ++i)
                    devSchedule.push_back({float(i) * 0.12f, [&, base, i] {
                        auto& d = sim.combat().dummies();
                        const glm::vec3 at = base + glm::vec3(std::sin(float(i) * 2.4f) * 0.8f, 2.0f + float(i) * 0.6f, std::cos(float(i) * 2.4f) * 0.8f);
                        d.spawn(at, float(i) * 0.7f);
                        const size_t which = d.dummies().size() - 1;
                        d.hit(which, redline::physics::Chest, 500.0f, glm::vec3(std::sin(float(i)) * 30.0f, -20.0f, std::cos(float(i)) * 30.0f), at + glm::vec3(0, 1.3f, 0), true);
                    }});
            });
            dev.addButton("STRESS TESTS", "Explosion chain", "Twelve blasts walking down the street through a heap of crates, cars and people.", [&, stress] {
                stress("Explosion chain");
                const float y = sim.player().yaw();
                const glm::vec3 fwd(std::sin(y), 0.0f, std::cos(y));
                const glm::vec3 base = sim.player().feet() + fwd * 10.0f;
                for (int i = 0; i < 30; ++i)
                    sim.spawnProp(sandbox::PropKind(i % int(sandbox::PropKind::Count)), base + fwd * float(i % 10) * 3.0f + glm::vec3(0.0f, 0.6f + float(i / 10), 0.0f), float(i));
                for (int i = 0; i < 3; ++i)
                    sim.cars().spawn(i % int(sim.carModels().size()), uint32_t(i * 7 + 3), base + fwd * (8.0f + float(i) * 9.0f) + glm::vec3(3.5f, 0.4f, 0.0f), y + 1.5708f);
                for (int i = 0; i < 12; ++i)
                    devSchedule.push_back({0.6f + float(i) * 0.35f, [&, base, fwd, i] {
                        const glm::vec3 c = base + fwd * (float(i) * 2.6f) + glm::vec3(std::sin(float(i) * 1.7f) * 2.5f, 0.3f, 0.0f);
                        sim.blastAt(c, 9.0f, 1.0f);
                        frontEnd.captions().sound(sandbox::ui::Captions::Sound::Explosion, c);
                        if (settings.vibration)
                            window.rumble(0.9f * settings.vibrationStrength, 0.6f * settings.vibrationStrength, 0.3f);
                    }});
            });
            dev.addButton("STRESS TESTS", "Heavy shootout", "A rifle, infinite ammo and 16 people to fight, sweeping fire across them for 8 seconds (impacts, ragdolls, a panicking street). Armed enemies arrive with the police update.", [&, stress] {
                stress("Heavy shootout");
                const auto rifle = sandbox::combat::WeaponId(5);
                sim.combat().give(rifle, 900);
                sim.combat().select(rifle);
                infiniteAmmo = true;
                auto& d = sim.combat().dummies();
                d.clear();
                const float y = sim.player().yaw();
                for (int i = 0; i < 16; ++i) {
                    const float a = y + (float(i) / 15.0f - 0.5f) * 1.2f;
                    d.spawn(sim.player().feet() + glm::vec3(std::sin(a), 0.0f, std::cos(a)) * (12.0f + float(i % 3) * 4.0f), a + 3.14159f);
                }
                follow.yaw = glm::degrees(-y) + 180.0f - 30.0f;
                for (int i = 0; i < 480; ++i)
                    devSchedule.push_back({0.5f + float(i) / 60.0f, [&, i] {
                        follow.yaw += 60.0f / 480.0f * (i < 240 ? 1.0f : -1.0f) * 2.0f;
                    }});
            });
            dev.addButton("STRESS TESTS", "Car pile-up", "Twelve cars dropped in a heap on the road: crumpling, glass, tyres.", [&, stress] {
                stress("Car pile-up");
                // Pressing it again replaces the last heap instead of dropping a new
                // one on top of it (31 heaps on one spot ran the game down to 2 fps).
                static std::vector<uint32_t> lastHeap;
                for (uint32_t id : lastHeap)
                    for (const auto& c : sim.cars().cars())
                        if (c->id == id && !c->driven) {
                            sim.cars().remove(c.get());
                            break;
                        }
                lastHeap.clear();
                float yaw = 0.0f;
                const glm::vec3 at = roadStartNear(*world.world, playerAhead(15.0f), yaw);
                for (int i = 0; i < 12; ++i)
                    devSchedule.push_back({float(i) * 0.25f, [&, at, yaw, i] {
                        if (sandbox::Car* c = sim.cars().spawn(i % int(sim.carModels().size()), uint32_t(i * 13 + 1),
                                                               at + glm::vec3(std::sin(float(i)) * 1.5f, 3.0f + float(i) * 1.6f, std::cos(float(i)) * 2.0f), yaw + float(i) * 0.5f))
                            lastHeap.push_back(c->id);
                    }});
            });
            dev.addHeader("STRESS TESTS", "RENDERING");
            dev.addButton("STRESS TESTS", "Night rain, every light on", "Night, wet streets, traffic and people on: reflections and lights.", [&, stress] {
                stress("Night rain");
                timeOfDay = int(TimeOfDay::Night);
                dayCycle = false;
                wet = true;
                applyEnvironment();
                sim.trafficEnabled = sim.pedestriansEnabled = true;
                if (!crowd.loaded())
                    crowd.load(sim.pedestrians(), dressTierNow());
            });
            dev.addButton("STRESS TESTS", "Fly-through benchmark", "40 seconds through Shy Town on the title screen's camera path, then the average and worst frame times.", [&, stress] {
                stress("Benchmark");
                bench = Benchmark{};
                bench.running = true;
                benchPath.restart();
                flying = true;
            });
            dev.addToggle("STRESS TESTS", "Instanced drawing", "Draws every copy of a mesh in one call. Turn off to compare draw calls and frame time.",
                          [&] { return renderer.instancing; }, [&](bool v) { renderer.instancing = v; });
            dev.addToggle("STRESS TESTS", "Volumetric clouds", "The ray-marched 3D clouds and their shadow map. Off = the old flat cloud layer (to compare frame times).",
                          [&] { return renderer.volumetricClouds; }, [&](bool v) { renderer.volumetricClouds = v; });
            dev.addToggle("STRESS TESTS", "Smoke volumes", "Blast clouds and fire columns ray-marched as real smoke (half size, 16 nearest). Off = the old puff cards (to compare frame times).",
                          [&] { return renderer.volumetricSmoke; }, [&](bool v) { renderer.volumetricSmoke = v; });
            dev.addToggle("STRESS TESTS", "Clouds: high quality", "More march steps through the clouds (110 vs 72): smoother edges, costs more GPU time.",
                          [&] { return renderer.cloudQuality >= 2; }, [&](bool v) { renderer.cloudQuality = v ? 2 : 1; });
            dev.addToggle("STRESS TESTS", "Occlusion culling", "Skips whatever is hidden behind the buildings near you. Turn off to compare.",
                          [&] { return renderer.occlusionCulling; }, [&](bool v) { renderer.occlusionCulling = v; });
            dev.addToggle("STRESS TESTS", "Cluster culling", "Virtual geometry: big meshes are tested in small pieces, so the parts off screen, facing away or behind buildings aren't drawn. Turn off to compare.",
                          [&] { return renderer.clusterCulling; }, [&](bool v) { renderer.clusterCulling = v; });
            dev.addToggle("STRESS TESTS", "GPU cluster culling", "Direct3D 12: the graphics card tests the clusters itself, against the real depth of the frame (two passes), and draws the kept ones without asking the CPU. Off = the CPU tests them.",
                          [&] { return renderer.gpuCulling; }, [&](bool v) { renderer.gpuCulling = v; });
            dev.addToggle("STRESS TESTS", "GPU skinning", "People's bodies bent by their bones on the graphics card. Off = on the CPU, to compare.",
                          [&] { return crowd.gpuSkinning; }, [&](bool v) { crowd.gpuSkinning = v; });
            dev.addToggle("STRESS TESTS", "Live stats file", "A line of stats a second (frame times, GPU passes, draws, people, cars, where you are) to bin/logs/live-stats.csv, readable while the game runs.",
                          [&] { return liveStats.isOpen(); }, [&](bool v) {
                              if (v && !liveStats.isOpen())
                                  liveStats.open(sandbox::liveStatsFolder(), apiName, renderer.deviceName());
                              else if (!v)
                                  liveStats.close();
                          });
            dev.addToggle("STRESS TESTS", "Animation LOD", "Far-away people update their pose less often (every 2nd step past 55 m, every 4th past 110 m).",
                          [&] { return sim.pedestrians().animationLod; }, [&](bool v) { sim.pedestrians().animationLod = v; });
            // Undoing what the tests (or anything else) left: wrecks, fires, bodies, blood, props, the police.
            auto clearWorld = [&](const char* what) {
                sim.resetAfterStressTest();
                if (places)
                    places->forgetStaff();
                if (bodyShops)
                    bodyShops->forgetStaff();
                goreView.clear();
                destructionView.clear();
                stormView.clear();
                fuelView.clear();
                schoolsView.clear();
                explosionFx.clear();
                nuclearView.clear();
                constructionView.clear();
                heroView.clear();
                spansView.clear();
                skyscraperView.clear();
                if (sim.pedestriansEnabled && !crowd.loaded())
                    crowd.load(sim.pedestrians(), dressTierNow());
                liveStats.mark(window.time(), what);
            };
            dev.addButton("STRESS TESTS", "Crash test",
                          "Crashes the game on purpose (a bad memory read) to check crash reports: it closes and writes bin\\crashes\\crash-<time>.txt (what happened, the call stack, the last log lines) and a .dmp for Visual Studio.", [&] {
                redline::crash::test("segv");
            });
            dev.addHeader("STRESS TESTS", "RESET");
            dev.addButton("STRESS TESTS", "Stop and reset stress test",
                          "Stops the test running (and the benchmark), puts the time, weather, traffic and people back as they were before it, and clears the world.", [&] {
                const std::string was = stressName.empty() ? std::string("none running") : stressName;
                devSchedule.clear();
                infiniteAmmo = false;
                if (bench.running) {
                    bench.running = false;
                    flying = false;
                }
                if (stressSaved.valid) {
                    timeOfDay = stressSaved.timeOfDay;
                    wet = stressSaved.wet;
                    applyEnvironment();
                    sim.trafficEnabled = stressSaved.traffic;
                    sim.pedestriansEnabled = stressSaved.people;
                    stressSaved.valid = false;
                }
                if (!stressName.empty())
                    liveStats.mark(window.time(), "stress stop: " + stressName);
                stressName.clear();
                clearWorld("reset: stress test stopped and world cleared");
                frontEnd.dev().notify("Stress test stopped (" + was + "), world cleared");
            });
            dev.addButton("STRESS TESTS", "Clear world",
                          "Removes spawned cars, wrecks and fires, props, bodies and blood, test dummies, police and the wanted level; power comes back on; traffic and crowds refill. You stand up healthy where you are.", [&] {
                devSchedule.clear();
                clearWorld("reset: world cleared");
                frontEnd.dev().notify("World cleared");
            });
        }
        dev.statsLines = [&] {
            const redline::RenderStats& rs = renderer.stats();
            const redline::StreamerStats st = streamer.stats();
            const sandbox::TrafficStats ts = sim.traffic().stats();
            char a[160], b[160], c[160];
            std::snprintf(a, sizeof a, "%s on %s", apiName, renderer.deviceName().c_str());
            std::snprintf(b, sizeof b, "%zu draws (%zu instanced), %.0fk tris (+%.0fk shadows), %zu culled", rs.drawCalls,
                          rs.batches, double(rs.triangles) / 1000.0, double(rs.shadowTriangles) / 1000.0, rs.meshesCulled);
            std::snprintf(c, sizeof c, "%zu chunks (%.0f MB), %d cars, %zu people, %zu dummies", st.chunksLoaded, double(st.gpuMegabytes),
                          ts.physics + ts.ghosts, sim.pedestrians().people().size(), sim.combat().dummies().dummies().size());
            std::vector<std::string> out = {a, b, c};
            if (rs.occluders > 0) {
                char v[128];
                std::snprintf(v, sizeof v, "Occlusion: %zu buildings tested against, %zu meshes (%.0fk tris) hidden", rs.occluders,
                              rs.meshesOccluded, double(rs.trianglesOccluded) / 1000.0);
                out.push_back(v);
            }
            if (rs.clustersTested > 0) {
                char v[160];
                std::snprintf(v, sizeof v, "Clusters: %zu of %zu drawn in %zu runs (off screen %zu, facing away %zu, hidden %zu), %.0fk tris skipped (+%.0fk shadows)",
                              rs.clustersDrawn, rs.clustersTested, rs.clusterRanges, rs.clustersOffScreen, rs.clustersBackface,
                              rs.clustersOccluded, double(rs.clusterTrianglesCulled) / 1000.0,
                              double(rs.clusterShadowTrianglesCulled) / 1000.0);
                out.push_back(v);
            }
            if (rs.gpuClusterMeshes > 0) {
                char v[200];
                std::snprintf(v, sizeof v, "GPU clusters: %zu meshes, %zu of %zu drawn (%zu early + %zu late; off screen %zu, facing away %zu, hidden %zu), %.0fk tris",
                              rs.gpuClusterMeshes, rs.gpuClustersEarly + rs.gpuClustersLate, rs.gpuClustersTested, rs.gpuClustersEarly,
                              rs.gpuClustersLate, rs.gpuClustersOffScreen, rs.gpuClustersBackface, rs.gpuClustersOccluded,
                              double(rs.gpuClusterTriangles) / 1000.0);
                out.push_back(v);
            }
            if (rs.probeFaces > 0) {
                char v[96];
                std::snprintf(v, sizeof v, "Reflection probe: %zu faces, %.0fk tris", rs.probeFaces, double(rs.probeTriangles) / 1000.0);
                out.push_back(v);
            }
            if (rs.gpuBudgetMB > 0.0f) {
                char v[200];
                std::snprintf(v, sizeof v, "VRAM %.0f / %.0f MB (target %.0f): streamed geometry %.0f of %.0f MB in heaps, %.0f MB uploading, %u copies in flight%s",
                              double(rs.gpuMemoryMB), double(rs.gpuBudgetMB), vram.targetMB(), double(rs.streamUsedMB),
                              double(rs.streamHeapMB), double(rs.stagingMB), rs.copiesInFlight,
                              rs.copyWaits > 0 ? " (GPU waited on a copy)" : "");
                out.push_back(v);
            }
            if (rs.commandLists > 0) {
                char v[160];
                std::snprintf(v, sizeof v, "Command recording: %.2f ms into %u lists (%s)%s", double(rs.recordMs), rs.commandLists,
                              rs.parallelRecording ? "shadows + probe on workers" : "one thread",
                              rs.asyncCompute ? ", cluster culling on async compute" : "");
                out.push_back(v);
            }
            {
                char v[220];
                std::snprintf(v, sizeof v, "Streaming: %zu holes now (%zu frames had some), upload %.1f ms (worst %.1f), %zu waiting for copies, "
                              "cache %zu layers %.0f / %.0f MB (%zu hits), detail reach %.0f%%, %.0f km/h looking %.0f m ahead",
                              st.holes, st.holeFrames, double(st.lastUploadMs), double(st.worstUploadMs), st.waitingForCopy,
                              st.cachedLayers, double(st.cacheMegabytes), double(st.cacheLimitMegabytes), st.cacheHits,
                              double(st.detailScale) * 100.0, double(st.speed) * 3.6, double(st.prefetchMetres));
                out.push_back(v);
            }
            if (bench.running) {
                char v[64];
                std::snprintf(v, sizeof v, "Benchmark: %.0f / 40 s", double(bench.time));
                out.push_back(v);
            }
            // Where the main thread's time goes (CPU), averaged over half a second.
            std::string cpu = "CPU ms:";
            for (const redline::profile::Section& sec : redline::profile::averages()) {
                char v[48];
                std::snprintf(v, sizeof v, " %s %.1f", sec.name, double(sec.ms));
                cpu += v;
            }
            out.push_back(cpu);
            // Where the graphics card's time goes (Direct3D 12 timestamps, a couple of frames late).
            if (!rs.gpuPasses.empty()) {
                char v[64];
                std::snprintf(v, sizeof v, "GPU ms: %.1f =", double(rs.gpuFrameMs));
                std::string gpu = v;
                for (const redline::RenderStats::GpuPass& p : rs.gpuPasses) {
                    std::snprintf(v, sizeof v, " %s %.1f", p.name, double(p.ms));
                    gpu += v;
                }
                out.push_back(gpu);
            }
            // Which upscaler drew the picture, from what size to what size (and why not DLSS, if not).
            if (rs.renderWidth > 0) {
                char v[200];
                std::snprintf(v, sizeof v, "Upscaler: %s, %dx%d -> %dx%d%s%s", rs.upscaler, rs.renderWidth,
                              rs.renderHeight, rs.outputWidth, rs.outputHeight,
                              renderer.dlssSupported ? "" : "  (DLSS: ",
                              renderer.dlssSupported ? "" : (renderer.dlssStatus + ")").c_str());
                out.push_back(v);
            }
            // DLSS Frame Generation and Reflex.
            {
                const char* reflex = !renderer.reflexSupported ? "n/a"
                                     : renderer.reflexMode == 2 ? "on + boost"
                                     : renderer.reflexMode == 1 || rs.frameGenMultiplier > 1 ? "on" : "off";
                std::string fg;
                if (!renderer.frameGenSupported)
                    fg = "n/a (" + (renderer.frameGenStatus.empty() ? std::string("not on this renderer") : renderer.frameGenStatus) + ")";
                else if (rs.frameGenMultiplier > 1)
                    fg = std::to_string(rs.frameGenMultiplier) + "x";
                else
                    fg = renderer.frameGeneration > 1 ? "paused" : "off";
                if (renderer.frameGenSupported)
                    fg += " (up to " + std::to_string(renderer.frameGenMax) + "x)";
                if (rs.framesPresented > 0)
                    fg += ", " + std::to_string(rs.framesPresented) + " frames shown";
                out.push_back("Frame Gen: " + fg + ", Reflex " + reflex);
            }
            return out;
        };
    }

    // By a substation's gate, looking at it.
    if (opt.substation >= 0 && !sim.grid().substations().empty()) {
        const auto& st = sim.grid().substations()[size_t(opt.substation) % sim.grid().substations().size()];
        const sandbox::power::YardLayout& L = sandbox::power::yardLayout();
        const glm::vec3 gate = sandbox::power::yardToWorld(*world.world, *st.site, L.gate);
        const glm::vec3 from =
            sandbox::power::yardToWorld(*world.world, *st.site, L.gate + glm::vec3(0.0f, 0.0f, opt.substationDistance));
        opt.hasPlayerAt = true;
        opt.playerAt[0] = from.x;
        opt.playerAt[1] = from.z;
        opt.playerAt[2] = glm::degrees(std::atan2(gate.x - from.x, -(gate.z - from.z)));
        redline::log::info(std::string("Starting by substation ") + st.def->name + " (" + st.def->district + ")");
    }
    // Just inside a building with a real interior (or on one of its floors).
    float interiorCast = -1.0f;
    if (!opt.interiorUse.empty())
        for (int n = 0; n < 3000; ++n) {
            sandbox::interiors::PlacedPlan pp;
            if (sandbox::interiors::InteriorSystem::find(*world.world, n, pp) && opt.interiorUse == sandbox::buildings::useName(pp.info.use)) {
                opt.interior = n;
                redline::log::info("--interior-use " + opt.interiorUse + ": building " + std::to_string(n));
                break;
            }
        }
    if (opt.interior >= 0) {
        sandbox::interiors::PlacedPlan pp;
        if (sandbox::interiors::InteriorSystem::find(*world.world, opt.interior, pp)) {
            float yaw = 0.0f;
            const glm::vec3 at = sandbox::interiors::InteriorSystem::entry(pp, opt.interiorFloor, yaw);
            opt.hasPlayerAt = true;
            opt.playerAt[0] = at.x;
            opt.playerAt[1] = at.z;
            opt.playerAt[2] = yaw;
            interiorCast = at.y + 1.5f;
            char where[200];
            std::snprintf(where, sizeof where, "Starting in a %s (%d floors planned, %zu rooms, %zu flats/units) at %.1f %.1f %.1f",
                          sandbox::buildings::useName(pp.info.use), pp.plan.floors, pp.plan.rooms.size(), pp.plan.units.size(),
                          double(at.x), double(at.y), double(at.z));
            redline::log::info(where);
            {
                const sandbox::interiors::Condition& c = pp.plan.condition;
                std::snprintf(where, sizeof where, "  upkeep %s, grime %.2f%s%s", sandbox::interiors::upkeepName(c.upkeep),
                              double(c.grime), c.burnt ? ", burnt out" : "", c.vacant ? ", empty" : "");
                redline::log::info(where);
                const int fire = sandbox::interiors::fireOrigin(pp.plan);
                if (fire >= 0)
                    redline::log::info("  the fire started in room " + std::to_string(fire) + " on floor " +
                                       std::to_string(pp.plan.rooms[size_t(fire)].floor));
            }
            // Its rooms, for placing a screenshot camera (--camera x y z yaw pitch).
            for (const sandbox::interiors::Room& r : pp.plan.rooms) {
                const glm::vec2 c = r.r.centre();
                const glm::vec3 w = pp.frame.P(c.x, c.y, pp.plan.floorY(r.floor));
                std::snprintf(where, sizeof where, "  floor %d %-12s %.1f x %.1f m at %.1f %.1f %.1f (room %d)", r.floor,
                              sandbox::interiors::roomName(r.kind), double(r.r.width()), double(r.r.depth()), double(w.x),
                              double(w.y), double(w.z), int(&r - pp.plan.rooms.data()));
                redline::log::info(where);
                if (r.kind == sandbox::interiors::RoomKind::ShopFloor)
                    redline::log::info("    " + sandbox::interiors::businessName(pp.plan, r.unit) + ", a " +
                                       sandbox::interiors::businessKind(sandbox::interiors::businessFor(pp.plan, r.unit)));
            }
            // What's in the floor asked for (the camera wants to see it).
            for (const sandbox::interiors::Piece& pc : sandbox::interiors::furnishPlan(pp.plan, pp.lotSeed)) {
                if (pc.floor != std::max(0, opt.interiorFloor))
                    continue;
                const glm::vec3 w = pp.frame.P(pc.at.x, pc.at.y, pp.plan.floorY(pc.floor));
                const sandbox::interiors::Style st = sandbox::interiors::pieceStyle(pc.shown());
                std::snprintf(where, sizeof where, "    %-12s %-26s at %.1f %.1f %.1f%s%s%s%s",
                              sandbox::interiors::roomName(pp.plan.rooms[size_t(pc.room)].kind),
                              pc.fixture == sandbox::interiors::Fixture::None ? sandbox::furnitureInfo(pc.model).name
                                                                              : sandbox::interiors::fixtureName(pc.fixture),
                              double(w.x), double(w.y), double(w.z), pc.look != sandbox::FurnitureId::Count ? "  as " : "",
                              pc.look != sandbox::FurnitureId::Count ? sandbox::furnitureInfo(pc.look).name : "",
                              pc.fixture == sandbox::interiors::Fixture::None && st != sandbox::interiors::Style::Any ? "  (" : "",
                              pc.fixture == sandbox::interiors::Fixture::None && st != sandbox::interiors::Style::Any
                                  ? (std::string(sandbox::interiors::styleName(st)) + ")").c_str()
                                  : "");
                redline::log::info(where);
            }
            for (const sandbox::interiors::Door& d : pp.plan.doors)
                if (d.kind == sandbox::interiors::DoorKind::Lift && d.floor == std::max(0, opt.interiorFloor)) {
                    const glm::vec3 w = pp.frame.P(d.centre().x, d.centre().y, pp.plan.floorY(d.floor));
                    std::snprintf(where, sizeof where, "    lift doors at %.1f %.1f %.1f", double(w.x), double(w.y), double(w.z));
                    redline::log::info(where);
                }
            const glm::vec3 in = pp.frame.dir(0.0f, 1.0f), along = pp.frame.dir(1.0f, 0.0f);
            std::snprintf(where, sizeof where, "  front faces %.0f %.0f; along the front %.0f %.0f", double(-in.x), double(-in.z),
                          double(along.x), double(along.z));
            redline::log::info(where);
        } else {
            redline::log::info("--interior: no such building");
        }
    }
    // Out in the wild country: by one of its places, or anywhere.
    if (opt.poi >= 0 || opt.hasPlayerAt) {
        glm::vec2 at(opt.playerAt[0], opt.playerAt[1]);
        float yawDeg = opt.playerAt[2];
        if (opt.poi >= 0) {
            const sandbox::wild::WildCountry& wc = sandbox::wild::wildCountry(*world.world);
            if (const sandbox::wild::Poi* p = wc.find(sandbox::wild::PoiKind(opt.poi))) {
                const glm::vec2 front(std::sin(p->yaw), std::cos(p->yaw));
                if (opt.poi == 0 && opt.poiDistance < 0.0f) {
                    // At the store's counter, facing it.
                    const glm::vec3 c = wc.storeCounter();
                    at = glm::vec2(c.x, c.z) + front * 1.2f;
                } else {
                    at = p->position + front * opt.poiDistance;
                }
                yawDeg = glm::degrees(std::atan2(-front.x, front.y)); // look back at it
                char where[240];
                std::snprintf(where, sizeof where, "Starting by %s (at %.0f %.0f, facing %.0f degrees, ground %.1f m)",
                              p->name.c_str(), double(p->position.x), double(p->position.y), double(glm::degrees(p->yaw)),
                              double(world.world->groundHeight(p->position)));
                redline::log::info(where);
            }
        }
        float castFrom = 1500.0f;
        if (opt.poi == 0 && opt.poiDistance < 0.0f)
            castFrom = sandbox::wild::wildCountry(*world.world).storeCounter().y + 1.5f; // under the store's roof
        if (interiorCast > 0.0f)
            castFrom = interiorCast; // under the floor above
        if (opt.playerFrom > 0.0f)
            castFrom = opt.playerFrom; // under a roof: inside a building, on the Ledge
        if (opt.swim)
            sim.putPlayerInWater(at.x, at.y, glm::radians(180.0f - yawDeg));
        else
            sim.dropPlayerAt(at.x, at.y, glm::radians(180.0f - yawDeg), castFrom);
        // (--view turns the camera from there: its yaw is added to the way the player faces.)
        follow.yaw = yawDeg + (opt.hasView ? opt.view[0] : 0.0f);
        follow.pitch = opt.hasView ? opt.view[1] : -8.0f;
        follow.snapTo(sim.player().focus());
    }
    // Summer S10: --hydrants R opens the street's hydrants round Teo (screenshots).
    if (opt.hydrants > 0.0f) {
        const int n = sim.openHydrants().openNear(sim.player().feet(), opt.hydrants, sim.body().clock(), 6.0f);
        redline::log::info("Hydrants opened: " + std::to_string(n));
        for (const sandbox::city::OpenHydrant& h : sim.openHydrants().open())
            redline::log::info("  hydrant at " + std::to_string(int(h.at.x)) + " " + std::to_string(int(h.at.z)) + (h.sprayCap ? " (spray cap)" : ""));
    }
    sim.boatTrafficEnabled = opt.boatTraffic;
    sim.bikeDocksEnabled = opt.bikeDocks;
    if (!opt.aircraft.empty()) {
        // An aircraft parked (or flying), and the player in it if asked.
        const int model = sandbox::aircraft::findAircraft(opt.aircraft);
        sandbox::aircraft::Aircraft* a = nullptr;
        const glm::vec3 me = sim.player().feet();
        const float yaw = std::atan2(std::sin(sim.player().yaw()), std::cos(sim.player().yaw()));
        if (model < 0 || !sandbox::aircraft::aircraftAvailable(model)) {
            redline::log::warn("No aircraft " + opt.aircraft + " (or its pack isn't here)");
        } else if (opt.aircraftFly.y > 0.0f) {
            const glm::vec3 at = opt.aircraftAtSet ? glm::vec3(opt.aircraftAt.x, opt.aircraftFly.x, opt.aircraftAt.y) : me + glm::vec3(0.0f, opt.aircraftFly.x, 0.0f);
            a = sim.aircraft().spawnFlying(model, at, opt.aircraftAtSet ? glm::radians(opt.aircraftAt.z) : yaw, opt.aircraftFly.y);
            if (a)
                sim.putPlayerInCockpit(*a);
        } else {
            const glm::vec2 at = opt.aircraftAtSet ? glm::vec2(opt.aircraftAt.x, opt.aircraftAt.y)
                                                   : glm::vec2(me.x, me.z) + glm::vec2(std::sin(yaw), std::cos(yaw)) * 60.0f;
            a = sim.parkAircraft(model, at, opt.aircraftAtSet ? glm::radians(opt.aircraftAt.z) : yaw);
        }
        if (a) {
            aircraftView.prefetch(a->model); // (placed at the start: its whole model, cabin and all, from the first frame)
            if (opt.flightThrottle >= 0.0f) {
                a->state.throttleLever = std::clamp(opt.flightThrottle, 0.0f, 1.0f);
                a->state.n1.fill(a->state.throttleLever);
            }
            if (opt.flightFlaps >= 0) {
                a->state.flapLever = opt.flightFlaps;
                const auto& det = sim.aircraft().design(*a).flight->detents;
                a->state.flapDegrees = float(det[size_t(std::clamp(opt.flightFlaps, 0, int(det.size()) - 1))].degrees);
                a->state.slats = opt.flightFlaps > 0 ? 1.0f : 0.0f;
            }
            if (!opt.aircraftSeat.empty())
                sim.seatPlayerInAircraft(*a, opt.aircraftSeat);
            else if (opt.aircraftStandSet)
                sim.standPlayerInAircraft(*a, opt.aircraftStand, 0.0f);
            if (opt.aircraftPilot) {
                if (sim.playerAircraft() == a) // (--aircraft-fly sat him at the controls: the lounge instead)
                    sim.seatPlayerInAircraft(*a, sim.aircraft().info(*a) && sim.aircraft().info(*a)->point("seat_first") ? std::string("seat_first") : sim.aircraft().passengerSeat(*a));
                a->piloted = false;
                sim.askPilot(*a);
            }
            redline::log::info("Aircraft: " + sim.aircraft().design(*a).name + " at " + std::to_string(int(a->position.x)) + " " +
                               std::to_string(int(a->position.y)) + " " + std::to_string(int(a->position.z)));
        }
    }
    if (opt.bike) {
        int model = int(sandbox::bikes::BikeModel::DivvyUp);
        const auto& cat = sandbox::bikes::bikeCatalogue();
        if (!opt.bikeModel.empty()) {
            char* end = nullptr;
            const long n = std::strtol(opt.bikeModel.c_str(), &end, 10);
            if (end && *end == 0 && n >= 0 && n < long(cat.size()))
                model = int(n);
            else {
                auto lower = [](std::string t) {
                    for (char& c : t)
                        c = char(std::tolower(static_cast<unsigned char>(c)));
                    return t;
                };
                for (size_t k = 0; k < cat.size(); ++k)
                    if ((lower(sandbox::bikes::displayName(cat[k])) + " " + lower(cat[k].style)).find(lower(opt.bikeModel)) != std::string::npos) {
                        model = int(k);
                        break;
                    }
            }
        }
        if (sandbox::bikes::Bike* b = sim.bikeNearPlayer(model)) {
            sim.putPlayerOnBike(*b);
            flying = false;
        }
    }
    if (opt.boat) {
        int model = int(sandbox::water::BoatModel::BigShoulders25);
        if (!opt.boatModel.empty()) {
            const auto& cat = sandbox::water::boatCatalogue();
            char* end = nullptr;
            const long n = std::strtol(opt.boatModel.c_str(), &end, 10);
            if (end && *end == 0 && n >= 0 && n < long(cat.size()))
                model = int(n);
            else {
                auto lower = [](std::string t) {
                    for (char& c : t)
                        c = char(std::tolower(static_cast<unsigned char>(c)));
                    return t;
                };
                for (size_t k = 0; k < cat.size(); ++k)
                    if ((lower(cat[k].name) + " " + lower(cat[k].style)).find(lower(opt.boatModel)) != std::string::npos) {
                        model = int(k);
                        break;
                    }
            }
        }
        if (sandbox::water::Boat* b = sim.boatOffPier(model)) {
            sim.putPlayerInBoat(*b);
            flying = false;
            // Rounds straight down through the cockpit, spread along it.
            const sandbox::water::HullModel& hull = sandbox::water::boatHull(model);
            for (int k = 0; k < opt.boatHoles; ++k) {
                const float t = 0.2f + 0.6f * (float(k) + 0.5f) / float(opt.boatHoles);
                const sandbox::water::HullModel::Station st = hull.station(t);
                const glm::vec3 local((k % 2 ? 0.3f : -0.3f) * st.chine, st.sheerY + 0.01f, st.z);
                sim.boats().shoot(*b, b->current.position + b->current.rotation * local,
                                  b->current.rotation * glm::normalize(glm::vec3(0.05f, -1.0f, 0.1f)),
                                  sandbox::water::BoatRound::Rifle, sim.water());
            }
        } else {
            redline::log::warn("--boat: this map has no marina (no Navel Pier)");
        }
    }
    if (opt.occupiedCar >= 0) {
        // A car at the kerb with people sitting in it (a look at the people in the traffic).
        float yaw = 0.0f;
        const glm::vec3 at = roadStartNear(*world.world, sim.player().feet(), yaw);
        const int model = std::clamp(opt.occupiedCar, 0, int(sim.carModels().size()) - 1);
        if (sandbox::Car* c = sim.cars().spawn(model, 7u, at, yaw)) {
            c->someoneIn = true;
            c->keep = true;
            if (opt.carDirt >= 0.0f)
                c->dirt = opt.carDirt;
            if (opt.carAge >= 0)
                c->age = opt.carAge;
            if (opt.doorsOpen > 0.0f)
                for (int k = 0; k < 4; ++k) {
                    c->openDoor(k, 1e9f);
                    c->door[size_t(k)] = opt.doorsOpen;
                    c->doorTarget[size_t(k)] = opt.doorsOpen;
                }
            redline::log::info("--occupied-car: model " + std::to_string(model) + " at " + std::to_string(at.x) + " " +
                               std::to_string(at.y) + " " + std::to_string(at.z) + " yaw " + std::to_string(yaw));
        }
    }
    if (opt.drive >= 0) {
        float yaw = 0.0f;
        const glm::vec3 at = roadStartNear(*world.world, sim.player().feet(), yaw);
        int model = std::clamp(opt.drive, 0, int(sim.carModels().size()) - 1);
        if (const int partner = sandbox::drawbarPartner(model); partner >= 0) { // the airport's tug with its power cart
            const bool isCart = sandbox::carCatalogue()[size_t(model)].physics.trailer;
            if (isCart)
                model = partner;
            sim.spawnPlayerInRig(model, isCart ? opt.drive : partner, at, yaw);
        } else if (sim.carModels()[size_t(model)].tractor)
            sim.spawnPlayerInRig(model, semiTrailerModel(opt.semi), at, yaw);
        else
            sim.spawnPlayerInCar(model, at, yaw);
        if (opt.engineOn)
            for (const auto& c : sim.cars().cars())
                if (c->model == model) {
                    c->controls.setRunning(true);
                    c->controls.command(sandbox::vehicles::Command::LightsCycle); // (auto -> off -> on: lit at once)
                    c->controls.command(sandbox::vehicles::Command::LightsCycle);
                }
        flying = opt.hasCamera && opt.showroom; // (a car show with --camera: the camera stays where it was put)
        redline::log::info("Driving model " + std::to_string(model) + " from " + std::to_string(at.x) + " " + std::to_string(at.y) + " " +
                           std::to_string(at.z) + ", heading " + std::to_string(glm::degrees(yaw)) + " deg");
    }
    std::unique_ptr<sandbox::furniture::FurnitureRoom> furnitureRoom;
    if (opt.placeRoom >= 0 && opt.placeRoom < sandbox::kPlaceCount) {
        if (!opt.furnish.empty())
            places->showPieces(opt.placeRoom, opt.furnish);
        glm::vec4 stand(0.0f);
        if (!opt.furnishFile.empty())
            stand = places->showLayout(opt.placeRoom, opt.furnishFile);
        if (opt.sitOn >= 0)
            places->showSeated(sim, opt.placeRoom, opt.sitOn);
        const redline::Bounds* best = nullptr;
        for (const redline::Bounds& r : places->places()[size_t(opt.placeRoom)].design.rooms) {
            const auto floor = [](const redline::Bounds& b) { return (b.max.x - b.min.x) * (b.max.z - b.min.z); };
            if (!best || floor(r) > floor(*best))
                best = &r;
        }
        if (opt.visit && !opt.furnishFile.empty()) {
            sim.spawnPlayer(glm::vec3(stand) + glm::vec3(0.0f, 0.05f, 0.0f), stand.w);
        } else if (best) {
            flying = true;
            glm::vec3 lo = best->min, hi = best->max;
            if (!opt.furnish.empty()) // look into the room they were put in
                places->shownRoom(opt.placeRoom, lo, hi);
            if (!opt.hasCamera) {
                camera.position = {lo.x + 0.5f, lo.y + 1.6f, lo.z + 0.5f};
                camera.lookAt({hi.x, lo.y + 0.7f, hi.z});
                if (!opt.furnish.empty()) {
                    camera.position = {hi.x - 0.25f, lo.y + 1.65f, (lo.z + hi.z) * 0.5f};
                    camera.lookAt({lo.x, lo.y + 0.45f, (lo.z + hi.z) * 0.5f});
                }
            }
        }
    }
    std::unique_ptr<sandbox::furniture::FurnitureShoot> furnitureShoot;
    const glm::vec3 furnitureAt = sim.player().feet() + glm::vec3(0.0f, 420.0f, 0.0f);
    sandbox::furniture::FurnitureBench furnitureBench;
    constexpr long kShootStart = 30; // let the city below settle first
    if (!opt.furnitureShoot.empty()) {
        furnitureShoot = std::make_unique<sandbox::furniture::FurnitureShoot>(
            furnitureStream, opt.furnitureRoom.empty() ? std::string("all") : opt.furnitureRoom, opt.furnitureShoot);
        flying = true;
    } else if (!opt.furnitureRoom.empty()) {
        furnitureRoom = std::make_unique<sandbox::furniture::FurnitureRoom>(
            furnitureStream, renderer, opt.furnitureRoom, opt.furnitureCopies, furnitureAt);
        flying = true;
        if (!opt.hasCamera)
            furnitureRoom->frame(opt.furnitureView[0], opt.furnitureView[1], opt.furnitureView[2], camera.position, camera.yaw,
                                 camera.pitch);
    }

    uint32_t walkInCar = 0; // --walk-in: the show vehicle Teo steps into once its cabin is made
    if (opt.vehicleShowroom) {
        const int n = vehicleShowroom.open(sim);
        glm::vec3 at = vehicleShowroom.entrance();
        float yaw = vehicleShowroom.entranceYaw();
        if (!opt.vehicleShowroomRow.empty() && !vehicleShowroom.rowSpot(opt.vehicleShowroomRow, at, yaw))
            redline::log::warn("--vehicle-showroom: no row called '" + opt.vehicleShowroomRow + "'");
        sim.spawnPlayer(at, yaw);
        faceCameraBehindPlayer();
        vehicleShowroom.fill(sim, at, sandbox::showroom::VehicleShowroom::kNear); // a still: all there in the first frame
        const glm::vec3 o = vehicleShowroom.origin(), size = vehicleShowroom.layout().size;
        std::printf("[redline] vehicle showroom: %d vehicles in %zu rows, hall %.0f x %.0f x %.0f m at %.0f %.0f %.0f\n", n,
                    vehicleShowroom.layout().rows.size(), double(size.x), double(size.y), double(size.z), double(o.x), double(o.y), double(o.z));
    }
    if (opt.showroom) {
        // Every model in a row along the kerb, nose to tail.
        float yaw = 0.0f;
        const glm::vec3 start = roadStartNear(*world.world, sim.player().feet(), yaw);
        const sandbox::World& w = *world.world;
        const float kerb = start.z - w.settings().laneWidth * 0.5f + w.roadWidth() * 0.5f - 1.25f;
        float x = start.x - 22.0f;
        sim.physics().optimizeBroadPhase();
        if (opt.oneOffRow) {
            sim.cars().parkedCars = false;
            // (Not with --drive: the player's car was spawned above, and clearing would leave the player
            // holding a deleted car.)
            if (opt.drive < 0)
                sim.cars().clear();
        }
        int showOnly = opt.showOnly;
        for (size_t m = 0; m < sandbox::carCatalogue().size() && !opt.showSlug.empty(); ++m)
            if (sandbox::carCatalogue()[m].slug == opt.showSlug)
                showOnly = int(m);
        for (size_t m = 0; m < sim.carModels().size(); ++m) {
            const sandbox::CarDesign& d = sandbox::carCatalogue()[m];
            // (One model asked for by number shows whatever it is: an old drawn truck too, for side-by-sides.)
            if (showOnly < 0 && (opt.newSetRow ? !d.piecePack : d.oneOff != opt.oneOffRow))
                continue;
            if (showOnly >= 0 && int(m) != showOnly)
                continue;
            if (opt.oneOffRow) {
                // A car show: backed up to the kerb at an angle, noses to the street.
                const float z = kerb - 1.7f;
                const redline::physics::RayHit hit = sim.physics().castRay({x, 3.0f, z}, {x, -1.0f, z});
                const float zAt = showOnly >= 0 ? kerb - 5.0f : z; // a lone car stands out in the road
                const redline::physics::RayHit hitAt = sim.physics().castRay({x, 3.0f, zAt}, {x, -1.0f, zAt});
                const glm::vec3 showAt(x, hitAt.hit ? hitAt.point.y + 0.03f : 0.05f, zAt);
                sandbox::Car* shown = nullptr;
                // (A lone caravan stands hitched behind its pickup, a cart behind its tug, as they're met.)
                if (const int tower = showOnly >= 0 && d.physics.trailer ? sandbox::drawbarPartner(int(m)) : -1; tower >= 0) {
                    const sandbox::CarModelData& tm = sim.carModels()[size_t(tower)];
                    const glm::vec3 behind = glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f)) *
                                             glm::vec3(0.0f, 0.0f, sandbox::towPoint(tm, sim.carModels()[m]).z - sim.carModels()[m].coupling.z);
                    if (sandbox::Car* t = sim.cars().spawnRig(tower, int(m), uint32_t(std::max(opt.showPaint, 0)), showAt - behind, yaw)) {
                        t->keep = true;
                        shown = sim.cars().coupledTo(*t);
                    }
                } else {
                    shown = sim.cars().spawn(int(m), uint32_t(std::max(opt.showPaint, 0)), showAt, yaw + (showOnly >= 0 ? 0.0f : 0.95f));
                }
                if (sandbox::Car* car = shown) {
                    car->keep = true;
                    if (opt.doorsOpen > 0.0f)
                        for (int k = 0; k < 4; ++k) {
                            car->openDoor(k, 1e9f);
                            car->door[size_t(k)] = opt.doorsOpen;
                            car->doorTarget[size_t(k)] = opt.doorsOpen;
                        }
                    if (opt.showShot)
                        sim.cars().bulletHit(*car, glm::vec3(0.0f, 0.45f, -sim.carModels()[m].halfExtents.z));
                    std::printf("car show: model %zu, %s %s at %.1f %.1f\n", m, d.make.c_str(), d.model.c_str(), double(x), double(zAt));
                    car->headlights = opt.showLights;
                    if (opt.showLights) {
                        // Parked with the lamp switch on, so they stay lit (and pop-up lamps stand up).
                        for (int k = 0; k < 3 && car->controls.lightMode() != sandbox::vehicles::LightMode::On; ++k)
                            car->controls.command(sandbox::vehicles::Command::LightsCycle); // (Auto -> On -> Off -> Auto)
                    }
                    if (opt.carDirt >= 0.0f)
                        car->dirt = opt.carDirt;
                    if (opt.carAge >= 0)
                        car->age = opt.carAge;
                    if (opt.showColour.r >= 0.0f)
                        car->paint.linear = glm::pow(glm::clamp(opt.showColour, 0.0f, 1.0f), glm::vec3(2.2f));
                    if (const auto& plan = sim.carModels()[m].walk; plan && showOnly >= 0 && opt.walkInZ > -999.0f) {
                        // Stood inside it, its door open (vehicles/WalkIn.h).
                        if (!plan->opening)
                            car->openDoor(plan->door & 3, 1e6f);
                        // He waits at its door until its cabin is made (a worker, ~0.1 s), then steps in (below).
                        sim.spawnPlayer(car->current.position + car->current.rotation * plan->outside, 0.0f, false);
                        walkInCar = car->id;
                    }
                } else {
                    std::printf("car show: model %zu, %s %s found no room\n", m, d.make.c_str(), d.model.c_str());
                }
                x += 4.3f;
                continue;
            }
            x += d.length * 0.5f + 0.9f;
            const redline::physics::RayHit hit =
                sim.physics().castRay({x, 3.0f, kerb}, {x, -1.0f, kerb});
            sim.cars().spawn(int(m), uint32_t(m * 3 + 1), {x, hit.hit ? hit.point.y + 0.03f : 0.05f, kerb}, yaw);
            x += d.length * 0.5f;
        }
        if (!opt.hasCamera && opt.drive < 0 && opt.walkInZ < -999.0f) {
            // Stand in the road ahead of the row, looking back along it.
            flying = true;
            camera.position = {x + 4.5f, 1.45f, kerb - 3.6f};
            camera.yaw = -112.0f;
            camera.pitch = -5.0f;
        }
        redline::log::info("Showroom: " + std::to_string(sim.carModels().size()) + " cars along the kerb from x=" +
                           std::to_string(start.x - 22.0f) + " to " + std::to_string(x) + ", z=" + std::to_string(kerb));
    }

    // Crash test scene: a concrete barrier across the street, and cars lined up to hit it, each other, and the road.
    struct CrashRun {
        sandbox::Car* car = nullptr;
        glm::vec3 velocity{0.0f}, spin{0.0f};
    };
    std::vector<CrashRun> crashRuns;
    std::unique_ptr<redline::Mesh> barrierMesh;
    glm::vec3 barrierAt{0.0f};
    if (opt.crashDemo >= 0) {
        float yaw = 0.0f;
        const glm::vec3 start = roadStartNear(*world.world, sim.player().feet(), yaw);
        const sandbox::World& w = *world.world;
        const float lane = start.z - w.settings().laneWidth * 0.5f;
        sim.physics().optimizeBroadPhase();
        auto ground = [&](float x, float z) {
            const redline::physics::RayHit hit = sim.physics().castRay({x, 3.0f, z}, {x, -1.0f, z});
            return hit.hit ? hit.point.y : 0.0f;
        };
        // A jersey barrier: 3.6 m of concrete across the lane.
        barrierAt = {start.x + 34.0f, ground(start.x + 34.0f, lane), lane};
        {
            JPH::RefConst<JPH::Shape> box = new JPH::BoxShape(JPH::Vec3(0.35f, 0.55f, 1.8f));
            sim.physics().addStatic(box.GetPtr(), barrierAt + glm::vec3(0.0f, 0.55f, 0.0f));
            redline::MeshBuilder mb;
            mb.box({-0.35f, 0.0f, -1.8f}, {0.35f, 1.1f, 1.8f}, {0.62f, 0.61f, 0.58f}, redline::Material::Concrete);
            mb.box({-0.36f, 0.62f, -1.81f}, {0.36f, 0.7f, 1.81f}, {0.85f, 0.62f, 0.1f}, redline::Material::Plain);
            barrierMesh = std::make_unique<redline::Mesh>(mb.data());
        }
        auto add = [&](int model, uint32_t paint, float x, float z, float carYaw, glm::vec3 v, glm::vec3 spin = glm::vec3(0.0f)) {
            sandbox::Car* c = sim.cars().spawn(model, paint, {x, ground(x, z) + 0.03f, z}, carYaw);
            if (c) {
                c->aiDriving = true; // rolling, no handbrake
                c->traffic = true;   // never tidied away
                crashRuns.push_back({c, v, spin});
            }
        };
        const float east = 1.5707963f, west = -1.5707963f;
        // Into the barrier at 80 km/h.
        add(0, 4, barrierAt.x - 18.0f, lane, east, {80.0f / 3.6f, 0, 0});
        // Offset head-on, 55 km/h each, in the other lane.
        const float other = start.z + w.settings().laneWidth * 0.5f;
        add(3, 7, start.x + 2.0f, other + 0.4f, east, {55.0f / 3.6f, 0, 0});
        add(6, 2, start.x + 28.0f, other - 0.4f, west, {-55.0f / 3.6f, 0, 0});
        // A rollover: launched sideways off a ramp that isn't there.
        add(1, 9, start.x - 22.0f, lane, east, {14.0f, 5.5f, 0.0f}, {7.5f, 0.0f, 0.0f});
        if (opt.crashClose && !opt.hasCamera) {
            // Close in on the barrier hit, from the kerb side and a little ahead of the car's nose: the dent, the
            // scraped paint, the steam and the pieces at a few metres (the coordinator's round 3 ask).
            flying = true;
            // (The car comes from -x into the barrier's west face; -z is the kerb side, clear of the other lane.)
            const glm::vec3 hit = barrierAt + glm::vec3(-0.4f, 0.0f, 0.0f);
            camera.position = hit + glm::vec3(0.9f, 1.4f, -4.3f);
            const glm::vec3 look = hit + glm::vec3(-1.1f, 0.5f, 0.0f) - camera.position;
            camera.yaw = glm::degrees(std::atan2(look.x, -look.z)); // (forward = (sin yaw, -cos yaw))
            camera.pitch = glm::degrees(std::atan2(look.y, glm::length(glm::vec2(look.x, look.z))));
        } else if (!opt.hasCamera) {
            flying = true;
            camera.position = {start.x + 12.0f, 3.2f, start.z - 13.0f};
            camera.yaw = 75.0f;
            camera.pitch = -9.0f;
        }
        redline::log::info("Crash demo: barrier at x=" + std::to_string(barrierAt.x) + " z=" + std::to_string(barrierAt.z) +
                           ", street from x=" + std::to_string(start.x) + "; impacts from frame " + std::to_string(opt.crashDemo));
    }

    glm::vec3 lineupStart{0.0f};
    float lineupYaw = 0.0f;
    const float lineupSpacing = 0.85f;
    if (!opt.lineup.empty()) {
        // A row of people 5 m ahead of the player, facing back toward the start.
        const float py = sim.player().yaw();
        const glm::vec3 fwd(std::sin(py), 0.0f, std::cos(py)), right(-fwd.z, 0.0f, fwd.x);
        const float half = 0.5f * lineupSpacing * float(opt.lineup.size() - 1);
        glm::vec3 c = sim.player().feet() + fwd * 5.0f;
        const redline::physics::RayHit hit = sim.physics().castRay(c + glm::vec3(0, 3, 0), c - glm::vec3(0, 3, 0));
        if (hit.hit) c.y = hit.point.y;
        // Facing -fwd: the rig faces +Z, so turn it by py + 180 degrees; its +X (left) then points along -right.
        lineupYaw = py + glm::radians(180.0f);
        lineupStart = c - right * half;
        if (!opt.hasCamera) {
            flying = true;
            const glm::vec3 eye = c - fwd * opt.lineupDistance + glm::vec3(0.0f, opt.lineupHeight, 0.0f);
            const glm::vec3 d = c + glm::vec3(0.0f, opt.lineupDistance < 2.0f ? 1.6f : 1.0f, 0.0f) - eye;
            camera.position = eye;
            camera.yaw = glm::degrees(std::atan2(d.x, -d.z));
            camera.pitch = glm::degrees(std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))));
        }
    }

    // Load what's around the camera before the first frame (only at startup
    // and when teleporting; moving around never waits).
    loading.stage("The streets around you", 0.82f);
    streamer.whilePreloading = [&loading](float ready) { loading.during(ready, 0.99f); };
    streamer.preload(flying ? camera.position : sim.player().focus(), 500.0f);
    streamer.whilePreloading = nullptr; // later preloads (teleports, saves) are short and mid-game
    loading.stage("Ready", 1.0f);
    loading.finish();

    redline::log::info("Click in the window to look around. WASD to move, Shift to sprint, Space to jump, R to ragdoll, "
                       "V for the fly camera, Esc to release the mouse. Hunting: E to skin and trade, hold C for the hunter's eye.");

    // Loading's own timers end here, so the first game frame's hitch line lists that frame's work only.
    redline::profile::discardFrame();
    double lastTime = window.time();
    double fpsTimer = 0.0;
    int fpsFrames = 0;
    long frame = 0;
    bool jumpNow = false; // the time car went on the last frame: swap the year before this one
    size_t nextTown = 1;
    size_t nextRoute = 0;
    float waveClock = 0.0f; // seconds, for the waves
    float aimFocus = 10.0f; // depth of field while aiming: the focus distance, eased
    float worstFrameMs = 0.0f;
    sandbox::Bench benchReport;
    glm::vec3 liveCamera{0.0f}, liveForward{0.0f, 0.0f, -1.0f}; // this frame's view, for the live stats
    if (!opt.benchPath.empty())
        benchReport.start(opt.benchPath, opt.benchLabel.empty() ? std::string("unnamed scene") : opt.benchLabel);
    long slowFrames = 0;
    std::vector<const redline::Mesh*> drawList;
    std::vector<redline::MeshInstance> instances;
    bool wasTitle = false;
    size_t shotsHeard = 0;      // gunshots already captioned
    double lastShotTime = -1.0;
    for (const auto& [key, value] : opt.storyFlags)
        story.set(key, value);
    if (!opt.menu.empty()) {
        // Screenshots of the front end.
        frontEnd.debugShow(opt.menu, opt.settingsTab, opt.menuRow, opt.menuTime);
        if (opt.titleAt >= 0.0f)
            frontEnd.titleScene().seek(opt.titleAt);
    }

    // Frames slower than this are logged with their CPU breakdown and any
    // first-use work (REDLINE_HITCH_MS overrides; 50 ms = a frame at 20 FPS,
    // which anyone notices at 60).
    const float hitchMs = std::getenv("REDLINE_HITCH_MS") ? float(std::atof(std::getenv("REDLINE_HITCH_MS")))
                                                         : (testRun ? 1e9f : 50.0f);
    // REDLINE_HITCH_SECTIONS=N lists N sections per hitch (default 6), for tracing one.
    const int hitchSections = std::getenv("REDLINE_HITCH_SECTIONS") ? std::max(1, std::atoi(std::getenv("REDLINE_HITCH_SECTIONS"))) : 6;
    redline::UploadCounters secondUploads; // for live stats, summed over each second
    while (window.isOpen()) {
        if (handlingWatch.changed(window.time()))
            reloadHandlingNow();
        if (populationWatch.changed(window.time()))
            reloadPopulationNow();
        // Reflex: wait here (not after the frame is built) until the best moment to
        // read input, so the frame reaches the screen with the least lag.
        renderer.beginFrame();
        redline::profile::beginFrame();
        const double now = window.time();
        const float rawDt = float(now - lastTime);
        // Test runs (--frames) step exactly 1/60 s per frame, so they play
        // out the same however fast the machine is.
        const float dt = opt.frames >= 0 ? sandbox::Simulation::kStep : std::min(rawDt, 0.1f);
        const bool warming = frame < opt.warmup;
        lastTime = now;
        benchReport.frameTime(rawDt * 1000.0f, opt.benchFlythrough ? (bench.running && bench.time > 1.0f) : frame > std::max(2L, opt.warmup + 2));
        if (opt.benchFlythrough && frame == std::max(3L, opt.warmup)) {
            // --bench-flythrough: the dev menu's 40-second fly-through, then quit with the report.
            bench = Benchmark{};
            bench.running = true;
            benchPath.restart();
            flying = true;
        }
        // Meshes put on the GPU during the frame just measured (first-use work).
        const redline::UploadCounters frameUploads = redline::takeUploadCounters();
        secondUploads.meshes += frameUploads.meshes;
        secondUploads.bytes += frameUploads.bytes;
        benchReport.uploads(frameUploads.meshes, frameUploads.bytes);
        benchReport.streaming(streamer.holesNow(), streamer.lastUploadMs());
        // (From the first frame on: the game's first frames are where start-up work lands; frame N here is the one
        // drawn before this pass of the loop.)
        const bool liveHitch = frame >= 1 && rawDt > hitchMs * 0.001f;
        const bool benchHitch = benchReport.isHitch(rawDt * 1000.0f);
        if (liveHitch || benchHitch) {
            // A hitch: say what the frame was spent on (log + live stats +
            // benchmark report), so a stutter on a real PC can be traced to its cause.
            std::string cause;
            int listed = 0;
            for (const redline::profile::Section& s : redline::profile::lastFrame()) {
                if (s.ms < 2.0f || listed == hitchSections)
                    break;
                cause += std::string(listed++ ? ", " : "") + s.name + " " + std::to_string(int(s.ms + 0.5f));
            }
            if (frameUploads.meshes > 0) {
                char up[96];
                std::snprintf(up, sizeof up, "%s%u new meshes (%.1f MB)", cause.empty() ? "" : "; ", frameUploads.meshes,
                              double(frameUploads.bytes) / (1024.0 * 1024.0));
                cause += up;
            }
            if (cause.empty())
                cause = "no CPU section over 2 ms (GPU, driver or the OS)";
            if (benchHitch)
                benchReport.hitch(rawDt * 1000.0f, cause);
            if (liveHitch) {
                const std::string what = "hitch " + std::to_string(int(rawDt * 1000.0f)) + " ms" +
                                         (frame <= 3 ? " (game frame " + std::to_string(frame - 1) + ")" : std::string()) + ": " + cause;
                redline::log::info(what.c_str());
                liveStats.mark(now, what);
            }
        }
        // A frame that waited 80 ms or more on the graphics card: the card's own pass times for the next few frames (the
        // timestamps come back a few frames late) and the video memory then, to tell a heavy pass from Windows paging
        // (12-31 on vvslov's PC: 85-355 ms "gpu wait" frames in the sports room, its card at 6,861 of 7,123 MB).
        {
            static int gpuLinesLeft = 0;
            float waited = 0.0f;
            for (const redline::profile::Section& s : redline::profile::lastFrame())
                if (!std::strcmp(s.name, "gpu wait"))
                    waited = s.ms;
            if (liveHitch && waited >= 80.0f)
                gpuLinesLeft = 4;
            if (gpuLinesLeft > 0) {
                --gpuLinesLeft;
                const redline::RenderStats& rs = renderer.stats();
                std::vector<redline::RenderStats::GpuPass> passes = rs.gpuPasses;
                std::sort(passes.begin(), passes.end(), [](const auto& a, const auto& b) { return a.ms > b.ms; });
                char line[512];
                int n = std::snprintf(line, sizeof line, "  gpu: %.1f ms on the card (", double(rs.gpuFrameMs));
                for (size_t k = 0; k < passes.size() && k < 6 && n > 0 && n < int(sizeof line) - 120; ++k)
                    n += std::snprintf(line + n, sizeof line - size_t(n), "%s%s %.1f", k ? ", " : "", passes[k].name, double(passes[k].ms));
                if (n > 0 && n < int(sizeof line) - 110)
                    std::snprintf(line + n, sizeof line - size_t(n), "); video memory %.0f of %.0f MB, %.0f in system RAM; frame %ld waited %.0f ms",
                                  double(rs.gpuMemoryMB), double(rs.gpuBudgetMB), double(rs.gpuSystemMemoryMB), long(frame - 1), double(waited));
                redline::log::info(line);
            }
        }
        if (frame > 2) {
            worstFrameMs = std::max(worstFrameMs, rawDt * 1000.0f);
            if (rawDt > 1.0f / 30.0f) ++slowFrames;
        }

        // --- Menus (they take the input while open; Esc opens the pause menu, ` the dev menu) ---
        frontEnd.update(rawDt > 0.0f ? std::min(rawDt, 0.1f) : dt);
        // Noise-cancelling headphones on: the world (and the car radio) pulled down under them.
        if (audio && gearSys.hush() > 0.0f) {
            using redline::audio::Bus;
            const float k = 1.0f - gearSys.hush();
            audio->busVolume[int(Bus::Effects)] = audio->busVolume[int(Bus::Effects)].load() * k;
            audio->busVolume[int(Bus::Radio)] = audio->busVolume[int(Bus::Radio)].load() * k;
        }
        if (frontEnd.quitRequested())
            window.close();
        if (frontEnd.takeDisplayChanged()) {
            window.setWindowMode(redline::WindowMode(settings.windowMode), settings.width, settings.height);
            appliedDisplay = true;
        }
        if (frontEnd.takeSettingsChanged())
            applySettings();
        const bool titleShot = frontEnd.showsTitle();
        if (titleShot) {
            // The title backdrop: the live world filmed as a montage that cuts all
            // over Kaskaw. Its streaming request list (redline/StreamRequests.h)
            // loads each place before its cut: no waiting at the cuts.
            sandbox::ui::TitleScene& title = frontEnd.titleScene();
            if (titleList.scene != &title) {
                titleList.scene = &title;
                titleList.sequence = title.sequence();
                redline::srl::derive(titleList.sequence, streamer);
                titleList.player.start(&titleList.sequence);
                char msg[200];
                std::snprintf(msg, sizeof msg, "Title montage: %zu shots over %.0f s, %zu chunk layers, longest cut %.1f km",
                              titleList.sequence.shots.size(), double(titleList.sequence.length()), titleList.sequence.distinctLayers(),
                              double(titleList.sequence.longestCut() / 1000.0f));
                redline::log::info(msg);
                if (!opt.srlOut.empty()) {
                    if (redline::srl::saveFile(opt.srlOut, titleList.sequence))
                        redline::log::info("Title montage's streaming request list written to " + opt.srlOut);
                    else
                        redline::log::warn("Couldn't write " + opt.srlOut);
                }
            }
            if (title.wrapped())
                titleList.player.start(&titleList.sequence);
            if (!titleList.saved)
                titleList.saved = true, titleList.fov = camera.fovY;
            camera.position = title.position();
            camera.lookAt(title.target());
            if (title.fovY() > 0.0f)
                camera.fovY = title.fovY();
            streamer.groundLevel = title.groundLevel();
            titleList.player.update(streamer, title.clock());
            // A card whose place still isn't in waits a moment (up to 3 s).
            title.setHold(titleList.player.hold(streamer, title.clock(), float(dt)));
            // The very first shot (the game just started): load it before showing anything.
            if (!titleList.firstReady) {
                titleList.firstReady = true;
                streamer.preload(camera.position, 450.0f);
            }
        } else if (wasTitle) {
            titleList.player.stop(streamer);
            if (titleList.saved)
                camera.fovY = titleList.fov, titleList.saved = false;
            streamer.groundLevel = 0.0f;
            streamer.preload(flying ? camera.position : sim.player().focus(), 400.0f);
            faceCameraBehindPlayer();
        }
        wasTitle = titleShot;
        // Dev menu tests and the benchmark.
        if (frame == opt.fightDemoAt && opt.fightDemo > 0) {
            using W = sandbox::combat::WeaponId;
            bool ok = true;
            switch (opt.fightDemo) {
            case 1: ok = sim.startStreetFight(); break;
            case 2: ok = sim.startBrawl(6) > 0; break;
            case 3: ok = sim.pickFight(0); break;
            case 4: ok = sim.pickFight(uint8_t(W::Knife)); break;
            case 5: ok = sim.pickFight(uint8_t(W::Bat)); break;
            case 6: ok = sim.pickFight(uint8_t(W::Pistol)); break;
            default: break;
            }
            redline::log::info(std::string("Fight demo ") + std::to_string(opt.fightDemo) + (ok ? " started" : " found nobody"));
        }
        if (opt.workAll >= 0.0f)
            for (const auto& c : sim.cars().cars()) {
                c->work.fill(opt.workAll);
                c->workTarget.fill(opt.workAll);
            }
        if (walkInCar && sim.walkIn().hasCabin(walkInCar)) {
            if (const sandbox::Car* car = sim.cars().byId(walkInCar)) {
                const sandbox::WalkInPlan& plan = *sim.carModels()[size_t(car->model)].walk;
                float floor = opt.walkInDeck > 0 && size_t(opt.walkInDeck) <= plan.decks.size() ? plan.decks[size_t(opt.walkInDeck - 1)] : plan.floor;
                if (opt.walkInY > -999.0f)
                    floor = opt.walkInY;
                const glm::vec3 at = car->current.position + car->current.rotation * glm::vec3(opt.walkInX, floor + 0.1f, opt.walkInZ);
                const glm::vec3 f = car->current.rotation * glm::vec3(std::sin(glm::radians(opt.walkInYaw)), 0.0f, std::cos(glm::radians(opt.walkInYaw)));
                sim.spawnPlayer(at, std::atan2(f.x, f.z), false);
                faceCameraBehindPlayer();
                std::printf("car show: Teo stepped inside at %.1f %.1f %.1f (frame %ld)\n", double(at.x), double(at.y), double(at.z), long(frame));
            }
            walkInCar = 0;
        }
        if (frame == 1 && opt.fightStyle >= 0)
            sim.fight().setStyle(sandbox::fight::StyleId(std::clamp(opt.fightStyle, 0, sandbox::fight::kStyleCount - 1)));
        if (frame == opt.devTestAt && !opt.devTest.empty() && !frontEnd.dev().press(opt.devTest))
            redline::log::warn("No dev menu button called '" + opt.devTest + "'");
        devClock += dt;
        for (size_t i = 0; i < devSchedule.size();) {
            if (devSchedule[i].at <= devClock) {
                auto run = std::move(devSchedule[i].run);
                devSchedule.erase(devSchedule.begin() + long(i));
                run();
            } else {
                ++i;
            }
        }
        if (bench.running) {
            bench.time += rawDt;
            if (bench.time > 1.0f)
                bench.frames.push_back(rawDt * 1000.0f);
            benchPath.update(std::min(rawDt, 0.1f), false);
            camera.position = benchPath.position();
            camera.lookAt(benchPath.target());
            if (benchPath.cut())
                streamer.preload(camera.position, 450.0f);
            if (bench.time >= 40.0f) {
                bench.running = false;
                flying = false;
                std::vector<float> f = bench.frames;
                std::sort(f.begin(), f.end());
                float sum = 0.0f;
                for (float v : f)
                    sum += v;
                const float avg = f.empty() ? 0.0f : sum / float(f.size());
                const float low = f.empty() ? 0.0f : f[std::min(f.size() - 1, size_t(float(f.size()) * 0.99f))];
                char msg[160];
                std::snprintf(msg, sizeof msg, "Benchmark: average %.0f FPS (%.1f ms), 1%% low %.0f FPS (%.1f ms)",
                              avg > 0.0f ? 1000.0 / avg : 0.0, double(avg), low > 0.0f ? 1000.0 / low : 0.0, double(low));
                redline::log::info(msg);
                frontEnd.dev().notify(msg);
                frontEnd.toast(msg);
                liveStats.mark(window.time(), std::string("stress stop: ") + msg);
                if (stressName == "Benchmark")
                    stressName.clear();
                if (opt.benchFlythrough)
                    window.close();
            }
        }

        // --- Input ---
        // The map: M opens it (pausing the game and taking the input) and M or Esc
        // closes it. (M also browses furniture while decorating a home.)
        {
            using redline::input::key;
            const bool mapKey = (frontEnd.playing() && window.rawPressed(key(redline::Key::M)) && !places->decorating() &&
                                 !towerKeysTaken()) || frontEnd.takeOpenMap(); // (or MAP on the pause menu)
            if (mapUi->isOpen()) {
                if (mapKey || window.rawPressed(key(redline::Key::Escape)) || !frontEnd.playing()) {
                    mapUi->close();
                    window.setInputSuspended(frontEnd.dev().isOpen());
                    if (frontEnd.playing())
                        window.setCursorCaptured(true);
                    window.swallowPresses();
                }
            } else if (mapKey || (frame == opt.mapAt && frontEnd.playing())) {
                const glm::vec3 at = flying ? camera.position : sim.playerCar() ? sim.playerCar()->current.position : sim.player().feet();
                sandbox::map::MapLive here;
                here.player = {at.x, at.z};
                mapUi->setFogShown(false); // the whole map shows from the start (vvslov, 2027-01-01)
                mapUi->setTheme(sandbox::map::MapTheme(std::clamp(opt.mapTheme >= 0 ? opt.mapTheme : settings.mapColours, 0, 2)));
                mapUi->setOpen3d(settings.map3dOpen);
                mapUi->open(here);
                if (opt.hasMapView && frame == opt.mapAt)
                    mapUi->setView({opt.mapView[0], opt.mapView[1]}, opt.mapView[2]);
                if (frame == opt.mapAt && opt.map3d)
                    mapUi->set3d(true);
                mapUi->setTab(frame == opt.mapAt ? opt.mapTab : 0);
                window.setCursorCaptured(false);
                window.setInputSuspended(true); // the game sees nothing while the map is up
            }
            // Brandt's board of skip files: takes the input like the map while it's up.
            if (frame == opt.towDemoAt) { // a rollback with a repo on the deck, to look at
                const float y = sim.player().yaw();
                const glm::vec3 at = sim.player().feet() + glm::vec3(std::sin(y), 0.0f, std::cos(y)) * 9.0f + glm::vec3(0, 1.0f, 0);
                if (sandbox::Car* t = sim.spawnCar(std::max(sandbox::carModelWithLivery(sandbox::Livery::TowTruck), 0), 0, at, y + 1.5708f)) {
                    t->deckModel = 0;
                    t->deckPaint = 3;
                }
            }
            if ((bountyAsked || frame == opt.bountyBoardAt) && frontEnd.playing() && !mapUi->isOpen() && missions) {
                bounty.refresh(*missions, sim, sim.body().day());
                bountyView.open();
                window.setCursorCaptured(false);
                window.setInputSuspended(true);
            }
            bountyAsked = false;
            if (bountyView.isOpen()) {
                using redline::Key;
                namespace pin = redline::input;
                sandbox::gigs::BountyView::Input bi;
                bi.up = window.rawPressed(key(Key::Up)) || window.rawPressed(key(Key::W)) || window.rawPressed(pin::pad(pin::PadUp));
                bi.down = window.rawPressed(key(Key::Down)) || window.rawPressed(key(Key::S)) || window.rawPressed(pin::pad(pin::PadDown));
                bi.take = window.rawPressed(key(Key::Enter)) || window.rawPressed(pin::pad(pin::PadA)) || frame == opt.bountyTakeAt;
                bi.back = window.rawPressed(key(Key::Backspace)) || window.rawPressed(key(Key::Escape)) ||
                          window.rawPressed(pin::pad(pin::PadB)) || !frontEnd.playing();
                const auto r = bountyView.handle(bi, bounty);
                if (r != sandbox::gigs::BountyView::Result::None) {
                    window.setInputSuspended(frontEnd.dev().isOpen());
                    if (frontEnd.playing())
                        window.setCursorCaptured(true);
                    window.swallowPresses();
                }
                sandbox::gigs::SkipFile file;
                if (r == sandbox::gigs::BountyView::Result::Take && bounty.take(bountyView.pick(), file))
                    missions->start(sim, story, file.run);
            }
            // Hook & Crook's clipboard: the same way.
            if ((repoAsked || frame == opt.repoBoardAt) && frontEnd.playing() && !mapUi->isOpen() && !bountyView.isOpen() &&
                missions) {
                repoBoard.refresh(*missions, sim);
                repoView.open();
                window.setCursorCaptured(false);
                window.setInputSuspended(true);
            }
            repoAsked = false;
            if (repoView.isOpen()) {
                using redline::Key;
                namespace pin = redline::input;
                sandbox::gigs::RepoView::Input ri;
                ri.up = window.rawPressed(key(Key::Up)) || window.rawPressed(key(Key::W)) || window.rawPressed(pin::pad(pin::PadUp));
                ri.down = window.rawPressed(key(Key::Down)) || window.rawPressed(key(Key::S)) || window.rawPressed(pin::pad(pin::PadDown));
                ri.take = window.rawPressed(key(Key::Enter)) || window.rawPressed(pin::pad(pin::PadA)) || frame == opt.repoTakeAt;
                ri.back = window.rawPressed(key(Key::Backspace)) || window.rawPressed(key(Key::Escape)) ||
                          window.rawPressed(pin::pad(pin::PadB)) || !frontEnd.playing();
                const auto r = repoView.handle(ri, repoBoard);
                if (r != sandbox::gigs::RepoView::Result::None) {
                    window.setInputSuspended(frontEnd.dev().isOpen());
                    if (frontEnd.playing())
                        window.setCursorCaptured(true);
                    window.swallowPresses();
                }
                sandbox::gigs::RepoOrder order;
                if (r == sandbox::gigs::RepoView::Result::Take && repoBoard.take(repoView.pick(), order))
                    missions->start(sim, story, order.run);
            }
            // The time car's keypad: the same way, and Esc or T puts it away.
            if (tt) {
                const bool was = tt->keypadOpen();
                const bool atWheel = sim.playerCar() && sim.playerCar()->id == tt->carId;
                const bool ttKey = window.rawPressed(key(redline::Key::T));
                if (was && (ttKey || window.rawPressed(key(redline::Key::Escape)) || !frontEnd.playing() || !atWheel))
                    tt->openKeypad(false);
                else if (!was && ttKey && atWheel && frontEnd.playing() && !frontEnd.dev().isOpen() && !window.inputSuspended())
                    tt->openKeypad(true);
                else {
                    tt->readKeypad(window);
                    if (was && window.rawPressed(redline::input::mouse(redline::MouseButton::Left))) {
                        // Through the cursor, as the lens leaning over the panel sees it.
                        const glm::vec2 at = window.cursorPosition(), whole(window.framebufferSize());
                        const float tall = std::tan(glm::radians(dashCamera.fovY) * 0.5f);
                        const glm::vec3 up = glm::cross(dashCamera.right(), dashCamera.forward());
                        tt->clickPanel(sim, dashCamera.position,
                                       glm::normalize(dashCamera.forward() + dashCamera.right() * (tall * (2.0f * at.x - whole.x) / whole.y) +
                                                      up * (tall * (1.0f - 2.0f * at.y / whole.y))));
                    }
                }
                if (tt->keypadOpen() != was) {
                    window.setInputSuspended(tt->keypadOpen() || frontEnd.dev().isOpen());
                    if (frontEnd.playing())
                        window.setCursorCaptured(!tt->keypadOpen());
                    window.swallowPresses();
                }
            }
            // The newspaper: N on foot, and again (or Esc) to put it away. Left and right turn to the others he carries.
            if (tt && !tt->keypadOpen()) {
                using redline::Key;
                const bool was = tt->paper.open();
                const bool nKey = window.rawPressed(key(Key::N));
                if (was && (nKey || window.rawPressed(key(Key::Escape)) || !frontEnd.playing() || sim.playerCar()))
                    tt->paper.setOpen(false);
                else if (was)
                    tt->paper.turn(int(window.rawPressed(key(Key::Right))) - int(window.rawPressed(key(Key::Left))));
                else if (nKey && !sim.playerCar() && !flying && frontEnd.playing() && !frontEnd.dev().isOpen() && !window.inputSuspended() && !mapUi->isOpen())
                    tt->paper.setOpen(true);
                if (tt->paper.open() != paperWasUp) {
                    paperWasUp = tt->paper.open();
                    window.setInputSuspended(paperWasUp || frontEnd.dev().isOpen());
                    window.swallowPresses();
                }
            }
            frontEnd.setGameOverlay(mapUi->isOpen() || bountyView.isOpen() || repoView.isOpen() || (tt && (tt->keypadOpen() || tt->paper.open()))); // Esc closes the map, not into the pause menu
        }
        // Saves: the quicksave (F11, rebindable: "quicksave"), the quickload
        // (Shift+F11 twice), the timed autosave, and the background writer's news.
        if (frontEnd.playing() && !mapUi->isOpen() && !opt.ownHomes) {
            const bool shift = window.isKeyDown(redline::Key::LeftShift) || window.isKeyDown(redline::Key::RightShift);
            if (window.wasKeyPressed(redline::Key::F11) && shift) {
                if (!sandbox::save::readSlotInfo(sandbox::save::quickSlot()).exists) {
                    frontEnd.toast("NO QUICKSAVE YET");
                } else if (window.time() < quickloadArmedUntil) {
                    quickloadArmedUntil = -1.0;
                    if (loadSlot(sandbox::save::quickSlot()))
                        frontEnd.toast("QUICKSAVE LOADED");
                    else
                        frontEnd.toast("COULDN'T LOAD THE QUICKSAVE");
                } else {
                    quickloadArmedUntil = window.time() + 3.0;
                    frontEnd.toast("SHIFT+F11 AGAIN TO LOAD THE QUICKSAVE");
                }
            } else if (window.wasKeyPressed(redline::Key::F11)) {
                const std::string why = saveBlockedWhy();
                if (!why.empty()) {
                    frontEnd.toast(why);
                } else {
                    saveWriter.write(sandbox::save::quickSlot(), captureSave());
                    picturesFor.push_back(sandbox::save::quickSlot());
                    requestPicture();
                    lastAutosaveAt = playSeconds;
                }
            }
            // Free roam autosaves every 10 minutes of play, when nothing's going on.
            if (!testRun && playSeconds - lastAutosaveAt > 600.0f && saveBlockedWhy().empty() && !sim.playerCar() &&
                !saveWriter.busy())
                autosave();
        }
        for (const sandbox::save::SaveWriter::Done& d : saveWriter.takeDone()) {
            if (!d.ok)
                frontEnd.toast("COULDN'T SAVE: " + d.why);
            else if (d.slot.kind == sandbox::save::SlotKind::Auto)
                frontEnd.toast("AUTOSAVED");
            else if (d.slot.kind == sandbox::save::SlotKind::Quick)
                frontEnd.toast("QUICKSAVED");
        }
        const bool mapOpen = mapUi->isOpen();
        if (window.wasKeyPressed(redline::Key::F1))
            renderer.wireframe = !renderer.wireframe;
        if (window.wasKeyPressed(redline::Key::F2))
            renderer.shadowsEnabled = !renderer.shadowsEnabled;
        if (!timeTravel && !tt && timeCarEgg.update(sim)) {
            wakeTimeCar(timeCarEgg.carId);
            frontEnd.toast("THE DASH WAKES UP. T: THE KEYPAD");
        }
        if (tt) {
            // The city of the year that's set, ready before you get up to speed (on half the cores).
            const auto& c = tt->circuits;
            const Era want = c.hasDestination ? eraOf(c.destination) : worldEra;
            const bool busy = eraBuild.valid() && eraBuild.wait_for(std::chrono::seconds(0)) != std::future_status::ready;
            if (want != worldEra && !busy && (!eraBuild.valid() || eraBuilding != want)) {
                if (eraBuild.valid())
                    eraBuild.get();
                eraBuilding = want;
                eraBuild = std::async(std::launch::async, buildEra, want, std::max(1u, std::thread::hardware_concurrency() / 2));
            }
            if (jumpNow) {
                jumpNow = false;
                jumpInTime();
            }
            if (frame == 2 && (opt.hoverAt >= 0 || opt.hovering >= 0.0f) && opt.jumpTo.empty()) {
                tt->placeCar(sim, sim.player().feet());
                if (sandbox::Car* car = sim.cars().byId(tt->carId)) {
                    if (opt.hovering >= 0.0f) {
                        const glm::vec3 up = car->current.position + glm::vec3(0.0f, opt.hovering, 0.0f);
                        car->vehicle->teleport(up, car->current.rotation);
                        car->vehicle->afterPhysics();
                        tt->hover.setFlying(up.y);
                    }
                    sim.putPlayerInCar(*car);
                }
            }
            if (frame == 2 && !opt.panel.empty()) {
                // E enters, C clears, A changes AM and PM, U and D scroll the log, L throws the handle, J jumps there and then.
                tt->placeCar(sim, sim.player().feet());
                if (sandbox::Car* car = sim.cars().byId(tt->carId))
                    sim.putPlayerInCar(*car);
                tt->openKeypad(true);
                for (char k : opt.panel) {
                    if (k == 'J') {
                        tt->circuits.primed = true;
                        tt->circuits.fuel.set(80.0f, 6);
                        tt->circuits.arrive();
                    } else {
                        tt->tap(k == 'E' ? "key_enter" : k == 'C' ? "key_clear" : k == 'A' ? "key_ampm" : k == 'U' ? "key_up" : k == 'D' ? "key_down"
                                : k == 'L' ? "lever_jump" : std::string("key_") + k);
                    }
                }
            }
            if (frame == 2 && !opt.jumpTo.empty()) {
                for (char d : opt.jumpTo)
                    if (d >= '0' && d <= '9')
                        tt->circuits.digit(d - '0');
                if (tt->circuits.enter() != sandbox::timetravel::Entry::Set)
                    redline::log::warn("--jump-to: no such date '" + opt.jumpTo + "' (MMDDYYYY or MMDDYYYYHHMM)");
                tt->placeCar(sim, sim.player().feet());
                if (sandbox::Car* car = sim.cars().byId(tt->carId)) {
                    const glm::vec3 v = car->current.rotation * glm::vec3(0, 0, 1) * (104.0f * sandbox::timetravel::kMetresPerSecondPerMph);
                    sim.physics().bodies().SetLinearVelocity(car->vehicle->body(), redline::physics::toJolt(v));
                    car->vehicle->rollWheelsAt(glm::length(v));
                    car->vehicle->gearFor(glm::length(v));
                    car->vehicle->afterPhysics();
                    sim.putPlayerInCar(*car);
                }
                opt.throttle = 1.0f;
                tt->circuits.setCharge(0.75f); // a quarter of a second at speed, not a long run-up
            }
        }
        if (!tt && window.wasKeyPressed(redline::Key::F3)) {
            world = makeWorld(town, ++seed);
            frontEnd.setWorld(*world.world);
            benchPath = sandbox::ui::TitleScene(*world.world, true);
            titleList.scene = nullptr; // a new world: the montage's list is made again
            streamer.reset(chunkGenerator(world.world));
            streetPropCache.clear();
            neonSigns.removeChunk(kStreetNeon);
            grass.clear();
            trees.clear();
            undergrowth.clear();
            rocks.clear();
            clutter.clear();
            sim.setWorld(world.world);
            makePlaces();
            hookMissions();
            if (opt.props && !world.world->springfield())
                sim.spawnPlayground();
            goToSpawn();
            faceCameraBehindPlayer();
            streamer.preload(flying ? camera.position : sim.player().focus(), 500.0f);
            nextTown = 1;
        }
        if (window.wasKeyPressed(redline::Key::F4)) {
            streamingFrozen = !streamingFrozen;
            redline::log::info(streamingFrozen ? "Streaming frozen" : "Streaming running");
        }
        if (window.wasKeyPressed(redline::Key::F6)) {
            wet = !wet;
            applyEnvironment();
            redline::log::info(wet ? "Wet streets" : "Dry streets");
        }
        if (window.wasKeyPressed(redline::Key::F7)) {
            timeOfDay = (timeOfDay + 1) % int(TimeOfDay::Count);
            dayCycle = false;
            applyEnvironment();
            redline::log::info(std::string("Time of day: ") + redline::Environment::timeOfDayName(TimeOfDay(timeOfDay)));
        }
        if (window.wasKeyPressed(redline::Key::F8)) {
            renderer.reflectionsEnabled = !renderer.reflectionsEnabled;
            redline::log::info(renderer.reflectionsEnabled ? "Reflections on" : "Reflections off");
        }
        if (window.wasKeyPressed(redline::Key::F9)) {
            renderer.antiAliasing = !renderer.antiAliasing;
            redline::log::info(renderer.antiAliasing ? "Anti-aliasing on" : "Anti-aliasing off");
        }
        if (window.wasKeyPressed(redline::Key::F10)) {
            sim.trafficEnabled = sim.pedestriansEnabled = !(sim.trafficEnabled || sim.pedestriansEnabled);
            if (sim.pedestriansEnabled && !crowd.loaded())
                crowd.load(sim.pedestrians(), dressTierNow());
            redline::log::info(sim.trafficEnabled ? "Traffic and people on" : "Traffic and people off");
        }
        if (window.wasKeyPressed(redline::Key::F5) && window.isKeyDown(redline::Key::LeftShift)) {
            // Shift+F5: the start of the next expressway, tollway or highway (roads/RoadNetwork.h), on its pavement.
            const auto& routes = world.world->roads().routes();
            if (!routes.empty()) {
                // The ramps come after the routes themselves: skip them.
                size_t mains = 0;
                while (mains < routes.size() && routes[mains].spec.kind != sandbox::roads::RouteKind::Ramp)
                    ++mains;
                const sandbox::roads::Route& r = routes[size_t(nextRoute++) % std::max<size_t>(mains, 1)];
                const sandbox::roads::RouteSample& sm = r.samples[std::min<size_t>(r.samples.size() - 1, 8)];
                const glm::vec2 right{-sm.dir.y, sm.dir.x};
                const glm::vec2 at = sm.p + right * std::min(6.0f, r.halfWidth * 0.5f);
                redline::log::info("Jumping to " + r.spec.name + " (" + r.spec.shortName + ")");
                if (flying) {
                    camera.position = {at.x - sm.dir.x * 40.0f, sm.deck + 25.0f, at.y - sm.dir.y * 40.0f};
                    camera.lookAt({at.x + sm.dir.x * 60.0f, sm.deck, at.y + sm.dir.y * 60.0f});
                    streamer.preload(camera.position, 400.0f);
                } else {
                    sim.dropPlayerAt(at.x, at.y, std::atan2(sm.dir.x, sm.dir.y));
                    faceCameraBehindPlayer();
                    streamer.preload(sim.player().focus(), 400.0f);
                }
            }
        } else if (window.wasKeyPressed(redline::Key::F5)) {
            // Towns first, then Shy Town's landmarks.
            const auto& towns = world.world->settlements();
            const auto& sights = world.world->landmarks();
            const size_t pick = size_t(nextTown++) % (towns.size() + sights.size());
            const sandbox::Settlement t = pick < towns.size()
                ? towns[pick]
                : sandbox::Settlement{sights[pick - towns.size()].name, sights[pick - towns.size()].centre, 0.0f, 0.0f, false, 0};
            redline::log::info("Jumping to " + t.name);
            if (flying) {
                const float g = std::max(0.0f, world.world->groundHeight(t.centre));
                camera.position = {t.centre.x, g + 60.0f, t.centre.y + 160.0f};
                camera.lookAt({t.centre.x, g, t.centre.y});
                streamer.preload(camera.position, 400.0f);
            } else {
                sim.dropPlayerAt(t.centre.x + 3.0f, t.centre.y + 3.0f, sim.player().yaw());
                faceCameraBehindPlayer();
                streamer.preload(sim.player().focus(), 400.0f);
            }
        }
        if (opt.sceneKind >= 0 && frame == opt.sceneAt) {
            // Screenshot helper: a street-life scene near the player, framed by --ped-cam.
            sim.pedestrians().hour = peopleHour();
            if (const uint32_t id = sim.pedestrians().spawnSceneAt(*world.world, opt.sceneKind, sim.player().feet())) {
                for (const auto& p : sim.pedestrians().people())
                    if (p->scene == id) {
                        pedCamId = p->id;
                        break;
                    }
                redline::log::info("Scene " + std::to_string(opt.sceneKind) + " set up (person " + std::to_string(pedCamId) + ")");
            } else {
                redline::log::warn("No room for scene " + std::to_string(opt.sceneKind) + " near the player");
            }
        }
        if (opt.pedCam >= 0 && frame >= opt.pedCam) {
            // Screenshot helper: frame someone near the player (someone waiting at a crossing, if anyone is), or,
            // with a negative distance, the player from behind, looking at the people running away.
            using S = sandbox::Pedestrian::State;
            const sandbox::Pedestrian* who = nullptr;
            for (const auto& p : sim.pedestrians().people())
                if (p->id == pedCamId)
                    who = p.get();
            if (!who) {
                float best = 1e30f;
                for (const auto& p : sim.pedestrians().people()) {
                    float d = glm::length(p->position - sim.player().feet());
                    if (p->state == S::WaitingToCross)
                        d *= 0.5f;
                    if (p->umbrella)
                        d *= 0.3f; // (in the rain: someone under an umbrella)
                    if (p->state != S::Ragdoll && p->state != S::Down && !p->stationed && !p->hidden && d < best) {
                        best = d;
                        who = p.get();
                    }
                }
            }
            glm::vec3 subject{0.0f}, look{0.0f};
            float facing = 0.0f;
            bool have = false;
            if (opt.pedCamDistance < 0.0f) {
                subject = sim.player().feet();
                glm::vec3 sum{0.0f};
                int n = 0;
                for (const auto& p : sim.pedestrians().people())
                    if (glm::length(p->position - subject) < 45.0f &&
                        (p->state == S::Fleeing || p->state == S::Cowering || p->state == S::HandsUp || p->state == S::Startled)) {
                        sum += p->position;
                        ++n;
                    }
                const glm::vec3 target = n > 0 ? sum / float(n) : subject + glm::vec3(std::sin(sim.player().yaw()), 0, std::cos(sim.player().yaw())) * 10.0f;
                const glm::vec3 d = target - subject;
                facing = std::atan2(d.x, d.z) + glm::radians(180.0f); // camera behind the player
                look = glm::mix(subject, target, 0.35f) + glm::vec3(0.0f, 1.2f, 0.0f);
                have = true;
            } else if (who) {
                pedCamId = who->id;
                subject = who->position;
                facing = who->yaw;
                look = who->position + glm::vec3(0.0f, 1.25f, 0.0f);
                have = true;
            }
            if (have) {
                float a = facing + glm::radians(opt.pedCamAngle) + pedCamFlip;
                float dist = std::abs(opt.pedCamDistance);
                // Keep a wall or a parked car from coming between the camera and them:
                // try the other side once, else move in close.
                auto blocked = [&](float angle) {
                    const glm::vec3 want = subject + glm::vec3(std::sin(angle) * dist, opt.pedCamHeight, std::cos(angle) * dist);
                    // (Parked cars count too; start clear of the person's own body.)
                    const glm::vec3 from = look + glm::normalize(want - look) * 0.6f;
                    const redline::physics::RayHit hit = sim.physics().castRay(from, want, false);
                    return hit.hit ? std::max(0.0f, glm::length(hit.point - look) - 0.3f) : -1.0f;
                };
                if (const float near = blocked(a); near >= 0.0f) {
                    if (blocked(a + 3.14159265f) < 0.0f) {
                        pedCamFlip += 3.14159265f;
                        a += 3.14159265f;
                    } else {
                        dist = std::max(1.2f, near);
                    }
                }
                camera.position = subject + glm::vec3(std::sin(a) * dist, opt.pedCamHeight, std::cos(a) * dist);
                const glm::vec3 d = look - camera.position;
                camera.yaw = glm::degrees(std::atan2(d.x, -d.z));
                camera.pitch = glm::degrees(std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))));
                shotCam = true;
            }
        }
        if (opt.bikeCam >= 0 && frame >= opt.bikeCam && sim.playerBike()) {
            // Screenshot helper: the bike and rider from the side (angle 90 = the rider's left), front (0) or back (180).
            const sandbox::bikes::Bike& b = *sim.playerBike();
            const glm::vec3 f = b.current.rotation * glm::vec3(0, 0, 1);
            const float a = std::atan2(f.x, f.z) + glm::radians(opt.bikeCamAngle);
            const glm::vec3 subject = b.current.position + glm::vec3(0.0f, 0.85f, 0.0f);
            camera.position = b.current.position + glm::vec3(std::sin(a) * opt.bikeCamDistance, opt.bikeCamHeight, std::cos(a) * opt.bikeCamDistance);
            const glm::vec3 d = subject - camera.position;
            camera.yaw = glm::degrees(std::atan2(d.x, -d.z));
            camera.pitch = glm::degrees(std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))));
            shotCam = true;
        } else if (opt.bikeCam >= 0 && frame >= opt.bikeCam && sim.playerCar()) {
            // The same for a quad, trike or side-by-side (they ride as cars): framed a little higher.
            const sandbox::Car& c = *sim.playerCar();
            const glm::vec3 f = c.current.rotation * glm::vec3(0, 0, 1);
            const float a = std::atan2(f.x, f.z) + glm::radians(opt.bikeCamAngle);
            const glm::vec3 subject = c.current.position + glm::vec3(0.0f, 0.75f, 0.0f);
            camera.position = c.current.position + glm::vec3(std::sin(a) * opt.bikeCamDistance, opt.bikeCamHeight, std::cos(a) * opt.bikeCamDistance);
            const glm::vec3 d = subject - camera.position;
            camera.yaw = glm::degrees(std::atan2(d.x, -d.z));
            camera.pitch = glm::degrees(std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))));
            shotCam = true;
        }
        if (opt.animalCam >= 0 && frame >= opt.animalCam) {
            // Screenshot helper (wildlife W1): the nearest living animal up close, from
            // `angle` degrees round from its nose (0 = head on, 90 = its left side).
            const sandbox::wildlife::Animal* best = nullptr;
            float bestD = 1e30f;
            for (const auto& a : sim.wildlife().animals()) {
                const float d = glm::length(a->position - sim.player().feet());
                if (a->state != sandbox::wildlife::AnimalState::Dead && d < bestD) {
                    bestD = d;
                    best = a.get();
                }
            }
            if (best) {
                const glm::vec3 chest = best->bones[sandbox::wildlife::Chest].position;
                const glm::vec3 pelvis = best->bones[sandbox::wildlife::Pelvis].position;
                const glm::vec3 mid = glm::mix(chest, pelvis, 0.35f);
                const float a = best->yaw + glm::radians(opt.animalCamAngle);
                camera.position = glm::vec3(mid.x, best->position.y, mid.z) +
                                  glm::vec3(std::sin(a) * opt.animalCamDistance, opt.animalCamHeight, std::cos(a) * opt.animalCamDistance);
                const glm::vec3 d = mid - camera.position;
                camera.yaw = glm::degrees(std::atan2(d.x, -d.z));
                camera.pitch = glm::degrees(std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))));
                flying = true;
                shotCam = true;
            }
        }
        if (opt.playerCam >= 0 && frame >= opt.playerCam) {
            // Screenshot helper: Teo up close (his face by default).
            static float filmYaw = 0.0f; // (--walk-turn: the camera keeps its side of him, so the turn shows)
            if (opt.walkTurn < 0 || frame < opt.walkTurn)
                filmYaw = sim.player().yaw();
            const float a = filmYaw + glm::radians(opt.playerCamAngle);
            const glm::vec3 feet = sim.player().feet();
            camera.position = feet + glm::vec3(std::sin(a) * opt.playerCamDistance, opt.playerCamHeight, std::cos(a) * opt.playerCamDistance);
            const glm::vec3 d = feet + glm::vec3(0.0f, opt.playerCamLook, 0.0f) - camera.position;
            camera.yaw = glm::degrees(std::atan2(d.x, -d.z));
            camera.pitch = glm::degrees(std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))));
            if (opt.playerCamFov > 0.0f)
                camera.fovY = opt.playerCamFov;
            flying = true;
            shotCam = true;
        }
        goreDemo.step(sim, frame);
        if (opt.goreCam >= 0 && frame >= opt.goreCam && goreDemo.staged()) {
            // Screenshot helper: frame the staged wounds.
            const float a = goreDemo.facing() + 3.14159265f + glm::radians(opt.goreCamAngle);
            glm::vec3 subject = goreDemo.centre();
            float lookUp = 0.45f;
            if (opt.goreFocus >= 0 && size_t(opt.goreFocus) < goreDemo.people().size())
                if (const sandbox::Pedestrian* p = sim.pedestrians().find(goreDemo.people()[size_t(opt.goreFocus)])) {
                    subject = p->bones[redline::physics::Pelvis].position;
                    subject.y = p->position.y;
                    lookUp = p->state == sandbox::Pedestrian::State::Down || p->state == sandbox::Pedestrian::State::Ragdoll ? 0.1f : 1.0f;
                }
            camera.position = subject + glm::vec3(std::sin(a) * opt.goreCamDistance, opt.goreCamHeight, std::cos(a) * opt.goreCamDistance);
            const glm::vec3 d = subject + glm::vec3(0.0f, lookUp, 0.0f) - camera.position;
            camera.yaw = glm::degrees(std::atan2(d.x, -d.z));
            camera.pitch = glm::degrees(std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))));
            shotCam = true;
        }
        if (opt.serviceCam >= 0 && frame >= opt.serviceCam) {
            // Screenshot helper: frame an emergency vehicle or one of its crew.
            using UK = sandbox::UnitKind;
            const UK kind = opt.serviceCamWho % 3 == 0 ? UK::Police : opt.serviceCamWho % 3 == 1 ? UK::Ambulance : UK::FireEngine;
            const bool crew = opt.serviceCamWho >= 3;
            glm::vec3 subject{0.0f};
            float facing = 0.0f, lookUp = 1.2f;
            bool have = false;
            if (opt.serviceCamWho == 6)
                for (const sandbox::K9Dog& d : sim.services().dogs())
                    if (d.state != sandbox::K9Dog::State::InCar && !have) {
                        subject = d.position;
                        facing = d.yaw;
                        lookUp = 0.4f;
                        have = true;
                    }
            for (const auto& u : sim.services().units()) {
                if (u->kind != kind || have || opt.serviceCamWho == 6)
                    continue;
                if (crew && u->crewOut)
                    for (uint32_t id : u->crew)
                        if (const sandbox::Pedestrian* p = sim.pedestrians().find(id); p && !p->hidden && !have) {
                            subject = p->position;
                            facing = p->yaw;
                            have = true;
                        }
                if (!have)
                    for (const auto& a : sim.traffic().agents())
                        if (a->id == u->agent) {
                            subject = a->car ? a->car->current.position : a->position;
                            facing = a->car ? glm::eulerAngles(a->car->current.rotation).y : a->yaw;
                            if (a->car) {
                                const glm::vec3 f = a->car->current.rotation * glm::vec3(0, 0, 1);
                                facing = std::atan2(f.x, f.z);
                            }
                            lookUp = 1.0f;
                            have = true;
                        }
            }
            if (have) {
                const float a = facing + glm::radians(opt.serviceCamAngle), dist = opt.serviceCamDistance;
                camera.position = subject + glm::vec3(std::sin(a) * dist, opt.serviceCamHeight, std::cos(a) * dist);
                const glm::vec3 d = subject + glm::vec3(0.0f, lookUp, 0.0f) - camera.position;
                camera.yaw = glm::degrees(std::atan2(d.x, -d.z));
                camera.pitch = glm::degrees(std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))));
                shotCam = true;
            }
        }
        if (opt.cityCam >= 0 && frame >= opt.cityCam && !sim.city().crews().empty()) {
            // Screenshot helper: frame the newest city crew's truck or worker (of the kind
            // --city-crew sent, if it did: other crews may have turned up since).
            const sandbox::city::Crew* pick = sim.city().crews().back().get();
            if (opt.cityCrew >= 0)
                for (const auto& c : sim.city().crews())
                    if (int(c->kind) == opt.cityCrew)
                        pick = c.get();
            const auto& crew = *pick;
            glm::vec3 subject{0.0f};
            float facing = 0.0f, lookUp = 1.2f;
            bool have = false;
            if (opt.cityCamWho == 1)
                for (uint32_t id : crew.people)
                    if (const sandbox::Pedestrian* p = sim.pedestrians().find(id); p && !p->hidden && !have) {
                        subject = p->position;
                        facing = p->yaw;
                        lookUp = 1.0f;
                        have = true;
                    }
            if (!have)
                for (const auto& a : sim.traffic().agents())
                    if (a->id == crew.agent) {
                        subject = a->car ? a->car->current.position : a->position;
                        facing = a->yaw;
                        if (a->car) {
                            const glm::vec3 f = a->car->current.rotation * glm::vec3(0, 0, 1);
                            facing = std::atan2(f.x, f.z);
                        }
                        have = true;
                    }
            if (have) {
                const float a = facing + glm::radians(opt.cityCamAngle), dist = opt.cityCamDistance;
                camera.position = subject + glm::vec3(std::sin(a) * dist, opt.cityCamHeight, std::cos(a) * dist);
                const glm::vec3 d = subject + glm::vec3(0.0f, lookUp, 0.0f) - camera.position;
                camera.yaw = glm::degrees(std::atan2(d.x, -d.z));
                camera.pitch = glm::degrees(std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))));
                shotCam = true;
            }
        }
        if (opt.airCam && ((opt.airAt >= 0 && frame > opt.airAt) || (opt.armyAirAt >= 0 && frame > opt.armyAirAt))) {
            // Screenshot helper: the helicopter.
            const sandbox::AirUnit& heli = opt.armyAirAt >= 0 ? sim.services().armyAir() : sim.services().air();
            const float a = heli.yaw + glm::radians(opt.airCamAt[1]);
            flying = true;
            camera.position = heli.position + glm::vec3(std::sin(a) * opt.airCamAt[0], opt.airCamAt[2], std::cos(a) * opt.airCamAt[0]);
            const glm::vec3 d = heli.position - camera.position;
            camera.yaw = glm::degrees(std::atan2(d.x, -d.z));
            camera.pitch = glm::degrees(std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))));
        }
        if (opt.roadblockCam && std::max(opt.roadblockAt, opt.armyBlockAt) >= 0 && frame > std::max(opt.roadblockAt, opt.armyBlockAt) &&
            sim.services().roadblock().active) {
            // Screenshot helper: the roadblock, from the side the suspect comes up.
            const auto& b = sim.services().roadblock().at;
            const glm::vec2 look = b.centre - b.travel * opt.roadblockCamAt[3];
            const float a = std::atan2(-b.travel.x, -b.travel.y) + glm::radians(opt.roadblockCamAt[1]);
            const glm::vec2 from = look + glm::vec2(std::sin(a), std::cos(a)) * opt.roadblockCamAt[0];
            const float ground = world.world->groundHeight(look);
            flying = true;
            camera.position = {from.x, ground + opt.roadblockCamAt[2], from.y};
            const glm::vec3 d = glm::vec3(look.x, ground + 0.7f, look.y) - camera.position;
            camera.yaw = glm::degrees(std::atan2(d.x, -d.z));
            camera.pitch = glm::degrees(std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))));
        }
        if (opt.hasDiceCam)
            for (const auto& g : sim.dice().games()) {
                // Screenshot helper: frame the dice game.
                const float a = glm::radians(opt.diceCam[1]), d = opt.diceCam[0];
                camera.position = g->site.toWorld({std::sin(a) * d, opt.diceCam[2], 0.9f + std::cos(a) * d});
                camera.lookAt(g->site.toWorld({0.0f, 0.5f, 0.9f}));
                shotCam = true;
                break;
            }
        if (opt.hasEncounterCam && !sim.encounters().live().empty()) {
            // Screenshot helper: frame the street event from behind Teo's shoulder side, D m off, H m up.
            const sandbox::encounters::Encounter& e = sim.encounters().live().front();
            const glm::vec3 me = sim.player().feet();
            glm::vec2 off = glm::vec2(me.x - e.at.x, me.z - e.at.z);
            off = glm::length(off) > 0.5f ? glm::normalize(off) : glm::vec2(0.0f, 1.0f);
            off = glm::normalize(off + 0.6f * glm::vec2(-off.y, off.x));
            camera.position = glm::vec3(e.at.x + off.x * opt.encounterCam[0], e.at.y + opt.encounterCam[1], e.at.z + off.y * opt.encounterCam[0]);
            camera.lookAt(e.at + glm::vec3(0.0f, 1.0f, 0.0f));
            shotCam = true;
        }
        if (opt.seatView && opt.flyAt >= 0 && frame >= opt.flyAt && sim.playerCar()) {
            // From the driver's seat: his eyes over it, looking ahead and a little down (stills of a cab).
            const sandbox::Car& c = *sim.playerCar();
            const glm::quat rot = sim.seatRotation(c);
            flying = true;
            camera.position = sim.seatPosition(c) + rot * glm::vec3(0.0f, 0.72f, 0.08f);
            camera.lookAt(camera.position + rot * glm::vec3(0.0f, -0.15f, 1.0f));
        }
        if (frame == opt.flyAt && opt.hasCamera) {
            flying = true;
            camera.position = {opt.cam[0], opt.cam[1], opt.cam[2]};
            camera.yaw = opt.cam[3];
            camera.pitch = opt.cam[4];
        }
        if (furnitureShoot && frame >= kShootStart) {
            std::string picture;
            if (!furnitureShoot->step(frame - kShootStart, renderer.stats().gpuFrameMs, furnitureStream, renderer, furnitureAt, furnitureRoom,
                                      camera.position, camera.yaw, camera.pitch, camera.fovY, opt.furnitureOpen, picture))
                window.close();
            else if (!picture.empty())
                renderer.screenshotPath = picture;
        }
        if (opt.intoCloud && flying && frame == 10) {
            // --into-cloud: the nearest spot (to the camera) inside a cloud's outer part, for a shot from in it.
            const glm::vec3 from = camera.position;
            glm::vec3 best = from;
            float bestD = 1e30f;
            for (float y = 600.0f; y <= 5000.0f; y += 100.0f)
                for (float dz = -6000.0f; dz <= 6000.0f; dz += 150.0f)
                    for (float dx = -6000.0f; dx <= 6000.0f; dx += 150.0f) {
                        const glm::vec3 p = glm::vec3(from.x + dx, y, from.z + dz);
                        const float dist = glm::length(p - from);
                        const float d = sim.clouds().densityAt(p);
                        const bool wanted = opt.cloudFlight >= 0 ? d > 0.45f : (d > 0.12f && d < 0.3f);
                        if (dist < bestD && wanted) { // in the cloud's outer part (gaps and lobes still show), or its heart for a flight
                            bestD = dist;
                            best = p;
                        }
                    }
            if (opt.cloudFlight >= 0 && bestD < 1e29f) {
                // A level flight along the view through that heart: find where it enters and leaves the cloud.
                glm::vec3 fwd = camera.forward();
                fwd.y = 0.0f;
                fwd = glm::length(fwd) > 1e-3f ? glm::normalize(fwd) : glm::vec3(0, 0, -1);
                float in = 0.0f, out = 0.0f;
                while (in < 8000.0f && sim.clouds().densityAt(best - fwd * in) > 0.0f) in += 20.0f;
                while (out < 8000.0f && sim.clouds().densityAt(best + fwd * out) > 0.0f) out += 20.0f;
                const float along = opt.cloudFlight == 0 ? -in - 120.0f : opt.cloudFlight == 1 ? (out - in) * 0.5f : out - 60.0f;
                best += fwd * along;
                redline::log::info("Cloud flight: " + std::to_string(in + out) + " m through the cloud");
            }
            camera.position = best;
            redline::log::info("Into cloud: camera at " + std::to_string(best.x) + " " + std::to_string(best.y) + " " + std::to_string(best.z));
        }
        if (frame == opt.flyAt && opt.hasOrbit && !opt.hasCamera) {
            flying = true;
            const glm::vec3 focus = sim.player().focus();
            const float a = sim.player().yaw() + glm::radians(opt.orbit[0]);
            camera.position = focus + glm::vec3(std::sin(a), 0.0f, std::cos(a)) * opt.orbit[1] + glm::vec3(0, opt.orbit[2], 0);
            camera.lookAt(focus);
        }
        if (frame == opt.teleportAt) {
            if (vehicleShowroom.isOpen())
                vehicleShowroom.close(sim);
            teleport(opt.teleportTo, "--teleport-at");
        }
        if (window.wasKeyPressed(redline::Key::V) || (frame == opt.landAt && flying)) {
            redline::profile::Scope landing("fly camera toggle");
            flying = !flying;
            if (flying) {
                // Start the fly camera where the on-foot camera was.
                camera.position = follow.position();
                camera.yaw = follow.yaw;
                camera.pitch = follow.pitch;
                redline::log::info("Fly camera (press V to land the player below it)");
            } else {
                // Put the player on the ground under the fly camera.
                sim.dropPlayerAt(camera.position.x, camera.position.z, glm::radians(180.0f - camera.yaw));
                follow.yaw = camera.yaw;
                follow.pitch = -10.0f;
                follow.snapTo(sim.player().focus());
                redline::log::info("On foot");
            }
        }

        // --- Simulation ---
        sandbox::SimInput in;
        const bool driving = sim.playerCar() != nullptr;
        const bool boating = sim.playerBoat() != nullptr;
        const bool biking = sim.playerBike() != nullptr;
        bool horn = false;
        if (!flying && boating) {
            redline::physics::DriverInput& d = in.drive;
            d.throttle = window.isKeyDown(redline::Key::W) ? 1.0f : std::max(opt.throttle, 0.0f);
            d.brake = window.isKeyDown(redline::Key::S) ? 1.0f : std::max(-opt.throttle, 0.0f);
            d.steer = float(window.isKeyDown(redline::Key::D)) - float(window.isKeyDown(redline::Key::A));
            if (d.steer == 0.0f)
                d.steer = opt.steer;
            // A submarine: Ctrl dives, Space rises.
            in.boatDive = float(window.isKeyDown(redline::Key::LeftControl)) - float(window.isKeyDown(redline::Key::Space));
            if (in.boatDive == 0.0f)
                in.boatDive = opt.dive;
        }
        if (!flying && driving && opt.cruiseKmh > 0.0f && sim.playerCar()->vehicle) {
            // --cruise: the streets at a set speed (RoadCruise.h), its whereabouts in the log every 5 s.
            static sandbox::RoadCruise cruise(opt.cruiseKmh);
            // Every other car: traffic, parked ones, wrecks, service vans (12-28 on vvslov's PC: with traffic alone
            // it pulled out into parked cars).
            std::vector<glm::vec2> others;
            for (const auto& c : sim.cars().cars())
                if (c.get() != sim.playerCar())
                    others.push_back({c->current.position.x, c->current.position.z});
            const redline::physics::VehicleState& vs = sim.playerCar()->vehicle->state();
            in.drive = cruise.step(*world.world, vs, others);
            if (frame % 300 == 0) {
                char line[200];
                std::snprintf(line, sizeof line, "Cruise: %.0f km/h at %.0f %.0f, %d junctions passed (%s)", double(vs.forwardSpeed * 3.6f),
                              double(vs.position.x), double(vs.position.z), cruise.junctions(),
                              placeName(*world.world, vs.position).c_str());
                redline::log::info(line);
            }
        } else if (!flying && driving) {
            redline::physics::DriverInput& d = in.drive;
            d.throttle = window.isKeyDown(redline::Key::W) ? 1.0f : opt.throttle;
            d.brake = window.isKeyDown(redline::Key::S) ? 1.0f : 0.0f;
            d.steer = float(window.isKeyDown(redline::Key::D)) - float(window.isKeyDown(redline::Key::A));
            if (d.steer == 0.0f)
                d.steer = opt.steer;
            d.handbrake = window.isKeyDown(redline::Key::Space) ||
                          (opt.handbrakeAt >= 0 && frame >= opt.handbrakeAt && frame < opt.handbrakeAt + 60);
            if (opt.brakeAt >= 0 && frame >= opt.brakeAt) {
                d.throttle = 0.0f;
                d.brake = 1.0f;
            }
            if (frame == opt.tyresAt && sim.playerCar())
                for (int k = 0; k < 4; ++k)
                    if (opt.tyresMask & (1 << k))
                        sim.playerCar()->vehicle->setTyreCondition(
                            k, redline::physics::TyreCondition(std::clamp(opt.tyresState, 0, 4)));
            horn = window.isKeyDown(redline::Key::H);
            // A working machine's levers (an excavator's boom, swing, stick and bucket; a dozer's blade and ripper):
            // I / K lift, Q / E swing, T / G reach out and in, Shift + I / K dump and curl, Shift + Q / E and Shift +
            // T / G a backhoe's bucket and stick, a grader's blade pitch (CarSystem::stepWork, arm_ controls). In a car none of them does anything else (Q / E, T and G are on-foot keys); in a machine
            // the body panel (I) and the collapse test key (K) step aside.
            if (sim.playerCar() && sim.carModels()[size_t(sim.playerCar()->model)].levers) {
                auto axis = [&](redline::Key plus, redline::Key minus) { return float(window.isKeyDown(plus)) - float(window.isKeyDown(minus)); };
                const bool shift = window.isKeyDown(redline::Key::LeftShift) || window.isKeyDown(redline::Key::RightShift);
                const float ik = axis(redline::Key::I, redline::Key::K), qe = axis(redline::Key::Q, redline::Key::E);
                const float tg = axis(redline::Key::T, redline::Key::G);
                in.levers = {shift ? 0.0f : ik, shift ? 0.0f : qe, shift ? 0.0f : tg, shift ? ik : 0.0f, shift ? qe : 0.0f, shift ? tg : 0.0f};
                for (const auto& [name, v] : opt.levers)
                    if (frame >= opt.leversFrom)
                        in.levers[size_t(std::clamp(name, 0, 5))] = v;
            }
            // The vehicle menu has the pad's A while it's open (it works the tile, not the handbrake).
            if (vehicleMenu.open() && window.rawDown(redline::input::pad(redline::input::PadA)))
                d.handbrake = false;
        }
        const bool scriptedF = std::find(opt.enterAt.begin(), opt.enterAt.end(), long(frame)) != opt.enterAt.end();
        if ((!flying && window.wasKeyPressed(redline::Key::F)) || scriptedF) // (scripted: also under a shot camera)
            in.enterExit = true;
        // Out of the car just now: a second press of exit (double-tap F / Y) leaves the engine running.
        {
            const bool inCarNow = sim.playerCar() != nullptr;
            sinceGotOut = (wasInCar && !inCarNow) ? 0.0f : sinceGotOut + dt;
            wasInCar = inCarNow;
            if (!inCarNow && in.enterExit && sinceGotOut < 0.45f && !scriptedF) {
                in.enterExit = false;
                in.leaveRunning = true;
                sinceGotOut = 99.0f;
            }
        }
        // The vehicle menu (hold U / D-pad left: radio, vehicle, drive pages) and the vehicle's own keys.
        sandbox::ui::VehicleMenuFrame vmFrame;
        {
            const sandbox::Car* vc = flying ? nullptr : sim.playerCar();
            vmFrame.inVehicle = vc != nullptr;
            vmFrame.cameraDistance = cameraDistancePick;
            vmFrame.cinematic = cinematicLatched;
            if (vc) {
                const sandbox::CarDesign& cd = sandbox::carCatalogue()[size_t(vc->model)];
                vmFrame.cls = sandbox::vehicles::VehicleClass::Car;
                vmFrame.controls = &vc->controls;
                vmFrame.vehicleName = cd.make + " " + cd.model;
                vmFrame.now.speed = vc->vehicle->state().forwardSpeed;
                vmFrame.now.reversing = vc->vehicle->state().reversing;
                vmFrame.now.driverIn = true;
                vmFrame.now.engineHealth = 1.0f - vc->damage;
                vmFrame.radio = &gameRadio;
            }
            sandbox::ui::VehicleMenuOutput vmOut;
            vehicleMenu.readInput(window, vmFrame, frontEnd.playing() && !mapOpen && !combatView.wheelOpen(),
                                  window.isKeyDown(redline::Key::U), dt, vmOut);
            if (vc && vehicleMenu.tapped())
                gameRadio.stepCarStation(+1);
            if (vc && opt.vehicleMenuAt >= 0 && frame == opt.vehicleMenuAt)
                vehicleMenu.forceOpen(sandbox::ui::VehicleMenu::Page(std::clamp(opt.vehicleMenuPage, 0, 2)), opt.vehicleMenuTile);
            for (const auto& [at, name] : opt.vehicleCommands)
                if (frame == at)
                    for (int c = 0; c < int(sandbox::vehicles::Command::Count); ++c)
                        if (name == sandbox::vehicles::commandName(sandbox::vehicles::Command(c)))
                            vmOut.commands.push_back(sandbox::vehicles::Command(c));
            if (vc) {
                const sandbox::vehicles::VehicleKeys keys =
                    vehicleKeys.read(window, vc->controls, vehicleMenu.open(), vehicleMenu.padTapped(), dt);
                in.vehicleCommands = vmOut.commands;
                in.vehicleCommands.insert(in.vehicleCommands.end(), keys.commands.begin(), keys.commands.end());
                in.duck = keys.duck;
                in.flashHighBeams = keys.flashHigh;
                // The dev boost: a tap is a burst, a hold keeps it going (testing; off unless the dev menu turned it on).
                if (devCarBoost && keys.boostTapped)
                    carBoostBurst = std::max(carBoostBurst, kCarBoostBurst);
                const bool scripted = opt.boostAt >= 0 && frame >= opt.boostAt;
                in.carBoost = devCarBoost && !vehicleMenu.open() && (keys.boostHeld || carBoostBurst > 0.0f || scripted);
                carBoostBurst = std::max(0.0f, carBoostBurst - dt);
            } else {
                vehicleKeys.reset();
                carBoostBurst = 0.0f;
            }
            if (vmOut.drive == sandbox::ui::DriveAction::CameraDistance) {
                cameraDistancePick = (cameraDistancePick + 1) % 3;
                static const float kDistances[] = {4.6f, 6.5f, 9.5f};
                chase.distance = kDistances[cameraDistancePick];
            } else if (vmOut.drive == sandbox::ui::DriveAction::CinematicCamera) {
                cinematicLatched = !cinematicLatched;
            }
            if (!vc)
                cinematicLatched = false;
        }
        // At an excavator's levers (city/Excavators.cpp). Keyboard: W/S/A/D the tracks, the mouse
        // (or Q/E, R/V) slews the house and moves the arm, Z/X the stick, left/right mouse button
        // curl/open the bucket. Pad: left stick slews (sideways) and moves the arm (fore and aft),
        // RB curls the bucket and LB opens it, RT/LT drive the tracks, the right stick turns them
        // (sideways) and works the stick (fore and aft).
        if (!flying && sim.excavatorRide().phase == sandbox::ExcavatorRide::Phase::Seated && !window.inputSuspended()) {
            namespace in_ = redline::input;
            using K = redline::Key;
            auto key = [&](K k) { return window.rawDown(in_::key(k)) ? 1.0f : 0.0f; };
            auto padB = [&](int code) { return window.rawDown(code) ? 1.0f : 0.0f; };
            sandbox::city::ExcavatorControls& x = in.excavator;
            const glm::vec2 md = window.mouseDelta();
            const glm::vec2 ls = window.padStick(false), rs = window.padStick(true);
            x.tracks = key(K::W) - key(K::S) + padB(in_::padAxis(in_::RightTrigger, true)) - padB(in_::padAxis(in_::LeftTrigger, true));
            x.turn = key(K::A) - key(K::D) - rs.x;
            x.slew = std::clamp(-md.x * 0.08f, -1.0f, 1.0f) + key(K::Q) - key(K::E) - ls.x;
            x.boom = std::clamp(-md.y * 0.08f, -1.0f, 1.0f) + key(K::R) - key(K::V) - ls.y;
            x.stick = key(K::X) - key(K::Z) - rs.y + std::clamp(-window.scrollDelta(), -1.0f, 1.0f);
            x.bucket = float(window.isMouseDown(redline::MouseButton::Left)) - float(window.isMouseDown(redline::MouseButton::Right)) +
                       padB(in_::pad(in_::PadRB)) - padB(in_::pad(in_::PadLB));
            for (float* v : {&x.tracks, &x.turn, &x.slew, &x.boom, &x.stick, &x.bucket})
                *v = std::clamp(*v, -1.0f, 1.0f);
        }
        // Weapons (the camera this frame starts from is where the last frame's was).
        {
            const bool chasingNow = !flying && (driving || boating || biking);
            const glm::vec3 camPos = chasingNow ? chase.position() : follow.position();
            const glm::vec3 camDir = chasingNow ? chase.forward() : follow.forward();
            // The weapon grid first: while it's up the weapons read nothing else.
            sandbox::hud::WeaponGrid::Result gridPick;
            {
                if (opt.gridAt >= 0 && long(frame) == opt.gridAt - 1) {
                    for (int w = 1; w < sandbox::combat::kWeaponCount; ++w)
                        sim.combat().give(sandbox::combat::WeaponId(w), sandbox::combat::weaponInfo(sandbox::combat::WeaponId(w)).startAmmo);
                    sim.body().stock(sandbox::body::ItemId::Bandage, 3);
                    sim.body().stock(sandbox::body::ItemId::Painkillers, 2);
                    sim.body().stock(sandbox::body::ItemId::Cigarettes, 20);
                    sim.body().stock(sandbox::body::ItemId::ColdMedicine, 1);
                    sim.body().stock(sandbox::body::ItemId::NicotinePatch, 4);
                }
                gridItems.clear();
                for (const sandbox::body::ItemId it : sim.body().pocketItems())
                    gridItems.push_back({int(it), sandbox::body::itemInfo(it).name, sim.body().pocketCount(it)});
                const bool gridAllowed = !flying && !sim.inExcavator() && frontEnd.playing() && !mapOpen && !death.active() && !emoteWheel.open() &&
                                         sim.player().state() != sandbox::Player::State::Ragdoll;
                const bool scripted = opt.gridAt >= 0 && frame >= opt.gridAt;
                sandbox::hud::WeaponGrid::Input gi;
                gi.held = gridAllowed && (window.isKeyDown(redline::Key::Tab) || scripted);
                gi.mouse = window.mouseDelta();
                if (window.gamepadConnected())
                    gi.stick = window.padStick(true);
                if (scripted) {
                    const float ang = float(opt.gridSlot) * 3.14159265f / 4.0f;
                    gi.stick = glm::vec2(std::sin(ang), -std::cos(ang));
                    gi.switchTab = long(frame) == opt.gridAt + 1 && opt.gridTab == 1;
                }
                const float scroll = window.scrollDelta();
                gi.cycle = (window.wasKeyPressed(redline::Key::E) || scroll < 0.0f) ? 1
                           : (window.wasKeyPressed(redline::Key::Q) || scroll > 0.0f) ? -1 : 0;
                gi.switchTab = gi.switchTab || window.wasMousePressed(redline::MouseButton::Right);
                gi.click = window.wasMousePressed(redline::MouseButton::Left);
                gi.drop = window.wasKeyPressed(redline::Key::X);
                const float gridDt = std::clamp(rawDt, 0.0f, 0.25f);
                gridPick = weaponGrid.update(gi, sandbox::hud::handsOf(sim.combat()), gridGear, gridItems, gridDt);
                combatView.gridOpen = weaponGrid.open();
            }
            in.combat = combatView.readInput(window, sim.combat(), !flying && !driving && !sim.inExcavator(), !flying && driving, camPos, camDir);
            if (gridPick.selectWeapon >= 0)
                in.combat.select = gridPick.selectWeapon;
            if (gridPick.useItem >= 0) {
                const std::string said = sim.body().usePocket(sandbox::body::ItemId(gridPick.useItem));
                if (!said.empty())
                    popups.toasts.toast(sandbox::hud::ToastIcon::Health, sandbox::body::itemInfo(sandbox::body::ItemId(gridPick.useItem)).name, said);
            }
            if (gridPick.dropWeapon > 0 && !driving) {
                // Thrown down a step ahead: it lands as a pickup anyone can grab.
                const auto id = sandbox::combat::WeaponId(gridPick.dropWeapon);
                const int rounds = sim.combat().take(id);
                const glm::vec3 fwd = glm::normalize(glm::vec3(camDir.x, 0.0f, camDir.z) + glm::vec3(1e-4f, 0.0f, 0.0f));
                sim.fight().dropWeapon(uint8_t(id), rounds, sim.player().feet() + glm::vec3(0.0f, 1.0f, 0.0f) + fwd * 0.4f,
                                       fwd * 1.6f + glm::vec3(0.0f, 1.2f, 0.0f));
            }
            if (opt.aim)
                in.combat.aim = true;
            // The vehicle menu has the mouse and Q / E while it's open; in a vehicle the D-pad's
            // left and right are the signals (and the menu), not the weapons.
            if (vehicleMenu.open()) {
                in.combat.fire = in.combat.firePressed = in.combat.aim = false;
                in.combat.cycle = 0;
            }
            if (sim.playerCar() && (window.rawDown(redline::input::pad(redline::input::PadLeft)) ||
                                    window.rawDown(redline::input::pad(redline::input::PadRight))))
                in.combat.cycle = 0;
            if (opt.fireAt >= 0 && frame >= opt.fireAt && frame < opt.fireAt + std::max(opt.fireFor, 1L)) {
                in.combat.fire = true;
                in.combat.firePressed = frame == opt.fireAt;
            }
            if (opt.dummies && frame == 1)
                in.combat.spawnDummies = true;
            if (infiniteAmmo)
                in.combat.refillAmmo = true;
            if (bench.running)
                in.combat.fire = in.combat.aim = false;
            // E acts on the place prompt (not "next weapon") while one is up.
            if ((places->interactKeyTaken() || towerKeysTaken()) && in.combat.cycle > 0)
                in.combat.cycle = 0;
            if (bodyShops->keysTaken() && in.combat.cycle > 0)
                in.combat.cycle = 0; // E buys from the open shop menu
            // Hand to hand: strike = fire, guard = aim, Z kicks, 0 changes the fighting style, F held grabs.
            in.fight.strike = in.combat.firePressed;
            in.fight.guard = in.combat.aim;
            in.fight.kick = !flying && !driving && window.wasKeyPressed(redline::Key::Z) && !places->interactKeyTaken();
            in.fight.nextStyle = !flying && window.wasKeyPressed(redline::Key::Num0);
            // The holster key does nothing with fists up, so there it feints.
            in.fight.feint = !flying && !driving && window.wasKeyPressed(redline::Key::X) &&
                             in.combat.cycle == 0 && sim.combat().current() == sandbox::combat::WeaponId::Fists;
            in.enterHeld = !flying && window.isKeyDown(redline::Key::F);
            in.wakeUp = window.wasKeyPressed(redline::Key::Space) || window.wasKeyPressed(redline::Key::Enter);
            auto scripted = [&](long at, long len, long every) {
                return at >= 0 && frame >= at && frame < at + std::max(len, 1L) && (frame - at) % every == 0;
            };
            if (scripted(opt.punchAt, opt.punchFor, 16))
                in.fight.strike = true;
            if (scripted(opt.kickAt, opt.kickFor, 40))
                in.fight.kick = true;
            if (opt.guardAt >= 0 && frame >= opt.guardAt && frame < opt.guardAt + opt.guardFor)
                in.fight.guard = in.combat.aim = true;
            if (opt.grabAt >= 0 && frame >= opt.grabAt && frame < opt.grabAt + std::max(opt.grabFor, 1L)) {
                in.enterHeld = true;
                if (frame == opt.grabAt)
                    in.enterExit = true;
            }
        }
        // At a pool table: the bar game takes the keys (gigs J7, activities/Pool.h).
        sandbox::activities::PoolInput poolIn;
        if (!flying && !driving) {
            using redline::Key;
            poolIn.act = window.wasKeyPressed(Key::E);
            poolIn.leave = window.wasKeyPressed(Key::F);
            poolIn.shootHeld = window.isKeyDown(Key::Space) || (opt.poolShootAt >= 0 && frame >= opt.poolShootAt - 70 && frame < opt.poolShootAt);
            poolIn.aim = float(window.isKeyDown(Key::A)) - float(window.isKeyDown(Key::D));
            poolIn.fine = window.isKeyDown(Key::LeftShift);
            poolIn.english = {float(window.isKeyDown(Key::L)) - float(window.isKeyDown(Key::J)),
                              float(window.isKeyDown(Key::I)) - float(window.isKeyDown(Key::K))};
            poolIn.pick = int(window.wasKeyPressed(Key::W)) - int(window.wasKeyPressed(Key::S));
        }
        sandbox::activities::DartsInput dartsIn;
        if (!flying && !driving && !barPool.atTable()) {
            using redline::Key;
            dartsIn.act = window.wasKeyPressed(Key::E);
            dartsIn.leave = window.wasKeyPressed(Key::F);
            dartsIn.throwDart = window.wasKeyPressed(Key::Space) ||
                                (opt.dartsThrowAt >= 0 && frame >= opt.dartsThrowAt && (frame - opt.dartsThrowAt) % 60 == 0 &&
                                 frame - opt.dartsThrowAt <= 120);
            dartsIn.steady = window.isKeyDown(Key::LeftShift);
            dartsIn.move = {float(window.isKeyDown(Key::D)) - float(window.isKeyDown(Key::A)),
                            float(window.isKeyDown(Key::W)) - float(window.isKeyDown(Key::S))};
            dartsIn.pick = int(window.wasKeyPressed(Key::W)) - int(window.wasKeyPressed(Key::S));
        }
        sandbox::activities::ShuffleInput shuffleIn;
        if (!flying && !driving && !barPool.atTable() && !barDarts.atBoard()) {
            using redline::Key;
            shuffleIn.act = window.wasKeyPressed(Key::E);
            shuffleIn.leave = window.wasKeyPressed(Key::F);
            shuffleIn.shoot = window.isKeyDown(Key::Space) ||
                              (opt.shuffleShootAt >= 0 && frame >= opt.shuffleShootAt - opt.shuffleHold && frame < opt.shuffleShootAt);
            shuffleIn.move = {float(window.isKeyDown(Key::D)) - float(window.isKeyDown(Key::A)),
                              float(window.isKeyDown(Key::W)) - float(window.isKeyDown(Key::S))};
            shuffleIn.pick = int(window.wasKeyPressed(Key::W)) - int(window.wasKeyPressed(Key::S));
        }
        if (barShuffle.atBoard())
            dartsIn = {};
        sandbox::activities::BarDiceInput barDiceIn;
        if (!flying && !driving && !barPool.atTable() && !barDarts.atBoard() && !barShuffle.atBoard()) {
            using redline::Key;
            barDiceIn.act = window.wasKeyPressed(Key::E);
            barDiceIn.leave = window.wasKeyPressed(Key::F);
            barDiceIn.shake = window.wasKeyPressed(Key::Space);
            barDiceIn.stand = window.wasKeyPressed(Key::Enter);
            barDiceIn.shakeOfDay = window.wasKeyPressed(Key::Q);
            barDiceIn.pick = int(window.wasKeyPressed(Key::W)) - int(window.wasKeyPressed(Key::S));
            for (int k = 0; k < 5; ++k)
                if (window.wasKeyPressed(redline::Key(int(Key::Num1) + k)))
                    barDiceIn.toggle = k;
        }
        if (barDice.atCounter())
            dartsIn = {}, shuffleIn = {};
        sandbox::activities::CornholeInput bagsIn;
        if (!flying && !driving && !barPool.atTable() && !barDarts.atBoard() && !barShuffle.atBoard() && !barDice.atCounter()) {
            using redline::Key;
            bagsIn.act = window.wasKeyPressed(Key::E);
            bagsIn.leave = window.wasKeyPressed(Key::F);
            bagsIn.toss = window.isKeyDown(Key::Space) || (opt.bagsTossAt >= 0 && frame >= opt.bagsTossAt - 48 && frame < opt.bagsTossAt);
            bagsIn.lob = window.wasKeyPressed(Key::Q);
            bagsIn.flip = window.wasKeyPressed(Key::R);
            bagsIn.move = {float(window.isKeyDown(Key::D)) - float(window.isKeyDown(Key::A)),
                           float(window.isKeyDown(Key::W)) - float(window.isKeyDown(Key::S))};
            bagsIn.pick = int(window.wasKeyPressed(Key::W)) - int(window.wasKeyPressed(Key::S));
        }
        if (barCornhole.atLane())
            dartsIn = {}, shuffleIn = {}, barDiceIn = {};
        sandbox::activities::ParkChessInput chessIn;
        if (!flying && !driving && !barPool.atTable() && !barDarts.atBoard() && !barShuffle.atBoard() && !barDice.atCounter() &&
            !barCornhole.atLane()) {
            using redline::Key;
            chessIn.act = window.wasKeyPressed(Key::E) || window.wasKeyPressed(Key::Enter);
            chessIn.leave = window.wasKeyPressed(Key::F);
            chessIn.back = window.wasKeyPressed(Key::Backspace);
            chessIn.promo = window.wasKeyPressed(Key::Q);
            chessIn.dx = int(window.wasKeyPressed(Key::D)) - int(window.wasKeyPressed(Key::A));
            chessIn.dy = int(window.wasKeyPressed(Key::W)) - int(window.wasKeyPressed(Key::S));
            chessIn.pick = chessIn.dy;
        }
        if (parkChess.atTable())
            dartsIn = {}, shuffleIn = {}, barDiceIn = {}, bagsIn = {};
        sandbox::activities::GolfInput golfIn;
        if (!flying && !driving && !barPool.atTable() && !barDarts.atBoard() && !barShuffle.atBoard() && !barDice.atCounter() &&
            !barCornhole.atLane() && !parkChess.atTable()) {
            using redline::Key;
            golfIn.act = window.wasKeyPressed(Key::E);
            golfIn.leave = window.wasKeyPressed(Key::F);
            golfIn.swing = window.isKeyDown(Key::Space) || (opt.golfPuttAt >= 0 && frame >= opt.golfPuttAt - 50 && frame < opt.golfPuttAt);
            golfIn.aim = float(window.isKeyDown(Key::D)) - float(window.isKeyDown(Key::A));
        }
        if (golfRound.playing())
            dartsIn = {}, shuffleIn = {}, barDiceIn = {}, bagsIn = {}, chessIn = {};
        sandbox::activities::CageInput cageIn;
        if (!flying && !driving && !barPool.atTable() && !barDarts.atBoard() && !barShuffle.atBoard() && !barDice.atCounter() &&
            !barCornhole.atLane() && !parkChess.atTable() && !golfRound.playing()) {
            using redline::Key;
            cageIn.act = window.wasKeyPressed(Key::E);
            cageIn.leave = window.wasKeyPressed(Key::F);
            cageIn.swing = window.wasKeyPressed(Key::Space) || frame == opt.cageSwingAt;
            cageIn.aim = int(window.wasKeyPressed(Key::W)) - int(window.wasKeyPressed(Key::S));
        }
        if (battingCage.inCage())
            dartsIn = {}, shuffleIn = {}, barDiceIn = {}, bagsIn = {}, chessIn = {}, golfIn = {};
        sandbox::activities::RacewayInput kartIn;
        if (!flying && !driving && !barPool.atTable() && !barDarts.atBoard() && !barShuffle.atBoard() && !barDice.atCounter() &&
            !barCornhole.atLane() && !parkChess.atTable() && !golfRound.playing() && !battingCage.inCage()) {
            using redline::Key;
            kartIn.act = window.wasKeyPressed(Key::E);
            kartIn.leave = window.wasKeyPressed(Key::F);
            kartIn.throttle = float(window.isKeyDown(Key::W));
            kartIn.brake = float(window.isKeyDown(Key::S));
            kartIn.steer = float(window.isKeyDown(Key::D)) - float(window.isKeyDown(Key::A));
        }
        if (raceway.racing())
            dartsIn = {}, shuffleIn = {}, barDiceIn = {}, bagsIn = {}, chessIn = {}, golfIn = {}, cageIn = {};
        sandbox::activities::SkateKeys skateIn;
        if (!flying && !driving && !barPool.atTable() && !barDarts.atBoard() && !barShuffle.atBoard() && !barDice.atCounter() &&
            !barCornhole.atLane() && !parkChess.atTable() && !golfRound.playing() && !battingCage.inCage() && !raceway.racing()) {
            using redline::Key;
            skateIn.act = window.wasKeyPressed(Key::E);
            skateIn.leave = window.wasKeyPressed(Key::F);
            skateIn.push = float(window.isKeyDown(Key::W));
            skateIn.brake = float(window.isKeyDown(Key::S));
            skateIn.carve = float(window.isKeyDown(Key::D)) - float(window.isKeyDown(Key::A));
            skateIn.crouch = window.isKeyDown(Key::Space);
            skateIn.flip = window.wasKeyPressed(Key::Q);
        }
        if (skate.riding())
            dartsIn = {}, shuffleIn = {}, barDiceIn = {}, bagsIn = {}, chessIn = {}, golfIn = {}, cageIn = {}, kartIn = {};
        if (barPool.atTable() || barDarts.atBoard() || barShuffle.atBoard() || barDice.atCounter() || barCornhole.atLane() || parkChess.atTable() ||
            golfRound.playing() || battingCage.inCage() || raceway.racing() || skate.riding()) {
            static_cast<sandbox::PlayerInput&>(in) = sandbox::PlayerInput{};
            in.combat = {};
            in.fight = {};
            in.enterExit = in.enterHeld = false;
        }
        sandbox::PlaceInput placeIn;
        sandbox::buildings::TowerInput towerIn;
        if (!flying) {
            towerIn.interact = window.wasKeyPressed(redline::Key::E);
            towerIn.interactHeld = window.isKeyDown(redline::Key::E);
            towerIn.browse = int(window.wasKeyPressed(redline::Key::M)) - int(window.wasKeyPressed(redline::Key::N));
            placeIn.interact = window.wasKeyPressed(redline::Key::E);
            placeIn.interactHeld = window.isKeyDown(redline::Key::E);
            placeIn.browse = int(window.wasKeyPressed(redline::Key::M)) - int(window.wasKeyPressed(redline::Key::N));
            if (places->decorating() && window.isKeyDown(redline::Key::LeftShift))
                std::swap(placeIn.browse, placeIn.colour);
            placeIn.rotate = int(window.wasKeyPressed(redline::Key::C)) - int(window.wasKeyPressed(redline::Key::Z));
            placeIn.place = window.wasKeyPressed(redline::Key::Enter);
            placeIn.remove = window.wasKeyPressed(redline::Key::Backspace);
            placeIn.viewPos = driving ? chase.position() : follow.position();
            placeIn.viewDir = driving ? chase.forward() : follow.forward();
            if (window.wasKeyPressed(redline::Key::P))
                places->teleportNext(sim);
        }
        if (opt.place >= 0 && frame == 2) {
            places->teleport(sim, opt.place);
            faceCameraBehindPlayer();
        }
        // The body's shops and pocket.
        sandbox::body::ShopInput shopIn;
        sandbox::body::PocketInput pocketIn;
        {
            const bool onFootNow = !flying && !driving && sim.player().state() == sandbox::Player::State::OnFoot;
            if (!flying && bodyShops->keysTaken()) {
                shopIn.interact = placeIn.interact;
                shopIn.browse = placeIn.browse;
                placeIn.interact = false; // the menu has them
                placeIn.browse = 0;
                placeIn.interactHeld = false;
            }
            pocketIn = bodyView.readInput(window, onFootNow, bodyShops->keysTaken());
            if (sim.playerCar() && sim.carModels()[size_t(sim.playerCar()->model)].levers)
                pocketIn.togglePanel = false; // (I is a machine's lever)
            if (bodyView.panelOpen() && !bodyShops->keysTaken())
                placeIn.browse = 0;
            if (frame == 2) {
                if (opt.bodyPanel)
                    bodyView.setPanelOpen(true);
                // --body "drunk 6;break leg": dev commands, one after another.
                std::string cmds = opt.bodyCommands;
                size_t start = 0;
                while (start <= cmds.size() && !cmds.empty()) {
                    const size_t end = cmds.find(';', start);
                    const std::string c = cmds.substr(start, end == std::string::npos ? std::string::npos : end - start);
                    if (!c.empty())
                        redline::log::info(std::string("Body: ") + c + (sim.body().devCommand(c) ? "" : " (unknown)"));
                    if (end == std::string::npos)
                        break;
                    start = end + 1;
                }
            }
            if (opt.vendor >= 0 && frame == 3) {
                bodyShops->teleport(sim, opt.vendor);
                faceCameraBehindPlayer();
            }
            if (opt.vendorPick > 0 && frame == 6)
                shopIn.browse = opt.vendorPick;
        }
        if (opt.hasGo && frame == 2)
            sim.dropPlayerAt(opt.goX, opt.goZ, sim.player().yaw());
        if (opt.encounterAt >= 0 && frame == opt.encounterAt) {
            // Screenshot/test helper: a street event near Teo now.
            const sandbox::encounters::Kind kind = sandbox::encounters::kindFromName(opt.encounterKind);
            if (kind == sandbox::encounters::Kind::Count)
                redline::log::warn("--encounter: no such event \"" + opt.encounterKind + "\"");
            else
                redline::log::info(sim.startEncounter(kind, uint64_t(opt.seed) + 1u) ? std::string("Street event: ") + sandbox::encounters::kindInfo(kind).name
                                                                                     : "Street event: nobody near here to stage it with");
        }
        if (opt.diceAt >= 0 && frame >= opt.diceAt) {
            // Screenshot helper: a game, Teo beside it, and (mode 1 up) playing it by himself.
            static uint32_t id = 0;
            static long since = 0;
            const sandbox::dice::DiceSystem& dice = sim.dice();
            if (frame == opt.diceAt) {
                id = sim.startDiceGame(165.0f, opt.diceMode == 5 ? 1 : -1);
                redline::log::info(id ? "Dice game started" : "Dice game: nowhere near here");
                for (const auto& g : dice.games())
                    if (g->id == id) {
                        const glm::vec3 p = g->site.toWorld({1.9f, 0.0f, 2.5f});
                        sim.dropPlayerAt(p.x, p.z, g->site.yawToward({1.9f, 0.0f, 2.5f}, {0.0f, 0.0f, 0.5f}), g->site.wall.y + 2.0f);
                        faceCameraBehindPlayer();
                        redline::log::info("Dice game at " + std::to_string(p.x) + " " + std::to_string(p.z) + (g->site.stoop ? ", by a stoop" : ""));
                    }
                sim.dice().forceSore = opt.diceMode == 2;
                sim.dice().forceJump = opt.diceMode == 3;
            }
            if (opt.diceMode > 0 && id) {
                in.cash = places->cash();
                since = dice.playerIn() ? since + 1 : 0;
                if (!dice.playerIn())
                    in.diceAct = (frame - opt.diceAt) < 600 && frame % 30 == 0 && dice.jump().stage != sandbox::dice::DiceSystem::Jump::Stage::Demand;
                else if (!dice.choices().empty())
                    in.diceAct = frame % 60 == 0;
                if (dice.myThrow())
                    in.combat.fire = frame % 110 < 70;
                if (opt.diceMode == 3 && since == 900)
                    in.enterExit = true;
                if (opt.diceMode == 4 && since == 900)
                    sim.scatterDiceGame();
            }
        }
        if (opt.cityCrew == int(sandbox::city::CrewKind::Vendor) + int(sandbox::city::VendorKind::Count) + 3 && opt.cityCrewAt >= 0 &&
            frame > opt.cityCrewAt + 180 && frame < opt.cityCrewAt + 360 && sim.excavatorRide().phase == sandbox::ExcavatorRide::Phase::Seated)
            in.excavator.boom = 1.0f; // (--city-crew 23: show the arm going up)
        if (opt.cityCrew >= 0 && frame == opt.cityCrewAt) {
            const int vendorBase = int(sandbox::city::CrewKind::Vendor); // (13.. one per sandbox::city::VendorKind)
            const int newsBase = vendorBase + int(sandbox::city::VendorKind::Count);
            uint32_t ex = 0;
            if (opt.cityCrew == newsBase + 2 || opt.cityCrew == newsBase + 3) // an excavator 9 m ahead (+ climb straight in)
                ex = sim.parkExcavatorAhead(opt.cityCrew == newsBase + 3 ? 4.0f : 9.0f);
            if (ex && opt.cityCrew == newsBase + 3)
                sim.climbIntoExcavator(ex);
            const bool ok = ex ? true : opt.cityCrew == vendorBase + int(sandbox::city::VendorKind::Count) ? sim.sendNewsVan()
                            : opt.cityCrew == vendorBase + int(sandbox::city::VendorKind::Count) + 1 ? sim.sendNewsChopper()
                            : opt.cityCrew >= vendorBase
                                ? sim.sendStreetVendor(sandbox::city::VendorKind(std::min(opt.cityCrew - vendorBase, int(sandbox::city::VendorKind::Count) - 1)))
                                : sim.sendCityCrew(sandbox::city::CrewKind(std::clamp(opt.cityCrew, 0, int(sandbox::city::CrewKind::Count) - 1)));
            redline::log::info(std::string("City crew ") + std::to_string(opt.cityCrew) + (ok ? " sent" : " could not be sent"));
        }
        if (opt.crashDemo >= 0 && frame > opt.crashDemo && (frame - opt.crashDemo) % 30 == 0)
            for (const CrashRun& run : crashRuns) {
                const glm::vec3 p = run.car->current.position;
                redline::log::info("Crash demo frame " + std::to_string(frame) + ": model " + std::to_string(run.car->model) +
                                   " at " + std::to_string(p.x) + " " + std::to_string(p.y) + " " + std::to_string(p.z));
            }
        if (frame == opt.crashDemo)
            for (const CrashRun& run : crashRuns) {
                JPH::BodyInterface& bi = sim.physics().bodies();
                bi.SetLinearAndAngularVelocity(run.car->vehicle->body(), redline::physics::toJolt(run.velocity),
                                               redline::physics::toJolt(run.spin));
            }
        // Emergency services test keys: Shift+J sets the nearest car on fire (J alone is the gear wheel), K makes someone collapse.
        {
            const glm::vec3 here = sim.playerCar() ? sim.playerCar()->current.position : sim.player().feet();
            if ((!flying && window.wasKeyPressed(redline::Key::J) && window.rawDown(redline::input::key(redline::Key::LeftShift))) ||
                frame == opt.carFireAt)
                for (int k = 0; k < (frame == opt.carFireAt ? opt.carFires : 1); ++k)
                    redline::log::info(sim.igniteNearestCar(here) ? "A car is on fire" : "No car near enough to set on fire");
            if (frame == opt.carFireAt + 1 && opt.carFireAge > 0.0f)
                sim.services().ageCarFires(opt.carFireAge, opt.carFireOut);
            if (frame == opt.heatTest && !sim.playerCar()) {
                // Fire heat (fire/FireHeat.h): a burning car 6 m ahead of Teo and one parked 1.2 m beyond it, side by side.
                const glm::vec3 feet = sim.player().feet();
                const float yaw = sim.player().yaw();
                const glm::vec3 ahead(std::sin(yaw), 0.0f, std::cos(yaw));
                // (Both side on to Teo; the one alight nearer, so the side of the other that faces it faces him too.)
                const glm::vec3 at = feet + ahead * 6.0f + glm::vec3(0.0f, 0.4f, 0.0f);
                auto* burner = sim.spawnCar(0, 0x808080u, at, yaw + 1.5708f);
                const float width = burner ? 2.0f * sim.carModels()[size_t(burner->model)].halfExtents.x : 1.9f;
                auto* next = burner ? sim.spawnCar(0, 0x808080u, at + ahead * (width + 1.2f), yaw + 1.5708f) : nullptr;
                if (burner && next) {
                    sim.services().maxEngines = 0; // (no one comes to put it out)
                    sim.services().igniteCar(*burner, 0.0f);
                    sim.services().ageCarFires(110.0f, false);
                    redline::log::info("Heat test: car " + std::to_string(burner->id) + " alight, car " + std::to_string(next->id) +
                                       " beside it");
                } else {
                    redline::log::info("Heat test: no room to park the two cars");
                }
            }
            if (frame == opt.cookOffAt)
                redline::log::info(sim.cookOffNearestCar(flying ? camera.position : here, 0.05f) ? "A car is going up" : "No car near enough to blow up");
            if (window.wasKeyPressed(redline::Key::Comma)) {
                settings.minimap3d = !settings.minimap3d;
                redline::log::info(settings.minimap3d ? "Minimap: 3D buildings" : "Minimap: flat");
            }
            if (window.wasKeyPressed(redline::Key::O)) {
                serviceView.subtitles = !serviceView.subtitles;
                settings.subtitles = serviceView.subtitles;
                redline::log::info(serviceView.subtitles ? "Subtitles on" : "Subtitles off");
            }
            // Active ragdoll demos (screenshots): shove or shoot the person the camera follows, or the player.
            if (frame == opt.shoveAt || frame == opt.shootPedAt) {
                if (sandbox::Pedestrian* p = sim.pedestrians().find(pedCamId)) {
                    sandbox::motion::Hit h;
                    const glm::vec3 right(std::cos(p->yaw), 0.0f, -std::sin(p->yaw));
                    if (frame == opt.shoveAt) {
                        h.kind = sandbox::motion::Hit::Kind::Push;
                        h.bone = redline::physics::Chest;
                        h.impulse = right * (opt.shoveStrength * 75.0f);
                    } else {
                        h.kind = sandbox::motion::Hit::Kind::Bullet;
                        h.bone = redline::physics::Chest;
                        h.impulse = right * 12.0f;
                        h.severity = opt.shootSeverity;
                        h.collapse = opt.shootSeverity > 0.55f;
                        p->injury = std::max(p->injury, opt.shootSeverity);
                    }
                    sim.pedestrians().stagger(*p, h);
                    redline::log::info("Demo: hit the person on camera");
                }
            }
            if (frame == opt.shovePlayerAt) {
                sandbox::motion::Hit h;
                h.kind = sandbox::motion::Hit::Kind::Push;
                h.bone = redline::physics::Chest;
                const float yaw = sim.player().yaw();
                h.impulse = glm::vec3(std::cos(yaw), 0.0f, -std::sin(yaw)) * (opt.shovePlayerStrength * 75.0f);
                sim.player().stagger(h);
            }
            if ((!flying && window.wasKeyPressed(redline::Key::K) && !(sim.playerCar() && sim.carModels()[size_t(sim.playerCar()->model)].levers)) ||
                frame == opt.injureAt)
                redline::log::info(sim.injureNearestPerson(here) ? "Somebody collapsed" : "Nobody near enough");
            sim.services().scent().wet = wet; // rain washes a trail out faster
            if (frame == 2 && opt.noPatrols)
                sim.services().maxPolice = 0;
            // Patrol cars on the streets (three in town), unless switched off.
            sim.services().patrolCars = opt.noPatrols || !patrolsOn ? 0 : 3;
            if (frame == opt.airAt)
                sim.services().requestAir();
            if (frame == opt.armyAirAt)
                sim.services().requestArmyAir();
            if (frame == opt.armyBlockAt)
                sim.services().requestRoadblock(opt.armyBlockBlocks, 3, true);
            if (frame == opt.trapAt)
                sim.services().requestSpeedTrap(opt.trapBlocks);
            if (frame == opt.roadblockAt)
                sim.services().requestRoadblock(opt.roadblockBlocks, 2);
            if (opt.roadblockSpikes && opt.roadblockAt >= 0 && frame == opt.roadblockAt + 3 && sim.services().roadblock().active) {
                const auto& b = sim.services().roadblock().at;
                const glm::vec2 side = sandbox::rightOf(b.travel) * (world.world->roadWidth() * 0.5f);
                const glm::vec2 line = b.centre - b.travel * 8.0f;
                sim.services().throwSpikes(*world.world, line + side, line - side, sim.time());
            }
            if (frame == opt.trafficStopAt)
                sim.services().requestTrafficStop(opt.felonyStop);
            if (frame == 2 && opt.wanted > 0)
                sim.reportPlayer(opt.wanted);
        }
        // Hunting: E to skin and trade, C for the hunter's eye, number keys at the counter.
        {
            const bool onFootNow = !flying && !driving && sim.player().state() == sandbox::Player::State::OnFoot;
            in.hunting = huntingView.readInput(window, sim.hunting(), onFootNow);
            // The emote wheel (hold the middle mouse button): gestures on the spot.
            {
                sandbox::Player& pl = sim.player();
                const bool armed = sim.combat().current() != sandbox::combat::WeaponId::Fists;
                const bool fighting = pl.fightStance.mode != sandbox::fight::Stance::Mode::Off;
                // (the fly camera doesn't stop one: test runs film emotes with it)
                const bool free = pl.state() == sandbox::Player::State::OnFoot && !armed && !fighting;
                const int pick = emoteWheel.readInput(window, free && onFootNow && !combatView.wheelOpen() && !mapOpen);
                if (pick >= 0)
                    pl.emote.start(sandbox::motion::Emote(pick));
                if (frame == opt.emoteAt && opt.emote >= 0)
                    pl.emote.start(sandbox::motion::Emote(opt.emote));
                const glm::vec3 v = pl.velocity();
                if (pl.emote.emote >= 0 && (!free || glm::length(glm::vec2(v.x, v.z)) > 0.6f))
                    pl.emote.stop();
                pl.emote.step(dt);
            }
            if (opt.sense)
                in.hunting.sense = true;
            if (frame == opt.pressEAt)
                in.hunting.interact = in.hunting.interactHeld = true;
            if (opt.holdEFrom >= 0 && frame >= opt.holdEFrom)
                in.hunting.interactHeld = true;
            if (frame == opt.storePickAt)
                in.hunting.menuPick = opt.storePick - 1;
            if (sandbox::hunting::HuntingView::takesInteractKey(sim.hunting()))
                in.combat.cycle = std::min(in.combat.cycle, 0); // E skins / talks instead of changing weapons
            if (sandbox::hunting::HuntingView::takesNumberKeys(sim.hunting()))
                in.combat.select = -1;
            if (frame == 1) {
                const glm::vec3 feet = sim.player().feet();
                const float py = sim.player().yaw();
                const glm::vec2 fwd(std::sin(py), std::cos(py));
                const glm::vec2 me(feet.x, feet.z);
                if (opt.animals > 0.0f)
                    sim.wildlife().spawnShowcase(*world.world, feet + glm::vec3(fwd.x, 0.0f, fwd.y) * opt.animals,
                                                 std::atan2(-fwd.x, -fwd.y), opt.animalsPage);
                if (opt.snakeKind >= 0)
                    sim.wildlife().spawnSnake(*world.world, sandbox::wildlife::SnakeKind(opt.snakeKind % sandbox::wildlife::kSnakeKindCount),
                                              me + fwd * opt.snakeDistance, std::atan2(-fwd.x, -fwd.y) + 1.2f);
                if (opt.birdKind >= 0)
                    sim.wildlife().spawnFlock(*world.world, sandbox::wildlife::BirdKind(opt.birdKind % sandbox::wildlife::kBirdKindCount),
                                              me + fwd * opt.birdDistance, std::max(opt.birdCount, 1), true);
                if (opt.herdSpecies >= 0)
                    sim.wildlife().spawnGroup(*world.world, sandbox::wildlife::SpeciesId(opt.herdSpecies % sandbox::wildlife::kSpeciesCount),
                                              me + fwd * opt.herdDistance, std::max(opt.herdCount, 1));
                if (opt.legend >= 0)
                    sim.wildlife().spawnLegendary(*world.world, opt.legend % sandbox::wildlife::kLegendaryCount,
                                                  me + fwd * opt.legendDistance);
                if (opt.pose)
                    for (const auto& a : sim.wildlife().animals())
                        a->posing = true;
            }
        }
        // The auto pound's gate: E pays the fees and gets your car back.
        in.cash = places->cash();
        if (!flying && !driving && sim.city().keysTaken() && sim.payphonePrompt().empty() && !sim.grid().keysTaken()) {
            in.cityAct = window.wasKeyPressed(redline::Key::E) || frame == opt.pressEAt;
            in.cityBrowse = window.wasKeyPressed(redline::Key::N); // (a vendor's menu)
            placeIn.interact = placeIn.interactHeld = false;
            in.hunting.interact = in.hunting.interactHeld = false;
        }
        // A dice game: E gets in and does what's picked (A/D, W/S pick; fire shakes and throws; F walks away).
        if (!flying && !driving && sim.dice().takesKeys() && sim.payphonePrompt().empty() && !sim.grid().keysTaken()) {
            in.diceAct |= window.wasKeyPressed(redline::Key::E) || frame == opt.pressEAt;
            placeIn.interact = placeIn.interactHeld = false;
            in.hunting.interact = in.hunting.interactHeld = false;
            in.combat.cycle = std::min(in.combat.cycle, 0);
            if (sim.dice().playerIn() && window.wasKeyPressed(redline::Key::C))
                diceView.ownCamera = !diceView.ownCamera;
        }
        // A street event: E helps (pick up the bag, give it back, give them a ride), E held does the other thing.
        sim.encountersPaused = missions && missions->active();
        if (!flying && sim.encounters().takesKeys() && sim.payphonePrompt().empty() && !sim.grid().keysTaken() && !sim.dice().takesKeys()) {
            in.encounterAct |= window.wasKeyPressed(redline::Key::E) || frame == opt.pressEAt;
            in.encounterHeld = window.isKeyDown(redline::Key::E) || (opt.holdEFrom >= 0 && frame >= opt.holdEFrom);
            placeIn.interact = placeIn.interactHeld = false;
            in.hunting.interact = in.hunting.interactHeld = false;
            in.cityAct = false;
        }
        // Unit 0's annex door: E opens the emergency cooling valve.
        if (!flying && !driving && !sim.reactorPrompt().empty()) {
            in.reactorValve = window.wasKeyPressed(redline::Key::E) || frame == opt.pressEAt;
            placeIn.interact = placeIn.interactHeld = false;
            in.hunting.interact = in.hunting.interactHeld = false;
        }
        if (!flying && !driving && !sim.payphonePrompt().empty() && !sim.grid().keysTaken()) {
            in.payphone = window.wasKeyPressed(redline::Key::E) || frame == opt.pressEAt;
            placeIn.interact = placeIn.interactHeld = false;
            in.hunting.interact = in.hunting.interactHeld = false;
        }
        // Something in a home you could pocket (I4c): a wallet on the nightstand, a watch, a roll of cash.
        stealthView.extraPrompt.clear();
        if (interiorSys && !flying && !driving && !sim.grid().keysTaken() && sim.payphonePrompt().empty()) {
            const float yaw = follow.yawRadians();
            // The generated buildings' lifts: call one at a landing, pick a floor inside.
            sandbox::interiors::LiftInput liftIn;
            liftIn.interact = window.wasKeyPressed(redline::Key::E) || frame == opt.pressEAt;
            liftIn.browse = towerIn.browse;
            interiorSys->lifts().update(sim.player().feet(), liftIn);
            if (lean)
                lean->update(sim.player().feet(), liftIn.interact);
            if (lean && !lean->prompt().empty()) {
                stealthView.extraPrompt = lean->prompt();
                if (liftIn.interact) {
                    placeIn.interact = placeIn.interactHeld = false;
                    towerIn.interact = towerIn.interactHeld = false;
                    in.hunting.interact = in.hunting.interactHeld = false;
                }
            } else if (!interiorSys->lifts().prompt().empty()) {
                stealthView.extraPrompt = interiorSys->lifts().prompt();
                if (liftIn.interact || liftIn.browse) {
                    placeIn.interact = placeIn.interactHeld = false;
                    towerIn.interact = towerIn.interactHeld = false;
                    towerIn.browse = 0;
                    in.hunting.interact = in.hunting.interactHeld = false;
                }
            } else if (const auto* lp = interiorSys->lootAt(sim.player().feet(), glm::vec3(std::sin(yaw), 0.0f, -std::cos(yaw)))) {
                stealthView.extraPrompt = std::string("E: take ") + sandbox::interiors::propName(lp->prop);
                if (window.wasKeyPressed(redline::Key::E) || frame == opt.pressEAt) {
                    const auto got = interiorSys->take(*lp);
                    std::string line = std::string("Took ") + sandbox::interiors::propName(got.prop);
                    switch (sandbox::interiors::propLoot(got.prop)) {
                    case sandbox::interiors::Loot::Pills:
                        sim.body().stock(sandbox::body::ItemId::Painkillers, got.count);
                        line += " (" + std::to_string(got.count) + " painkillers)";
                        break;
                    case sandbox::interiors::Loot::Beer:
                        sim.body().stock(sandbox::body::ItemId::Beer, got.count);
                        break;
                    default:
                        if (got.value > 0) {
                            places->addCash(got.value);
                            line += "  +$" + std::to_string(got.value);
                        }
                        break;
                    }
                    frontEnd.toast(line);
                    placeIn.interact = placeIn.interactHeld = false;
                    towerIn.interact = towerIn.interactHeld = false;
                    in.hunting.interact = in.hunting.interactHeld = false;
                }
            } else if (const auto* door = interiorSys->lockedDoorAt(sim.player().feet(),
                                                                    glm::vec3(std::sin(yaw), 0.0f, -std::cos(yaw)))) {
                // A locked door (closed shop, a flat nobody's home in, the hotel's keycard rooms):
                // kick it in. Every kick is loud; the one that gives is a crime people call in.
                stealthView.extraPrompt = (door->sign.empty() ? std::string("Locked") : door->sign) + "   E: kick it in";
                if (window.wasKeyPressed(redline::Key::E) || frame == opt.pressEAt) {
                    const auto k = interiorSys->kick(*door);
                    in.fight.kick = true; // Teo puts his foot to it
                    sandbox::Disturbance noise;
                    noise.kind = sandbox::Disturbance::Kind::Panic;
                    noise.position = k.at;
                    noise.radius = k.broke ? 22.0f : 8.0f;
                    noise.crime = k.broke;
                    noise.what = k.home ? "someone kicking in an apartment door" : "someone breaking into a building";
                    noise.stars = 1;
                    sim.disturb(noise);
                    frontEnd.toast(k.broke ? "The door gives" : "Thud. The frame holds");
                    placeIn.interact = placeIn.interactHeld = false;
                    towerIn.interact = towerIn.interactHeld = false;
                    in.hunting.interact = in.hunting.interactHeld = false;
                }
            }
        }
        if (interiorSys && !furnitureStream.pieces().empty()) {
            // The hand-built wardrobes, dressers and cabinets: E opens the door or drawer Teo looks at;
            // the people at home go to theirs now and then.
            sandbox::interiors::PieceUseInput pu;
            pu.feet = sim.player().feet();
            pu.viewPos = follow.position();
            pu.viewDir = follow.forward();
            pu.canUse = !flying && !driving && stealthView.extraPrompt.empty() && !sim.grid().keysTaken();
            pu.interact = pu.canUse && (window.wasKeyPressed(redline::Key::E) || frame == opt.pressEAt);
            pu.hour = std::fmod(sim.body().clock(), 24.0);
            pu.dt = dt;
            std::vector<sandbox::interiors::PieceUser> users;
            if (occupants)
                for (const auto& o : occupants->present())
                    if (!o.asleep && o.kind == sandbox::interiors::Spot::Kind::Stand)
                        users.push_back({o.id, o.feet, o.yaw});
            pieceUse.update(*interiorSys, furnitureStream.pieces(), pu, users);
            if (!pieceUse.prompt().empty())
                stealthView.extraPrompt = pieceUse.prompt();
            if (pieceUse.used()) {
                placeIn.interact = placeIn.interactHeld = false;
                towerIn.interact = towerIn.interactHeld = false;
                in.hunting.interact = in.hunting.interactHeld = false;
            }
        }
        if (!flying && !driving && sim.grid().keysTaken()) {
            in.power.interact = placeIn.interact || window.wasKeyPressed(redline::Key::E) || frame == opt.pressEAt;
            in.power.interactHeld = window.isKeyDown(redline::Key::E) || (opt.holdEFrom >= 0 && frame >= opt.holdEFrom);
            placeIn.interact = placeIn.interactHeld = false;
            in.hunting.interact = in.hunting.interactHeld = false;
            in.combat.cycle = std::min(in.combat.cycle, 0);
        }
        if (!flying && !driving) {
            in.move.y = float(window.isKeyDown(redline::Key::W)) - float(window.isKeyDown(redline::Key::S));
            in.move.x = float(window.isKeyDown(redline::Key::D)) - float(window.isKeyDown(redline::Key::A));
            in.sprint = window.isKeyDown(redline::Key::LeftShift);
            in.walk = window.isKeyDown(redline::Key::LeftAlt);
            in.crouch = window.wasKeyPressed(redline::Key::LeftControl); // sneak (toggles)
            if (opt.crouch && frame == 2 && !sim.player().crouched())
                in.crouch = true;
            in.jump = window.wasKeyPressed(redline::Key::Space);
            in.toggleRagdoll = window.wasKeyPressed(redline::Key::R) && !sandbox::combat::CombatView::reloadKeyTaken(sim.combat());
            in.dropProp = window.wasKeyPressed(redline::Key::G) && !sandbox::combat::CombatView::detonateKeyTaken(sim.combat());
            if (opt.walk > 0) {
                in.move.y = 1.0f;
                in.walk = opt.walk == 1;
                in.sprint = opt.walk >= 3;
            }
            if (frame == opt.ragdollAt)
                in.toggleRagdoll = true;
        } else if (opt.walk > 0 && opt.playerCam >= 0 && !driving) { // --walk filmed by --player-cam
            in.move = opt.walkStop >= 0 && frame >= opt.walkStop ? glm::vec2(0.0f) : opt.walkTurn >= 0 && frame >= opt.walkTurn ? glm::vec2(1.0f, 0.0f) : glm::vec2(0.0f, 1.0f);
            in.walk = opt.walk == 1;
            in.sprint = opt.walk >= 3;
        }
        // Teo's phone (phone/Phone.h): Up arrow / D-pad up takes it out.
        {
            sandbox::Player& pl = sim.player();
            const bool onFootNow = !flying && !driving && !boating && !biking && pl.state() == sandbox::Player::State::OnFoot;
            const bool fighting = pl.fightStance.mode != sandbox::fight::Stance::Mode::Off;
            const bool inVehicle = !flying && (driving || boating || biking);
            phoneCtx.time = sim.time();
            phoneCtx.hour = float(std::fmod(sim.body().clock(), 24.0)); // the same clock as the HUD
            {
                const sandbox::hunting::GameDate d = sim.hunting().date();
                phoneCtx.date = std::string(d.monthName()) + " " + std::to_string(d.dayOfMonth());
            }
            phoneCtx.onFoot = onFootNow;
            phoneCtx.driving = inVehicle;
            phoneCtx.canHold = (onFootNow || inVehicle) && !fighting && pl.emote.emote < 0 && !sim.dice().playerIn();
            phoneCtx.busy = !frontEnd.playing() || mapOpen || (missions && missions->letterbox() > 0.5f) ||
                            (missions && missions->current() && missionVoice.speaking());
            phoneCtx.wanted = sim.services().wanted().stars();
            phoneCtx.danger = phoneCtx.wanted > 0 || fighting;
            phoneCtx.signal = sandbox::phone::signalBars(*world.world, sim.playerCar() ? sim.playerCar()->current.position : pl.feet());
            phoneCtx.voiceBusy = missionVoice.speaking();
            phoneCtx.storyFlag = [&story](const std::string& k) { return story.get(k) != 0; };
            sandbox::phone::PhoneInput pin = phoneView.readInput(
                window, !flying && frontEnd.playing() && !mapOpen && !combatView.wheelOpen() && !emoteWheel.open());
            // The camera app keeps the mouse (left click is the shutter, the wheel zooms): it doesn't put the phone away.
            const bool cameraOpen = phone.inCamera() && onFootNow;
            // A phone's no use before there were masts for it to find: it stays in his pocket.
            const bool phoneless = tt && !sandbox::era::filming(tt->circuits.present.year);
            if (phoneless) {
                if (pin.toggle && !phone.out())
                    serviceView.message("No signal in " + std::to_string(tt->circuits.present.year), float(sim.time()));
                pin = {};
                phoneCtx.signal = 0;
                phoneCtx.busy = true; // nobody rings
            }
            pin.forceAway = phoneless || (!cameraOpen && (window.isMouseDown(redline::MouseButton::Right) ||
                                             window.isMouseDown(redline::MouseButton::Left))) ||
                            combatView.wheelOpen();
            if (!cameraOpen) {
                pin.shutter = pin.flip = false;
                pin.zoom = 0.0f;
            } else {
                // No punches, no aiming, no getting into a car (F flips the camera).
                in.combat.fire = in.combat.firePressed = in.combat.aim = false;
                in.enterExit = false;
            }
            if (frame == opt.phoneShootAt)
                pin.shutter = true;
            if (frame == opt.phoneAt && opt.phoneApp.empty())
                pin.toggle = true;
            if (frame == opt.phoneRingAt)
                phone.incomingCall("ma", sandbox::phone::content::incomingCall("ma", 1u, phoneCtx.hour));
            if (opt.phoneAnswer && opt.phoneRingAt >= 0 && frame == opt.phoneRingAt + 60)
                pin.toggle = true;
            if (opt.phone911At >= 0 && frame == opt.phone911At)
                phone.dialForTest911(opt.phone911, phoneCtx);
            if (!opt.phoneApp.empty() && frame == opt.phoneAt) {
                phone.showForTest(opt.phoneApp);
                if (opt.phonePose >= 0)
                    phone.setSelfiePoseForTest(sandbox::phone::SelfiePose(std::clamp(opt.phonePose, 0, int(sandbox::phone::SelfiePose::Count) - 1)));
                if (opt.phoneFilter >= 0)
                    phone.setFilterForTest(opt.phoneFilter);
            }
            if (!opt.phoneThenApp.empty() && frame == opt.phoneThenAt)
                phone.showForTest(opt.phoneThenApp);
            sandbox::phone::PhoneOutput po;
            const bool wasUp = phone.takesInput();
            phone.step(pin, phoneCtx, float(dt), po);
            // A gig offer pinged: taking the phone out opens straight on it.
            if (phone.takesInput() && !wasUp && gigs.board.offer())
                phone.openApp(gigScreen(gigs.board.offer()->app));
            // The gig apps: offers, the run in progress (gigs/GigSession.h).
            if (missions) {
                if (frame == 2 && !opt.gigApp.empty())
                    for (int a = 0; a < sandbox::gigs::kAppCount; ++a)
                        if (opt.gigApp == sandbox::gigs::appKey(sandbox::gigs::App(a)) || opt.gigApp == "all") {
                            gigs.goOnline(sandbox::gigs::App(a));
                            gigs.board.forceOfferSoon();
                        }
                if (opt.gigAcceptAt >= 0 && frame == opt.gigAcceptAt)
                    gigs.acceptOffer(sim, *missions, story);
                gigs.frame(sim, *missions, story, frontEnd.playing() && !mapOpen && !warming, float(dt));
            }
            if (phone.takesInput() != wasUp)
                window.setBindings(phone.takesInput() ? sandbox::phone::PhoneView::phoneBindings(settings.bindings) : settings.bindings);
            if (!warming) {
                phoneView.playSounds(phone, po);
                phoneView.padFeel(window, phone, po, settings.vibration ? settings.vibrationStrength : 0.0f);
            }
            if (po.takePhoto) {
                renderer.captureFrame = true; // this frame, without the HUD (saved below once it's drawn)
                photoWanted = true;
            }
            if (!po.deletePhoto.empty())
                sandbox::phone::deletePhotoFiles(po.deletePhoto);
            for (const sandbox::phone::CallLine& l : po.say) {
                sandbox::story::SpokenLine sl;
                const sandbox::phone::Contact* c = phone.contact(l.who);
                sl.who = l.who == "teo" ? "Teo" : c ? c->name : l.who;
                sl.cast = l.who;
                sl.text = l.text;
                sl.voice = l.who == "teo" ? 1 : c ? c->voice : 0;
                sl.phone = l.who != "teo";
                sl.duration = sandbox::phone::lineSeconds(l.text);
                sl.serial = ++phoneSerial;
                redline::log::info("[phone] " + sl.who + ": " + sl.text);
                if (!warming)
                    (l.who == "teo" && teoVoice.say(sl.text)) ? void() : missionVoice.say(sl);
                phoneView.setCaption(sl.who, sl.text, sl.duration + 0.4f);
            }
            if (po.stopVoice) {
                missionVoice.stop();
                teoVoice.stop();
            }
            if (po.call911) {
                const sandbox::EmergencyServices::PhoneCallAnswer a = sim.phone911(po.call911);
                phone.emergencyAnswer(a.operatorLine);
                phone.notify("911", a.banner);
                redline::log::info("[phone] 911: " + a.banner);
            }
            pl.phoneRaise = phone.raise();
            pl.phoneAtEar = phone.onCall() || (phone.call().state == sandbox::phone::CallState::Ended && phone.raise() > 0.0f &&
                                               phone.screen() == sandbox::phone::Screen::Call);
            sim.playerOnPhone = inVehicle && phone.up() && !phone.onCall();
            // The camera app: Teo turns to shoot where the camera looks (or turns his back on it for a
            // selfie, the lens at arm's length in front of him).
            if (phone.inCamera() && onFootNow) {
                const glm::vec3 f = follow.forward();
                const bool selfie = phone.camera().selfie;
                pl.phoneCamera = selfie ? 2 : 1;
                pl.phoneCameraYaw = selfie ? std::atan2(-f.x, -f.z) : std::atan2(f.x, f.z);
                pl.phoneCameraAt = phoneLensAt;
                pl.selfiePose = int(phone.camera().pose);
                in.walk = true; // framing a shot: no running
            } else {
                pl.phoneCamera = 0;
            }
            if (phone.takesInput()) {
                // Phone in hand: no sprinting, jumping or ducking (the pad's A and B work the phone).
                in.jump = false;
                in.sprint = false;
                in.crouch = false;
            }
        }
        if (!flying && biking) {
            // On a bike: W pedal (Shift out of the saddle), S both brakes, A/D steer, Space the back brake
            // alone (skid), Ctrl a bunny hop, Q/E the rider's weight back (wheelie) or forward over the bars.
            redline::physics::DriverInput& d = in.drive;
            d.throttle = window.isKeyDown(redline::Key::W) ? 1.0f : std::max(opt.throttle, 0.0f);
            d.brake = window.isKeyDown(redline::Key::S) ? 1.0f : 0.0f;
            d.steer = float(window.isKeyDown(redline::Key::D)) - float(window.isKeyDown(redline::Key::A));
            if (d.steer == 0.0f)
                d.steer = opt.steer;
            d.handbrake = window.isKeyDown(redline::Key::Space) ||
                          (opt.handbrakeAt >= 0 && frame >= opt.handbrakeAt && frame < opt.handbrakeAt + 60);
            if (opt.brakeAt >= 0 && frame >= opt.brakeAt) {
                d.throttle = 0.0f;
                d.brake = 1.0f;
            }
            in.bikeLean = float(window.isKeyDown(redline::Key::E)) - float(window.isKeyDown(redline::Key::Q));
            if (in.bikeLean == 0.0f)
                in.bikeLean = opt.bikeLean;
            in.sprint = window.isKeyDown(redline::Key::LeftShift) || opt.walk >= 3;
            in.jump = window.wasKeyPressed(redline::Key::LeftControl) || frame == opt.bikeHopAt;
            in.move = glm::vec2(0.0f);
            in.crouch = false;
            in.bikeBell = window.wasKeyPressed(redline::Key::H);
            in.bikeGearUp = window.wasKeyPressed(redline::Key::C);
            in.bikeGearDown = window.wasKeyPressed(redline::Key::Z);
            in.bikeSiren = window.wasKeyPressed(redline::Key::G) || (frame == 1 && opt.bikeSiren);
        }
        const bool piloting = sim.playerAircraft() != nullptr;
        if (!flying && piloting) {
            // At an aircraft's controls: W/S push and pull (nose down / up), A/D roll (and the nosewheel
            // tiller while taxiing), Q/E the rudder pedals, Shift/Ctrl thrust up and down (held), Space the
            // brakes, P the parking brake, G the gear, X/Z flaps down/up a detent, B the speed brake (on the
            // ground: arms the ground spoilers), R held: reverse thrust.
            sandbox::aircraft::FlightInput& f = in.flight;
            f.pitch = float(window.isKeyDown(redline::Key::S)) - float(window.isKeyDown(redline::Key::W));
            f.roll = float(window.isKeyDown(redline::Key::D)) - float(window.isKeyDown(redline::Key::A));
            f.yaw = float(window.isKeyDown(redline::Key::E)) - float(window.isKeyDown(redline::Key::Q));
            f.tiller = f.roll;
            f.throttle = float(window.isKeyDown(redline::Key::LeftShift)) - float(window.isKeyDown(redline::Key::LeftControl));
            f.brakes = window.isKeyDown(redline::Key::Space) ? 1.0f : 0.0f;
            f.parkingBrake = window.wasKeyPressed(redline::Key::P);
            f.gear = window.wasKeyPressed(redline::Key::G);
            f.flaps = int(window.wasKeyPressed(redline::Key::X)) - int(window.wasKeyPressed(redline::Key::Z));
            f.spoilers = window.wasKeyPressed(redline::Key::B);
            f.reverse = window.isKeyDown(redline::Key::R);
            in.move = glm::vec2(0.0f);
            in.jump = in.sprint = in.crouch = false;
            in.drive = {};
        }
        in.blast = !piloting && (window.wasKeyPressed(redline::Key::B) || frame == opt.blastAt);
        // Y aboard an aircraft: the crew's pilot flies (a tour round Kaskaw), or takes the controls back.
        // ... and in an RV or coach you can walk about in: a driver takes the wheel, pulls over or drives on (WalkInSim).
        in.askPilot = !flying && (sim.playerAircraft() || sim.cabinAircraft() || sim.seatAircraft() || sim.walkInCar() ||
                                  (sim.playerCar() && sim.carModels()[size_t(sim.playerCar()->model)].walk)) &&
                      window.wasKeyPressed(redline::Key::Y);
        if (opt.takeoverAt >= 0 && frame >= opt.takeoverAt) {
            const long t = frame - opt.takeoverAt;
            if (t == 0) {
                const auto& cat = sandbox::aircraft::aircraftCatalogue();
                for (size_t i = 0; i < cat.size(); ++i)
                    if (cat[i].slug == opt.takeoverModel && sandbox::aircraft::aircraftAvailable(int(i))) {
                        sandbox::aircraft::Aircraft* a = sim.aircraft().spawnFlying(
                            int(i), sim.player().feet() + glm::vec3(0.0f, 600.0f, 0.0f), sim.player().yaw(), 130.0f);
                        if (!a)
                            break;
                        a->state.throttleLever = 0.6f;
                        a->state.n1.fill(0.6f);
                        streamer.preload(a->position, 600.0f);
                        aircraftView.prefetch(a->model); // (as the dev menu does: not in the bare far shell)
                        if (opt.takeoverPilot) {
                            sim.askPilot(*a);
                            const sandbox::aircraft::AirPackInfo* info = sim.aircraft().info(*a);
                            sim.seatPlayerInAircraft(*a, info && info->point("seat_first") ? std::string("seat_first") : sim.aircraft().passengerSeat(*a));
                        } else {
                            sim.putPlayerInCockpit(*a);
                        }
                        flying = false;
                        redline::log::info("Take-over (" + std::string(opt.takeoverPilot ? "pilot" : "by hand") + "): " + cat[i].name);
                        break;
                    }
            } else if (t == 6 || t == 18) {
                in.askPilot = sim.playerAircraft() || sim.cabinAircraft() || sim.seatAircraft();
            } else if (t == 12 && sim.seatAircraft()) {
                in.enterExit = true; // F: up out of the seat
                redline::log::info("Take-over: out of the seat");
            }
        }
        if (frame == opt.knockProps) {
            redline::log::info("Knocked over " + std::to_string(sim.knockPropsNear(14.0f)) + " pieces of street furniture");
            for (const auto& k : sim.propKnocks().knocked())
                std::fprintf(stderr, "  knocked kind %d at %.1f %.1f %.1f\n", int(k.prop.kind), k.prop.position.x, k.prop.position.y, k.prop.position.z);
        }
        // On foot, the horn key says hello to the person in front (with Sprint held: needles them).
        if (!flying && !driving && !biking && (window.wasKeyPressed(redline::Key::H) || frame == opt.greetAt)) {
            if (window.isKeyDown(redline::Key::LeftShift) || opt.greetNeedle)
                in.antagonize = true;
            else
                in.greet = true;
        }
        if (!flying && !driving && !piloting && window.wasKeyPressed(redline::Key::X)) {
            // Put the weapon away (fists), or take the last one out again.
            static sandbox::combat::WeaponId stowed = sandbox::combat::WeaponId::Pistol;
            const sandbox::combat::WeaponId now = sim.combat().current();
            if (now != sandbox::combat::WeaponId::Fists) {
                stowed = now;
                in.combat.select = int(sandbox::combat::WeaponId::Fists);
            } else {
                in.combat.select = int(stowed);
            }
        }
        // Missions: a choice's number keys (not the weapons'), retry or give up after failing, autoplay.
        sandbox::story::MissionInput missionIn;
        {
            if (frame == 2)
                for (const auto& [key, value] : opt.storyFlags)
                    story.set(key, value);
            if (frame == 2 && opt.newStory)
                newStory();
            else if (frame == 2 && !opt.mission.empty() && (missions->goToStart(sim, opt.mission), !missions->start(sim, story, opt.mission)))
                redline::log::warn("No mission called " + opt.mission);
            const sandbox::story::ChoiceView& choice = missions->choice();
            if (choice.open) {
                for (int k = 0; k < std::min(int(choice.options.size()), 9); ++k)
                    if (window.wasKeyPressed(redline::Key(int(redline::Key::Num1) + k)))
                        missionIn.choose = k + 1;
                in.combat.select = -1;
            }
            if (choice.open && frontEnd.playing()) { // a gamepad: the d-pad picks (left 1, up 2, right 3, down 4)
                namespace pin = redline::input;
                const pin::PadButton dpad[] = {pin::PadLeft, pin::PadUp, pin::PadRight, pin::PadDown};
                for (int k = 0; k < std::min(int(choice.options.size()), 4); ++k)
                    if (window.rawPressed(pin::pad(dpad[k])))
                        missionIn.choose = k + 1;
            }
            if (missions->failed()) {
                namespace pin = redline::input;
                missionIn.retry = window.wasKeyPressed(redline::Key::Enter) || window.rawPressed(pin::pad(pin::PadA));
                missionIn.giveUp = window.wasKeyPressed(redline::Key::Backspace) || window.rawPressed(pin::pad(pin::PadY));
            }
            if (missions->letterbox() > 0.5f)
                missionIn.skipLine = window.wasKeyPressed(redline::Key::Space);
            missionIn.look = liveForward; // (last frame's view: what Teo has looked at, for tails)
            if (opt.missionAutoplay || devMissionAutoplay)
                missions->autopilot(sim, missionIn, opt.missionAutoplay ? opt.missionAnswer : devMissionAnswer);
        }
        // Equipment (gear/): the gear wheel on J, the tool in his hands, worn things.
        {
            using namespace sandbox::gear;
            sandbox::Player& pl = sim.player();
            GearKit& kit = gearSys.kit();
            // (--player-cam films Teo with the fly camera: his gear still works for the screenshot.)
            const bool onFootG = (!flying || opt.playerCam >= 0) && !driving && !boating && pl.state() == sandbox::Player::State::OnFoot;
            const bool allowedG = !flying && frontEnd.playing() && !mapOpen && !combatView.wheelOpen() && !emoteWheel.open() &&
                                  !phone.takesInput() && (onFootG || driving || boating);
            gearView.holdWheel = opt.gearWheel >= 0 && frame >= opt.gearWheel;
            GearInput gin = gearView.readInput(window, gearSys, allowedG || gearView.holdWheel);
            if (!opt.gearPick.empty() && frame == opt.gearAt) {
                // --gear flashlight,duffel,headphones: the hand tool into his hands, the rest on him.
                std::string list = opt.gearPick + ",";
                for (size_t a = 0, b; (b = list.find(',', a)) != std::string::npos; a = b + 1) {
                    const std::string key = list.substr(a, b - a);
                    const GearId id = gearByKey(key);
                    if (id == GearId::Count)
                        redline::log::warn("--gear: no item called " + key);
                    else if (gearInfo(id).carry == Carry::Hand)
                        gin.pick = int(id);
                    else
                        kit.setWorn(id, true);
                }
            }
            if (opt.gearMask >= 0 && frame == opt.gearAt) {
                kit.setMask(MaskKind(std::clamp(opt.gearMask, 0, kMaskCount - 1)));
                kit.setWorn(GearId::Mask, true);
            }
            if (opt.gearRaise >= 0 && frame >= opt.gearRaise)
                gin.aim = true;
            if (opt.hasGearLook && frame >= opt.gearAt) {
                follow.yaw = opt.gearLook[0];
                follow.pitch = opt.gearLook[1];
            }
            if (frame == opt.gearUse)
                gin.use = gin.usePressed = true;
            // Under water with the scuba set on, the metal detector still works (the lake bed).
            const bool gearDiving = pl.state() == sandbox::Player::State::Swimming && kit.worn(GearId::Scuba);
            const bool detectorDive = gearDiving && (kit.held() == GearId::MetalDetector || gin.pick == int(GearId::MetalDetector));
            // In a car: only the worn things and switches come off the wheel.
            if (!onFootG && !detectorDive && gin.pick >= 0 && gearInfo(GearId(gin.pick)).carry == Carry::Hand)
                gin.pick = -1;
            // A tool out puts the gun away; reaching for a weapon puts the tool away.
            if (gin.pick >= 0 && gearInfo(GearId(gin.pick)).carry == Carry::Hand && kit.held() != GearId(gin.pick))
                in.combat.select = int(sandbox::combat::WeaponId::Fists);
            else if (kit.held() != GearId::Count && (in.combat.select > int(sandbox::combat::WeaponId::Fists) || in.combat.cycle != 0))
                gin.holster = true;
            if (!onFootG && !detectorDive && kit.held() != GearId::Count)
                kit.holster(); // got into a car, fell, swam: it goes back in the pocket
            GearWorld gw;
            gw.time = float(sim.time());
            gw.hour = peopleHour();
            gw.onFoot = onFootG || detectorDive;
            gw.canUse = (onFootG && pl.fightStance.mode == sandbox::fight::Stance::Mode::Off) || detectorDive;
            // The metal detector: what's under the coil. Buried things are laid out per 6 m cell from
            // the world's seed by the kind of ground (beach sand, park and field soil, the lake and
            // river beds); streets, buildings and rock hold nothing.
            gw.seed = seed;
            gw.ground = [&world](glm::vec2 p, float& height) {
                using sandbox::gear::Ground;
                const sandbox::World& wd = *world.world;
                const sandbox::Island& isl = wd.island();
                height = isl.heightAt(p);
                if (height < sandbox::kWaterLevel) {
                    if (isl.river(p).distance < isl.river(p).halfWidth + 2.0f)
                        return isl.river(p).walled ? Ground::None : Ground::RiverBed;
                    return isl.inLake(p) ? Ground::LakeBed : Ground::Sand; // the ocean's shallows
                }
                if (isl.mountainAmount(p) > 0.55f)
                    return Ground::None; // rock
                const int bx = wd.blockX(p.x), bz = wd.blockZ(p.y);
                const float lx = p.x - wd.origin().x - float(bx) * wd.pitch();
                const float lz = p.y - wd.origin().y - float(bz) * wd.pitch();
                const bool inBlock = lx < wd.settings().blockSize && lz < wd.settings().blockSize;
                const float shore = isl.shoreDistance(p);
                if (shore >= 0.0f && shore < 45.0f && height < sandbox::kWaterLevel + 3.5f && isl.cliffHeight(p) < 2.0f)
                    return Ground::Sand; // the beach
                switch (wd.blockKind(bx, bz)) {
                case sandbox::BlockKind::Shore:
                    return inBlock ? Ground::Sand : Ground::None;
                case sandbox::BlockKind::Park:
                    return inBlock ? Ground::Soil : Ground::None;
                case sandbox::BlockKind::Rural:
                case sandbox::BlockKind::Corridor:
                case sandbox::BlockKind::River:
                    return Ground::Soil;
                default:
                    return Ground::None;
                }
            };
            {
                const sandbox::gear::GearHold& hh = pl.gearHold;
                const glm::quat facing = glm::angleAxis(pl.yaw(), glm::vec3(0, 1, 0));
                if (hh.posed && kit.held() == GearId::MetalDetector) {
                    // The coil's centre in the detector's model (grip at the origin, +Z ahead).
                    glm::vec3 fwd = glm::normalize(facing * hh.forwardModel);
                    glm::vec3 x = glm::cross(facing * hh.upModel, fwd);
                    x = glm::dot(x, x) > 1e-8f ? glm::normalize(x) : glm::vec3(1, 0, 0);
                    const glm::vec3 y = glm::cross(fwd, x);
                    gw.coil = pl.feet() + facing * hh.gripModel + y * -0.72f + fwd * 1.0f;
                } else {
                    // Diving (or not posed): held out ahead of him and down.
                    gw.coil = pl.bones()[redline::physics::Head].position + facing * glm::vec3(0.0f, -0.5f, 0.8f);
                }
            }
            gw.found = [&places](const std::string& what, int dollars) {
                // What a pawn shop would give for it, straight into the wallet (the handgun is worth
                // nothing to anyone honest).
                if (dollars > 0 && places)
                    places->addCash(dollars);
                redline::log::info("[gear] dug up " + what + " ($" + std::to_string(dollars) + ")");
            };
            gw.eye = pl.bones()[redline::physics::Head].position + glm::vec3(0.0f, 0.11f, 0.0f);
            gw.viewPos = follow.position();
            gw.viewDir = follow.forward();
            gw.rayDistance = [&sim](const glm::vec3& from, const glm::vec3& dir, float max) {
                const redline::physics::RayHit h = sim.physics().castRay(from, from + dir * max, false);
                return h.hit ? h.fraction * max : -1.0f;
            };
            gw.targets = [&sim, &gw] {
                // People and cars near the line of sight (GearSystem picks the one in the reticle).
                std::vector<GearWorld::Target> out;
                for (const auto& p : sim.pedestrians().people()) {
                    const glm::vec3 c = p->position + glm::vec3(0.0f, 1.2f, 0.0f);
                    const glm::vec3 d = c - gw.viewPos;
                    const float len = glm::length(d);
                    if (len < 2.0f || len > 1500.0f || glm::dot(d / len, gw.viewDir) < 0.995f)
                        continue;
                    out.push_back({p->id, 0, c, "Person"});
                }
                for (const auto& a : sim.traffic().agents()) {
                    const glm::vec3 c = a->position + glm::vec3(0.0f, 0.8f, 0.0f);
                    const glm::vec3 d = c - gw.viewPos;
                    const float len = glm::length(d);
                    if (len < 3.0f || len > 1500.0f || glm::dot(d / len, gw.viewDir) < 0.995f)
                        continue;
                    out.push_back({a->id, 1, c, "Car"});
                }
                return out;
            };
            gw.locate = [&sim](uint32_t id, int kind, glm::vec3& at) {
                if (kind == 0) {
                    if (const sandbox::Pedestrian* p = sim.pedestrians().find(id)) {
                        at = p->position;
                        return true;
                    }
                    return false;
                }
                for (const auto& a : sim.traffic().agents())
                    if (a->id == id) {
                        at = a->position;
                        return true;
                    }
                return false;
            };
            gw.heal = [&sim](float amount) {
                if (sim.health() >= 99.5f)
                    return false;
                sim.changeHealth(amount);
                return true;
            };
            const bool pausedG = (opt.pauseAt >= 0 && frame >= opt.pauseAt) || frontEnd.pausesGame() || mapOpen;
            if (!pausedG)
                gearSys.step(gin, gw, float(dt));
            if ((!opt.gearPick.empty() || opt.gearMask >= 0) && frame == opt.gearAt + 30)
                redline::log::info(std::string("[gear] in hand: ") + (kit.held() == GearId::Count ? "nothing" : gearInfo(kit.held()).key) +
                                   ", mask " + (kit.masked() ? maskInfo(kit.mask()).key : "off") + " (" +
                                   std::to_string(gearSys.maskBlend()) + "), duffel " + (kit.worn(GearId::Duffel) ? "on" : "off") +
                                   ", hold posed " + (pl.gearHold.posed ? "yes" : "no"));
            if (gearSys.takePhoto() && !renderer.captureFrame) {
                renderer.captureFrame = true; // saved into the phone's gallery below, once drawn
                gearPhoto = true;
                photoWanted = true;
            }
            // The arms: holding it, raised to the eyes, pointed.
            const GearId held = kit.held();
            GearHold& gh = pl.gearHold;
            gh.pose = onFootG && held != GearId::Count && !gearSys.handledElsewhere() ? holdPoseFor(held) : HoldPose::None;
            gh.raise = held == GearId::Flashlight ? (gin.aim ? 1.0f : 0.0f) : gearSys.raise();
            gh.aimPitch = std::asin(std::clamp(follow.forward().y, -1.0f, 1.0f));
            gh.time = float(sim.time());
            gh.work = gearSys.working();
            pl.gearAim = gh.pose != HoldPose::None && gin.aim;
            if (pl.gearAim)
                pl.aimYaw = std::atan2(follow.forward().x, follow.forward().z);
            // No punches or gunfire while a tool is in his hands: the mouse is the tool's.
            if (gearSys.handsBusy() && !gearSys.handledElsewhere()) {
                in.combat.fire = in.combat.firePressed = in.combat.aim = false;
                in.fight.strike = in.fight.guard = false;
            }
            // Witnesses describe the mask, the bag, the tool.
            sim.setGearLook(gearSys.maskDescription(), gearSys.carryingDescription(), gearSys.toolDescription());
            const glm::vec3 ear = follow.position();
            const glm::vec3 earRight = glm::normalize(glm::cross(follow.forward(), glm::vec3(0, 1, 0)));
            gearView.update(gearSys, float(dt), ear, earRight, pausedG || warming);
        }
        in.cameraYaw = follow.yawRadians();
        if (arrival.active) {
            // A teleport loading in (Arrival): ask for the ground and the streets there, a frame at a time, until
            // both are in (or 8 s, a world that can't make it). The game holds meanwhile.
            redline::profile::Scope scope("teleport: arriving");
            ++arrival.frames;
            const glm::vec3 there{arrival.at.x, sim.player().feet().y, arrival.at.y};
            const bool ground = sim.warmCollision(there, 60.0f);
            const float streets = streamer.areaReady(sim.player().focus(), kArrivalRadius);
            streamer.setUploadBudget(kArrivalUploadMs);
            const double waited = window.time() - arrival.started;
            const bool giveUp = waited > 8.0 && arrival.frames >= 30; // (frames too: a slow test machine's frame can take seconds)
            if ((ground && streets >= 1.0f) || giveUp) {
                if (giveUp)
                    redline::log::warn("Teleport: gave up waiting for " + arrival.name);
                sim.dropPlayerAt(arrival.at.x, arrival.at.y, arrival.yaw); // the ground's there: no wait now
                faceCameraBehindPlayer();
                streamer.setUploadBudget(uploadBudgetMs);
                arrival.active = false;
                frontEnd.dev().notify("Teleported to " + arrival.name);
                redline::log::info("Teleport: " + arrival.name + " ready in " + std::to_string(int(waited * 1000.0 + 0.5)) +
                                   " ms over " + std::to_string(arrival.frames) + " frames");
            }
        } else if (arrival.black > 0.0f) {
            arrival.black = std::max(0.0f, arrival.black - float(rawDt) / 0.35f);
        }
        const bool paused = (opt.pauseAt >= 0 && frame >= opt.pauseAt) || frontEnd.pausesGame() || arrival.active;
        {
            // The pause menu just opened: a picture of the world for a save made from it.
            static bool menuWasUp = false;
            if (frontEnd.pausesGame() && !menuWasUp && frontEnd.inGame()) {
                requestPicture();
                pictureForPause = true;
            }
            menuWasUp = frontEnd.pausesGame();
        }
        if (opt.pauseAt >= 0 && frame == opt.pauseAt)
            redline::log::info("Paused at frame " + std::to_string(frame));
        // Paused (or the full map is up): the world's sounds stop too, only the menus speak.
        // The intro and title screen too: the live city behind the menu is seen, not
        // heard (no birds or traffic over the logo and the menu theme).
        if (audio)
            audio->paused = frontEnd.pausesGame() || mapOpen || frontEnd.showsTitle();
        // The weapon wheel slows everything down while it's open, and keeps the mouse off the camera.
        const bool wheelOpen = combatView.wheelOpen() || emoteWheel.open() || vehicleMenu.open() || gearView.wheelOpen() ||
                               (opt.wheelAt >= 0 && frame >= opt.wheelAt);
        {
            // The vehicle menu and the weapon wheel slow the world to a tenth, easing in over
            // 0.35 s and back out over 0.3 s (never a pause: you keep driving); the emote wheel to 30%.
            const bool deep = vehicleMenu.open() || combatView.wheelOpen() || (opt.wheelAt >= 0 && frame >= opt.wheelAt);
            const float target = deep ? 0.1f : emoteWheel.open() ? 0.3f : 1.0f;
            const float rate = (target < wheelSlow ? 0.9f / 0.35f : 0.9f / 0.3f) * float(dt);
            wheelSlow = target < wheelSlow ? std::max(target, wheelSlow - rate) : std::min(target, wheelSlow + rate);
        }
        follow.mouseLook = !wheelOpen && !mapOpen;
        chase.mouseLook = !wheelOpen && !mapOpen;
        // Accessibility (game speed, slow motion while aiming) and the dev menu's time scale.
        float speed = std::clamp(settings.gameSpeed, 0.5f, 1.0f) * devTimeScale;
        if (settings.aimSlowMotion && sim.combat().aiming() && !sim.playerCar())
            speed *= 0.4f;
        speed *= beats.timeScale(); // an action beat's moment of slow motion
        speed *= death.timeScale(); // the death sequence's quarter speed
        if (long(frame) == opt.dieAt)
            sim.changeHealth(-1000.0f);
        if (!paused && !mapOpen) {
            const float step = dt * wheelSlow * weaponGrid.timeScale() * speed; // the weapon grid eases to a tenth on its own
            sim.setDaylight(1.0f - std::clamp(environment.nightLights, 0.0f, 1.0f));
            {
                // The automatic headlights' sensor: how light it is, and whether it's pouring.
                const glm::vec3 at = sim.playerCar() ? sim.playerCar()->current.position : sim.player().feet();
                const float sunUp = std::clamp((environment.sunDirection.y + 0.04f) / 0.24f, 0.0f, 1.0f);
                sim.cars().setAmbient(std::min(1.0f - std::clamp(environment.nightLights, 0.0f, 1.0f), sunUp * sunUp * (3.0f - 2.0f * sunUp)),
                                      sim.weather().at(at).rainRate > 6.0f);
            }
            if (frame == opt.crimeScene) {
                const float yaw = sim.player().yaw();
                sim.stageCrimeScene(sim.player().feet() + glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw)) * 2.0f);
            }
            if (frame == opt.feud && !sim.stageFeud(opt.feudBlows))
                std::printf("--feud: not two residents near Teo\n");
            if (frame == opt.funeral) {
                const glm::vec3 me = sim.player().feet();
                const uint32_t id = sim.life().census().residentOn(world.world->blockX(me.x), world.world->blockZ(me.z), 1);
                if (id && sim.holdFuneral(id) > 0)
                    if (const auto* f = sim.life().changes().funeralFor(id)) {
                        glm::vec2 d{0.0f};
                        for (uint32_t g : sim.funeralGoers())
                            if (const auto* p = sim.pedestrians().find(g))
                                d += glm::vec2(p->position.x, p->position.z) - f->door;
                        d = glm::length(d) > 0.1f ? glm::normalize(d) : glm::vec2(0.0f, 1.0f);
                        const glm::vec2 at = f->door + d * 7.0f;
                        sim.spawnPlayer(glm::vec3(at.x, me.y + 0.3f, at.y), std::atan2(f->door.x - at.x, f->door.y - at.y));
                    }
            }
            if (frame == opt.memorial) {
                const float yaw = sim.player().yaw();
                sim.stageMemorial(sim.player().feet() + glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw)) * 2.5f, yaw + 3.14159f, true);
            }
            if (frame == 3 && (opt.blackout >= 0 || opt.blow >= 0) && !sim.grid().substations().empty()) {
                const int n = (opt.blow >= 0 ? opt.blow : opt.blackout) % int(sim.grid().substations().size());
                sim.grid().knockOut(n, opt.blow >= 0, sim.time());
            }
            sim.pedestrians().hour = peopleHour();
            redline::profile::Scope simScope("simulation");
            if (tt) {
                // The time car: X lifts it off its wheels; in the air the pedals work the booster and the
                // brakes, Space and Ctrl take it up and down.
                const bool atWheel = !flying && sim.playerCar() && sim.playerCar()->id == tt->carId;
                if (atWheel && (window.wasKeyPressed(redline::Key::X) || frame == opt.hoverAt))
                    tt->toggleHover();
                tt->hoverInput = {};
                if (atWheel && tt->hover.flying()) {
                    auto& h = tt->hoverInput;
                    h.throttle = in.drive.throttle;
                    h.brake = in.drive.brake;
                    h.steer = in.drive.steer;
                    h.climb = float(window.isKeyDown(redline::Key::Space)) - float(window.isKeyDown(redline::Key::LeftControl));
                    if (opt.climbAt >= 0 && frame >= opt.climbAt)
                        h.climb = 1.0f;
                    in.drive = {};
                }
            }
            if (tt)
                in.combat.spawnDummies = false; // T is the time car's key here
            if (frame == 3 && opt.settle > 0.0f) {
                sim.pedestrians().clear(); // (a crowd of its own round wherever Teo has been put)
                for (float t = 0.0f; t < opt.settle; t += sandbox::Simulation::kStep)
                    sim.update({}, sandbox::Simulation::kStep);
                sim.pedestrians().takeBarks(); // (said by now)
                const glm::vec3 me = sim.playerCar() ? sim.playerCar()->current.position : sim.player().feet();
                int near = 0;
                for (const auto& p : sim.pedestrians().people())
                    if (!p->hidden && !p->seatedIn && glm::length(p->position - me) < 40.0f)
                        redline::log::info("Settled " + std::to_string(++near) + ": " + sandbox::shockReactionName(p->shockReaction) + " at " +
                                           std::to_string(int(p->position.x)) + " " + std::to_string(int(p->position.z)));
            }
            sim.update(in, step);
            { redline::profile::Scope s("sim: places"); places->update(sim, placeIn, step); }
            if (frame == opt.poolDemoAt)
                barPool.demo(sim, *places);
            if (opt.poolAim != 0.0f && frame == opt.poolDemoAt + 2) {
                sandbox::activities::PoolInput turn;
                turn.aim = 1.0f;
                barPool.update(sim, *places, turn, places->cash(), opt.poolAim / 1.1f);
            }
            if (barDarts.atBoard())
                poolIn = {}; // (one bar game at a time)
            { redline::profile::Scope s("sim: bar pool"); barPool.update(sim, *places, poolIn, places->cash(), step); }
            if (frame == opt.dartsDemoAt)
                barDarts.demo(sim, *places);
            { redline::profile::Scope s("sim: bar darts"); barDarts.update(sim, *places, barPool.atTable() ? sandbox::activities::DartsInput{} : dartsIn, places->cash(), step); }
            if (const int won = barDarts.takeCash())
                places->addCash(won);
            if (frame == opt.shuffleDemoAt)
                barShuffle.demo(sim, *places);
            { redline::profile::Scope s("sim: bar shuffle"); barShuffle.update(sim, *places, barPool.atTable() || barDarts.atBoard() ? sandbox::activities::ShuffleInput{} : shuffleIn,
                              places->cash(), step); }
            if (const int won = barShuffle.takeCash())
                places->addCash(won);
            if (frame == opt.barDiceDemoAt)
                barDice.demo(sim, *places);
            { redline::profile::Scope s("sim: bar dice"); barDice.update(sim, *places, barPool.atTable() || barDarts.atBoard() || barShuffle.atBoard() ? sandbox::activities::BarDiceInput{} : barDiceIn,
                           places->cash(), step); }
            if (const int won = barDice.takeCash())
                places->addCash(won);
            if (frame == opt.bagsDemoAt)
                barCornhole.demo(sim, *places);
            { redline::profile::Scope s("sim: cornhole"); barCornhole.update(sim, *places, bagsIn, places->cash(), step); }
            if (const int won = barCornhole.takeCash())
                places->addCash(won);
            if (frame == opt.chessDemoAt)
                parkChess.demo(sim, *places);
            { redline::profile::Scope s("sim: chess"); parkChess.update(sim, *places, chessIn, places->cash(), step); }
            if (const int won = parkChess.takeCash())
                places->addCash(won);
            if (frame == opt.golfDemoAt)
                golfRound.demo(sim, *places, int(opt.golfDemoHole));
            { redline::profile::Scope s("sim: golf"); golfRound.update(sim, *places, golfIn, places->cash(), step); }
            if (const int paid = golfRound.takeCash())
                places->addCash(paid);
            if (frame == opt.cageDemoAt)
                battingCage.demo(sim, *places, int(opt.cageDemoCage));
            { redline::profile::Scope s("sim: batting cage"); battingCage.update(sim, *places, cageIn, places->cash(), step); }
            if (const int paid = battingCage.takeCash())
                places->addCash(paid);
            if (frame == opt.kartDemoAt)
                raceway.demo(sim, *places, float(opt.kartDemoSeconds));
            { redline::profile::Scope s("sim: raceway"); raceway.update(sim, *places, kartIn, places->cash(), step); }
            if (const int paid = raceway.takeCash())
                places->addCash(paid);
            if (frame == opt.skateDemoAt)
                skate.demo(sim, *places, int(opt.skateDemoLine), 0.0f);
            { redline::profile::Scope s("sim: skate"); skate.update(sim, *places, skateIn, places->cash(), step); }
            if (const int paid = skate.takeCash())
                places->addCash(paid);
            if (const int won = barPool.takeCash())
                places->addCash(won);
            {
                // Loose valuables: the loot physics, E to take, G to drop.
                sandbox::valuables::LootInput lootIn;
                const bool onFootNow = !flying && !driving && sim.player().state() == sandbox::Player::State::OnFoot;
                lootIn.onFoot = onFootNow;
                lootIn.feet = sim.player().feet();
                lootIn.viewPos = placeIn.viewPos;
                lootIn.viewDir = placeIn.viewDir;
                if (onFootNow && !places->interactKeyTaken()) {
                    lootIn.take = window.wasKeyPressed(redline::Key::E) || frame == opt.pressEAt;
                    lootIn.takeHeld = window.isKeyDown(redline::Key::E) || (opt.holdEFrom >= 0 && frame >= opt.holdEFrom);
                    lootIn.drop = window.wasKeyPressed(redline::Key::G);
                }
                if (frame == opt.lootDemoAt) {
                    // A spread on the ground in front of Teo: every family, a row each.
                    const glm::vec3 feet = sim.player().feet();
                    // With a fixed --camera the spread goes where that camera looks.
                    glm::vec3 fw = flying ? camera.forward() : placeIn.viewDir;
                    fw.y = 0.0f;
                    fw = glm::length(fw) > 1e-3f ? glm::normalize(fw) : glm::vec3(0, 0, -1);
                    auto& cat = sandbox::valuables::catalogue();
                    const float ground = feet.y;
                    uint32_t seed = 77;
                    std::printf("[redline] Loot demo: spread from %.2f %.2f %.2f toward %.2f %.2f\n", feet.x, feet.y, feet.z, fw.x, fw.z);
                    std::fflush(stdout);
                    if (!opt.lootDemoKind.empty()) {
                        loot.scatter(cat.find(opt.lootDemoKind), 6, feet + fw * 1.2f + glm::vec3(0, ground - feet.y, 0), {0.25f, 0.25f}, seed);
                    } else {
                        // Every family, a row each, the gems in two rows of a dozen.
                        using F = sandbox::valuables::Family;
                        std::vector<std::vector<int>> rows;
                        for (F f : {F::Gem, F::Gem, F::Coin, F::Jewelry, F::Metal, F::Cash, F::Paper, F::Gadget, F::Bag}) {
                            const std::vector<int> kinds = cat.ofFamily(f);
                            const bool second = f == F::Gem && !rows.empty();
                            const int n = std::min<int>(int(kinds.size()), f == F::Gem ? 12 : 8);
                            std::vector<int> row;
                            for (int i = 0; i < n; ++i)
                                row.push_back(kinds[(size_t(2 * i + (second ? 1 : 0)) * kinds.size()) / size_t(2 * std::max(n, 1))]);
                            rows.push_back(row);
                        }
                        loot.layOut(rows, glm::vec3(feet.x, ground, feet.z) + fw * 0.7f, fw);
                    }
                }
                { redline::profile::Scope s("sim: loot"); loot.update(step, lootIn); }
                if (opt.lootDemoAt >= 0 && (frame == opt.lootDemoAt + 1 || frame == opt.lootDemoAt + 20)) {
                    // What the demo spread did: are the things where they were put, and what do they rest on?
                    int alive = 0;
                    float low = 1e9f, high = -1e9f;
                    for (const auto& it : loot.items())
                        if (it.alive) {
                            ++alive;
                            low = std::min(low, it.pose.position.y);
                            high = std::max(high, it.pose.position.y);
                        }
                    std::printf("[redline] Loot demo: %d things, heights %.2f..%.2f, %d loot bodies, %d mirrored from the world, %d awake\n", alive,
                                low, high, loot.physics().bodyCount(), loot.physics().mirroredCount(), loot.physics().awakeCount());
                    std::fflush(stdout);
                }
            }
            sim.homeDoors.clear();
            for (const auto& pl : places->places())
                if (pl.owned)
                    sim.homeDoors.push_back(pl.design.entrance);
            {
                redline::profile::Scope s("sim: towers");
                for (auto& t : towers) {
                    t->update(sim.player(), towerIn, step);
                    t->updateVisitors(sim);
                }
            }
            if (interiorSys) {
                interiorSys->setHour(float(std::fmod(sim.body().clock(), 24.0))); // the HUD's clock
                // People walking about open doors too (unlocked ones; they don't carry your keys).
                static std::vector<glm::vec3> walkers;
                walkers.clear();
                // Flying the dev camera: the rooms round the camera, not round Teo left behind.
                const glm::vec3 pf = flying ? camera.position - glm::vec3(0.0f, 1.6f, 0.0f) : sim.player().feet();
                for (const auto& person : sim.pedestrians().people()) {
                    if (person->stationed)
                        continue; // staff and people at home stay put (they open nothing)
                    const glm::vec3 d = person->position - pf;
                    if (d.x * d.x + d.z * d.z < 40.0f * 40.0f && walkers.size() < 64)
                        walkers.push_back(person->position);
                }
                interiorSys->update(pf, step, &walkers);
                // Who's home, asleep or on shift in the rooms round you (I10b).
                if (occupants) {
                    if (sim.pedestriansEnabled) {
                        occupantsRefresh -= step;
                        if (occupantsRefresh <= 0.0f) {
                            occupantsRefresh = occupants->refreshEvery;
                            occupants->refresh(*interiorSys, sim.life(), pf);
                            interiorSys->setSleepers(occupants->sleepers()); // lights out round the beds
                        }
                        occupants->sync(sim.pedestrians());
                        if (opt.interior >= 0 && frame == 6)
                            for (const auto& o : occupants->present())
                                std::printf("[redline] Occupant: %s at %.2f %.2f %.2f yaw %.0f (%s)\n", o.what.c_str(), o.feet.x,
                                            o.feet.y, o.feet.z, glm::degrees(o.yaw),
                                            sandbox::interiors::spotKindName(o.kind));
                    } else if (occupants->inWorld() > 0) {
                        occupants->clear(sim.pedestrians());
                    }
                }
                if (opt.liftCall >= 0 && frame == 2)
                    interiorSys->lifts().callAll(opt.liftCall, true);
                if (lean && opt.leanAt >= 0 && frame == opt.leanAt)
                    lean->start();
            }
            if (collection) {
                redline::profile::Scope s("sim: collection");
                std::vector<std::string> said;
                collection->update(sim, story, said);
                if (bigGarage && opt.marinaGarage && frame == 3) {
                    // A full garage for the pictures: by slug, in the bays the garage numbers (its school bus bay too).
                    auto bySlug = [](const char* slug) {
                        const auto& cat = sandbox::carCatalogue();
                        for (size_t i = 0; i < cat.size(); ++i)
                            if (cat[i].slug == slug)
                                return int(i);
                        return -1;
                    };
                    const auto& bays = sandbox::buildings::marinaGarageBays(*world.world);
                    auto numbered = [&](int n) {
                        for (size_t i = 0; i < bays.size(); ++i)
                            if (bays[i].number == n)
                                return int(i);
                        return -1;
                    };
                    bigGarage->park(sim, sandbox::buildings::marinaGarageReserved(*world.world, "school-bus"),
                                    sandbox::carModelWithLivery(sandbox::Livery::SchoolBus), 0u, -6.0f);
                    bigGarage->park(sim, numbered(4), sandbox::carModelWithLivery(sandbox::Livery::SemiTractor), 7u, 7.5f, semiTrailerModel(0));
                    bigGarage->park(sim, numbered(5), bySlug("prairie-coach-metroline-40"), 3u, -6.0f);
                    bigGarage->park(sim, numbered(8), bySlug("halberd-skyline-107"), 0u, -5.0f);
                    bigGarage->park(sim, numbered(10), bySlug("mani-tex-mex-40124-boom-truck"), 0u, -6.0f);
                    bigGarage->park(sim, numbered(13), bySlug("garland-g-650-mover-26"), 2u, 0.0f);
                }
                if (bigGarage && bigGarage->update(sim, said))
                    places->persist(); // kept a big vehicle (or one was driven out): autosave
                for (const std::string& line : said)
                    frontEnd.toast(line);
            }
            { redline::profile::Scope s("sim: dispatch desk"); sim.services().setDispatchDesk(places->dispatchDesk(sim)); }
            { redline::profile::Scope s("sim: body shops"); bodyShops->update(sim, *places, shopIn, step); }
            { redline::profile::Scope s("sim: body view"); bodyView.update(sim, pocketIn, dt * speed); }
            { redline::profile::Scope s("sim: missions"); missions->update(sim, story, missionIn, step); }
            {
                // The step budget tripped: say so (with what the step spent its time on), at most every 10 s.
                static uint64_t droppedBefore = 0;
                static double lastSlowNote = -1e9;
                if (sim.stepsDropped() > droppedBefore && now - lastSlowNote > 10.0) {
                    lastSlowNote = now;
                    std::string what;
                    for (const redline::profile::Section& s : redline::profile::thisFrame())
                        if (s.ms >= 1.0f && std::string(s.name).rfind("sim: ", 0) == 0)
                            what += (what.empty() ? "" : ", ") + std::string(s.name + 5) + " " + std::to_string(int(s.ms + 0.5f));
                    redline::log::warn("Simulation over its time budget (last step " + std::to_string(int(sim.lastStepMs() + 0.5f)) +
                                       " ms): game time slowed to keep the frame rate. Last frame's slow parts: " +
                                       (what.empty() ? std::string("none listed") : what));
                    liveStats.mark(now, "simulation over budget");
                }
                droppedBefore = sim.stepsDropped();
            }
            playSeconds += step;
            {
                // The stats page counts itself by watching (save/StatsTracker.h).
                sandbox::save::StatsFrame sf;
                sf.dt = step;
                sf.flying = flying;
                if (const sandbox::Car* car = sim.playerCar()) {
                    sf.position = car->current.position;
                    sf.inCar = true;
                    const auto& cm = sandbox::carCatalogue()[size_t(car->model)];
                    sf.vehicle = cm.make + " " + cm.model;
                } else if (const sandbox::water::Boat* boat = sim.playerBoat()) {
                    sf.position = boat->current.position;
                    sf.onBoat = true;
                    sf.vehicle = sim.boats().design(*boat).name;
                } else {
                    sf.position = sim.player().feet();
                    sf.swimming = sim.player().swimming();
                }
                sf.stars = sim.services().wanted().stars();
                sf.flatlined = sim.wasted();
                sf.cuffed = sim.busted();
                sf.cash = places ? places->cash() : 0;
                sf.gameHours = sim.body().clock();
                statsTracker.update(sf, sandbox::save::stats());
                completionRefreshIn -= step;
                if (completionRefreshIn <= 0.0f) {
                    completionRefreshIn = 5.0f;
                    refreshCompletionNow();
                }
            }
            if (tt) {
                if (tt->update(sim, step, !flying && window.isKeyDown(redline::Key::T)))
                    jumpNow = true;
                if (tt->saucerDay && !story.has("tt.did.saucer"))
                    story.set("tt.did.saucer", tt->saucerDay);
                opt.date = seasons.fixedDay = tt->circuits.present.dayOfYear(); // past midnight it's the next day
            }
        }
        if (frame == opt.demolishAt)
            sim.destruction().demolishNear(sim.player().feet(), 60.0f, 1.0f);
        if (frame == 0)
            sim.construction().speed = opt.buildSpeed;
        if (frame == opt.heroAt) {
            const std::string name = sim.bringDownNearestHero(400.0f);
            std::printf("Hero collapse: %s\n", name.empty() ? "nothing within 400 m" : name.c_str());
            if (name.empty())
                for (const sandbox::destruction::HeroSite& s : sim.heroes().sites())
                    std::printf("  hero site: %s at %.0f %.0f\n", s.name.c_str(), s.base.x, s.base.z);
            if (!name.empty() && opt.heroSkip > 0.0f) {
                sandbox::SimInput still;
                for (float t = 0.0f; t < opt.heroSkip; t += sandbox::Simulation::kStep)
                    sim.update(still, sandbox::Simulation::kStep);
            }
        }
        if (frame == opt.craterAt) {
            const std::string what = sim.blowCraterAt(opt.craterSpot, opt.craterKg, opt.craterStage);
            std::printf("Crater: %s\n", what.c_str());
            if (opt.heroSkip > 0.0f)
                sim.takeExplosions(); // the aftermath only: no fireball in the shot
            if (opt.heroSkip > 0.0f) {
                sandbox::SimInput still;
                for (float t = 0.0f; t < opt.heroSkip; t += sandbox::Simulation::kStep)
                    sim.update(still, sandbox::Simulation::kStep);
            }
        }
        if (frame == opt.facadeAt) {
            glm::vec3 at(0.0f), out(0.0f, 0.0f, 1.0f);
            const std::string what = sim.blowFacadeNear(opt.facadeKg, 250.0f, &at, &out);
            std::printf("Facade blast: %s\n", what.empty() ? "no tall building within 250 m" : what.c_str());
            if (!what.empty()) {
                if (opt.heroSkip > 0.0f) {
                    sim.takeExplosions();
                    sandbox::SimInput still;
                    for (float t = 0.0f; t < opt.heroSkip; t += sandbox::Simulation::kStep)
                        sim.update(still, sandbox::Simulation::kStep);
                }
                // A view from across the street, looking back up at the face (pass it to --camera).
                const glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), out));
                const glm::vec3 eye = at + out * 16.0f + side * 7.0f + glm::vec3(0.0f, 2.2f, 0.0f);
                const glm::vec3 look = glm::normalize(at - out * 5.0f + glm::vec3(0.0f, 5.0f, 0.0f) - eye);
                std::printf("Facade blast camera: --camera %.1f %.1f %.1f %.1f %.1f\n", eye.x, eye.y, eye.z,
                            glm::degrees(std::atan2(look.x, -look.z)), glm::degrees(std::asin(look.y)));
            }
        }
        if (frame == opt.skyscraperAt) {
            sim.skyscrapers().synchronous = true; // the cut mesh now, so the frames that follow are the same every run
            const std::string what = sim.bringDownNearestSkyscraper(600.0f, opt.skyscraperHow, opt.skyscraperStorey);
            std::printf("Skyscraper: %s\n", what.empty() ? "no tower of 10+ storeys within 600 m" : what.c_str());
            if (!what.empty()) {
                // A view from down the street, the whole tower in frame (pass it to --camera).
                const sandbox::destruction::Skyscraper* best = nullptr;
                for (const auto& t : sim.skyscrapers().towers())
                    if (t->phase != sandbox::destruction::Skyscraper::Phase::Damaged && (!best || t->t < best->t))
                        best = t.get();
                if (best) {
                    const float h = best->height();
                    // From above the roofs round it, so nothing nearer hides it.
                    const glm::vec3 eye = best->origin + glm::vec3(-0.9f * h, h, 1.0f * h);
                    const glm::vec3 look = glm::normalize(best->origin + glm::vec3(0.0f, 0.4f * h, 0.0f) - eye);
                    std::printf("Skyscraper camera: --camera %.1f %.1f %.1f %.1f %.1f\n", eye.x, eye.y, eye.z,
                                glm::degrees(std::atan2(look.x, -look.z)), glm::degrees(std::asin(look.y)));
                }
            }
            if (!what.empty() && opt.heroSkip > 0.0f) {
                sandbox::SimInput still;
                for (float t = 0.0f; t < opt.heroSkip; t += sandbox::Simulation::kStep)
                    sim.update(still, sandbox::Simulation::kStep);
            }
        }
        if (frame == opt.spanAt) {
            const std::string what = sim.bringDownNearestSpan(300.0f, opt.spanBridge);
            std::printf("Span collapse: %s\n", what.empty() ? "nothing within 300 m" : what.c_str());
            if (!what.empty() && opt.heroSkip > 0.0f) {
                sandbox::SimInput still;
                for (float t = 0.0f; t < opt.heroSkip; t += sandbox::Simulation::kStep)
                    sim.update(still, sandbox::Simulation::kStep);
            }
        }
        if (frame == opt.rebuildAt) {
            const uint32_t site = opt.rebuildGas ? sim.startGasRebuildNear(120.0f, opt.rebuildStage) : sim.startRebuildNear(60.0f, opt.rebuildStage);
            std::printf("Construction: %s site %u at stage %d\n", opt.rebuildGas ? "gas station" : "building", site, opt.rebuildStage);
        }
        if (frame == 0)
            sim.reactor().timeScale = opt.meltdownSpeed;
        if (frame == opt.meltdownAt) {
            sim.reactor().unseal();
            sim.reactor().startAccident();
            if (opt.meltdownSkip > 0.0f)
                sim.reactor().advance(opt.meltdownSkip);
        }
        if (frame == opt.pumpFireAt) {
            sim.fuel().timeScale = opt.fireTimeScale;
            if (sim.setNearestPumpOnFire(150.0f) < 0)
                redline::log::warn("--pump-fire: no gas station within 150 m");
        }
        if (frame == 0 && opt.gust) {
            sandbox::weather::ForcedGust g;
            g.centre = {opt.gustAt[0], opt.gustAt[1]};
            g.speed = opt.gustAt[2];
            g.radius = opt.gustAt[3];
            const glm::vec3 w = sim.weather().windAt(glm::vec3(g.centre.x, 10.0f, g.centre.y));
            g.dir = glm::length(glm::vec2(w.x, w.z)) > 0.5f ? glm::normalize(glm::vec2(w.x, w.z)) : glm::vec2(1.0f, 0.0f);
            sim.stormDamage().addGust(g);
        }
        if (frame == 0 && opt.tornado) {
            const glm::vec2 at(opt.tornadoAt[0], opt.tornadoAt[1]);
            const glm::vec2 motion = sim.weather().spawnSupercellOver(at, 0.95f, glm::vec2(13.0f, -4.0f));
            sim.stormDamage().tornadoes().spawn(at, int(opt.tornadoAt[2]), motion, true, opt.tornadoAt[3]);
            if (opt.screenshots.size() > 0)
                sim.stormDamage().tornadoes().age(40.0f); // screenshots: already on the ground, funnel down
        }
        if (opt.strike && frame == (opt.screenshots.empty() ? 30 : std::max(opt.screenshots.front().first - 1, 0L))) {
            const glm::vec3 p(opt.strikeAt[0], 0.0f, opt.strikeAt[1]);
            const sandbox::weather::Strike& s = sim.stormDamage().strikeAt(sim.weather(), p, opt.strikeAt[2]);
            static const char* const kinds[] = {"the ground", "a tree", "a power pole", "a roof", "a tower", "a car", "a person", "the water"};
            char msg[200];
            std::snprintf(msg, sizeof msg, "Lightning: %.0f kA, %d strokes, hit %s at %.1f %.1f %.1f%s%s%s", s.peakKA, s.strokes,
                          kinds[std::min(int(s.kind), 7)], s.at.x, s.at.y, s.at.z, s.fire ? ", set it burning" : "",
                          s.split ? ", split it" : "", s.transformer ? ", blew the transformer" : "");
            redline::log::info(msg);
        }
        if (frame == 0 && opt.flood >= 0.0f) {
            sim.floods().storageOverride = opt.flood;
            sim.floods().rainOverride = 90.0f;
            if (opt.floodNoPumps)
                sim.floods().pumpsPowered = [](glm::vec2) { return false; };
        }
        if (opt.flood >= 0.0f && !opt.screenshots.empty() && frame + 2 == opt.screenshots.front().first) {
            glm::vec2 at(0.0f);
            const float deep = sim.floods().deepest(&at);
            const glm::vec3 me = sim.player().feet();
            char msg[200];
            std::snprintf(msg, sizeof msg, "Flood: %.0f m3 lying, deepest %.2f m at %.0f %.0f, %.2f m at the player, %zu manholes surging, %d corners wet",
                          sim.floods().volume(), deep, at.x, at.y, sim.floods().depthAt({me.x, me.z}), sim.floods().geysers().size(),
                          floodView.wetCorners());
            redline::log::info(msg);
        }
        for (const uint32_t id : sim.takeDrownedEngines()) {
            char msg[96];
            std::snprintf(msg, sizeof msg, "Flood: car %u sucked water into its engine (hydrolocked)", id);
            redline::log::info(msg);
        }
        if (frame == 0 && opt.hail >= 0.0f) {
            sim.weather().hailOverride = opt.hail;
            if (!opt.screenshots.empty())
                stormView.setHailCover(0.55f, opt.hail); // screenshots: it's been hailing a while
        }
        if (frame == 0 && opt.sirens)
            sim.stormDamage().tornadoes().soundSirens(-1, sandbox::weather::TornadoSystem::kSirenSeconds, true);
        if (frame == opt.fellTreeAt || frame == opt.fellPoleAt) {
            const glm::vec3 me = sim.player().feet();
            const bool ok = frame == opt.fellTreeAt ? sim.stormDamage().fellNearestTree(me, 120.0f)
                                                    : sim.stormDamage().fellNearestPole(me, 200.0f);
            if (!ok)
                redline::log::warn(frame == opt.fellTreeAt ? "--fell-tree: no tree within 120 m" : "--fell-pole: no pole within 200 m");
            sim.stormDamage().settle();
            if (ok) {
                const sandbox::weather::Downed& d = sim.stormDamage().downed().back();
                char msg[200];
                std::snprintf(msg, sizeof msg, "Storm damage: %s at %.1f %.1f %.1f down toward %.2f %.2f, lying at %.0f deg%s",
                              d.kind == sandbox::weather::DownKind::Pole ? "pole" : "tree", d.base.x, d.base.y, d.base.z, d.dir.x, d.dir.y,
                              glm::degrees(d.angle), d.onRoad ? " across the road" : "");
                redline::log::info(msg);
            }
        }
        if (frame == opt.houseFireAt) {
            sim.destruction().fireTimeScale = opt.fireTimeScale;
            if (!sim.setNearestBuildingOnFire(60.0f))
                redline::log::warn("--house-fire: no breakable building within 60 m");
        }
        if (frame == opt.towerFireAt) {
            sim.destruction().fireTimeScale = opt.fireTimeScale;
            if (!sim.setNearestTowerOnFire(150.0f, opt.towerFireFloor))
                redline::log::warn("--tower-fire: no framed building within 150 m");
            else if (opt.heroSkip > 0.0f) {
                sandbox::SimInput still;
                for (float t = 0.0f; t < opt.heroSkip; t += sandbox::Simulation::kStep)
                    sim.update(still, sandbox::Simulation::kStep);
            }
        }
        // Buildings blown open or fallen: their chunks are drawn again without them.
        for (const redline::ChunkCoord& c : sim.takeChunkRebuilds())
            streamer.rebuild(c);
        const std::vector<sandbox::destruction::DestructionEvent> destructionEvents = sim.destruction().takeEvents();
        destructionView.addEvents(destructionEvents);
        const std::vector<sandbox::weather::StormEvent> stormEvents = sim.takeStormEvents();
        stormView.addEvents(stormEvents);
        const std::vector<sandbox::weather::TornadoEvent> tornadoEvents = sim.takeTornadoEvents();
        {
            // Wireless Emergency Alerts: a phone in a warning's polygon gets it once (and again if it's
            // upgraded to a confirmed tornado), including on driving into one later.
            const glm::vec3 me = sim.playerCar() ? sim.playerCar()->current.position : sim.player().feet();
            for (const sandbox::weather::TornadoEvent& e : tornadoEvents) {
                using TK = sandbox::weather::TornadoEvent::Kind;
                if (e.kind == TK::WarningUpgraded)
                    weaAlerted.erase(e.id);
                if (e.kind == TK::Warning || e.kind == TK::WarningUpgraded || e.kind == TK::Touchdown || e.kind == TK::Lifted) {
                    char msg[160];
                    std::snprintf(msg, sizeof msg, "Tornado: %s %u at %.0f %.0f%s",
                                  e.kind == TK::Warning ? "warning" : e.kind == TK::WarningUpgraded ? "warning upgraded to observed"
                                  : e.kind == TK::Touchdown ? "touchdown" : "lifted", e.id, e.position.x, e.position.z,
                                  e.kind == TK::Touchdown ? (" EF" + std::to_string(int(e.strength))).c_str() : "");
                    redline::log::info(msg);
                }
            }
            for (const sandbox::weather::TornadoWarning* w : sim.stormDamage().tornadoes().warningsAt(glm::vec2(me.x, me.z))) {
                if (weaAlerted.count(w->id) || !sim.stormDamage().tornadoes().clockKnown())
                    continue;
                weaAlerted.insert(w->id);
                phone.notify("Emergency Alert", w->alertText());
                worldAudio.phoneAlert();
                redline::log::info("Emergency alert: " + w->alertText());
            }
        }
        {
            const bool zoom = !flying && !driving && sim.combat().aiming() &&
                              sim.player().state() == sandbox::Player::State::OnFoot;
            follow.aimZoom += (float(zoom) - follow.aimZoom) * (1.0f - std::exp(-14.0f * dt));
            const bool scope = zoom && sandbox::combat::hasScope(sim.combat().current()) && !sim.combat().reloading();
            // Binoculars or the camera at his eye: the same first-person view, at the optic's field of view.
            const bool optic = !flying && !driving && gearSys.opticFov() > 0.0f && gearSys.raise() > 0.5f;
            follow.scopeFov = optic ? gearSys.opticFov() : 8.0f;
            const bool lookThrough = scope || optic;
            follow.scope += (float(lookThrough) - follow.scope) * (1.0f - std::exp(-20.0f * dt));
            if (!lookThrough && follow.scope < 0.02f)
                follow.scope = 0.0f;
            chase.holdLook = driving && sim.combat().raised();
        }

        // --- Cameras ---
        const float blend = sim.blend();
        if (flying) {
            if (!mapOpen)
                camera.update(window, dt);
            if (opt.aircraftCamSet && !sim.aircraft().aircraft().empty()) {
                // --aircraft-cam: riding with the (first) aircraft, in its frame.
                const sandbox::aircraft::Aircraft& ac = *sim.aircraft().aircraft().front();
                const glm::vec3 pos = glm::mix(ac.previousPosition, ac.position, blend);
                const glm::quat rot = glm::slerp(ac.previousRotation, ac.rotation, blend);
                camera.position = pos + rot * glm::vec3(opt.aircraftCam[0], opt.aircraftCam[1], opt.aircraftCam[2]);
                const float yr = glm::radians(opt.aircraftCam[3]), pr = glm::radians(opt.aircraftCam[4]);
                const glm::vec3 dir = rot * glm::vec3(-std::sin(yr) * std::cos(pr), std::sin(pr), std::cos(yr) * std::cos(pr));
                camera.yaw = glm::degrees(std::atan2(dir.x, -dir.z));
                camera.pitch = glm::degrees(std::asin(std::clamp(dir.y, -1.0f, 1.0f)));
            }
            if (opt.autopilot > 0.0f) {
                const glm::vec3 f = camera.forward();
                camera.position += glm::normalize(glm::vec3(f.x, 0.0f, f.z)) * opt.autopilot * dt;
            }
        } else if (const sandbox::aircraft::Aircraft* plane = sim.playerAircraft()) {
            // At an aircraft's controls: the chase camera well behind and above, following the heading
            // and the pitch, not the bank.
            const glm::vec3 pos = glm::mix(plane->previousPosition, plane->position, blend);
            const glm::quat rot = glm::slerp(plane->previousRotation, plane->rotation, blend);
            const bool jumped = glm::length(pos - lastFollowed) > 120.0f;
            lastFollowed = pos;
            if (jumped)
                streamer.preload(pos, 600.0f);
            const glm::vec3 f = rot * glm::vec3(0, 0, 1);
            const glm::quat level = glm::angleAxis(std::atan2(f.x, f.z), glm::vec3(0, 1, 0)) *
                                    glm::angleAxis(-std::asin(std::clamp(f.y, -1.0f, 1.0f)), glm::vec3(1, 0, 0));
            const uint32_t chaseId = 0x20000000u | plane->id;
            const sandbox::aircraft::AirPackInfo* info = sim.aircraft().info(*plane);
            const glm::vec2 size = info ? glm::vec2(info->length() * 0.8f, 7.0f) : glm::vec2(55.0f, 7.0f);
            if (chaseCar != chaseId || jumped) {
                chase.snapBehind(pos, level, size);
                chaseCar = chaseId;
                handoff.cancel();
            }
            chase.update(window, paused ? 0.0f : dt, pos + glm::vec3(0.0f, 2.0f, 0.0f), level, plane->velocity, size, sim.physics());
        } else if (const sandbox::water::Boat* boat = sim.playerBoat()) {
            const sandbox::water::BoatDesign& d = sim.boats().design(*boat);
            const glm::vec3 pos = glm::mix(boat->previous.position, boat->current.position, blend);
            const glm::quat rot = glm::slerp(boat->previous.rotation, boat->current.rotation, blend);
            const bool jumped = glm::length(pos - lastFollowed) > 40.0f;
            lastFollowed = pos;
            if (jumped)
                streamer.preload(pos, 400.0f);
            // The chase camera follows the boat's heading, not its every roll and pitch in the waves.
            const glm::vec3 f = rot * glm::vec3(0, 0, 1);
            const glm::quat level = glm::angleAxis(std::atan2(f.x, f.z), glm::vec3(0, 1, 0));
            const uint32_t chaseId = 0x80000000u | boat->id;
            if (chaseCar != chaseId || jumped) {
                const sandbox::cam::CameraPose was{follow.position(), follow.forward(), follow.currentFov()};
                const bool boarded = chaseCar == 0 && !jumped;
                chase.snapBehind(pos, level, {d.hull.length * 1.15f, d.hull.depth + 1.0f});
                chaseCar = chaseId;
                if (boarded)
                    handoff.begin(was, pos, sandbox::cam::CameraHandoff::kEnterSeconds);
                else
                    handoff.cancel();
            }
            chase.update(window, paused ? 0.0f : dt, pos + glm::vec3(0.0f, 0.4f, 0.0f), level, boat->velocity,
                         {d.hull.length * 1.15f, d.hull.depth + 1.0f}, sim.physics());
            if (boat->slamShake > 0.25f && !paused)
                chase.kick(-std::min(boat->slamShake, 2.0f) * 0.8f, 0.0f);
        } else if (const sandbox::bikes::Bike* bike = sim.playerBike()) {
            // Low and close behind the rider, following the heading, not the lean.
            const glm::vec3 pos = glm::mix(bike->previous.position, bike->current.position, blend);
            const glm::quat rot = glm::slerp(bike->previous.rotation, bike->current.rotation, blend);
            const bool jumped = glm::length(pos - lastFollowed) > 40.0f;
            lastFollowed = pos;
            if (jumped)
                streamer.preload(pos, 400.0f);
            const glm::vec3 f = rot * glm::vec3(0, 0, 1);
            const glm::quat level = glm::angleAxis(std::atan2(f.x, f.z), glm::vec3(0, 1, 0));
            const uint32_t chaseId = 0x40000000u | bike->id;
            const glm::vec2 size(2.6f, 1.25f);
            if (chaseCar != chaseId || jumped) {
                chase.snapBehind(pos, level, size);
                chaseCar = chaseId;
            }
            chase.update(window, paused ? 0.0f : dt, pos + glm::vec3(0.0f, 0.35f, 0.0f), level, bike->velocity, size, sim.physics());
        } else if (const sandbox::Car* car = sim.playerCar()) {
            const sandbox::CarDesign& d = sandbox::carCatalogue()[size_t(car->model)];
            const glm::vec3 pos = glm::mix(car->previous.position, car->current.position, blend);
            const glm::quat rot = glm::slerp(car->previous.rotation, car->current.rotation, blend);
            // Moved a long way at once (a mission checkpoint, a load): the camera jumps with it.
            const bool jumped = glm::length(pos - lastFollowed) > 40.0f;
            lastFollowed = pos;
            if (jumped)
                streamer.preload(pos, 400.0f);
            if (chaseCar != car->id || jumped) {
                // Just got in: rise and pull back from the shoulder to the chase view (no cut).
                const sandbox::cam::CameraPose was{follow.position(), follow.forward(), follow.currentFov()};
                const bool gotIn = chaseCar == 0 && !jumped;
                chase.snapBehind(pos, rot, {d.length, d.roofHeight});
                chaseCar = car->id;
                if (gotIn)
                    handoff.begin(was, pos, sandbox::cam::CameraHandoff::kEnterSeconds);
                else
                    handoff.cancel();
            }
            chase.update(window, paused ? 0.0f : dt, pos, rot, car->vehicle->state().velocity, {d.length, d.roofHeight},
                         sim.physics());
        } else {
            if (arrival.active) {
                lastFollowed = sim.player().feet(); // a teleport loading in over frames (Arrival): no wait here
            } else if (glm::length(sim.player().feet() - lastFollowed) > 40.0f) {
                // Moved a long way at once (a mission's teleport, a checkpoint, a load).
                faceCameraBehindPlayer();
                streamer.preload(sim.player().focus(), 400.0f);
            }
            lastFollowed = sim.player().feet();
            if (chaseCar != 0) {
                // Just got out: carry on looking the same way, easing down from the chase view.
                const sandbox::cam::CameraPose was{chase.position(), chase.forward(), chase.currentFov()};
                follow.yaw = chase.yaw;
                follow.pitch = -10.0f;
                follow.snapTo(sim.player().focus());
                chaseCar = 0;
                // (Up out of an aircraft's seat into its cabin: straight to his shoulder. Easing in from the chase
                // view would sweep through the hull and the cabin's walls.)
                if (sim.cabinAircraft() == nullptr && sim.seatAircraft() == nullptr)
                    handoff.begin(was, sim.player().focus(), sandbox::cam::CameraHandoff::kExitSeconds);
                else
                    handoff.cancel();
            }
            // Follow the drawn (smoothed) body, not the last physics step.
            const auto& bones = sim.playerBones();
            glm::vec3 focus = sim.player().focus();
            const glm::vec3 pelvisNow = bones[redline::physics::Pelvis].at(blend).position;
            focus += pelvisNow - bones[redline::physics::Pelvis].current.position;
            if (opt.lookAtAnimal) {
                // Screenshots: turn toward the nearest animal's chest.
                const sandbox::wildlife::Animal* best = nullptr;
                float bestD = 1e9f;
                for (const auto& a : sim.wildlife().animals()) {
                    const float d = glm::distance(a->position, focus);
                    if (d < bestD) {
                        bestD = d;
                        best = a.get();
                    }
                }
                if (best) {
                    const glm::vec3 d = best->bones[sandbox::wildlife::Chest].position - follow.position();
                    follow.yaw = glm::degrees(std::atan2(d.x, -d.z));
                    follow.pitch = glm::degrees(std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))));
                }
            }
            // The body's aim sway: drink, nerves, withdrawal shakes, a tired mind.
            if (!paused) {
                const glm::vec2 sway = bodyView.aimSway(sim, sim.combat().aiming(), dt);
                follow.pitch += sway.x;
                follow.yaw += sway.y;
            }
            // In an aircraft's cabin: the camera rides along with it, close behind him.
            {
                glm::mat4 move;
                float turn = 0.0f;
                if (sim.takeCabinCarry(move, turn))
                    follow.carry(move, turn);
                follow.closeIn = sim.cabinAircraft() || sim.seatAircraft() || sim.walkInCar() ? 2.0f : 0.0f;
                // (A cabin's poles and seat backs come within a hand's width of the eye: don't clip them away.)
                follow.nearPlane = follow.closeIn > 0.0f ? 0.04f : 0.12f;
                // Inside its cabin, the camera keeps within the walls (never in the skin or outside it).
                if (const sandbox::aircraft::Aircraft* ca = sim.cabinAircraft() ? sim.cabinAircraft() : sim.seatAircraft();
                    ca && sim.aircraft().walkable(*ca))
                    follow.walls = [&sim, ca](const glm::vec3& a, const glm::vec3& b) { return sim.aircraft().cabinRay(*ca, a, b); };
                else if (ca)
                    // A cockpit or cabin you only sit in: the camera keeps inside its box (never out in the skin
                    // or behind the window frames, looking in).
                    follow.walls = [&sim, ca](const glm::vec3& a, const glm::vec3& b) { return sim.aircraft().insideRay(*ca, a, b); };
                else if (sim.walkInCar()) // (inside an RV or a coach: the same, its own walls: vehicles/WalkIn.h)
                    follow.walls = [&sim](const glm::vec3& a, const glm::vec3& b) { return sim.walkInCameraRay(a, b); };
                else
                    follow.walls = nullptr;
                // A seat with no room behind him (a tandem cockpit, a jump seat against the wall), or any passenger's
                // seat in a cabin you only sit in (the camera behind him ends up in the seat back or the next seat
                // along): from his eyes.
                float eyeWanted = 0.0f;
                if (const sandbox::aircraft::Aircraft* sa = sim.seatAircraft(); sa && !sim.aircraft().walkable(*sa)) {
                    // (Measured behind the way he sits, not the way the camera happens to look.)
                    const glm::vec3 seatAhead = sim.aircraft().seatRotation(*sa, sim.aircraftSeat()) * glm::vec3(0.0f, 0.0f, 1.0f);
                    const float faces = std::atan2(seatAhead.x, seatAhead.z); // (the seat's way: some face aft or across)
                    const glm::vec3 ahead{std::sin(faces), 0.0f, std::cos(faces)};
                    if (sim.aircraftPassenger() || sim.aircraft().insideRay(*sa, focus, focus - ahead * 2.0f) * 2.0f < 0.95f)
                        eyeWanted = 1.0f;
                    follow.eye = bones[redline::physics::Head].at(blend).position + glm::vec3(0.0f, 0.11f, 0.0f);
                    // Just sat down there: look the way he faces (not into the seat back or the wall beside him).
                    if (eyeWanted > 0.0f && !seatEyeView) {
                        faceCameraBehindPlayer();
                        follow.yaw = glm::degrees(faces) * -1.0f + 180.0f;
                    }
                }
                seatEyeView = eyeWanted > 0.0f;
                // Standing in a cabin with a wall close behind him (the lounge bar, the galley): the camera, pulled in
                // to his chest, looked out of his ribs. From his eyes instead, until there's room behind him again.
                static bool cabinEye = false;
                if (sim.cabinAircraft() && !sim.seatAircraft() && eyeWanted == 0.0f) {
                    cabinEye = follow.boom() < (cabinEye ? 1.0f : 0.7f);
                    if (cabinEye) {
                        eyeWanted = 1.0f;
                        follow.eye = bones[redline::physics::Head].at(blend).position + glm::vec3(0.0f, 0.11f, 0.0f);
                    }
                } else {
                    cabinEye = false;
                }
                follow.eyeView += (eyeWanted - follow.eyeView) * std::min(paused ? 0.0f : dt * 6.0f, 1.0f);
                if (eyeWanted == 0.0f && follow.eyeView < 0.01f)
                    follow.eyeView = 0.0f;
            }
            follow.update(window, paused ? 0.0f : dt, focus, sim.physics());
        }
        const bool chasing = !flying && !shotCam && (sim.playerCar() != nullptr || sim.playerBoat() != nullptr || sim.playerBike() != nullptr || sim.playerAircraft() != nullptr);
        // Pulled over: the patrol car's dash cam (C switches back to the normal camera).
        stopView.update(sim, !flying && !paused && window.wasKeyPressed(redline::Key::C) && sim.services().trafficStop().active());
        bool dashNow = !flying && !shotCam && !titleShot && stopView.showing(sim);
        if (dashNow) {
            glm::vec3 dashPos, dashAt;
            dashNow = stopView.camera(sim, sim.blend(), dashPos, dashAt);
            dashCamera.position = dashPos;
            dashCamera.lookAt(dashAt);
            dashCamera.fovY = 78.0f;
            dashCamera.nearPlane = 0.08f;
        }
        if (tt)
            renderer.lensEffects = settings.lensEffects && opt.lens && !tt->keypadOpen(); // no ghosts of the dates across the dates
        // The time car's panel, from the driver's seat: the same lens, closer in.
        bool panelNow = false;
        if (tt && !flying && !shotCam && !titleShot && !dashNow) {
            glm::vec3 eye, at;
            panelNow = dashNow = tt->panelCamera(sim, eye, at);
            if (panelNow) {
                dashCamera.position = eye;
                dashCamera.lookAt(at);
                dashCamera.fovY = sandbox::timetravel::timeCarSpec().panel.fov;
                dashCamera.nearPlane = 0.03f;
            }
        }
        const bool freeCamera = flying || shotCam || titleShot;
        // In an excavator: over his shoulder as he climbs, blending (about a second, once he's at the
        // door) out to the operator's view, 12 m behind the cab and 6 m up, looking 30 degrees down,
        // turning with the cab. Climbing out cuts straight back to his shoulder.
        bool exNow = false;
        if (!freeCamera && !dashNow && sim.inExcavator())
            if (const sandbox::city::Excavator* ex = sim.city().excavator(sim.excavatorRide().id)) {
                using Phase = sandbox::ExcavatorRide::Phase;
                const sandbox::ExcavatorRide& ride = sim.excavatorRide();
                const glm::vec3 base = sandbox::city::CityServices::excavatorBase(*ex);
                const float h = ex->yaw + ex->swing;
                if (!wasInExcavator)
                    exHeading = h;
                float dh = h - exHeading;
                while (dh > 3.14159265f)
                    dh -= 6.2831853f;
                while (dh < -3.14159265f)
                    dh += 6.2831853f;
                exHeading += dh * (1.0f - std::exp(-(paused ? 0.0f : dt) * 5.0f));
                const glm::vec3 f(std::sin(exHeading), 0.0f, std::cos(exHeading)), up(0.0f, 1.0f, 0.0f);
                const glm::vec3 opPos = base - f * 12.0f + up * 6.0f;
                const glm::vec3 opDir = glm::normalize(f * std::cos(glm::radians(30.0f)) - up * std::sin(glm::radians(30.0f)));
                const auto& bones = sim.playerBones();
                const glm::vec3 head = bones[redline::physics::Head].at(blend).position;
                glm::vec3 fb = bones[redline::physics::Chest].at(blend).rotation * glm::vec3(0, 0, 1);
                fb.y = 0.0f;
                fb = glm::length(fb) > 1e-3f ? glm::normalize(fb) : f;
                const glm::vec3 right(-fb.z, 0.0f, fb.x);
                const glm::vec3 shPos = head - fb * 2.0f + up * 0.35f - right * 0.35f;
                const glm::vec3 shDir = glm::normalize(head + fb * 3.0f - up * 0.3f - shPos);
                float w = 1.0f;
                if (ride.phase == Phase::ClimbIn)
                    w = glm::smoothstep(1.0f, 2.0f, ride.t);
                else if (ride.phase == Phase::ClimbOut)
                    w = 0.0f;
                exCamera.position = glm::mix(shPos, opPos, w);
                exCamera.lookAt(exCamera.position + glm::normalize(glm::mix(shDir, opDir, w)));
                exCamera.fovY = follow.currentFov();
                exNow = true;
            }
        if (wasInExcavator && !sim.inExcavator()) {
            // Down on the ground: carry on looking the way the camera was.
            const glm::vec3 d = exCamera.forward();
            follow.yaw = glm::degrees(std::atan2(d.x, -d.z));
            follow.pitch = -10.0f;
            follow.snapTo(sim.player().focus());
        }
        wasInExcavator = sim.inExcavator();
        bool diceNow = !freeCamera && !dashNow && !chasing && !exNow;
        if (diceNow) {
            glm::vec3 at = follow.position(), look = at + follow.forward() * 3.0f;
            float fov = follow.currentFov();
            diceNow = diceView.camera(sim, sim.blend(), paused ? 0.0f : dt, at, look, fov);
            if (diceNow) {
                diceCamera.position = at;
                diceCamera.lookAt(look);
                diceCamera.fovY = fov;
            }
        }
        // The phone's camera: through the lens on the back of the phone, or the selfie lens at arm's length.
        if (!diceNow && !freeCamera && !dashNow && !chasing) {
            glm::vec3 at, look;
            float fov = follow.currentFov();
            if (poolView.camera(barPool, paused ? 0.0f : dt, at, look, fov) || dartsView.camera(barDarts, at, look, fov) ||
                shuffleView.camera(barShuffle, paused ? 0.0f : dt, at, look, fov) || barDiceView.camera(barDice, at, look, fov) ||
                cornholeView.camera(barCornhole, paused ? 0.0f : dt, at, look, fov) || chessView.camera(parkChess, at, look, fov) ||
                golfView.camera(golfRound, paused ? 0.0f : dt, at, look, fov) || cageView.camera(battingCage, at, look, fov) ||
                kartView.camera(raceway, paused ? 0.0f : dt, at, look, fov) || skateView.camera(skate, paused ? 0.0f : dt, at, look, fov)) {
                diceCamera.position = at; // (the dice camera's slot: one table game at a time)
                diceCamera.lookAt(look);
                diceCamera.fovY = fov;
                diceNow = true;
            }
        }
        phoneCamNow = !freeCamera && !dashNow && !chasing && !diceNow && !exNow && phone.inCamera() &&
                      sim.player().state() == sandbox::Player::State::OnFoot;
        if (phoneCamNow) {
            const sandbox::Player& pl = sim.player();
            const glm::vec3 up(0.0f, 1.0f, 0.0f);
            const glm::vec3 eye = pl.bones()[redline::physics::Head].position + up * 0.12f;
            const glm::vec3 f = follow.forward();
            const float yaw = pl.yaw();
            const glm::vec3 body(std::sin(yaw), 0.0f, std::cos(yaw)), right(-std::cos(yaw), 0.0f, std::sin(yaw));
            if (phone.camera().selfie) {
                // His right arm held out and up toward the lens, straight: the phone about half a metre
                // from his face, a touch above his eyes, off his right shoulder.
                const glm::vec3 shoulder = pl.bones()[redline::physics::UpperArmR].position;
                glm::vec3 outward = shoulder - pl.bones()[redline::physics::Chest].position;
                outward.y = 0.0f;
                outward = glm::length(outward) > 1e-4f ? glm::normalize(outward) : -right;
                const glm::vec3 reach = glm::normalize(-f * 0.82f + up * 0.5f + outward * 0.12f);
                // His wrist at the end of the straight arm; the lens at the top of the phone, a hand's
                // length above the wrist and a little toward him, so the forearm stays under the shot.
                phoneLensAt = shoulder + reach * 0.53f;
                const glm::vec3 phoneUp = glm::normalize(up - reach * glm::dot(up, reach));
                const glm::vec3 towardHim = glm::normalize(eye - phoneLensAt);
                phoneCamera.position = phoneLensAt + phoneUp * 0.1f + towardHim * 0.03f;
                phoneCamera.lookAt(eye - up * 0.07f); // face and shoulders, room for a hand
                phoneCamera.fovY = 56.0f; // the front camera's wide lens (about 85 degrees across the diagonal)
            } else {
                phoneCamera.position = eye + body * 0.4f - up * 0.03f; // the lens on the back of the phone, past his hands
                phoneCamera.yaw = follow.yaw;
                phoneCamera.pitch = follow.pitch;
                phoneCamera.fovY = 46.0f / std::max(phone.camera().zoom, 1.0f);
                phoneLensAt = phoneCamera.position;
            }
        }
        glm::vec3 playPos = exNow ? exCamera.position : phoneCamNow ? phoneCamera.position : diceNow ? diceCamera.position : dashNow ? dashCamera.position : freeCamera ? camera.position : chasing ? chase.position() : follow.position();
        glm::vec3 playFwd = exNow ? exCamera.forward() : phoneCamNow ? phoneCamera.forward() : diceNow ? diceCamera.forward() : dashNow ? dashCamera.forward() : freeCamera ? camera.forward() : chasing ? chase.forward() : follow.forward();
        // Mid hand-off (just got in or out): somewhere between the two cameras.
        const bool handing = handoff.active() && !exNow && !phoneCamNow && !diceNow && !dashNow && !freeCamera;
        float handFov = chasing ? chase.currentFov() : follow.currentFov();
        if (handing) {
            const sandbox::Car* hc = sim.playerCar();
            const sandbox::water::Boat* hb = sim.playerBoat();
            const glm::vec3 subject = hc ? hc->current.position : hb ? hb->current.position : sim.player().focus();
            const sandbox::cam::CameraPose p = handoff.apply({playPos, playFwd, handFov}, subject, paused ? 0.0f : dt);
            playPos = p.position;
            playFwd = p.forward;
            handFov = p.fov;
        } else if (freeCamera || dashNow || exNow) {
            handoff.cancel();
        }
        // Killed or arrested: start (or end) the death screen, and take the camera for it.
        {
            const bool down = sim.wasted(), cuffed = sim.busted();
            const glm::vec3 pelvis = sim.playerBones()[redline::physics::Pelvis].at(sim.blend()).position;
            if ((down && !wasDown) || (cuffed && !wasCuffed))
                death.begin(down ? sandbox::hud::DeathScreen::Kind::Death : sandbox::hud::DeathScreen::Kind::Arrest, pelvis,
                            playPos, playFwd, &sim.physics());
            if (!down && !cuffed)
                death.end();
            wasDown = down;
            wasCuffed = cuffed;
        }
        const bool deathCam = death.active() && !freeCamera && !dashNow;
        if (deathCam) {
            const sandbox::cam::CameraPose p = death.camera(sim.playerBones()[redline::physics::Pelvis].at(sim.blend()).position);
            playPos = p.position;
            playFwd = p.forward;
            handFov = p.fov;
            handoff.cancel();
        }
        // Cutscenes and scripted shots: the virtual camera operator takes over (and hands back).
        {
            // Action beats, unless something else has the camera or the moment is wrong.
            {
                sandbox::ActionBeats::Context bc;
                bc.cameraPosition = playPos;
                bc.cameraForward = playFwd;
                const sandbox::Car* pc = sim.playerCar();
                bc.player = pc ? pc->current.position : sim.player().feet();
                bool gunfire = false;
                for (const sandbox::combat::Gunshot& g : sim.noise().recent)
                    gunfire |= sim.noise().now - g.time < 3.0 && glm::length(g.position - bc.player) < 60.0f;
                const float timer = missions ? missions->timerLeft() : -1.0f;
                bc.blocked = freeCamera || dashNow || paused || mapOpen || sim.wasted() || gunfire ||
                             (missions && (missions->letterbox() > 0.05f || missions->shot())) || (timer >= 0.0f && timer < 15.0f);
                bc.skip = glm::length(window.mouseDelta()) > 30.0f || window.wasMousePressed(redline::MouseButton::Left) ||
                          window.wasMousePressed(redline::MouseButton::Right) || window.wasKeyPressed(redline::Key::Space);
                beats.mode = settings.reduceMotion ? sandbox::ActionBeats::Mode::Off
                                                   : sandbox::ActionBeats::Mode(std::clamp(settings.actionCameras, 0, 2));
                beats.update(paused ? 0.0f : dt, bc);
            }
            // Hold N while driving: the cinematic driving camera.
            {
                sandbox::cam::Subject carNow;
                if (const sandbox::Car* pc = sim.playerCar(); pc && !freeCamera && !dashNow) {
                    carNow.valid = carNow.car = true;
                    carNow.feet = pc->current.position - glm::vec3(0.0f, 0.5f, 0.0f);
                    const glm::vec3 f = pc->current.rotation * glm::vec3(0, 0, 1);
                    carNow.yaw = std::atan2(f.x, f.z);
                    carNow.eye = 1.15f;
                    carNow.velocity = pc->vehicle->state().velocity;
                }
                const bool held = !paused && !mapOpen && (window.isKeyDown(redline::Key::N) || cinematicLatched) &&
                                  !(missions && missions->shot());
                driveCam.update(paused ? 0.0f : dt, held, carNow);
            }
            const sandbox::cam::ShotFrame* shotNow = (missions && !freeCamera && !dashNow) ? missions->shot() : nullptr;
            if (!shotNow && !freeCamera && !dashNow)
                shotNow = beats.shot();
            if (!shotNow && !freeCamera && !dashNow)
                shotNow = driveCam.shot();
            // Shake: blasts and crashes, a little road buzz at speed and the run when sprinting
            // (none with Reduce motion).
            const float shakeSetting = settings.reduceMotion ? 0.0f : settings.cameraShake;
            trauma.scale = shakeSetting;
            if (!paused) {
                if (const sandbox::Car* pc = sim.playerCar()) {
                    const float v = glm::length(pc->vehicle->state().velocity);
                    if (v > 25.0f)
                        trauma.sustain(0.12f + 0.1f * std::min(1.0f, (v - 25.0f) / 25.0f));
                } else if (!flying && window.isKeyDown(redline::Key::LeftShift) && glm::length(sim.player().velocity()) > 4.5f) {
                    trauma.sustain(0.1f);
                }
                // Hard landings (a car off a crest, Teo off a wall): the frame blows out teal for a moment.
                {
                    const sandbox::Car* lc = sim.playerCar();
                    const bool inCar = lc != nullptr;
                    if (inCar != landingInCar) {
                        footLanding.reset();
                        carLanding.reset();
                        landingInCar = inCar;
                    }
                    const bool canLand = !flying && sim.playerBoat() == nullptr && !sim.wasted() &&
                                         sim.player().state() != sandbox::Player::State::Swimming;
                    sandbox::hud::LandingDetector& det = inCar ? carLanding : footLanding;
                    const float vy = inCar ? lc->vehicle->state().velocity.y : sim.player().velocity().y;
                    const float hit = canLand ? det.feed(vy, dt) : (det.reset(), 0.0f);
                    if (hit > 0.0f) {
                        moments.landing(hit, det.threshold);
                        trauma.add(std::clamp(0.25f + (hit - det.threshold) * 0.06f, 0.25f, 0.7f));
                        if (settings.vibration)
                            window.rumble(0.7f * settings.vibrationStrength, 0.5f * settings.vibrationStrength, 0.2f);
                    }
                }
                {
                    // Flying through cloud: the updrafts inside buffet you (clouds C4).
                    static glm::vec3 lastBuffetPos = playPos;
                    const float moved = glm::length(playPos - lastBuffetPos); // a jump of km (time travel, a state crossing, a teleport) isn't speed
                    const float speed = dt > 0.0f && moved < 500.0f ? std::min(moved / dt, 300.0f) : 0.0f;
                    lastBuffetPos = playPos;
                    if (const float b = sandbox::weather::cloudBuffet(sim.clouds().densityAt(playPos), speed); b > 0.0f)
                        trauma.sustain(b);
                }
                trauma.step(dt);
            }
            cinema.shakeScale = shakeSetting;
            if (!paused)
                cinema.update(shotNow, dt, &sim.physics(), playPos, playFwd, chasing ? chase.currentFov() : follow.currentFov());
            if (freeCamera || dashNow)
                cinema.reset();
        }
        const bool cinematic = cinema.active();
        const glm::vec3 viewPos = cinematic ? cinema.position() : playPos;
        const glm::vec3 viewFwd = cinematic ? cinema.forward() : playFwd;
        liveCamera = viewPos;
        liveForward = viewFwd;
        // Where every sound this frame is heard from: the camera's ears, the air
        // (temperature and how damp it is) and what stands in the way (acoustics/SceneAcoustics.h).
        {
            const sandbox::weather::WeatherHere air = sim.weather().at(viewPos);
            // No humidity in the weather model yet: damp in rain and fog, drier in the cold.
            const float humidity = std::clamp(55.0f + 40.0f * std::min(1.0f, air.rainRate / 4.0f) + 40.0f * air.fog -
                                                  std::max(0.0f, -air.temperature) * 1.0f,
                                              20.0f, 100.0f);
            sceneAcoustics.setInsideCar(dashNow);
            // Doorways the city's sounds come in (and out) through (audio A6).
            sceneAcoustics.setPortals(places ? sandbox::placePortals(*places, viewPos) : std::vector<sandbox::SoundPortal>{});
            sceneAcoustics.update(viewPos, viewFwd, glm::vec3(0.0f, 1.0f, 0.0f), air.temperature, humidity, &sim.physics(),
                                  world.world.get(), paused ? 0.0f : dt);
            // The space you're in rings with it (real recorded spaces, redline/Reverb.h).
            audio->environment().set(sceneAcoustics.environment());
        }

        // Weapons: effects, sounds, and the recoil kick for the camera.
        std::vector<sandbox::CarTyreEvent> tyreEventsThisFrame; // bursts, shreds, kerb trips (seen here, heard below)
        {
            const glm::vec3 right = glm::normalize(glm::cross(viewFwd, glm::vec3(0, 1, 0)));
            const glm::vec2 kick = combatView.update(sim, paused ? 0.0f : dt, viewPos, right) * settings.cameraShake;
            goreView.update(sim, paused ? 0.0f : dt, viewPos);
            // Tyre spray on wet roads (weather W3): cars near the camera throw up water.
            if (!paused && dt > 0.0f) {
                const sandbox::weather::WeatherSystem& wx = sim.weather();
                for (const auto& c : sim.cars().cars()) {
                    const auto& vs = c->vehicle->state();
                    if (glm::length(vs.velocity) < 3.0f || glm::distance(vs.position, viewPos) > 70.0f)
                        continue;
                    const sandbox::weather::GroundWater gw = wx.groundAt(vs.position);
                    // Rain falling now keeps the road's texture brim-full even where no film runs over it (Gallaway's film
                    // is 0 below heavy rain), and that is what tyres throw: spray from wet + puddles + film alone was a
                    // quarter in steady rain, close to invisible behind a car at 50 km/h (12-31).
                    const float rainNow = std::clamp(wx.rainRateAt(vs.position) / 8.0f, 0.0f, 1.0f) * gw.wet;
                    const float water = std::clamp(0.25f * gw.wet + 0.5f * gw.puddles * gw.wet + 0.6f * gw.film + 0.55f * rainNow, 0.0f, 1.0f);
                    if (water <= 0.02f)
                        continue;
                    for (int w = 0; w < 4; ++w) {
                        const redline::physics::WheelState& ws = c->vehicle->wheels()[size_t(w)];
                        if (ws.onGround && !ws.detached)
                            combatView.tyreSpray(ws.contactPoint, vs.velocity, water * (w < 2 ? 0.6f : 1.0f), dt);
                    }
                }
                // Winter (S2): slush spatter and snow powder off the tyres, rooster
                // tails behind a wheel spinning on snow.
                for (const auto& c : sim.cars().cars()) {
                    const auto& vs = c->vehicle->state();
                    if (glm::distance(vs.position, viewPos) > 70.0f)
                        continue;
                    for (int w = 0; w < 4; ++w) {
                        const redline::physics::WheelState& ws = c->vehicle->wheels()[size_t(w)];
                        const sandbox::WheelRoad& road = c->road[size_t(w)];
                        if (!ws.onGround || ws.detached || (road.slush <= 0.02f && road.snow <= 0.02f))
                            continue;
                        // Packed snow on a road gives up little; loose snow off it a lot.
                        const float snow = road.offRoad ? road.snow * std::clamp(road.depth / 0.1f, 0.3f, 1.5f) : road.snow * 0.25f;
                        // Tread slip in m/s: slip ratio times the speed over the road.
                        const float spin = ws.longitudinalSlip * std::max(std::abs(vs.forwardSpeed), 1.0f);
                        combatView.wheelThrow(ws.contactPoint, vs.velocity, ws.steering * glm::vec3(0, 0, 1), road.slush, snow,
                                              spin, dt);
                    }
                }
                // Tyre smoke: a wheel spinning or sliding hard on a dry road (burnouts, drifts, locked brakes).
                for (const auto& c : sim.cars().cars()) {
                    const auto& vs = c->vehicle->state();
                    if (glm::distance(vs.position, viewPos) > 70.0f)
                        continue;
                    const float wet = sim.weather().groundAt(vs.position).wet;
                    for (int w = 0; w < 4; ++w) {
                        const redline::physics::WheelState& ws = c->vehicle->wheels()[size_t(w)];
                        const sandbox::WheelRoad& road = c->road[size_t(w)];
                        if (!ws.onGround || ws.detached || road.offRoad || road.snow > 0.1f || road.slush > 0.1f || wet > 0.5f)
                            continue;
                        const float along = ws.longitudinalSlip * std::max(std::abs(vs.forwardSpeed), 1.0f);
                        const float sideways = std::sin(std::min(std::abs(ws.lateralSlip), 1.5f)) * glm::length(vs.velocity);
                        combatView.tyreSmoke(ws.contactPoint, vs.velocity, std::sqrt(along * along + sideways * sideways), dt);
                    }
                }
                // Boats (water M6): spray off the bow, splashes off slams and people going in.
                boatSpray.update(sim, combatView, viewPos, dt);
                // Hydrants cars have sheared off, pouring water into the air (destruction D9).
                for (const glm::vec3& g : sim.propKnocks().gushers())
                    if (glm::distance(g, viewPos) < 220.0f)
                        combatView.hydrantGeyser(g, dt);
                // Summer S10: hydrants opened on a hot day.
                for (const sandbox::city::OpenHydrant& h : sim.openHydrants().open())
                    if (glm::distance(h.at, viewPos) < 180.0f)
                        combatView.hydrantOpen(h.at, h.out, h.sprayCap, dt);
                // Hurt tyres (vehicle V1): sparks off bare rims, shreds and dust from bursts and kerb hits.
                for (const auto& c : sim.cars().cars()) {
                    const auto& vs = c->vehicle->state();
                    if (glm::distance(vs.position, viewPos) > 90.0f)
                        continue;
                    for (const redline::physics::WheelState& ws : c->vehicle->wheels())
                        if (ws.tyre.sparking)
                            combatView.rimSparks(ws.contactPoint, vs.velocity, ws.tyre.digging, dt);
                }
            }
            tyreEventsThisFrame = sim.cars().takeTyreEvents();
            if (!paused)
                for (const sandbox::CarTyreEvent& e : tyreEventsThisFrame)
                    if (glm::distance(e.event.position, viewPos) < 120.0f)
                        combatView.tyreEvent(e.event);
            destructionView.update(paused ? 0.0f : dt, opt.wind ? opt.windVector : sandbox::windAt(viewPos, environment.time));
            {
                const glm::vec2 w = sim.stormDamage().windAt(sim.weather(), viewPos);
                stormView.update(paused ? 0.0f : dt, glm::vec3(w.x, 0.0f, w.y));
            }
            if (sim.hasFloods())
                floodView.update(sim.floods(), paused ? 0.0f : dt);
            if (!paused && dt > 0.0f && sim.hasFloods() && sim.floods().active()) {
                const sandbox::weather::FloodField& F = sim.floods();
                // Surcharged sewers pushing water up out of the manholes.
                for (const sandbox::weather::FloodGeyser& g : F.geysers())
                    if (glm::distance(glm::vec2(viewPos.x, viewPos.z), g.at) < 140.0f)
                        combatView.manholeSurge(glm::vec3(g.at.x, F.levelAt(g.at), g.at.y), g.strength, dt);
                // Cars pushing through it: a bow wave off the front, sheets off the sides.
                for (const auto& c : sim.cars().cars()) {
                    const auto& vs = c->vehicle->state();
                    const float speed = glm::length(glm::vec2(vs.velocity.x, vs.velocity.z));
                    if (speed < 2.0f || glm::distance(vs.position, viewPos) > 80.0f)
                        continue;
                    const glm::vec3 fwd = c->current.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
                    const glm::vec3 nose = vs.position + fwd * 2.2f;
                    const float d = F.depthAt({nose.x, nose.z});
                    if (d < 0.06f)
                        continue;
                    static float acc = 0.0f;
                    acc += dt * 14.0f;
                    if (acc >= 1.0f) {
                        acc -= std::floor(acc);
                        combatView.waterSplash(glm::vec3(nose.x, F.levelAt({nose.x, nose.z}), nose.z), vs.velocity * 0.6f,
                                               std::min(3.0f, d * speed * 0.35f));
                    }
                }
            }
            if (chasing)
                chase.kick(kick.x, kick.y);
            else
                follow.pitch += kick.x, follow.yaw += kick.y;
        }

        // --- Streaming: load what's near, drop what's far ---
        if (!streamingFrozen) {
            redline::profile::Scope streamScope("streaming");
            // Up Sentinel Tower the city round you stays detailed (height counts from the floor you're on).
            {
                const glm::vec3 feet = sim.player().feet();
                float ground = 0.0f;
                if (sandbox::buildings::upInBuilding(*world.world, feet))
                    ground = feet.y;
                if (sandbox::buildings::upInBuilding(*world.world, viewPos))
                    ground = std::max(ground, viewPos.y - 2.0f);
                if (titleShot)
                    ground = frontEnd.titleScene().groundLevel(); // a shot from a mountain top: the valley below
                streamer.groundLevel = ground;
            }
            // Last frame's video memory numbers (Direct3D 12; unknown on OpenGL).
            {
                const redline::RenderStats& rs = renderer.stats();
                vram.update(rs.gpuMemoryMB, rs.gpuBudgetMB);
                peakGpuMB = std::max(peakGpuMB, double(rs.gpuMemoryMB));
            }
            streamer.update(viewPos, viewFwd, dt);
            uploadWorstThisSecond = std::max(uploadWorstThisSecond, streamer.lastUploadMs());
        }
        const auto drawListStart = redline::profile::Clock::now();
        // Where the draw list's time goes, stretch by stretch ("dl: ..." in
        // the profiler; each covers the code since the last lap).
        auto lapStart = drawListStart;
        auto drawLap = [&lapStart](const char* name) {
            const auto now = redline::profile::Clock::now();
            redline::profile::add(name, std::chrono::duration<double, std::milli>(now - lapStart).count());
            lapStart = now;
        };

        // (Testing the redress: REDLINE_REDRESS_AT="frame tier" dresses the crowd for that tier at that frame.)
        if (static const char* redressAt = std::getenv("REDLINE_REDRESS_AT"); redressAt && crowd.loaded()) {
            long at = -1;
            int tierNo = 0;
            if (std::sscanf(redressAt, "%ld %d", &at, &tierNo) == 2 && frame == at) {
                redline::log::info("People dress for the weather (REDLINE_REDRESS_AT): tier " + std::to_string(tierNo));
                // (a tier below 0: the one furthest from what they wear now)
                const int now = int(crowd.tier());
                crowd.load(sim.pedestrians(), sandbox::DressTier(tierNo < 0 ? (now >= 3 ? 0 : 5) : std::clamp(tierNo, 0, 5)));
            }
        }
        // A new day: the crowd dresses for it (winter S6).
        sandbox::setDressYear(world.world->settings().year); // and for its year
        if (crowd.loaded() && (int(sim.weather().dayOfYear()) != dressedDay || sandbox::dressYear() != crowd.year())) {
            dressedDay = int(sim.weather().dayOfYear());
            const sandbox::DressTier t = dressTierNow();
            if (t != crowd.tier() || sandbox::dressYear() != crowd.year()) {
                redline::log::info("People dress for the weather: tier " + std::to_string(int(t)));
                crowd.load(sim.pedestrians(), t);
            }
        }
        // --- Draw ---
        const glm::ivec2 size = window.framebufferSize();
        const float aspect = size.y > 0 ? float(size.x) / float(size.y) : 1.0f;
        const redline::CameraView viewUnshaken = cinematic ? redline::CameraView{cinema.view(), cinema.projection(aspect), cinema.position()}
            : exNow ? redline::CameraView{exCamera.view(), exCamera.projection(aspect), exCamera.position}
            : phoneCamNow ? redline::CameraView{phoneCamera.view(), phoneCamera.projection(aspect), phoneCamera.position}
            : diceNow ? redline::CameraView{diceCamera.view(), diceCamera.projection(aspect), diceCamera.position}
            : dashNow ? redline::CameraView{dashCamera.view(), dashCamera.projection(aspect), dashCamera.position}
            : freeCamera
            ? redline::CameraView{camera.view(), camera.projection(aspect), camera.position}
            : (handing || deathCam) ? redline::CameraView{glm::lookAt(playPos, playPos + playFwd, glm::vec3(0, 1, 0)),
                                            glm::perspective(glm::radians(handFov), aspect, follow.nearPlane, follow.farPlane), playPos}
            : chasing ? redline::CameraView{chase.view(), chase.projection(aspect), chase.position()}
                      : redline::CameraView{follow.view(), follow.projection(aspect), follow.position()};
        // Blasts, collapses and crashes shake every camera but the dev fly-through.
        const redline::CameraView view = freeCamera ? viewUnshaken
            : redline::CameraView{trauma.apply(viewUnshaken.view), viewUnshaken.projection, viewUnshaken.position};
        renderer.shadowCenter = viewPos + glm::vec3(viewFwd.x, 0.0f, viewFwd.z) * 120.0f;
        renderer.shadowCenter.y = 20.0f;

        drawList.clear();
        // The island beyond the streamed chunks (cut away where they are loaded), and the water.
        instances.clear();
        instances.push_back({world.horizon.get(), glm::mat3(1.0f), glm::vec3(0.0f), glm::vec4(kFarDetailRange - 150.0f, 0.0f, 0.0f, 16.0f)});
        instances.push_back({world.water.get(), glm::mat3(1.0f), glm::vec3(0.0f), glm::vec4(0.0f, 0.0f, 0.0f, 16.0f)});
        // The moving lake round the camera (look step 13), snapped to a 4 m grid so it doesn't swim.
        // (Not near a city trench: it's dug below the lake's level, and the patch has no holes.)
        if (viewPos.y < sandbox::kWaterLevel + 400.0f && !world.world->dugNear({viewPos.x, viewPos.z}, 300.0f))
            instances.push_back({wavePatch.get(), glm::mat3(1.0f),
                                 glm::vec3(std::round(viewPos.x / 4.0f) * 4.0f, sandbox::kWaterLevel, std::round(viewPos.z / 4.0f) * 4.0f),
                                 glm::vec4(0.0f, 0.0f, 0.0f, 16.0f + 512.0f)});
        // The skyline beyond the streamed chunks (tiles wholly inside them are skipped).
        for (const auto& tile : world.skyline) {
            const redline::Bounds& b = tile->bounds();
            const glm::vec3 farCorner{viewPos.x < (b.min.x + b.max.x) * 0.5f ? b.max.x : b.min.x, b.max.y,
                                      viewPos.z < (b.min.z + b.max.z) * 0.5f ? b.max.z : b.min.z};
            if (glm::length(farCorner - viewPos) < kSkylineFrom)
                continue;
            instances.push_back({tile.get(), glm::mat3(1.0f), glm::vec3(0.0f), glm::vec4(kSkylineFrom, 0.0f, 0.0f, 16.0f + 64.0f)}); // horizon, on the grid
        }
        {
            // Chunks between two detail levels cross-fade (dithered) instead of popping.
            static std::vector<std::pair<const redline::Mesh*, float>> fading;
            fading.clear();
            streamer.collectMeshes(viewPos, drawList, &fading);
            // A simpler copy for the reflection probe (128 px a face: no window frames needed) and for the
            // far shadow cascades, whose receivers are all past the detailed level anyway.
            const auto& ranges = streamer.settings().lodRanges;
            streamer.collectCoarse(viewPos, sandbox::LayerMid, ranges[sandbox::LayerMid], renderer.coarseMeshes, renderer.coarseReplaced);
            renderer.coarseCastersFrom = ranges[0] + streamer.settings().lodFadeBand;
            for (const auto& [mesh, fade] : fading) {
                redline::MeshInstance mi{mesh, glm::mat3(1.0f), glm::vec3(0.0f), glm::vec4(0.0f, 0.0f, 0.0f, 64.0f)};
                mi.fade = fade;
                instances.push_back(mi);
            }
        }
        drawLap("dl: chunks, sky, water");
        renderer.groundOccluders.clear();
        renderer.localLights.clear();
        renderer.smokeVolumes.clear(); // (whatever a frame that drew no scene left behind)
        sandbox::fx::setSmokeVolumeSink(renderer.volumetricSmoke ? &renderer.smokeVolumes : nullptr); // (smoke round 8)
        const auto& bones = sim.playerBones();
        // On a quad, the trike or in the open side-by-side there's no glass: the rider is drawn as on a bike.
        const bool ridingInOpen = sim.playerCar() && sandbox::carCatalogue()[size_t(sim.playerCar()->model)].powersport;
        // At the wheel he is drawn seated (Simulation::seatPlayerIn poses him as the traffic's drivers), seen
        // through the glass and in an open car; ducked down below the windows, or in a dumpster, he isn't.
        if (sim.playerDucking() || sim.player().state() == sandbox::Player::State::Hidden) {
            // Nothing to draw (he dries off and cools down).
            if (humanMesh) {
                teoBody.wait(); // (a job left from a skipped frame)
                const glm::vec3 at = bones[redline::physics::Head].at(blend).position;
                playerGrime.step(grimeInputs(dt, at, at), {}, at);
                sim.player().hitMarks.clear();
            }
        } else if (humanMesh) {
            // Inside a car the air is still: no wind in his hair or his jacket.
            const bool stillAir = sim.playerCar() && !ridingInOpen;
            // (In a car the air rides along: the hair feels only the car speeding up, braking and turning.)
            const glm::vec3 cabinAir = sim.playerCar() ? sim.playerCar()->vehicle->state().velocity : glm::vec3(0.0f);
            // Skin the body around the pelvis (small numbers keep it precise far from the origin).
            const glm::vec3 anchor = bones[redline::physics::Pelvis].at(blend).position;
            for (int b = 0; b < redline::physics::BoneCount; ++b) {
                const redline::physics::BoneTransform t = bones[size_t(b)].at(blend);
                boneMatrices[size_t(b)] = glm::translate(glm::mat4(1.0f), t.position - anchor) * glm::mat4_cast(t.rotation);
            }
            // The hair swings with the head, the wind and the weather.
            const glm::vec3 headAt = bones[redline::physics::Head].at(blend).position;
            // The hands close round what Teo holds: a gun's grip, fists up in a fight.
            {
                const sandbox::Player& pl = sim.player();
                sandbox::motion::GripPair g;
                if (pl.jogging() > 0.5f)
                    g = {redline::anim::Grip::Cup, redline::anim::Grip::Cup}; // a runner's hands, loosely closed
                if (sim.combat().current() != sandbox::combat::WeaponId::Fists)
                    g = sandbox::motion::gripsForWeapon(int(sim.combat().current()));
                else if (pl.fightStance.mode != sandbox::fight::Stance::Mode::Off)
                    g = {redline::anim::Grip::Fist, redline::anim::Grip::Fist};
                else if (pl.diceStance.blend > 0.2f)
                    g = sandbox::dice::gripsFor(pl.diceStance);
                if (pl.emote.emote >= 0 && pl.emote.blend > 0.2f)
                    g = sandbox::motion::emoteGrips(sandbox::motion::Emote(pl.emote.emote), pl.emote.time);
                if (pl.phoneRaise > 0.25f && sim.combat().current() == sandbox::combat::WeaponId::Fists)
                    g.right = pl.phoneAtEar ? redline::anim::Grip::PhoneEar : redline::anim::Grip::Phone;
                if (pl.phoneCamera != 0)
                    g = sandbox::motion::phoneCameraGrips(pl.phoneCamera, pl.selfiePose);
                // Equipment: a hand round its handle (both for the two-handed holds).
                if (pl.gearHold.posed) {
                    using HP = sandbox::gear::HoldPose;
                    using AG = redline::anim::Grip;
                    switch (pl.gearHold.pose) {
                    case HP::Eyes: g = {AG::Cup, AG::Cup}; break;
                    case HP::Small: g.right = AG::Pinch; break;
                    case HP::Point: g.right = AG::Handle; break;
                    case HP::Rod:
                    case HP::TwoHand: g = {AG::Handle, AG::Handle}; break;
                    default: g.right = AG::Handle; break;
                    }
                }
                if (sim.aircraftPassenger())
                    g = {redline::anim::Grip::Flat, redline::anim::Grip::Flat}; // palms down on his thighs
                playerGrips.set(g.left, g.right);
                playerGrips.step(dt);
            }
            drawLap("dl: Teo: grips");
            const redline::anim::DetailPose playerHands =
                playerGrips.pose(humanSkin.detailRig ? *humanSkin.detailRig : redline::anim::defaultDetailRig());
            // Where his hands hold things, for the weapon, his aim, the muzzle, a throw and the bow string: his own
            // hand skeleton (the default one at his size without one), in the grip it is in now.
            sim.combat().setHands(sandbox::combat::handHoldFrom(
                playerHands, humanSkin.detailRig ? *humanSkin.detailRig : redline::anim::defaultDetailRig().scaled(sim.rig().scale())));
            // The phone in his right hand.
            if (sim.player().phoneRaise > 0.05f && sim.combat().current() == sandbox::combat::WeaponId::Fists && !phoneCamNow) {
                std::array<redline::physics::BoneTransform, redline::physics::BoneCount> core;
                for (int b = 0; b < redline::physics::BoneCount; ++b)
                    core[size_t(b)] = bones[size_t(b)].at(blend);
                phoneProp.draw(core, playerHands, humanSkin.detailRig ? *humanSkin.detailRig : redline::anim::defaultDetailRig(),
                               sim.player().phoneRaise, sim.player().phoneAtEar, phone.settings.wallpaper, instances);
            }
            // His equipment: the tool in his hand (moved with the drawn forearm, so it never lags the
            // hand between physics steps), the mask, headphones, the duffel; the flashlight's beam.
            {
                std::array<redline::physics::BoneTransform, redline::physics::BoneCount> core;
                for (int b = 0; b < redline::physics::BoneCount; ++b)
                    core[size_t(b)] = bones[size_t(b)].at(blend);
                const sandbox::Player& pl = sim.player();
                sandbox::gear::GearHold h = pl.gearHold;
                if (h.posed) {
                    const glm::quat facing = glm::angleAxis(pl.yaw(), glm::vec3(0, 1, 0));
                    const redline::physics::BoneTransform& was = pl.bones()[redline::physics::ForeArmR];
                    const redline::physics::BoneTransform& now = core[redline::physics::ForeArmR];
                    const glm::quat d = now.rotation * glm::inverse(was.rotation);
                    h.gripModel = now.position + d * (pl.feet() + facing * h.gripModel - was.position);
                    h.forwardModel = d * (facing * h.forwardModel);
                    h.upModel = d * (facing * h.upModel);
                }
                gearView.draw(gearSys, core, h, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 1.0f, false,
                              float(sim.time()), instances, renderer.localLights);
            }
            drawLap("dl: Teo: hands, phone, gear");
            sandbox::updateHair(playerHair, playerHairRig, humanSkin, boneMatrices, anchor, dt,
                                {stillAir ? glm::vec3(0.0f) : opt.wind ? opt.windVector : sandbox::windAt(headAt, environment.time), environment.wetness, cabinAir}, 0x7e0,
                                &playerHands);
            drawLap("dl: Teo: hair");
            // Which body: the light one unless the camera is close enough that it could show (his head over
            // kLightPixelsPerMetre on screen: cutscenes, the selfie camera, first person, the play camera on a
            // big screen), with a margin so it doesn't flick between them.
            {
                const bool wasLight = playerLight;
                bool light = playerLod.valid() && humanLodMesh;
                if (light && playerBodyPin != "light") {
                    const float d = std::max(glm::length(headAt - view.position), 0.05f);
                    const float pxPerM = view.projection[1][1] * float(std::max(size.y, 1)) / (2.0f * d);
                    light = pxPerM < sandbox::kLightPixelsPerMetre * (wasLight ? 1.0f : 0.85f);
                }
                if (wasLight && !light)
                    playerGrime.inherit(playerLod.nearest, playerLod.vertices); // the rest take up the grime he got meanwhile
                playerLight = light;
            }
            const redline::SkinnedMeshData& drawnSkin = playerLight ? playerLod.skin : humanSkin;
            redline::Mesh* const drawnMesh = playerLight ? humanLodMesh.get() : humanMesh.get();
            // His face: blinks, breath, effort, pain, anger, fear (worked out here: it reads the game and his voice).
            bool faceOn = false, gazeStill = false;
            if (playerFaceRig.valid()) {
                const sandbox::Player& pl = sim.player();
                sandbox::FaceInputs face;
                const glm::vec3 vel = pl.velocity();
                face.effort = std::clamp((glm::length(glm::vec2(vel.x, vel.z)) - 3.5f) / 3.0f, 0.0f, 1.0f);
                face.pain = std::clamp(pl.flinch() / 0.35f, 0.0f, 1.0f);
                if (pl.state() == sandbox::Player::State::Ragdoll)
                    face.pain = std::max(face.pain, 0.6f);
                face.anger = (pl.fightStance.mode != sandbox::fight::Stance::Mode::Off ||
                              sim.combat().current() != sandbox::combat::WeaponId::Fists) ? 1.0f : 0.0f;
                face.fear = std::clamp(float(sim.services().wanted().stars()) / 3.0f, 0.0f, 1.0f);
                if (pl.phoneCamera == 2) { // a selfie: a smile for most poses, a hard stare for the tough one
                    const bool tough = pl.selfiePose == int(sandbox::phone::SelfiePose::Tough);
                    face.smile = tough ? 0.0f : 1.0f;
                    face.anger = tough ? 0.6f : face.anger;
                    face.fear = 0.0f;
                }
                face.out = pl.stayDown;
                face.line = pl.stayDown ? nullptr : teoVoice.mouth();
                sim.player().saying = teoVoice.speaking();
                sim.player().sayStress = face.line ? face.line->stress : 0.0f;
                if (!opt.faceMood.empty()) {
                    const std::string& m = opt.faceMood;
                    face.pain = m == "pain" ? 1.0f : face.pain;
                    face.anger = m == "anger" ? 1.0f : 0.0f;
                    face.fear = m == "fear" ? 1.0f : 0.0f;
                    face.effort = m == "effort" ? 1.0f : face.effort;
                    face.talk = m == "talk" ? 1.0f : 0.0f;
                    face.smile = m == "smile" ? 1.0f : face.smile;
                    face.out = m == "out" || face.out;
                    face.noBlink = true;
                }
                sandbox::updateFace(playerFace, playerFaceRig, face, dt);
                playerFlush = std::clamp(0.8f * playerFace.puff + 0.5f * face.anger + 0.35f * playerFace.pain, 0.0f, 1.0f);
                faceOn = true; // moved on the body's job, with the eyes
                gazeStill = face.out || (face.noBlink && face.talk <= 0.0f && !face.line);
            }
            drawLap("dl: Teo: face");
            // Rain, sweat, dirt and blood on him (C6). Hits land on last frame's body (the job below has this
            // frame's): a frame late at most.
            {
                sandbox::Player& pl = sim.player();
                for (const sandbox::Player::HitMark& h : pl.hitMarks) {
                    glm::vec3 at = h.point;
                    if (glm::dot(at, at) < 1e-6f) {
                        const int b = std::clamp(h.bone, 0, int(redline::physics::BoneCount) - 1);
                        const int next = b == redline::physics::Head ? b : std::min(b + 1, int(redline::physics::BoneCount) - 1);
                        at = glm::mix(bones[size_t(b)].at(blend).position, bones[size_t(next)].at(blend).position, 0.4f);
                    }
                    playerGrime.hit(at, h.severity, h.bullet, teoBody.skinned, teoAnchorBefore);
                }
                pl.hitMarks.clear();
                if (!grimeForced && !opt.grimeLook.empty() && !teoBody.skinned.empty()) {
                    // --grime: show the looks at once (screenshots, checks).
                    grimeForced = true;
                    const std::string& g = opt.grimeLook;
                    const bool all = g == "all";
                    if (g == "wet" || g == "rain" || all)
                        playerGrime.force(g == "rain" ? 0.55f : 1.0f, 0.0f, 0.0f);
                    if (g == "sweat" || all)
                        playerGrime.force(0.0f, 1.0f, 0.0f);
                    if (g == "dirt" || all)
                        playerGrime.force(0.0f, 0.0f, 0.55f, {0.36f, 0.3f, 0.22f});
                    if (g == "mud")
                        playerGrime.force(0.5f, 0.0f, 0.8f, {0.17f, 0.12f, 0.08f});
                    if (g == "blood" || g == "beaten" || all) {
                        const glm::vec3 chestAt = bones[redline::physics::Chest].at(blend).position;
                        const glm::quat rot = bones[redline::physics::Chest].at(blend).rotation;
                        playerGrime.hit(chestAt + rot * glm::vec3(0.08f, 0.12f, 0.2f), 0.8f, true, teoBody.skinned, teoAnchorBefore);
                        playerGrime.hit(bones[redline::physics::UpperArmL].at(blend).position + glm::vec3(0.0f, -0.12f, 0.0f), 0.6f,
                                        true, teoBody.skinned, teoAnchorBefore);
                    }
                    if (g == "beaten" || all) {
                        const glm::vec3 head = bones[redline::physics::Head].at(blend).position;
                        const glm::quat hr = bones[redline::physics::Head].at(blend).rotation;
                        playerGrime.hit(head + hr * glm::vec3(0.045f, 0.1f, 0.09f), 0.9f, false, teoBody.skinned, teoAnchorBefore);
                    }
                    // Let the blood run and the bruises come up (all of him each step).
                    const int slicesBefore = playerGrime.slices();
                    playerGrime.setSlices(1);
                    for (int k = 0; k < 600; ++k)
                        playerGrime.step(sandbox::GrimeInputs{0.25f, 0.0f, glm::vec3(0.0f), 18.0f, 0.0f, -1e9f,
                                                              g == "sweat" || all ? 1.0f : 0.0f},
                                         teoBody.skinned, teoAnchorBefore);
                    playerGrime.setSlices(slicesBefore);
                    if (g == "wet" || g == "rain" || all)
                        playerGrime.force(g == "rain" ? 0.55f : 1.0f, 0.0f, 0.0f);
                }
            }
            {
                const std::vector<sandbox::body::Tattoo> worn = wornTattoos();
                if (!sameTattoos(worn, playerTattoos.worn)) {
                    playerTattoos = sandbox::buildTattoos(humanSkin, worn, sandbox::humanTextures().tattoos);
                    // The same ink laid on the light body's own triangles (so it sits on the surface drawn).
                    playerLodTattoos = playerLod.valid() ? sandbox::buildTattoos(playerLod.skin, worn, sandbox::humanTextures().tattoos)
                                                         : sandbox::TattooMesh{};
                    playerLodTattoos.worn = worn;
                    lodTattooMesh = playerLodTattoos.empty()
                                        ? nullptr
                                        : std::make_unique<redline::Mesh>(playerLodTattoos.mesh, redline::MeshUsage::Dynamic);
                    redline::log::info("Teo's tattoos: " + std::to_string(playerTattoos.tattoos) + " of " + std::to_string(worn.size()) +
                                       " inked, " + std::to_string(playerTattoos.mesh.indices.size() / 3) + " triangles (layer " +
                                       std::to_string(sandbox::humanTextures().tattoos) + ")");
                    tattooMesh = playerTattoos.empty()
                                     ? nullptr
                                     : std::make_unique<redline::Mesh>(playerTattoos.mesh, redline::MeshUsage::Dynamic);
                }
            }
            // The rest of him (skinning, clothes, face, eyes, grime, skin detail, packing) runs on a task thread
            // while the main thread builds the rest of the frame (CpuBody.h); it's handed over further down.
            {
                sandbox::TattooMesh& ink = playerLight ? playerLodTattoos : playerTattoos;
                redline::Mesh* inkMesh = playerLight ? lodTattooMesh.get() : tattooMesh.get();
                sandbox::CpuBodyParts parts;
                parts.skin = &drawnSkin;
                parts.rigSkin = &humanSkin;
                parts.clothRig = &playerClothRig;
                parts.cloth = &playerCloth;
                parts.faceRig = &playerFaceRig;
                parts.face = &playerFace;
                parts.gaze = &playerGaze;
                parts.grime = &playerGrime;
                parts.standIn = playerShadowMesh ? &playerShadowStandIn : nullptr;
                parts.tattoos = inkMesh ? &ink : nullptr;
                sandbox::CpuBodyFrame job;
                job.bones = boneMatrices;
                job.anchor = anchor;
                job.dt = dt;
                job.weather = {stillAir ? glm::vec3(0.0f) : opt.wind ? opt.windVector : sandbox::windAt(headAt, environment.time), environment.wetness};
                job.face = faceOn;
                job.gazeStill = gazeStill;
                job.flush = playerFlush;
                job.grime = true;
                job.grimeIn = grimeInputs(dt, headAt, anchor);
                teoBody.start(parts, std::move(job));
                teoDraw = {drawnMesh, inkMesh, anchor, true};
                teoAnchorBefore = anchor;
            }
            drawLap("dl: Teo: job started");
            if (playerStrandMesh) {
                // His strand hair: bent on the GPU by the same head and hair-guide bones.
                redline::MeshInstance strandsInst{playerLight && playerLightStrandMesh ? playerLightStrandMesh.get()
                                                                                       : playerStrandMesh.get(),
                                                  glm::mat3(1.0f), anchor};
                strandsInst.bones = redline::appendBonePalette(playerStrandSkin, boneMatrices, renderer.bonePalette);
                if (playerBonesBefore.size() == boneMatrices.size())
                    strandsInst.previousBones = redline::appendBonePalette(playerStrandSkin, playerBonesBefore, renderer.bonePalette);
                playerBonesBefore = boneMatrices;
                strandsInst.bounds = redline::poseBounds(boneMatrices, anchor, 0.6f);
                strandsInst.shadowMesh = playerStrandNoShadow.get();
                strandsInst.shadowMeshEverywhere = true;
                instances.push_back(strandsInst);
            }
        } else {
            for (int b = 0; b < redline::physics::BoneCount; ++b) {
                const redline::physics::BoneTransform t = bones[size_t(b)].at(blend);
                instances.push_back({bodyMeshes[size_t(b)].get(), glm::mat3_cast(t.rotation), t.position});
            }
        }
        drawLap("dl: Teo (skin, hair, cloth, face, grime)");
        if (barrierMesh)
            instances.push_back({barrierMesh.get(), glm::mat3(1.0f), barrierAt});
        for (const sandbox::Simulation::Prop& p : sim.props()) {
            const redline::physics::BoneTransform t = p.motion.at(blend);
            instances.push_back({propMeshes[size_t(p.kind)].get(), glm::mat3_cast(t.rotation), t.position});
        }
        drawLap("dl: props");
        // --- Boats: vvslov's models (every piece moving, BoatPackView.h), else the hull and the outboard turned by the helm ---
        for (const auto& b : sim.boats().boats()) {
            const glm::vec3 pos = glm::mix(b->previous.position, b->current.position, blend);
            if (glm::dot(pos - viewPos, pos - viewPos) > 1500.0f * 1500.0f)
                continue;
            const glm::quat rot = glm::slerp(b->previous.rotation, b->current.rotation, blend);
            const bool aboardBoat = sim.playerBoat() == b.get() || sim.deckBoat() == b.get();
            if (boatPackView.draw(instances, *b, sim.boats().design(*b), pos, rot, glm::length(pos - viewPos), aboardBoat,
                                  float(sim.time())))
                continue;
            const BoatMeshSet& m = boatMeshes[size_t(b->model)];
            const glm::vec4 gelcoat(1.0f, 1.0f, 1.0f, 0.0f);
            instances.push_back({m.hull.get(), glm::mat3_cast(rot), pos, gelcoat});
            const glm::quat engineRot = rot * glm::angleAxis(b->steer, glm::vec3(0, 1, 0));
            instances.push_back({m.engine.get(), glm::mat3_cast(engineRot), pos + rot * m.pivot, gelcoat});
        }
        // The vehicle showroom's boats, up on their cradles (on show only: there's no water in there).
        for (const auto& b : vehicleShowroom.boatsOnShow()) {
            if (glm::dot(b.position - viewPos, b.position - viewPos) > 600.0f * 600.0f || size_t(b.model) >= boatMeshes.size())
                continue;
            const glm::quat rot = glm::angleAxis(b.yaw, glm::vec3(0, 1, 0));
            if (boatPackView.drawStill(instances, sandbox::water::boatCatalogue()[size_t(b.model)], b.position, rot,
                                       glm::length(b.position - viewPos)))
                continue;
            const BoatMeshSet& m = boatMeshes[size_t(b.model)];
            const glm::vec4 gelcoat(1.0f, 1.0f, 1.0f, 0.0f);
            instances.push_back({m.hull.get(), glm::mat3_cast(rot), b.position, gelcoat});
            instances.push_back({m.engine.get(), glm::mat3_cast(rot), b.position + rot * m.pivot, gelcoat});
        }
        drawLap("dl: boats");
        // --- Bikes: frame, fork and bars turned by the steering, rear end swinging with the suspension, wheels,
        // cranks and level pedals; and the share-bike docks ---
        {
            const bool dark = timeOfDay >= int(TimeOfDay::Dusk);
            for (const auto& bp : sim.bikes().bikes()) {
                const sandbox::bikes::Bike& b = *bp;
                const glm::vec3 pos = glm::mix(b.previous.position, b.current.position, blend);
                if (glm::dot(pos - viewPos, pos - viewPos) > 160.0f * 160.0f)
                    continue;
                const glm::quat rot = glm::slerp(b.previous.rotation, b.current.rotation, blend);
                const glm::quat invNow = glm::inverse(b.current.rotation);
                const BikeMeshSet& m = bikeMeshes[size_t(b.model)];
                const sandbox::bikes::BikeMeshes& p = m.parts;
                // Lamps: on whenever it's dark and someone's riding (share bikes' dynamo lamps); brake light when braking.
                // A motorbike's lamps run with its engine (day-running), and its dash lights up (bit 4096).
                const int lamps = ((dark && b.ridden) || b.engineOn ? 1 : 0) + (b.controls.brake > 0.1f || b.controls.rearBrake > 0.1f ? 2 : 0) +
                                  (b.engineOn ? 4096 : 0);
                // The frame's paint (the meshes are painted white and tinted per instance; the catalogue's colours are sRGB).
                const glm::vec3 paint = glm::pow(glm::max(sim.bikes().design(b).frameColour, glm::vec3(0.0f)), glm::vec3(2.2f));
                const glm::vec4 params(glm::max(paint, glm::vec3(0.002f)), float(lamps));
                const glm::mat3 r = glm::mat3_cast(rot);
                if (!sim.bikes().design(b).pack.empty()) {
                    // One of vvslov's models: every piece moved as on the real bike.
                    sandbox::bikes::BikePackPose pose;
                    pose.steer = b.wheels[0].steer;
                    pose.wheelsKnown = true;
                    for (int w = 0; w < 2; ++w) {
                        pose.axle[w] = invNow * (b.wheels[size_t(w)].centre - b.current.position);
                        pose.wheel[w] = invNow * b.wheels[size_t(w)].rotation;
                    }
                    pose.frontBrake = b.controls.brake;
                    pose.rearBrake = std::max(b.controls.brake * 0.5f, b.controls.rearBrake);
                    pose.clutch = 1.0f - b.clutch;
                    pose.throttle = b.throttle;
                    pose.gearLever = b.shifting > 0.0f ? 1.0f : 0.0f;
                    pose.standDown = b.parked && !b.ridden;
                    if (bikePacks.draw(instances, b.model, pos, rot, pose, params, std::sqrt(glm::dot(pos - viewPos, pos - viewPos))))
                        continue;
                }
                auto put = [&](const std::unique_ptr<redline::Mesh>& mesh, const glm::quat& local, const glm::vec3& at) {
                    if (mesh)
                        instances.push_back({mesh.get(), glm::mat3_cast(rot * local), pos + rot * at, params});
                };
                if (m.frame)
                    instances.push_back({m.frame.get(), r, pos, params});
                // The fork turns about the steering axis by the front wheel's steer angle.
                const glm::quat steer = glm::angleAxis(b.wheels[0].steer, p.steerAxis);
                put(m.front, steer, p.steerPivot - steer * p.steerPivot);
                if (m.bars) {
                    // A cargo bike's bars turn the front wheel through a rod: the same angle on their own headset.
                    const glm::quat bars = glm::angleAxis(b.wheels[0].steer, p.barAxis);
                    put(m.bars, bars, p.barPivot - bars * p.barPivot);
                }
                // Wheels where the physics has them, relative to the frame (so they blend with it).
                glm::vec3 axle[2];
                for (int w = 0; w < 2; ++w) {
                    const sandbox::bikes::BikeWheel& wh = b.wheels[size_t(w)];
                    axle[w] = invNow * (wh.centre - b.current.position);
                    put(w == 0 ? m.wheelFront : m.wheelRear, invNow * wh.rotation, axle[w]);
                }
                if (m.rear) {
                    // The rear end swings about its pivot to keep the axle where the wheel is.
                    const glm::vec2 rest(p.rearAxleRest.y - p.rearPivot.y, p.rearAxleRest.z - p.rearPivot.z);
                    const glm::vec2 now(axle[1].y - p.rearPivot.y, axle[1].z - p.rearPivot.z);
                    // (A turn about +X by a carries (y, z) round by a in the y-z plane.)
                    const float swing = std::atan2(now.y, now.x) - std::atan2(rest.y, rest.x);
                    const glm::quat q = glm::angleAxis(std::isfinite(swing) ? swing : 0.0f, glm::vec3(1, 0, 0));
                    put(m.rear, q, p.rearPivot - q * p.rearPivot);
                }
                if (m.beaconA && m.beaconB) {
                    // Police lamps: red and blue in turn (about 2.5 flashes a second each) while the siren is on.
                    const bool on = b.siren && b.engineOn;
                    const bool phase = std::fmod(float(sim.time()) * 5.0f, 2.0f) < 1.0f;
                    glm::vec4 lit = params, unlit = params;
                    lit.w = float(int(params.w) | 4096);
                    unlit.w = float(int(params.w) & ~4096);
                    instances.push_back({m.beaconA.get(), r, pos, on && phase ? lit : unlit});
                    instances.push_back({m.beaconB.get(), r, pos, on && !phase ? lit : unlit});
                }
                const glm::quat crank = glm::angleAxis(b.crank, glm::vec3(1, 0, 0));
                put(m.crank, crank, p.bottomBracket);
                const float L = p.crankLength, c = b.crank;
                put(m.pedal, glm::quat(1, 0, 0, 0), p.bottomBracket + glm::vec3(-p.pedalOffset, -L * std::cos(c), -L * std::sin(c)));
                put(m.pedal, glm::quat(1, 0, 0, 0), p.bottomBracket + glm::vec3(p.pedalOffset, L * std::cos(c), L * std::sin(c)));
            }
            for (const sandbox::Simulation::BikeDock& dock : sim.bikeDocks()) {
                if (glm::dot(dock.position - viewPos, dock.position - viewPos) > 200.0f * 200.0f)
                    continue;
                const glm::quat q = glm::angleAxis(dock.yaw, glm::vec3(0, 1, 0));
                const glm::mat3 r = glm::mat3_cast(q);
                const glm::vec4 params(1.0f, 1.0f, 1.0f, dark ? 1.0f : 0.0f);
                for (int bay = 0; bay < dock.bays; ++bay) {
                    if (!dock.motos)
                        instances.push_back({dock.corral ? corralBay.get() : bikeDockBay.get(), r, dock.bayPosition(bay), params});
                    // A bike locked in the bay that isn't a physics body yet (the player is far off): drawn standing there.
                    const int model = size_t(bay) < dock.bayModel.size() ? dock.bayModel[size_t(bay)] : -1;
                    if (model < 0 || dock.bayBike[size_t(bay)])
                        continue;
                    const BikeMeshSet& m = bikeMeshes[size_t(model)];
                    const sandbox::bikes::BikeDesign& d = sandbox::bikes::bikeCatalogue()[size_t(model)];
                    const glm::vec3 paint = glm::pow(glm::max(d.frameColour, glm::vec3(0.0f)), glm::vec3(2.2f));
                    const glm::vec4 bp(glm::max(paint, glm::vec3(0.002f)), 0.0f);
                    const glm::vec3 at = dock.bayPosition(bay);
                    if (!d.pack.empty()) {
                        sandbox::bikes::BikePackPose pose;
                        pose.standDown = true;
                        if (bikePacks.draw(instances, model, at, q, pose, bp, std::sqrt(glm::dot(at - viewPos, at - viewPos))))
                            continue;
                    }
                    auto put = [&](const std::unique_ptr<redline::Mesh>& mesh, const glm::vec3& local) {
                        if (mesh)
                            instances.push_back({mesh.get(), r, at + q * local, bp});
                    };
                    put(m.frame, glm::vec3(0.0f));
                    put(m.front, glm::vec3(0.0f));
                    put(m.bars, glm::vec3(0.0f));
                    put(m.rear, glm::vec3(0.0f));
                    put(m.wheelFront, glm::vec3(0.0f, d.frontRadius, 0.5f * d.wheelbase));
                    put(m.wheelRear, m.parts.rearAxleRest);
                    put(m.crank, m.parts.bottomBracket);
                    const float L = m.parts.crankLength;
                    put(m.pedal, m.parts.bottomBracket + glm::vec3(-m.parts.pedalOffset, -L, 0.0f));
                    put(m.pedal, m.parts.bottomBracket + glm::vec3(m.parts.pedalOffset, L, 0.0f));
                }
                if (dock.motos) {
                    // (Nothing but the bikes themselves.)
                } else if (dock.corral) {
                    // (The spaces follow one another along world X, whichever way the scooters face.)
                    instances.push_back({corralEnd.get(), r, dock.bayPosition(0) - glm::vec3(0.5f * dock.spacing, 0.0f, 0.0f), params});
                    instances.push_back({corralEnd.get(), r, dock.bayPosition(dock.bays - 1) + glm::vec3(0.5f * dock.spacing, 0.0f, 0.0f), params});
                } else {
                    instances.push_back({bikeDockKiosk.get(), r, dock.position + q * glm::vec3(-1.0f, 0.0f, 0.0f), params});
                }
            }
        }
        bikePacks.update(dt);
        drawLap("dl: bikes");
        // --- Aircraft (aircraft/): the whole model close by or from inside, its lamps, its cabin's lights ---
        for (const auto& ap : sim.aircraft().aircraft()) {
            const sandbox::aircraft::Aircraft& a = *ap;
            const float dist = glm::length(a.position - viewPos);
            if (dist > 9000.0f)
                continue;
            const bool inside = sim.aircraft().insideCabin(a, viewPos, 0.6f);
            // Aboard (walking its cabin, in a seat or at the controls): the whole model, whatever the camera does.
            const bool aboard = sim.cabinAircraft() == &a || sim.seatAircraft() == &a || sim.playerAircraft() == &a;
            aircraftView.draw(instances, sim.aircraft(), a, dist, inside, float(sim.time()), aboard);
            if (dist > 160.0f)
                continue;
            std::vector<sandbox::aircraft::AircraftView::Lamp> lamps;
            aircraftView.lamps(lamps, sim.aircraft(), a, float(sim.time()));
            for (const auto& l : lamps) {
                redline::LocalLight ll;
                ll.position = l.position;
                ll.color = l.color;
                ll.radius = l.range;
                renderer.localLights.push_back(ll);
            }
            // The cabins' ceiling lights: warm white down the main deck and the upper deck.
            if (const sandbox::aircraft::AirPackInfo* info = sim.aircraft().info(a); info && info->hasCabin) {
                for (float z = info->cabinLoZ + 6.0f; z < info->cabinHiZ - 4.0f; z += 6.5f) {
                    redline::LocalLight ll;
                    ll.position = a.toWorld({0.0f, 1.75f, z});
                    ll.direction = a.rotation * glm::vec3(0.0f, -1.0f, 0.0f);
                    ll.color = glm::vec3(1.0f, 0.9f, 0.76f) * 2.4f;
                    ll.radius = 6.5f;
                    renderer.localLights.push_back(ll);
                }
                for (float z = 13.0f; z < 29.0f; z += 5.0f) {
                    redline::LocalLight ll;
                    ll.position = a.toWorld({0.0f, 4.1f, z});
                    ll.color = glm::vec3(1.0f, 0.86f, 0.7f) * 1.6f;
                    ll.radius = 5.0f;
                    renderer.localLights.push_back(ll);
                }
            }
        }
        aircraftView.update(dt);
        boatPackView.update(dt);
        drawLap("dl: aircraft");
        // --- Cars ---
        const bool night = dayCycle ? lightNow.nightLights > 0.5f : timeOfDay >= int(TimeOfDay::Dusk);
        sim.setNight(night); // traffic switches on at dusk; the player's car follows its own switch (Auto, On, Off)
        auto carParams = [](const sandbox::CarPaint& paint, int lights) {
            return glm::vec4(paint.linear, float(lights + (paint.metallic ? 8 : 0)));
        };
        bool bodyDrawn = false; // the damage view already drew this car's (crashed) body
        // Winter look: the snow lying on a car, and for a car parked at the kerb
        // the bank of road snow the plows threw against its street side.
        auto drawCarSnow = [&](int model, const glm::vec3& pos, const glm::quat& rot, float depth, bool parked) {
            if (depth < 0.012f && !parked)
                return;
            const glm::vec3 d = pos - viewPos;
            if (glm::dot(d, d) > 220.0f * 220.0f)
                return;
            const glm::mat3 r = glm::mat3_cast(rot);
            if (const redline::Mesh* cap = carSnow.cap(model, depth))
                instances.push_back({cap, r, pos});
            if (!parked)
                return;
            const float h = sandbox::weather::CarSnowMeshes::bankHeight(sim.weather().groundAt(pos).berm);
            if (h < 0.06f)
                return;
            // Which side is the road: the far side of the street from the kerb it's parked at.
            const sandbox::World& w = *world.world;
            const glm::vec2 l = glm::mod(glm::vec2(pos.x, pos.z) - w.origin(), glm::vec2(w.pitch()));
            const float rw = w.roadWidth();
            glm::vec2 road(0.0f);
            if (l.y < rw && l.x >= rw)
                road = glm::vec2(0.0f, l.y < rw * 0.5f ? 1.0f : -1.0f);
            else if (l.x < rw && l.y >= rw)
                road = glm::vec2(l.x < rw * 0.5f ? 1.0f : -1.0f, 0.0f);
            else
                return;
            const glm::vec3 side = r * glm::vec3(1.0f, 0.0f, 0.0f);
            const float s = glm::dot(glm::vec2(side.x, side.z), road) >= 0.0f ? 1.0f : -1.0f;
            const sandbox::CarModelData& md = sim.carModels()[size_t(model)];
            const float width = std::clamp(0.5f + h * 0.9f, 0.5f, 1.3f);
            const glm::mat3 m = r * glm::mat3(glm::vec3(s * width, 0, 0), glm::vec3(0, h, 0), glm::vec3(0, 0, s));
            const glm::vec3 at = pos + r * glm::vec3(s * (md.center.x + md.halfExtents.x - 0.08f), 0.0f, md.center.z);
            if (const redline::Mesh* bank = carSnow.bank(model))
                instances.push_back({bank, m, glm::vec3(at.x, pos.y - 0.02f, at.z)});
        };
        // Vehicles' share of the card: what nothing has needed for a while goes, the longest unused first (a frame
        // start is a safe point: nothing drawn yet holds the meshes that go).
        vehicleMemory.frame(window.time());
        vehicleMemory.trim();
        for (int m : carNearDrops)
            dropCarNear(m);
        carNearDrops.clear();
        // Near models the last frame asked for: the nearest first, a few milliseconds' worth (one at least).
        if (!carNearWanted.empty()) {
            redline::profile::Scope nearScope("cars: near bodies onto the card"); // (named in the hitch report)
            std::sort(carNearWanted.begin(), carNearWanted.end());
            const auto from = std::chrono::steady_clock::now();
            int made = 0;
            for (const auto& [d, model] : carNearWanted) {
                if (carMeshes[size_t(model)].body || !carMeshes[size_t(model)].in())
                    continue;
                if (made > 0 && std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - from).count() > kCarNearMsPerFrame)
                    break; // the rest next frame (they are still far enough not to show it)
                makeCarNear(model);
                ++made;
            }
            carNearWanted.clear();
        }
        // A supercar's light copy came in or was let go (CarPacks.h): its GPU meshes follow.
        if (oneOffDetail.waitForLoads)
            sandbox::carpacks::finishLoads();
        // Put on the GPU a few models a frame, not every one that came in at once (12-26 night playtest: 298 meshes,
        // 157 MB in one 250 ms frame at the start, 88-96 ms ones later): the rest wait a frame or two, unseen as
        // they already were until their pack came in. Letting go is cheap and always done. A screenshot run
        // takes them all at once (the same picture whatever the machine's speed).
        {
            redline::profile::Scope packScope("cars: light packs onto the card");
            const auto uploadsFrom = std::chrono::steady_clock::now();
            const bool all = oneOffDetail.waitForLoads;
            int uploaded = 0;
            for (size_t m = 0; m < carMeshes.size(); ++m)
                if (carMeshVersions[m] != sim.carModels()[m].packVersion) {
                    const bool upload = !sim.carModels()[m].body.empty();
                    if (upload && !all && uploaded > 0 &&
                        std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - uploadsFrom).count() > kCarUploadMsPerFrame)
                        continue; // next frame
                    dropCarNear(int(m)); // (made again from the new copy when a car of it comes near)
                    carMeshes[m] = makeCarMeshes(sim.carModels()[m]);
                    carMeshVersions[m] = sim.carModels()[m].packVersion;
                    sim.dropUploadedCarMeshes(int(m)); // on the card now: its RAM copies of the draw-only parts go
                    uploaded += upload ? 1 : 0;
                    if (sim.carModels()[m].lazyPack) {
                        // A light pack is a set of its own in the vehicles' share: let go oldest first when over it.
                        if (carMeshes[m].in()) {
                            size_t bytes = 0;
                            const CarMeshes& c = carMeshes[m];
                            for (const auto* p : {&c.bodyFar, &c.bodyMid, &c.wheel, &c.wheelFar, &c.caliper, &c.wheelRim, &c.wheelRimFar,
                                                  &c.tyreFlat, &c.tyreFlatFar, &c.wheelRear, &c.wheelRearFar, &c.caliperRear})
                                bytes += *p ? (*p)->gpuBytes() : 0;
                            vehicleMemory.hold(carPackGroup, uint64_t(m), bytes);
                        } else {
                            vehicleMemory.release(carPackGroup, uint64_t(m));
                        }
                    }
                }
        }
        // A heavy truck's pose for its work pieces (set by the car loop for the car being drawn; null: at rest).
        const sandbox::OneOffPose* heavyPose = nullptr;
        bool heavyPiecesDrawn = false; // its full model drew them already
        // Which car is being drawn (set by the car and traffic loops; null: no memory of it), and which detail each
        // drew at last frame: a car swaps body and wheels only once it is well past the line, not back and forth
        // on it. Standing about 14 m from a stopped car, the camera's sway crossed the wheels' line every few
        // frames and the spokes jumped between the two wheel models (vvslov's 12-29 playtest, 0:57).
        const void* drawKey = nullptr;
        static std::unordered_map<const void*, uint8_t> detailWas, detailNow;
        detailWas.swap(detailNow);
        detailNow.clear();
        // Rooms and portals: inside one of the generated buildings, only the rooms seen through its
        // doors, stair wells and windows are drawn, and the street only where a window or an open
        // door shows it: cars, people and their props out there aren't posed or drawn when none does,
        // and only the building and a margin cast sun shadows (the walls also go into the occlusion
        // buffer below). REDLINE_NO_PORTALS=1 turns it all off, to compare.
        if (interiorSys)
            interiorSys->see(view.position, view.projection * view.view);
        static const bool noPortals = std::getenv("REDLINE_NO_PORTALS") != nullptr;
        const auto unseen = [&](const glm::vec3& p) { return !noPortals && interiorSys && interiorSys->hiddenFromView(p); };
        crowd.hidden = unseen;
        ambientView.hidden = unseen;
        renderer.indoorCasters.active = false;
        static const bool allCasters = std::getenv("REDLINE_PORTAL_ALL_CASTERS") != nullptr; // (every sun shadow caster, to compare)
        if (!noPortals && !allCasters && interiorSys && interiorSys->viewInside() && !interiorSys->view().outside)
            if (const redline::Bounds* box = interiorSys->viewBuildingBox()) {
                renderer.indoorCasters.active = true;
                renderer.indoorCasters.box.min = box->min - glm::vec3(25.0f, 2.0f, 25.0f);
                renderer.indoorCasters.box.max = box->max + glm::vec3(25.0f, 40.0f, 25.0f);
            }
        // Portals P2: deep inside (no way out in this room or the next, none close, nothing of the
        // outside on screen) for 3 s, the outside's detailed level is capped at 40 m and the rest
        // drops to the mid level; it lifts a room before a window or door shows the street
        // (interiors/IndoorStreaming.h). REDLINE_NO_INDOOR_STREAMING=1 keeps it off.
        {
            static const bool noIndoorStreaming = noPortals || std::getenv("REDLINE_NO_INDOOR_STREAMING") != nullptr;
            static sandbox::interiors::IndoorStreaming indoorStreaming = [] {
                sandbox::interiors::IndoorStreaming s;
                if (const char* e = std::getenv("REDLINE_INDOOR_SETTLE"))
                    s.settle = float(std::atof(e));
                return s;
            }();
            static const bool indoorLog = std::getenv("REDLINE_INDOOR_LOG") != nullptr;
            const bool inside = !noIndoorStreaming && interiorSys && interiorSys->viewInside();
            const sandbox::interiors::PortalView* pv = inside ? &interiorSys->view() : nullptr;
            const bool wasDown = indoorStreaming.down;
            if (indoorLog && pv)
                redline::log::info("Indoors: room " + std::to_string(pv->room) + ", ways out " + std::to_string(pv->hopsOut) +
                                   " rooms away, nearest " + std::to_string(int(pv->exitMetres)) + " m, outside on screen " +
                                   (pv->outside ? "yes" : "no") + ", detailed reach " + std::to_string(int(streamer.settings().lodRanges[0])) + " m, world meshes " +
                                   std::to_string(int(streamer.stats().gpuMegabytes)) + " MB + cache " +
                                   std::to_string(int(streamer.stats().cacheMegabytes)) + " MB");
            indoorStreaming.step(dt, inside, pv ? pv->hopsOut : -1, pv ? pv->exitMetres : 0.0f, pv && pv->outside);
            if (indoorStreaming.down != wasDown)
                redline::log::info(indoorStreaming.down ? "Indoors: the outside streams down (detailed world capped at 40 m)"
                                                        : "Indoors: the outside streams back up");
            streamer.setDetailCap(indoorStreaming.detailCap());
        }
        auto drawCar = [&](int model, const redline::Mesh* bodyOverride, const glm::vec3& pos, const glm::quat& rot,
                           const glm::vec4& params, const std::array<redline::physics::WheelState, 4>* wheels,
                           const std::array<redline::physics::WheelState, 4>* previousWheels) {
            if (unseen(pos))
                return; // (the portals: a car in a street no window shows)
            // A long truck or trailer is near when any of it is: its distance from the nearer part of its length.
            const sandbox::CarModelData& mdl = sim.carModels()[size_t(model)];
            const float dist = mdl.heavy ? std::max(0.0f, glm::length(pos - viewPos) - std::max(0.0f, mdl.halfExtents.z - 2.5f))
                                         : glm::length(pos - viewPos);
            // (Bit 1: within the near distance last frame; bit 2: within the mid distance.)
            const auto was = drawKey ? detailWas.find(drawKey) : detailWas.end();
            const uint8_t lastDetail = was != detailWas.end() ? was->second : uint8_t(0xff);
            auto within = [&](float line, uint8_t bit) {
                constexpr float kBand = 1.5f; // m either side of the line
                if (lastDetail == 0xff)
                    return dist < line;
                return (lastDetail & bit) ? dist < line + kBand : dist < line - kBand;
            };
            const CarMeshes& cm = carMeshes[size_t(model)];
            const bool near = within(cm.bodyMid ? kCarMidReach : kCarDetailDistance, 1);
            // The detailed wheel (tread blocks, lug nuts, split spokes, the caliper behind: ~35k triangles) only
            // reads up close: past the mid distance the light wheel draws (the same outline and colours).
            const bool wheelNear = within(kCarMidDistance, 2);
            const bool pastMid = !wheelNear;
            if (drawKey)
                detailNow[drawKey] = uint8_t((near ? 1 : 0) | (wheelNear ? 2 : 0));
            // The wheels wear the car's mud and age (draw bits 13-15, 22-23): caked tyres, pitted rims.
            const int carBits = int(params.w + 0.5f);
            // (Steel wheels are sprayed the car's own colour.)
            const glm::vec4 wheelParams(sim.carModels()[size_t(model)].paintedWheels ? glm::vec3(params) : glm::vec3(0.0f), float(carBits & ((7 << 13) | (3 << 22))));
            if (!cm.in())
                return; // a supercar whose light copy is still being read (CarPacks.h)
            if (mdl.lazyPack)
                vehicleMemory.use(carPackGroup, uint64_t(model));
            if (dist < kCarNearReach) {
                // Its near model: on the card before the car is close enough to show it (or this frame, in a
                // screenshot run: the same picture whatever the machine's speed).
                vehicleMemory.use(carNearGroup, uint64_t(model));
                if (!cm.body) {
                    if (oneOffDetail.waitForLoads)
                        makeCarNear(model);
                    else
                        carNearWanted.push_back({dist, model});
                }
            }
            const glm::mat3 r = glm::mat3_cast(rot);
            if (!cm.lightPieces.empty() && !heavyPiecesDrawn) {
                // A heavy truck's work pieces (landing legs, cargo doors, a dump body...), at the level its body is
                // drawn at (a crashed or dented body is the near one), each where its job control has it.
                const int level = bodyDrawn || bodyOverride ? 1 : !near ? 3 : (cm.bodyMid && pastMid) ? 2 : 1;
                static const sandbox::OneOffPose rest;
                std::vector<glm::mat3> turn;
                std::vector<glm::vec3> shift;
                sandbox::posePieces(mdl, heavyPose ? *heavyPose : rest, turn, shift);
                const glm::mat3 rr = glm::mat3_cast(rot);
                for (const auto& lp : cm.lightPieces)
                    if (lp.level == level && size_t(lp.part) < turn.size())
                        instances.push_back({lp.mesh.get(), rr * turn[size_t(lp.part)], pos + rr * shift[size_t(lp.part)], params});
            }
            heavyPiecesDrawn = false;
            if (!bodyDrawn) {
                const redline::Mesh* bodyMesh = (near && cm.body ? cm.body : cm.bodyFar).get();
                if (near && cm.bodyMid && (pastMid || !cm.body))
                    bodyMesh = cm.bodyMid.get();
                instances.push_back({bodyOverride ? bodyOverride : bodyMesh, r, pos, params});
                if (near && !bodyOverride) {
                    // A Blender-built body's near model carries the whole modelled cabin (~4x the triangles), all
                    // of it inside the shell: the lighter mid model (same shell) casts its shadow in every cascade.
                    instances.back().shadowMesh = (cm.bodyMid ? cm.bodyMid : cm.bodyFar).get();
                    instances.back().shadowMeshEverywhere = cm.bodyMid != nullptr;
                }
                if (near && cm.glass)
                    instances.push_back({cm.glass.get(), r, pos, glm::vec4(0.0f, 0.0f, 0.0f, 32.0f)}); // see-through
            }
            bodyDrawn = false;
            if (dist > 300.0f)
                return;
            const sandbox::CarModelData& md = sim.carModels()[size_t(model)];
            const int carLights = int(params.w + 0.5f);
            const bool highBeams = (carLights & sandbox::vehicles::kLampHighBeam) != 0;
            if ((carLights & 1 || highBeams) && dist < (highBeams ? 420.0f : 260.0f)) {
                // Headlights: a beam from each lamp, a little down and splayed out. High beams
                // reach about twice as far, level and narrower (a real high beam lights ~100 m).
                const glm::vec3 fwd = rot * glm::vec3(0, 0, 1), side = rot * glm::vec3(1, 0, 0);
                for (int s = -1; s <= 1; s += 2) {
                    redline::LocalLight beam;
                    beam.position = pos + rot * glm::vec3(float(s) * md.halfExtents.x * 0.62f, md.center.y * 0.55f,
                                                          md.halfExtents.z + 0.05f);
                    beam.direction = glm::normalize(fwd + side * (float(s) * (highBeams ? 0.02f : 0.05f)) +
                                                    glm::vec3(0.0f, highBeams ? -0.025f : -0.09f, 0.0f));
                    beam.radius = highBeams ? 95.0f : 40.0f;
                    beam.color = glm::vec3(1.0f, 0.96f, 0.9f) * (highBeams ? 150.0f : 75.0f);
                    beam.cosOuter = highBeams ? 0.86f : 0.78f; // about 31 / 39 degrees
                    beam.cosInner = highBeams ? 0.975f : 0.95f;
                    renderer.localLights.push_back(beam);
                }
            }
            if ((carLights & (sandbox::vehicles::kLampSignalLeft | sandbox::vehicles::kLampSignalRight)) && dist < 90.0f) {
                // A signal's amber blink on the road and the wall beside it, front and back corners (+X is the car's left).
                for (int sideBit = 0; sideBit < 2; ++sideBit) {
                    const int bit = sideBit == 0 ? sandbox::vehicles::kLampSignalLeft : sandbox::vehicles::kLampSignalRight;
                    if (!(carLights & bit))
                        continue;
                    const float x = (sideBit == 0 ? 1.0f : -1.0f) * md.halfExtents.x * 0.85f;
                    for (int end = -1; end <= 1; end += 2) {
                        redline::LocalLight blink;
                        blink.position = pos + rot * glm::vec3(x, md.center.y * 0.62f, float(end) * (md.halfExtents.z + 0.1f));
                        blink.direction = rot * glm::normalize(glm::vec3(x > 0.0f ? 0.6f : -0.6f, -0.1f, float(end)));
                        blink.cosOuter = -0.1f;
                        blink.cosInner = 0.6f;
                        blink.radius = 4.5f;
                        blink.color = end > 0 ? glm::vec3(1.0f, 0.5f, 0.05f) * 7.0f : glm::vec3(1.0f, 0.06f, 0.02f) * 6.0f;
                        renderer.localLights.push_back(blink);
                    }
                }
            }
            if ((carLights & sandbox::vehicles::kLampInterior) && dist < 70.0f) {
                // The dome light: a warm bulb under the headliner, lighting the seats (and whoever's in them).
                redline::LocalLight dome;
                dome.position = pos + rot * glm::vec3(0.0f, md.center.y * 1.7f, 0.0f);
                dome.direction = rot * glm::vec3(0, -1, 0);
                dome.cosOuter = -0.3f;
                dome.cosInner = 0.3f;
                dome.radius = 2.6f;
                dome.color = glm::vec3(1.0f, 0.86f, 0.62f) * 3.2f;
                renderer.localLights.push_back(dome);
            }
            if ((carLights & 7) && dist < 160.0f) {
                // Tail lights (brighter when braking) and reversing lights: a red
                // (or white) glow on the road and the car behind.
                // Running lamps only leave a faint pool on the road behind; the brakes throw a stronger one. (At
                // 5x over a wide cone, 25 cm off the tail, the running glow flooded the car behind, the fog and
                // the tail itself with red, and burned the lit lamps out to white.)
                redline::LocalLight tail;
                tail.position = pos + rot * glm::vec3(0.0f, md.center.y * 0.7f, -md.halfExtents.z - 0.6f);
                tail.direction = glm::normalize(rot * glm::vec3(0.0f, -0.55f, -1.0f));
                tail.cosOuter = 0.2f;
                tail.cosInner = 0.7f;
                tail.radius = (carLights & 4) ? 7.0f : (carLights & 2) ? 6.5f : 3.5f;
                tail.color = (carLights & 4) ? glm::vec3(1.0f, 0.95f, 0.9f) * 10.0f
                                             : glm::vec3(1.0f, 0.04f, 0.02f) * ((carLights & 2) ? 6.0f : 1.2f);
                renderer.localLights.push_back(tail);
            }
            if (dist < 120.0f) {
                // A soft dark patch on the road under the car.
                const glm::vec3 fwd = rot * glm::vec3(0, 0, 1);
                redline::GroundOccluder o;
                o.center = pos + rot * glm::vec3(md.center.x, 0.0f, md.center.z);
                o.yaw = std::atan2(fwd.x, fwd.z);
                o.halfSize = {md.halfExtents.x * 0.92f, md.halfExtents.z * 0.95f};
                o.strength = 0.82f;
                renderer.groundOccluders.push_back(o);
            }
            for (int i = 0; i < 4; ++i) {
                if (wheels && (*wheels)[size_t(i)].detached)
                    continue; // torn off in a crash: it's lying in the road
                if (md.singleFront && i == 1)
                    continue; // a trike: its one front wheel stands for the pair (drawn with the left one, between them)
                if (md.singleAxle && i < 2)
                    continue; // a one-axle caravan: the back pair is drawn for both, between them
                if (md.wheelsHidden)
                    continue; // a crawler (its tracks are its body's) or a loader (its wheels its pieces): unseen
                const bool left = (i % 2) == 0;
                // Staggered wheels: the rear tyre drawn at its own size (the mesh is the front one).
                const bool rearAxle = i >= 2;
                const float sizeR = rearAxle && md.physics.rearWheelRadius > 0.0f ? md.physics.rearWheelRadius / md.physics.wheelRadius : 1.0f;
                const float sizeW = rearAxle && md.physics.rearWheelWidth > 0.0f ? md.physics.rearWheelWidth / md.physics.wheelWidth : 1.0f;
                const glm::mat3 wheelSize(glm::scale(glm::mat4(1.0f), glm::vec3(sizeW, sizeR, sizeR)));
                glm::vec3 wp;
                glm::quat steering;
                float spin = 0.0f;
                if (wheels) {
                    const auto& a = (*previousWheels)[size_t(i)];
                    const auto& b = (*wheels)[size_t(i)];
                    wp = glm::mix(a.position, b.position, blend);
                    steering = glm::slerp(a.steering, b.steering, blend);
                    spin = b.spinAngle;
                    if (md.singleFront && i == 0) {
                        const auto& a1 = (*previousWheels)[1];
                        const auto& b1 = (*wheels)[1];
                        wp = 0.5f * (wp + glm::mix(a1.position, b1.position, blend));
                    }
                    if (md.singleAxle) {
                        const auto& a1 = (*previousWheels)[size_t(i - 2)];
                        const auto& b1 = (*wheels)[size_t(i - 2)];
                        wp = 0.5f * (wp + glm::mix(a1.position, b1.position, blend));
                    }
                } else {
                    const bool front = i < 2;
                    const float track = front ? md.physics.frontTrack : md.physics.rearTrack;
                    const glm::vec3 local{(left ? 0.5f : -0.5f) * (md.singleFront && i < 2 ? 0.0f : track), md.physics.wheelRadius * sizeR,
                                          md.physics.axleCenter + (md.singleAxle ? 0.0f : (front ? 0.5f : -0.5f) * md.physics.wheelbase)};
                    wp = pos + rot * local;
                    steering = rot;
                }
                const glm::quat flip = left ? glm::quat(1, 0, 0, 0) : glm::angleAxis(3.14159265f, glm::vec3(0, 1, 0));
                const glm::quat spinQ = glm::angleAxis(left ? spin : -spin, glm::vec3(1, 0, 0));
                // A one-off's own wheels: the back pair may be bigger, and up close they're the full models.
                const int axle = i < 2 ? 0 : 1;
                const redline::Mesh* wheelMesh = (axle && cm.wheelRear ? (wheelNear ? cm.wheelRear : cm.wheelRearFar) : (wheelNear ? cm.wheel : cm.wheelFar)).get();
                const redline::Mesh* wheelShadow = (axle && cm.wheelRearShadow ? cm.wheelRearShadow : cm.wheelShadow).get();
                const redline::Mesh* brakeMesh = (axle && cm.caliperRear ? cm.caliperRear : cm.caliper).get();
                // A shared wheel mesh is scaled to the rear tyre's size; a car's own rear wheel is drawn as built.
                const glm::mat3 ownSize = (axle && cm.wheelRear) ? glm::mat3(1.0f) : wheelSize;
                if (md.oneOff && wheelNear) {
                    const sandbox::OneOffDetail::Wheels full = oneOffDetail.wheels(model);
                    wheelMesh = full.wheel[axle] ? full.wheel[axle] : wheelMesh;
                    brakeMesh = full.brake[axle] ? full.brake[axle] : brakeMesh;
                }
                // (A bigger rear wheel already stands at its own height: the physics carries its radius.)
                // Semis (vehicle V2): a tractor's rear physics axle stands for its tandem (drawn as
                // two axles), and the drive and trailer axles run twin tyres (duals).
                const bool driveOrTrailer = md.trailer || (md.tractor && i >= 2);
                const glm::vec3 axleOut = rot * glm::vec3(left ? 1.0f : -1.0f, 0.0f, 0.0f);
                const glm::vec3 along = rot * glm::vec3(0.0f, 0.0f, 1.0f);
                glm::vec3 spots[4];
                int spotCount = 0;
                for (int ax = 0; ax < ((md.tandemSpread > 0.0f && i >= 2) ? 2 : 1); ++ax) {
                    const glm::vec3 axleAt = md.tandemSpread > 0.0f && i >= 2 ? wp + along * ((ax == 0 ? 0.5f : -0.5f) * md.tandemSpread) : wp;
                    if (md.duals && driveOrTrailer && !md.twinWheels) {
                        spots[spotCount++] = axleAt + axleOut * 0.165f;
                        spots[spotCount++] = axleAt - axleOut * 0.165f;
                    } else {
                        spots[spotCount++] = axleAt;
                    }
                }
                for (int sp = 0; sp < spotCount; ++sp) {
                const glm::vec3 wp = spots[sp];
                // A hurt tyre (vehicle V1): flat, the folded tyre sits still under a
                // spinning rim; once it has shredded away, only the rim is left.
                using redline::physics::TyreCondition;
                const redline::physics::TyreState tyre = wheels ? (*wheels)[size_t(i)].tyre : redline::physics::TyreState{};
                const bool down = tyre.condition == TyreCondition::Flat || tyre.condition == TyreCondition::Shredding ||
                                  (tyre.condition == TyreCondition::Leaking && tyre.pressure < 0.6f);
                const bool bare = tyre.condition == TyreCondition::Rim;
                if ((down || bare) && cm.wheelRim) {
                    instances.push_back({(wheelNear ? cm.wheelRim : cm.wheelRimFar).get(), glm::mat3_cast(steering * flip * spinQ) * wheelSize, wp, wheelParams});
                    if (down && cm.tyreFlat) {
                        // The shredding tyre thins as its rubber goes.
                        glm::mat3 r = glm::mat3_cast(steering * flip) * wheelSize;
                        if (tyre.condition == TyreCondition::Shredding) {
                            const float k = 1.0f - 0.35f * std::clamp(tyre.wear, 0.0f, 1.0f);
                            r = r * glm::mat3(glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, k, k)));
                        }
                        instances.push_back({(wheelNear ? cm.tyreFlat : cm.tyreFlatFar).get(), r, wp, wheelParams});
                    }
                } else {
                    instances.push_back({wheelMesh, glm::mat3_cast(steering * flip * spinQ) * ownSize, wp, wheelParams});
                    if (wheelShadow) {
                        // The tread blocks, lug nuts and spokes don't show in a shadow: a plain drum
                        // of the wheel's size casts it, in every cascade, near or far.
                        instances.back().shadowMesh = wheelShadow;
                        instances.back().shadowMeshEverywhere = true;
                    }
                }
                if (wheelNear && sp == 0 && (axle == 0 ? md.frontBrakes : md.rearBrakes))
                    instances.push_back({brakeMesh, glm::mat3_cast(steering * flip) * ownSize, wp});
                }
            }
        };
        {
            redline::profile::Scope fullScope("cars: full detail onto the card");
            oneOffDetail.beginFrame(double(sim.time()));
        }
        {
            // The log says when the full cars held change (how many, and what they take on the card).
            static size_t heldCars = 0, heldMB = 0;
            const size_t n = oneOffDetail.loaded(), mb = oneOffDetail.heldBytes() >> 20;
            if (n != heldCars || (mb > heldMB + 8 || mb + 8 < heldMB)) {
                heldCars = n;
                heldMB = mb;
                char msg[96];
                std::snprintf(msg, sizeof msg, "Full-detail cars held: %zu, %zu MB on the card", n, mb);
                redline::log::info(msg);
            }
        }
        float cabinView = 0.0f; // set by the cars' loop below
        {
        redline::profile::Scope carsScope("draw list: cars");
        for (auto& kv : dentedMeshes)
            kv.second.seen = false;
        // How hard it's raining (or snowing, as melted water) where the camera is: the wipers of the cars near it.
        const sandbox::weather::WeatherHere wiperAir = sim.weather().at(viewPos);
        const float wiperRain = wiperAir.rainRate + wiperAir.snowRate;
        // Each car's wipers keep their own stroke: switched off they finish it and park, in a drizzle they
        // wipe now and then (vehicles/Wipers.h).
        static std::unordered_map<uint32_t, sandbox::Wipers> carWipers;
        static double wipersAt = sim.time();
        const float wiperDt = float(std::clamp(sim.time() - wipersAt, 0.0, 0.1));
        wipersAt = sim.time();
        if (carWipers.size() > 256)
            carWipers.clear();
        const size_t carInstancesFrom = instances.size();
        // Is the camera inside a car's cabin, or right at one of its open doors? (Lets the exposure open up
        // the way a camera's does in a car: see cabinExposure below.) Only cars within a few metres are looked at.
        for (const auto& c : sim.cars().cars()) {
            drawKey = &*c;
            const glm::vec3 pos = glm::mix(c->previous.position, c->current.position, blend);
            const glm::quat rot = glm::slerp(c->previous.rotation, c->current.rotation, blend);
            if (cabinView < 1.0f && glm::length(pos - viewPos) < 8.0f) {
                const glm::vec3 he = sim.carModels()[size_t(c->model)].halfExtents;
                const glm::vec3 local = glm::conjugate(rot) * (viewPos - pos);
                float open = std::max(std::max(c->door[0], c->door[1]), std::max(c->door[2], c->door[3]));
                if (opt.oneOffOpen || (opt.openDoors > 0.0f && c->keep))
                    open = 1.0f;
                // Inside the body: 1. Beside it, past the sill, only with a door open: fades over the door's reach.
                const float side = std::abs(local.x) - he.x * 0.92f;
                const float ends = std::abs(local.z) - he.z * 0.75f;
                const float up = local.y - (2.0f * he.y + 0.25f);
                float inCab = (side <= 0.0f && ends <= 0.0f && up <= 0.0f) ? 1.0f : 0.0f;
                if (inCab < 1.0f && open > 0.3f && ends <= 0.0f && up <= 0.0f && side > 0.0f)
                    inCab = std::clamp(1.0f - side / 0.9f, 0.0f, 1.0f) * std::clamp((open - 0.3f) / 0.4f, 0.0f, 1.0f);
                cabinView = std::max(cabinView, inCab);
            }
            const auto& vs = c->vehicle->state();
            int lights = c->headlights ? 1 : 0;
            if (c->driven && vs.braking) lights |= 2;
            if (c->driven && vs.reversing) lights |= 4;
            // The ignition's on (engine running or the starter turning): the dash displays light up.
            if (c->controls.engineRunning() || c->controls.engine() == sandbox::vehicles::EngineState::Cranking || c->someoneIn || (c->traffic && c->driven))
                lights |= 4096;
            if (opt.showLights && c->keep)
                lights |= 4096; // (a car show with its lamps on: the ignition too)
            lights |= sandbox::vehicles::lampBits(c->controls); // signals, hazards, high beams, the dome light
            if (c->isTrailer() && c->hitch->coupled())
                if (const sandbox::Car* t = sim.cars().byId(c->hitch->tractor)) {
                    // A trailer's lamps are wired to the tractor's (the 7-way plug): tail, brake, reverse and the signals.
                    const auto& ts = t->vehicle->state();
                    lights = (t->headlights ? 1 : 0) | (t->driven && ts.braking ? 2 : 0) | (t->driven && ts.reversing ? 4 : 0) |
                             (sandbox::vehicles::lampBits(t->controls) &
                              (sandbox::vehicles::kLampSignalLeft | sandbox::vehicles::kLampSignalRight |
                               sandbox::vehicles::kLampSignallingLeft | sandbox::vehicles::kLampSignallingRight));
                }
            lights |= int(std::lround(c->dirt * 7.0f)) << 13; // road grime (bits 13-15; a mud wash past ~4)
            lights |= std::clamp(c->age, 0, 3) << 22;           // wear (bits 22-23): rust, fading, pitted chrome
            const redline::Mesh* body = nullptr;
            // Burning or burnt out: the paint chars.
            float burnt = c->crash && c->crash->exploded ? 1.0f : 0.0f;
            for (const sandbox::CarFire& f : sim.services().fires())
                if (f.carId == c->id)
                    burnt = std::max(burnt, 0.45f * std::clamp(f.burning / 50.0f, 0.0f, 1.0f)); // dulled by heat; the patches char (Dent::scorch)
            glm::vec4 params = carParams(c->paint, lights);
            if (burnt > 0.0f) {
                // Burnt out: not a black lump but heat-browned steel, ash-grey on top where the paint burned off, the
                // rust coming through (the paint's wear patterns, bits 22-23, at their worst; vvslov's 12-26 PC run).
                params = glm::vec4(glm::mix(glm::vec3(params), glm::vec3(0.085f, 0.06f, 0.042f), burnt * 0.94f),
                                   burnt > 0.5f ? float((lights & ~(3 << 22)) | (3 << 22)) : params.w);
            }
            sandbox::OneOffPose carPose;
            heavyPose = nullptr;
            if (tt && c->id == tt->carId) {
                // The time car's own model: its doors, wheels, steering wheel, reactor and hover gear are separate parts.
                const float dist = glm::length(pos - viewPos);
                if (tt->drawParts(*c, pos, rot, params, blend, dist, instances, opt.oneOffOpen)) {
                    if (c->crash)
                        bodyDrawn = damageView.drawBody(*c, pos, rot, params, dist < kCarDetailDistance, viewPos, float(sim.time()), instances);
                    auto none = c->wheels; // (drawCar still lights its lamps)
                    for (auto& w : none)
                        w.detached = true;
                    drawCar(c->model, nullptr, pos, rot, params, &none, &none);
                    drawCarSnow(c->model, pos, rot, c->snow, false);
                    continue;
                }
            }
            if (!c->crash && c->dents.empty() && sim.carModels()[size_t(c->model)].oneOff) {
                // A one-off up close: the full car, its doors, hood and trunk on their own hinges.
                sandbox::OneOffPose& pose = carPose;
                pose.doors = c->door;
                pose.use = c->use.empty() ? nullptr : &c->use; // (a walk-in vehicle: its lockers, drawers and doors inside)
                pose.hood = c->controls.hood();
                pose.trunk = c->controls.trunk();
                pose.steer = c->wheels[0].steerAngle;
                const sandbox::CarModelData& cmd = sim.carModels()[size_t(c->model)];
                if (!cmd.parts.empty()) {
                    // A handed-over car's other pieces (NewSetCars.h): windows, needles, pedals, lever, wipers, arms.
                    for (int w = 0; w < 4; ++w)
                        pose.windows[size_t(w)] = c->controls.window(w);
                    const bool live = c->controls.engineRunning();
                    const float kmh = std::abs(vs.forwardSpeed) * 3.6f;
                    pose.needles[0] = std::clamp(kmh / 260.0f, 0.0f, 1.0f); // a dial to 260 km/h (160 mph)
                    pose.needles[1] = live ? std::clamp(vs.rpm / 8000.0f, 0.0f, 1.0f) : 0.0f;
                    pose.pedals[0] = c->driven || c->traffic ? std::clamp(vs.throttle, 0.0f, 1.0f) : 0.0f;
                    pose.pedals[1] = vs.braking ? std::clamp(c->vehicle->brakeInput(), 0.3f, 1.0f) : 0.0f;
                    pose.gear = !live || (!c->driven && !c->traffic) ? 0.0f : vs.gear > 0 ? 1.0f : vs.gear < 0 ? 0.35f : 0.65f;
                    // The wipers run in the rain while the engine does: 45 sweeps a minute, 65 in a downpour, one
                    // now and then in a drizzle.
                    pose.wiper = carWipers[c->id].step(live, wiperRain, wiperDt);
                    // Spoilers rise past ~90 km/h and drop below ~60. Braking hard from speed they stand
                    // right up as an air brake.
                    pose.spoiler = std::clamp((kmh - 60.0f) / 30.0f, 0.0f, 1.0f);
                    if (c->vehicle && kmh > 80.0f && c->vehicle->state().braking)
                        pose.spoiler = 1.0f;
                    // Pop-up headlamps stand up with the headlights.
                    pose.popup = c->headlights ? 1.0f : 0.0f;
                    // Each wheel's rise above its resting height in the body's frame: the arms follow it.
                    const glm::quat inv = glm::conjugate(rot);
                    for (int w = 0; w < 4; ++w) {
                        const glm::vec3 wp = glm::mix(c->previousWheels[size_t(w)].position, c->wheels[size_t(w)].position, blend);
                        const float restY = w < 2 || cmd.rearWheelRadius <= 0.0f ? cmd.physics.wheelRadius : cmd.rearWheelRadius;
                        pose.travel[size_t(w)] = (inv * (wp - pos)).y - restY;
                    }
                }
                if (cmd.heavy) {
                    // A heavy truck's job controls (Cars.cpp stepWork) and its turning shafts.
                    pose.work = c->work;
                    pose.engineTurn = c->engineTurn;
                    pose.driveTurn = c->driveTurn;
                    pose.wheelTurn = c->wheelTurn;
                    heavyPose = &carPose;
                }
                if (opt.oneOffOpen) {
                    pose.doors = {1.0f, 1.0f, 1.0f, 1.0f};
                    pose.hood = pose.trunk = 1.0f;
                }
                if (opt.openDoors >= 0.0f && c->keep)
                    pose.doors = {opt.openDoors, opt.openDoors, opt.openDoors, opt.openDoors};
                const float pieceDist = cmd.heavy ? std::max(0.0f, glm::length(pos - viewPos) - std::max(0.0f, cmd.halfExtents.z - 2.5f))
                                                  : glm::length(pos - viewPos);
                bodyDrawn = oneOffDetail.draw(c->model, sim.carModels()[size_t(c->model)], pieceDist, pos, glm::mat3_cast(rot), params, pose,
                                              (carMeshes[size_t(c->model)].body ? carMeshes[size_t(c->model)].body
                                                                                 : carMeshes[size_t(c->model)].bodyFar).get(),
                                              instances);
                heavyPiecesDrawn = bodyDrawn;
                if (bodyDrawn) {
                    drawCar(c->model, nullptr, pos, rot, params, &c->wheels, &c->previousWheels);
                    drawCarSnow(c->model, pos, rot, c->snow, c->slot != 0 && !c->traffic && !c->driven && glm::length(vs.velocity) < 0.3f);
                    continue;
                }
            }
            if (c->crash || c->anyDoorOpen()) {
                const float dist = glm::length(pos - viewPos);
                bodyDrawn = damageView.drawBody(*c, pos, rot, params, dist < kCarDetailDistance, viewPos, float(sim.time()), instances);
                drawCar(c->model, nullptr, pos, rot, params, &c->wheels, &c->previousWheels);
                drawCarSnow(c->model, pos, rot, c->snow, false);
                continue;
            }
            if (!c->dents.empty()) {
                DentedMesh& dm = dentedMeshes[c->id];
                dm.seen = true;
                if (dm.version != c->damageVersion || !dm.mesh) {
                    const redline::MeshData& original = sim.carModels()[size_t(c->model)].body;
                    sandbox::applyDents(original, c->dents, dm.data);
                    if (!dm.mesh)
                        dm.mesh = std::make_unique<redline::Mesh>(dm.data, redline::MeshUsage::Dynamic);
                    else
                        dm.mesh->updateVertices(dm.data.vertices, dm.data.bounds);
                    dm.version = c->damageVersion;
                }
                if (glm::length(pos - viewPos) < kCarDetailDistance)
                    body = dm.mesh.get();
            }
            if (tt && c->id == tt->carId && tt->hover.fold() > 0.0f) {
                const auto now4 = tt->hover.foldWheels(c->wheels, c->current.rotation);
                const auto last4 = tt->hover.foldWheels(c->previousWheels, c->previous.rotation);
                drawCar(c->model, body, pos, rot, params, &now4, &last4);
            } else
            drawCar(c->model, body, pos, rot, params, &c->wheels, &c->previousWheels);
            drawCarSnow(c->model, pos, rot, c->snow, c->slot != 0 && !c->traffic && !c->driven && glm::length(vs.velocity) < 0.3f);
        }
        for (auto it = dentedMeshes.begin(); it != dentedMeshes.end();)
            it = it->second.seen ? std::next(it) : dentedMeshes.erase(it);
        // REDLINE_CAR_STATS=1: what the cars cost this frame (logged once a second): how many were drawn and the
        // triangles they put in the main pass (their shadows aside).
        static const bool carStats = std::getenv("REDLINE_CAR_STATS") != nullptr;
        static int carStatsFrame = 0;
        if (carStats && carStatsFrame++ % 30 == 0) {
            size_t tris = 0, nearBodies = 0;
            for (size_t i = carInstancesFrom; i < instances.size(); ++i)
                if (instances[i].mesh) {
                    tris += instances[i].mesh->triangleCount();
                    nearBodies += instances[i].mesh->triangleCount() > 40000 ? 1 : 0;
                }
            std::printf("car stats: %zu cars, %zu instances, %.2f M triangles, %zu pieces over 40k\n", sim.cars().cars().size(),
                        instances.size() - carInstancesFrom, double(tris) / 1e6, nearBodies);
            if (std::getenv("REDLINE_CAR_STATS")[0] == '2')
                for (size_t i = carInstancesFrom; i < instances.size(); ++i)
                    if (instances[i].mesh && instances[i].mesh->triangleCount() > 40000)
                        std::printf("    %.0f k at %.1f m\n", double(instances[i].mesh->triangleCount()) / 1e3,
                                    double(glm::length(instances[i].position - viewPos)));
        }
        } // draw list: cars
        // Panels, wheels and fuel left in the road; then forget cars no longer drawn.
        {
            redline::profile::Scope debrisScope("draw list: debris");
            debrisWheels.clear();
            for (const CarMeshes& cm : carMeshes)
                debrisWheels.push_back(cm.wheel && cm.wheel->triangleCount() > 0 ? cm.wheel.get() : nullptr);
            damageView.drawDebris(blend, viewPos, sim.cars().cars(), debrisWheels, instances);
        }
        damageView.endFrame();
        // Traffic further out: "ghost" cars moved along their lanes (no physics there).
        for (const auto& a : sim.traffic().agents()) {
            if (a->car)
                continue; // a physics car: drawn above with the rest
            drawKey = &*a;
            const glm::vec3 pos = glm::mix(a->previousPosition, a->position, blend);
            float dy = a->yaw - a->previousYaw;
            while (dy > 3.14159265f) dy -= 6.2831853f;
            while (dy < -3.14159265f) dy += 6.2831853f;
            const glm::quat rot = glm::angleAxis(a->previousYaw + dy * blend, glm::vec3(0, 1, 0));
            const sandbox::CarPaint paint = sandbox::carPaint(sandbox::carCatalogue()[size_t(a->model)], a->paint);
            const int lights = (night ? 1 : 0) | (a->braking ? 2 : 0);
            drawCar(a->model, nullptr, pos, rot, carParams(paint, lights), nullptr, nullptr);
        }
        drawKey = nullptr; // (towed cars, show cars and the rest: no memory)
        drawLap("dl: cars + ghosts");
        // People.
        crowd.hairClock = environment.time;
        crowd.hairWetness = environment.wetness;
        crowd.hairWind = opt.wind ? &opt.windVector : nullptr;
        sim.pedestrians().setViewPoint(viewPos);
        {
            redline::profile::Scope crowdScope("draw list: people");
            crowd.draw(sim.pedestrians(), blend, viewPos, redline::Frustum(view.projection * view.view), instances);
        }
        if (sim.pedestriansEnabled)
            ambientView.draw(sim.pedestrians(), blend, sim.time(), viewPos, redline::Frustum(view.projection * view.view), instances);
        if (!opt.lineup.empty()) {
            crowd.lineupGrips = opt.lineupGrips;
            crowd.drawLineup(sim.pedestrians(), opt.lineup, lineupStart, lineupYaw, lineupSpacing, instances);
        }
        drawLap("dl: people");
        // Traffic lights.
        trafficLights.clear();
        sandbox::trafficLightsNear(*world.world, viewPos, 320.0f, sim.time(), trafficLights);
        for (const sandbox::TrafficLightPlacement& t : trafficLights) {
            // vvslov's mast arm (props/StreetKit), when fetched: its body, then each lens lit or dark.
            if (const sandbox::streetkit::PieceLook arm = sandbox::streetkit::signalAt(*world.world, t.lx, t.lz, t.corner);
                arm.piece >= 0) {
                const float yaw = t.yaw + sandbox::streetkit::kSignalYaw;
                const float c = std::cos(yaw), sn = std::sin(yaw);
                const glm::mat3 rot{glm::vec3(c, 0, -sn), glm::vec3(0, 1, 0), glm::vec3(sn, 0, c)};
                const float distance = glm::length(t.position - viewPos);
                const redline::Mesh* shadow = nullptr;
                if (const redline::Mesh* body = streetKit.mesh(arm, distance, &shadow)) {
                    instances.push_back({body, rot, t.position});
                    // The cross street's name, hanging from the arm.
                    const sandbox::streetkit::PieceLook sign = sandbox::streetkit::mastArmNameSign();
                    if (distance < 90.0f)
                        if (const redline::Mesh* board = streetKit.mesh(sign, distance)) {
                            const glm::vec3 at = t.position + rot * sandbox::streetkit::mastArmNameSignAt(arm.piece);
                            instances.push_back({board, rot, at});
                            if (const redline::Mesh* name = streetKit.nameFace(
                                    sign.piece, 0, sandbox::streetkit::crossStreetName(*world.world, t.lx, t.lz, t.corner)))
                                instances.push_back({name, rot, at});
                        }
                    using sandbox::streetkit::SignalLens;
                    const SignalLens showing = t.signal == sandbox::Signal::Red      ? SignalLens::LensRed
                                             : t.signal == sandbox::Signal::Yellow   ? SignalLens::LensAmber
                                             : t.signal == sandbox::Signal::Green    ? SignalLens::LensGreen
                                                                                     : SignalLens::kSignalLensCount;
                    const bool powered = t.signal != sandbox::Signal::None;
                    if (distance < 140.0f)
                        for (int k = 0; k < SignalLens::kSignalLensCount; ++k) {
                            // Walk with the green this way, don't walk otherwise; all dark without power.
                            const bool lit = powered && (k == int(showing) || (k == SignalLens::LensWalk && showing == SignalLens::LensGreen) ||
                                                         (k == SignalLens::LensDontWalk && showing != SignalLens::LensGreen));
                            if (const redline::Mesh* lens = streetKit.lens(arm, SignalLens(k), lit))
                                instances.push_back({lens, rot, t.position});
                        }
                    else if (powered)
                        if (const redline::Mesh* lens = streetKit.lens(arm, showing, true))
                            instances.push_back({lens, rot, t.position});
                    if (powered && night && distance < 240.0f) {
                        redline::LocalLight glow;
                        glow.position = t.position + rot * sandbox::streetkit::signalGlowPoint(arm.piece, showing);
                        glow.direction = glm::normalize(rot * glm::vec3(0.0f, -0.5f, 1.0f));
                        glow.cosOuter = -0.3f;
                        glow.cosInner = 0.4f;
                        glow.radius = 14.0f;
                        glow.color = sandbox::trafficLightGlowColour(t.signal);
                        renderer.localLights.push_back(glow);
                    }
                    continue;
                }
            }
            const float c = std::cos(t.yaw), sn = std::sin(t.yaw);
            const glm::mat3 rot{glm::vec3(c, 0, -sn), glm::vec3(0, 1, 0), glm::vec3(sn, 0, c)};
            instances.push_back({trafficLightPole.get(), rot, t.position});
            if (t.signal == sandbox::Signal::None)
                continue; // no power: the lamps are dark
            const int lamp = t.signal == sandbox::Signal::Red ? 0 : t.signal == sandbox::Signal::Yellow ? 1 : 2;
            instances.push_back({trafficLightLamps[lamp].get(), rot, t.position});
            if (night && glm::length(t.position - viewPos) < 240.0f) {
                // The signal's colour on the wet road and the cars waiting at it.
                redline::LocalLight glow;
                glow.position = t.position + rot * trafficGlowPoint;
                glow.direction = glm::normalize(rot * glm::vec3(0.0f, -0.5f, -1.0f));
                glow.cosOuter = -0.3f;
                glow.cosInner = 0.4f;
                glow.radius = 14.0f;
                glow.color = sandbox::trafficLightGlowColour(t.signal);
                renderer.localLights.push_back(glow);
            }
        }
        drawLap("dl: traffic lights");
        // Weapons, bullet holes, sparks, spent cases, range dummies.
        {
            redline::profile::Scope combatScope("draw list: combat");
            combatView.draw(sim, blend, viewPos, viewFwd, instances);
        }
        // Tracks in the snow (winter S3): tyre ribbons, footprints, animal tracks.
        {
            redline::profile::Scope tracksScope("draw list: snow tracks");
            snowTrackView.draw(sim.snowTracks(), sandbox::surfaces().snowTracks, viewPos, instances);
        }
        // Ice on the lake, the harbours and the river (winter S5).
        {
            redline::profile::Scope iceScope("draw list: lake ice");
            lakeIceView.draw(sim.lakeIce(), viewPos, instances);
            lakeIceView.drawFloes(sim.lakeIce(), viewPos, float(sim.time()), instances);
            lakeIceView.drawCamps(sim.lakeIce().camps(), viewPos, instances);
            lakeIceView.drawCamps(sim.iceSigns(), viewPos, instances);
        }
        // Breath and exhaust in the cold (winter S6): everyone near breathes out a
        // puff that goes white where the air is cold enough; running engines steam.
        {
            redline::profile::Scope breathScope("draw list: breath");
            if (!breathPuffMesh) {
                redline::MeshBuilder mb;
                mb.ellipsoid({0.0f, 0.0f, 0.0f}, {0.5f, 0.45f, 0.5f}, {0.86f, 0.88f, 0.9f}, redline::Material::Plain, 10, 6);
                breathPuffMesh = std::make_unique<redline::Mesh>(mb.data(), redline::MeshUsage::Static);
            }
            const sandbox::weather::WeatherHere here = sim.weather().at(viewPos);
            sandbox::weather::OutsideAir air;
            air.temperature = here.temperature;
            air.humidity = sandbox::weather::outsideHumidity(here);
            air.wind = here.wind;
            breath.begin();
            // Indoors the air is warm: no breath shows there, in any building (the towers' floors,
            // the places' rooms, the generated interiors, the shops: the rooms the renderer lights
            // as indoors, from the last frame, plus the game's own indoor test).
            auto indoorAir = [&](const glm::vec3& p) {
                if (sim.indoorsAt && sim.indoorsAt(p))
                    return true;
                for (const redline::IndoorVolume& v : renderer.indoorVolumes)
                    if (p.x > v.box.min.x && p.x < v.box.max.x && p.y > v.box.min.y && p.y < v.box.max.y && p.z > v.box.min.z &&
                        p.z < v.box.max.z)
                        return true;
                return false;
            };
            if (sandbox::weather::BreathSystem::breathShows(air) > 0.004f || air.temperature < 8.0f) {
                using redline::physics::Head;
                const sandbox::Player& pl = sim.player();
                if (!sim.playerCar() && pl.state() != sandbox::Player::State::Hidden && !pl.stayDown) {
                    const redline::physics::BoneTransform head = sim.playerBones()[Head].at(blend);
                    const glm::vec3 vel = pl.velocity();
                    float effort = std::clamp((glm::length(glm::vec2(vel.x, vel.z)) - 2.0f) / 4.5f, 0.0f, 1.0f);
                    effort = std::max(effort, std::clamp(1.0f - sim.body().stamina() / 60.0f, 0.0f, 1.0f) * 0.8f);
                    const float phase = playerFaceRig.valid() ? playerFace.breath : -1.0f;
                    if (!indoorAir(head.position))
                        breath.person(1, head.position + head.rotation * glm::vec3(0.0f, 0.1f, 0.09f),
                                  head.rotation * glm::vec3(0.0f, 0.0f, 1.0f), vel, effort, phase);
                }
                for (const auto& pp : sim.pedestrians().people()) {
                    const sandbox::Pedestrian& p = *pp;
                    if (p.hidden || p.wounds.dead || glm::length(p.position - viewPos) > 40.0f)
                        continue;
                    const redline::physics::BoneTransform head = p.drawBones()[Head];
                    if (indoorAir(head.position))
                        continue;
                    const glm::vec3 v(p.velocity.x, 0.0f, p.velocity.y);
                    float effort = std::clamp((glm::length(p.velocity) - 1.8f) / 3.5f, 0.0f, 1.0f);
                    if (p.state == sandbox::Pedestrian::State::Fleeing)
                        effort = std::max(effort, 0.5f + 0.5f * p.fear);
                    effort = std::max(effort, p.injury * 0.7f);
                    breath.person(100 + p.id, head.position + head.rotation * glm::vec3(0.0f, 0.1f, 0.09f),
                                  head.rotation * glm::vec3(0.0f, 0.0f, 1.0f), v, effort);
                }
                const auto& models = sim.carModels();
                for (const auto& cp : sim.cars().cars()) {
                    const sandbox::Car& c = *cp;
                    if (!c.vehicle || c.damage > 0.95f || size_t(c.model) >= models.size())
                        continue;
                    const sandbox::CarModelData& m = models[size_t(c.model)];
                    const bool running = c.driven || c.id == sim.cars().playerCarId;
                    if (!running || m.exhausts.empty() || glm::length(c.current.position - viewPos) > 70.0f)
                        continue;
                    const redline::physics::VehicleState& st = c.vehicle->state();
                    const glm::quat rot = glm::slerp(c.previous.rotation, c.current.rotation, blend);
                    const glm::vec3 at = glm::mix(c.previous.position, c.current.position, blend);
                    // Exhaust flow: the engine's swept volume (~100 Nm a litre) at its revs,
                    // as much as the throttle lets in, swollen by the heat.
                    const float litres = std::clamp(m.physics.engineTorque / 100.0f, 1.0f, 7.0f);
                    const float rpm = std::max(st.rpm, m.physics.idleRpm);
                    const float tempC = 70.0f + 130.0f * st.throttle;
                    const float flow = litres * rpm / 120.0f * (0.22f + 0.68f * st.throttle) * (tempC + 273.0f) / 288.0f /
                                       float(m.exhausts.size());
                    if (indoorAir(at + glm::vec3(0.0f, 0.6f, 0.0f)))
                        continue; // a garage: warm, still air
                    for (size_t k = 0; k < m.exhausts.size(); ++k)
                        breath.exhaust(uint32_t(0x40000000u + c.id * 4u + uint32_t(k)), at + rot * m.exhausts[k],
                                       rot * glm::vec3(0.0f, -0.1f, -1.0f), st.velocity, flow, tempC);
                }
            }
            breath.step(frontEnd.pausesGame() ? 0.0f : dt, air);
            if (static const bool breathLog = std::getenv("REDLINE_BREATH_LOG") != nullptr; breathLog) {
                static float breathLogT = 0.0f;
                breathLogT += dt;
                if (breathLogT > 1.0f) {
                    breathLogT = 0.0f;
                    std::fprintf(stderr, "[breath] air %.1f C rh %.2f shows %.4f puffs %zu thickest %.3f dt %.3f\n", air.temperature,
                                 air.humidity, sandbox::weather::BreathSystem::breathShows(air), breath.puffs(),
                                 breath.thickest(), dt);
                    const sandbox::Player& pl = sim.player();
                    const redline::physics::BoneTransform head = sim.playerBones()[redline::physics::Head].at(blend);
                    const glm::vec3 f = head.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
                    std::fprintf(stderr, "[breath] head %.2f %.2f %.2f fwd %+.2f %+.2f %+.2f yaw %.2f wind %+.1f %+.1f vy %.2f\n",
                                 head.position.x, head.position.y, head.position.z, f.x, f.y, f.z, pl.yaw(), air.wind.x, air.wind.z,
                                 pl.velocity().y);
                    breath.logNear(head.position, 1.5f);
                }
            }
            breath.draw(breathPuffMesh.get(), viewPos, instances);
        }
        // Blood: drops in flight, splats, pools, stumps and bone.
        {
            redline::profile::Scope goreScope("draw list: gore");
            goreView.draw(sim, blend, viewPos, viewFwd, instances);
        }
        // Smoke spreads out under a roof instead of rising through it (the dev showroom's hall).
        {
            std::vector<redline::Bounds> roofs;
            if (vehicleShowroom.isOpen()) {
                redline::Bounds hall;
                hall.include(vehicleShowroom.origin());
                hall.include(vehicleShowroom.origin() + vehicleShowroom.layout().size);
                roofs.push_back(hall);
            }
            sandbox::fx::setSmokeCeilings(roofs);
        }
        // Breakable buildings: what stands, what's falling, the rubble and the dust.
        {
            redline::profile::Scope destructionScope("draw list: destruction");
            destructionView.draw(sim.destruction(), blend, viewPos, instances, float(sim.time()), &renderer.localLights);
        }
        {
            redline::profile::Scope fuelScope("draw list: gas stations");
            fuelView.draw(sim, viewPos, float(sim.time()), instances, &renderer.localLights);
            schoolsView.draw(sim.world(), viewPos, instances);
            nuclearView.draw(sim, viewPos, float(sim.time()), paused ? 0.0f : dt, instances, &renderer.localLights);
        }
        {
            redline::profile::Scope constructionScope("draw list: construction");
            constructionView.draw(sim.construction(), sim.world(), viewPos, instances, &renderer.localLights, night);
        }
        {
            redline::profile::Scope heroScope("draw list: hero collapses");
            heroView.draw(sim.heroes(), viewPos, instances);
            spansView.draw(sim.spans(), viewPos, instances);
            skyscraperView.draw(sim.skyscrapers(), viewPos, instances);
        }
        if (doorLeafMeshes.size() > 3000) // wandered far: rebuild what's near (before any is drawn this frame)
            doorLeafMeshes.clear();
        drawLap("dl: combat, snow, ice, gore, destruction");
        // The places: furniture, doors, glass, for-sale signs.
        placesView->draw(*places, viewPos, instances);
        {
            redline::profile::Scope furnitureScope("draw list: furniture");
            furnitureStream.update(renderer, furnitureRoom && frame < 3);
            placesView->drawPieces(*places, furnitureStream, viewPos, instances);
            placesView->lightPieces(*places, furnitureStream, viewPos, renderer.localLights);
            bool furnished = true;
            if (opt.furnitureBench && furnitureRoom && frame >= kShootStart) {
                furnished = furnitureBench.shown(frame - kShootStart, renderer.stats().gpuFrameMs, renderer.stats().triangles);
                if (furnitureBench.done(frame - kShootStart)) {
                    furnitureBench.report(*furnitureRoom, furnitureStream);
                    window.close();
                }
            }
            if (furnitureRoom)
                furnitureRoom->draw(furnitureStream, opt.furnitureOpen, viewPos, instances, furnished);
        }
        lootView.draw(loot, viewPos, instances);
        for (size_t i = 0; i < towers.size(); ++i)
            towerViews[i]->draw(*towers[i], viewPos, instances, &renderer.localLights,
                                std::clamp(dayCycle ? lightNow.nightLights : environment.nightLights, 0.0f, 1.0f)); // the day cycle's own dusk
        collectionView.draw(*world.world, story, viewPos, instances);
        // Rooms and portals: inside one of the generated buildings, only the rooms seen
        // through its doors, stair wells and windows are drawn (and the street only where a
        // window shows it: the walls go into the occlusion buffer below).
        if (interiorSys && opt.interior >= 0 && frame == 7) {
            int holding = 0;
            for (const auto& v : renderer.indoorVolumes)
                holding += glm::all(glm::greaterThanEqual(viewPos, v.box.min)) && glm::all(glm::lessThanEqual(viewPos, v.box.max)) ? 1 : 0;
            std::printf("[redline] Indoor volumes: %zu, %d round the camera; player in %s floor %d\n", renderer.indoorVolumes.size(), holding,
                        interiorSys->inside() ? "a building" : "nothing", interiorSys->floor());
            const auto& pv = interiorSys->view();
            std::vector<redline::OccluderBox> walls;
            interiorSys->viewOccluders(view.position, 64, walls);
            std::printf("[redline] Portals: %s, %d rooms seen (%d portals tested), outside %s, %zu wall occluders\n",
                        interiorSys->viewInside() ? "camera inside" : "camera not in a room", pv.roomsSeen, pv.portalsTested,
                        pv.outside ? "visible" : "hidden", walls.size());
            if (std::getenv("REDLINE_OCCLUDER_LOG"))
                for (const auto& b : walls)
                    std::printf("[redline]   wall occluder %.2f %.2f %.2f .. %.2f %.2f %.2f%s\n", double(b.min.x), double(b.min.y), double(b.min.z),
                                double(b.max.x), double(b.max.y), double(b.max.z), b.farSide ? " (far side)" : "");
        }
        if (interiorSys)
            for (const sandbox::interiors::DoorLeaf& leaf : interiorSys->doors()) {
                const glm::vec3 d = leaf.hinge - viewPos;
                if (glm::dot(d, d) > 55.0f * 55.0f || unseen(leaf.centre()))
                    continue;
                const uint64_t key = leaf.look ^ (uint64_t(leaf.width * 1000.0f) << 40) ^ (uint64_t(leaf.height * 1000.0f) << 52) ^
                                     (uint64_t(leaf.kind) << 36) ^ (leaf.outer ? 1ull << 35 : 0ull);
                auto it = doorLeafMeshes.find(key);
                if (it == doorLeafMeshes.end())
                    it = doorLeafMeshes.emplace(key, std::make_unique<redline::Mesh>(sandbox::interiors::doorLeafMesh(leaf))).first;
                instances.push_back({it->second.get(), leaf.rotation(), leaf.hinge});
            }
        if (lean && leanFrame)
            for (const auto& pose : lean->poses())
                if (glm::length(pose.pivot - viewPos) < 120.0f) {
                    instances.push_back({leanFrame.get(), pose.basis, pose.pivot});
                    instances.push_back({leanGlass.get(), pose.basis, pose.pivot, glm::vec4(0.0f, 0.0f, 0.0f, 32.0f)});
                }
        if (interiorSys) {
            // The lifts: their cars riding the shafts, car and landing doors sliding.
            std::vector<sandbox::interiors::LiftPart> liftParts;
            interiorSys->lifts().parts(viewPos, 45.0f, liftParts);
            for (const auto& part : liftParts) {
                auto it = liftMeshes.find(part.key);
                if (it == liftMeshes.end())
                    it = liftMeshes.emplace(part.key, std::make_unique<redline::Mesh>(sandbox::interiors::liftPartMesh(part))).first;
                instances.push_back({it->second.get(), part.basis, part.position});
            }
        }
        // Beds someone's asleep in: their covers are drawn below, so the bed's own throw and quilt are left out.
        std::vector<glm::vec3> sleptIn;
        if (occupants)
            for (const auto& d : occupants->duvets())
                sleptIn.push_back(d.bed);
        if (interiorSys && placesView)
            for (size_t i = 0; i < interiorSys->furniture().size(); ++i) {
                const sandbox::Fitting& f = interiorSys->furniture()[i];
                const glm::vec3 d = f.position - viewPos;
                if (glm::dot(d, d) > 32.0f * 32.0f || unseen(f.position))
                    continue;
                const glm::mat3& basis = interiorSys->furnitureBasis()[i];
                sandbox::furniture::Placed hand;
                if (sandbox::furniture::placeStock(furnitureStream.pieces(), f.model, f.position, basis, hand)) {
                    // A hand-built piece (interiors/HandBuilt.h): its detail level by distance, streamed in.
                    hand.open = interiorSys->pieceOpen(i, furnitureStream.pieces()[size_t(hand.piece)].rest);
                    hand.satOn = true;
                    for (const glm::vec3& b : sleptIn)
                        hand.hideCloth = hand.hideCloth || (std::abs(b.y - f.position.y) < 1.5f && glm::length(glm::vec2(b.x - f.position.x, b.z - f.position.z)) < 0.6f);
                    const bool drew = furnitureStream.draw(hand, viewPos, instances);
                    if (static const bool handLog = std::getenv("REDLINE_HANDBUILT_LOG") != nullptr; handLog && glm::dot(d, d) < 36.0f)
                        std::printf("[hand-built] %s at %.2f %.2f %.2f up %.2f %.2f %.2f: %s\n", furnitureStream.pieces()[size_t(hand.piece)].id.c_str(),
                                    double(hand.position.x), double(hand.position.y), double(hand.position.z), double(basis[1].x), double(basis[1].y),
                                    double(basis[1].z), drew ? "drawn" : "not ready");
                    if (glm::dot(d, d) < 25.0f * 25.0f)
                        sandbox::furniture::addLamps(furnitureStream.pieces()[size_t(hand.piece)], hand, renderer.localLights);
                    if (glm::dot(d, d) < 15.0f * 15.0f)
                        sandbox::furniture::addContactShade(furnitureStream.pieces()[size_t(hand.piece)], hand, interiorShade);
                    continue;
                }
                if (const redline::Mesh* m = placesView->furnitureMesh(int(f.model)))
                    instances.push_back({m, basis, f.position}); // knocked-over pieces lie as they fell
            }
        if (interiorSys)
            for (const auto& f : interiorSys->fixtures()) {
                const glm::vec3 d = f.position - viewPos;
                if (glm::dot(d, d) > 32.0f * 32.0f || unseen(f.position + glm::vec3(0.0f, 0.3f, 0.0f)))
                    continue;
                const redline::Mesh* off = interiorKitMeshesOff[size_t(f.kit)].get();
                const bool lightsOut = off && interiorSys->lightsOut(f.position - glm::vec3(0.0f, 0.3f, 0.0f));
                instances.push_back({lightsOut ? off : interiorKitMeshes[size_t(f.kit)].get(), f.basis, f.position});
            }
        if (interiorSys)
            for (const auto& pr : interiorSys->props()) {
                // Small things: only near, and on floors you could see into.
                const glm::vec3 d = pr.position - viewPos;
                if (d.x * d.x + d.z * d.z > 18.0f * 18.0f || std::abs(d.y) > 7.0f || unseen(pr.position + glm::vec3(0.0f, 0.05f, 0.0f)))
                    continue;
                // Lamps come on at dusk, and go out round anyone asleep.
                const redline::Mesh* off = clutterKitMeshesOff[size_t(pr.prop)].get();
                const bool lightsOut = off && (environment.nightLights < 0.05f || interiorSys->lightsOut(pr.position + glm::vec3(0.0f, 0.05f, 0.0f)));
                instances.push_back({lightsOut ? off : clutterKitMeshes[size_t(pr.prop)].get(), pr.basis, pr.position});
            }
        // The covers pulled up over people asleep in their beds.
        if (occupants && !duvetMeshes.empty())
            for (const auto& d : occupants->duvets())
                if (glm::length(d.position - viewPos) < 30.0f && !unseen(d.position))
                    instances.push_back({duvetMeshes[size_t(d.style * sandbox::interiors::Occupants::kDuvetShapes + d.shape)].get(), d.basis, d.position});
        if (collection)
            collectionView.drawBackLots(*world.world, *collection, sim, story, sim.player().feet(), instances);
        // Street-food cart, storefronts, the back-alley door.
        bodyView.draw(*bodyShops, viewPos, instances);
        // Light bars, fires, hoses, stretchers, officers' guns.
        // (With the day cycle running, `environment` keeps the preset it started from: the hour's real dark is
        // lightNow's. Read from `environment`, a blast at 23:00 in a day-cycle game counted as broad day and its
        // light was cut to the daytime share: 12-31 PC check.)
        const float nightNow = std::clamp(dayCycle ? lightNow.nightLights : environment.nightLights, 0.0f, 1.0f);
        serviceView.darkness = nightNow;
        serviceView.policeLightStrength = opt.policeLights;
        serviceView.draw(sim, blend, viewPos, float(sim.time()), instances, &renderer.localLights);
        // Explosions: flash, spark star, fireball and mushroom, burning debris, smoke, scorch marks.
        explosionFx.wind = opt.wind ? opt.windVector : sim.weather().at(viewPos).wind;
        explosionFx.step(float(sim.time()));
        explosionFx.darkness = nightNow;
        explosionFx.draw(viewPos, float(sim.time()), instances, &renderer.localLights);
        if (opt.smokeTest) {
            // Still smoke volumes across the view at the spot (left to right along +z): a fire's black
            // column (three segments), a blast's grey-brown cloud, a burning fireball.
            const glm::vec3 c(opt.smokeTest->x, 0.0f, opt.smokeTest->y);
            for (int k = 0; k < 3; ++k) {
                redline::SmokeVolume v;
                v.centre = c + glm::vec3(0.0f, 3.0f + 4.2f * float(k), -6.0f + 0.6f * float(k));
                v.radius = 1.6f + 0.7f * float(k);
                v.stretch = 1.6f;
                v.albedo = glm::vec3(0.035f, 0.033f, 0.031f);
                v.density = 1.6f - 0.35f * float(k);
                v.seed = 1.0f + float(k);
                v.glow = k == 0 ? 0.6f : 0.0f;
                renderer.smokeVolumes.push_back(v);
            }
            redline::SmokeVolume cloud;
            cloud.centre = c + glm::vec3(0.0f, 5.0f, 0.5f);
            cloud.radius = 4.5f;
            cloud.albedo = glm::vec3(0.16f, 0.14f, 0.12f);
            cloud.density = 1.0f;
            cloud.seed = 7.0f;
            renderer.smokeVolumes.push_back(cloud);
            redline::SmokeVolume fireball;
            fireball.centre = c + glm::vec3(0.0f, 2.6f, 6.5f);
            fireball.radius = 2.6f;
            fireball.albedo = glm::vec3(0.06f, 0.05f, 0.045f);
            fireball.density = 2.0f;
            fireball.heat = 1.0f;
            fireball.seed = 11.0f;
            renderer.smokeVolumes.push_back(fireball);
        }
        if (opt.puffTest) {
            // One row of still puffs across the view at the spot, each kind once (left to right along +z):
            // dense black, thin brown, a fireball's, wall dust; one big brown puff above them.
            const glm::vec3 c(opt.puffTest->x, 2.5f, opt.puffTest->y);
            const float t = 0.0f; // (no turn)
            sandbox::fx::pushSmokePuff(sandbox::fx::smokePuffCard(0), c + glm::vec3(0, 0, -5.4f), 1.5f, 0.9f, t, 0.0f, viewPos, instances);
            sandbox::fx::pushSmokePuff(sandbox::fx::smokePuffCard(2), c + glm::vec3(0, 0, -1.8f), 1.5f, 0.35f, t, 0.0f, viewPos, instances);
            sandbox::fx::pushSmokePuff(sandbox::fx::smokePuffCard(2), c + glm::vec3(0, 0, 1.8f), 1.5f, 1.0f, t, 4.9f, viewPos, instances);
            sandbox::fx::pushSmokePuff(sandbox::fx::smokePuffCardTinted(glm::vec3(0.62f, 0.5f, 0.45f)), c + glm::vec3(0, 0, 5.4f), 1.5f, 0.9f, t, 0.0f,
                                       viewPos, instances);
            sandbox::fx::pushSmokePuff(sandbox::fx::smokePuffCard(2), c + glm::vec3(0, 4.5f, 0), 3.5f, 0.8f, t, 0.0f, viewPos, instances);
        }
        mainHud.blastFlash = explosionFx.screenFlash(viewPos, float(sim.time()));
        periodTraffic.draw(*world.world, viewPos, double(sim.time()) + double(blend) * double(sandbox::Simulation::kStep),
                           environment.nightLights > 0.5f, instances);
        periodHarbour.draw(viewPos, double(sim.time()), instances);
        if (tt)
            tt->draw(sim, viewPos, instances, renderer.localLights);
        // Garbage carts, no-parking signs, tickets, sweeper brooms; cars riding on tow trucks.
        cityView.draw(sim, blend, viewPos, float(sim.time()), instances);
        heavyLoadView.draw(sim.cars(), viewPos, float(sim.time()), instances);
        sceneView.draw(sim, viewPos, float(sim.time()), instances);
        sceneView.drawMemorials(sim, viewPos, float(sim.time()), instances, &renderer.localLights);
        // Dice on the kerb, the money down, the stoops.
        diceView.draw(sim, blend, viewPos, instances);
        poolView.draw(barPool, paused ? 0.0f : dt, instances);
        dartsView.draw(barDarts, instances);
        shuffleView.draw(barShuffle, instances);
        barDiceView.draw(barDice, instances);
        cornholeView.draw(barCornhole, float(sim.time()), instances);
        chessView.draw(parkChess, instances);
        golfView.draw(golfRound, instances);
        cageView.draw(battingCage, instances);
        kartView.draw(raceway, instances);
        skateView.draw(skate, instances);
        // A snatched handbag, a dropped wallet.
        encounterView.draw(sim, viewPos, instances);
        for (const auto& t : cityView.towedCars(sim, blend)) {
            const sandbox::CarPaint paint = sandbox::carPaint(sandbox::carCatalogue()[size_t(t.model)], t.paint);
            drawCar(t.model, nullptr, t.position, t.rotation, carParams(paint, 0), nullptr, nullptr);
        }
        // Animals, birds, and their tracks. Coats follow the calendar: the winter coat
        // grows in through the fall, is full from about November to March, and sheds in spring.
        animalMeshes.winter = std::clamp(
            0.5f + 0.8f * std::cos((sim.weather().dayOfYear() - 20.0f) * (6.2831853f / 365.0f)), 0.0f, 1.0f);
        animalMeshes.draw(sim.wildlife(), blend, viewPos, redline::Frustum(view.projection * view.view), instances);
        animalMeshes.drawTracks(sim.wildlife(), *world.world, flying ? viewPos : sim.player().feet(),
                                sim.hunting().senseOn(), instances);
        // Substation yards (sparks, burning transformers), dumpsters, security cameras.
        powerView.draw(sim, viewPos, float(sim.time()), instances);
        stealthView.draw(sim, viewPos, float(sim.time()), instances);
        fightView.draw(sim, blend, viewPos, instances);
        drawLap("dl: places, services, city, animals");
        // Districts with the power out: their windows, signs and street lamps go dark.
        {
            std::vector<sandbox::power::BlackoutZone> zones;
            sim.grid().blackoutZones({viewPos.x, viewPos.z}, redline::Renderer::kMaxBlackouts, zones);
            renderer.blackouts.clear();
            for (const auto& z : zones)
                renderer.blackouts.push_back({z.min, z.max, z.level});
        }


        renderer.indoorVolumes.clear();
        placesView->shadePieces(*places, furnitureStream, viewPos, renderer.groundOccluders);
        renderer.groundOccluders.insert(renderer.groundOccluders.end(), interiorShade.begin(), interiorShade.end());
        interiorShade.clear();
        if (furnitureRoom)
            furnitureRoom->light(furnitureStream, renderer);
        // The vehicle showroom (dev): closed again once the player is anywhere else (teleported out), else its hall,
        // lamps and room light.
        if (vehicleShowroom.isOpen() && !vehicleShowroom.contains(sim.player().focus()))
            vehicleShowroom.close(sim);
        vehicleShowroom.update(sim, sim.player().focus()); // the rows near the player, a couple of cars a frame
        vehicleShowroom.draw(viewPos, instances, renderer.localLights, renderer.indoorVolumes);
        {
            // Every room near the camera (the towers' floors and lift cars, the places' rooms, the
            // generated interiors), nearest first, into the renderer's slots (a couple are kept for
            // the shops along the street): the room you stand in always gets one, whatever stands
            // next door. (Before, each kind had its own share and the lobby could lose its slot.)
            std::vector<std::pair<float, redline::IndoorVolume>> near;
            auto distTo = [&](const redline::Bounds& b) { return glm::length(glm::clamp(viewPos, b.min, b.max) - viewPos); };
            std::vector<redline::Bounds> placeRooms;
            std::vector<glm::vec3> roomLights; // the towers' rooms bring their own light (a dim museum, a bright hall)
            for (const auto& t : towers)
                t->litRooms(viewPos, 45.0f, placeRooms, &roomLights); // Sentinel Tower's floors (lit day and night)
            places->litRooms(viewPos, 70.0f, placeRooms);
            for (size_t k = 0; k < placeRooms.size(); ++k) {
                redline::Bounds room = placeRooms[k];
                if (k < roomLights.size()) { // a tower room: take in its floor and ceiling, which lie on the box's faces
                    room.min.y -= 0.1f;
                    room.max.y += 0.1f;
                }
                const glm::vec3 c = (room.min + room.max) * 0.5f;
                const float power = std::max(sim.grid().power({c.x, c.z}), 0.04f); // a blackout: dim
                // (A lift car you're in sits inside the floor's box, at the same distance: it was
                // listed first and the sort keeps it first.)
                near.push_back({distTo(room), {room, (k < roomLights.size() ? roomLights[k] : glm::vec3(1.0f, 0.9f, 0.76f)) * power}});
            }
            if (interiorSys) {
                // The generated interior you're in: each room in its building's light colour,
                // and the lamps of the fittings round you as real lights.
                std::vector<sandbox::interiors::InteriorSystem::LitRoom> rooms;
                interiorSys->roomLighting(viewPos, 40.0f, std::clamp(environment.nightLights, 0.0f, 1.0f), rooms,
                                          renderer.localLights);
                for (const auto& r : rooms) {
                    const glm::vec3 c = (r.box.min + r.box.max) * 0.5f;
                    const float power = std::max(sim.grid().power({c.x, c.z}), 0.04f); // a blackout: dim
                    near.push_back({distTo(r.box), {r.box, r.light * power}});
                }
            }
            std::stable_sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            for (const auto& e : near)
                if (renderer.indoorVolumes.size() < redline::Renderer::kMaxIndoorVolumes - 2)
                    renderer.indoorVolumes.push_back(e.second);
        }
        {
            const sandbox::World& w = *world.world;
            const float reach = 260.0f, pitch = w.pitch();
            const int bx0 = int(std::floor((viewPos.x - reach - w.origin().x) / pitch));
            const int bx1 = int(std::floor((viewPos.x + reach - w.origin().x) / pitch));
            const int bz0 = int(std::floor((viewPos.z - reach - w.origin().y) / pitch));
            const int bz1 = int(std::floor((viewPos.z + reach - w.origin().y) / pitch));
            const int maxBlock = w.settings().chunksPerSide * w.settings().blocksPerChunk - 1;
            const bool knockedAny = sandbox::anyStreetPropsKnocked();
            for (int bz = std::max(bz0, 0); bz <= std::min(bz1, maxBlock); ++bz)
                for (int bx = std::max(bx0, 0); bx <= std::min(bx1, maxBlock); ++bx) {
                    auto it = streetPropCache.find({bx, bz});
                    if (it == streetPropCache.end()) {
                        BlockExtras extras;
                        sandbox::streetPropsForBlock(w, bx, bz, extras.props);
                        sandbox::parkedCarsForBlock(w, bx, bz, extras.parked);
                        if (sandbox::streetkit::polesReady()) // (the close-up chunks leave them out: PowerLines.h)
                            sandbox::polesForBlock(w, bx, bz, extras.poles);
                        {
                            redline::MeshData decals;
                            sandbox::decalsForBlock(w, bx, bz, decals);
                            if (!decals.indices.empty())
                                extras.decals = std::make_unique<redline::Mesh>(decals);
                            extras.centre = {w.origin().x + (float(bx) + 0.5f) * pitch, 0.0f, w.origin().y + (float(bz) + 0.5f) * pitch};
                        }
                        const float k = w.settings().kerbHeight;
                        for (const sandbox::Lot& lot : w.planBlock(bx, bz).lots)
                            if (lot.shop != sandbox::ShopKind::None) {
                                redline::Bounds room;
                                room.min = {lot.x0 + 0.25f, k - 0.5f, lot.z0 + 0.25f};
                                room.max = {lot.x1 - 0.25f, k + 3.9f, lot.z1 - 0.25f};
                                extras.shopRooms.push_back(room);
                                // Its sign over the door: neon or a lit box, each shop its own colour.
                                // (In a past year, the lamp over a painted board.)
                                static const glm::vec3 kSignColours[] = {
                                    {1.0f, 0.12f, 0.45f}, {0.15f, 0.55f, 1.0f}, {1.0f, 0.55f, 0.1f}, {0.3f, 1.0f, 0.45f},
                                    {0.75f, 0.25f, 1.0f}, {1.0f, 0.9f, 0.7f},   {1.0f, 0.2f, 0.1f},  {0.2f, 0.95f, 1.0f}};
                                const glm::vec2 mid{(lot.x0 + lot.x1) * 0.5f, (lot.z0 + lot.z1) * 0.5f};
                                const glm::vec2 out = lot.facing == 0 ? glm::vec2(0, -1) : lot.facing == 1 ? glm::vec2(0, 1)
                                                    : lot.facing == 2 ? glm::vec2(-1, 0) : glm::vec2(1, 0);
                                const glm::vec2 half{(lot.x1 - lot.x0) * 0.5f, (lot.z1 - lot.z0) * 0.5f};
                                const glm::vec2 front = mid + out * (std::abs(out.x) > 0.5f ? half.x : half.y);
                                redline::LocalLight sign;
                                sign.position = {front.x + out.x * 0.9f, k + 3.6f, front.y + out.y * 0.9f};
                                sign.direction = glm::normalize(glm::vec3(out.x, -0.35f, out.y));
                                sign.cosOuter = -0.1f; // lights the pavement in front, not the wall above
                                sign.cosInner = 0.45f;
                                sign.radius = 11.0f;
                                sign.color = sandbox::springfield::shopYear(lot.year) ? glm::vec3(1.0f, 0.78f, 0.5f) * 6.0f : kSignColours[lot.seed % 8] * 9.0f;
                                extras.shopSigns.push_back(sign);
                            }
                        if (sandbox::springfield::neonYears(w.settings().year)) { // the neon over the pavement
                            std::vector<sandbox::springfield::ShopFront> fronts;
                            sandbox::shopFronts(w.planBlock(bx, bz), k, fronts);
                            std::vector<redline::neon::Sign> hung;
                            for (const sandbox::springfield::ShopFront& front : fronts)
                                sandbox::springfield::shopNeon(front, w.settings().year, hung);
                            for (const redline::neon::Sign& sign : hung)
                                neonSigns.add(sign, kStreetNeon);
                        }
                        it = streetPropCache.emplace(std::pair{bx, bz}, std::move(extras)).first;
                    }
                    for (const redline::Bounds& room : it->second.shopRooms) {
                        const glm::vec3 c = (room.min + room.max) * 0.5f;
                        const float power = sim.grid().power({c.x, c.z});
                        if (night && power > 0.05f && glm::length(glm::vec2(c.x - viewPos.x, c.z - viewPos.z)) < 160.0f) {
                            // The shop's lights spill out of its windows onto the pavement
                            // (only surfaces facing the room are lit, so its own walls stay dark).
                            redline::LocalLight spill;
                            spill.position = {c.x, room.min.y + 2.6f, c.z};
                            const glm::vec3 half = (room.max - room.min) * 0.5f;
                            spill.radius = std::max(half.x, half.z) + 9.0f;
                            spill.color = glm::vec3(1.0f, 0.9f, 0.74f) * (18.0f + 0.4f * std::max(half.x, half.z) * std::max(half.x, half.z)) * power;
                            renderer.localLights.push_back(spill);
                        }
                        if (glm::length(glm::vec2(c.x - viewPos.x, c.z - viewPos.z)) < 90.0f &&
                            renderer.indoorVolumes.size() < redline::Renderer::kMaxIndoorVolumes)
                            renderer.indoorVolumes.push_back({room, glm::vec3(1.0f, 0.9f, 0.76f) * std::max(power, 0.04f)});
                    }
                    if (night)
                        for (const redline::LocalLight& sign : it->second.shopSigns) {
                            const glm::vec3 d = sign.position - viewPos;
                            const float power = sim.grid().power({sign.position.x, sign.position.z});
                            if (power > 0.05f && glm::dot(d, d) < 220.0f * 220.0f) {
                                redline::LocalLight l = sign;
                                l.color *= power;
                                renderer.localLights.push_back(l);
                            }
                        }
                    if (it->second.decals && glm::length(glm::vec2(it->second.centre.x - viewPos.x, it->second.centre.z - viewPos.z)) < 175.0f)
                        instances.push_back({it->second.decals.get(), glm::mat3(1.0f), glm::vec3(0.0f)});
                    // Parked cars that aren't real (physics) cars yet: just drawn.
                    for (const sandbox::ParkedSlot& s : it->second.parked) {
                        if (sim.cars().slotTaken(s.id))
                            continue;
                        const glm::vec3 d = s.position - viewPos;
                        if (glm::dot(d, d) > 250.0f * 250.0f)
                            continue;
                        const glm::quat rot = glm::angleAxis(s.yaw, glm::vec3(0, 1, 0));
                        const sandbox::CarPaint paint = sandbox::carPaint(sandbox::carCatalogue()[size_t(s.model)], s.paint);
                        drawCar(s.model, nullptr, s.position, rot, carParams(paint, 0), nullptr, nullptr);
                        drawCarSnow(s.model, s.position, rot, sim.weather().groundAt(s.position).snowDepth * 0.95f, true);
                    }
                    for (const sandbox::PoleSite& pole : it->second.poles) {
                        const glm::vec3 d = pole.base - viewPos;
                        if (glm::dot(d, d) > 300.0f * 300.0f || (sandbox::anyFelled() && sandbox::felled(sandbox::FelledKind::Pole, pole.id)))
                            continue; // (one a storm brought down lies where it fell: weather/StormDamageView)
                        const sandbox::streetkit::PieceLook look = sandbox::streetkit::poleAt(pole.id, pole.transformer);
                        const redline::Mesh* shadow = nullptr;
                        if (const redline::Mesh* m = streetKit.mesh(look, std::sqrt(glm::dot(d, d)), &shadow)) {
                            const float yaw = sandbox::streetkit::poleYaw(pole.along);
                            const float c = std::cos(yaw), sn = std::sin(yaw);
                            instances.push_back({m, glm::mat3{glm::vec3(c, 0, -sn), glm::vec3(0, 1, 0), glm::vec3(sn, 0, c)}, pole.base});
                            instances.back().shadowMesh = shadow;
                        }
                    }
                    for (const sandbox::StreetProp& p : it->second.props) {
                        const float range = sandbox::streetPropDrawDistance(p.kind);
                        const glm::vec3 d = p.position - viewPos;
                        if (glm::dot(d, d) > range * range)
                            continue;
                        if (knockedAny && sandbox::streetPropKnocked(p))
                            continue; // off its base: drawn where it lies (below)
                        const float c = std::cos(p.yaw), sn = std::sin(p.yaw);
                        const glm::mat3 rot{glm::vec3(c, 0, -sn), glm::vec3(0, 1, 0), glm::vec3(sn, 0, c)};
                        const float lampPower = p.kind == sandbox::StreetPropKind::Lamp ? sim.grid().power({p.position.x, p.position.z}) : 1.0f;
                        if (p.kind == sandbox::StreetPropKind::Lamp && night && lampPower > 0.05f && glm::dot(d, d) < 255.0f * 255.0f) {
                            // A warm pool of light on the pavement and road below.
                            // Each lamp a real fixture (sodium, LED, metal halide, mercury: StreetProps.h).
                            sandbox::StreetLampFixture fx = sandbox::streetLampFixture(w, p.position);
                            fx.fixture = sandbox::streetkit::lampFixture(p, fx.fixture); // vvslov's cobra heads: road lamps
                            redline::LocalLight lamp;
                            lamp.position = p.position + glm::vec3(0.0f, sandbox::kStreetLampLightHeight - 0.15f, 0.0f);
                            glm::vec3 head, aim;
                            if (!periodPropMeshes[size_t(p.kind)] && sandbox::streetkit::lightAt(p, head, aim)) {
                                lamp.position = head - glm::vec3(0.0f, 0.15f, 0.0f); // (just under the lens)
                                const float cone = sandbox::streetkit::parts(p.piece).lights.front().cone;
                                if (cone < 359.0f) { // a cobra head's optic throws its light down and along the road
                                    lamp.direction = aim;
                                    lamp.cosOuter = std::cos(glm::radians(std::min(cone * 0.5f + 10.0f, 89.0f)));
                                    lamp.cosInner = std::cos(glm::radians(cone * 0.5f - 15.0f));
                                }
                            }
                            lamp.radius = redline::photometry::fixtureRadius(fx.fixture);
                            lamp.color = redline::photometry::fixtureColor(fx.fixture) * lampPower;
                            if (fx.cycling) {
                                const redline::photometry::Cycling cyc = redline::photometry::sodiumCycling(sim.time(), fx.seed);
                                lamp.color = cyc.color * (redline::photometry::fixtureCandela(fx.fixture) * redline::photometry::kEngineUnitsPerCandela *
                                                          cyc.brightness * lampPower);
                            }
                            if (glm::dot(lamp.color, lamp.color) > 1e-4f)
                                renderer.localLights.push_back(lamp);
                        }
                        if (p.kind == sandbox::StreetPropKind::Payphone && night && periodPropMeshes[size_t(p.kind)] && glm::dot(d, d) < 90.0f * 90.0f) {
                            // The tube in the ceiling of the glass booth, and its pool on the sidewalk.
                            redline::LocalLight tube;
                            tube.position = p.position + glm::vec3(0.0f, 1.8f, 0.0f);
                            tube.radius = 5.0f;
                            tube.color = redline::photometry::fixtureColor(redline::photometry::Fixture::FluorescentT8) * 0.35f *
                                         sim.grid().power({p.position.x, p.position.z});
                            renderer.localLights.push_back(tube);
                        }
                        if (p.kind == sandbox::StreetPropKind::StopSign && glm::dot(d, d) < 70.0f * 70.0f) {
                            // A stop sign's post carries its corner's two street names.
                            int names[2];
                            sandbox::streetkit::streetNames(w, p, names);
                            for (int b = 0; b < 2; ++b)
                                if (const redline::Mesh* name = streetKit.nameFace(p.piece, b, names[b]))
                                    instances.push_back({name, rot, p.position});
                        }
                        const redline::Mesh* shadow = nullptr;
                        instances.push_back({streetPropMeshAt(p, std::sqrt(glm::dot(d, d)), shadow), rot, p.position,
                                             glm::vec4(0.0f, 0.0f, 0.0f, 64.0f)}); // on the grid: lamps go out in a blackout
                        if (shadow)
                            instances.back().shadowMesh = shadow;
                    }
                }
            if (streetPropCache.size() > 4000) { // wandered far: forget the old streets
                streetPropCache.clear();
                neonSigns.removeChunk(kStreetNeon);
            }
            // Street furniture cars have knocked over, flying or lying where it stopped.
            for (const sandbox::destruction::KnockedProp& k : sim.propKnocks().knocked()) {
                const glm::vec3 d = k.position - viewPos;
                const float range = sandbox::streetPropDrawDistance(k.prop.kind);
                if (glm::dot(d, d) > range * range)
                    continue;
                const redline::Mesh* shadow = nullptr;
                instances.push_back({streetPropMeshAt(k.prop, std::sqrt(glm::dot(d, d)), shadow), glm::mat3_cast(k.rotation),
                                     k.position, glm::vec4(0.0f)});
                if (shadow)
                    instances.back().shadowMesh = shadow;
            }
            // Ironback Outdoor's shop floor sounds and lights like an indoor room.
            const redline::Bounds storeRoom = sandbox::wild::wildCountry(w).storeRoom();
            if (storeRoom.valid() && renderer.indoorVolumes.size() < redline::Renderer::kMaxIndoorVolumes) {
                const glm::vec3 c = (storeRoom.min + storeRoom.max) * 0.5f;
                if (glm::length(glm::vec2(c.x - viewPos.x, c.z - viewPos.z)) < 90.0f)
                    renderer.indoorVolumes.push_back({storeRoom});
            }
        }
        drawLap("dl: blackouts, indoors, lamps");
        {
            // Neon signs: glass tubes and the line lights they throw on walls, wet streets and cars.
            if (opt.neonDemo && !neonDemoPlaced) {
                // Stand in the middle of the nearest street, looking along it, with the
                // wall across its far end: the wet road in between catches every tube.
                const sandbox::World& w = *world.world;
                const glm::vec3 feet = sim.player().feet();
                const glm::vec2 o = w.origin();
                const float pitch = w.pitch(), half = w.roadWidth() * 0.5f;
                const int lineX = int(std::round((feet.x - o.x - half) / pitch)), bz = int(std::floor((feet.z - o.y) / pitch));
                const int lineZ = int(std::round((feet.z - o.y - half) / pitch)), bx = int(std::floor((feet.x - o.x) / pitch));
                const float cx = o.x + float(lineX) * pitch + half, cz = o.y + float(lineZ) * pitch + half;
                const bool alongZ = w.roadAlongZ(lineX, bz), alongX = w.roadAlongX(bx, lineZ);
                const float midZ = o.y + float(bz) * pitch + w.roadWidth() + w.settings().blockSize * 0.5f;
                const float midX = o.x + float(bx) * pitch + w.roadWidth() + w.settings().blockSize * 0.5f;
                if (alongZ && (!alongX || std::abs(feet.x - cx) <= std::abs(feet.z - cz)))
                    sim.dropPlayerAt(cx, midZ + 6.0f, 3.14159265f); // facing -Z, down the block
                else if (alongX)
                    sim.dropPlayerAt(midX + 6.0f, cz, -1.5707963f); // facing -X
                faceCameraBehindPlayer();
                streamer.preload(sim.player().focus(), 300.0f);
                sandbox::buildNeonDemo(neonSigns, sim.player().feet(), sim.player().yaw(), 40.0f);
                neonDemoPlaced = true;
            }
            redline::neon::DrawContext nc;
            nc.viewPos = viewPos;
            nc.time = environment.time;
            nc.hour = peopleHour();
            nc.darkness = std::clamp(environment.nightLights, 0.0f, 1.0f);
            nc.power = [&](glm::vec2 p) { return sim.grid().power(p); };
            if (tt)
                nc.meshDistance = 220.0f; // a whole downtown of them: past this the glass is thinner than a pixel
            neonSigns.draw(nc, instances, renderer.localLights);
        }
        drawLap("dl: neon");
        // From high up (a plane, a helicopter, the fly camera) grass and undergrowth
        // are far below their reach, so they're neither grown nor listed: at
        // airliner speed they were growing new patches under the plane every frame.
        const float aboveGround = viewPos.y - world.world->groundHeight(glm::vec2(viewPos.x, viewPos.z));
        const bool grassInReach = aboveGround < sandbox::GrassField::kRange + 20.0f;
        const bool undergrowthInReach = aboveGround < sandbox::trees::UndergrowthField::kRange + 20.0f;
        if (grassInReach)
            grass.update(*world.world, viewPos, warming ? (frame + 1 == opt.warmup ? 100000 : 0) : 3);
        const glm::vec3* forcedWind = opt.wind ? &opt.windVector : nullptr;
        if (grassInReach)
            grass.draw(instances, viewPos, environment.time, forcedWind);
        {
            redline::profile::Scope scope("trees");
            trees.setSeason(sandbox::trees::seasonForMonth(sim.weather().month()));
            // The street trees baked into the chunks: built again when their season turns.
            if (sandbox::streetTreePhase(sim.weather().month()) != sandbox::streetTreePhase(sandbox::streetTreeMonth())) {
                sandbox::setStreetTreeMonth(sim.weather().month());
                streamer.rebuildAll();
            } else if (sandbox::streetTreeMonth() != sim.weather().month()) {
                sandbox::setStreetTreeMonth(sim.weather().month());
            }
            trees.update(*world.world, streamer, viewPos, warming ? (frame + 1 == opt.warmup ? 100000 : 0) : 6);
            // Anything pushing through the woods shakes the trees it touches.
            std::vector<sandbox::trees::Bumper> movers;
            movers.push_back({sim.player().feet() + glm::vec3(0.0f, 0.9f, 0.0f), sim.player().velocity(), 0.35f});
            for (const auto& car : sim.cars().cars())
                if (car && car->vehicle && glm::distance(car->vehicle->state().position, viewPos) < 200.0f)
                    movers.push_back({car->vehicle->state().position, car->vehicle->state().velocity, 1.1f});
            trees.bump(*world.world, movers, environment.time);
            trees.draw(*world.world, streamer, viewPos, instances, environment.time, forcedWind);
            stormView.draw(sim.stormDamage(), trees.library(), viewPos, instances, &renderer.localLights);
            stormView.drawTornadoes(sim.stormDamage().tornadoes(), viewPos, sim.weather().at(viewPos).cloudBase, instances);
            stormView.drawLightning(sim.stormDamage(), viewPos, dt, instances, &renderer.localLights);
            {
                // Hail round the camera. The ground it lands on: the terrain, up on the kerb inside a city block.
                const sandbox::World& W = *world.world;
                static std::unordered_map<uint64_t, glm::vec4> blockRects; // inner rect of urban blocks (x0, z0, x1, z1)
                if (blockRects.size() > 256)
                    blockRects.clear();
                const auto hailGround = [&](glm::vec2 p) {
                    float h = W.groundHeight(p);
                    const int bx = W.blockX(p.x), bz = W.blockZ(p.y);
                    const uint64_t key = (uint64_t(uint32_t(bx)) << 32) | uint32_t(bz);
                    auto it = blockRects.find(key);
                    if (it == blockRects.end()) {
                        glm::vec4 r(1e9f, 1e9f, -1e9f, -1e9f);
                        if (W.blockKind(bx, bz) == sandbox::BlockKind::Urban) {
                            const sandbox::BlockPlan plan = W.planBlock(bx, bz);
                            r = glm::vec4(plan.x0, plan.z0, plan.x1, plan.z1);
                        }
                        it = blockRects.emplace(key, r).first;
                    }
                    const glm::vec4& r = it->second;
                    if (p.x > r.x && p.x < r.z && p.y > r.y && p.y < r.w)
                        h += W.settings().kerbHeight;
                    return h;
                };
                const sandbox::weather::WeatherHere hereWx = sim.weather().at(viewPos);
                stormView.drawHail(hereWx.hail, hereWx.temperature, viewPos, paused ? 0.0f : dt, hailGround, instances);
                if (sim.hasFloods())
                    floodView.draw(sim.floods(), sim.stormDamage().messes(), viewPos, instances);
            }
            undergrowth.setSeason(sandbox::trees::seasonForMonth(sim.weather().month()));
            if (undergrowthInReach) {
                undergrowth.update(*world.world, viewPos, warming ? (frame + 1 == opt.warmup ? 100000 : 0) : 3);
                undergrowth.draw(viewPos, instances, environment.time, forcedWind);
            }
            // Storms bring trees down; fallen ones lie on their own bodies.
            if (!trees.fellHooksSet) {
                sandbox::trees::TreeField::FellHooks hooks;
                hooks.physics = &sim.physics();
                hooks.rebuildCollision = [&sim](glm::vec2 lo, glm::vec2 hi) { sim.rebuildCollisionAround(lo, hi); };
                hooks.collisionPending = [&sim](glm::vec2 p) { return sim.collisionRebuilding(p); };
                trees.setFellHooks(std::move(hooks));
            }
            if (frame == opt.fellAt) {
                // Round the spot 45 m ahead of the view, across the line of sight.
                glm::vec2 ahead(playFwd.x, playFwd.z);
                ahead = glm::length(ahead) > 1e-3f ? glm::normalize(ahead) : glm::vec2(0.0f, -1.0f);
                const glm::vec2 c = glm::vec2(viewPos.x, viewPos.z) + ahead * 45.0f;
                const int n = trees.fell(c, 30.0f, {-ahead.y, ahead.x}, 14, environment.time);
                std::printf("--fell-trees: %d trees brought down round %.0f %.0f\n", n, c.x, c.y);
            }
            if (!warming)
                trees.storm(viewPos, environment.time, dt, forcedWind);
            trees.stepFallen(environment.time);
            rocks.update(*world.world, viewPos, warming ? (frame + 1 == opt.warmup ? 100000 : 0) : 6);
            rocks.draw(viewPos, instances);
            static const bool treeLog = std::getenv("REDLINE_TREE_LOG") != nullptr;
            if (treeLog && frame % 30 == 0) {
                const auto& ts = trees.stats();
                std::printf("trees: frame %d, %zu blocks, %zu trees, copies %zu/%zu/%zu, merged blocks %zu, far chunks %zu (%zu tris), shaking %zu\n",
                            frame, ts.blocks, ts.trees, ts.copies[0], ts.copies[1], ts.copies[2], ts.mergedBlocks, ts.farChunks,
                            ts.farTriangles, ts.shaking);
                const auto& us = undergrowth.stats();
                std::printf("undergrowth: %zu blocks, %zu plants, %zu drawn\n", us.blocks, us.plants, us.drawn);
                const auto& rs = rocks.stats();
                std::printf("rocks: %zu blocks, %zu rocks, %zu drawn (%zu crags), %zu cliff faces\n", rs.blocks, rs.rocks, rs.drawn, rs.crags, rs.cliffs);
            }
        }
        drawLap("dl: grass + trees");
        if (opt.clutter) {
            redline::profile::Scope scope("clutter");
            {
                // Autumn S11: leaves coming down and blowing about near the camera.
                const sandbox::weather::WeatherSystem& wx = sim.weather();
                const sandbox::weather::GroundWater& gw = wx.groundAt(viewPos);
                clutter.setAutumn(wx.leafFall(), wx.leavesOnTrees(), wx.leafCoverAt({viewPos.x, viewPos.z}), gw.leaves, gw.leafFresh,
                                  std::max(gw.wet, std::min(1.0f, wx.at(viewPos).rainRate)));
            }
            {
                // Seasons S12: the houses' holiday decorations, lit at dusk.
                const float doy = sim.weather().dayOfYear();
                holidayDecor.update(*world.world, viewPos, doy, warming ? (frame + 1 == opt.warmup ? 100000 : 0) : 2);
                holidayDecor.draw(instances, viewPos, peopleHour(), sandbox::weather::sunsetHour(doy));
                const sandbox::weather::WeatherHere air = sim.weather().at(viewPos + glm::vec3(0.0f, 6.0f, 0.0f));
                porchFlags.update(*world.world, viewPos, doy, paused ? 0.0f : dt, warming ? (frame + 1 == opt.warmup ? 100000 : 0) : 2, air.wind,
                                  std::max(sim.weather().groundAt(viewPos).wet, std::min(1.0f, air.rainRate)));
                porchFlags.draw(instances, viewPos);
            }
            {
                // Seasons S12: fireworks. The barge sits out in the lake off the river mouth.
                redline::profile::Scope fwScope("fireworks");
                static bool fireworksReady = false;
                if (!fireworksReady) {
                    fireworksReady = true;
                    glm::vec2 mouth{0.0f};
                    float best = -1e9f;
                    for (const auto& r : world.world->island().rivers())
                        if (r.walled && r.points.size() >= 2)
                            for (const glm::vec2& q : {r.points.front(), r.points.back()})
                                if (q.x > best) {
                                    best = q.x;
                                    mouth = q;
                                }
                    // East from the mouth until the lake is deep, then a few hundred metres on.
                    glm::vec2 at = mouth;
                    for (int k = 0; k < 200 && world.world->groundHeight(at) > sandbox::kWaterLevel - 3.0f; ++k)
                        at.x += 20.0f;
                    at.x += 350.0f;
                    fireworks.showSite = {at.x, sandbox::kWaterLevel + 1.0f, at.y};
                    if (opt.fireworks >= 0.0f)
                        std::printf("fireworks: the barge at %.0f %.0f (river mouth %.0f %.0f)\n", double(at.x), double(at.y), double(mouth.x), double(mouth.y));
                    const sandbox::World* w = world.world.get();
                    fireworks.neighbourhood = [w](glm::vec2 nearTo, uint32_t seed, glm::vec3& out) {
                        // A back yard or a front walk within a few blocks: a house lot, the
                        // side of it with the most room.
                        const float a = float(seed % 6283u) * 0.001f, d = 60.0f + float(seed / 6283u % 420u);
                        const glm::vec2 p = nearTo + d * glm::vec2(std::cos(a), std::sin(a));
                        const sandbox::BlockPlan plan = w->planBlock(w->blockX(p.x), w->blockZ(p.y));
                        std::vector<const sandbox::Lot*> houses;
                        for (const sandbox::Lot& lot : plan.lots)
                            if (lot.house)
                                houses.push_back(&lot);
                        if (houses.empty())
                            return false;
                        const sandbox::Lot& lot = *houses[seed % houses.size()];
                        const sandbox::HouseShape hs = sandbox::houseShape(lot);
                        const float gaps[4] = {hs.x0 - lot.x0, lot.x1 - hs.x1, hs.z0 - lot.z0, lot.z1 - hs.z1};
                        const int side = int(std::max_element(gaps, gaps + 4) - gaps);
                        if (gaps[side] < 3.0f)
                            return false;
                        const float cx = 0.5f * (hs.x0 + hs.x1), cz = 0.5f * (hs.z0 + hs.z1);
                        glm::vec2 q = side == 0 ? glm::vec2(0.5f * (lot.x0 + hs.x0), cz) : side == 1 ? glm::vec2(0.5f * (lot.x1 + hs.x1), cz)
                                    : side == 2 ? glm::vec2(cx, 0.5f * (lot.z0 + hs.z0)) : glm::vec2(cx, 0.5f * (lot.z1 + hs.z1));
                        out = {q.x, w->groundHeight(q), q.y};
                        return true;
                    };
                    if (opt.fireworks >= 0.0f) {
                        fireworks.startShow(opt.fireworks + 600.0f);
                        for (float t = 0.0f; t < opt.fireworks; t += 1.0f / 30.0f)
                            fireworks.step(1.0f / 30.0f, 0.0f, 12.0f, 2027, viewPos);
                    }
                }
                const float doy = sim.weather().dayOfYear();
                const glm::vec3 wind = sim.weather().at(fireworks.showSite + glm::vec3(0.0f, 120.0f, 0.0f)).wind;
                fireworks.wind = {wind.x, wind.z};
                if (!paused)
                    fireworks.step(dt, doy, float(std::fmod(peopleHour(), 24.0f)), sandbox::weather::yearForDay(doy), viewPos);
                fireworksView.draw(fireworks, viewPos, float(sim.time()), instances, &renderer.localLights);
            }
            clutter.update(*world.world, viewPos, environment.time, dt, warming ? (frame + 1 == opt.warmup ? 100000 : 0) : 4);
            const size_t before = instances.size();
            clutter.draw(instances, viewPos);
            static const bool clutterLog = std::getenv("REDLINE_CLUTTER_LOG") != nullptr;
            if (clutterLog && frame % 10 == 0)
                std::printf("clutter: frame %d, %zu cells, %zu loose, %zu leaves (%d in the air), %zu drawn, view %.0f %.0f %.0f\n", frame,
                            clutter.cellCount(), clutter.looseCount(), clutter.leafCount(), clutter.leavesInAir(), instances.size() - before,
                            double(viewPos.x), double(viewPos.y), double(viewPos.z));
        }
        if (warming) {
            // Fast-forward: skip the expensive part, and load the
            // surroundings properly on the last skipped frame.
            drawList.clear();
            instances.clear();
            if (frame + 1 == opt.warmup)
                streamer.preload(viewPos, 400.0f);
        }
        std::sort(renderer.groundOccluders.begin(), renderer.groundOccluders.end(),
                  [&](const redline::GroundOccluder& a, const redline::GroundOccluder& b) {
                      return glm::length(a.center - viewPos) < glm::length(b.center - viewPos);
                  });
        const bool hideHud = !settings.hud || opt.noHud || !frontEnd.playing() || titleShot || missions->letterbox() > 0.5f || phoneCamNow ||
                             death.hidesHud();
        drawLap("dl: clutter + rest");
        // The cast's lines: out loud, in order (made ahead of time as a mission starts).
        {
            for (const sandbox::story::SpokenLine& l : missions->takeLines()) {
                redline::log::info("[" + l.who + (l.phone ? ", phone" : "") + "] " + l.text);
                if (!warming)
                    (l.who == "Teo" && !l.phone && teoVoice.say(l.text)) ? void() : missionVoice.say(l);
            }
            if (missions->failed() && !missionWasFailed) {
                missionVoice.stop();
                teoVoice.stop();
            }
            missionWasFailed = missions->failed();
            const std::string id = missions->current() ? missions->current()->id : "";
            if (id != missionShown) {
                missionShown = id;
                if (!id.empty() && !warming)
                    missionVoice.prefetch(missions->allLines(id));
                else
                    missionVoice.stop();
            }
            missionVoice.update(float(dt));
            if (!warming && !opt.say.empty() && (opt.frames < 0 || frame >= 90)) {
                for (const std::string& l : opt.say)
                    if (!teoVoice.say(l))
                        redline::log::warn("No take of \"" + l + "\" (assets/voice/teo/" + sandbox::TeoVoice::slotOf(l) + ")");
                opt.say.clear();
            }
            teoVoice.update(float(dt), opt.frames >= 0);
        }
        combatView.quiet = bodyView.quiet = tt != nullptr;
        combatView.drawHud(renderer, size, sim, flying || warming || hideHud || dashNow,
                           flying ? camera.fovY : chasing ? chase.currentFov() : follow.currentFov());
        {
            const glm::vec3 f = follow.forward();
            const float heading = glm::degrees(std::atan2(f.x, -f.z)); // 0 = north (-Z), 90 = east
            gearView.drawHud(gearSys, renderer, size, view.projection * view.view, follow.position(), heading,
                             flying || warming || hideHud || dashNow);
        }
        for (const std::string& today : sim.takeMessages()) {
            const std::string m = tt ? sandbox::era::said(today.c_str(), tt->circuits.present.year) : today;
            serviceView.message(m, float(sim.time()));
            if (m.rfind("Wasted: taken to", 0) == 0 && places->cash() > 0) {
                // Waking up at the hospital costs: a tenth of the wallet, $100 to $1,500 (as money is today).
                const int year = world.world->settings().year;
                const int bill = std::min(places->cash(), std::clamp(places->cash() / 10, sandbox::era::price(100, year), sandbox::era::price(1500, year)));
                places->spend(bill);
                serviceView.message("Hospital bill: $" + std::to_string(bill), float(sim.time()));
            }
            char stamp[64];
            std::snprintf(stamp, sizeof stamp, "[%.0f s, frame %ld] ", double(sim.time()), long(frame));
            redline::log::info(stamp + m);
        }
        // The city: tickets and impound fees come out of the wallet.
        for (const sandbox::city::CityEvent& e : sim.takeCityEvents()) {
            using K = sandbox::city::CityEvent::Kind;
            std::string line = e.text;
            if ((e.kind == K::Ticket || e.kind == K::Paid) && e.amount > 0) {
                places->spend(std::min(e.amount, places->cash()));
                if (line.empty())
                    line = (e.kind == K::Ticket ? "Parking ticket: $" : "Paid the auto pound: $") + std::to_string(e.amount);
            }
            if (e.kind == K::OnTheNews)
                line = "You're on TV: " + e.text + (e.text.find("helicopter") != std::string::npos ? " has you live" : ", live");
            if (e.kind == K::Footage)
                line = "The police are watching " + e.text + "'s live pictures";
            if (e.kind == K::Bought && e.item >= 0) {
                // A street vendor: paid from the wallet, and down the hatch (or into the pocket).
                places->spend(std::min(e.amount, places->cash()));
                const std::string said = sim.body().use(sandbox::body::ItemId(e.item));
                if (!said.empty())
                    line += " - " + said;
            }
            if (line.empty())
                continue;
            serviceView.message(line, float(sim.time()));
            cityView.notice(line, float(sim.time()));
            char stamp[64];
            std::snprintf(stamp, sizeof stamp, "[%.0f s, frame %ld] city: ", double(sim.time()), long(frame));
            redline::log::info(stamp + line);
        }
        // Dice games: what's won, lost, dropped and robbed is the wallet's.
        for (const sandbox::dice::DiceEvent& e : sim.dice().takeEvents()) {
            if (e.cash > 0)
                places->addCash(e.cash);
            else if (e.cash < 0)
                places->spend(std::min(-e.cash, places->cash()));
            if (!e.text.empty()) {
                diceView.notice(e.text, float(sim.time()));
                redline::log::info("dice: " + e.text + " (wallet $" + std::to_string(places->cash()) + ")");
            }
        }
        // Street events: the same wallet; what happened goes in the log.
        for (const sandbox::encounters::EncounterEvent& e : sim.encounters().takeEvents()) {
            if (e.cash > 0)
                places->addCash(e.cash);
            else if (e.cash < 0)
                places->spend(std::min(-e.cash, places->cash()));
            if (!e.text.empty())
                encounterView.notice(e.text, float(sim.time()));
            redline::log::info(std::string("street event: ") + sandbox::encounters::kindInfo(e.kind).name + ", " +
                               sandbox::encounters::outcomeName(e.outcome) + (e.text.empty() ? std::string() : " (" + e.text + ")"));
        }
        drawLap("dl: dialogue, wallet");
        // The main HUD (hud/Hud.h), under the rest of the HUD so prompts and menus sit on top of its glows.
        {
            // One wallet: whatever hunting earned or spent goes through the main one.
            sandbox::hunting::Hunting& hw = sim.hunting();
            if (lastHuntCash >= 0 && hw.cash() != lastHuntCash) {
                const int d = hw.cash() - lastHuntCash;
                if (d > 0)
                    places->addCash(d);
                else
                    places->spend(std::min(-d, places->cash()));
            }
            hw.setCash(places->cash());
            lastHuntCash = places->cash();

            mainHud.attacked(sim.takeAttacks(), float(sim.time()));
            sandbox::hud::HudFrame hf;
            const sandbox::Car* hudCar = sim.playerCar();
            const glm::vec3 at = hudCar ? hudCar->current.position : sim.player().feet();
            hf.me = {at.x, at.z};
            hf.me3 = at;
            hf.forward = {viewFwd.x, viewFwd.z};
            hf.health = std::clamp(std::min(sim.health(), sim.hunting().playerHealth()) / 100.0f, 0.0f, 1.0f);
            if (sim.bodyEnabled) {
                const sandbox::body::Body& b = sim.body();
                const sandbox::body::Effects e = b.effects();
                using sandbox::body::Core;
                hf.stamina = b.stamina() / std::max(e.staminaMax, 1.0f);
                hf.focus = b.focus() / 100.0f;
                hf.healthCore = b.core(Core::Health) / 100.0f;
                hf.staminaCore = b.core(Core::Stamina) / 100.0f;
                hf.focusCore = b.core(Core::Focus) / 100.0f;
            } else {
                hf.bodyBars = false;
            }
            const sandbox::WantedLevel& hudWanted = sim.services().wanted();
            hf.stars = hudWanted.stars();
            hf.hot = hudWanted.hot(sim.time());
            hf.searching = hudWanted.searching(sim.time());
            hf.cash = places->cash();
            if (tt) {
                hf.quiet = true;
                if (const int later = tt->purse.fromLater(); later > 0)
                    hf.cashNote = "$" + std::to_string(later) + " MORE IN BILLS NOT PRINTED YET";
            }
            hf.doseRate = sim.radiationRate();
            hf.dose = sim.radiationDose();
            hf.dosimeter = hf.doseRate > 1.0e-6f || hf.dose > 1.0e-4f || (sim.hasReactor() && int(sim.reactor().ecl()) >= int(sandbox::nuclear::Ecl::Alert));
            hf.metric = settings.units == sandbox::ui::Units::Metric;
            if ((sim.servicesEnabled || sim.stealthEnabled) && !tt)
                sandbox::hud::gatherThreats(sim, hf.me, hf.threats);
            if (mapUi->hasWaypoint())
                hf.marks.push_back({mapUi->waypoint(), redline::Rgba{0.98f, 0.80f, 0.22f, 1.0f}, "WAYPOINT", 1e9f});
            huntingView.compassMarks(sim, hf.marks);
            for (const sandbox::story::MissionBlip& b : missions->blips())
                if (b.route)
                    hf.marks.push_back({b.at, redline::Rgba{1.0f, 0.74f, 0.12f, 1.0f}, b.label.empty() ? "MISSION" : b.label, 1e9f});
            const float realTime = std::chrono::duration<float>(std::chrono::steady_clock::now() - hudClock).count();
            if (mainHud.demo && (int(frame) % 180 == 20 || long(frame) == opt.pauseAt - 2))
                mainHud.addDemo(hf, float(sim.time()));
            mainHud.draw(hf, renderer, size, realTime, float(sim.time()), (flying && !shotCam) || warming || hideHud || dashNow);

            // Pop-ups (hud/Popups.h): they time out in real seconds, so slow motion doesn't hold them up.
            const float popupDt = popupsClock < 0.0f ? 0.0f : std::clamp(realTime - popupsClock, 0.0f, 0.25f);
            popupsClock = realTime;
            popups.step(frontEnd.playing() ? popupDt : 0.0f);
            moments.step(paused ? 0.0f : popupDt);
            death.step(paused ? 0.0f : popupDt);
            const bool popupsHidden = (flying && !shotCam) || warming || hideHud || dashNow || mapUi->isOpen() ||
                                      (missions && missions->letterbox() > 0.05f);
            mapUi->locationTab = false; // the pills say it now
            waterAge += popupDt;
            if (waterAge > 0.3f) {
                waterAge = 0.0f;
                const bool wet = sim.playerBoat() != nullptr || sim.player().state() == sandbox::Player::State::Swimming;
                waterHere = wet ? sandbox::hud::waterNameAt(*world.world, hf.me) : std::string();
            }
            if (!popupsHidden && frontEnd.playing())
                popups.location.update(mapUi->here(), mapUi->hereArea(), waterHere, popupDt);
            sandbox::hud::PopupFrame pf;
            pf.metric = hf.metric;
            pf.minimap = mapUi->minimapShown();
            glm::vec2 heading{0.0f, -1.0f};
            if (const sandbox::Car* pc = sim.playerCar()) {
                const sandbox::CarDesign& cd = sandbox::carCatalogue()[size_t(pc->model)];
                pf.vehicle.show = true;
                pf.vehicle.make = cd.make;
                pf.vehicle.model = cd.model;
                pf.vehicle.lights = pc->headlights;
                pf.vehicle.damage = pc->damage;
                const glm::vec3 f = pc->current.rotation * glm::vec3(0, 0, 1);
                heading = {f.x, f.z};
                // Event text when the engine takes a beating.
                if (pc->id != lastDamageCar) {
                    lastDamageCar = pc->id;
                    lastCarDamage = pc->damage;
                }
                if (lastCarDamage < 0.45f && pc->damage >= 0.45f)
                    popups.toasts.event("Engine damaged");
                if (lastCarDamage < 0.8f && pc->damage >= 0.8f)
                    popups.toasts.event("Engine failing");
                lastCarDamage = pc->damage;
            } else if (const sandbox::water::Boat* pb = sim.playerBoat()) {
                const sandbox::water::BoatDesign& bd = sim.boats().design(*pb);
                pf.vehicle.show = true;
                pf.vehicle.make = bd.maker;
                pf.vehicle.model = bd.name;
                pf.vehicle.boat = true;
                const glm::vec3 f = pb->current.rotation * glm::vec3(0, 0, 1);
                heading = {f.x, f.z};
            } else {
                lastDamageCar = 0;
            }
            if (pf.vehicle.show)
                if (const sandbox::map::GpsRoute* r = mapUi->guidance())
                    pf.turn = sandbox::hud::nextTurn(r->points(), heading);
            if (hf.stars > 0 && lastPopupStars == 0)
                popups.toasts.event("Crime reported");
            lastPopupStars = hf.stars;
            // Workouts and needs (body/Workouts.h) as toasts.
            if (sim.bodyEnabled) {
                for (const sandbox::body::WorkoutNote& n : sim.body().workouts().takeNotes())
                    popups.toasts.toast(n.kind == sandbox::body::WorkoutKind::Cardio ? sandbox::hud::ToastIcon::Cardio
                                                                                     : sandbox::hud::ToastIcon::Strength,
                                        n.title, n.line, n.progress, sandbox::hud::ToastQueue::kToastLife, n.bad);
                std::vector<std::string> needs;
                for (const sandbox::body::Status& st : sim.body().statuses())
                    needs.push_back(st.text);
                if (frame > 30) // not for how the save starts out
                    for (const sandbox::body::NeedNote& n : sandbox::body::needNotes(lastNeeds, needs))
                        popups.toasts.toast(n.icon == 0 ? sandbox::hud::ToastIcon::Food : sandbox::hud::ToastIcon::Sleep, n.title, n.line);
                lastNeeds = std::move(needs);
            }
            if (long(frame) == opt.popupDemo) {
                popups.toasts.toast(sandbox::hud::ToastIcon::Cardio, "Cardio Workout", "+2%", 0.62f);
                popups.toasts.toast(sandbox::hud::ToastIcon::Food, "Hungry", "Health recovery is affected until fed.");
                popups.toasts.toast(sandbox::hud::ToastIcon::Cardio, "Workout incomplete", "Gains lost.", 0.0f,
                                    sandbox::hud::ToastQueue::kToastLife, true);
                popups.toasts.event("Engine damaged");
                moments.landing(14.0f, 7.0f);
            }
            popups.draw(pf, renderer, size, popupsHidden);
            weaponGrid.draw(renderer, size, sandbox::hud::handsOf(sim.combat()), gridGear, gridItems, settings.reduceMotion);
            if (opt.iconSheet)
                weaponGrid.drawIconSheet(renderer, size);
        }
        serviceView.healthBar = false; // (the main HUD's bars)
        serviceView.drawHud(combatView.hud(), size, sim, float(sim.time()), (flying && !shotCam) || warming || hideHud);
        cityView.drawHud(combatView.hud(), size, float(sim.time()), (flying && !shotCam) || warming || hideHud);
        cityView.drawExcavatorHud(combatView.hud(), size, sim, frontEnd.usingPad(), (flying && !shotCam) || warming || hideHud);
        diceView.update(sim, flying ? viewPos : sim.player().feet());
        diceView.drawHud(combatView.hud(), size, sim, places->cash(), frontEnd.usingPad(), (flying && !shotCam) || warming || hideHud || dashNow);
        poolView.drawHud(combatView.hud(), size, barPool, float(sim.time()), (flying && !shotCam) || warming || hideHud || dashNow);
        dartsView.drawHud(combatView.hud(), size, barDarts, float(sim.time()), (flying && !shotCam) || warming || hideHud || dashNow);
        shuffleView.drawHud(combatView.hud(), size, barShuffle, float(sim.time()), (flying && !shotCam) || warming || hideHud || dashNow);
        barDiceView.drawHud(combatView.hud(), size, barDice, float(sim.time()), (flying && !shotCam) || warming || hideHud || dashNow);
        cornholeView.drawHud(combatView.hud(), size, barCornhole, float(sim.time()), (flying && !shotCam) || warming || hideHud || dashNow);
        chessView.drawHud(combatView.hud(), size, parkChess, float(sim.time()), (flying && !shotCam) || warming || hideHud || dashNow);
        golfView.drawHud(combatView.hud(), size, golfRound, float(sim.time()), (flying && !shotCam) || warming || hideHud || dashNow);
        cageView.drawHud(combatView.hud(), size, battingCage, float(sim.time()), (flying && !shotCam) || warming || hideHud || dashNow);
        kartView.drawHud(combatView.hud(), size, raceway, float(sim.time()), (flying && !shotCam) || warming || hideHud || dashNow);
        skateView.drawHud(combatView.hud(), size, skate, float(sim.time()), (flying && !shotCam) || warming || hideHud || dashNow);
        encounterLines = sim.encounters().takeLines();
        encounterView.heard(encounterLines, flying ? viewPos : sim.player().feet());
        encounterView.drawHud(combatView.hud(), size, sim, frontEnd.usingPad(), (flying && !shotCam) || warming || hideHud || dashNow);
        {
            // Traffic stops: tickets come out of the wallet (what it can't cover is owed), bail too.
            if (const int due = sim.takeTickets(); due > 0) {
                const int pay = std::min(due, places->cash());
                places->spend(pay);
                sim.services().record().paid(pay);
                if (pay < due)
                    serviceView.message("Couldn't pay it all: $" + std::to_string(sim.services().record().owed()) + " in fines owed", float(sim.time()));
            }
            if (const int bail = sim.takeBail(); bail > 0) {
                const int pay = std::min(bail, places->cash());
                places->spend(pay);
                serviceView.message("Bail and fines: $" + std::to_string(pay), float(sim.time()));
            }
            const float realNow = std::chrono::duration<float>(std::chrono::steady_clock::now() - hudClock).count();
            stopView.drawHud(combatView.hud(), size, sim, realNow, peopleHour(), int(sim.body().clock() / 24.0),
                             (flying && !shotCam) || warming || hideHud);
        }
        if (const auto& nl = sim.city().newsLine(); nl.serial != newsHeard) {
            // A reporter's live shot: heard (and subtitled) within 30 m of them.
            newsHeard = nl.serial;
            const float d = glm::length(nl.at - viewPos);
            if (!warming && frontEnd.playing() && d < 30.0f) {
                sandbox::story::SpokenLine sl;
                sl.who = nl.who;
                sl.cast = "news";
                sl.text = nl.text;
                sl.voice = nl.voice;
                sl.duration = 2.0f + float(nl.text.size()) * 0.06f;
                sl.serial = nl.serial;
                newsVoice.volume = std::clamp(1.0f - (d - 4.0f) / 28.0f, 0.12f, 1.0f);
                newsVoice.say(sl);
                serviceView.radioSubtitle(nl.who, nl.text, float(sim.time()));
            }
        }
        newsVoice.update(float(dt));
        for (const sandbox::RadioLine& line : sim.takeRadio()) {
            redline::log::info("[radio] " + line.who + ": " + line.text);
            if (!warming && frontEnd.playing()) {
                dispatchRadio.say(line);
                serviceView.radioSubtitle(line.who, line.text, float(sim.time()));
                // In the shared stack, one after another as the dispatcher reads them (about 15 letters a second).
                if (serviceView.subtitles || serviceView.radioSubtitles)
                    frontEnd.captions().queued(1, line.who, line.text,
                                               std::clamp(float(line.text.size()) / 15.0f + 1.0f, 2.5f, 30.0f),
                                               redline::Rgba{0.55f, 0.80f, 1.0f, 1.0f});
            }
        }
        dispatchRadio.update(float(dt));
        placesView->drawHud(*places, renderer, size, flying || warming || hideHud || dashNow);
        lootView.drawHud(loot, renderer, size, flying || warming || hideHud || dashNow, !places->prompt().empty());
        for (size_t i = 0; i < towers.size(); ++i)
            towerViews[i]->drawHud(*towers[i], renderer, size, flying || warming || hideHud || dashNow);
        if (collection)
            collectionView.drawHud(*collection, story, sim.player().feet(), renderer, size,
                                   flying || warming || hideHud || dashNow || sim.playerCar() != nullptr);
        bodyView.ringsX = mapUi->minimapShown() ? sandbox::map::MapUi::kMinimapRight + 64.0f : 64.0f;
        stealthView.ringsX = bodyView.ringsX;
        emoteWheel.drawHud(renderer, size);
        if (!flying && !warming && !hideHud) {
            // The vehicle menu, drawn with this frame's car (the switches may have moved since the input).
            const sandbox::Car* vc = sim.playerCar();
            vmFrame.inVehicle = vc != nullptr;
            vmFrame.controls = vc ? &vc->controls : nullptr;
            vmFrame.cinematic = cinematicLatched;
            vmFrame.cameraDistance = cameraDistancePick;
            if (vc) {
                vmFrame.now.speed = vc->vehicle->state().forwardSpeed;
                vmFrame.now.reversing = vc->vehicle->state().reversing;
            }
            vehicleMenu.drawHud(renderer, size, vmFrame);
        }
        if (!flying && !warming && !hideHud && !vehicleMenu.open()) // (the menu shows the song itself)
            gameRadio.drawHud(renderer, size);
        if (!flying && !warming && (!hideHud || (phoneCamNow && frontEnd.playing()))) {
            if (!tt || !tt->paper.inHand()) // (they share the picture texture)
                phoneView.updatePictures(renderer, phone);
            phoneView.drawHud(renderer, size, phone, phoneCtx);
        if (!flying && !warming && !hideHud)
            gigs.hud.draw(renderer, size, 1.0f, phone.raise() > 0.05f, gigs.board, gigs.context(), gigs.live());
        }
        bodyView.drawHud(sim, *bodyShops, places->cash(), renderer, size, (flying && !shotCam) || warming || hideHud || dashNow);
        fightView.drawHud(sim, renderer, size, view.projection * view.view, (flying && !shotCam) || warming || hideHud || dashNow || sim.dice().playerIn());
        stealthView.drawHud(sim, renderer, size, view.projection * view.view, viewPos,
                            (flying && !shotCam) || warming || hideHud || dashNow || !sim.stealthEnabled || tt); // (nobody to hide from in the time game)
        renderer.screenEffects = (flying && !shotCam) || warming || titleShot ? redline::ScreenEffects{} : bodyView.screenEffects(sim, dt);
        if (!((flying && !shotCam) || warming || titleShot))
            moments.apply(renderer.screenEffects, settings.reduceMotion);
        if (!((flying && !shotCam) || warming || titleShot))
            death.screenEffects(renderer.screenEffects, settings.reduceMotion);
        // The world behind the pause menu, its screens and the weapon grid: heavily blurred, with a little colour fringing.
        if (const float bd = std::max(frontEnd.backdrop(), weaponGrid.backdrop()); bd > 0.0f && !titleShot) {
            renderer.screenEffects.backdrop = std::max(renderer.screenEffects.backdrop, bd);
            if (!settings.reduceMotion)
                renderer.screenEffects.fringe = std::max(renderer.screenEffects.fringe, 0.12f * bd);
        }
        if (vehicleMenu.open() || combatView.wheelOpen()) {
            // Behind the menu the world goes soft and dark at the edges, as fast as it slows.
            const float k = std::clamp((1.0f - wheelSlow) / 0.9f, 0.0f, 1.0f);
            renderer.screenEffects.blur = std::max(renderer.screenEffects.blur, 3.3f * k); // about 20 px at 1080p
            renderer.screenEffects.vignette = std::max(renderer.screenEffects.vignette, 0.55f * k);
        }
        if (phoneCamNow) {
            // The camera's filter, live: what you see is what the photo gets.
            const auto& fl = sandbox::phone::photoFilters()[size_t(
                std::clamp(phone.camera().filter, 0, int(sandbox::phone::photoFilters().size()) - 1))];
            redline::ScreenEffects& fx = renderer.screenEffects;
            fx.desaturate = std::max(fx.desaturate, fl.desaturate);
            fx.vignette = std::max(fx.vignette, fl.vignette);
            if (fl.tintAmount > 0.0f) {
                fx.tint = glm::vec3(float((fl.tint >> 16) & 255u), float((fl.tint >> 8) & 255u), float(fl.tint & 255u)) / 255.0f;
                fx.tintAmount = std::max(fx.tintAmount, fl.tintAmount);
            }
        }
        {
            // Flying through cloud: water beads on the lens (or windscreen) and streaks back (clouds C4).
            static sandbox::weather::LensWater lensWater;
            static glm::vec3 lastLensPos = viewPos;
            const float moved = glm::length(viewPos - lastLensPos); // a jump to another world or place isn't speed
            const float speed = dt > 0.0f && moved < 500.0f ? moved / dt : 0.0f;
            lastLensPos = viewPos;
            lensWater.update(sim.clouds().densityAt(viewPos), std::min(speed, 300.0f), dt);
            if (opt.lensWater >= 0.0f) {
                lensWater.water = opt.lensWater;
                lensWater.streak = opt.lensStreak;
            }
            if (!warming && !titleShot) {
                renderer.screenEffects.lensWater = lensWater.water;
                renderer.screenEffects.lensStreak = lensWater.streak;
            }
        }
        if (dashNow && !panelNow)
            stopView.screenEffects(renderer.screenEffects,
                                   std::chrono::duration<float>(std::chrono::steady_clock::now() - hudClock).count());
        huntingView.besideMinimap = mapUi->minimapShown();
        huntingView.drawHud(renderer, size, sim, chasing ? glm::radians(chase.yaw) : follow.yawRadians(),
                            view.projection * view.view, !flying && !chasing && follow.scope > 0.85f,
                            flying || warming || shotCam || hideHud || dashNow);
        // Sounds you can see: captions and direction marks for gunfire, horns, crashes, blasts; and the gamepad's rumble.
        std::vector<sandbox::HornEvent> horns = sim.takeHorns();
        std::vector<sandbox::CrashEvent> crashes = sim.cars().takeCrashes();
        {
            sandbox::ui::Captions& cap = frontEnd.captions();
            cap.update(dt, viewPos, viewFwd);
            const auto& recent = sim.noise().recent;
            const glm::vec3 me = sim.player().feet();
            for (const sandbox::combat::Gunshot& g : recent) {
                if (g.time <= lastShotTime)
                    continue;
                const bool mine = glm::length(g.position - sim.noise().shooterPosition) < 2.5f;
                if (!mine && glm::length(g.position - me) < g.loudness)
                    cap.sound(sandbox::ui::Captions::Sound::Gunfire, g.position);
                if (mine && settings.vibration && g.weapon != sandbox::combat::WeaponClass::Melee)
                    window.rumble(0.25f * settings.vibrationStrength, 0.55f * settings.vibrationStrength, 0.08f);
            }
            if (!recent.empty())
                lastShotTime = recent.back().time;
            (void)shotsHeard;
            for (const sandbox::HornEvent& h : horns)
                if (glm::length(h.position - me) < 120.0f)
                    cap.sound(sandbox::ui::Captions::Sound::Horn, h.position);
            for (const sandbox::CrashEvent& c : crashes) {
                if (c.involvesPlayer) {
                    trauma.add(std::clamp(c.speed / 30.0f, 0.0f, 0.8f));
                    if (c.carA != 0 && c.carB != 0 && c.speed > 18.0f)
                        beats.event(sandbox::ActionBeats::Kind::Ram, c.position, 0.0f);
                }
                if (c.speed > 4.0f && glm::length(c.position - me) < 150.0f)
                    cap.sound(sandbox::ui::Captions::Sound::Crash, c.position, c.glass ? "Glass breaking" : "");
                if (c.involvesPlayer && settings.vibration)
                    window.rumble(std::min(1.0f, c.speed / 15.0f) * settings.vibrationStrength, 0.3f * settings.vibrationStrength, 0.25f);
            }
            if (in.blast) {
                cap.sound(sandbox::ui::Captions::Sound::Explosion, sim.player().feet() + viewFwd * 4.0f);
                if (settings.vibration)
                    window.rumble(1.0f * settings.vibrationStrength, 0.8f * settings.vibrationStrength, 0.45f);
            }
        }
        drawLap("dl: HUD");
        // The minimap (or, while it's open, the full map), on top of the rest of the HUD.
        {
            sandbox::map::MapLive live;
            const sandbox::Car* car = sim.playerCar();
            const glm::vec3 at = flying && !shotCam ? camera.position : car ? car->current.position : sim.player().feet();
            live.player = {at.x, at.z};
            // In the vehicle showroom (off the map, over the lake) the minimap showed only blank water (vvslov 12-26):
            // it shows where *Leave the showroom* takes you back to, with the hall marked there.
            if (vehicleShowroom.isOpen() && vehicleShowroom.contains(at)) {
                glm::vec3 back = showroomReturn;
                if (!showroomReturnSet) { // (started in it: Leave goes to the game's start spot)
                    glm::vec3 target;
                    world.world->findSpawn(back, target);
                }
                live.player = {back.x, back.z};
                sandbox::map::MapBlip mb;
                mb.at = live.player;
                mb.letter = 'S';
                mb.colour = {0.95f, 0.75f, 0.25f, 1.0f};
                mb.label = "VEHICLE SHOWROOM (you leave here)";
                live.blips.push_back(mb);
            }
            if (car) {
                const glm::vec3 f = car->current.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
                live.heading = {f.x, f.z};
                live.speed = glm::length(car->vehicle->state().velocity);
                live.driving = true;
            } else if (flying) {
                live.heading = {viewFwd.x, viewFwd.z};
            } else {
                live.heading = {std::sin(sim.player().yaw()), std::cos(sim.player().yaw())};
            }
            live.cameraForward = {viewFwd.x, viewFwd.z};
            live.health = sim.health();
            live.showHealth = false; // (the main HUD's bars, top left)
            live.buildings3d = settings.minimap3d;
            live.metric = settings.units == sandbox::ui::Units::Metric;
            live.time = sim.time();
            for (const sandbox::story::MissionBlip& b : missions->blips()) {
                sandbox::map::MapBlip mb;
                mb.at = b.at;
                mb.route = b.route;
                mb.label = b.label;
                if (b.kind == sandbox::story::MissionBlip::Kind::Start) {
                    mb.letter = b.letter;
                } else if (b.kind != sandbox::story::MissionBlip::Kind::Destination) {
                    mb.colour = {0.35f, 0.75f, 1.0f, 1.0f};
                    mb.edge = true;
                }
                live.blips.push_back(mb);
            }
            for (const auto& g : sim.dice().games())
                if (g->phase != sandbox::dice::Game::Phase::Over &&
                    glm::length(glm::vec2(g->site.wall.x, g->site.wall.z) - live.player) < 90.0f) { // word gets round the block
                    sandbox::map::MapBlip mb;
                    mb.at = {g->site.wall.x, g->site.wall.z};
                    mb.colour = {0.90f, 0.20f, 0.22f, 1.0f};
                    mb.label = "DICE GAME";
                    live.blips.push_back(mb);
                }
            // A street event in progress: a light-blue dot while it's live (no icon over anyone).
            for (const sandbox::encounters::Encounter& e : sim.encounters().live())
                if (!e.ending && !e.route && glm::length(glm::vec2(e.at.x, e.at.z) - live.player) < 150.0f) {
                    sandbox::map::MapBlip mb;
                    mb.at = {e.at.x, e.at.z};
                    mb.colour = {0.45f, 0.78f, 1.0f, 1.0f};
                    mb.label = "SOMETHING'S HAPPENING";
                    live.blips.push_back(mb);
                }
            // Somewhere he's taking someone (a lift, a ride home, a tourist he's leading): routed on the GPS.
            for (const sandbox::encounters::Encounter& e : sim.encounters().live())
                if (!e.ending && e.route) {
                    sandbox::map::MapBlip mb;
                    mb.at = e.goal;
                    mb.colour = {0.45f, 0.78f, 1.0f, 1.0f};
                    mb.route = true;
                    mb.edge = true;
                    mb.label = e.kind == sandbox::encounters::Kind::LostTourist ? "WHERE THEY'RE GOING" : "DROP-OFF";
                    live.blips.push_back(mb);
                }
            const sandbox::WantedLevel& wl = sim.services().wanted();
            live.stars = wl.stars();
            if (live.stars > 0) {
                live.hot = wl.hot(sim.time());
                live.searchCentre = {wl.lastKnown().x, wl.lastKnown().z};
                live.searchRadius = wl.searchRadius(sim.time());
                for (const sandbox::AirUnit* air : {&sim.services().air(), &sim.services().armyAir()})
                    if (air->phase != sandbox::AirUnit::Phase::Parked)
                        live.police.push_back({air->position.x, air->position.z});
                for (const auto& u : sim.services().units()) {
                    if (u->kind != sandbox::UnitKind::Police || u->agent == 0)
                        continue;
                    for (const auto& a : sim.traffic().agents())
                        if (a->id == u->agent)
                            live.police.push_back({a->position.x, a->position.z});
                }
            }
            sandbox::map::MapInput mapIn;
            if (mapOpen) {
                mapIn.cursor = opt.hasMapCursor ? glm::vec2(opt.mapCursor[0], opt.mapCursor[1]) : window.cursorPosition();
                // The map reads the buttons themselves (the game's input is switched off meanwhile).
                using redline::Key;
                using redline::input::key;
                auto down = [&](Key a, Key b) { return window.rawDown(key(a)) || window.rawDown(key(b)) ? 1.0f : 0.0f; };
                mapIn.leftDown = window.rawDown(redline::input::mouse(redline::MouseButton::Left));
                mapIn.rightPressed = window.rawPressed(redline::input::mouse(redline::MouseButton::Right));
                mapIn.scroll = window.rawScroll();
                mapIn.pan = {down(Key::D, Key::Right) - down(Key::A, Key::Left), down(Key::S, Key::Down) - down(Key::W, Key::Up)};
                mapIn.zoom = down(Key::E, Key::E) - down(Key::Q, Key::Q);
                mapIn.waypointKey = window.rawPressed(key(Key::Enter));
                mapIn.clearKey = window.rawPressed(key(Key::Backspace));
                mapIn.rightDown = window.rawDown(redline::input::mouse(redline::MouseButton::Right));
                mapIn.view3dKey = window.rawPressed(key(Key::V));
                mapIn.recentreKey = window.rawPressed(key(Key::C));
                mapIn.markerKey = window.rawPressed(key(Key::X));
                mapIn.tabKey = window.rawPressed(key(Key::Tab));
            }
            // The pause map's frame: the clock, cash, the mission you're on.
            live.hour = float(std::fmod(sim.body().clock(), 24.0));
            live.cash = places->cash();
            {
                // The map's BRIEF page: each new mission line, hint and objective, as it comes up.
                static uint32_t briefSerial = 0;
                static std::string briefObjective, briefHint;
                if (const auto* line = missions->line(); line && line->serial != briefSerial) {
                    briefSerial = line->serial;
                    mapUi->addBrief(sandbox::map::BriefKind::Dialogue, line->who, line->text, live.hour);
                }
                if (missions->objective() != briefObjective) {
                    briefObjective = missions->objective();
                    mapUi->addBrief(sandbox::map::BriefKind::Objective, missions->current() ? missions->current()->title : "",
                                    briefObjective, live.hour);
                }
                if (missions->hint() != briefHint) {
                    briefHint = missions->hint();
                    mapUi->addBrief(sandbox::map::BriefKind::Help, "", briefHint, live.hour);
                }
            }
            if (const auto* m = missions->current()) {
                live.missionTitle = m->title;
                live.missionGiver = m->giver;
                live.objective = missions->objective();
            }
            mapUi->update(*world.world, live, places.get(), mapIn, size, dt);
            if (mapOpen && opt.mapAt >= 0 && frame >= opt.mapAt && frame < opt.mapAt + 4) {
                if (opt.mapYaw != 0.0f)
                    mapUi->setYaw(opt.mapYaw);
                mapUi->settle(); // screenshots: the tilt and the rise where they end up
            }
            const bool noSatnav = tt && !mapOpen && !sandbox::era::satnav(tt->circuits.present.year); // M still unfolds the map
            redline::profile::Scope mapScope("minimap");
            mapUi->draw(renderer.overlay, size, live, noSatnav || (flying && !shotCam) || warming || hideHud || dashNow || gearSys.lookingThrough());
        }
        // Brandt's board over everything else on screen (it has the input while it's up).
        bountyView.draw(renderer, size, 1.0f, bounty, places->cash(), story.get("standing.bail"), float(dt));
        repoView.draw(renderer, size, 1.0f, repoBoard, story.get("jobs.repo"), float(dt));
        frontEnd.captions().bottomLimit = 0.0f; // (the mission's objective and bars push it up)
        frontEnd.captions().forceSubtitles = opt.subtitles;
        if (!mapOpen) { // (the pause map covers the screen: no cutscene bars, markers or subtitles over it)
            const float missionClock = std::chrono::duration<float>(std::chrono::steady_clock::now() - hudClock).count();
            missionView.draw(*missions, renderer, size, view.projection * view.view, viewPos, missionClock,
                             (flying && !shotCam) || warming || !frontEnd.playing() || titleShot || mapOpen);
        }
        if (tt && opt.paper && !warming && !paperShown) {
            paperShown = true;
            tt->paper.setOpen(true);
            tt->paper.update(renderer, 0.0f);
            tt->paper.finish();
        }
        if (tt && tt->paper.update(renderer, float(dt)))
            phoneView.picturesLost();
        if (tt && !warming)
            tt->drawHud(sim, renderer, size, flying || hideHud || (dashNow && !panelNow));
        if (!warming && frontEnd.playing())
            death.draw(renderer, size, settings.reduceMotion);
        fightView.drawCurtain(sim, renderer, size, "SPACE");
        if (arrival.black > 0.0f)
            fightView.drawBlack(renderer, size, arrival.black, arrival.active ? "LOADING" : "");
        frontEnd.draw(renderer, size, true);
        const bool shadows = renderer.shadowsEnabled;
        renderer.shadowsEnabled = shadows && !warming;
        waveClock += dt;
        environment.time = waveClock;
        {
            // The sky where the camera is (cloud cover, the northern lights): set per frame from the time of day's own.
            // The title screen is always at dusk, with the city's lights coming on.
            redline::Environment frameEnv = environment;
            if (dayCycle && !titleShot) {
                // Seasons S11: the sun (or the moon) where it really is now.
                const float day = sim.weather().dayOfYear();
                const float hour = opt.hour >= 0.0f ? opt.hour : float(std::fmod(sim.body().clock(), 24.0));
                float lit = 0.0f;
                const glm::vec3 sun = sandbox::weather::sunDirectionAt(day, hour);
                glm::vec3 moon = sandbox::weather::moonDirectionAt(day, hour, &lit);
                const float moonUp = std::clamp((moon.y + 0.02f) / 0.12f, 0.0f, 1.0f);
                if (moon.y < 0.15f) // moon down (or low): the city's skyglow lights the night from above
                    moon = glm::normalize(glm::mix(glm::vec3(0.3f, 0.9f, -0.3f), moon, moonUp * moonUp));
                redline::Environment lit_ = redline::Environment::forSun(sun, moon);
                if (sun.y < -0.02f) // moonlight: a full moon ~4x a quarter's, none at new moon
                    lit_.sunIntensity *= glm::mix(1.0f, 0.25f + 0.85f * lit * moonUp, std::clamp((-0.02f - sun.y) / 0.1f, 0.0f, 1.0f));
                frameEnv = redline::Environment::blendLight(environment, lit_, 1.0f); // its light, everything else as set
                lightNow = frameEnv;
                if (std::abs(hour - lastLightHour) > 1.0f && std::abs(hour - lastLightHour) < 23.0f)
                    renderer.resetExposure = true; // the clock jumped (sleep, a skip): no slow fade
                lastLightHour = hour;
            }
            if (titleShot) {
                frameEnv = redline::Environment::preset(TimeOfDay::Dusk);
                frameEnv.fogDensity = environment.fogDensity;
                frameEnv.fogEnd = environment.fogEnd;
                frameEnv.time = environment.time;
            }
            {
                // The weather where the camera is (weather/): cloud, rain, the ground's water, fog,
                // storm darkness and lightning. --rain and the dev menu's Rain/Wet force their own on top.
                sandbox::weather::WeatherSystem& wx = sim.weather();
                sim.setHourOfDay(peopleHour());
                if (devMonth > 0) {
                    seasons.mode = sandbox::weather::SeasonMode::Fixed;
                    seasons.fixedDay = -1.0f;
                    seasons.fixedMonth = devMonth;
                } else if (!opt.screenshots.empty() || opt.month > 0 || opt.date >= 0.0f) {
                } else {
                    seasons.mode = sandbox::weather::SeasonMode(std::clamp(settings.seasonMode, 0, 2));
                    seasons.fastGameDaysPerSeason = settings.seasonDays;
                    seasons.fixedMonth = settings.seasonMonth + 1;
                }
                wx.setDayOfYear(seasons.dayOfYear(sim.body().clock()));
                sim.hunting().setCalendarDay(wx.dayOfYear()); // the HUD's date is the season's
                if (stormPending) {
                    stormPending = false;
                    const glm::vec3 f = sim.player().feet();
                    wx.spawnStorm({f.x, f.z}, opt.stormHere == 2 ? sandbox::weather::CellKind::Supercell : sandbox::weather::CellKind::Thunderstorm,
                                  opt.stormHere == 2 ? 0.95f : 0.8f);
                    wx.settleGround();
                }
                frameEnv.rain = titleShot ? 0.0f : rain;
                if (!titleShot) {
                    const sandbox::weather::WeatherHere here = wx.at(viewPos);
                    const float sunAbove = frameEnv.sunIntensity; // the light on the cloud tops, before the weather dims it
                    sandbox::applyWeather(here, wx.groundAt(viewPos), wx.flashAt(viewPos), frameEnv);
                    // Before road crews sealed cracks with tar (1960s on) there were no glossy
                    // tar seams to soften in the heat: the shader draws them above 0.3, so a past
                    // year's road heat stops there (the mirage pools stay, a little weaker).
                    if (const int y = world.world->settings().year; y != 0 && y < 1960)
                        frameEnv.summer.x = std::min(frameEnv.summer.x, 0.3f);
                    if (!opt.screenshots.empty() && frame + 2 == opt.screenshots.front().first) {
                        char msg[220];
                        std::snprintf(msg, sizeof msg,
                                      "Wetness: rain %.1f mm/h, surfaces %.2f, puddles %.2f, soaked in %.2f, drops on glass %.2f, drying %.2f mm/h, humidity %.0f%%",
                                      here.rainRate, frameEnv.wetness, frameEnv.rainFx.z, frameEnv.wetFx.x, frameEnv.wetFx.y, frameEnv.wetFx.z,
                                      frameEnv.wetFx.w * 100.0f);
                        redline::log::info(msg);
                    }
                    frameEnv.autumn.w = wx.leafFall();
                    {
                        // Seasons S12: the main stem dyed green for the St. Patrick's parade
                        // (the walled river reaching furthest toward the lake, from the forks out).
                        static glm::vec4 seg{0.0f};
                        static float halfWidth = 0.0f;
                        if (halfWidth == 0.0f) {
                            halfWidth = -1.0f;
                            for (const auto& r : world.world->island().rivers())
                                if (r.walled && r.points.size() >= 2 && (halfWidth < 0.0f || std::max(r.points.front().x, r.points.back().x) > std::max(seg.x, seg.z))) {
                                    seg = glm::vec4(r.points.front(), r.points.back());
                                    halfWidth = r.halfWidth;
                                }
                        }
                        const float doy = wx.dayOfYear() + float(std::fmod(peopleHour(), 24.0f)) / 24.0f;
                        const float green = opt.greenRiver >= 0.0f ? opt.greenRiver : sandbox::weather::greenRiver(sandbox::weather::yearForDay(doy), doy);
                        frameEnv.greenRiver = glm::vec4(halfWidth > 0.0f ? green : 0.0f, halfWidth, 0.0f, 0.0f);
                        frameEnv.greenSeg = seg;
                    }
                    // Winter look: the street grid, so the shaders can lay tyre ruts and
                    // kerb windrows along the real lanes of snowy streets.
                    frameEnv.cityGrid = glm::vec4(world.world->origin(), world.world->pitch(), world.world->roadWidth());
                    sandbox::applyRegionalSky(viewPos, frameEnv, &here);
                    // Volumetric clouds (clouds C1): the weather map follows the storm cells;
                    // --clouds forces one cover everywhere instead.
                    if (opt.cloudCover >= 0.0f) {
                        sim.clouds().clear(renderer);
                        frameEnv.cloudSun = sandbox::weather::CloudSky::cloudSunFor(sunAbove, frameEnv);
                    }
                    else {
                        sim.clouds().forcedBanks = opt.cloudBanks;
                        sim.clouds().forcedLowDeck = opt.lowDeck;
                        redline::profile::Scope cloudScope("clouds");
                        sim.clouds().update(wx, here, viewPos, sim.weather().geography().halfSize, dt, environment.time, sunAbove, renderer, frameEnv);
                    }
                    if (opt.cirrus >= 0.0f)
                        frameEnv.cloudCirrus = opt.cirrus; // --cirrus A
                } else {
                    sandbox::applyRegionalSky(viewPos, frameEnv);
                }
            }
            {
                // The lake and sea's waves (water/): the same ones boats and swimmers ride.
                sandbox::water::WaterSystem& wtr = sim.water();
                sim.setWaterFocus(viewPos);
                sim.cars().setView(viewPos, placeIn.viewDir); // wrecks and their pieces go only out of sight
                if (seaPending) {
                    seaPending = false;
                    const sandbox::weather::WeatherHere here = sim.weather().at(viewPos);
                    wtr.settle({here.wind.x, here.wind.z}, here.severity, viewPos);
                }
                wtr.renderAhead = blend * sandbox::Simulation::kStep;
                // Only where the wave patch is really drawn (never near a city trench,
                // below): with it on, the flat water hides itself round the camera,
                // which left the river dry wherever a trench ran close by.
                wtr.patchOn = viewPos.y < sandbox::kWaterLevel + 400.0f &&
                              !world.world->dugNear({viewPos.x, viewPos.z}, 300.0f);
                const sandbox::water::Packed pk = wtr.pack();
                for (int w = 0; w < 16; ++w)
                    frameEnv.water.waves[w] = pk.waves[size_t(w)];
                frameEnv.water.info = pk.info;
                for (int c = 0; c < 25; ++c)
                    frameEnv.water.grid[c] = pk.grid[size_t(c)];
                frameEnv.water.gridInfo = pk.gridInfo;
                frameEnv.water.look = pk.look;
                frameEnv.water.wakeInfo = {float(wtr.packWakes({viewPos.x, viewPos.z}, frameEnv.water.wakes)), 0.0f, 0.0f, 0.0f};
                if (std::getenv("REDLINE_WATER_DEBUG") && frame % 10 == 0) {
                    char line[256];
                    std::snprintf(line, sizeof line, "%s; exposure here %.2f, height %.2f m", wtr.describe().c_str(),
                                  double(wtr.exposureAt({viewPos.x, viewPos.z})), double(wtr.heightAt({viewPos.x, viewPos.z}, nullptr, wtr.renderAhead)));
                    redline::log::info(line);
                }
            }
            const bool cameraIndoors = std::any_of(renderer.indoorVolumes.begin(), renderer.indoorVolumes.end(), [&](const redline::IndoorVolume& v) {
                return glm::all(glm::greaterThanEqual(viewPos, v.box.min)) && glm::all(glm::lessThanEqual(viewPos, v.box.max));
            });
            {
                // Weather the shaders show (look step 12): the wind sways leaves and grass and slants
                // the rain; while it rains, a box of falling drops goes with the camera.
                const glm::vec3 wv = opt.wind ? opt.windVector : sandbox::windAt(viewPos, environment.time);
                frameEnv.wind = {wv.x, wv.z};
                if (cameraIndoors) { // the lamps are the same at noon and at midnight, so the exposure is too
                    frameEnv.exposure = 1.0f;
                    frameEnv.exposureKey = opt.indoorKey;
                }
                renderer.autoExposureStrength = cameraIndoors ? 0.15f : 0.65f; // ...and a dark floor doesn't wash the furniture out
                // Indoors: no rain or snow falling in the vehicle showroom, or in an aircraft's cabin round the camera
                // (the box of drops goes with the camera, through the hull).
                const sandbox::aircraft::Aircraft* aboardNow = sim.cabinAircraft() ? sim.cabinAircraft() : sim.seatAircraft();
                if (vehicleShowroom.contains(viewPos) || (aboardNow && sim.aircraft().insideCabin(*aboardNow, viewPos, 0.3f))) {
                    frameEnv.rain = 0.0f;
                    frameEnv.snow = glm::vec4(0.0f);
                }
                if (frameEnv.rain > 0.0f) {
                    frameEnv.cloudCover = std::max(frameEnv.cloudCover, 0.55f + 0.25f * frameEnv.rain);
                    if (!cameraIndoors) // no drops in the living room
                        instances.push_back({rainDrops.get(), glm::mat3(1.0f), viewPos,
                                         glm::vec4(0.10f + 0.14f * frameEnv.rain, 0.0f, 0.0f, 32.0f + 256.0f)});
                    // Winter look: falling snow also fills the distance (a wider box of flakes only).
                    if (frameEnv.snow.w > 0.3f && !cameraIndoors)
                        instances.push_back({rainDrops.get(), glm::mat3(1.0f), viewPos,
                                             glm::vec4((0.05f + 0.08f * frameEnv.rain) * frameEnv.snow.w, 0.0f, 3.5f, 32.0f + 256.0f)});
                }
            }
            if (poisonPuff) {
                const glm::vec3 f = viewFwd, r = glm::normalize(glm::cross(f, glm::vec3(0, 1, 0)) + glm::vec3(1e-4f, 0, 0));
                const float inf = std::numeric_limits<float>::infinity();
                instances.push_back({poisonPuff.get(), glm::mat3(1.2f), viewPos + f * 9.0f - r * 2.2f,
                                     glm::vec4(0.8f, 0.6f, 1e30f, 32.0f + 512.0f)}); // a flame past half-float range
                instances.push_back({poisonPuff.get(), glm::mat3(1.4f), viewPos + f * 9.0f + r * 2.2f,
                                     glm::vec4(0.9f, 2.0f, inf, 32.0f + 256.0f)}); // billow smoke, fire glow +Inf
            }
            if (opt.aurora >= 0.0f) frameEnv.aurora = opt.aurora;
            if (opt.cloudCover >= 0.0f) frameEnv.cloudCover = opt.cloudCover;
            if (!opt.grade) frameEnv.grade = redline::ColorGrade{};
            if (!opt.strongColours) { // gentler than the grades were made: a red sofa keeps all three channels
                // Indoors the darks stay down, or mahogany and dark leather come out pale and pink.
                frameEnv.grade.contrast *= cameraIndoors ? 0.95f : 0.866f;
                if (cameraIndoors)
                    frameEnv.grade.midGrey *= 0.95f;
                frameEnv.grade.saturation *= 0.86f;
                frameEnv.grade.sCurve *= cameraIndoors ? 1.0f : 0.55f;
            }
            if (!titleShot)
                sandbox::applyCloudFog(viewPos, frameEnv); // fog follows the clouds: grey skies, low cloud, ground mist
            if (!opt.furnish.empty() || !opt.furnishFile.empty())
                for (const auto& [at, file] : opt.screenshots)
                    if (at >= frame && at < frame + 10)
                        renderer.resetExposure = true; // a picture of the furniture: at its settled exposure
            for (const auto& [at, file] : opt.screenshots)
                if (at == frame) {
                    // Reflections fill in over the first frames after a cut (a couple of probe faces a frame):
                    // a shot due before they're all in waits a frame, and the shots after it with it.
                    static int probeWaits = 0;
                    if (!renderer.probeReadyFor(view.position) && probeWaits < 8) {
                        ++probeWaits;
                        for (auto& later : opt.screenshots)
                            if (later.first >= frame)
                                ++later.first;
                        if (opt.frames >= 0)
                            ++opt.frames;
                        break;
                    }
                    renderer.screenshotPath = file;
                }
            drawLap("dl: map, menus");
            redline::profile::add("draw list", std::chrono::duration<double, std::milli>(redline::profile::Clock::now() - drawListStart).count());
            redline::profile::Scope renderScope("render");
            if (renderer.occlusionCulling) {
                cityOccluders.collect(*world.world, streamer, view.position, renderer.occluders);
                // Indoors: the walls, floor and ceiling round the rooms in view hide the street,
                // the next buildings and the floors above and below (windows and open doors left clear).
                if (interiorSys && interiorSys->viewInside() && !std::getenv("REDLINE_NO_PORTALS"))
                    interiorSys->viewOccluders(view.position, 64, renderer.occluders);
            }
            // Depth of field: aiming on foot focuses on what's under the crosshair and softens the
            // background a little (scopes keep their own look); --dof forces it for screenshots.
            {
                redline::DepthOfField& dof = renderer.depthOfField;
                const float aim = follow.aimZoom * (1.0f - follow.scope);
                if (opt.dofFocus > 0.0f) {
                    dof = {true, opt.dofFocus, opt.dofAperture, 1.0f};
                } else if (cinematic && settings.depthOfField && cinema.blurPixels() > 0.2f) {
                    dof = {true, cinema.focusDistance(), cinema.blurPixels(), 1.0f}; // the shot's lens
                } else if (settings.depthOfField && aim > 0.05f && !freeCamera && !chasing) {
                    const glm::vec3 from = viewPos + viewFwd * 1.5f;
                    const redline::physics::RayHit hit = sim.physics().castRay(from, from + viewFwd * 400.0f, false);
                    const float want = hit.hit ? std::max(1.5f + hit.fraction * 400.0f, 2.0f) : 400.0f;
                    aimFocus = dof.enabled ? aimFocus + (want - aimFocus) * (1.0f - std::exp(-10.0f * dt)) : want;
                    dof = {true, aimFocus, 3.5f * aim, 0.0f};
                } else {
                    dof.enabled = false;
                }
            }
            // Cutscenes look shot on film: a little grain even with the setting off.
            renderer.display.filmGrain = std::max(settings.filmGrain, 0.22f * cinema.cutscene());
            // Frame Generation only while the world is on screen and moving.
            renderer.gameFrames = !paused && frontEnd.playing();
            // Teo's body, posed on its task thread meanwhile (CpuBody.h), as late as
            // possible so the rest of the draw list overlaps it: hand it to the graphics card.
            if (teoDraw.pending) {
                teoDraw.pending = false;
                const auto waitFrom = redline::profile::Clock::now();
                teoBody.wait();
                const auto uploadFrom = redline::profile::Clock::now();
                redline::profile::add("dl: Teo: waiting for his job", std::chrono::duration<double, std::milli>(uploadFrom - waitFrom).count());
                redline::profile::add("dl: Teo: his job (on its own thread)", teoBody.ms);
                if (!teoDraw.mesh->tracksMotion())
                    teoDraw.mesh->trackMotion(); // his skin and clothes stay sharp as they move
                teoDraw.mesh->updatePackedVertices(teoBody.packed, teoBody.bounds);
                instances.push_back({teoDraw.mesh, glm::mat3(1.0f), teoDraw.anchor});
                instances.back().params.w = 32768.0f; // skinned on the CPU: lit and shadowed as a person (Renderer.h)
                if (playerShadowMesh && !teoBody.standInVertices.empty()) {
                    playerShadowMesh->updateVertices(teoBody.standInVertices, teoBody.bounds);
                    instances.back().shadowMesh = playerShadowMesh.get();
                }
                if (teoDraw.ink) {
                    const sandbox::TattooMesh& ink = playerLight ? playerLodTattoos : playerTattoos;
                    teoDraw.ink->updateVertices(ink.mesh.vertices, teoBody.tattooBounds);
                    instances.push_back({teoDraw.ink, glm::mat3(1.0f), teoDraw.anchor});
                }
                redline::profile::add("dl: Teo: upload", std::chrono::duration<double, std::milli>(redline::profile::Clock::now() - uploadFrom).count());
            }
            // The vehicle showroom is a lit hall off the map with no windows: the clock outside must not
            // reach it. It took the time of day's exposure target (0.45 at noon, 0.12 at night) and its
            // fog (the evening sky's colour over the hall's 100+ m), so over a long session it went
            // steadily darker and redder as night fell outside: vvslov's 12-26 playtest, 19:20-21:55,
            // put down to the explosions going off at the time.
            if (vehicleShowroom.contains(viewPos)) {
                frameEnv.exposureKey = std::max(frameEnv.exposureKey, 0.42f);
                frameEnv.exposure = std::min(frameEnv.exposure, 1.2f);
                frameEnv.fogDensity = 0.0f;
                frameEnv.fogEnd = 0.0f;
            }
            // Smoke, steam, dust and flames never fill the screen (playtest 12-21: fire smoke and puffs
            // pressed against the lens hid everything): a see-through puff fades out as the camera comes
            // within a few metres of its edge, the way GTA and RDR2 fade particles at the near plane.
            for (redline::MeshInstance& in : instances) {
                const int flags = int(in.params.w);
                if (!in.mesh || in.mesh == rainDrops.get() || !(flags & 32) || !(flags & (256 | 512)) || !in.mesh->bounds().valid())
                    continue;
                const redline::Bounds& b = in.mesh->bounds();
                const float scale = std::max({glm::length(in.rotation[0]), glm::length(in.rotation[1]), glm::length(in.rotation[2])});
                const float radius = 0.5f * glm::length(b.max - b.min) * scale;
                if (radius > 8.0f)
                    continue; // a whole smoke column or wall of fire: only its own puffs fade
                const glm::vec3 centre = in.position + in.rotation * (0.5f * (b.min + b.max));
                float edge = glm::length(centre - viewPos) - radius;
                if (flags & 32768) {
                    // A baked flipbook card is flat: how far the camera is from the card itself, not from
                    // the sphere round it (a tall smoke card's sphere reached the camera from metres away
                    // and faded the whole column out).
                    const glm::mat3 inv = glm::inverse(in.rotation);
                    const glm::vec3 local = inv * (viewPos - in.position);
                    const glm::vec3 nearest = in.position + in.rotation * glm::clamp(local, b.min, b.max);
                    edge = glm::length(nearest - viewPos);
                }
                const float t = std::clamp((edge - 0.4f) / 2.6f, 0.0f, 1.0f);
                in.params.x *= t * t * (3.0f - 2.0f * t);
            }
            // And all of them together stay within a GPU budget of overdraw (fx/EffectBudget.h).
            effectBudget = sandbox::fx::budgetEffects(instances, viewPos, 1.0f / std::max(view.projection[1][1], 1e-3f),
                                                      size.y > 0 ? float(size.x) / float(size.y) : 16.0f / 9.0f,
                                                      sandbox::fx::kEffectScreens,
                                                      -glm::vec3(view.view[0][2], view.view[1][2], view.view[2][2]));
            sandbox::fx::steerEffectDetail(effectBudget.coverage); // (fewer puffs and flame cards next frame if over)
            if (!renderer.screenshotPath.empty()) // (with each --screenshot: what the effects cost in that frame)
                std::printf("[redline] Effects: %zu see-through, %zu dropped, %.2f screens of cover (%.2f kept), effect detail %.2f\n",
                            effectBudget.puffs, effectBudget.dropped, double(effectBudget.coverage), double(effectBudget.kept),
                            double(sandbox::fx::effectDetail()));
            {
                // In a car, or at its open door, the exposure opens up further, the way a camera's does when it
                // looks into a cabin from the street: the shaded leather keeps its shape instead of going black.
                // Eased over about a second each way, so walking past a parked car never makes it pump.
                // Walking about inside an RV or a coach (vehicles/WalkIn.h) is a room, not a car's dark cabin: big
                // windows, pale walls and upholstery. Opened up like a car's, its white walls, floor and sofa blew
                // out to plain white (the 12-31 Meridienne still), so it keeps the street's exposure, a touch lower.
                static const float walkInKey = std::getenv("REDLINE_WALKIN_KEY") ? float(std::atof(std::getenv("REDLINE_WALKIN_KEY"))) : 0.8f;
                if (sim.walkInCar()) {
                    cabinView = 0.0f;
                    frameEnv.exposureKey *= walkInKey;
                    frameEnv.exposure *= walkInKey;
                }
                static float cabinExposure = 0.0f;
                static double cabinClock = sim.time();
                const float cdt = float(std::clamp(sim.time() - cabinClock, 0.0, 0.25));
                cabinClock = sim.time();
                cabinExposure += (cabinView - cabinExposure) * (1.0f - std::exp(-cdt / 0.6f));
                if (opt.frames > 0)
                    cabinExposure = cabinView; // (a test run's still picture: straight there)
                static const bool cabinOff = std::getenv("REDLINE_NO_CABIN_EXPOSURE") != nullptr; // (to compare)
                const float e = cabinOff ? 0.0f : cabinExposure * cabinExposure * (3.0f - 2.0f * cabinExposure);
                // (round 10: at arm's length in a shaded footwell 2.5 stops still left the new grain and print black)
                renderer.autoExposureStrength = 0.65f + 0.23f * e;
                renderer.autoExposureRange = 1.6f + 1.2f * e;
                // and the local exposure lifts the cabin's shade more (its darks squeezed toward middle grey), the
                // way an eye settles in a car: the settings' own level stays the base it works from
                static float shadowBase = renderer.localShadowContrast, shadowSet = -1.0f;
                if (renderer.localShadowContrast != shadowSet)
                    shadowBase = renderer.localShadowContrast; // (the settings changed it)
                renderer.localShadowContrast = shadowSet = shadowBase * (1.0f - 0.25f * e);
            }
            if (textureUse.ready() && frame % 2 == 0) {
                redline::profile::Scope useScope("textures: wanted mips");
                textureUse.note(drawList, instances, view, size, opt.textureUseBias, window.time());
                renderer.wantTextureMips(textureUse.wanted(), vram.known() ? vram.headroomMB() : 0.0);
            }
            loading.cover(); // the first frames: still the loading screen on top (LoadingScreen.h)
            renderer.render(drawList, instances, view, frameEnv, size);
            loading.covered();
            if (opt.interior >= 0 && (frame == 7 || frame == 8)) {
                const redline::RenderStats& rs = renderer.stats();
                std::printf("[redline] Render: %.0fk tris in %zu meshes, %zu culled, %zu occluded (%.0fk tris), clusters %zu of %zu drawn "
                            "(%zu occluded), %zu occluders\n",
                            double(rs.triangles) / 1000.0, rs.meshesDrawn, rs.meshesCulled, rs.meshesOccluded,
                            double(rs.trianglesOccluded) / 1000.0, rs.clustersDrawn, rs.clustersTested, rs.clustersOccluded, rs.occluders);
            }
            benchReport.frame(renderer.stats(), instances.size() + drawList.size());
            // A photo was taken this frame: into the gallery, and onto the disk (in the background).
            static uint64_t photosSaved = 0;
            if (renderer.capture.serial != photosSaved && !renderer.capture.rgba.empty() && pictureWanted) {
                // A save's picture (the capture stays for a photo taken the same frame).
                redline::image::Rgba frameNow;
                frameNow.width = renderer.capture.width;
                frameNow.height = renderer.capture.height;
                frameNow.pixels = std::move(renderer.capture.rgba);
                const redline::image::Rgba pic = sandbox::save::makeThumb(frameNow);
                renderer.capture.rgba = std::move(frameNow.pixels);
                if (pictureForPause)
                    pausePicture = pic;
                redline::log::info("Save picture taken (" + std::to_string(pic.width) + " x " + std::to_string(pic.height) + ")");
                for (const sandbox::save::SlotId slot : picturesFor)
                    saveWriter.writePicture(slot, pic);
                picturesFor.clear();
                pictureWanted = pictureForPause = false;
                if (!photoWanted) {
                    photosSaved = renderer.capture.serial;
                    renderer.capture.rgba.clear();
                }
            }
            if (renderer.capture.serial != photosSaved && !renderer.capture.rgba.empty()) {
                photosSaved = renderer.capture.serial;
                photoWanted = false;
                sandbox::phone::Photo p;
                p.selfie = gearPhoto ? false : phone.camera().selfie;
                p.filter = gearPhoto ? 0 : phone.camera().filter;
                gearPhoto = false;
                p.when = phoneCtx.date + ", " + sandbox::phone::clockText(phoneCtx.hour);
                p.place = sandbox::services::radioPlace(*world.world, sim.player().feet());
                redline::image::Rgba img;
                img.width = renderer.capture.width;
                img.height = renderer.capture.height;
                img.pixels = std::move(renderer.capture.rgba);
                renderer.capture.rgba.clear();
                p.file = sandbox::phone::savePhoto(std::move(img), phoneView);
                if (!p.file.empty()) {
                    phone.addPhoto(p);
                    redline::log::info("[phone] photo " + p.file + " (" + p.place + ")");
                }
            }
        }
        renderer.shadowsEnabled = shadows;

        {
            const glm::vec3 right = glm::normalize(glm::cross(viewFwd, glm::vec3(0, 1, 0)));
            // The car you're in, or the one you just left with its engine running (heard idling from outside).
            const sandbox::Car* heardCar = sim.playerCar();
            if (!heardCar && sim.lastCar() && sim.lastCar()->controls.engineRunning())
                heardCar = sim.lastCar();
            carAudio.update(heardCar, std::move(crashes), viewPos, right, horn && !paused && sim.playerCar(), dt);
            {
                // The switches: relay, buttons, windows, latches, the starter.
                const sandbox::Car* own = sim.playerCar() ? sim.playerCar() : sim.lastCar();
                auto events = sim.takeVehicleEvents();
                for (const auto& e : events)
                    if (e.kind == sandbox::vehicles::EventKind::Refused && !e.text.empty())
                        vehicleMenu.note(e.text);
                vehicleAudio.update(events, own ? &own->controls : nullptr, own ? own->current.position : viewPos,
                                    sim.playerCar() != nullptr, viewPos, right, paused, dt);
            }
            carAudio.tyres(tyreEventsThisFrame, paused ? nullptr : sim.playerCar(), viewPos, right);
            carAudio.events(std::move(horns), sim.takeServiceShots(), viewPos, right); // player's gunshots: CombatView's GunAudio
            carAudio.sirens(serviceView.sirens(sim), viewPos, right);
            {
                // One rotor voice: whichever machine is flying nearer.
                const sandbox::AirUnit& police = sim.services().air(), &guard = sim.services().armyAir();
                const bool guardNearer = guard.rotor > 0.0f &&
                                         (police.rotor <= 0.0f || glm::length(guard.position - viewPos) < glm::length(police.position - viewPos));
                const sandbox::AirUnit& air = guardNearer ? guard : police;
                const glm::vec3 to = viewPos - air.position;
                carAudio.helicopter(air.position, air.rotor, glm::dot(air.velocity, to) / std::max(glm::length(to), 1.0f), paused, viewPos, right);
            }
            {
                const sandbox::weather::GroundWater g = sim.weather().groundAt(viewPos);
                carAudio.roadWet = std::clamp(g.wet, 0.0f, 1.0f) * (1.0f - std::clamp(g.roadSnow / 2.5f, 0.0f, 1.0f));
            }
            carAudio.traffic(sim.traffic(), sim.playerCar(), viewPos, right, paused ? 0.0f : dt);
            worldAudio.update(sim, *world.world, viewPos, right, peopleHour(), paused, dt);
            {
                // The radio stations: every station's broadcast moves on; your car, the shops and kiosks play it.
                if (town == sandbox::Town::Springfield && tt && tt->circuits.present.year != gameRadioYear) {
                    gameRadioYear = tt->circuits.present.year;
                    gameRadio.setDial(sandbox::radio::RadioLibrary::shared().dial("springfield", gameRadioYear));
                } else if (town == sandbox::Town::ShyTown && worldYear != gameRadioYear) {
                    // Old Shy Town has nothing on the air: no station of today's dial plays in 1926 or 1871
                    // (no stations are listed for "shytown", so its dial is empty: "Nothing on the air").
                    gameRadioYear = worldYear;
                    gameRadio.setDial(worldYear == 0 ? sandbox::radio::RadioLibrary::shared().dial("")
                                                     : sandbox::radio::RadioLibrary::shared().dial("shytown", worldYear));
                }
                sandbox::radio::RadioInput rin;
                const sandbox::Car* rc = sim.playerCar();
                rin.inCar = rc != nullptr;
                rin.carId = rc ? rc->id : 0;
                rin.carPosition = rc ? rc->current.position : gameRadioLastCar;
                if (rc)
                    gameRadioLastCar = rc->current.position;
                rin.listener = viewPos;
                rin.right = right;
                rin.paused = paused;
                rin.context.hour = peopleHour();
                const sandbox::weather::WeatherHere wx = sim.weather().at(viewPos);
                rin.context.rain = wx.rainRate > 0.5f;
                rin.context.snow = wx.snowRate > 0.3f;
                rin.context.storm = wx.severity > 0.45f;
                rin.context.fog = wx.fog > 0.5f;
                {
                    // The news: the last few police calls, with where they were (worked out once each).
                    const auto& log = sim.policeLog();
                    if (log.size() != gameRadioNewsSeen) {
                        gameRadioNewsSeen = log.size();
                        gameRadioNews.clear();
                        for (size_t k = log.size(); k-- > 0 && gameRadioNews.size() < 8;) {
                            sandbox::radio::NewsItem n;
                            n.id = log[k].incident ? log[k].incident : uint32_t(k + 1);
                            n.what = log[k].what;
                            n.place = sandbox::services::radioPlace(*world.world, log[k].position);
                            n.callers = log[k].callers;
                            n.minutesAgo = float(log[k].time); // turned into an age below
                            gameRadioNews.push_back(std::move(n));
                        }
                    }
                    rin.context.news = gameRadioNews;
                    for (auto& n : rin.context.news)
                        n.minutesAgo = std::max(0.0f, (float(sim.time()) - n.minutesAgo) / 60.0f);
                }
                auto radios = sandbox::radio::GameRadio::worldRadios(*world.world, viewPos, gameRadio.stationCount());
                for (const auto& r : sandbox::radio::GameRadio::trafficRadios(sim.traffic(), rc, viewPos, gameRadio.library(),
                                                                               peopleHour()))
                    radios.push_back(r);
                gameRadio.update(rin, radios, paused ? 0.0f : dt);
            }
            // The title and the intro have one piece of music, the menu theme: the score stays
            // out (Sunday night playtest: the "heat" cue played under the theme, two songs at once)
            // and starts from nothing when play does.
            // It steps aside while your car radio plays, too (unless the settings say both).
            // No score in play at all (vvslov, 12-24 playtest: "the background music still needs
            // to absolutely go completely"): not in chases, fights or tension, not while exploring,
            // whatever an older settings file says. Music comes only from the world (car radios,
            // shops, bars, boomboxes, headphones) and the title's one song.
            gameMusic.enabled = false;
            gameMusic.explorePieces = false;
            if (frontEnd.showsTitle())
                gameMusic.reset();
            gameMusic.update(sim, paused, paused ? 0.0f : dt);
            boatAudio.update(sim, viewPos, right, paused, dt);
            aircraftAudio.update(sim, viewPos, right, paused);
            bikeAudio.update(sim, viewPos, right, paused);
            cityAudio.update(sim, viewPos, right, paused, dt);
            diceAudio.update(sim, viewPos, right, paused);
            poolAudio.update(barPool, viewPos, right, paused);
            poolAudio.update(barDarts, viewPos, right, paused);
            poolAudio.update(barShuffle, viewPos, right, paused);
            poolAudio.update(barDice, viewPos, right, paused);
            poolAudio.update(barCornhole, viewPos, right, paused);
            poolAudio.update(parkChess, viewPos, right, paused);
            poolAudio.update(golfRound, viewPos, right, paused);
            poolAudio.update(battingCage, viewPos, right, paused);
            poolAudio.update(raceway, viewPos, right, paused);
            poolAudio.update(skate, viewPos, right, paused);
            encounterAudio.update(sim, encounterLines, viewPos, right, paused);
            lootAudio.update(loot, paused ? 0.0f : dt, viewPos, right, paused, sim.playerCar() ? 0.35f : 1.0f);
            std::vector<sandbox::WorldAudio::Blast> blasts;
            for (const auto& e : sim.takeExplosions()) {
                blasts.push_back({e.position, e.radius, e.strength});
                // The ground its pieces land on, however high the blast (a car flung up by the one before it
                // goes up in the air: an 8 m ray found nothing there, and its pieces "landed" 0.6 m under it,
                // hanging in the sky). Nothing under it at all: they fall out of sight.
                const redline::physics::RayHit ground =
                    sim.physics().castRay(e.position + glm::vec3(0.0f, 0.5f, 0.0f), e.position - glm::vec3(0.0f, 300.0f, 0.0f), true);
                explosionFx.add(e.position, e.radius, e.strength, ground.hit ? ground.point.y : e.position.y - 300.0f, float(sim.time()), e.vehicle);
                trauma.felt(e.position, viewPos, std::clamp(0.35f + e.radius / 10.0f, 0.3f, 1.0f), e.radius * 12.0f + 30.0f);
                beats.event(sandbox::ActionBeats::Kind::Blast, e.position, e.radius);
            }
            worldAudio.explosions(blasts, viewPos, right, paused ? 0.0f : dt);
            {
                const float doy = sim.weather().dayOfYear();
                worldAudio.fireworks(fireworks, sandbox::weather::Fireworks::neighbourhoodBusy(doy, float(std::fmod(peopleHour(), 24.0f)), sandbox::weather::yearForDay(doy)),
                                     sim.playerCar() ? 0.45f : 1.0f, viewPos, right, paused);
            }
            std::vector<sandbox::WorldAudio::Crumble> crumbles;
            for (const auto& e : destructionEvents) {
                using K = sandbox::destruction::DestructionEvent::Kind;
                if (e.kind == K::Wake || e.kind == K::FireStart || e.kind == K::SmokeAlarm || e.kind == K::Flashover ||
                    e.kind == K::FireOut)
                    continue; // (fire is heard through WorldAudio's fire loops)
                if (e.kind == K::Collapse) {
                    trauma.felt(e.position, viewPos, 0.6f, 120.0f);
                    beats.event(sandbox::ActionBeats::Kind::Collapse, e.position, std::max(e.size, 6.0f));
                } else if (e.kind == K::Land && e.size > 2000.0f) {
                    trauma.felt(e.position, viewPos, 0.12f, 30.0f);
                }
                const int kind = e.kind == K::Creak ? 0 : e.kind == K::Snap ? 1 : e.kind == K::Smash ? 2 : e.kind == K::Land ? 3
                               : e.kind == K::GlassOut ? 5 : e.kind == K::Splash ? 6 : e.kind == K::GlassBreak ? 7
                               : e.kind == K::SteelGroan ? 9 : e.kind == K::SteelSnap ? 10 : e.kind == K::SteelLand ? 11 : 4;
                const bool wood = e.mat == sandbox::destruction::StructMat::WoodFrame || e.mat == sandbox::destruction::StructMat::Roof;
                crumbles.push_back({kind, e.position, e.size, wood});
            }
            // Street furniture a car snapped off: kind 8 (size = how fast it was hit).
            for (const sandbox::destruction::PropKnockEvent& e : sim.takePropKnockEvents())
                crumbles.push_back({8, e.position, e.speed, false});
            worldAudio.destruction(crumbles, viewPos, right, paused ? 0.0f : dt);
            worldAudio.stormDamage(stormEvents, viewPos, right);
            worldAudio.tornadoEvents(tornadoEvents, viewPos, right);
            std::vector<sandbox::fuel::FuelEvent> fuelEvents = sim.takeFuelEvents();
            for (const sandbox::fuel::FuelEvent& e : fuelEvents) {
                using FK = sandbox::fuel::FuelEvent::Kind;
                if (e.kind == FK::Bleve) {
                    trauma.felt(e.position, viewPos, 1.0f, 600.0f);
                    beats.event(sandbox::ActionBeats::Kind::Bleve, e.position, 30.0f);
                } else if (e.kind == FK::CylinderRocket) {
                    trauma.felt(e.position, viewPos, 0.35f, 80.0f);
                } else if (e.kind == FK::Ignite || e.kind == FK::CanopyDown) {
                    trauma.felt(e.position, viewPos, e.kind == FK::Ignite ? 0.2f : 0.3f, e.kind == FK::Ignite ? 40.0f : 60.0f);
                }
            }
            worldAudio.fuel(std::move(fuelEvents), viewPos, right);
            sim.takeConstructionEvents(); // (the site loops follow the sites themselves)
            worldAudio.construction(sim.construction(), sim.body().clock(), viewPos, right, paused);
            {
                redline::neon::DrawContext nc;
                nc.viewPos = viewPos;
                nc.time = environment.time;
                nc.hour = peopleHour();
                nc.power = [&](glm::vec2 p) { return sim.grid().power(p); };
                worldAudio.neon(neonSigns.noisyTubes(nc, 30.0f), viewPos, right, paused);
            }
            {
                const float rate = sim.radiationRate();
                const bool dosimeter = rate > 1.0e-6f || sim.radiationDose() > 1.0e-4f ||
                                       (sim.hasReactor() && int(sim.reactor().ecl()) >= int(sandbox::nuclear::Ecl::Alert));
                worldAudio.nuclear(sim, viewPos, right, dosimeter, rate, paused, paused ? 0.0f : dt);
            }
            if (places && !paused) {
                worldAudio.doors(*places, viewPos, right, dt);
                worldAudio.placeSounds(places->takeSounds(), viewPos, right);
            }
        }
        for (const sandbox::PoliceCall& call : sim.takePoliceCalls()) {
            const std::string where = placeName(*world.world, call.position);
            if (call.callers == 1)
                policeMessage = "Police called: " + call.what + " (" + where + ")";
            else
                policeMessage = "Police called: " + call.what + " (" + std::to_string(call.callers) + " callers)";
            policeMessageTime = 10.0f;
            if (call.callers == 1 || call.callers % 5 == 0)
                redline::log::info(policeMessage);
        }

        {
            redline::profile::Scope presentScope("present");
            window.endFrame();
        }
        frontEnd.dev().recordFrame(rawDt * 1000.0f);
        liveStats.frame(rawDt * 1000.0f);
        if (liveStats.due(now)) {
            sandbox::LiveWorldStats w;
            const redline::StreamerStats st = streamer.stats();
            const sandbox::TrafficStats ts = sim.traffic().stats();
            w.chunks = st.chunksLoaded;
            w.chunkMegabytes = float(st.gpuMegabytes);
            w.streamHoles = st.holes;
            w.streamHoleFrames = st.holeFrames;
            w.streamUploadWorstMs = uploadWorstThisSecond;
            uploadWorstThisSecond = 0.0f;
            w.streamWaitingCopies = st.waitingForCopy;
            w.streamCacheMB = st.cacheMegabytes;
            w.streamDetailScale = st.detailScale;
            w.speedKmh = st.speed * 3.6f;
            w.effectPuffs = effectBudget.puffs;
            w.effectDropped = effectBudget.dropped;
            w.effectScreens = effectBudget.kept;
            w.effectDetail = sandbox::fx::effectDetail();
            w.people = int(sim.pedestrians().people().size());
            w.cars = ts.physics + ts.ghosts;
            w.carsPhysics = ts.physics;
            w.bodies = sim.physics().bodyCount();
            w.activeBodies = sim.physics().activeBodyCount();
            w.inCar = sim.playerCar() != nullptr;
            w.player = w.inCar ? sim.playerCar()->current.position : sim.player().feet();
            w.camera = liveCamera;
            w.headingDeg = glm::degrees(std::atan2(liveForward.x, -liveForward.z));
            if (w.headingDeg < 0.0f)
                w.headingDeg += 360.0f;
            w.stressTest = stressName;
            w.stressSeconds = stressName.empty() ? 0.0f : float(now - stressStart);
            w.meshesUploaded = secondUploads.meshes;
            w.uploadMegabytes = float(double(secondUploads.bytes) / (1024.0 * 1024.0));
            secondUploads = {};
            liveStats.write(now, renderer.stats(), w);
            // The video memory breakdown in the log: at 10 s, then every 30 s, and whenever the total
            // (on the card + moved out to system RAM) climbs 200 MB past its last report.
            {
                static double nextBreakdown = 10.0;
                static float reportedMB = 0.0f;
                const redline::RenderStats& rs = renderer.stats();
                const float totalMB = rs.gpuMemoryMB + rs.gpuSystemMemoryMB;
                if (now >= nextBreakdown || totalMB > reportedMB + 200.0f) {
                    nextBreakdown = now + 30.0;
                    reportedMB = totalMB;
                    redline::log::info(sandbox::videoMemoryBreakdown(rs) + ". Vehicles: " + vehicleMemory.summary());
                    if (textureUse.ready())
                        redline::log::info("Texture use: " + textureUse.line() + ". Streamed: " +
                                           std::to_string(rs.topMipSets) + " sets' top mips on the card (" +
                                           std::to_string(int(rs.topMipMB)) + " MB of pool), " +
                                           std::to_string(rs.topMipLoading) + " loading");
                }
            }
        }
        // Frame rate limit (settings).
        if (settings.frameCap > 0 && opt.frames < 0 && opt.benchPath.empty()) {
            const double until = now + 1.0 / double(settings.frameCap);
            while (window.time() < until - 0.0015)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            while (window.time() < until) {
            }
        }

        // --- Status in the title bar ---
        fpsTimer += dt;
        policeMessageTime = std::max(0.0f, policeMessageTime - dt);
        ++fpsFrames;
        if (fpsTimer >= 0.5) {
            const redline::StreamerStats st = streamer.stats();
            const redline::RenderStats& rs = renderer.stats();
            char vram[64] = "";
            if (rs.gpuBudgetMB > 0.0f)
                std::snprintf(vram, sizeof vram, "  |  VRAM %.0f / %.0f MB", double(rs.gpuMemoryMB), double(rs.gpuBudgetMB));
            char mode[160];
            if (flying)
                std::snprintf(mode, sizeof mode, "fly camera %.0f m/s", double(camera.speed));
            else if (const sandbox::Car* car = sim.playerCar()) {
                const sandbox::CarDesign& d = sandbox::carCatalogue()[size_t(car->model)];
                const auto& vs = car->vehicle->state();
                std::snprintf(mode, sizeof mode, "%s %s, %.0f km/h, gear %s, %.0f rpm%s", d.make.c_str(), d.model.c_str(),
                              double(std::abs(vs.forwardSpeed) * 3.6f), gearName(vs.gear).c_str(), double(vs.rpm),
                              car->damage > 0.05f ? (car->damage > 0.5f ? ", wrecked" : ", dented") : "");
            } else {
                const glm::vec3 v = sim.player().velocity();
                std::snprintf(mode, sizeof mode, "%s, %.1f m/s", sim.player().stateName(),
                              double(glm::length(glm::vec2(v.x, v.z))));
            }
            const sandbox::TrafficStats ts = sim.traffic().stats();
            std::string weaponNote;
            if (sim.combat().current() != sandbox::combat::WeaponId::Fists && !sim.playerCar())
                weaponNote = std::string(sim.combat().aiming() ? ", aiming the " : ", holding the ") +
                             sandbox::combat::weaponInfo(sim.combat().current()).name;
            char title[600];
            std::snprintf(title, sizeof title,
                          "%s (%s)  |  %.0f FPS  |  %s  |  %s%s  |  %d cars, %zu people  |  %zu chunks (%.0f MB), "
                          "%zu loading%s  |  %.1fk triangles%s%s%s",
                          timeTravel ? "Redline Time Travel" : "Redline Sandbox", apiName, fpsFrames / fpsTimer, placeName(*world.world, viewPos).c_str(), mode,
                          weaponNote.c_str(), ts.physics + ts.ghosts,
                          sim.pedestrians().people().size(), st.chunksLoaded, double(st.gpuMegabytes),
                          st.queued + st.generating + st.readyToUpload, streamingFrozen ? " (FROZEN)" : "",
                          double(rs.triangles) / 1000.0, vram, policeMessageTime > 0.0f ? "  |  " : "",
                          policeMessageTime > 0.0f ? policeMessage.c_str() : "");
            std::string fullTitle = title;
            const std::string wanted = sim.services().status(sim.time());
            if (!wanted.empty())
                fullTitle += "  |  " + wanted;
            window.setTitle(fullTitle.c_str());
            frontEnd.setLocation(placeName(*world.world, flying ? camera.position : sim.player().feet()));
            {
                // The pause screen's mission card (top right) and its RESTART MISSION.
                sandbox::ui::FrontEnd::PauseMission pm;
                if (missions && missions->active() && missions->current()) {
                    const sandbox::story::Mission& m = *missions->current();
                    pm.heading = m.kind == sandbox::story::MissionKind::Story ? "ACT " + std::to_string(std::max(1, m.act))
                                                                              : std::string(sandbox::story::kindName(m.kind));
                    for (char& ch : pm.heading)
                        ch = char(std::toupper(static_cast<unsigned char>(ch)));
                    pm.title = m.title;
                    for (char& ch : pm.title)
                        ch = char(std::toupper(static_cast<unsigned char>(ch)));
                    pm.objective = missions->objective();
                    const std::string id = m.id;
                    pm.restart = [&missions, &sim, &story, id] {
                        missions->abandon(sim, story);
                        missions->goToStart(sim, id);
                        missions->start(sim, story, id);
                    };
                }
                frontEnd.setPauseMission(std::move(pm));
            }
            {
                // For crash reports: where the player was and what the game was doing.
                const glm::vec3 at = flying ? camera.position : sim.player().feet();
                char where[160];
                std::snprintf(where, sizeof where, "%s (x %.0f, y %.0f, z %.0f)", mode, double(at.x), double(at.y), double(at.z));
                redline::crash::note("Place", placeName(*world.world, at));
                redline::crash::note("Player", where + weaponNote);
                std::snprintf(where, sizeof where, "%.0f FPS, %d cars, %zu people, %zu chunks loaded, %.0f MB of meshes",
                              fpsFrames / fpsTimer, ts.physics + ts.ghosts, sim.pedestrians().people().size(),
                              st.chunksLoaded, double(st.gpuMegabytes));
                redline::crash::note("World", where);
                redline::crash::note("Frame", std::to_string(frame));
            }
            fpsTimer = 0.0;
            fpsFrames = 0;
        }

        // Test runs: note how the car is doing once a second.
        if (static const bool frameLog = std::getenv("REDLINE_FRAME_LOG") != nullptr; frameLog) {
            const redline::RenderStats& rs = renderer.stats();
            const redline::ProcessMemory pm = redline::processMemory(); // where the RAM peak happens (start-up or later)
            std::printf("[frame] %ld: %zu draws, %zuk tris, %zuk shadow tris (cascades %zuk %zuk %zuk %zuk %zuk), %zuk probe tris; "
                        "RAM %.0f MB (peak %.0f)\n",
                        long(frame), rs.drawCalls, rs.triangles / 1000, rs.shadowTriangles / 1000,
                        rs.cascadeTriangles[0] / 1000, rs.cascadeTriangles[1] / 1000, rs.cascadeTriangles[2] / 1000,
                        rs.cascadeTriangles[3] / 1000, rs.cascadeTriangles[4] / 1000, rs.probeTriangles / 1000, pm.ramMB, pm.peakRamMB);
            if (!furnitureStream.pieces().empty()) {
                const auto fs = furnitureStream.stats();
                std::printf("[frame] %ld: hand-built furniture: %d pieces on the card (%d loading), %.1f MB meshes, %d of %d texture layers, drawn %zu/%zu/%zu by detail level\n",
                            long(frame), fs.pieces, fs.loading, double(fs.meshBytes) / 1048576.0, fs.layersUsed, fs.layers, fs.drawn[0],
                            fs.drawn[1], fs.drawn[2]);
            }
            if (rs.gpuClusterMeshes > 0) // virtual geometry G2 (counted by the GPU, a few frames late)
                std::printf("[frame] %ld: GPU clusters: %zu meshes, %zu tested, %zu early + %zu late drawn, %zu off screen, %zu facing away, %zu hidden, %zuk tris\n",
                            long(frame), rs.gpuClusterMeshes, rs.gpuClustersTested, rs.gpuClustersEarly, rs.gpuClustersLate,
                            rs.gpuClustersOffScreen, rs.gpuClustersBackface, rs.gpuClustersOccluded, rs.gpuClusterTriangles / 1000);
            std::fflush(stdout);
        }
        if (opt.frames >= 0 && frame % 60 == 0)
            if (const sandbox::Car* car = sim.playerCar()) {
                const auto& vs = car->vehicle->state();
                char line[200];
                std::snprintf(line, sizeof line, "t=%.1fs %.1f km/h gear %s %.0f rpm, wheels down %d, at %.1f %.2f %.1f, damage %.2f",
                              double(frame) / 60.0, double(vs.forwardSpeed * 3.6f), gearName(vs.gear).c_str(),
                              double(vs.rpm), vs.wheelsOnGround, double(vs.position.x), double(vs.position.y),
                              double(vs.position.z), double(car->damage));
                redline::log::info(line);
            }
        if (opt.frames >= 0 && ++frame >= opt.frames)
            window.close();
        else if (opt.frames < 0)
            ++frame;
            if (!opt.crashTest.empty() && frame == 3)
                redline::crash::test(opt.crashTest);
    }

    if (textureUse.ready())
        redline::log::info("Texture use at exit: " + textureUse.line() + "\n" + textureUse.report());
    redline::log::info("At exit. " + sandbox::videoMemoryBreakdown(renderer.stats(), 30) + ". Vehicles: " + vehicleMemory.summary() +
                       ", " + std::to_string(vehicleMemory.dropped()) + " sets let go");
    places->shutdown(sim);
    benchReport.finish(apiName, renderer.deviceName());
    const redline::StreamerStats st = streamer.stats();
    char report[256];
    std::snprintf(report, sizeof report,
                  "Frames: %ld, slowest %.1f ms, %ld slower than 30 FPS. Streaming: slowest update %.2f ms, %zu chunks "
                  "(%.0f MB) loaded at exit. Last place: %s",
                  frame, worstFrameMs, slowFrames, double(st.worstUpdateMs), st.chunksLoaded, double(st.gpuMegabytes),
                  placeName(*world.world, flying ? camera.position : sim.player().feet()).c_str());
    redline::log::info(report);
    // What the session cost in memory: CI prints it for every scene, so a feature's cost shows.
    {
        const redline::ProcessMemory pm = redline::processMemory();
        if (peakGpuMB > 0.0)
            std::snprintf(report, sizeof report,
                          "Memory: RAM peak %.0f MB (%.0f MB at exit, %.0f MB committed). Video memory peak %.0f MB of a %.0f MB budget",
                          pm.peakRamMB, pm.ramMB, pm.committedMB, peakGpuMB, double(renderer.stats().gpuBudgetMB));
        else
            std::snprintf(report, sizeof report, "Memory: RAM peak %.0f MB (%.0f MB at exit, %.0f MB committed). Video memory not reported",
                          pm.peakRamMB, pm.ramMB, pm.committedMB);
        redline::log::info(report);
    }
    // How long the background threads spent building chunks (what baking them would save).
    static const char* const kLayerNames[] = {"detailed", "mid", "far", "interiors"};
    for (size_t l = 0; l < 4; ++l)
        if (st.built[l] > 0) {
            std::snprintf(report, sizeof report, "Chunk builds, %s: %zu, %.1f ms each on average, %.2f MB each", kLayerNames[l],
                          st.built[l], st.buildMs[l] / double(st.built[l]), st.builtMegabytes[l] / double(st.built[l]));
            redline::log::info(report);
        }
    return 0;
}

} // namespace

int redlineMain(int argc, char** argv, bool timeTravel)
{
    // A crash's helper copy of the game: write the crashed one's dump, nothing else.
    if (const int dumped = redline::crash::runDumpHelper(argc, argv); dumped >= 0)
        return dumped;
    if (timeTravel && !std::getenv("REDLINE_SAVE_DIR")) {
        // Its own slots, beside the crime game's.
        const std::string dir = (std::filesystem::path(sandbox::story::saveDirectory()).parent_path() / "saves-timetravel").string();
#if defined(_WIN32)
        _putenv_s("REDLINE_SAVE_DIR", dir.c_str());
#else
        setenv("REDLINE_SAVE_DIR", dir.c_str(), 1);
#endif
    }
    // bin/logs/redline.log (the run before kept as redline-previous.log) and
    // crash reports in bin/crashes.
    {
        namespace fs = std::filesystem;
        const fs::path logs = sandbox::liveStatsFolder();
        redline::log::openFile((logs / "redline.log").string());
        const char* ci = std::getenv("CI");
        const char* noDialog = std::getenv("REDLINE_NO_CRASH_DIALOG");
        const bool dialog = !(ci && *ci) && !(noDialog && *noDialog && std::strcmp(noDialog, "0") != 0);
        redline::crash::install((logs.parent_path() / "crashes").string(), dialog);
        std::string args;
        for (int i = 1; i < argc; ++i)
            args += std::string(i > 1 ? " " : "") + argv[i];
        redline::crash::note("Command line", args.empty() ? "(none)" : args);
        const std::string previous = redline::crash::unseenReport();
        if (!previous.empty())
            redline::log::warn("The last run crashed: its report is " + previous + " (please send it)");
    }
    try {
        return run(argc, argv, timeTravel);
    } catch (const std::exception& e) {
        redline::log::error(e.what());
        const std::string report = redline::crash::reportError(e.what());
        if (!report.empty())
            redline::log::error("Report saved to " + report);
        std::fprintf(stderr, "\nPress Enter to close...");
        std::getchar();
        return 1;
    }
}
