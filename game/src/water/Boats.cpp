#include "water/Boats.h"

#include "water/BoatDeck.h"
#include "water/BoatMeshes.h"
#include "water/WaterSystem.h"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>

#include <cctype>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/mat3x3.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::water {

using redline::physics::toGlm;
using redline::physics::toJolt;

namespace {

// A hull in one line: length, beam, chine beam, transom and bow deadrise (deg),
// depth keel to gunwale, gunwale rise, keel rise at the stem, parallel body,
// bow fullness, transom width, flare.
HullShape hullOf(float length, float beam, float chine, float deadrise, float bowDeadrise, float depth, float sheerRise,
                 float stemRise, float parallel, float fullness, float transom, float flare = 1.0f)
{
    HullShape h;
    h.length = length;
    h.beam = beam;
    h.chineBeam = chine;
    h.deadrise = deadrise;
    h.bowDeadrise = bowDeadrise;
    h.depth = depth;
    h.sheerRise = sheerRise;
    h.stemRise = stemRise;
    h.parallel = parallel;
    h.bowFullness = fullness;
    h.transomBeam = transom;
    h.flare = flare;
    return h;
}

} // namespace

const std::vector<BoatDesign>& boatCatalogue()
{
    // Kaskaw's boats, each with its own hull, weight, balance, power and drive,
    // after real boats of the kind (research doc part 4). The order is BoatModel's.
    static const std::vector<BoatDesign> list = [] {
        std::vector<BoatDesign> v(static_cast<size_t>(BoatModel::Count));
        {
            // Halcyon Skua 3 (vvslov's lake work boats, 01-01; in the Wave Weasel's place): a three-seat jet ski, a supercharged
            // triple in the hull on a jet pump with a steering nozzle and a reverse bucket. No rudder: the jet IS the helm, so it
            // won't steer with the throttle off. Numbers after the three-seat touring skis its sheet follows (3.5 m, 1.25 m beam,
            // ~390 kg dry, 300 hp) and the model (3.54 m hull, 1.22 m, 23 cm draft).
            BoatDesign& d = v[size_t(BoatModel::WaveWeasel)];
            d.tuning.pressureQuadratic = 450.0f; // a fast hull runs on a sliver of water
            d.tuning.formFactor = 1.1f;
            d.name = "Skua 3";
            d.maker = "Halcyon";
            d.style = "jet ski";
            d.pack = "halcyon-skua-3";
            d.hull = hullOf(3.541f, 1.217f, 1.0f, 22.0f, 45.0f, 0.75f, 0.1f, 0.35f, 0.45f, 0.6f, 0.9f);
            d.mass = 480.0f;
            d.centreOfMass = {0.0f, 0.55f, -0.35f};
            d.power = 220000.0f;
            d.propEfficiency = 0.60f; // a surfacing prop / jet at speed
            d.staticThrust = 7600.0f;
            d.rollDamping = 0.6f;
            d.riderBalance = 1.5f;
            d.reverseShare = 0.25f;
            d.propeller = {0.0f, 0.026f, -1.0f};
            d.maxSteer = 0.45f;
            d.lockAtSpeed = 0.8f;
            d.steerRate = 2.5f;
            d.throttleRate = 3.0f;
            d.spoolTime = 0.3f;
            d.finArea = 0.02f;
            d.appendageDrag = 0.001f;
            d.windageFront = 0.8f, d.windageSide = 1.6f, d.windageHeight = 0.9f, d.windageForward = 0.2f;
            d.helmSeat = {0.0f, 0.846f, -0.12f};
            d.deckY = 0.45f;
            d.maxRpm = 8000.0f;
            d.topSpeed = 29.0f;
            d.hullColour = {0.94f, 0.94f, 0.94f};
            d.stripeColour = {0.1f, 0.45f, 0.75f};
            d.bottomColour = {0.1f, 0.1f, 0.11f};
        }
        {
            // Bayou Craft Marsh Hen 14 (vvslov's boats 01, 12-26; in the Muskrat 14's place): a welded aluminium
            // swamp boat, square nose, casting decks fore and aft, a 25 hp tiller outboard and an electric bow motor.
            // Numbers after the Tracker Grizzly 1448 its sheet follows (4.27 m, 1.83 m beam, 1.22 m bottom, 7 degree
            // bottom, 255 kg, 25 hp) and the model (4.32 m hull, 1.89 m, 15 cm draft). Flat bottom: dead stable at
            // the dock, slaps and skids in any chop.
            BoatDesign& d = v[size_t(BoatModel::Muskrat14)];
            d.name = "Marsh Hen 14";
            d.maker = "Bayou Craft";
            d.style = "flat tin boat";
            d.pack = "bayou-craft-marsh-hen-14";
            d.hull = hullOf(4.32f, 1.89f, 1.3f, 7.0f, 15.0f, 0.74f, 0.05f, 0.3f, 0.6f, 0.9f, 1.0f, 0.4f);
            d.mass = 400.0f; // 255 kg boat, 50 kg outboard, tank, battery and gear, one aboard
            d.centreOfMass = {0.0f, 0.3f, -0.5f};
            d.power = 18600.0f;
            d.propEfficiency = 0.5f;
            d.staticThrust = 1500.0f;
            d.propeller = {0.0f, -0.1f, -2.6f};
            d.maxSteer = 0.49f; // the outboard's 28 degrees
            d.lockAtSpeed = 0.8f;
            d.steerRate = 1.6f;
            d.throttleRate = 1.5f;
            d.spoolTime = 0.4f;
            d.finArea = 0.04f;
            d.appendageDrag = 0.003f;
            d.windageFront = 0.7f, d.windageSide = 2.0f, d.windageHeight = 0.5f, d.windageForward = 0.3f;
            // Seated aft to port on the swivel seat, a hand on the tiller.
            d.helmSeat = {-0.46f, 0.64f, -1.46f};
            d.standAtHelm = {-0.3f, 0.12f, -1.1f};
            d.deckY = 0.12f;
            // The casting decks fore and aft, a step up from the bottom.
            d.blocks = {{{-0.78f, 0.12f, 1.1f}, {0.78f, 0.4f, 2.05f}}, {{-0.8f, 0.12f, -2.1f}, {0.8f, 0.42f, -1.7f}}};
            d.topSpeed = 9.0f;
            d.hullColour = {0.62f, 0.64f, 0.62f};
            d.stripeColour = {0.18f, 0.32f, 0.16f};
            d.bottomColour = {0.55f, 0.57f, 0.55f};
            d.anchorMass = 4.0f;
            d.rodeLength = 25.0f;
            d.rodeWeight = 4.0f;
        }
        {
            // Pell Portage 16 (vvslov's lake work boats, 01-01; in the Paddle Duck's place): a 1926 cedar-and-canvas tandem canoe,
            // one paddler aboard. Numbers after the 16 ft wood-canvas canoes its sheet follows (4.9 m, 0.93 m beam, ~32 kg) and the
            // model (13 cm draft). A strong paddler makes about 250 W, so it ghosts along at 1.5-2 m/s, and tips if you lean.
            BoatDesign& d = v[size_t(BoatModel::PaddleDuck)];
            d.name = "Portage 16";
            d.maker = "Pell";
            d.style = "canoe";
            d.pack = "pell-portage-16";
            d.hull = hullOf(4.908f, 0.934f, 0.7f, 30.0f, 55.0f, 0.36f, 0.12f, 0.25f, 0.35f, 0.15f, 0.05f, 0.8f);
            d.mass = 110.0f;
            d.centreOfMass = {0.0f, 0.24f, -0.3f};
            d.power = 150.0f;
            d.propEfficiency = 0.6f;
            d.staticThrust = 120.0f;
            d.reverseShare = 0.6f;
            d.propeller = {0.0f, 0.05f, -1.4f};
            d.maxSteer = 1.0f;
            d.lockAtSpeed = 1.0f;
            d.steerRate = 3.0f;
            d.throttleRate = 2.0f;
            d.spoolTime = 0.4f;
            d.finArea = 0.06f;
            d.appendageDrag = 0.0f;
            d.rollDamping = 0.2f;
            d.riderBalance = 0.6f;
            d.windageFront = 0.3f, d.windageSide = 0.8f, d.windageHeight = 0.3f, d.windageForward = 0.0f;
            d.helmSeat = {0.0f, 0.312f, -1.42f};
            d.deckY = 0.05f;
            d.topSpeed = 1.8f;
            d.hullColour = {0.2f, 0.36f, 0.24f};
            d.stripeColour = {0.72f, 0.12f, 0.08f};
            d.bottomColour = {0.62f, 0.1f, 0.07f};
        }
        {
            // Halcyon Heron 17 (vvslov's boats 02, 12-26; in the Largemouth 20's place): a shallow flats skiff with a
            // poling platform over its 90 hp outboard, a small console and rods racked along the cockpit. Numbers
            // after the Maverick 17 HPX-V its sheet follows (5.1 m, 1.9 m beam, 20 cm draft, 12 degrees at the
            // stern, 567 kg with a 70 hp) and the model (5.22 m hull, 1.91 m, 20 cm draft).
            BoatDesign& d = v[size_t(BoatModel::Largemouth20)];
            d.tuning.formFactor = 1.05f;
            d.name = "Heron 17";
            d.maker = "Halcyon";
            d.style = "flats skiff";
            d.pack = "halcyon-heron-17";
            d.hull = hullOf(5.22f, 1.91f, 1.55f, 12.0f, 38.0f, 0.7f, 0.08f, 0.3f, 0.45f, 0.45f, 0.85f);
            d.mass = 760.0f; // 590 kg with its 90 hp, fuel, the pole and gear, one aboard
            d.centreOfMass = {0.0f, 0.35f, -0.6f};
            d.power = 67000.0f;
            d.propEfficiency = 0.58f;
            d.staticThrust = 3400.0f;
            d.propeller = {0.0f, -0.08f, -2.95f};
            d.maxSteer = 0.49f;
            d.lockAtSpeed = 0.55f;
            d.finArea = 0.06f;
            d.appendageDrag = 0.004f;
            d.windageFront = 1.1f, d.windageSide = 2.8f, d.windageHeight = 0.7f, d.windageForward = 0.3f;
            // On the cooler seat behind the console.
            d.helmSeat = {0.0f, 0.635f, -0.5f};
            d.standAtHelm = {0.0f, 0.195f, -0.25f};
            d.deckY = 0.195f;
            // The console, and the casting decks fore and aft.
            d.blocks = {{{-0.33f, 0.195f, -0.12f}, {0.33f, 1.2f, 0.32f}}, {{-0.78f, 0.195f, 1.3f}, {0.78f, 0.62f, 2.35f}},
                        {{-0.82f, 0.195f, -2.55f}, {0.82f, 0.52f, -1.98f}}};
            d.topSpeed = 18.0f;
            d.hullColour = {0.86f, 0.88f, 0.86f};
            d.stripeColour = {0.2f, 0.45f, 0.55f};
            d.bottomColour = {0.82f, 0.84f, 0.82f};
            d.anchorMass = 6.0f;
            d.rodeLength = 30.0f;
        }
        {
            // Bayou Craft Jubilee 22 (vvslov's boats 02, 12-26; in the Lazy Susan 22's place): a broad deck boat for ten,
            // bow lounge, long aft lounge, a wet bar, a changing room in the port console and a wake tower, on a 250 hp
            // outboard. Numbers after the Hurricane SunDeck 2200 its sheet follows (6.7 m, 2.59 m beam, 1,406 kg,
            // 250 hp at most) and the model (6.93 m hull, 2.61 m, 43 cm draft).
            BoatDesign& d = v[size_t(BoatModel::LazySusan22)];
            d.name = "Jubilee 22";
            d.maker = "Bayou Craft";
            d.style = "deck boat";
            d.pack = "bayou-craft-jubilee-22";
            d.hull = hullOf(6.93f, 2.61f, 2.25f, 19.0f, 42.0f, 1.3f, 0.15f, 0.55f, 0.5f, 0.75f, 0.94f);
            d.mass = 1950.0f; // 1,406 kg hull, 230 kg outboard, fuel and gear, one aboard
            d.centreOfMass = {0.0f, 0.75f, -1.1f};
            d.power = 186000.0f;
            d.staticThrust = 7800.0f;
            d.reverseShare = 0.3f;
            d.propeller = {0.0f, -0.08f, -3.8f};
            d.maxSteer = 0.49f;
            d.finArea = 0.1f;
            d.appendageDrag = 0.008f;
            d.windageFront = 3.6f, d.windageSide = 8.5f, d.windageHeight = 1.5f, d.windageForward = 0.3f;
            d.helmSeat = {-0.64f, 1.035f, -0.29f};
            d.standAtHelm = {-0.64f, 0.535f, -0.85f};
            d.deckY = 0.535f;
            d.cockpitAft = 0.07f;
            d.cockpitFore = 0.92f;
            // The two consoles (helm to starboard, the changing room to port), the stern bench, the port bench and
            // the bow lounge's seats down both sides.
            d.blocks = {{{-1.1f, 0.535f, -0.1f}, {-0.28f, 1.45f, 0.55f}}, {{0.28f, 0.535f, -0.05f}, {1.1f, 1.45f, 0.85f}},
                        {{-1.15f, 0.535f, -2.45f}, {1.15f, 0.97f, -1.75f}}, {{0.48f, 0.535f, -1.55f}, {1.15f, 0.97f, -0.4f}},
                        {{0.42f, 0.535f, 1.1f}, {1.15f, 0.99f, 2.6f}}, {{-1.15f, 0.535f, 1.1f}, {-0.42f, 0.99f, 2.6f}}};
            d.topSpeed = 21.0f;
            d.hullColour = {0.95f, 0.95f, 0.93f};
            d.stripeColour = {0.1f, 0.45f, 0.6f};
            d.bottomColour = {0.9f, 0.9f, 0.88f};
        }
        {
            // Halcyon Gannet 21 Dual (vvslov's boats 02, 12-26; in the Big Shoulders 25's place): a dual console for
            // fishing and family, a toilet room in the port console, an opening windscreen between the consoles, a hard
            // top, a bow lounge, a live well and a 250 hp outboard. Numbers after the Boston Whaler 210 Vantage its sheet
            // follows (6.47 m, 2.59 m beam, 46 cm draft, 1,728 kg, 20 degree deadrise, 200-250 hp) and the model (6.79 m
            // hull, 2.57 m, 44 cm draft). Dry, stiff, happy at 45 mph across a two-foot chop and safe when Lake Kaskaw
            // kicks up.
            BoatDesign& d = v[size_t(BoatModel::BigShoulders25)];
            d.name = "Gannet 21 Dual";
            d.maker = "Halcyon";
            d.style = "dual console";
            d.pack = "halcyon-gannet-21-dual";
            d.hull = hullOf(6.79f, 2.57f, 2.15f, 20.0f, 50.0f, 1.35f, 0.3f, 0.7f, 0.42f, 0.5f, 0.94f);
            d.mass = 2050.0f; // 1,728 kg rigged, fuel and gear, one aboard
            d.centreOfMass = {0.0f, 0.65f, -1.3f};
            d.reverseShare = 0.3f;
            d.power = 186000.0f;
            d.staticThrust = 8200.0f;
            d.propeller = {0.0f, -0.12f, -3.75f};
            d.maxSteer = 0.49f;
            d.windageFront = 3.4f, d.windageSide = 7.5f, d.windageHeight = 1.6f, d.windageForward = 0.4f;
            d.helmSeat = {-0.62f, 1.06f, -0.22f};
            d.deckY = 0.565f;
            d.topSpeed = 20.0f;
            // On deck: the two consoles (walk through the gap between them), the stern bench, the bow lounge's seats.
            d.blocks = {{{-1.05f, 0.565f, -0.05f}, {-0.2f, 1.55f, 0.65f}}, {{0.2f, 0.565f, 0.0f}, {1.05f, 1.55f, 0.9f}},
                        {{-1.15f, 0.565f, -2.4f}, {1.15f, 1.0f, -1.75f}}, {{0.3f, 0.565f, 1.25f}, {1.1f, 1.05f, 2.3f}},
                        {{-1.1f, 0.565f, 1.25f}, {-0.3f, 1.05f, 2.3f}}};
            d.standAtHelm = {-0.62f, 0.565f, -0.75f};
            d.anchorMass = 7.0f; // a 14 lb fluke anchor, chain and line
            d.rodeLength = 45.0f;
            d.rodeWeight = 9.0f;
        }
        {
            // Skagen Sentry RIB 85 (vvslov's any-kind set, 12-26; in the Marine Unit RIB's place): an inshore rescue boat,
            // inflatable tubes on a deep-V hull, two 115 hp outboards, four saddle seats and a self-righting bag. Numbers
            // after the Atlantic 85 its sheet follows (8.44 m, 2.85 m beam, 0.53 m draught, 1.8 t, 35 knots).
            BoatDesign& d = v[size_t(BoatModel::MarineUnitRib)];
            d.name = "Sentry RIB 85";
            d.maker = "Skagen";
            d.style = "rescue RIB";
            d.pack = "skagen-sentry-rib";
            d.hull = hullOf(8.427f, 2.9f, 1.914f, 24.0f, 50.0f, 1.0f, 0.3f, 0.6f, 0.4f, 0.5f, 0.9f);
            d.mass = 2200.0f;
            d.centreOfMass = {0.0f, 0.55f, -0.6f};
            d.power = 172000.0f;
            d.propEfficiency = 0.58f;
            d.staticThrust = 6500.0f;
            d.propeller = {0.0f, 0.098f, -4.253f}; // the two outboards' propellers
            d.maxSteer = 0.5f;
            d.lockAtSpeed = 0.55f;
            d.finArea = 0.147f;
            d.appendageDrag = 0.02f;
            d.windageFront = 5.623f, d.windageSide = 14.006f, d.windageHeight = 1.385f, d.windageForward = 0.421f;
            d.helmSeat = {0.0f, 1.5f, -0.062f};
            d.deckY = 1.05f;
            d.maxRpm = 6000.0f;
            d.topSpeed = 17.0f;
            d.hullColour = {0.92f, 0.45f, 0.08f};
            d.stripeColour = {0.1f, 0.1f, 0.12f};
            d.bottomColour = {0.12f, 0.12f, 0.13f};
        }
        {
            // Marisol Sciabola 38 (vvslov's boats 01, 12-26; in the Lakefront Lightning 39's place): a tunnel-hulled
            // speed catamaran, four deep single seats, a twin-turbo V8 under a cover in each hull on its own stern
            // drive. Numbers after the Skater 388 its sheet follows (11.6 m, 3.35 m beam, two of 1,100 hp) and the model
            // (11.75 m hull, 3.37 m, the sponsons 2.45 m apart, 50 cm draft). Air under it: 100 mph, and it can blow
            // over backwards.
            BoatDesign& d = v[size_t(BoatModel::Lightning39)];
            d.tuning.pressureQuadratic = 400.0f; // a fast hull runs on a sliver of water
            d.tuning.formFactor = 1.1f;
            d.name = "Sciabola 38";
            d.maker = "Marisol";
            d.style = "offshore speed catamaran";
            d.pack = "marisol-sciabola-38";
            d.hull = hullOf(11.75f, 0.92f, 0.78f, 22.0f, 50.0f, 1.2f, 0.2f, 0.6f, 0.5f, 0.25f, 0.95f);
            d.hull.hulls = 2;
            d.hull.hullSpacing = 2.45f;
            d.mass = 5200.0f;
            d.centreOfMass = {0.0f, 0.9f, -2.3f};
            d.power = 1250000.0f;
            d.propEfficiency = 0.65f; // surfacing props at speed
            d.staticThrust = 26000.0f;
            d.propeller = {0.0f, -0.06f, -6.42f};
            d.maxSteer = 0.4f;
            d.lockAtSpeed = 0.35f;
            d.steerRate = 0.5f;
            d.finArea = 0.15f;
            d.appendageDrag = 0.016f;
            d.windageFront = 3.5f, d.windageSide = 12.0f, d.windageHeight = 1.2f, d.windageForward = 0.5f;
            d.helmSeat = {-0.47f, 1.26f, -1.79f};
            d.standAtHelm = {-0.47f, 0.71f, -1.3f};
            d.deckY = 0.71f;
            d.cockpitAft = 0.2f;
            d.cockpitFore = 0.42f;
            d.maxRpm = 6500.0f;
            d.topSpeed = 38.0f;
            d.stripeColour = {0.85f, 0.12f, 0.08f};
            d.bottomColour = {0.06f, 0.06f, 0.07f};
        }
        {
            // Marisol Maestrale 42 (vvslov's lake work boats, 01-01; in the Gold Coast 42's place): a 2004 express cruiser, twin
            // diesels on shafts and rudders, a saloon, galley and two cabins below. Numbers after the 42 ft express cruisers its
            // sheet follows (12.8 m, 4.3 m beam, 11-12.5 t, two of ~550 hp) and the model (12.57 m hull, 4.41 m, 89 cm draft).
            // Twelve tonnes: it shoulders through a chop the small boats bounce over.
            BoatDesign& d = v[size_t(BoatModel::GoldCoast42)];
            d.name = "Maestrale 42";
            d.maker = "Marisol";
            d.style = "express cruiser";
            d.pack = "marisol-maestrale-42";
            d.hull = hullOf(12.57f, 4.41f, 3.0f, 20.0f, 50.0f, 2.1f, 0.45f, 1.1f, 0.45f, 0.55f, 0.95f);
            d.mass = 13000.0f; // 11 t dry, fuel, water and gear
            d.centreOfMass = {0.0f, 1.2f, -1.8f};
            d.inboard = true;
            d.power = 820000.0f;
            d.staticThrust = 40000.0f;
            d.propeller = {0.0f, 0.046f, -5.465f};
            d.rudder = {0.0f, 0.1f, -5.865f};
            d.propDisc = 0.8f;
            d.finArea = 0.35f;
            d.appendageDrag = 0.06f;
            d.maxSteer = 0.6f;
            d.lockAtSpeed = 0.7f;
            d.steerRate = 0.5f;
            d.throttleRate = 0.6f;
            d.spoolTime = 1.2f;
            d.windageFront = 10.0f, d.windageSide = 28.0f, d.windageHeight = 2.6f, d.windageForward = 1.0f;
            d.helmSeat = {-1.14f, 2.146f, -1.615f};
            d.deckY = 1.586f;
            d.maxRpm = 2400.0f;
            d.topSpeed = 16.0f;
            d.stripeColour = {0.05f, 0.1f, 0.22f};
            d.bottomColour = {0.05f, 0.1f, 0.22f};
        }
        {
            // Pell Crosstown 43 (vvslov's lake work boats, 01-01; in the Shy Town Water Taxi's place): a 2019 river and harbour
            // water taxi, twin diesels on shafts, a glazed cabin of 4-abreast seats and boarding gates both sides. Numbers after the
            // 43 ft harbour taxis its sheet follows (13 m, 4.3 m beam, ~15 t) and the model (13.0 m hull, 4.29 m, 77 cm draft).
            // Semi-displacement: it pushes a big bow wave past 10 m/s and won't go faster.
            BoatDesign& d = v[size_t(BoatModel::WaterTaxi)];
            d.name = "Crosstown 43";
            d.maker = "Pell";
            d.style = "water taxi";
            d.pack = "pell-crosstown-43";
            d.hull = hullOf(13.0f, 4.29f, 3.8f, 10.0f, 40.0f, 1.8f, 0.4f, 0.9f, 0.55f, 0.7f, 0.95f);
            d.mass = 15000.0f;
            d.centreOfMass = {0.0f, 1.3f, -0.8f};
            d.inboard = true;
            d.power = 450000.0f;
            d.staticThrust = 45000.0f;
            d.propeller = {0.0f, 0.045f, -5.57f};
            d.rudder = {0.0f, 0.1f, -6.02f};
            d.propDisc = 1.0f;
            d.finArea = 0.4f;
            d.appendageDrag = 0.08f;
            d.maxSteer = 0.6f;
            d.lockAtSpeed = 0.8f;
            d.steerRate = 0.5f;
            d.throttleRate = 0.5f;
            d.spoolTime = 1.5f;
            d.windageFront = 14.0f, d.windageSide = 35.0f, d.windageHeight = 3.0f, d.windageForward = 0.5f;
            d.helmSeat = {-0.58f, 2.145f, 2.94f};
            d.deckY = 1.605f;
            d.maxRpm = 2300.0f;
            d.topSpeed = 10.0f;
            d.hullColour = {0.95f, 0.75f, 0.1f};
            d.stripeColour = {0.05f, 0.05f, 0.05f};
            d.bottomColour = {0.06f, 0.06f, 0.06f};
        }
        {
            // Skagen Bulwark (vvslov's any-kind set, 12-26; in the Ore Dog's place): a 2016 harbour tug, two diesels on two
            // azimuth thrusters aft (they turn the whole push, no rudder), a double-drum towing winch at the bow, a wheelhouse
            // with windows all round, mess, galley and cabins below. Numbers after the Damen ASD Tug 2312 its sheet follows
            // (22.8 m, 12 m beam, 3,804 kW, 70 t bollard pull, 12.4 knots).
            BoatDesign& d = v[size_t(BoatModel::OreDog)];
            d.name = "Bulwark";
            d.maker = "Skagen";
            d.style = "harbour tug";
            d.pack = "skagen-bulwark";
            d.hull = hullOf(24.187f, 11.613f, 10.452f, 16.0f, 38.0f, 4.4f, 0.6f, 1.2f, 0.4f, 0.85f, 0.95f);
            d.mass = 410000.0f;
            d.centreOfMass = {0.0f, 2.4f, -2.5f};
            d.power = 3800000.0f;
            d.propEfficiency = 0.6f; // propellers in nozzles
            d.staticThrust = 686000.0f;
            d.propeller = {0.0f, 0.53f, -9.06f}; // between the two thrusters (2.2 m propellers in nozzles)
            d.inboard = true;  // the diesels are in the engine room
            d.azimuth = true;  // and the thrusters under the stern turn the push
            d.maxSteer = 1.1f;
            d.lockAtSpeed = 1.0f;
            d.steerRate = 0.6f; // the thrusters slew round at ~35 degrees a second
            d.throttleRate = 0.4f;
            d.spoolTime = 2.0f;
            d.reverseShare = 0.9f; // a thruster turned round pushes astern near as hard
            d.finArea = 1.685f;
            d.appendageDrag = 0.225f;
            d.windageFront = 65.033f, d.windageSide = 116.098f, d.windageHeight = 4.0f, d.windageForward = 1.209f;
            d.helmSeat = {0.0f, 8.6f, 0.479f};
            d.deckY = 8.0f;
            d.maxRpm = 1800.0f;
            d.topSpeed = 6.4f;
        }
        {
            // Skagen Cascade 90 (vvslov's lake work boats, 01-01; in the fireboat Cornelius Brannigan's place): Shy Town's 2011
            // fireboat, two propulsion diesels on shafts and rudders, two more on the fire pumps, three water monitors, a hose room
            // and a medical room. Numbers after the 90 ft fireboats its sheet follows (27-28 m, 7.9 m beam, ~180 t) and the model
            // (28.08 m hull, 7.92 m, 1.86 m draft). Built to break river ice and stand in the lake's worst.
            BoatDesign& d = v[size_t(BoatModel::Brannigan)];
            d.name = "Cascade 90";
            d.maker = "Skagen";
            d.style = "fireboat";
            d.pack = "skagen-cascade-90";
            d.hull = hullOf(28.083f, 7.917f, 6.5f, 18.0f, 45.0f, 3.6f, 1.0f, 1.8f, 0.45f, 0.6f, 0.9f);
            d.mass = 162000.0f;
            d.centreOfMass = {0.0f, 2.4f, -1.5f};
            d.inboard = true;
            d.power = 2000000.0f;
            d.propEfficiency = 0.5f;
            d.staticThrust = 300000.0f;
            d.propeller = {0.0f, 0.34f, -11.75f};
            d.rudder = {0.0f, 0.5f, -12.6f};
            d.propDisc = 5.0f;
            d.finArea = 4.0f;
            d.appendageDrag = 0.6f;
            d.maxSteer = 0.6f;
            d.lockAtSpeed = 1.0f;
            d.steerRate = 0.25f;
            d.throttleRate = 0.4f;
            d.spoolTime = 2.0f;
            d.windageFront = 60.0f, d.windageSide = 170.0f, d.windageHeight = 7.0f, d.windageForward = 2.0f;
            d.helmSeat = {-0.62f, 5.06f, 2.22f};
            d.deckY = 4.48f;
            d.maxRpm = 1800.0f;
            d.topSpeed = 7.5f;
            d.hullColour = {0.6f, 0.06f, 0.04f};
            d.stripeColour = {0.92f, 0.92f, 0.9f};
            d.bottomColour = {0.06f, 0.06f, 0.06f};
        }
        {
            // Halcyon Stormcrow 41 (vvslov's boats 02, 12-26): an offshore race catamaran for two in a closed cell under
            // gull-wing canopy doors, two V12s with open intake stacks on stern drives with trim rams. Numbers after the
            // Class 1 catamaran Victory 7 its sheet follows (12.67 m, 3.75 m beam, 4,800 kg, two V12 of 900 hp) and the
            // model (12.9 m hull, 3.77 m, the sponsons 2.8 m apart, 43 cm draft).
            BoatDesign& d = v[size_t(BoatModel::Stormcrow41)];
            d.tuning.pressureQuadratic = 420.0f;
            d.tuning.formFactor = 1.1f;
            d.name = "Stormcrow 41";
            d.maker = "Halcyon";
            d.style = "offshore race catamaran";
            d.pack = "halcyon-stormcrow-41";
            d.hull = hullOf(12.9f, 0.97f, 0.82f, 22.0f, 52.0f, 1.25f, 0.2f, 0.6f, 0.5f, 0.22f, 0.95f);
            d.hull.hulls = 2;
            d.hull.hullSpacing = 2.8f;
            d.mass = 5250.0f; // 4,800 kg, fuel, two aboard
            d.centreOfMass = {0.0f, 0.85f, -2.6f};
            d.power = 1300000.0f;
            d.propEfficiency = 0.66f;
            d.staticThrust = 27000.0f;
            d.propeller = {0.0f, -0.14f, -6.9f};
            d.maxSteer = 0.38f;
            d.lockAtSpeed = 0.3f;
            d.steerRate = 0.5f;
            d.finArea = 0.18f;
            d.appendageDrag = 0.018f;
            d.windageFront = 3.8f, d.windageSide = 13.0f, d.windageHeight = 1.3f, d.windageForward = 0.6f;
            d.helmSeat = {-0.43f, 0.99f, -1.57f};
            d.standAtHelm = {-0.42f, 0.69f, -1.1f};
            d.deckY = 0.69f;
            d.cockpitAft = 0.27f;
            d.cockpitFore = 0.42f;
            d.maxRpm = 8000.0f;
            d.topSpeed = 40.0f;
            d.hullColour = {0.08f, 0.08f, 0.09f};
            d.stripeColour = {0.55f, 0.56f, 0.6f};
            d.bottomColour = {0.06f, 0.06f, 0.07f};
        }
        {
            // Kessick Breezeway 19 (vvslov's boats 02, 12-26): a 1988 bowrider, a 220 hp sterndrive, bow lounges and a walk-
            // through screen. Numbers after the Sea Ray SPX 190 its sheet follows (5.97 m, 2.54 m beam, 1,600 kg dry, 200-250
            // hp).
            BoatDesign& d = v[size_t(BoatModel::Breezeway19)];
            d.name = "Breezeway 19";
            d.maker = "Kessick";
            d.style = "bowrider";
            d.pack = "kessick-breezeway-19";
            d.hull = hullOf(6.288f, 2.352f, 1.976f, 19.0f, 45.0f, 1.15f, 0.25f, 0.65f, 0.42f, 0.5f, 0.94f);
            d.mass = 1950.0f;
            d.centreOfMass = {0.0f, 0.55f, -0.6f};
            d.power = 164000.0f;
            d.propEfficiency = 0.58f;
            d.staticThrust = 6200.0f;
            d.propeller = {0.0f, -0.23f, -3.371f};
            d.maxSteer = 0.5f;
            d.lockAtSpeed = 0.55f;
            d.finArea = 0.089f;
            d.appendageDrag = 0.012f;
            d.windageFront = 1.806f, d.windageSide = 4.139f, d.windageHeight = 0.548f, d.windageForward = 0.314f;
            d.helmSeat = {-0.55f, 0.915f, -0.106f};
            d.deckY = 0.415f;
            d.maxRpm = 5000.0f;
            d.topSpeed = 19.0f;
        }
        {
            // Halcyon Cormorant 23 (vvslov's boats 02, 12-26): a 1999 cuddy with a V-berth, galley and head under the
            // foredeck, a 250 hp sterndrive. Numbers after the Stingray 225CR its sheet follows (6.98 m, 2.54 m beam, 1,605
            // kg, 20 degree bottom).
            BoatDesign& d = v[size_t(BoatModel::Cormorant23)];
            d.name = "Cormorant 23";
            d.maker = "Halcyon";
            d.style = "cuddy cabin";
            d.pack = "halcyon-cormorant-23";
            d.hull = hullOf(7.66f, 2.564f, 2.154f, 20.0f, 48.0f, 1.35f, 0.3f, 0.7f, 0.42f, 0.5f, 0.94f);
            d.mass = 2150.0f;
            d.centreOfMass = {0.0f, 0.6f, -0.7f};
            d.power = 186000.0f;
            d.propEfficiency = 0.6f;
            d.staticThrust = 7200.0f;
            d.propeller = {0.0f, -0.209f, -3.968f};
            d.maxSteer = 0.5f;
            d.lockAtSpeed = 0.5f;
            d.finArea = 0.118f;
            d.appendageDrag = 0.016f;
            d.windageFront = 2.689f, d.windageSide = 6.885f, d.windageHeight = 0.749f, d.windageForward = 0.383f;
            d.helmSeat = {-0.52f, 1.06f, -1.08f};
            d.deckY = 0.51f;
            d.maxRpm = 5000.0f;
            d.topSpeed = 20.0f;
        }
        {
            // Halcyon Tideway 21 (vvslov's boats 01, 12-26): a 2024 bowrider for ten, a 250 hp sterndrive, ski tower and sun
            // bed. Numbers after the Sea Ray SPX 210 its sheet follows (6.6 m, 2.59 m beam, 1,685 kg without the engine, 19
            // degree bottom, about 65 km/h).
            BoatDesign& d = v[size_t(BoatModel::Tideway21)];
            d.name = "Tideway 21";
            d.maker = "Halcyon";
            d.style = "bowrider";
            d.pack = "halcyon-tideway-21";
            d.hull = hullOf(6.656f, 2.592f, 2.177f, 19.0f, 46.0f, 1.15f, 0.25f, 0.65f, 0.42f, 0.5f, 0.94f);
            d.mass = 2250.0f;
            d.centreOfMass = {0.0f, 0.55f, -0.6f};
            d.power = 186000.0f;
            d.propEfficiency = 0.58f;
            d.staticThrust = 7200.0f;
            d.propeller = {0.0f, -0.221f, -3.413f};
            d.maxSteer = 0.5f;
            d.lockAtSpeed = 0.5f;
            d.finArea = 0.104f;
            d.appendageDrag = 0.014f;
            d.windageFront = 2.063f, d.windageSide = 4.541f, d.windageHeight = 0.569f, d.windageForward = 0.333f;
            d.helmSeat = {-0.6f, 0.949f, -0.308f};
            d.deckY = 0.449f;
            d.maxRpm = 5000.0f;
            d.topSpeed = 18.0f;
        }
        {
            // Marisol Ondina 23 (vvslov's boats 01, 12-26): a varnished mahogany lake runabout, a V8 inboard under the engine
            // hatch amidships. Numbers after the Boesch 710 Costa Brava de Luxe its sheet follows (7.1 m, 2.4 m beam, 65 cm
            // draft, 1,750 kg, 74 km/h).
            BoatDesign& d = v[size_t(BoatModel::Ondina23)];
            d.name = "Ondina 23";
            d.maker = "Marisol";
            d.style = "mahogany lake runabout";
            d.pack = "marisol-ondina-23";
            d.keel = 0.22f; // the inboard's skeg and shaft strut under the bottom
            d.hull = hullOf(7.628f, 2.396f, 1.965f, 18.0f, 44.0f, 1.05f, 0.15f, 0.45f, 0.42f, 0.5f, 0.9f);
            d.mass = 2050.0f;
            d.centreOfMass = {0.0f, 0.4f, -0.4f};
            d.power = 261000.0f;
            d.propEfficiency = 0.66f;
            d.staticThrust = 8000.0f;
            d.propeller = {0.0f, 0.072f, -2.724f};
            d.inboard = true;
            d.rudder = {0.0f, 0.122f, -3.224f};
            d.propDisc = 0.115f;
            d.maxSteer = 0.55f;
            d.lockAtSpeed = 0.5f;
            d.finArea = 0.11f;
            d.appendageDrag = 0.015f;
            d.windageFront = 1.897f, d.windageSide = 5.176f, d.windageHeight = 0.566f, d.windageForward = 0.381f;
            d.helmSeat = {-0.44f, 0.682f, 0.736f};
            d.deckY = 0.322f;
            d.maxRpm = 4800.0f;
            d.topSpeed = 18.5f;
        }
        {
            // Marisol Lanzon 25 (vvslov's boats 02, 12-26): a narrow open fishing launch with a high bow and a 90 hp tiller
            // outboard, a line hauler on the rail. Numbers after the Panga Marine W-25 its sheet follows (7.6 m, 1.84 m beam,
            // 450 kg dry, 60-115 hp).
            BoatDesign& d = v[size_t(BoatModel::Lanzon25)];
            d.name = "Lanzon 25";
            d.maker = "Marisol";
            d.style = "fishing launch";
            d.pack = "marisol-lanzon-25";
            d.hull = hullOf(7.772f, 1.85f, 1.443f, 16.0f, 46.0f, 1.0f, 0.35f, 0.9f, 0.4f, 0.4f, 0.8f);
            d.mass = 850.0f;
            d.centreOfMass = {0.0f, 0.35f, -0.8f};
            d.power = 67000.0f;
            d.propEfficiency = 0.64f;
            d.staticThrust = 4300.0f;
            d.propeller = {0.0f, 0.1f, -3.486f};
            d.maxSteer = 0.49f;
            d.lockAtSpeed = 0.55f;
            d.finArea = 0.086f;
            d.appendageDrag = 0.012f;
            d.windageFront = 3.885f, d.windageSide = 13.99f, d.windageHeight = 1.5f, d.windageForward = 0.389f;
            d.helmSeat = {0.0f, 0.83f, -2.513f};
            d.deckY = 0.36f;
            d.maxRpm = 5500.0f;
            d.topSpeed = 11.5f; // a loaded panga on 90 hp: about 25 mph
        }
        {
            // Marisol Libeccio Limousine 33 (vvslov's boats 02, 12-26): a superyacht's limousine tender, a closed saloon for
            // twelve aft of the helm, two diesels on water jets. Numbers after the Compass 10 m limousine tender its sheet
            // follows (10 m, 3 m beam, 55 cm draft, 5,200 kg dry, two 256 hp, 30 knots).
            BoatDesign& d = v[size_t(BoatModel::Libeccio33)];
            d.name = "Libeccio Limousine 33";
            d.maker = "Marisol";
            d.style = "limousine tender";
            d.pack = "marisol-libeccio-limousine-33";
            d.hull = hullOf(10.765f, 3.02f, 2.597f, 18.0f, 44.0f, 1.55f, 0.3f, 0.7f, 0.5f, 0.5f, 0.95f);
            d.mass = 6100.0f;
            d.centreOfMass = {0.0f, 0.8f, -0.6f};
            d.power = 382000.0f;
            d.propEfficiency = 0.55f;
            d.staticThrust = 16000.0f;
            d.propeller = {0.0f, 0.1f, -4.982f};
            d.maxSteer = 0.45f;
            d.lockAtSpeed = 0.5f;
            d.finArea = 0.195f;
            d.appendageDrag = 0.026f;
            d.windageFront = 4.583f, d.windageSide = 14.003f, d.windageHeight = 1.084f, d.windageForward = 0.538f;
            d.helmSeat = {-0.44f, 1.14f, 1.369f};
            d.deckY = 0.58f;
            d.maxRpm = 4000.0f;
            d.topSpeed = 15.5f;
        }
        {
            // Marisol Solenne 40 (vvslov's any-kind set, 12-26): an ocean cruising sloop, navy hull, teak decks, two cabins, a
            // 55 hp diesel on a shaft. Under power only for now (sailing is a later milestone). Numbers after the Hallberg-
            // Rassy 40 its sheet follows (12.4 m, 3.82 m beam, 1.99 m draught, 10 t with a 4.1 t lead keel). The fin keel
            // hangs 1.3 m under the canoe body: the physics floats the body and the keel's lead sits in its centre of mass.
            BoatDesign& d = v[size_t(BoatModel::Solenne40)];
            d.name = "Solenne 40";
            d.maker = "Marisol";
            d.style = "sailing yacht";
            d.pack = "marisol-solenne-40";
            d.hull = hullOf(12.629f, 3.882f, 2.795f, 24.0f, 40.0f, 1.6f, 0.3f, 0.7f, 0.3f, 0.6f, 0.72f);
            d.keel = 1.28f;
            d.mass = 10200.0f;
            d.centreOfMass = {0.0f, 0.1f, -0.2f};
            d.power = 41000.0f;
            d.propEfficiency = 0.6f;
            d.staticThrust = 4200.0f;
            d.propeller = {0.0f, -0.45f, -4.6f};
            d.inboard = true;
            d.rudder = {0.0f, -1.13f, -6.414f};
            d.propDisc = 0.301f;
            d.maxSteer = 0.6f;
            d.lockAtSpeed = 1.0f;
            d.finArea = 1.094f;
            d.appendageDrag = 0.189f;
            d.windageFront = 8.152f, d.windageSide = 22.732f, d.windageHeight = 1.5f, d.windageForward = 0.631f;
            d.helmSeat = {0.0f, 1.575f, -5.059f};
            d.deckY = 1.125f;
            d.maxRpm = 3000.0f;
            d.topSpeed = 3.5f; // about 7 knots under power, under her hull speed
        }
        {
            // Marisol Fulgore 118 (vvslov's boats 01, 12-26): a 37 m wave-piercing motor yacht, three gas turbines on water
            // jets, a glass deck saloon, a tender garage. Numbers after the 118 WallyPower its sheet follows (36 m, 95 t, 22
            // degree bottom, about 110 km/h).
            BoatDesign& d = v[size_t(BoatModel::Fulgore118)];
            d.name = "Fulgore 118";
            d.maker = "Marisol";
            d.style = "gas turbine motor yacht";
            d.pack = "marisol-fulgore-118";
            d.hull = hullOf(36.866f, 7.442f, 6.4f, 22.0f, 50.0f, 3.4f, 0.5f, 1.2f, 0.5f, 0.5f, 0.95f);
            d.mass = 100000.0f;
            d.centreOfMass = {0.0f, 2.0f, -1.5f};
            d.power = 12500000.0f;
            d.propEfficiency = 0.62f;
            d.staticThrust = 500000.0f;
            d.propeller = {0.0f, 0.1f, -18.033f};
            d.inboard = true;
            d.rudder = {0.0f, 0.15f, -18.533f};
            d.propDisc = 1.108f;
            d.maxSteer = 0.5f;
            d.lockAtSpeed = 0.6f;
            d.finArea = 1.646f;
            d.appendageDrag = 0.219f;
            d.windageFront = 35.08f, d.windageSide = 148.953f, d.windageHeight = 3.367f, d.windageForward = 1.843f;
            d.helmSeat = {-0.62f, 3.825f, 3.516f};
            d.deckY = 3.205f;
            d.maxRpm = 13000.0f;
            d.topSpeed = 30.0f;
        }
        {
            // Corvane River Cat 31 (vvslov's any-kind set, 12-26): a 1967 river patrol boat, glass-fibre hull, two diesels on
            // water jets, a gun ring forward and a canopy over the helm. Numbers after the Patrol Boat, River its sheet
            // follows (31 ft, 11 ft beam, 2 ft draught, 8.9 t, two 216 hp, 25-30 knots).
            BoatDesign& d = v[size_t(BoatModel::RiverCat31)];
            d.name = "River Cat 31";
            d.maker = "Corvane";
            d.style = "river patrol boat";
            d.pack = "corvane-river-cat-31";
            d.hull = hullOf(9.903f, 3.47f, 2.984f, 12.0f, 38.0f, 1.2f, 0.25f, 0.6f, 0.45f, 0.5f, 0.95f);
            d.mass = 7800.0f;
            d.centreOfMass = {0.0f, 0.6f, -0.5f};
            d.power = 320000.0f;
            d.propEfficiency = 0.55f;
            d.staticThrust = 18000.0f;
            d.propeller = {0.0f, 0.05f, -4.6f}; // the jets' intakes under the transom (jet physics: the water and jet ski PR)
            d.maxSteer = 0.5f;
            d.lockAtSpeed = 0.5f;
            d.finArea = 0.206f;
            d.appendageDrag = 0.027f;
            d.windageFront = 7.287f, d.windageSide = 17.825f, d.windageHeight = 1.5f, d.windageForward = 0.495f;
            d.helmSeat = {-0.58f, 1.28f, -0.318f};
            d.deckY = 0.83f;
            d.maxRpm = 2800.0f;
            d.topSpeed = 13.5f;
        }
        {
            // Bayou Craft Glade Runner 17 (vvslov's any-kind set, 12-26): a swamp airboat, a flat aluminium hull on a slide-
            // plastic bottom, a 525 hp V8 belted to an 80 in air propeller in a cage, two air rudders on a stick. No keel, no
            // brakes, no reverse: it slides on water, mud and grass. Numbers after a wildlife agency's patrol airboat spec (17
            // ft, 7 ft 6 in beam).
            BoatDesign& d = v[size_t(BoatModel::GladeRunner17)];
            d.name = "Glade Runner 17";
            d.maker = "Bayou Craft";
            d.style = "swamp airboat";
            d.pack = "bayou-craft-glade-runner-17";
            d.hull = hullOf(5.983f, 2.324f, 2.231f, 2.0f, 12.0f, 0.8f, 0.1f, 0.3f, 0.55f, 0.5f, 0.95f);
            d.mass = 1100.0f;
            d.centreOfMass = {0.0f, 0.75f, -0.6f};
            d.power = 391000.0f;
            d.propEfficiency = 0.6f;
            d.staticThrust = 3800.0f;
            d.propeller = {0.0f, 1.49f, -2.399f};
            d.airProp = true; // the propeller and the rudders work in the air (BoatDesign::airProp)
            d.rudder = {0.0f, 1.49f, -2.75f}; // the two air rudders behind the cage, 28 x 48 in each
            d.propDisc = 3.24f;               // the 80 in propeller's disc, m²
            d.reverseShare = 0.0f;            // no reverse
            d.maxSteer = 0.5f;
            d.lockAtSpeed = 1.0f;
            d.finArea = 1.73f; // the air rudders (m²): steering by the wash, no fin in the water
            d.appendageDrag = 0.011f;
            d.windageFront = 4.287f, d.windageSide = 9.459f, d.windageHeight = 1.317f, d.windageForward = 0.299f;
            d.helmSeat = {0.315f, 1.365f, -0.945f};
            d.deckY = 0.915f;
            d.maxRpm = 5200.0f;
            d.topSpeed = 20.0f;
        }
        {
            // Skagen Skirl H6 (vvslov's any-kind set, 12-26): a passenger hovercraft, an aluminium raft on a bag-and-finger
            // skirt, a cabin for 16 behind a two-seat cockpit, one diesel turning both the lift fan and a ducted variable-
            // pitch propeller, three air rudders in the duct. No keel: on her cushion she slides over water, mud, sand and
            // grass alike. Numbers after the Griffon 2000TD its sheet follows (11.7 m, 5.9 m, 350 hp, 35 knots).
            BoatDesign& d = v[size_t(BoatModel::SkirlH6)];
            d.name = "Skirl H6";
            d.maker = "Skagen";
            d.style = "passenger hovercraft";
            d.pack = "skagen-skirl-h6";
            d.hull = hullOf(12.642f, 5.942f, 5.82f, 0.0f, 2.0f, 1.0f, 0.1f, 0.3f, 0.7f, 0.95f, 1.0f);
            d.mass = 5800.0f;
            d.centreOfMass = {0.0f, 1.2f, -0.3f};
            d.power = 261000.0f;
            d.propEfficiency = 0.37f; // what's left for the propeller once the lift fan has its share
            d.staticThrust = 7000.0f;
            d.propeller = {0.0f, 2.44f, -4.0f};
            d.airProp = true;                 // a ducted air propeller and air rudders (BoatDesign::airProp)
            d.rudder = {0.0f, 2.44f, -4.7f};  // the three linked rudders behind the duct
            d.propDisc = 3.14f;               // the 2 m duct
            d.reverseShare = 0.5f;            // the pitch reverses
            d.hover = true;                   // rides a cushion (BoatDesign::hover)
            d.cushionArea = 52.0f;
            d.hoverGap = 0.25f;
            d.liftFlow = 15.0f;
            d.maxSteer = 0.5f;
            d.lockAtSpeed = 1.0f;
            d.finArea = 1.8f;
            d.appendageDrag = 0.0f;
            d.windageFront = 21.0f, d.windageSide = 40.0f, d.windageHeight = 2.0f, d.windageForward = -0.5f;
            d.helmSeat = {-0.56f, 1.42f, 3.05f};
            d.deckY = 0.97f;
            d.maxRpm = 2300.0f;
            d.topSpeed = 18.0f;
        }
        {
            // Abyssal Nautilid 3 (vvslov's any-kind set, 12-26): a three-seat tourist submarine, a clear acrylic sphere on
            // a frame between two ballast pontoons, the pilot raised behind two guests, five electric thrusters (two main
            // aft, two vertical, one lateral). Numbers after the Triton three-seaters its sheet follows (3 knots, LiFePO4
            // batteries, main and variable ballast).
            BoatDesign& d = v[size_t(BoatModel::Nautilid3)];
            d.name = "Nautilid 3";
            d.maker = "Abyssal";
            d.style = "submarine";
            d.pack = "abyssal-nautilid-3";
            d.hull = hullOf(3.84f, 1.12f, 1.05f, 0.0f, 0.0f, 2.766f, 0.0f, 0.0f, 0.6f, 0.9f, 0.9f); // (the sphere and the pontoons as one shell of their volume)
            d.mass = 7600.0f;
            d.centreOfMass = {0.0f, 0.35f, 0.0f}; // batteries, frame and drop weight low: she hangs like a pendulum under her tanks
            d.power = 12000.0f; // the two main thrusters (the batteries feed five)
            d.propEfficiency = 0.5f;
            d.staticThrust = 3600.0f;
            d.propeller = {0.0f, 1.57f, -1.65f}; // the two main thrusters aft
            d.inboard = true;                    // electric, sealed: the sea doesn't drown them
            d.rudder = {0.0f, 1.57f, -1.8f};
            d.propDisc = 0.2f;
            d.reverseShare = 0.8f;
            d.submarine = true;
            d.ballastMass = 3230.0f; // she hangs about neutral with the tanks full (the checks measure what she displaces)
            d.ballastAt = {0.0f, 0.5f, 0.0f};
            d.verticalThrust = 800.0f;
            d.sideThrust = 500.0f;
            d.sideThrustAt = {0.0f, 1.57f, -1.45f};
            d.maxSteer = 0.5f;
            d.lockAtSpeed = 1.0f;
            d.finArea = 0.05f;
            d.appendageDrag = 0.05f;
            d.windageFront = 2.0f, d.windageSide = 2.5f, d.windageHeight = 0.4f, d.windageForward = 0.0f;
            d.helmSeat = {0.0f, 1.35f, 0.552f};
            d.deckY = 0.9f;
            d.maxRpm = 1500.0f;
            d.topSpeed = 1.5f;
        }
        {
            // Skagen Warden 25 Police (vvslov's lake work boats, 01-01): a 2024 police RIB, an aluminium deep-vee under a
            // foam collar, two 300 hp outboards, a console with shock-mounted seats for four under a radar arch, a tow
            // post aft. Numbers after the 25 ft patrol RIBs its sheet follows (7.6-8 m hull, 2.8 m beam, ~3 t, two of
            // 300 hp, 45 knots) and the model (8.02 m hull, 2.82 m, 47 cm draft).
            BoatDesign& d = v[size_t(BoatModel::Warden25)];
            d.name = "Warden 25";
            d.maker = "Skagen";
            d.style = "police RIB";
            d.pack = "skagen-warden-25";
            d.hull = hullOf(8.02f, 2.818f, 1.9f, 24.0f, 50.0f, 1.0f, 0.3f, 0.6f, 0.4f, 0.5f, 0.9f);
            d.mass = 3000.0f; // boat, two outboards, fuel, four aboard
            d.centreOfMass = {0.0f, 0.55f, -0.8f};
            d.power = 447000.0f;
            d.propEfficiency = 0.58f;
            d.staticThrust = 12000.0f;
            d.propeller = {0.0f, 0.02f, -4.65f}; // the two outboards' propellers
            d.maxSteer = 0.5f;
            d.lockAtSpeed = 0.55f;
            d.finArea = 0.15f;
            d.appendageDrag = 0.02f;
            d.windageFront = 6.0f, d.windageSide = 15.0f, d.windageHeight = 1.5f, d.windageForward = 0.4f;
            d.helmSeat = {0.27f, 1.39f, -0.35f};
            d.deckY = 0.77f;
            d.maxRpm = 6000.0f;
            d.topSpeed = 22.0f;
            d.hullColour = {0.15f, 0.16f, 0.2f};
            d.stripeColour = {0.1f, 0.25f, 0.6f};
            d.bottomColour = {0.12f, 0.12f, 0.13f};
        }
        {
            // Skagen Kystvagt 45 (vvslov's lake work boats, 01-01): a 2011 coast guard response boat, an aluminium deep-vee
            // with a foam collar, two 825 hp diesels on water jets with reverse buckets, a heated cabin for four on shock seats, a
            // fire monitor, rescue platforms both sides. Numbers after the 45 ft response boats its sheet follows (13.9 m, 4 m beam,
            // ~17 t, 42 knots) and the model (13.68 m hull, 3.83 m, 66 cm draft).
            BoatDesign& d = v[size_t(BoatModel::Kystvagt45)];
            d.tuning.pressureQuadratic = 400.0f; // a planing hull runs on a sliver of water
            d.name = "Kystvagt 45";
            d.maker = "Skagen";
            d.style = "coast guard response boat";
            d.pack = "skagen-kystvagt-45";
            d.hull = hullOf(13.681f, 3.828f, 2.8f, 22.0f, 50.0f, 1.9f, 0.3f, 0.6f, 0.4f, 0.5f, 0.9f);
            d.mass = 11500.0f; // boat, fuel, four crew and the rescue gear
            d.centreOfMass = {0.0f, 0.5f, -1.2f};
            d.power = 1230000.0f;
            d.propEfficiency = 0.55f;
            d.staticThrust = 110000.0f;
            d.propeller = {0.0f, 0.04f, -5.6f}; // the jets' intakes in the bottom, ahead of the transom
            d.inboard = true; // the diesels are under the cabin floor
            d.maxSteer = 0.5f;
            d.lockAtSpeed = 0.5f;
            d.steerRate = 1.0f;
            d.throttleRate = 0.8f;
            d.spoolTime = 1.2f;
            d.reverseShare = 0.6f; // the reverse buckets
            d.finArea = 0.3f;
            d.appendageDrag = 0.03f;
            d.windageFront = 12.0f, d.windageSide = 34.0f, d.windageHeight = 2.2f, d.windageForward = 0.8f;
            d.helmSeat = {-0.84f, 2.22f, 0.71f};
            d.deckY = 1.66f;
            d.maxRpm = 2300.0f;
            d.topSpeed = 21.0f;
        }
        {
            // Skagen Isbjorn 28 (vvslov's lake work boats, 01-01): a 2020 ice-class harbour tug, two diesels on two azimuth
            // thrusters aft (they turn the whole push, no rudder), escort winches, a tow hook, a deck crane, a wheelhouse with
            // windows all round, mess, galley and cabins below. Numbers after the 28 m ASD tugs its sheet follows (28 m, 12-13 m
            // beam, two of ~2,500 kW, 80 t bollard pull, 13 knots) and the model (28.22 m hull, 12.9 m, 4.05 m draft).
            BoatDesign& d = v[size_t(BoatModel::Isbjorn28)];
            d.name = "Isbjorn 28";
            d.maker = "Skagen";
            d.style = "harbour tug";
            d.pack = "skagen-isbjorn-28";
            d.hull = hullOf(28.222f, 12.9f, 11.6f, 16.0f, 38.0f, 6.0f, 0.6f, 1.2f, 0.4f, 0.85f, 0.95f);
            d.mass = 830000.0f;
            d.centreOfMass = {0.0f, 3.0f, -1.0f};
            d.power = 5000000.0f;
            d.propEfficiency = 0.65f; // propellers in nozzles
            d.staticThrust = 785000.0f;
            d.propeller = {0.0f, 0.1f, -10.55f};
            d.inboard = true;  // the diesels are in the engine room
            d.azimuth = true;  // and the thrusters under the stern turn the push
            d.maxSteer = 1.1f;
            d.lockAtSpeed = 1.0f;
            d.steerRate = 0.6f;
            d.throttleRate = 0.4f;
            d.spoolTime = 2.0f;
            d.reverseShare = 0.9f;
            d.finArea = 2.0f;
            d.appendageDrag = 0.27f;
            d.windageFront = 80.0f, d.windageSide = 160.0f, d.windageHeight = 5.0f, d.windageForward = 1.2f;
            d.helmSeat = {0.0f, 11.27f, -0.664f};
            d.deckY = 10.69f;
            d.maxRpm = 1800.0f;
            d.topSpeed = 6.2f;
        }
        {
            // Pell Riverlight 98 (vvslov's lake work boats, 01-01): a 2014 river tour boat, a steel hull under a glazed saloon
            // with a bar and an open top deck, two diesels on shafts and rudders, a bow thruster, lamp posts along the rails. Numbers
            // after the 98 ft architecture tour boats its sheet follows (30 m, 7.5 m beam, ~150 t, 10 knots) and the model (30.24 m
            // hull, 7.41 m, 1.46 m draft). Low and long to get under the river's bridges.
            BoatDesign& d = v[size_t(BoatModel::Riverlight98)];
            d.name = "Riverlight 98";
            d.maker = "Pell";
            d.style = "river tour boat";
            d.pack = "pell-riverlight-98";
            d.hull = hullOf(30.241f, 7.41f, 6.9f, 6.0f, 30.0f, 2.6f, 0.3f, 0.6f, 0.6f, 0.75f, 0.95f);
            d.mass = 190000.0f;
            d.centreOfMass = {0.0f, 1.8f, -1.0f};
            d.power = 600000.0f;
            d.propEfficiency = 0.55f;
            d.staticThrust = 90000.0f;
            d.propeller = {0.0f, 0.51f, -12.873f};
            d.inboard = true;
            d.rudder = {0.0f, 0.6f, -13.9f};
            d.propDisc = 1.6f;
            d.maxSteer = 0.6f;
            d.lockAtSpeed = 1.0f;
            d.steerRate = 0.4f;
            d.throttleRate = 0.5f;
            d.spoolTime = 1.5f;
            d.finArea = 2.0f;
            d.appendageDrag = 0.3f;
            d.windageFront = 30.0f, d.windageSide = 140.0f, d.windageHeight = 3.0f, d.windageForward = 0.5f;
            d.helmSeat = {0.0f, 2.97f, 9.896f};
            d.deckY = 2.41f;
            d.maxRpm = 1800.0f;
            d.topSpeed = 5.2f;
        }
        {
            // Skagen Fjordland 62 (vvslov's lake work boats, 01-01): a 2016 car and passenger ferry, drive-through with a bow
            // visor and ramps at both ends, a car deck, lounges and a cafe above, a bridge on top, two diesels on shafts and a bow
            // thruster. Numbers after the 60 m island ferries its sheet follows (62 m, 15 m beam, 30 cars, ~1,600 t, 12 knots) and
            // the model (60.2 m hull, 14.96 m, 3.22 m draft).
            BoatDesign& d = v[size_t(BoatModel::Fjordland62)];
            d.name = "Fjordland 62";
            d.maker = "Skagen";
            d.style = "car and passenger ferry";
            d.pack = "skagen-fjordland-62";
            d.hull = hullOf(60.202f, 14.961f, 14.2f, 6.0f, 30.0f, 7.0f, 0.5f, 1.0f, 0.6f, 0.75f, 0.95f);
            d.mass = 1700000.0f;
            d.centreOfMass = {0.0f, 5.0f, -2.0f};
            d.power = 4500000.0f;
            d.propEfficiency = 0.65f;
            d.staticThrust = 560000.0f;
            d.propeller = {0.0f, 1.499f, -25.301f};
            d.inboard = true;
            d.rudder = {0.0f, 1.8f, -26.8f};
            d.propDisc = 6.0f;
            d.maxSteer = 0.6f;
            d.lockAtSpeed = 1.0f;
            d.steerRate = 0.25f;
            d.throttleRate = 0.3f;
            d.spoolTime = 2.5f;
            d.finArea = 9.0f;
            d.appendageDrag = 1.2f;
            d.windageFront = 180.0f, d.windageSide = 760.0f, d.windageHeight = 8.0f, d.windageForward = 1.0f;
            d.helmSeat = {-0.95f, 16.119f, 12.249f};
            d.deckY = 15.519f;
            d.maxRpm = 900.0f;
            d.topSpeed = 6.0f;
        }
        {
            // Ironport 730 Halvor Brandt (vvslov's lake work boats, 01-01): a 1971 self-unloading lake freighter, a long hold
            // under 20 hatches, belts in tunnels under the hold feeding a boom that swings over the side, the pilothouse forward
            // and the engine, galley and cabins aft, one screw and a bow thruster. Numbers after the 730 ft lakers its sheet follows
            // (222-230 m, 23 m beam, ~8.5 m laden draft, ~7,000 hp, 12-14 knots) and the model (229.9 m hull, 22.98 m). Laden: she
            // takes a mile to stop.
            BoatDesign& d = v[size_t(BoatModel::Laker730)];
            // A ship's long, fair entry and run (HydroTuning::fairShare): her resistance is mostly skin friction and
            // waves, ~600 kN at 14 knots, not water piled on flat panels.
            d.tuning.fairShare = 0.2f;
            d.name = "Halvor Brandt";
            d.maker = "Ironport";
            d.style = "lake freighter";
            d.pack = "ironport-halvor-brandt";
            d.hull = hullOf(229.9f, 22.98f, 22.6f, 2.0f, 12.0f, 13.6f, 0.6f, 0.8f, 0.8f, 0.55f, 0.9f);
            d.mass = 38000000.0f;
            d.centreOfMass = {0.0f, 7.0f, 0.0f};
            d.power = 5200000.0f;
            d.propEfficiency = 0.6f;
            d.staticThrust = 1100000.0f;
            d.propeller = {0.0f, 3.6f, -111.5f};
            d.inboard = true;
            d.rudder = {0.0f, 4.5f, -113.6f};
            d.propDisc = 24.0f;
            d.maxSteer = 0.6f;
            d.lockAtSpeed = 1.0f;
            d.steerRate = 0.1f;
            d.throttleRate = 0.15f;
            d.spoolTime = 4.0f;
            d.finArea = 40.0f;
            d.appendageDrag = 4.0f;
            d.windageFront = 420.0f, d.windageSide = 2300.0f, d.windageHeight = 10.0f, d.windageForward = -60.0f;
            d.helmSeat = {-2.05f, 18.349f, 95.591f};
            d.deckY = 17.749f;
            d.maxRpm = 110.0f;
            d.topSpeed = 6.2f; // 12 knots laden (14 in ballast)
        }
        // What each is built of and what keeps it up once holed (water milestone 4). US rules have
        // boats under 20 ft carry enough foam to float swamped; a jet ski is foam-filled; a canoe has
        // air tanks in its ends; a RIB's collar holds it up full of water; the tug and the fireboat are
        // steel, and only a blast opens them up.
        auto damage = [&](BoatModel m, HullMaterial mat, float flotation, bool sealed, float pump, float collar = 0.0f) {
            BoatDesign& d = v[size_t(m)];
            d.material = mat;
            d.flotation = flotation;
            d.sealed = sealed;
            d.bilgePump = pump;
            d.collar = collar;
        };
        damage(BoatModel::WaveWeasel, HullMaterial::Polyethylene, 0.55f, true, 0.0f);
        damage(BoatModel::Muskrat14, HullMaterial::Aluminium, 0.45f, false, 0.0f);
        damage(BoatModel::PaddleDuck, HullMaterial::Aluminium, 0.16f, false, 0.0f);
        damage(BoatModel::Largemouth20, HullMaterial::Fibreglass, 1.6f, false, 0.0012f);
        damage(BoatModel::LazySusan22, HullMaterial::Aluminium, 0.0f, true, 0.0f);
        damage(BoatModel::BigShoulders25, HullMaterial::Fibreglass, 0.0f, false, 0.0024f);
        damage(BoatModel::MarineUnitRib, HullMaterial::Fibreglass, 0.0f, false, 0.0024f, 3.2f);
        damage(BoatModel::Lightning39, HullMaterial::Fibreglass, 0.0f, true, 0.0036f);
        damage(BoatModel::GoldCoast42, HullMaterial::Fibreglass, 0.0f, false, 0.0063f);
        damage(BoatModel::WaterTaxi, HullMaterial::Fibreglass, 0.0f, false, 0.0063f);
        damage(BoatModel::OreDog, HullMaterial::Steel, 0.0f, false, 0.025f);
        damage(BoatModel::Brannigan, HullMaterial::Steel, 0.0f, false, 0.05f);
        damage(BoatModel::Breezeway19, HullMaterial::Fibreglass, 1.4f, false, 0.0012f);
        damage(BoatModel::Cormorant23, HullMaterial::Fibreglass, 0.0f, false, 0.0024f);
        damage(BoatModel::Tideway21, HullMaterial::Fibreglass, 0.0f, false, 0.0024f);
        damage(BoatModel::Ondina23, HullMaterial::Fibreglass, 0.0f, false, 0.0024f);
        damage(BoatModel::Lanzon25, HullMaterial::Fibreglass, 0.5f, false, 0.0012f);
        damage(BoatModel::Libeccio33, HullMaterial::Fibreglass, 0.0f, false, 0.0063f);
        damage(BoatModel::Solenne40, HullMaterial::Fibreglass, 0.0f, false, 0.0024f);
        damage(BoatModel::Fulgore118, HullMaterial::Aluminium, 0.0f, false, 0.05f);
        damage(BoatModel::RiverCat31, HullMaterial::Fibreglass, 0.0f, false, 0.0063f);
        damage(BoatModel::GladeRunner17, HullMaterial::Aluminium, 0.3f, false, 0.0f);
        damage(BoatModel::SkirlH6, HullMaterial::Aluminium, 1.2f, true, 0.0024f); // the raft's sealed buoyancy tanks
        damage(BoatModel::Nautilid3, HullMaterial::Steel, 0.0f, true, 0.0f);
        damage(BoatModel::Warden25, HullMaterial::Aluminium, 0.0f, false, 0.0024f, 3.0f);
        damage(BoatModel::Kystvagt45, HullMaterial::Aluminium, 0.0f, false, 0.0063f, 6.0f);
        damage(BoatModel::Isbjorn28, HullMaterial::Steel, 0.0f, false, 0.025f);
        damage(BoatModel::Riverlight98, HullMaterial::Steel, 0.0f, false, 0.025f);
        damage(BoatModel::Fjordland62, HullMaterial::Steel, 0.0f, false, 0.05f);
        damage(BoatModel::Laker730, HullMaterial::Steel, 0.0f, false, 0.1f);
        return v;
    }();
    return list;
}

