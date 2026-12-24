#include "water/Boats.h"

#include "water/BoatDeck.h"
#include "water/BoatMeshes.h"
#include "water/WaterSystem.h"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>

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
            // Wave Weasel: a three-seat jet ski. 230 hp through a jet pump, light as a
            // car's engine, so it leaps, skips across chop and spins on a dime with the
            // throttle on, and won't steer at all with it off (no rudder: the jet IS the helm).
            BoatDesign& d = v[size_t(BoatModel::WaveWeasel)];
            d.tuning.pressureQuadratic = 450.0f; // a fast hull runs on a sliver of water
            d.tuning.formFactor = 1.1f;
            d.name = "Wave Weasel";
            d.maker = "Lakeshore Powersports";
            d.style = "jet ski";
            d.hull = hullOf(3.3f, 1.22f, 1.0f, 22.0f, 45.0f, 0.75f, 0.1f, 0.35f, 0.45f, 0.6f, 0.9f);
            d.mass = 420.0f;
            d.centreOfMass = {0.0f, 0.55f, -0.35f};
            d.power = 170000.0f;
            d.propEfficiency = 0.60f; // a surfacing prop / jet at speed
            d.staticThrust = 6800.0f;
            d.rollDamping = 0.6f;
            d.riderBalance = 6.0f;  // rider + knees on the gunwales: they hold her where they want
            d.reverseShare = 0.25f;
            d.propeller = {0.0f, -0.04f, -1.1f}; // the jet's intake grate, under the hull
            d.waterjet = true;
            d.nozzleArea = 0.0095f;    // a 110 mm nozzle: about 30 m/s of jet flat out at rest
            d.pumpEfficiency = 0.68f;
            d.offThrottleSteer = true;
            d.nozzle = {0.0f, 0.32f, -1.72f}; // the steering nozzle, just above the ride plate
            d.maxSteer = 0.30f;   // the nozzle swings ~17 degrees; it hardly needs more, all the jet's momentum turns with it
            d.lockAtSpeed = 0.8f;
            d.steerRate = 2.5f;
            d.throttleRate = 3.0f;
            d.spoolTime = 0.3f;
            d.finArea = 0.02f;
            d.appendageDrag = 0.001f;
            d.windageFront = 0.8f, d.windageSide = 1.6f, d.windageHeight = 0.9f, d.windageForward = 0.2f;
            d.helmSeat = {0.0f, 0.85f, -0.2f};
            d.saddle = {0.0f, 1.0f, -0.12f};  // astride the driver's tier of the seat
            d.grip = {0.36f, 1.06f, 0.3f};
            d.foot = {0.36f, 0.47f, -0.25f};  // in the foot wells
            d.deckY = 0.45f;
            d.maxRpm = 7800.0f;
            d.topSpeed = 29.0f;
            d.hullColour = {0.94f, 0.94f, 0.94f};
            d.stripeColour = {0.25f, 0.8f, 0.15f};
            d.bottomColour = {0.1f, 0.1f, 0.11f};
        }
        {
            // Wavecrest 3 (Harborline): the big touring ski. Longer, heavier and wider than the
            // Wave Weasel, 250 hp through a bigger pump, a deeper vee for chop: it rides through
            // what the Weasel jumps over, and it won't spin on a dime.
            BoatDesign& d = v[size_t(BoatModel::Wavecrest3)];
            d = v[size_t(BoatModel::WaveWeasel)];
            d.name = "Wavecrest 3";
            d.maker = "Harborline";
            d.style = "touring jet ski";
            d.hull = hullOf(3.5f, 1.25f, 1.02f, 23.0f, 46.0f, 0.78f, 0.1f, 0.35f, 0.42f, 0.55f, 0.9f);
            d.mass = 480.0f;
            d.centreOfMass = {0.0f, 0.56f, -0.38f};
            d.power = 186000.0f;
            d.staticThrust = 7400.0f;
            d.nozzleArea = 0.0105f;
            d.nozzle = {0.0f, 0.33f, -1.82f};
            d.propeller = {0.0f, -0.04f, -1.2f};
            d.maxSteer = 0.30f;
            d.riderBalance = 6.0f;
            d.helmSeat = {0.0f, 0.88f, -0.22f};
            d.saddle = {0.0f, 1.03f, -0.14f};
            d.grip = {0.37f, 1.1f, 0.3f};
            d.foot = {0.37f, 0.48f, -0.28f};
            d.deckY = 0.46f;
            d.topSpeed = 29.5f;
            d.hullColour = {0.06f, 0.18f, 0.48f};
            d.stripeColour = {0.92f, 0.92f, 0.94f};
            d.bottomColour = {0.08f, 0.08f, 0.09f};
        }
        {
            // Stand-Up (Northport): the solo ski you ride on your feet, in a tray behind a
            // handlepole hinged at the bow. Tiny, light and tippy: the rider balances it like a
            // board, and it rolls over the moment they stop.
            BoatDesign& d = v[size_t(BoatModel::StandUp)];
            d = v[size_t(BoatModel::WaveWeasel)];
            d.tuning.pressureQuadratic = 450.0f;
            d.name = "Stand-Up";
            d.maker = "Northport";
            d.style = "stand-up jet ski";
            d.hull = hullOf(2.3f, 0.78f, 0.68f, 18.0f, 40.0f, 0.6f, 0.08f, 0.3f, 0.45f, 0.6f, 0.9f);
            d.mass = 190.0f;
            d.centreOfMass = {0.0f, 0.32f, -0.15f};
            d.power = 119000.0f;
            d.staticThrust = 5200.0f;
            d.nozzleArea = 0.0072f;
            d.nozzle = {0.0f, 0.24f, -1.2f};
            d.propeller = {0.0f, -0.03f, -0.75f};
            d.maxSteer = 0.32f;
            d.riderBalance = 4.0f; // feet in the tray: less grip on her than knees on a seat
            d.rollDamping = 0.5f;
            d.windageFront = 0.6f, d.windageSide = 1.0f, d.windageHeight = 1.0f, d.windageForward = -0.3f;
            d.helmSeat = {0.0f, 0.42f, -0.55f};
            d.standAtHelm = {0.0f, 0.3f, -0.55f};
            d.standUp = true;
            d.saddle = {0.0f, 1.12f, -0.6f};  // stood in the tray, knees bent over the pole
            d.grip = {0.3f, 1.0f, -0.05f};    // the pole's bars
            d.foot = {0.12f, 0.3f, -0.6f};
            d.deckY = 0.3f;
            d.maxRpm = 8200.0f;
            d.topSpeed = 27.0f; // 60 mph: 160 hp in 190 kg
            d.hullColour = {0.35f, 0.75f, 0.12f};
            d.stripeColour = {0.05f, 0.05f, 0.06f};
            d.bottomColour = {0.08f, 0.08f, 0.09f};
        }
        {
            // Muskrat 14: a riveted aluminium jon boat with a 25 hp tiller outboard. Flat
            // bottom: dead stable at the dock, slaps and skids in any chop.
            BoatDesign& d = v[size_t(BoatModel::Muskrat14)];
            d.name = "Muskrat 14";
            d.maker = "Bridgeport Tin Works";
            d.style = "jon boat";
            d.hull = hullOf(4.3f, 1.65f, 1.45f, 3.0f, 12.0f, 0.55f, 0.1f, 0.3f, 0.6f, 0.9f, 1.0f, 0.4f);
            d.mass = 330.0f;
            d.centreOfMass = {0.0f, 0.3f, -0.6f};
            d.power = 18600.0f;
            d.propEfficiency = 0.5f;
            d.staticThrust = 1500.0f;
            d.propeller = {0.0f, -0.15f, -2.45f};
            d.maxSteer = 0.7f;
            d.lockAtSpeed = 0.8f;
            d.steerRate = 1.6f;
            d.throttleRate = 1.5f;
            d.spoolTime = 0.4f;
            d.finArea = 0.04f;
            d.appendageDrag = 0.003f;
            d.windageFront = 0.6f, d.windageSide = 1.8f, d.windageHeight = 0.5f, d.windageForward = 0.3f;
            d.helmSeat = {0.0f, 0.55f, -1.55f};
            d.deckY = 0.12f;
            d.topSpeed = 9.0f;
            d.hullColour = {0.62f, 0.64f, 0.62f};
            d.stripeColour = {0.18f, 0.32f, 0.16f};
            d.bottomColour = {0.55f, 0.57f, 0.55f};
        }
        {
            // Paddle Duck: a 16 ft tandem canoe, one paddler aboard. A strong paddler makes
            // about 250 W, so it ghosts along at 1.5-2 m/s, and tips if you lean.
            BoatDesign& d = v[size_t(BoatModel::PaddleDuck)];
            d.name = "Paddle Duck";
            d.maker = "North Branch Canoe";
            d.style = "canoe";
            d.hull = hullOf(5.0f, 0.9f, 0.7f, 30.0f, 55.0f, 0.36f, 0.12f, 0.25f, 0.35f, 0.15f, 0.05f, 0.8f);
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
            d.helmSeat = {0.0f, 0.22f, -1.3f};
            d.deckY = 0.05f;
            d.topSpeed = 1.8f;
            d.hullColour = {0.72f, 0.12f, 0.08f};
            d.stripeColour = {0.72f, 0.12f, 0.08f};
            d.bottomColour = {0.62f, 0.1f, 0.07f};
        }
        {
            // Largemouth 20: a metal-flake bass boat with a 250 hp outboard on a jack plate.
            // A padded V that runs on a few square feet of water: 70 mph, nervous over it.
            BoatDesign& d = v[size_t(BoatModel::Largemouth20)];
            d.tuning.pressureQuadratic = 450.0f; // a fast hull runs on a sliver of water
            d.tuning.formFactor = 1.1f;
            d.name = "Largemouth 20";
            d.maker = "Ozark Glitter Boats";
            d.style = "bass boat";
            d.hull = hullOf(6.1f, 2.4f, 2.0f, 18.0f, 45.0f, 0.95f, 0.1f, 0.45f, 0.5f, 0.45f, 0.9f);
            d.mass = 1450.0f;
            d.centreOfMass = {0.0f, 0.5f, -1.1f};
            d.power = 186000.0f;
            d.propEfficiency = 0.62f; // a surfacing prop / jet at speed
            d.staticThrust = 7000.0f;
            d.propeller = {0.0f, -0.18f, -3.5f};
            d.maxSteer = 0.5f;
            d.lockAtSpeed = 0.5f;
            d.finArea = 0.1f;
            d.appendageDrag = 0.007f;
            d.windageFront = 1.6f, d.windageSide = 3.5f, d.windageHeight = 0.8f, d.windageForward = 0.4f;
            d.helmSeat = {-0.45f, 0.85f, -0.6f};
            d.deckY = 0.42f;
            d.topSpeed = 30.0f;
            d.hullColour = {0.6f, 0.05f, 0.05f};
            d.stripeColour = {0.75f, 0.75f, 0.78f};
            d.bottomColour = {0.2f, 0.2f, 0.22f};
        }
        {
            // Lazy Susan 22: a tritoon party barge, three aluminium logs under a fenced deck
            // and a 150 hp outboard. Flat, stable, slow to turn and a sail in any wind.
            BoatDesign& d = v[size_t(BoatModel::LazySusan22)];
            d.name = "Lazy Susan 22";
            d.maker = "Fox River Pontoons";
            d.style = "pontoon";
            d.hull = hullOf(6.7f, 0.64f, 0.58f, 45.0f, 60.0f, 0.66f, 0.05f, 0.35f, 0.7f, 0.7f, 0.9f, 0.4f);
            d.hull.hulls = 3;
            d.hull.hullSpacing = 0.95f;
            d.mass = 1750.0f;
            d.centreOfMass = {0.0f, 0.85f, -0.6f};
            d.power = 112000.0f;
            d.staticThrust = 5500.0f;
            d.propeller = {0.0f, -0.2f, -3.65f};
            d.maxSteer = 0.55f;
            d.finArea = 0.08f;
            d.appendageDrag = 0.006f;
            d.windageFront = 4.5f, d.windageSide = 10.0f, d.windageHeight = 1.6f, d.windageForward = 0.3f;
            d.helmSeat = {-0.6f, 1.4f, 0.8f};
            d.deckY = 0.75f;
            d.topSpeed = 15.0f;
            d.hullColour = {0.72f, 0.74f, 0.74f};
            d.stripeColour = {0.72f, 0.74f, 0.74f};
            d.bottomColour = {0.66f, 0.68f, 0.68f};
        }
        {
            // Big Shoulders 25: a 25-foot deep-V centre console with a single 300 hp
            // outboard. Built like the lake's hard-working fishing and family boats:
            // dry, stiff, happy at 40 mph across a two-foot chop and still safe when
            // Lake Kaskaw kicks up. Numbers after real 25-26 ft centre consoles
            // (7.6 m, 2.6 m beam, 21 degree transom deadrise, ~2.7 t loaded).
            BoatDesign& d = v[size_t(BoatModel::BigShoulders25)];
            d.name = "Big Shoulders 25";
            d.maker = "Stockyard Marine";
            d.style = "centre console";
            d.hull = hullOf(7.6f, 2.6f, 2.2f, 21.0f, 52.0f, 1.45f, 0.35f, 0.8f, 0.42f, 0.5f, 0.94f);
            d.mass = 2700.0f;
            d.centreOfMass = {0.0f, 0.7f, -1.5f};
            d.reverseShare = 0.3f;
            d.power = 224000.0f;
            d.staticThrust = 9500.0f;
            d.propeller = {0.0f, -0.12f, -4.3f};
            d.helmSeat = {0.0f, 1.28f, -0.55f};
            d.deckY = 0.62f;
            d.topSpeed = 20.0f;
            // On deck (boats B1): the console (walkways either side), the leaning post and the cooler seat forward.
            d.blocks = {{{-0.45f, 0.62f, -0.15f}, {0.45f, 1.72f, 0.85f}},
                        {{-0.52f, 0.62f, -1.27f}, {0.52f, 1.62f, -0.85f}},
                        {{-0.47f, 0.62f, 0.88f}, {0.47f, 1.17f, 1.47f}}};
            d.standAtHelm = {0.0f, 0.62f, -0.5f};
            d.anchorMass = 8.0f; // a 18 lb fluke anchor, 8 ft of chain, 150 ft of line
            d.rodeLength = 45.0f;
            d.rodeWeight = 9.0f;
        }
        {
            // Kaskaw Marine Unit RIB: the sheriff's 25 ft rigid inflatable, twin 150s.
            // Deep V and big tubes: the boat that goes out when nobody else will.
            BoatDesign& d = v[size_t(BoatModel::MarineUnitRib)];
            d.name = "Marine Unit RIB";
            d.maker = "Crook County Sheriff";
            d.style = "police RIB";
            d.hull = hullOf(7.5f, 2.8f, 2.2f, 24.0f, 50.0f, 1.25f, 0.3f, 0.75f, 0.4f, 0.5f, 0.9f);
            d.mass = 2500.0f;
            d.centreOfMass = {0.0f, 0.75f, -1.4f};
            d.power = 300000.0f;
            d.staticThrust = 12500.0f;
            d.reverseShare = 0.35f;
            d.propeller = {0.0f, -0.12f, -4.25f};
            d.appendageDrag = 0.016f;
            d.rollDamping = 0.45f;
            d.windageFront = 3.0f, d.windageSide = 6.5f;
            d.helmSeat = {0.0f, 1.2f, -0.2f};
            d.deckY = 0.55f;
            d.topSpeed = 22.0f;
            d.hullColour = {0.25f, 0.27f, 0.3f};
            d.stripeColour = {0.05f, 0.2f, 0.6f};
            d.bottomColour = {0.12f, 0.12f, 0.13f};
        }
        {
            // Lakefront Lightning 39: an offshore racing catamaran, twin 750 hp. Two
            // knife hulls with air between them: 90 mph, and it can blow over backwards.
            BoatDesign& d = v[size_t(BoatModel::Lightning39)];
            d.tuning.pressureQuadratic = 400.0f; // a fast hull runs on a sliver of water
            d.tuning.formFactor = 1.1f;
            d.name = "Lakefront Lightning 39";
            d.maker = "Gold Coast Performance";
            d.style = "offshore catamaran";
            d.hull = hullOf(11.9f, 1.05f, 0.9f, 22.0f, 50.0f, 1.1f, 0.2f, 0.6f, 0.5f, 0.25f, 0.95f);
            d.hull.hulls = 2;
            d.hull.hullSpacing = 2.25f;
            d.mass = 5200.0f;
            d.centreOfMass = {0.0f, 0.9f, -2.2f};
            d.power = 1100000.0f;
            d.propEfficiency = 0.65f; // a surfacing prop / jet at speed
            d.staticThrust = 26000.0f;
            d.propeller = {0.0f, -0.1f, -6.4f};
            d.maxSteer = 0.4f;
            d.lockAtSpeed = 0.35f;
            d.steerRate = 0.5f;
            d.finArea = 0.15f;
            d.appendageDrag = 0.016f;
            d.windageFront = 3.5f, d.windageSide = 12.0f, d.windageHeight = 1.2f, d.windageForward = 0.5f;
            d.helmSeat = {-0.5f, 1.1f, -0.5f};
            d.deckY = 0.75f;
            d.maxRpm = 6500.0f;
            d.topSpeed = 40.0f;
            d.stripeColour = {0.85f, 0.12f, 0.08f};
            d.bottomColour = {0.06f, 0.06f, 0.07f};
        }
        {
            // Gold Coast 42: an express cruiser on twin 550 hp diesels, shafts and rudders.
            // Twelve tonnes: it shoulders through a chop the small boats bounce over.
            BoatDesign& d = v[size_t(BoatModel::GoldCoast42)];
            d.name = "Gold Coast 42";
            d.maker = "Lake Shore Drive Yachts";
            d.style = "express cruiser";
            d.hull = hullOf(12.8f, 4.1f, 3.4f, 17.0f, 50.0f, 2.1f, 0.45f, 1.1f, 0.45f, 0.55f, 0.95f);
            d.mass = 12500.0f;
            d.centreOfMass = {0.0f, 1.2f, -1.8f};
            d.inboard = true;
            d.power = 820000.0f;
            d.staticThrust = 40000.0f;
            d.propeller = {0.0f, -0.35f, -3.8f};
            d.rudder = {0.0f, -0.3f, -5.6f};
            d.propDisc = 0.8f;
            d.finArea = 0.35f;
            d.appendageDrag = 0.06f;
            d.maxSteer = 0.6f;
            d.lockAtSpeed = 0.7f;
            d.steerRate = 0.5f;
            d.throttleRate = 0.6f;
            d.spoolTime = 1.2f;
            d.windageFront = 10.0f, d.windageSide = 28.0f, d.windageHeight = 2.6f, d.windageForward = 1.0f;
            d.helmSeat = {-0.6f, 2.6f, 0.5f};
            d.deckY = 0.9f;
            d.maxRpm = 2400.0f;
            d.topSpeed = 16.0f;
            d.stripeColour = {0.05f, 0.1f, 0.22f};
            d.bottomColour = {0.05f, 0.1f, 0.22f};
        }
        {
            // Shy Town Water Taxi: a 43 ft river and harbour passenger boat, twin diesels.
            // Semi-displacement: it pushes a big bow wave past 10 m/s and won't go faster.
            BoatDesign& d = v[size_t(BoatModel::WaterTaxi)];
            d.name = "Shy Town Water Taxi";
            d.maker = "Wacker Boat Works";
            d.style = "water taxi";
            d.hull = hullOf(13.0f, 4.3f, 3.8f, 10.0f, 40.0f, 1.8f, 0.4f, 0.9f, 0.55f, 0.7f, 0.95f);
            d.mass = 15000.0f;
            d.centreOfMass = {0.0f, 1.3f, -0.8f};
            d.inboard = true;
            d.power = 450000.0f;
            d.staticThrust = 45000.0f;
            d.propeller = {0.0f, -0.35f, -4.6f};
            d.rudder = {0.0f, -0.3f, -6.0f};
            d.propDisc = 1.0f;
            d.finArea = 0.4f;
            d.appendageDrag = 0.08f;
            d.maxSteer = 0.6f;
            d.lockAtSpeed = 0.8f;
            d.steerRate = 0.5f;
            d.throttleRate = 0.5f;
            d.spoolTime = 1.5f;
            d.windageFront = 14.0f, d.windageSide = 35.0f, d.windageHeight = 3.0f, d.windageForward = 0.5f;
            d.helmSeat = {0.0f, 2.6f, 3.5f};
            d.deckY = 0.8f;
            d.maxRpm = 2300.0f;
            d.topSpeed = 10.0f;
            d.hullColour = {0.95f, 0.75f, 0.1f};
            d.stripeColour = {0.05f, 0.05f, 0.05f};
            d.bottomColour = {0.06f, 0.06f, 0.06f};
        }
        {
            // Ore Dog: a 65 ft harbour tug, 2000 hp, 120 tonnes. Slow, and nothing on the
            // lake pushes it about; it pushes them.
            BoatDesign& d = v[size_t(BoatModel::OreDog)];
            d.name = "Ore Dog";
            d.maker = "Calumet Towing";
            d.style = "harbour tug";
            d.hull = hullOf(20.0f, 7.6f, 6.6f, 25.0f, 45.0f, 3.4f, 1.0f, 1.6f, 0.4f, 0.8f, 0.75f);
            d.mass = 120000.0f;
            d.centreOfMass = {0.0f, 2.2f, -1.0f};
            d.inboard = true;
            d.power = 1500000.0f;
            d.propEfficiency = 0.5f;
            d.staticThrust = 260000.0f;
            d.propeller = {0.0f, 0.8f, -7.0f};
            d.rudder = {0.0f, 0.9f, -8.6f};
            d.propDisc = 4.0f;
            d.finArea = 3.0f;
            d.appendageDrag = 0.5f;
            d.maxSteer = 0.6f;
            d.lockAtSpeed = 1.0f;
            d.steerRate = 0.25f;
            d.throttleRate = 0.4f;
            d.spoolTime = 2.0f;
            d.windageFront = 40.0f, d.windageSide = 110.0f, d.windageHeight = 6.0f, d.windageForward = 1.0f;
            d.helmSeat = {0.0f, 7.0f, 2.0f};
            d.deckY = 3.0f;
            d.maxRpm = 1800.0f;
            d.topSpeed = 6.0f;
            d.hullColour = {0.08f, 0.08f, 0.09f};
            d.stripeColour = {0.75f, 0.1f, 0.06f};
            d.bottomColour = {0.55f, 0.08f, 0.07f};
        }
        {
            // Fireboat Cornelius Brannigan: Shy Town's 92 ft fireboat, twin 1350 hp, 180
            // tonnes. Built to break river ice and stand in the lake's worst.
            BoatDesign& d = v[size_t(BoatModel::Brannigan)];
            d.name = "Fireboat Cornelius Brannigan";
            d.maker = "Shy Town Fire Department";
            d.style = "fireboat";
            d.hull = hullOf(28.0f, 7.5f, 6.5f, 18.0f, 45.0f, 3.6f, 1.0f, 1.8f, 0.45f, 0.6f, 0.9f);
            d.mass = 180000.0f;
            d.centreOfMass = {0.0f, 2.4f, -1.5f};
            d.inboard = true;
            d.power = 2000000.0f;
            d.propEfficiency = 0.5f;
            d.staticThrust = 300000.0f;
            d.propeller = {0.0f, 0.4f, -10.5f};
            d.rudder = {0.0f, 0.6f, -12.4f};
            d.propDisc = 5.0f;
            d.finArea = 4.0f;
            d.appendageDrag = 0.6f;
            d.maxSteer = 0.6f;
            d.lockAtSpeed = 1.0f;
            d.steerRate = 0.25f;
            d.throttleRate = 0.4f;
            d.spoolTime = 2.0f;
            d.windageFront = 60.0f, d.windageSide = 170.0f, d.windageHeight = 7.0f, d.windageForward = 2.0f;
            d.helmSeat = {0.0f, 8.0f, 5.0f};
            d.deckY = 3.0f;
            d.maxRpm = 1800.0f;
            d.topSpeed = 7.5f;
            d.hullColour = {0.6f, 0.06f, 0.04f};
            d.stripeColour = {0.92f, 0.92f, 0.9f};
            d.bottomColour = {0.06f, 0.06f, 0.06f};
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
    for (auto& b : m_boats)
        m_physics.removeAndDestroy(b->body);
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
    b->body = m_physics.bodies().CreateAndAddBody(s, JPH::EActivation::Activate);
    b->previous = b->current = {position, rot};
    b->hydro.wetArea.assign(boatHull(model).triangles.size(), 0.0f);
    m_boats.push_back(std::move(b));
    return m_boats.back().get();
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

JetOut waterjetThrust(float power, float nozzleArea, float inflow)
{
    // eta P = 1/2 rho A Vj (Vj^2 - V0^2), solved for Vj (Newton, from above: the cubic is convex there).
    JetOut out;
    if (power <= 0.0f || nozzleArea <= 0.0f)
        return out;
    const float k = 2.0f * power / (kWaterDensity * nozzleArea);
    const float v0 = std::max(inflow, 0.0f);
    float vj = std::cbrt(k) + v0;
    for (int i = 0; i < 8; ++i) {
        const float f = vj * vj * vj - v0 * v0 * vj - k;
        const float df = 3.0f * vj * vj - v0 * v0;
        vj -= f / std::max(df, 1e-3f);
    }
    out.speed = std::max(vj, v0);
    out.thrust = kWaterDensity * nozzleArea * out.speed * (out.speed - v0);
    return out;
}

namespace {

// Everything acting on the boat but gravity, for one pose: the water, the
// engine and lower unit, the wind, any lines. The helm stays as set this step.
struct Loads {
    glm::vec3 force{0.0f}, torque{0.0f};
};

Loads boatLoads(Boat& b, const BoatDesign& d, const HullModel& hull, const HullPose& pose, SeaSampler& sea, glm::vec2 wind,
                float h, bool record)
{
    const glm::mat3 R = glm::mat3_cast(pose.rotation);
    const HydroForces water = hullForces(hull, pose, sea, d.tuning, b.hydro, h);
    if (record)
        b.last = water;
    else
        b.last.slam = std::max(b.last.slam, water.slam);
    Loads out{water.force, water.torque};
    auto push = [&](const glm::vec3& f, const glm::vec3& at) {
        out.force += f;
        out.torque += glm::cross(at - pose.centreOfMass, f);
    };

    // --- The propeller: pushes only while it bites water ---
    const glm::vec3 prop = pose.position + R * d.propeller;
    const float propDepth = sea.height({prop.x, prop.z}) - prop.y;
    const float bite = std::clamp((propDepth + 0.05f) / 0.3f, 0.0f, 1.0f);
    const glm::vec3 flow = sea.velocity({prop.x, prop.z});
    const glm::vec3 vProp = pose.velocity + glm::cross(pose.angularVelocity, prop - pose.centreOfMass) - flow;
    const float swing = d.inboard ? 0.0f : b.steer; // an inboard's shaft points straight ahead
    const glm::vec3 thrustDir = R * glm::vec3(std::sin(swing), 0.0f, std::cos(swing));
    const float advance = glm::dot(vProp, thrustDir);
    float thrust = 0.0f, jet = 0.0f;
    glm::vec3 jetForce(0.0f);
    if (d.waterjet) {
        // The jet's momentum: the pump's power goes into the water it throws (see BoatDesign).
        const float shaft = d.pumpEfficiency * d.power * std::abs(b.engine) * bite;
        const JetOut j = waterjetThrust(shaft, d.nozzleArea, b.engine >= 0.0f ? std::max(advance, 0.0f) : 0.0f);
        jet = j.speed;
        // Astern the bucket drops over the nozzle and turns the jet forward (and down: it loses a lot).
        thrust = b.engine >= 0.0f ? j.thrust : -j.thrust * d.reverseShare;
        if (b.engine >= 0.0f) {
            // Turning the nozzle turns the whole jet: sideways it pushes with all its momentum
            // (rho Q Vj sin d), not just the net thrust, which is why a jet ski steers so hard
            // under power and not at all without it.
            // At idle the impeller only windmills: the ram flow through the duct isn't driven, so
            // only the pump's own share of the jet turns her (off-throttle: next to nothing).
            const float driven = std::clamp(b.engine / 0.35f, 0.0f, 1.0f);
            const float flowMomentum = kWaterDensity * d.nozzleArea * j.speed * (j.speed - (1.0f - driven) * std::max(advance, 0.0f));
            const float ahead = std::max(advance, 0.0f);
            jetForce = R * glm::vec3(flowMomentum * std::sin(swing), 0.0f,
                                     kWaterDensity * d.nozzleArea * j.speed * (j.speed * std::cos(swing) - ahead));
        } else {
            jetForce = thrustDir * thrust;
        }
    } else if (b.engine >= 0.0f) {
        thrust = std::min(d.staticThrust, d.propEfficiency * d.power / std::max(advance, 0.5f)) * b.engine;
    } else {
        thrust = d.staticThrust * d.reverseShare * b.engine;
    }
    if (!d.waterjet)
        thrust *= bite;
    if (d.waterjet)
        push(jetForce, pose.position + R * d.nozzle); // out of the nozzle at the transom
    else
        push(thrustDir * thrust, prop);
    if (record) {
        b.propDepth = propDepth;
        b.thrustNow = thrust;
        b.jetSpeed = jet;
        // Revs: the load holds them down; out of the water the engine races.
        b.rpm = 700.0f + (d.maxRpm - 700.0f) * std::min(std::abs(b.engine) * (1.0f + 0.3f * (1.0f - bite)), 1.0f);
    }

    // --- The lower unit (or an inboard's rudder in the prop wash): a small wing that grips
    //     sideways and steers, and its drag ---
    {
        const glm::vec3 finAt = d.inboard ? pose.position + R * d.rudder : prop;
        glm::vec3 vFin = d.inboard ? pose.velocity + glm::cross(pose.angularVelocity, finAt - pose.centreOfMass) - flow : vProp;
        if (d.inboard && thrust > 0.0f) {
            // In the slipstream of a working prop (actuator disc: v² + 2T / rho A), so the rudder bites at a standstill.
            const glm::vec3 ahead = R * glm::vec3(0, 0, 1);
            const float u = std::max(glm::dot(vFin, ahead), 0.0f);
            const float wash = std::sqrt(u * u + 2.0f * thrust / (kWaterDensity * std::max(d.propDisc, 0.01f)));
            vFin += ahead * (wash - u);
        }
        // A waterjet's keel and ride plate don't swing: only the nozzle does.
        const float finSteer = d.waterjet ? 0.0f : b.steer;
        const glm::vec3 side = R * glm::vec3(std::cos(finSteer), 0.0f, -std::sin(finSteer));
        const float vn = glm::dot(vFin, side);
        const float va = std::abs(glm::dot(vFin, R * glm::vec3(std::sin(finSteer), 0.0f, std::cos(finSteer))));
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
    const glm::vec3 gravity = m_physics.gravity();
    for (auto& bp : m_boats) {
        Boat& b = *bp;
        const BoatDesign& d = design(b);
        const HullModel& hull = boatHull(b.model);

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
        // Off-throttle steering (waterjets): shut the throttle at speed and swing the bars hard, and
        // the revs come up by themselves for a second or two so the jet can turn her. Re-arms once
        // the bars come back toward the middle.
        float want = b.engineDrowned ? 0.0f : b.throttle;
        if (d.offThrottleSteer && !b.engineDrowned) {
            const float ahead = glm::dot(b.velocity, b.current.rotation * glm::vec3(0, 0, 1));
            const bool hard = std::abs(b.controls.steer) > 0.7f, shut = b.controls.throttle < 0.1f;
            if (b.assist == 0.0f && hard && shut && ahead > 4.0f)
                b.assist = 2.0f;
            if (b.assist > 0.0f) {
                if (hard && shut)
                    want = std::max(want, 0.55f); // enough of a jet to outrun the water coming in
                b.assist = std::max(b.assist - dt, 0.0f);
                if (b.assist == 0.0f)
                    b.assist = -1.0f; // spent
            } else if (b.assist < 0.0f && std::abs(b.controls.steer) < 0.3f) {
                b.assist = 0.0f;
            }
        }
        b.engine += (want - b.engine) * (1.0f - std::exp(-dt / std::max(d.spoolTime, 0.05f)));

        // Water aboard: what comes in this step and the push of its weight (fixed to the hull for the substeps).
        glm::vec3 floodForce(0.0f), floodAt(0.0f);
        flooding(b, d, hull, sea, dt, floodForce, floodAt);
        const glm::quat floodRot = glm::normalize(toGlm(bi.GetRotation(b.body)));
        const glm::vec3 floodLocal = glm::inverse(floodRot) * floodForce;
        // At speed the water's load on the lower unit limits how far the helm will swing it.
        const float fast = std::clamp((glm::length(b.velocity) - 6.0f) / 14.0f, 0.0f, 1.0f);
        const float lock = d.maxSteer * (1.0f - (1.0f - d.lockAtSpeed) * fast);
        b.steer = approach(b.steer, std::clamp(b.controls.steer, -1.0f, 1.0f) * lock, d.steerRate * dt);

        if (b.driven && d.riderBalance > 0.0f) {
            // The lean the rider goes for: along the gravity they feel (g plus the turn's pull),
            // like a bike, but eased in (they react, they don't predict) and never past ~26 degrees.
            const glm::vec3 keel = b.current.rotation * glm::vec3(0, 0, 1);
            const glm::vec3 pull(b.angularVelocity.y * b.velocity.z, 0.0f, -b.angularVelocity.y * b.velocity.x);
            const glm::vec3 felt = glm::normalize(glm::vec3(0.0f, 9.81f, 0.0f) + pull);
            const float target = std::clamp(std::asin(std::clamp(glm::dot(glm::cross(glm::vec3(0, 1, 0), felt), keel), -1.0f, 1.0f)), -0.45f, 0.45f);
            b.riderLean += (target - b.riderLean) * (1.0f - std::exp(-dt / 0.35f));
        } else {
            b.riderLean = 0.0f;
        }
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
        for (int k = 0; k < kSubsteps; ++k) {
            Loads l = boatLoads(b, d, hull, pose, sea, wind, h, k == 0);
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
                    // The rider hangs off the inside of a turn, so she banks into it (b.riderLean).
                    const float want = b.riderLean;
                    const float k = d.riderBalance * d.mass * 9.81f * 0.3f;
                    l.torque -= keel * (k * (lean - want) + 0.5f * rollCritical * rollRate);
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
    b.sunk = highestOver < -0.4f;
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
        if (e.y < level - 0.05f || e.y < sea.height({e.x, e.z}) - 0.1f)
            b.engineDrowned = true;
    }
}

Boat* BoatSystem::nearest(const glm::vec3& point, float reach)
{
    Boat* best = nullptr;
    float bestD = reach;
    for (auto& b : m_boats) {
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
        if (b->body == body)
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
