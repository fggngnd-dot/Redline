#include "water/Boats.h"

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
            d.riderBalance = 1.5f;
            d.reverseShare = 0.25f;
            d.propeller = {0.0f, -0.04f, -1.1f}; // the jet's intake grate, under the hull
            d.maxSteer = 0.45f;
            d.lockAtSpeed = 0.8f;
            d.steerRate = 2.5f;
            d.throttleRate = 3.0f;
            d.spoolTime = 0.3f;
            d.finArea = 0.02f;
            d.appendageDrag = 0.001f;
            d.windageFront = 0.8f, d.windageSide = 1.6f, d.windageHeight = 0.9f, d.windageForward = 0.2f;
            d.helmSeat = {0.0f, 0.85f, -0.2f};
            d.deckY = 0.45f;
            d.maxRpm = 7800.0f;
            d.topSpeed = 29.0f;
            d.hullColour = {0.94f, 0.94f, 0.94f};
            d.stripeColour = {0.25f, 0.8f, 0.15f};
            d.bottomColour = {0.1f, 0.1f, 0.11f};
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
        const HullModel& hull = boatHull(int(m));
        JPH::Array<JPH::Vec3> pts;
        for (const glm::vec3& p : hull.collisionPoints)
            pts.push_back(toJolt(p));
        JPH::ConvexHullShapeSettings hs(pts, 0.03f);
        JPH::Shape::ShapeResult r = hs.Create();
        JPH::RefConst<JPH::Shape> shape = r.Get();
        // Put the weight where the boat carries it (the engine and fuel aft, low).
        const glm::vec3 shapeCom = toGlm(shape->GetCenterOfMass());
        JPH::OffsetCenterOfMassShapeSettings off(toJolt(boatCatalogue()[m].centreOfMass - shapeCom), shape);
        m_shapes.push_back(off.Create().Get());
    }
}

BoatSystem::~BoatSystem() { clear(); }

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
    s.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    s.mMassPropertiesOverride.mMass = d.mass;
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
    b.controls = {};
    if (!b.moored) {
        b.anchored = true;
        const BoatDesign& d = design(b);
        b.mooringBow = b.current.position + b.current.rotation * glm::vec3(0.0f, 0.0f, d.hull.length * 0.45f);
    }
}

void BoatSystem::take(Boat& b)
{
    b.driven = true;
    b.moored = false;
    b.anchored = false;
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
    if (!b.driven && (b.moored || b.anchored)) {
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
        } else {
            line({0.0f, d.hull.depth, d.hull.length * 0.45f}, b.mooringBow, 6.0f, 0.6f); // scope of rode
        }
    }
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

        // Tied up or anchored far from the player: hold it still and skip the water's sums.
        const glm::vec2 off(b.current.position.x - focus.x, b.current.position.z - focus.z);
        const bool sleep = useFocus && !b.driven && (b.moored || b.anchored) && glm::dot(off, off) > kAwakeRange * kAwakeRange;
        if (sleep != b.asleep) {
            b.asleep = sleep;
            bi.SetGravityFactor(b.body, sleep ? 0.0f : 1.0f);
            bi.SetLinearAndAngularVelocity(b.body, JPH::Vec3::sZero(), JPH::Vec3::sZero());
        }
        if (sleep) {
            water.wakes().stop(b.id);
            continue;
        }
        // The other boats' wakes that reach this one (its own runs out behind it).
        water.wakes().ringsNear({b.current.position.x, b.current.position.z}, 0.5f * d.hull.length, b.id, water.clock(), m_wakeRings);
        sea.wakes = &m_wakeRings;

        // --- The helm: throttle lever, engine spool, the outboard swinging ---
        if (!b.driven)
            b.controls = {};
        b.throttle = approach(b.throttle, std::clamp(b.controls.throttle, -1.0f, 1.0f), d.throttleRate * dt);
        b.engine += (b.throttle - b.engine) * (1.0f - std::exp(-dt / std::max(d.spoolTime, 0.05f)));
        // At speed the water's load on the lower unit limits how far the helm will swing it.
        const float fast = std::clamp((glm::length(b.velocity) - 6.0f) / 14.0f, 0.0f, 1.0f);
        const float lock = d.maxSteer * (1.0f - (1.0f - d.lockAtSpeed) * fast);
        b.steer = approach(b.steer, std::clamp(b.controls.steer, -1.0f, 1.0f) * lock, d.steerRate * dt);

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
    }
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