const HullModel& boatHull(int model)
{
    static const std::vector<HullModel> hulls = [] {
        std::vector<HullModel> h;
        for (const BoatDesign& d : boatCatalogue())
            h.push_back(buildHull(d.hull));
        return h;
    }();
    return hulls[size_t(model)];
}

BoatSystem::BoatSystem(redline::physics::PhysicsWorld& physics) : m_physics(physics)
{
    for (size_t m = 0; m < boatCatalogue().size(); ++m) {
        // Boats B1: a shape you can walk about inside (BoatDeck.h), weighed as the solid hull.
        BoatShape bs = buildBoatShape(boatCatalogue()[m], boatHull(int(m)));
        m_shapes.push_back(bs.shape);
        m_mass.push_back(bs.mass);
    }
}

BoatSystem::~BoatSystem() { clear(); }

Boat* BoatSystem::byId(uint32_t id) const
{
    if (id == 0)
        return nullptr;
    for (auto& b : m_boats)
        if (b->id == id)
            return b.get();
    return nullptr;
}

const std::vector<BoatGrip>& BoatSystem::grips(int model)
{
    if (m_grips.empty()) {
        for (size_t m = 0; m < boatCatalogue().size(); ++m) {
            // Where it floats at rest (bisection on the displaced volume), for each grip's freeboard.
            const BoatDesign& d = boatCatalogue()[m];
            const HullModel& hull = boatHull(int(m));
            FlatWater flat;
            HydroMemory memory;
            HullPose pose;
            pose.centreOfMass = d.centreOfMass;
            float lo = -0.5f, hi = hull.depth + 1.5f;
            for (int i = 0; i < 30; ++i) {
                const float mid = 0.5f * (lo + hi);
                flat.level = mid;
                memory.wetArea.clear();
                (hullForces(hull, pose, flat, d.tuning, memory, 0.0f).displaced < d.mass / 1000.0f ? lo : hi) = mid;
            }
            m_grips.push_back(boatGrips(d, hull, 0.5f * (lo + hi)));
        }
    }
    return m_grips[size_t(model)];
}

void BoatSystem::clear()
{
    for (auto& b : m_boats) {
        dropWalk(*b);
        m_physics.removeAndDestroy(b->body);
    }
    m_boats.clear();
}

Boat* BoatSystem::spawn(int model, const glm::vec3& position, float yaw)
{
    const BoatDesign& d = boatCatalogue()[size_t(model)];
    auto b = std::make_unique<Boat>();
    b->id = m_nextId++;
    b->model = model;
    const glm::quat rot = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
    JPH::BodyCreationSettings s(m_shapes[size_t(model)].GetPtr(), toJolt(position), toJolt(rot), JPH::EMotionType::Dynamic,
                                redline::physics::Layers::Moving);
    s.mFriction = 0.35f;
    s.mRestitution = 0.05f;
    s.mLinearDamping = 0.0f;  // the water does the damping
    s.mAngularDamping = 0.0f;
    s.mAllowSleeping = false; // the waves never stop
    s.mMotionQuality = JPH::EMotionQuality::LinearCast;
    s.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
    s.mMassPropertiesOverride = m_mass[size_t(model)];
    s.mUserData = uint64_t(d.mass * 1000.0f);
    if (!m_groups) {
        m_groups = new JPH::GroupFilterTable(2);
        m_groups->DisableCollision(0, 1);
    }
    s.mCollisionGroup = JPH::CollisionGroup(m_groups, JPH::CollisionGroup::GroupID(b->id), 0);
    b->body = m_physics.bodies().CreateAndAddBody(s, JPH::EActivation::Activate);
    b->previous = b->current = {position, rot};
    b->home = position;
    b->homeYaw = yaw;
    b->hydro.wetArea.assign(boatHull(model).triangles.size(), 0.0f);
    m_boats.push_back(std::move(b));
    return m_boats.back().get();
}

void BoatSystem::carry(Boat& b, uint32_t carrier, const glm::vec3& at)
{
    JPH::BodyInterface& bi = m_physics.bodies();
    if (carrier) {
        b.moored = b.anchored = false;
        b.anchor = {};
        b.driven = b.helmLeft = false;
        b.asleep = b.riding = b.coarse = false;
        b.aground = false;
    }
    b.carrier = carrier;
    b.carriedAt = at;
    bi.SetGravityFactor(b.body, carrier ? 0.0f : 1.0f);
    bi.SetLinearAndAngularVelocity(b.body, JPH::Vec3::sZero(), JPH::Vec3::sZero());
}

void BoatSystem::relocate(Boat& b, const glm::vec3& position, float yaw)
{
    const glm::quat rot = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
    JPH::BodyInterface& bi = m_physics.bodies();
    bi.SetPositionAndRotation(b.body, toJolt(position), toJolt(rot), JPH::EActivation::Activate);
    bi.SetLinearAndAngularVelocity(b.body, JPH::Vec3::sZero(), JPH::Vec3::sZero());
    b.previous = b.current = {position, rot};
    b.velocity = b.angularVelocity = glm::vec3(0.0f);
    b.throttle = b.engine = b.steer = b.rpm = 0.0f;
    b.controls = {};
    b.hydro.wetArea.assign(boatHull(b.model).triangles.size(), 0.0f);
    b.moored = b.anchored = false;
    b.anchor = {};
    b.aground = false;
    b.asleep = false;
    bi.SetGravityFactor(b.body, 1.0f);
}

std::string boatModelKey(int model)
{
    const auto& cat = boatCatalogue();
    if (model < 0 || size_t(model) >= cat.size())
        return {};
    const BoatDesign& d = cat[size_t(model)];
    if (!d.pack.empty())
        return d.pack;
    std::string k;
    for (char c : d.name) {
        if (std::isalnum((unsigned char)c))
            k += char(std::tolower((unsigned char)c));
        else if (!k.empty() && k.back() != '-')
            k += '-';
    }
    while (!k.empty() && k.back() == '-')
        k.pop_back();
    return k;
}

int boatModelByKey(const std::string& key)
{
    for (int m = 0; m < int(boatCatalogue().size()); ++m)
        if (boatModelKey(m) == key)
            return m;
    // Saves from before a boat took an old one's place name the old one: it's the same boat now.
    static const std::pair<const char*, BoatModel> before[] = {
        {"wave-weasel", BoatModel::WaveWeasel},           {"muskrat-14", BoatModel::Muskrat14},
        {"paddle-duck", BoatModel::PaddleDuck},           {"largemouth-20", BoatModel::Largemouth20},
        {"lazy-susan-22", BoatModel::LazySusan22},        {"big-shoulders-25", BoatModel::BigShoulders25},
        {"marine-unit-rib", BoatModel::MarineUnitRib},    {"lakefront-lightning-39", BoatModel::Lightning39},
        {"gold-coast-42", BoatModel::GoldCoast42},        {"shy-town-water-taxi", BoatModel::WaterTaxi},
        {"ore-dog", BoatModel::OreDog},                   {"fireboat-cornelius-brannigan", BoatModel::Brannigan},
    };
    for (const auto& [old, model] : before)
        if (key == old)
            return int(model);
    return -1;
}

Boat* BoatSystem::spawnMoored(int model, const glm::vec3& position, float yaw)
{
    Boat* b = spawn(model, position, yaw);
    const BoatDesign& d = boatCatalogue()[size_t(model)];
    const glm::quat rot = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
    b->moored = true;
    b->mooringBow = position + rot * glm::vec3(0.0f, 0.0f, d.hull.length * 0.4f);
    b->mooringStern = position + rot * glm::vec3(0.0f, 0.0f, -d.hull.length * 0.42f);
    return b;
}

void BoatSystem::remove(Boat* boat)
{
    for (size_t i = 0; i < m_boats.size(); ++i)
        if (m_boats[i].get() == boat) {
            dropWalk(*boat);
            m_physics.removeAndDestroy(boat->body);
            m_boats.erase(m_boats.begin() + long(i));
            return;
        }
}

void BoatSystem::leave(Boat& b)
{
    b.driven = false;
    b.helmLeft = false;
    b.controls = {};
    // Left out in the water: let the anchor go (lying alongside a dock it's tied up instead).
    if (!b.moored && b.anchor.state == BoatAnchor::State::Stowed)
        dropAnchor(b);
}

void BoatSystem::take(Boat& b)
{
    b.driven = true;
    b.helmLeft = false;
    b.moored = false;
    // Weigh the anchor if it's down (the helmsman hauls it in; you can motor up to it meanwhile).
    if (b.anchor.state != BoatAnchor::State::Stowed)
        raiseAnchor(b);
}

void BoatSystem::standUp(Boat& b)
{
    // Up from the wheel: the engine stays running at idle, the wheel stays where it was.
    const float steer = b.controls.steer;
    b.driven = false;
    b.helmLeft = true;
    b.controls = {};
    b.controls.steer = steer;
}

void BoatSystem::moor(Boat& b)
{
    const BoatDesign& d = design(b);
    b.moored = true;
    b.mooringBow = b.current.position + b.current.rotation * glm::vec3(0.0f, 0.0f, d.hull.length * 0.4f);
    b.mooringStern = b.current.position + b.current.rotation * glm::vec3(0.0f, 0.0f, -d.hull.length * 0.42f);
}

void BoatSystem::dropAnchor(Boat& b)
{
    BoatAnchor& a = b.anchor;
    if (a.state == BoatAnchor::State::Falling || a.state == BoatAnchor::State::Down)
        return;
    const BoatDesign& d = design(b);
    const HullModel& hull = boatHull(b.model);
    if (a.state == BoatAnchor::State::Stowed) {
        // Over the bow roller.
        a.at = b.current.position + b.current.rotation * glm::vec3(0.0f, hull.sheerFore, d.hull.length * 0.47f);
        a.rode = 0.0f;
        a.set = 0.0f;
    }
    a.state = BoatAnchor::State::Falling;
    a.dragging = false;
    b.anchored = true;
}

void BoatSystem::raiseAnchor(Boat& b)
{
    if (b.anchor.state == BoatAnchor::State::Stowed)
        return;
    b.anchor.state = BoatAnchor::State::Weighing;
}

float BoatSystem::holdingPerKg(glm::vec2, float depth) const
{
    // A fluke anchor holds 15-30 times its weight set in hard sand, maybe 10 in soft mud
    // (manufacturers' and Navy test figures, research doc). Shallow lake bed: sand; deep: mud.
    const float sand = 22.0f, mud = 10.0f;
    const float s = std::clamp((depth - 4.0f) / 8.0f, 0.0f, 1.0f);
    return 9.81f * (sand + (mud - sand) * s);
}

void BoatSystem::addLoad(Boat& b, const glm::vec3& force, const glm::vec3& worldPoint)
{
    b.loads.push_back({force, glm::inverse(b.current.rotation) * (worldPoint - b.current.position)});
}

glm::vec3 BoatSystem::standPosition(const Boat& b) const
{
    const BoatDesign& d = design(b);
    glm::vec3 local = d.standAtHelm;
    if (local == glm::vec3(0.0f)) {
        // Just behind the helm seat, feet on the sole.
        const HullModel& hull = boatHull(b.model);
        const float t = std::clamp((d.helmSeat.z - 0.55f) / d.hull.length + 0.5f, 0.0f, 1.0f);
        local = {d.helmSeat.x, soleHeight(d, hull, t), d.helmSeat.z - 0.55f};
    }
    return b.current.position + b.current.rotation * (local + glm::vec3(0.0f, 0.03f, 0.0f));
}

namespace {

// The rode as a catenary (chain lying on the bottom, then hanging up to the bow).
// h the bow's height over the anchor, x the level distance, L the rode out, w its weight per metre.
// Returns the level pull at the bow and the vertical one (down).
glm::vec2 catenary(float h, float x, float L, float w, float stiffness)
{
    h = std::max(h, 0.1f);
    if (L <= h || x <= L - h)
        return {0.0f, w * std::min(L, h)}; // hanging straight down (or piled on the bottom)
    auto span = [&](float s) {
        const float a = (s * s - h * h) / (2.0f * h);
        return a > 1e-5f ? a * std::asinh(s / a) : 0.0f;
    };
    const float full = (L - L) + span(L);
    if (x >= full) {
        // All of it off the bottom and stretching: the pull climbs steeply.
        const float a = (L * L - h * h) / (2.0f * h);
        return {w * a + stiffness * (x - full), w * L};
    }
    float lo = h, hi = L;
    for (int i = 0; i < 24; ++i) {
        const float s = 0.5f * (lo + hi);
        ((L - s + span(s)) < x ? lo : hi) = s;
    }
    const float s = 0.5f * (lo + hi);
    return {w * (s * s - h * h) / (2.0f * h), w * s};
}

} // namespace

void BoatSystem::stepAnchor(Boat& b, WaterSystem& water, float dt)
{
    BoatAnchor& a = b.anchor;
    if (a.state == BoatAnchor::State::Stowed) {
        b.anchored = false;
        return;
    }
    b.anchored = true;
    const BoatDesign& d = design(b);
    const HullModel& hull = boatHull(b.model);
    const glm::vec3 bow = b.current.position + b.current.rotation * glm::vec3(0.0f, hull.sheerFore, d.hull.length * 0.47f);
    const glm::vec2 axz(a.at.x, a.at.z);
    const float bottom = seabed ? seabed(axz) : water.heightAt(axz) - 8.0f;
    const float surface = water.heightAt({bow.x, bow.z});
    const float depth = std::max(surface - bottom, 0.0f);
    a.scope = std::min(d.rodeLength, 5.0f * (depth + std::max(bow.y - surface, 0.0f)) + 1.0f);
    const float reach = glm::length(bow - a.at);
    switch (a.state) {
    case BoatAnchor::State::Falling: {
        // Sinks at about 2 m/s, the rode running out behind it; on the bottom it lies there.
        a.at.y -= 2.2f * dt;
        a.rode = std::min(std::max(a.rode, reach), d.rodeLength);
        if (a.at.y <= bottom) {
            a.at.y = bottom;
            a.state = BoatAnchor::State::Down;
        } else if (a.rode >= d.rodeLength) {
            a.at.y = std::max(a.at.y, bow.y - d.rodeLength); // too deep: hangs at the end of its rode
        }
        break;
    }
    case BoatAnchor::State::Down:
        // Paying out to the scope while the boat falls back (it runs out as fast as she pulls it).
        if (a.rode < a.scope)
            a.rode = std::min(a.scope, std::max(a.rode + 0.4f * dt, std::min(reach, a.scope)));
        break;
    case BoatAnchor::State::Weighing:
        // Hauled in hand over hand / on the windlass, about 0.5 m/s; straight up and down it breaks out.
        a.rode = std::max(a.rode - 0.5f * dt, 0.0f);
        if (a.rode <= depth + 0.6f) {
            a.set = 0.0f;
            a.at = bow - glm::vec3(0.0f, a.rode, 0.0f);
            a.at.y = std::max(a.at.y, bottom);
        }
        if (a.rode <= 0.05f) {
            a.state = BoatAnchor::State::Stowed;
            a.rode = 0.0f;
            a.tension = 0.0f;
            b.anchored = false;
        }
        break;
    default: break;
    }
    if (a.state == BoatAnchor::State::Down || a.state == BoatAnchor::State::Weighing) {
        // The bottom's grip: set in, it holds many times its weight; lying loose only a little.
        const float lying = std::max(a.rode - std::max(reach, 0.0f), 0.0f);
        a.holding = holdingPerKg(axz, depth) * d.anchorMass * (0.2f + 0.8f * a.set) + 0.6f * d.rodeWeight * lying;
        if (a.tension > a.holding) {
            // Dragging: ploughing toward the boat, and it comes unstuck.
            glm::vec2 to(bow.x - a.at.x, bow.z - a.at.z);
            const float len = glm::length(to);
            if (len > 1e-3f)
                a.at += glm::vec3(to.x, 0.0f, to.y) / len * (0.35f * std::min(a.tension / a.holding - 1.0f, 1.0f) * dt + 0.02f * dt);
            a.set = std::max(a.set - 0.3f * dt, 0.3f);
            a.dragging = true;
        } else {
            // A steady pull digs it in (it sets in a boat length or so of pull).
            a.set = std::min(a.set + dt * 0.4f * std::clamp(a.tension / std::max(a.holding, 1.0f), 0.05f, 1.0f), 1.0f);
            a.dragging = false;
        }
        a.at.y = seabed ? seabed({a.at.x, a.at.z}) : a.at.y;
    }
}

namespace {

float approach(float x, float target, float rate)
{
    return x < target ? std::min(x + rate, target) : std::max(x - rate, target);
}

} // namespace

namespace {

// Everything acting on the boat but gravity, for one pose: the water, the
// engine and lower unit, the wind, any lines. The helm stays as set this step.
struct Loads {
    glm::vec3 force{0.0f}, torque{0.0f};
};

Loads boatLoads(Boat& b, const BoatDesign& d, const HullModel& hull, const HullPose& pose, WaterSampler& sea, glm::vec2 wind,
                float h, bool record, const std::function<float(glm::vec2)>& ground)
{
    const glm::mat3 R = glm::mat3_cast(pose.rotation);
    const HydroForces water = hullForces(hull, pose, sea, d.tuning, b.hydro, h);
    if (record)
        b.last = water;
    else
        b.last.slam = std::max(b.last.slam, water.slam);
    // On her cushion a hovercraft's skirt only brushes the water: its fingers give way to a wave instead of
    // ploughing in as a hull would, so the water's push on the raft is softened while the fan is up.
    const float give = d.hover ? 1.0f - 0.7f * b.cushion : 1.0f;
    Loads out{water.force * give, water.torque * give};
    auto push = [&](const glm::vec3& f, const glm::vec3& at) {
        out.force += f;
        out.torque += glm::cross(at - pose.centreOfMass, f);
    };

    // --- A hovercraft's cushion (BoatDesign::hover). The lift fan (on the main diesel, it runs whenever the engine
    //     does: the propeller's pitch, not the revs, sets the push) holds the air under the skirt at up to 1.4 times
    //     the pressure that carries her weight. The cushion leaks out under the skirt's hem, the more the higher it
    //     rides, so it carries her a few cm clear (where the pressure matches her weight): a stiff, damped spring at
    //     nine points over the footprint, over water or over ground. What it costs: the hump of the wave the cushion
    //     pushes ahead on water (Newman and Poole: R = p² B / rho g x a factor that peaks near Froude 0.56), the
    //     momentum of the air the fan swallows, and the skirt's fingers dragging where they touch. ---
    if (d.hover && d.cushionArea > 0.0f) {
        if (record) {
            const float want = (b.driven || b.helmLeft) && !b.engineDrowned ? 1.0f : 0.0f;
            b.cushion += (want - b.cushion) * std::min(h * float(BoatSystem::kSubsteps) / 2.5f, 1.0f); // ~2.5 s to fill the skirt
        }
        const float weight = d.mass * kGravity;
        const float carry = weight / d.cushionArea; // Pa
        const float pmax = 1.4f * carry * b.cushion;
        const glm::vec3 up = R * glm::vec3(0, 1, 0);
        const float L = d.hull.length * 0.88f, B = overallBeam(d.hull) * 0.88f;
        const float share = d.cushionArea / 9.0f;
        const float k = pmax * share / d.hoverGap;                        // each point's stiffness, N/m
        const float c = 2.0f * 0.6f * std::sqrt(std::max(k, 0.0f) * d.mass / 9.0f); // damped to ~0.6 of critical
        float overWater = 0.0f, gapSum = 0.0f;
        for (int i = -1; i <= 1; ++i)
            for (int j = -1; j <= 1; ++j) {
                const glm::vec3 at = pose.position + R * glm::vec3(float(j) * 0.4f * B, 0.0f, float(i) * 0.4f * L);
                const glm::vec2 xz(at.x, at.z);
                const float wet = sea.height(xz);
                const float dry = ground ? ground(xz) : -1e9f;
                const float surface = std::max(wet, dry);
                overWater += wet >= dry ? 1.0f / 9.0f : 0.0f;
                const float gap = at.y - surface;
                gapSum += gap / 9.0f;
                const glm::vec3 v = pose.velocity + glm::cross(pose.angularVelocity, at - pose.centreOfMass);
                if (gap < d.hoverGap && pmax > 0.0f) {
                    const float p = pmax * std::clamp(1.0f - gap / d.hoverGap, 0.0f, 1.0f);
                    push(up * (p * share) - glm::vec3(0.0f, c * v.y, 0.0f), at);
                }
                // The fingers where they touch (within 8 cm): water barely holds them, ground scrubs.
                const float touch = std::clamp(1.0f - gap / 0.08f, 0.0f, 1.0f);
                glm::vec3 slide(v.x, 0.0f, v.z);
                const float sv = glm::length(slide);
                if (touch > 0.0f && sv > 1e-3f) {
                    const float mu = wet >= dry ? 0.03f : 0.15f;
                    push(-slide / (sv + 0.5f) * (mu * weight / 9.0f * touch * b.cushion), at);
                }
            }
        glm::vec3 run(pose.velocity.x, 0.0f, pose.velocity.z);
        const float speed = glm::length(run);
        if (speed > 1e-3f && b.cushion > 0.0f) {
            const float fr = speed / std::sqrt(kGravity * L);
            const float hump = fr < 0.56f ? (fr / 0.56f) * (fr / 0.56f) : (0.56f / fr) * (0.56f / fr);
            const float wave = 2.0f * (pmax / 1.4f) * (pmax / 1.4f) * B / (kWaterDensity * kGravity) * hump * overWater;
            const float momentum = kAirDensity * d.liftFlow * b.cushion * speed;
            push(-run / speed * (wave + momentum), pose.centreOfMass);
        }
        if (record)
            b.hoverGap = gapSum;
    }

    // --- The propeller: pushes only while it bites water ---
    const glm::vec3 prop = pose.position + R * d.propeller;
    const float propDepth = sea.height({prop.x, prop.z}) - prop.y;
    const float bite = d.airProp ? 1.0f : std::clamp((propDepth + 0.05f) / 0.3f, 0.0f, 1.0f); // (an air prop always bites)
    const glm::vec3 flow = sea.velocity({prop.x, prop.z});
    const glm::vec3 vProp = pose.velocity + glm::cross(pose.angularVelocity, prop - pose.centreOfMass) - flow;
    const float swing = (d.inboard && !d.azimuth) || d.airProp ? 0.0f : b.steer; // an inboard's shaft (an airboat's stand) points straight ahead
    const glm::vec3 thrustDir = R * glm::vec3(std::sin(swing), 0.0f, std::cos(swing));
    const float advance = glm::dot(vProp, thrustDir);
    float thrust = 0.0f;
    if (b.engine >= 0.0f)
        thrust = std::min(d.staticThrust, d.propEfficiency * d.power / std::max(advance, 0.5f)) * b.engine;
    else
        thrust = d.staticThrust * d.reverseShare * b.engine;
    thrust *= bite;
    push(thrustDir * thrust, prop);
    if (record) {
        b.propDepth = propDepth;
        b.thrustNow = thrust;
        // Revs: the load holds them down; out of the water the engine races.
        b.rpm = 700.0f + (d.maxRpm - 700.0f) * std::min(std::abs(b.engine) * (1.0f + 0.3f * (1.0f - bite)), 1.0f);
    }

    // --- A submarine (BoatDesign::submarine). Diving vents the main tanks (in about 20 s they are full and she hangs
    //     neutral); the vertical thrusters fly her up and down and, let go, hold her depth (an autopilot, as the real
    //     ones have). Rising to within a couple of metres of the top blows the tanks with air and she pops up to float
    //     on them. Nobody at the controls: she blows and surfaces (the drop-weight rule). The lateral thruster at the
    //     stern turns her. ---
    if (d.submarine) {
        const glm::vec3 top = pose.position + R * glm::vec3(0.0f, d.hull.depth, 0.0f);
        const float depth = std::max(sea.height({top.x, top.z}) - top.y, 0.0f);
        const bool manned = b.driven || b.helmLeft;
        if (record) {
            const float dt = h * float(BoatSystem::kSubsteps);
            if (manned && b.controls.dive > 0.1f)
                b.mainBallast = std::min(b.mainBallast + dt / 20.0f, 1.0f); // vents open, sea in through the grates
            else if (!manned || (b.controls.dive < -0.1f && depth < 2.0f))
                b.mainBallast = std::max(b.mainBallast - dt / 10.0f, 0.0f); // air from the bottles
            b.depth = depth;
        }
        push(glm::vec3(0.0f, -d.ballastMass * b.mainBallast * kGravity, 0.0f), pose.position + R * d.ballastAt);
        float lift = 0.0f;
        if (manned && std::abs(b.controls.dive) > 0.1f)
            lift = -b.controls.dive * d.verticalThrust;
        else if (manned && b.mainBallast > 0.99f)
            lift = std::clamp(-pose.velocity.y * d.mass * 3.0f, -d.verticalThrust, d.verticalThrust);
        push(R * glm::vec3(0.0f, lift, 0.0f), pose.centreOfMass);
        push(R * glm::vec3(d.sideThrust * std::clamp(b.steer / std::max(d.maxSteer, 0.01f), -1.0f, 1.0f), 0.0f, 0.0f),
             pose.position + R * d.sideThrustAt);
    }

    // --- An airboat's rudders: wings in the propeller's wash, in air. At rest they still turn her (the
    //     wash is all the flow they need); without throttle she hardly steers at all, as the real ones. ---
    if (d.airProp) {
        const glm::vec3 at = pose.position + R * d.rudder;
        glm::vec3 vAir = pose.velocity + glm::cross(pose.angularVelocity, at - pose.centreOfMass) - glm::vec3(wind.x, 0.0f, wind.y);
        const glm::vec3 ahead = R * glm::vec3(0, 0, 1);
        const float u = std::max(glm::dot(vAir, ahead), 0.0f);
        const float wash = std::sqrt(u * u + 2.0f * std::max(thrust, 0.0f) / (kAirDensity * std::max(d.propDisc, 0.1f)));
        vAir += ahead * (wash - u);
        const glm::vec3 side = R * glm::vec3(std::cos(b.steer), 0.0f, -std::sin(b.steer));
        const float vn = glm::dot(vAir, side);
        const float va = std::abs(glm::dot(vAir, R * glm::vec3(std::sin(b.steer), 0.0f, std::cos(b.steer))));
        const float alpha = std::clamp(vn, -0.3f * va, 0.3f * va);
        const float f = 0.5f * kAirDensity * d.finArea * (glm::two_pi<float>() * va * alpha + 1.2f * std::abs(vn) * vn);
        push(-side * f, at);
    } else
    // --- The lower unit (or an inboard's rudder in the prop wash): a small wing that grips
    //     sideways and steers, and its drag ---
    {
        const bool rudder = d.inboard && !d.azimuth; // (an azimuth thruster's own strut is its fin)
        const glm::vec3 finAt = rudder ? pose.position + R * d.rudder : prop;
        glm::vec3 vFin = rudder ? pose.velocity + glm::cross(pose.angularVelocity, finAt - pose.centreOfMass) - flow : vProp;
        if (rudder && thrust > 0.0f) {
            // In the slipstream of a working prop (actuator disc: v² + 2T / rho A), so the rudder bites at a standstill.
            const glm::vec3 ahead = R * glm::vec3(0, 0, 1);
            const float u = std::max(glm::dot(vFin, ahead), 0.0f);
            const float wash = std::sqrt(u * u + 2.0f * thrust / (kWaterDensity * std::max(d.propDisc, 0.01f)));
            vFin += ahead * (wash - u);
        }
        const glm::vec3 side = R * glm::vec3(std::cos(b.steer), 0.0f, -std::sin(b.steer));
        const float vn = glm::dot(vFin, side);
        const float va = std::abs(glm::dot(vFin, R * glm::vec3(std::sin(b.steer), 0.0f, std::cos(b.steer))));
        const float alpha = std::clamp(vn, -0.3f * va, 0.3f * va); // stalls past ~17 degrees
        const float f = 0.5f * kWaterDensity * d.finArea * (glm::two_pi<float>() * va * alpha + 1.2f * std::abs(vn) * vn);
        push(-side * f * bite, finAt);
        const glm::vec3 along = R * glm::vec3(0, 0, 1);
        const float u = glm::dot(vProp, along);
        const float wet = std::clamp((propDepth + 0.3f) / 0.4f, 0.0f, 1.0f);
        push(-along * (0.5f * kWaterDensity * d.appendageDrag * std::abs(u) * u * wet), prop);
    }

    // --- The wind on the topsides ---
    {
        const glm::vec3 air = glm::vec3(wind.x, 0.0f, wind.y) - pose.velocity;
        const glm::vec3 local = glm::transpose(R) * air;
        const glm::vec3 f(0.5f * kAirDensity * 1.0f * d.windageSide * std::abs(local.x) * local.x, 0.0f,
                          0.5f * kAirDensity * 0.7f * d.windageFront * std::abs(local.z) * local.z);
        push(R * f, pose.position + R * glm::vec3(0.0f, d.windageHeight, d.windageForward));
    }

    // --- Left alone: tied to the dock, or riding to an anchor ---
    if (!b.driven && b.moored) {
        auto line = [&](const glm::vec3& local, const glm::vec3& to, float slack, float share) {
            const glm::vec3 at = pose.position + R * local;
            glm::vec3 off = to - at;
            off.y = 0.0f;
            const float len = glm::length(off);
            if (len <= slack || len < 1e-4f)
                return;
            const glm::vec3 dir = off / len;
            const glm::vec3 v = pose.velocity + glm::cross(pose.angularVelocity, at - pose.centreOfMass);
            const float k = d.mass * 1.2f * share, c = d.mass * 1.4f * share;
            const float pull = std::max(k * (len - slack) - c * glm::dot(v, dir), 0.0f);
            push(dir * std::min(pull, d.mass * 6.0f), at);
        };
        if (b.moored) {
            line({0.0f, d.hull.depth, d.hull.length * 0.4f}, b.mooringBow, 0.15f, 0.5f);
            line({0.0f, d.hull.depth, -d.hull.length * 0.42f}, b.mooringStern, 0.15f, 0.5f);
        }
    }
    // The anchor's rode, wherever it lies (even with someone at the helm, until it's weighed).
    if (b.anchor.state != BoatAnchor::State::Stowed && b.anchor.state != BoatAnchor::State::Falling) {
        const glm::vec3 bowLocal(0.0f, hull.sheerFore, d.hull.length * 0.47f);
        const glm::vec3 bow = pose.position + R * bowLocal;
        const glm::vec3 to = b.anchor.at - bow;
        const glm::vec2 lvl(to.x, to.z);
        const float x = glm::length(lvl);
        const glm::vec2 pull = catenary(bow.y - b.anchor.at.y, x, b.anchor.rode, d.rodeWeight, d.mass * 2.0f);
        const glm::vec3 dir = x > 1e-4f ? glm::vec3(lvl.x, 0.0f, lvl.y) / x : glm::vec3(0.0f);
        // Chain dragged sideways through the water damps her sheering about.
        const glm::vec3 v = pose.velocity + glm::cross(pose.angularVelocity, bow - pose.centreOfMass);
        const float damp = pull.x > 0.0f ? d.mass * 0.25f * glm::dot(v, dir) : 0.0f;
        const float level = std::clamp(pull.x - damp, 0.0f, d.mass * 8.0f);
        push(dir * level + glm::vec3(0.0f, -pull.y, 0.0f), bow);
        if (record)
            b.anchor.tension = level;
    }
    // People standing on her: their weight where they stand.
    for (const Boat::Load& l : b.loads)
        push(l.force, pose.position + R * l.at);
    return out;
}

} // namespace

void BoatSystem::beforePhysics(WaterSystem& water, glm::vec2 wind, float dt, glm::vec3 focus, bool useFocus)
{
    JPH::BodyInterface& bi = m_physics.bodies();
    SeaSampler sea(water);
    SeaPatch patch(sea);
    const glm::vec3 gravity = m_physics.gravity();
    for (auto& bp : m_boats) {
        Boat& b = *bp;
        const BoatDesign& d = design(b);
        const HullModel& hull = boatHull(b.model);

        // On its trailer: the game holds it on the bunks (Simulation::stepCarriedBoats).
        if (b.carrier) {
            water.wakes().stop(b.id);
            b.loads.clear();
            b.throttle = b.engine = b.rpm = 0.0f;
            b.last = {};
            continue;
        }

        // Tied up or anchored far from the player: hold it still and skip the water's sums
        // (not while it is taking on water, or settling to the bottom).
        const glm::vec2 off(b.current.position.x - focus.x, b.current.position.z - focus.z);
        const bool quiet = (b.holes.empty() && b.flood <= 0.0f) || (b.sunk && glm::length(b.velocity) < 0.05f);
        const bool sleep =
            useFocus && quiet && !b.driven && (b.moored || b.anchored) && glm::dot(off, off) > kAwakeRange * kAwakeRange;
        if (sleep != b.asleep) {
            b.asleep = sleep;
            bi.SetGravityFactor(b.body, sleep ? 0.0f : 1.0f);
            bi.SetLinearAndAngularVelocity(b.body, JPH::Vec3::sZero(), JPH::Vec3::sZero());
        }
        if (sleep) {
            water.wakes().stop(b.id);
            b.loads.clear();
            continue;
        }
        // Tied up or anchored with nobody near: ride the swell on a few samples, no hull sums.
        const bool riding = useFocus && quiet && !b.driven && !b.sunk && b.flood <= 0.0f && !b.helmLeft && (b.moored || b.anchored) &&
                            glm::dot(off, off) > kRideRange * kRideRange;
        if (riding != b.riding) {
            b.riding = riding;
            bi.SetGravityFactor(b.body, riding ? 0.0f : 1.0f);
        }
        if (riding) {
            ride(b, d, water, dt);
            water.wakes().stop(b.id);
            b.loads.clear();
            continue;
        }
        stepAnchor(b, water, dt);
        // The other boats' wakes that reach this one (its own runs out behind it).
        water.wakes().ringsNear({b.current.position.x, b.current.position.z}, 0.5f * d.hull.length, b.id, water.clock(), m_wakeRings);
        sea.wakes = &m_wakeRings;

        // --- The helm: throttle lever, engine spool, the outboard swinging ---
        if (!b.driven) {
            // Nobody at the wheel. Stood up from it with the engine running: the wheel stays where it
            // was left and the engine idles in gear (she ticks over at a knot or two and slowly turns).
            const float steer = b.controls.steer;
            b.controls = {};
            if (b.helmLeft && !b.engineDrowned) {
                b.controls.steer = steer;
                b.controls.throttle = 0.05f;
            }
        }
        b.throttle = approach(b.throttle, std::clamp(b.controls.throttle, -1.0f, 1.0f), d.throttleRate * dt);
        b.engine += ((b.engineDrowned ? 0.0f : b.throttle) - b.engine) * (1.0f - std::exp(-dt / std::max(d.spoolTime, 0.05f)));

        // Water aboard: what comes in this step and the push of its weight (fixed to the hull for the substeps).
        glm::vec3 floodForce(0.0f), floodAt(0.0f);
        flooding(b, d, hull, sea, dt, floodForce, floodAt);
        const glm::quat floodRot = glm::normalize(toGlm(bi.GetRotation(b.body)));
        const glm::vec3 floodLocal = glm::inverse(floodRot) * floodForce;
        // At speed the water's load on the lower unit limits how far the helm will swing it.
        const float fast = std::clamp((glm::length(b.velocity) - 6.0f) / 14.0f, 0.0f, 1.0f);
        const float lock = d.maxSteer * (1.0f - (1.0f - d.lockAtSpeed) * fast);
        b.steer = approach(b.steer, std::clamp(b.controls.steer, -1.0f, 1.0f) * lock, d.steerRate * dt);

        // Far off and under way: the cheap cruise (no hull sums). The water forces come back
        // well before anyone can see the hull work (kHullRange).
        const bool coarse = useFocus && quiet && b.flood <= 0.0f && !b.sunk && glm::dot(off, off) > kHullRange * kHullRange;
        if (coarse != b.coarse) {
            b.coarse = coarse;
            bi.SetGravityFactor(b.body, coarse ? 0.0f : 1.0f);
        }
        if (coarse) {
            cruise(b, d, water, dt);
            water.wakes().stop(b.id);
            b.loads.clear();
            continue;
        }
        HullPose pose;
        pose.position = toGlm(bi.GetPosition(b.body));
        pose.rotation = glm::normalize(toGlm(bi.GetRotation(b.body)));
        pose.velocity = toGlm(bi.GetLinearVelocity(b.body));
        pose.angularVelocity = toGlm(bi.GetAngularVelocity(b.body));
        pose.centreOfMass = toGlm(bi.GetCenterOfMassPosition(b.body));
        const glm::vec3 comLocal = glm::inverse(pose.rotation) * (pose.centreOfMass - pose.position);
        const JPH::Mat44 invI = bi.GetInverseInertia(b.body);
        glm::mat3 invInertiaWorld;
        for (int c = 0; c < 3; ++c)
            for (int r = 0; r < 3; ++r)
                invInertiaWorld[c][r] = invI(uint32_t(r), uint32_t(c));
        const glm::mat3 R0 = glm::mat3_cast(pose.rotation);
        const glm::mat3 invInertiaLocal = glm::transpose(R0) * invInertiaWorld * R0;

        // The water's forces are stiff (a planing bottom at 20 m/s): ride a ghost
        // copy of the boat through the step in small substeps, then hand Jolt the
        // average force and torque that carry the real body to the same speeds.
        // Jolt still does every collision (docks, the shore, other boats).
        const glm::vec3 v0 = pose.velocity, w0 = pose.angularVelocity;
        const float h = dt / float(kSubsteps);
        b.last.slam = 0.0f;
        // Chines and strakes shed vortices as the hull rolls: damping about the keel line.
        const float rollInertia = 1.0f / std::max(invInertiaLocal[2][2], 1e-9f);
        const float rollCritical = 2.0f * std::sqrt(d.mass * 9.81f * 0.3f * overallBeam(d.hull) * rollInertia);
        // The sea under the hull, sampled once for all the substeps (see SeaPatch).
        {
            const glm::vec3 fwd = R0 * glm::vec3(0.0f, 0.0f, 1.0f);
            const float margin = 0.6f + glm::length(pose.velocity) * dt;
            patch.build({pose.centreOfMass.x, pose.centreOfMass.z}, {fwd.x, fwd.z}, 0.5f * d.hull.length + margin,
                          0.5f * overallBeam(d.hull) + margin);
        }
        for (int k = 0; k < kSubsteps; ++k) {
            Loads l = boatLoads(b, d, hull, pose, patch, wind, h, k == 0, ground);
            if (b.flood > 0.0f) {
                const glm::vec3 f = pose.rotation * floodLocal;
                l.force += f;
                l.torque += glm::cross(pose.position + pose.rotation * floodAt - pose.centreOfMass, f);
            }
            {
                const glm::vec3 keel = pose.rotation * glm::vec3(0, 0, 1);
                const float rollRate = glm::dot(pose.angularVelocity, keel);
                const float wet = std::min(b.last.wetArea / 6.0f, 1.0f);
                l.torque -= keel * (d.rollDamping * rollCritical * wet * rollRate);
                if (b.driven && d.riderBalance > 0.0f) {
                    const glm::vec3 up = pose.rotation * glm::vec3(0, 1, 0);
                    const float lean = std::asin(std::clamp(glm::dot(glm::cross(glm::vec3(0, 1, 0), up), keel), -1.0f, 1.0f));
                    const float k = d.riderBalance * d.mass * 9.81f * 0.3f;
                    l.torque -= keel * (k * lean + 0.5f * rollCritical * rollRate);
                }
            }
            const glm::mat3 Rk = glm::mat3_cast(pose.rotation);
            const glm::mat3 invIk = Rk * invInertiaLocal * glm::transpose(Rk);
            pose.velocity += (l.force / d.mass + gravity) * h;
            pose.angularVelocity += invIk * l.torque * h;
            pose.centreOfMass += pose.velocity * h;
            const glm::quat spin(0.0f, pose.angularVelocity.x, pose.angularVelocity.y, pose.angularVelocity.z);
            pose.rotation = glm::normalize(pose.rotation + (spin * pose.rotation) * (0.5f * h));
            pose.position = pose.centreOfMass - pose.rotation * comLocal;
        }
        // The wake it leaves: a ring of waves from the stern every fraction of a wavelength, as big as the
        // work its wave-making drag does (planing hulls leave the hump behind, so a small wake).
        {
            const glm::vec3 fwd = R0 * glm::vec3(0, 0, 1);
            const glm::vec3 stern = toGlm(bi.GetPosition(b.body)) - fwd * (0.35f * d.hull.length);
            const glm::vec2 vel(v0.x, v0.z);
            const float U = glm::length(vel);
            const float fn = U / std::sqrt(9.81f * d.hull.length);
            const float x = fn / 0.55f;
            const float share = std::max(d.tuning.waveMaking * fn * fn * fn * fn * std::exp(-x * x * x * x), 0.04f * std::min(fn, 1.0f));
            const float drag = b.last.displaced > 0.0f ? share * 1000.0f * 9.81f * b.last.displaced : 0.0f;
            water.wakes().emit(b.id, {stern.x, stern.z}, vel, d.hull.length, overallBeam(d.hull), drag, water.clock());
        }
        const glm::vec3 force = d.mass * ((pose.velocity - v0) / dt - gravity);
        const glm::vec3 torque = glm::inverse(invInertiaWorld) * ((pose.angularVelocity - w0) / dt);
        bi.AddForce(b.body, toJolt(force));
        bi.AddTorque(b.body, toJolt(torque));
        b.loads.clear();
    }
}

void BoatSystem::cruise(Boat& b, const BoatDesign& d, WaterSystem& water, float dt)
{
    // Speed: the engine's share of the boat's top speed (less astern), reached over a few seconds.
    // Turns: the outboard's angle at that speed, about as tight as the hull model turns.
    // Height: at its waterline on the still lake, level, its heading kept.
    JPH::BodyInterface& bi = m_physics.bodies();
    const glm::vec3 pos = toGlm(bi.GetPosition(b.body));
    const glm::quat rot = glm::normalize(toGlm(bi.GetRotation(b.body)));
    glm::vec3 fwd = rot * glm::vec3(0.0f, 0.0f, 1.0f);
    fwd.y = 0.0f;
    fwd = glm::length(fwd) > 1e-3f ? glm::normalize(fwd) : glm::vec3(0.0f, 0.0f, 1.0f);
    const float share = b.engine >= 0.0f ? b.engine : b.engine * d.reverseShare;
    const glm::vec3 v = toGlm(bi.GetLinearVelocity(b.body));
    const glm::vec3 want = fwd * (share * d.topSpeed * 0.85f);
    glm::vec3 flat(v.x, 0.0f, v.z);
    flat += (want - flat) * std::min(dt / 3.0f, 1.0f);
    const float speed = glm::dot(flat, fwd);
    const float yawRate = std::clamp(-b.steer * speed / std::max(0.6f * d.hull.length, 2.0f), -0.6f, 0.6f); // (+ steer = right)
    static std::vector<float> drafts; // (worked out once a model: it solves for the waterline)
    if (drafts.size() <= size_t(b.model))
        drafts.resize(size_t(b.model) + 1, -1.0f);
    if (drafts[size_t(b.model)] < 0.0f)
        drafts[size_t(b.model)] = boatRestWaterline(b.model);
    const float y = water.stillLevel() - drafts[size_t(b.model)];
    const glm::vec3 up = rot * glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 level = glm::cross(up, glm::vec3(0.0f, 1.0f, 0.0f)) * 2.0f; // righting, no roll or pitch kept
    bi.SetLinearAndAngularVelocity(b.body, toJolt(glm::vec3(flat.x, (y - pos.y) / 0.5f, flat.z)),
                                   toJolt(glm::vec3(level.x, yawRate, level.z)));
    b.last.slam = 0.0f;
}

void BoatSystem::ride(Boat& b, const BoatDesign& d, WaterSystem& water, float dt)
{
    // Where the hull would float at rest, lifted, pitched and rolled with the sea under it, reached
    // over a fraction of a second (a hull doesn't follow every ripple). Held where it lies on its lines.
    JPH::BodyInterface& bi = m_physics.bodies();
    const glm::vec3 pos = toGlm(bi.GetPosition(b.body));
    const glm::quat rot = glm::normalize(toGlm(bi.GetRotation(b.body)));
    glm::vec3 fwd = rot * glm::vec3(0.0f, 0.0f, 1.0f);
    fwd.y = 0.0f;
    fwd = glm::length(fwd) > 1e-3f ? glm::normalize(fwd) : glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 side(fwd.z, 0.0f, -fwd.x);
    static std::vector<float> drafts; // (worked out once a model: it solves for the waterline)
    if (drafts.size() <= size_t(b.model))
        drafts.resize(size_t(b.model) + 1, -1.0f);
    if (drafts[size_t(b.model)] < 0.0f)
        drafts[size_t(b.model)] = boatRestWaterline(b.model);
    const float L = 0.35f * d.hull.length, B = 0.35f * overallBeam(d.hull);
    auto sea = [&](const glm::vec3& p) { return water.heightAt({p.x, p.z}); };
    const float bow = sea(pos + fwd * L), stern = sea(pos - fwd * L);
    const float port = sea(pos + side * B), starboard = sea(pos - side * B);
    const float y = 0.25f * (bow + stern + port + starboard) - drafts[size_t(b.model)];
    const float pitch = std::atan2(bow - stern, 2.0f * L);  // bow up: +
    const float roll = std::atan2(port - starboard, 2.0f * B); // port side up: +
    const float yaw = std::atan2(fwd.x, fwd.z);
    const glm::quat want = glm::angleAxis(yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(-pitch, glm::vec3(1, 0, 0)) * glm::angleAxis(roll, glm::vec3(0, 0, 1));
    glm::quat delta = want * glm::inverse(rot);
    if (delta.w < 0.0f)
        delta = -delta;
    const float angle = 2.0f * std::acos(std::clamp(delta.w, -1.0f, 1.0f));
    const glm::vec3 axis = angle > 1e-5f ? glm::vec3(delta.x, delta.y, delta.z) / std::sin(0.5f * angle) : glm::vec3(0.0f);
    constexpr float kFollow = 0.35f; // s
    const glm::vec3 v = toGlm(bi.GetLinearVelocity(b.body));
    const float settle = std::exp(-dt / 0.5f); // its lines take up any way it had
    bi.SetLinearAndAngularVelocity(b.body, toJolt(glm::vec3(v.x * settle, (y - pos.y) / kFollow, v.z * settle)), toJolt(axis * (angle / kFollow)));
    b.last.slam = 0.0f;
}

void BoatSystem::afterPhysics(float dt)
{
    const JPH::BodyInterface& bi = m_physics.bodies();
    for (auto& bp : m_boats) {
        Boat& b = *bp;
        b.previous = b.current;
        b.current.position = toGlm(bi.GetPosition(b.body));
        b.current.rotation = glm::normalize(toGlm(bi.GetRotation(b.body)));
        b.velocity = toGlm(bi.GetLinearVelocity(b.body));
        b.angularVelocity = toGlm(bi.GetAngularVelocity(b.body));
        const float kick = b.last.slam / (design(b).mass * 9.81f);
        b.slamShake = std::max(b.slamShake * std::exp(-dt * 6.0f), kick);
        placeWalk(b);
    }
}

// ---------------------------------------------------------------------------
// Damage (water milestone 4): holes, water coming aboard, sinking.
//
// Water through a hole follows the orifice law, Q = Cd A sqrt(2 g dh), Cd 0.6,
// dh the sea's head over the hole less the water's head inside. A sea higher
// than the gunwale pours over it like a weir (Q = 1.7 w H^1.5). The water
// aboard lies level (world) inside the hull; its weight presses on the hull
// shell where it lies, so it runs to the low side as the boat heels or trims
// (the free-surface effect that rolls swamped boats over). Once the sea is
// in over the gunwale, or through a hole into a full hull, the inside and the
// outside are one body of water: their pressures cancel and nothing but the
// boat's foam and air chambers holds it up. Research doc part 5.
// ---------------------------------------------------------------------------

namespace {

constexpr float kOrifice = 0.6f; // discharge coefficient of a ragged hole

// Is a point (hull frame) inside the hull's shell, below the gunwale? How far inside (m) it is, if so.
float insideHull(const HullModel& hull, const glm::vec3& p)
{
    const HullShape& s = hull.shape;
    const float t = (p.z + s.length * 0.5f) / s.length;
    if (t < 0.0f || t > 1.0f)
        return -1.0f;
    const HullModel::Station st = hull.station(t);
    if (p.y < st.keelY || p.y > st.sheerY)
        return -1.0f;
    const int n = std::max(s.hulls, 1);
    float best = -1.0f;
    for (int k = 0; k < n; ++k) {
        const float cx = (float(k) - float(n - 1) * 0.5f) * s.hullSpacing;
        const float hw = HullModel::halfWidthAt(st, p.y);
        const float in = hw - std::abs(p.x - cx);
        if (in >= 0.0f)
            best = std::max(best, std::min({in, p.y - st.keelY, st.sheerY - p.y}));
    }
    return best;
}

// How much of a round's hole: entry radius (m) and the exit's as a multiple of it, by material.
float roundRadius(BoatRound r)
{
    switch (r) {
    case BoatRound::Handgun: return 0.0055f; // 9 mm and .45 with the gelcoat cracked round it
    case BoatRound::Smg: return 0.005f;
    case BoatRound::Rifle: return 0.0045f;
    case BoatRound::Shotgun: return 0.012f;  // nine buckshot pellets punched close together (the area of all nine)
    case BoatRound::Arrow: return 0.004f;    // the shaft plugs most of its own hole
    }
    return 0.005f;
}

float exitScale(HullMaterial m, BoatRound r)
{
    // A round leaving a fibreglass skin blows out a crater of shattered laminate several times its own
    // width (spalling); aluminium tears a little; polyethylene closes up behind it.
    const float fast = r == BoatRound::Rifle ? 1.4f : 1.0f;
    switch (m) {
    case HullMaterial::Fibreglass: return 3.2f * fast;
    case HullMaterial::Aluminium: return 1.4f * fast;
    case HullMaterial::Polyethylene: return 0.9f;
    case HullMaterial::Steel: return 0.0f;
    }
    return 1.0f;
}

} // namespace

void BoatSystem::addHole(Boat& b, const glm::vec3& at, float area)
{
    if (area <= 0.0f)
        return;
    for (BoatHole& h : b.holes)
        if (glm::length(h.at - at) < 0.08f) {
            h.area += area;
            return;
        }
    if (b.holes.size() >= 96) {
        // Riddled: fold it into the nearest one.
        auto it = std::min_element(b.holes.begin(), b.holes.end(),
                                   [&](const BoatHole& x, const BoatHole& y) { return glm::length(x.at - at) < glm::length(y.at - at); });
        it->area += area;
        return;
    }
    b.holes.push_back({at, area});
}

Boat* BoatSystem::struck(const glm::vec3& point, float reach) { return nearest(point, reach); }

int BoatSystem::shoot(Boat& b, const glm::vec3& point, const glm::vec3& dir, BoatRound round, WaterSystem& water)
{
    const BoatDesign& d = design(b);
    const HullModel& hull = boatHull(b.model);
    if (d.material == HullMaterial::Steel)
        return 0; // sparks
    const glm::quat inv = glm::inverse(b.current.rotation);
    const glm::vec3 local = inv * (point - b.current.position);
    const glm::vec3 ldir = glm::normalize(inv * dir);
    // Water stops a round fast: below a foot or so it no longer goes through a hull.
    auto depth = [&](const glm::vec3& l) {
        const glm::vec3 w = b.current.position + b.current.rotation * l;
        return water.heightAt({w.x, w.z}) - w.y;
    };
    const float r = roundRadius(round);
    const float entryArea = glm::pi<float>() * r * r * (d.material == HullMaterial::Fibreglass ? 1.3f : 1.0f);
    int made = 0;

    // A RIB's collar: a round in the upper side lets one chamber down.
    if (d.collar > 0.0f) {
        const float t = std::clamp((local.z + d.hull.length * 0.5f) / d.hull.length, 0.0f, 1.0f);
        const HullModel::Station st = hull.station(t);
        if (local.y > st.sheerY - 0.55f && std::abs(local.x) > st.sheer - 0.45f) {
            const int chamber = std::clamp(int(t * 2.5f) + (local.x > 0.0f ? 0 : 2), 0, 4); // two a side, one round the bow
            const int bit = t > 0.8f ? 4 : chamber;
            if (b.collarChambers & (1 << bit)) {
                b.collarChambers &= ~(1 << bit);
                b.collarLeft = std::max(b.collarLeft - 0.2f, 0.0f);
                ++made;
            }
            return made; // the tube takes it; the hull inside is untouched
        }
    }

    // In through the skin, if that's where it struck (and not the deck, a seat, the console).
    const float onShell = insideHull(hull, local - ldir * 0.02f);
    const bool hitShell = onShell < 0.0f && insideHull(hull, local + ldir * 0.06f) >= 0.0f;
    if (hitShell && depth(local) < 0.3f) {
        addHole(b, local, entryArea);
        ++made;
    }
    // Shot and arrows stay inside; a bullet carries on until it leaves the hull again.
    if (round == BoatRound::Shotgun || round == BoatRound::Arrow)
        return made;
    bool entered = false;
    glm::vec3 last = local;
    for (float s = 0.0f; s < 2.0f * d.hull.depth + overallBeam(d.hull); s += 0.03f) {
        const glm::vec3 p = local + ldir * s;
        const bool in = insideHull(hull, p) >= 0.0f;
        if (in) {
            entered = true;
            last = p;
        } else if (entered) {
            // Out: through the shell (not up out of the open cockpit).
            const float t = std::clamp((last.z + d.hull.length * 0.5f) / d.hull.length, 0.0f, 1.0f);
            if (last.y < hull.station(t).sheerY - 0.06f) { // (the water behind the skin doesn't stop it going out)
                const float rx = r * exitScale(d.material, round);
                addHole(b, last, glm::pi<float>() * rx * rx);
                ++made;
            }
            break;
        }
    }
    return made;
}

void BoatSystem::blast(const glm::vec3& centre, float radius, float strength)
{
    JPH::BodyInterface& bi = m_physics.bodies();
    for (auto& bp : m_boats) {
        Boat& b = *bp;
        const BoatDesign& d = design(b);
        const HullModel& hull = boatHull(b.model);
        const glm::vec3 local = glm::inverse(b.current.rotation) * (centre - b.current.position);
        const float half = overallBeam(d.hull) * 0.5f;
        const glm::vec3 lo(-half, 0.0f, -d.hull.length * 0.5f), hi(half, d.hull.depth, d.hull.length * 0.5f);
        const glm::vec3 near = glm::clamp(local, lo, hi);
        const float dist = glm::length(local - near);
        if (dist > radius)
            continue;
        const float close = 1.0f - dist / radius;
        // The shove (the same scale the blasts give everything else).
        const glm::vec3 nearWorld = b.current.position + b.current.rotation * near;
        glm::vec3 away = nearWorld - centre;
        away = glm::length(away) > 1e-3f ? glm::normalize(away + glm::vec3(0.0f, 0.4f, 0.0f)) : glm::vec3(0, 1, 0);
        // A blast pushes on what faces it: the hull's side area, not its weight (a canoe flies, a tug rocks).
        const float face = d.hull.length * (d.hull.depth + 0.5f);
        bi.AddImpulse(b.body, toJolt(away * (strength * 40.0f * face * close)), toJolt(nearWorld));
        b.asleep = false;
        bi.SetGravityFactor(b.body, 1.0f);
        // The hole: torn where the hull is nearest the blast, if it is close enough to tear it.
        const float tear = 0.6f * radius;
        if (dist > tear)
            continue;
        const float k = 1.0f - dist / tear;
        float area = std::min(0.6f, 0.03f * strength * k * k);
        if (d.material == HullMaterial::Steel)
            area *= 0.25f;
        else if (d.material == HullMaterial::Aluminium)
            area *= 0.8f;
        const float t = std::clamp((near.z + d.hull.length * 0.5f) / d.hull.length, 0.0f, 1.0f);
        const HullModel::Station st = hull.station(t);
        const float y = std::clamp(local.y, st.keelY + 0.05f, st.sheerY - 0.1f);
        const int n = std::max(d.hull.hulls, 1);
        int nearestHull = 0;
        for (int kk = 0; kk < n; ++kk)
            if (std::abs(local.x - (float(kk) - float(n - 1) * 0.5f) * d.hull.hullSpacing) <
                std::abs(local.x - (float(nearestHull) - float(n - 1) * 0.5f) * d.hull.hullSpacing))
                nearestHull = kk;
        const float cx = (float(nearestHull) - float(n - 1) * 0.5f) * d.hull.hullSpacing;
        const float x = cx + (local.x >= cx ? 1.0f : -1.0f) * HullModel::halfWidthAt(st, y) * 0.98f;
        addHole(b, {x, y, st.z}, area);
        if (d.collar > 0.0f && dist < 3.0f) {
            const int gone = 1 + int(k * 2.5f);
            for (int g = 0; g < gone && b.collarChambers; ++g)
                for (int bit = 0; bit < 5; ++bit)
                    if (b.collarChambers & (1 << bit)) {
                        b.collarChambers &= ~(1 << bit);
                        b.collarLeft = std::max(b.collarLeft - 0.2f, 0.0f);
                        break;
                    }
        }
    }
}

void BoatSystem::flooding(Boat& b, const BoatDesign& d, const HullModel& hull, SeaSampler& sea, float dt, glm::vec3& force,
                          glm::vec3& forceAt)
{
    force = glm::vec3(0.0f);
    forceAt = glm::vec3(0.0f);
    JPH::BodyInterface& bi = m_physics.bodies();
    const glm::vec3 pos = toGlm(bi.GetPosition(b.body));
    const glm::quat rot = glm::normalize(toGlm(bi.GetRotation(b.body)));
    const glm::quat inv = glm::inverse(rot);
    auto world = [&](const glm::vec3& l) { return pos + rot * l; };
    const HullShape& s = d.hull;
    const int n = std::max(s.hulls, 1);

    // The gunwale, all round: the lowest point of it is as high as the water inside can stand.
    constexpr int kGunwale = 9;
    float lowest = 1e9f, highestOver = -1e9f, weir = 0.0f;
    glm::vec3 lowPoint(0.0f);
    for (int i = 0; i < kGunwale; ++i) {
        const float t = 0.04f + 0.92f * float(i) / float(kGunwale - 1);
        const HullModel::Station st = hull.station(t);
        for (int k = 0; k < n; ++k) {
            const float cx = (float(k) - float(n - 1) * 0.5f) * s.hullSpacing;
            for (int side = -1; side <= 1; side += 2) {
                const glm::vec3 w = world({cx + float(side) * st.sheer, st.sheerY, st.z});
                const float sea_h = sea.height({w.x, w.z});
                if (w.y < lowest) {
                    lowest = w.y;
                    lowPoint = w;
                }
                highestOver = std::max(highestOver, w.y - sea_h);
                // A sea over the gunwale pours in; water aboard higher than the sea at the rail pours out.
                if (!d.sealed) {
                    const float seg = s.length / float(kGunwale);
                    const float in = sea_h - w.y;
                    if (in > 0.0f)
                        weir += 1.7f * seg * in * std::sqrt(in);
                    const float out = (b.flood > 0.0f ? b.floodLevel : -1e9f) - w.y;
                    if (out > 0.0f && in < 0.0f)
                        weir -= 1.7f * seg * out * std::sqrt(out);
                }
            }
        }
    }
    b.sunk = highestOver < -0.4f && !(d.submarine && b.holes.empty() && b.flood <= 0.0f); // (a sound submarine is meant to be under)
    const float upright = (rot * glm::vec3(0, 1, 0)).y;
    if (b.holes.empty() && b.flood <= 0.0f && (d.sealed || weir <= 0.0f)) {
        b.inflow = 0.0f;
        b.capacity = 0.0f;
        return;
    }

    // The water inside at a level (world y): its volume, and the push of its weight on the shell.
    FlatWater flat;
    HullPose still;
    still.position = pos;
    still.rotation = rot;
    still.centreOfMass = toGlm(bi.GetCenterOfMassPosition(b.body));
    HydroTuning calm = d.tuning;
    if (m_floodScratch.wetArea.size() != hull.triangles.size())
        m_floodScratch.wetArea.assign(hull.triangles.size(), 0.0f);
    auto inside = [&](float level) {
        flat.level = level;
        std::fill(m_floodScratch.wetArea.begin(), m_floodScratch.wetArea.end(), 0.0f);
        return hullForces(hull, still, flat, calm, m_floodScratch, dt);
    };
    float bottom = 1e9f;
    for (const glm::vec3& v : hull.vertices)
        bottom = std::min(bottom, world(v).y);
    const float seaHere = sea.height({pos.x, pos.z});
    // Under, or over on its side with the sea in over the gunwale: the inside is the lake (no air pocket kept).
    const bool swamped = highestOver < 0.0f || (!d.sealed && weir > 0.0f && upright < 0.3f);
    const HydroForces full = inside(swamped ? std::max(seaHere, lowest) : lowest);
    b.capacity = std::max(full.displaced - d.flotation, 0.01f);
    auto levelFor = [&](float volume) {
        // The volume grows with the level: halve the bracket a dozen times (to a few mm).
        float lo = bottom, hi = lowest;
        for (int i = 0; i < 12; ++i) {
            const float mid = 0.5f * (lo + hi);
            (inside(mid).displaced < volume ? lo : hi) = mid;
        }
        return 0.5f * (lo + hi);
    };
    if (b.flood > 0.0f && b.floodLevel <= bottom)
        b.floodLevel = levelFor(b.flood);

    // In (and out) through the holes: the sea's head over each against the water's head inside.
    float q = weir;
    bool holeUnder = false;
    for (const BoatHole& h : b.holes) {
        const glm::vec3 w = world(h.at);
        const float outside = std::max(sea.height({w.x, w.z}) - w.y, 0.0f);
        const float in = b.flood > 0.0f ? std::max(b.floodLevel - w.y, 0.0f) : 0.0f;
        holeUnder = holeUnder || outside > 0.0f;
        const float dh = outside - in;
        q += (dh >= 0.0f ? 1.0f : -1.0f) * kOrifice * h.area * std::sqrt(2.0f * 9.81f * std::abs(dh));
    }
    // The bilge pumps, while the batteries are still dry.
    const float share = b.flood / b.capacity;
    if (d.bilgePump > 0.0f && b.flood > 0.002f && share < 0.6f)
        q -= d.bilgePump;
    b.inflow = q;
    b.flood = std::clamp(b.flood + q * dt, 0.0f, b.capacity);
    if (b.flood <= 1e-5f) {
        b.flood = 0.0f;
        return;
    }

    // Where its surface lies now. Full, with the sea over the gunwale or in through a hole: one
    // with the lake outside, standing at the sea's own level.
    const bool connected = swamped || (b.flood >= b.capacity * 0.98f && ((!d.sealed && weir > 0.0f) || holeUnder));
    float level = 0.0f;
    if (connected) {
        b.flood = b.capacity;
        level = std::max(seaHere, lowest);
    } else {
        level = levelFor(b.flood);
    }
    b.floodLevel = level;
    const HydroForces w = inside(level);
    force = -w.buoyancy;
    forceAt = inv * (w.buoyancyCentre - pos);

    // The foam and air chambers inside, buoyed by the water around them (inside the hull).
    float lift = d.flotation;
    float liftY = 0.3f * s.depth;
    if (d.collar > 0.0f) {
        lift += d.collar * b.collarLeft;
        liftY = 0.8f * s.depth;
    }
    if (lift > 0.0f) {
        const glm::vec3 c = world({0.0f, liftY, 0.0f});
        const float span = 0.5f * s.depth;
        const float sub = std::clamp((level - (c.y - 0.5f * span)) / span, 0.0f, 1.0f);
        const glm::vec3 up(0.0f, kWaterDensity * 9.81f * lift * sub, 0.0f);
        // Combine with the water's push into one force at one point (same total moment about the origin).
        const glm::vec3 total = force + up;
        if (std::abs(total.y) > 1e-3f) {
            const glm::vec3 m = glm::cross(rot * forceAt, force) + glm::cross(c - pos, up);
            // A point on the line of action of `total` (moment m about the boat's origin).
            const glm::vec3 p = glm::cross(total, m) / glm::dot(total, total);
            forceAt = inv * p;
        }
        force = total;
    }

    // Water over the engine drowns it.
    if (!b.engineDrowned && (d.power > 0.0f)) {
        const glm::vec3 engineAt = d.inboard ? d.centreOfMass + glm::vec3(0.0f, 0.15f, 0.0f) : d.propeller + glm::vec3(0.0f, 0.95f, -0.2f);
        const glm::vec3 e = world(engineAt);
        // (An inboard sits in its engine room, below the waterline on a ship: only the water inside drowns it.
        //  An outboard's powerhead drowns when the sea is over it.)
        if (e.y < level - 0.05f || (!d.inboard && e.y < sea.height({e.x, e.z}) - 0.1f))
            b.engineDrowned = true;
    }
}

Boat* BoatSystem::nearest(const glm::vec3& point, float reach)
{
    Boat* best = nullptr;
    float bestD = reach;
    for (auto& b : m_boats) {
        if (b->carrier)
            continue; // on its trailer: nobody takes its helm there
        const BoatDesign& d = design(*b);
        const glm::vec3 local = glm::inverse(b->current.rotation) * (point - b->current.position);
        const glm::vec3 lo(-overallBeam(d.hull) * 0.5f, -0.5f, -d.hull.length * 0.5f), hi(overallBeam(d.hull) * 0.5f, d.hull.depth + 1.0f, d.hull.length * 0.5f);
        const glm::vec3 c = glm::clamp(local, lo, hi);
        const float dist = glm::length(local - c);
        if (dist < bestD) {
            bestD = dist;
            best = b.get();
        }
    }
    return best;
}

Boat* BoatSystem::find(JPH::BodyID body)
{
    for (auto& b : m_boats)
        if (b->body == body || (!b->walk.IsInvalid() && b->walk == body))
            return b.get();
    return nullptr;
}

glm::vec3 BoatSystem::helmPosition(const Boat& b) const { return b.current.position + b.current.rotation * design(b).helmSeat; }

float BoatSystem::speed(const Boat& b) const { return glm::length(glm::vec2(b.velocity.x, b.velocity.z)); }

float BoatSystem::trim(const Boat& b) const
{
    const glm::vec3 f = b.current.rotation * glm::vec3(0, 0, 1);
    return glm::degrees(std::asin(std::clamp(f.y, -1.0f, 1.0f)));
}

float BoatSystem::heel(const Boat& b) const
{
    const glm::vec3 right = b.current.rotation * glm::vec3(-1, 0, 0);
    return -glm::degrees(std::asin(std::clamp(right.y, -1.0f, 1.0f)));
}

} // namespace sandbox::water
