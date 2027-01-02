// vvslov's Round 1 motorbikes (bikes-models-*.zip): nineteen two-wheelers from six makes, each drawn from its
// pack (BikePacks.h) and ridden on the same physics, gearbox and sound as the drawn ones (Bikes.cpp, F3).
//
// The handoff's research (research/vehicles.md) names the real class each one was proportioned on; the engine,
// gearbox, mass and brake figures below are that class's published ones (makers' sheets, motorcyclespecs.co.za,
// cyclechaos.com), so each rides like what it's modelled on. Wheelbase, wheel sizes, rake, seat, bars and pegs
// come from the model itself where its pack is there (fromPack), so the bike on the road is the one drawn.

#include "bikes/BikePacks.h"
#include "bikes/Bikes.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace sandbox::bikes {

namespace {

constexpr float kPi = 3.14159265f;

BikeDesign moto(const char* name, const char* maker, const char* year, const char* style, FrameStyle frame, BikeKind kind,
                const char* pack)
{
    BikeDesign d;
    d.name = name;
    d.maker = maker;
    d.year = year;
    d.style = style;
    d.frame = frame;
    d.kind = kind;
    d.pack = pack;
    d.riderMass = 80.0f; // rider in boots, jacket and helmet
    d.rolling = 0.016f;
    d.damping = 0.5f;
    d.gears = {1.0f};
    d.crankTorqueMax = 0.0f;
    d.cruisePower = d.sprintPower = 0.0f;
    d.pillion = true;
    return d;
}

float tyre(float rimInches, float widthMm, float aspect) { return 0.5f * rimInches * 0.0254f + widthMm * 0.001f * aspect; }
// An old inch-sized tyre ("3.25-19"): section height about equal to its width.
float inchTyre(float rimInches, float sectionInches) { return 0.5f * rimInches * 0.0254f + 0.92f * sectionInches * 0.0254f; }

void front(BikeDesign& d, float rim, float radius, float width)
{
    d.frontRimInches = rim;
    d.frontRadius = radius;
    d.frontTyreWidth = width;
}
void rear(BikeDesign& d, float rim, float radius, float width)
{
    d.rearRimInches = rim;
    d.rearRadius = radius;
    d.tyreWidth = width;
}

// The model's own sizes: wheelbase, wheels, rake (from its steering axis), the seat, bars, pegs and paint.
void fromPack(BikeDesign& d)
{
    const BikePackInfo* p = bikePackInfo(d);
    if (!p)
        return;
    d.wheelbase = p->wheelbase;
    d.frontRadius = p->wheelRadius[0];
    d.rearRadius = p->wheelRadius[1];
    d.frontTyreWidth = p->wheelWidth[0];
    d.tyreWidth = p->wheelWidth[1];
    if (const BikePackPiece* s = p->piece("steering")) {
        const glm::vec3 a = glm::normalize(s->axis);
        d.rakeDegrees = std::atan2(-a.z, a.y) * 180.0f / kPi;
        d.maxSteerDegrees = std::max(std::abs(s->hi), std::abs(s->lo));
    }
    // The model's rider point is where the hips go (about 9 cm over the seat's top, as the drawn bikes have it).
    // A scooter's point sits at the front of its long bench, where the knees would hit the legshield: its rider
    // sits a hand's width further back (its height is the model's).
    // (a rider point down at the footboard is a slip in the export: the Rondine Postino's sits 9 cm off the ground)
    if (p->seat != glm::vec3(0.0f) && p->seat.y > 0.4f)
        d.saddle = d.frame == FrameStyle::StepThrough ? glm::vec3(0.0f, p->seat.y, std::min(p->seat.z, d.saddle.z)) : p->seat;
    const BikePackPiece* l = p->piece("brake_lever");
    const BikePackPiece* r = p->piece("clutch_lever");
    const BikePackPiece* t = p->piece("throttle");
    if (t && r) {
        // The grips: the throttle's sleeve on the right, the clutch lever's perch on the left.
        const glm::vec3 g = 0.5f * (t->pivot + glm::vec3(-t->pivot.x, t->pivot.y, t->pivot.z));
        d.grips = g;
        d.barWidth = 2.0f * std::abs(t->pivot.x) + 0.06f;
    } else if (l && r) {
        d.grips = 0.5f * (l->pivot + r->pivot) - glm::vec3(0.0f, 0.0f, 0.04f);
        d.barWidth = std::abs(l->pivot.x - r->pivot.x) + 0.1f;
    }
    if (const BikePackPiece* f = p->piece("footpeg_L"))
        d.pegs = {std::abs(f->pivot.x), f->pivot.y, f->pivot.z};
    if (p->paint.x >= 0.0f)
        d.frameColour = p->paint;
}

} // namespace

namespace {

// Each old drawn bike and the bike of vvslov's that takes its place (the same kind of bike: the side-by-side
// pictures in project files redline/fleet/round1/round1-overlaps-side-by-side.jpg).
constexpr std::pair<BikeModel, BikeModel> kReplaced[] = {
    {BikeModel::WaspaPrimadonna, BikeModel::Rondine150},        // Aurelia Lucca 125 -> Montresca Rondine 150
    {BikeModel::RoninRWan, BikeModel::Arashi1000R},             // Takara Raiden 1000 -> Kazehara Arashi 1000R
    {BikeModel::BologneseMonstrosity, BikeModel::Nightjar900},  // Ravelli Bestia 937 -> Montresca Nightjar 900
    {BikeModel::HogwashRoadBaron, BikeModel::HighwaymanST},     // Bancroft Prairie 1868 -> Ironwake Highwayman ST
    {BikeModel::BavariaRT, BikeModel::Reise1300X},              // Hartmann Alpen T 1250 -> Hartwin Reise 1300 X
    {BikeModel::DirtsuCRUgh, BikeModel::MX450},                 // Takara MX 450 -> Stelvar MX 450
    {BikeModel::ZerroVolt, BikeModel::ArashiE},                 // Ampere SR Volt -> Kazehara Arashi E
    // Motorcycles-01 (coordinator 12-26): the starter sport bike and the plated enduro. The police bike and the mini
    // bike have no fair match in the set and stay drawn.
    {BikeModel::KaboomiZinja, BikeModel::MerloRC},              // Takara Tora 400 -> Montresca Merlo RC
    {BikeModel::KtnExcess, BikeModel::Sabaku650},               // Volkmar Enduro 300 -> Minato Sabaku 650
};

} // namespace

int currentBike(int model)
{
    const auto& cat = bikeCatalogue();
    for (const auto& [old, now] : kReplaced)
        if (model == int(old) && size_t(now) < cat.size() && bikeAvailable(cat[size_t(now)]))
            return int(now);
    return model;
}

bool replacedBike(int model) { return currentBike(model) != model; }

void addRoundOneBikes(std::vector<BikeDesign>& c)
{
    // -- Montresca: the Italian make (V4s and the air-cooled twins before them; the scooter of 1961). --
    {
        // Nightjar V4: the V4 streetfighter (class: 1,103 cc 90 degree V4, 153 kW at 12,750, 123 Nm at 11,500,
        // 199 kg wet, 1,496 mm, 24.5 deg / 99 mm, 120/70 and 200/60-17, 330/245 mm discs, 15/42 on 520 chain).
        BikeDesign d = moto("Nightjar V4", "Montresca", "2026", "V4 streetfighter", FrameStyle::Naked, BikeKind::Motorbike,
                            "montresca-nightjar-v4");
        d.engine = EngineLayout::VTwin; // (a V4 on the twin-pulse firing order: it sounds like its twin)
        d.cylinders = 4;
        d.displacement = 1103.0f;
        d.mass = 199.0f;
        d.wheelbase = 1.496f;
        front(d, 17.0f, tyre(17.0f, 120.0f, 0.7f), 0.120f);
        rear(d, 17.0f, tyre(17.0f, 200.0f, 0.6f), 0.200f);
        d.rakeDegrees = 24.5f;
        d.trail = 0.099f;
        d.comHeight = 0.72f;
        d.comForward = 0.02f;
        d.bikeComHeight = 0.57f;
        d.frontTravel = 0.12f;
        d.rearTravel = 0.13f;
        d.maxSteerDegrees = 28.0f;
        d.maxLeanDegrees = 55.0f;
        d.frontBrakeTorque = 1150.0f;
        d.rearBrakeTorque = 300.0f;
        d.tyreGrip = 1.3f;
        d.dragArea = 0.58f; // bolt upright behind a wide bar
        d.torqueCurve = {{1300, 50.0f}, {3000, 78.0f}, {5000, 95.0f}, {7000, 106.0f}, {9000, 116.0f}, {10500, 121.0f},
                         {11500, 123.0f}, {12750, 115.0f}, {13500, 104.0f}, {14200, 90.0f}};
        d.idleRpm = 1300.0f;
        d.redlineRpm = 14000.0f;
        d.limiterRpm = 14500.0f;
        d.gearRatios = {38.0f / 14.0f, 36.0f / 17.0f, 33.0f / 19.0f, 32.0f / 21.0f, 30.0f / 22.0f, 30.0f / 24.0f};
        d.primaryRatio = 80.0f / 45.0f;
        d.finalRatio = 42.0f / 15.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 7500.0f;
        d.engineBraking = 24.0f;
        d.shiftTime = 0.06f;
        d.quickshifter = true;
        d.abs = true;
        d.wheelieControl = true;
        d.speedLimiter = 270.0f / 3.6f;
        d.saddle = {0.0f, 0.92f, -0.16f};
        d.grips = {0.0f, 1.03f, 0.38f};
        d.barWidth = 0.80f;
        d.pegs = {0.17f, 0.40f, -0.24f};
        d.frameColour = {0.72f, 0.06f, 0.05f};
        c.push_back(d);
    }
    {
        // Nightjar 900: the 1994 naked twin (class: 904 cc air- and oil-cooled 90 degree L-twin, two valves, 54 kW
        // at 7,000, 79 Nm at 6,000, 205 kg wet, 1,430 mm, 120/70 and 170/60-17, 320/220 mm, six speeds, 15/39 on 520).
        BikeDesign d = moto("Nightjar 900", "Montresca", "1994", "naked twin", FrameStyle::Naked, BikeKind::Motorbike,
                            "montresca-nightjar-900");
        d.engine = EngineLayout::VTwin;
        d.cylinders = 2;
        d.displacement = 904.0f;
        d.mass = 205.0f;
        d.wheelbase = 1.430f;
        front(d, 17.0f, tyre(17.0f, 120.0f, 0.7f), 0.120f);
        rear(d, 17.0f, tyre(17.0f, 170.0f, 0.6f), 0.170f);
        d.rakeDegrees = 23.0f;
        d.trail = 0.104f;
        d.comHeight = 0.73f;
        d.comForward = 0.0f;
        d.bikeComHeight = 0.55f;
        d.frontTravel = 0.12f;
        d.rearTravel = 0.14f;
        d.maxSteerDegrees = 30.0f;
        d.maxLeanDegrees = 50.0f;
        d.frontBrakeTorque = 850.0f; // twin 320 mm discs, four-pot calipers of the day
        d.rearBrakeTorque = 260.0f;
        d.tyreGrip = 1.15f;
        d.dragArea = 0.58f;
        d.torqueCurve = {{1100, 48.0f}, {2000, 60.0f}, {3000, 68.0f}, {4000, 74.0f}, {5000, 77.0f}, {6000, 79.0f},
                         {7000, 74.0f}, {8000, 64.0f}, {8800, 52.0f}};
        d.idleRpm = 1100.0f;
        d.redlineRpm = 8500.0f;
        d.limiterRpm = 9000.0f;
        d.gearRatios = {37.0f / 15.0f, 30.0f / 17.0f, 27.0f / 20.0f, 24.0f / 22.0f, 23.0f / 24.0f, 24.0f / 28.0f};
        d.primaryRatio = 2.0f;
        d.finalRatio = 39.0f / 15.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 4500.0f;
        d.engineBraking = 30.0f; // two big pistons, no slipper clutch
        d.shiftTime = 0.25f;
        d.saddle = {0.0f, 0.86f, -0.14f};
        d.grips = {0.0f, 1.02f, 0.36f};
        d.barWidth = 0.72f;
        d.pegs = {0.17f, 0.37f, -0.20f};
        d.frameColour = {0.7f, 0.07f, 0.05f};
        c.push_back(d);
    }
    {
        // Peregrine V4 R: the V4 superbike (class: 998 cc 90 degree V4 revving to 16,500, 160 kW at 15,500, 112 Nm at
        // 11,500, 193 kg wet, 1,471 mm, 24.5 deg / 100 mm, 120/70 and 200/60-17, 330/245 mm, 16/43 on 520).
        BikeDesign d = moto("Peregrine V4 R", "Montresca", "2026", "V4 superbike", FrameStyle::Supersport, BikeKind::Motorbike,
                            "montresca-peregrine-v4-r");
        d.engine = EngineLayout::VTwin;
        d.cylinders = 4;
        d.displacement = 998.0f;
        d.mass = 193.0f;
        d.wheelbase = 1.471f;
        front(d, 17.0f, tyre(17.0f, 120.0f, 0.7f), 0.120f);
        rear(d, 17.0f, tyre(17.0f, 200.0f, 0.6f), 0.200f);
        d.rakeDegrees = 24.5f;
        d.trail = 0.100f;
        d.comHeight = 0.70f;
        d.comForward = 0.04f;
        d.bikeComHeight = 0.57f;
        d.frontTravel = 0.12f;
        d.rearTravel = 0.13f;
        d.maxSteerDegrees = 24.0f;
        d.maxLeanDegrees = 58.0f;
        d.frontBrakeTorque = 1200.0f;
        d.rearBrakeTorque = 300.0f;
        d.tyreGrip = 1.35f; // slicks-in-all-but-name road tyres
        d.dragArea = 0.40f; // sat up behind the screen; tucked (Shift) ~0.28
        d.torqueCurve = {{1300, 38.0f}, {3000, 58.0f}, {5000, 78.0f}, {7000, 92.0f}, {9000, 104.0f}, {11500, 112.0f},
                         {13000, 110.0f}, {15500, 98.6f}, {16200, 88.0f}, {16700, 72.0f}};
        d.idleRpm = 1300.0f;
        d.redlineRpm = 16000.0f;
        d.limiterRpm = 16500.0f;
        d.gearRatios = {38.0f / 14.0f, 36.0f / 17.0f, 33.0f / 19.0f, 32.0f / 21.0f, 30.0f / 22.0f, 30.0f / 24.0f};
        d.primaryRatio = 80.0f / 45.0f;
        d.finalRatio = 43.0f / 16.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 9500.0f;
        d.engineBraking = 20.0f; // slipper clutch and engine-brake control
        d.shiftTime = 0.05f;
        d.quickshifter = true;
        d.abs = true;
        d.wheelieControl = true;
        d.speedLimiter = 299.0f / 3.6f;
        d.saddle = {0.0f, 0.93f, -0.16f};
        d.grips = {0.0f, 0.88f, 0.45f};
        d.barWidth = 0.58f;
        d.pegs = {0.20f, 0.38f, -0.25f};
        d.frameColour = {0.75f, 0.04f, 0.04f};
        c.push_back(d);
    }
    {
        // Rondine 150: the 1961 pressed-steel scooter (class: 145.5 cc two-stroke single, 6.2 kW at 7,500, 9.8 Nm,
        // 4 speeds on the left grip, 3.50-10 tyres, drums, 1,180 mm, ~104 kg wet, 100 km/h flat out).
        BikeDesign d = moto("Rondine 150", "Montresca", "1961", "scooter", FrameStyle::StepThrough, BikeKind::Moped,
                            "montresca-rondine-150");
        d.engine = EngineLayout::TwoStroke;
        d.cylinders = 1;
        d.displacement = 145.5f;
        d.mass = 104.0f;
        d.wheelbase = 1.180f;
        front(d, 10.0f, inchTyre(10.0f, 3.5f), 0.089f);
        rear(d, 10.0f, inchTyre(10.0f, 3.5f), 0.089f);
        d.rakeDegrees = 30.0f;
        d.trail = 0.075f;
        d.comHeight = 0.72f;
        d.comForward = -0.18f; // the engine hangs off the right of the rear wheel
        d.bikeComHeight = 0.36f;
        d.frontTravel = 0.07f;
        d.rearTravel = 0.07f;
        d.maxSteerDegrees = 36.0f;
        d.maxLeanDegrees = 38.0f; // the floorboards and the engine case touch down first
        d.frontBrakeTorque = 190.0f; // 150 mm drums
        d.rearBrakeTorque = 170.0f;
        d.tyreGrip = 0.9f;
        d.dragArea = 0.62f;
        d.torqueCurve = {{1400, 4.5f}, {2500, 6.5f}, {4000, 8.6f}, {5500, 9.6f}, {6200, 9.8f}, {7000, 9.0f}, {7500, 7.9f},
                         {8200, 5.5f}};
        d.idleRpm = 1400.0f;
        d.redlineRpm = 7800.0f;
        d.limiterRpm = 8400.0f; // (no limiter then: it stops pulling)
        d.gearRatios = {2.9f, 1.83f, 1.27f, 0.97f};
        d.primaryRatio = 1.0f;
        d.finalRatio = 6.3f; // the engine drives the wheel through its own gears: no chain
        d.driveEfficiency = 0.88f;
        d.launchRpm = 4000.0f;
        d.engineBraking = 1.5f;
        d.shiftTime = 0.45f; // twist the left grip
        d.saddle = {0.0f, 0.86f, -0.20f};
        d.grips = {0.0f, 1.02f, 0.40f};
        d.barWidth = 0.66f;
        d.pegs = {0.12f, 0.20f, 0.06f}; // feet flat on the floorboard, heels near the bench
        d.stand = 1;                    // a centre stand
        d.frameColour = {0.62f, 0.78f, 0.74f};
        c.push_back(d);
    }
    // -- Kazehara: the Japanese make (inline fours from 1972 on, the hyperbike, the electric). --
    {
        // Arashi 750: the 1972 four (class: 736 cc air-cooled SOHC inline four, 50 kW at 8,000, 60 Nm at 7,000,
        // 235 kg wet, 1,453 mm, 27 deg / 95 mm, 3.25-19 and 4.00-18, one 296 mm disc and a 179 mm drum, 5 speeds).
        BikeDesign d = moto("Arashi 750", "Kazehara", "1972", "air-cooled four", FrameStyle::Naked, BikeKind::Motorbike,
                            "kazehara-arashi-750");
        d.engine = EngineLayout::InlineFour;
        d.cylinders = 4;
        d.displacement = 736.0f;
        d.mass = 235.0f;
        d.wheelbase = 1.453f;
        front(d, 19.0f, inchTyre(19.0f, 3.25f), 0.083f);
        rear(d, 18.0f, inchTyre(18.0f, 4.0f), 0.102f);
        d.rakeDegrees = 27.0f;
        d.trail = 0.095f;
        d.comHeight = 0.78f;
        d.comForward = -0.02f;
        d.bikeComHeight = 0.60f;
        d.frontTravel = 0.14f;
        d.rearTravel = 0.08f;
        d.maxSteerDegrees = 38.0f;
        d.maxLeanDegrees = 42.0f; // the centre stand and the pipes scrape
        d.frontBrakeTorque = 520.0f;
        d.rearBrakeTorque = 260.0f;
        d.tyreGrip = 0.95f;
        d.dragArea = 0.62f;
        d.torqueCurve = {{950, 34.0f}, {2000, 44.0f}, {3000, 50.0f}, {4500, 55.0f}, {6000, 59.0f}, {7000, 60.0f},
                         {8000, 58.0f}, {8800, 52.0f}, {9300, 45.0f}};
        d.idleRpm = 950.0f;
        d.redlineRpm = 8500.0f;
        d.limiterRpm = 9300.0f;
        d.gearRatios = {2.5f, 1.708f, 1.333f, 1.097f, 0.939f};
        d.primaryRatio = 1.985f;
        d.finalRatio = 48.0f / 18.0f;
        d.driveEfficiency = 0.91f;
        d.launchRpm = 3500.0f;
        d.engineBraking = 20.0f;
        d.shiftTime = 0.3f;
        d.saddle = {0.0f, 0.88f, -0.18f};
        d.grips = {0.0f, 1.08f, 0.36f};
        d.barWidth = 0.78f;
        d.pegs = {0.18f, 0.33f, -0.10f};
        d.stand = 1;
        d.frameColour = {0.55f, 0.08f, 0.06f};
        c.push_back(d);
    }
    {
        // Arashi 750 Cafe: the 1976 factory cafe racer on the same four (twin discs, clip-ons, rearsets, 4-into-1:
        // a few more kW at the top, ~225 kg).
        BikeDesign d = moto("Arashi 750 Cafe", "Kazehara", "1976", "cafe racer", FrameStyle::Naked, BikeKind::Motorbike,
                            "kazehara-arashi-750-cafe");
        d.engine = EngineLayout::InlineFour;
        d.cylinders = 4;
        d.displacement = 736.0f;
        d.mass = 225.0f;
        d.wheelbase = 1.453f;
        front(d, 19.0f, inchTyre(19.0f, 3.25f), 0.083f);
        rear(d, 18.0f, inchTyre(18.0f, 4.0f), 0.102f);
        d.rakeDegrees = 27.0f;
        d.trail = 0.095f;
        d.comHeight = 0.74f;
        d.comForward = 0.03f;
        d.bikeComHeight = 0.58f;
        d.frontTravel = 0.14f;
        d.rearTravel = 0.08f;
        d.maxSteerDegrees = 30.0f; // clip-ons hit the tank
        d.maxLeanDegrees = 45.0f;
        d.frontBrakeTorque = 780.0f; // twin 296 mm discs
        d.rearBrakeTorque = 260.0f;
        d.tyreGrip = 1.0f;
        d.dragArea = 0.50f;
        d.torqueCurve = {{950, 33.0f}, {2000, 42.0f}, {3000, 49.0f}, {4500, 55.0f}, {6000, 60.0f}, {7000, 61.5f},
                         {8000, 61.0f}, {8800, 56.0f}, {9400, 48.0f}};
        d.idleRpm = 950.0f;
        d.redlineRpm = 8800.0f;
        d.limiterRpm = 9500.0f;
        d.gearRatios = {2.5f, 1.708f, 1.333f, 1.097f, 0.939f};
        d.primaryRatio = 1.985f;
        d.finalRatio = 48.0f / 18.0f;
        d.driveEfficiency = 0.91f;
        d.launchRpm = 3800.0f;
        d.engineBraking = 20.0f;
        d.shiftTime = 0.3f;
        d.saddle = {0.0f, 0.86f, -0.16f};
        d.grips = {0.0f, 0.88f, 0.40f};
        d.barWidth = 0.62f;
        d.pegs = {0.17f, 0.38f, -0.22f};
        d.pillion = false; // a single seat with a hump
        d.stand = 1;
        d.frameColour = {0.82f, 0.62f, 0.12f};
        c.push_back(d);
    }
    {
        // Arashi 1000R: the inline-four superbike (class: 999 cc, 149 kW at 13,200, 117.6 Nm at 10,800, 203 kg wet,
        // 1,420 mm, 23.2 deg / 95 mm, 120/70 and 190/55-17, 320/220 mm, 17/45 on 525).
        BikeDesign d = moto("Arashi 1000R", "Kazehara", "2026", "superbike", FrameStyle::Supersport, BikeKind::Motorbike,
                            "kazehara-arashi-1000r");
        d.engine = EngineLayout::InlineFour;
        d.cylinders = 4;
        d.displacement = 999.0f;
        d.mass = 203.0f;
        d.wheelbase = 1.420f;
        front(d, 17.0f, tyre(17.0f, 120.0f, 0.7f), 0.120f);
        rear(d, 17.0f, tyre(17.0f, 190.0f, 0.55f), 0.190f);
        d.rakeDegrees = 23.2f;
        d.trail = 0.095f;
        d.comHeight = 0.70f;
        d.comForward = 0.03f;
        d.bikeComHeight = 0.57f;
        d.frontTravel = 0.12f;
        d.rearTravel = 0.13f;
        d.maxSteerDegrees = 25.0f;
        d.maxLeanDegrees = 56.0f;
        d.frontBrakeTorque = 1100.0f;
        d.rearBrakeTorque = 300.0f;
        d.tyreGrip = 1.3f;
        d.dragArea = 0.42f;
        d.torqueCurve = {{1300, 40.0f}, {3000, 60.0f}, {5000, 78.0f}, {7000, 92.0f}, {9000, 108.0f}, {10800, 117.6f},
                         {12000, 113.0f}, {13200, 108.0f}, {13800, 98.0f}, {14200, 84.0f}};
        d.idleRpm = 1300.0f;
        d.redlineRpm = 13500.0f;
        d.limiterRpm = 14000.0f;
        d.gearRatios = {2.562f, 2.052f, 1.714f, 1.5f, 1.36f, 1.269f};
        d.primaryRatio = 1.652f;
        d.finalRatio = 45.0f / 17.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 9000.0f;
        d.engineBraking = 22.0f;
        d.shiftTime = 0.06f;
        d.quickshifter = true;
        d.abs = true;
        d.wheelieControl = true;
        d.speedLimiter = 299.0f / 3.6f;
        d.saddle = {0.0f, 0.91f, -0.15f};
        d.grips = {0.0f, 0.86f, 0.42f};
        d.barWidth = 0.64f;
        d.pegs = {0.18f, 0.41f, -0.26f};
        d.frameColour = {0.08f, 0.22f, 0.62f};
        c.push_back(d);
    }
    {
        // Arashi E: the electric naked (class: 82 kW peak, 190 Nm from standstill, 17.3 kWh in the frame, 220 kg,
        // one belt ratio, 200 km/h, regen on a shut throttle).
        BikeDesign d = moto("Arashi E", "Kazehara", "2027", "electric naked", FrameStyle::ElectricNaked, BikeKind::Motorbike,
                            "kazehara-arashi-e");
        d.engine = EngineLayout::Electric;
        d.mass = 220.0f;
        d.wheelbase = 1.450f;
        front(d, 17.0f, tyre(17.0f, 120.0f, 0.7f), 0.120f);
        rear(d, 17.0f, tyre(17.0f, 180.0f, 0.55f), 0.180f);
        d.rakeDegrees = 24.5f;
        d.trail = 0.094f;
        d.comHeight = 0.71f;
        d.comForward = 0.0f;
        d.bikeComHeight = 0.55f;
        d.frontTravel = 0.12f;
        d.rearTravel = 0.14f;
        d.maxSteerDegrees = 31.0f;
        d.maxLeanDegrees = 52.0f;
        d.frontBrakeTorque = 980.0f;
        d.rearBrakeTorque = 300.0f;
        d.tyreGrip = 1.25f;
        d.dragArea = 0.55f;
        d.torqueCurve = {{0, 190.0f}, {4100, 190.0f}, {5000, 156.6f}, {6000, 130.5f}, {7000, 111.9f}, {7600, 103.0f}, {7900, 60.0f}};
        d.idleRpm = 0.0f;
        d.redlineRpm = 7600.0f;
        d.limiterRpm = 7800.0f;
        d.gearRatios = {1.0f};
        d.primaryRatio = 1.0f;
        d.finalRatio = 90.0f / 20.0f;
        d.driveEfficiency = 0.93f;
        d.engineBraking = 40.0f; // regen
        d.abs = true;
        d.wheelieControl = true;
        d.beltDrive = true;
        d.batteryWh = 17300.0f;
        d.speedLimiter = 200.0f / 3.6f;
        d.saddle = {0.0f, 0.86f, -0.15f};
        d.grips = {0.0f, 1.02f, 0.36f};
        d.barWidth = 0.76f;
        d.pegs = {0.16f, 0.37f, -0.18f};
        d.frameColour = {0.9f, 0.9f, 0.92f};
        c.push_back(d);
    }
    {
        // Tsubame 1350: the hyperbike (class: 1,340 cc inline four, 140 kW at 9,700, 150 Nm at 7,000, 264 kg wet,
        // 1,480 mm, 23 deg / 90 mm, 120/70 and 190/50-17, 320/260 mm, 299 km/h limited).
        BikeDesign d = moto("Tsubame 1350", "Kazehara", "2022", "hyperbike", FrameStyle::Supersport, BikeKind::Motorbike,
                            "kazehara-tsubame-1350");
        d.engine = EngineLayout::InlineFour;
        d.cylinders = 4;
        d.displacement = 1340.0f;
        d.mass = 264.0f;
        d.wheelbase = 1.480f;
        front(d, 17.0f, tyre(17.0f, 120.0f, 0.7f), 0.120f);
        rear(d, 17.0f, tyre(17.0f, 190.0f, 0.5f), 0.190f);
        d.rakeDegrees = 23.0f;
        d.trail = 0.090f;
        d.comHeight = 0.69f;
        d.comForward = 0.02f;
        d.bikeComHeight = 0.55f;
        d.frontTravel = 0.12f;
        d.rearTravel = 0.12f;
        d.maxSteerDegrees = 27.0f;
        d.maxLeanDegrees = 52.0f;
        d.frontBrakeTorque = 1150.0f;
        d.rearBrakeTorque = 330.0f;
        d.tyreGrip = 1.25f;
        d.dragArea = 0.38f; // the slipperiest shape on the road
        d.torqueCurve = {{1100, 70.0f}, {2000, 90.0f}, {3000, 108.0f}, {4000, 120.0f}, {5000, 133.0f}, {6000, 144.0f},
                         {7000, 150.0f}, {8000, 146.0f}, {9700, 137.8f}, {10500, 120.0f}, {11000, 100.0f}};
        d.idleRpm = 1100.0f;
        d.redlineRpm = 10500.0f;
        d.limiterRpm = 11000.0f;
        d.gearRatios = {2.615f, 1.937f, 1.526f, 1.285f, 1.136f, 1.043f};
        d.primaryRatio = 1.596f;
        d.finalRatio = 40.0f / 17.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 4500.0f;
        d.engineBraking = 26.0f;
        d.shiftTime = 0.07f;
        d.quickshifter = true;
        d.abs = true;
        d.wheelieControl = true;
        d.speedLimiter = 299.0f / 3.6f;
        d.saddle = {0.0f, 0.86f, -0.18f};
        d.grips = {0.0f, 0.92f, 0.42f};
        d.barWidth = 0.66f;
        d.pegs = {0.18f, 0.38f, -0.24f};
        d.frameColour = {0.12f, 0.13f, 0.15f};
        c.push_back(d);
    }
    // -- Hartwin: the German make (flat twins, shaft drive). --
    {
        // Reise 750: the 1973 boxer tourer (class: 745 cc air-cooled flat twin, 37 kW at 6,200, 54 Nm at 5,000,
        // 210 kg wet, 1,435 mm, 62 deg head angle / 85 mm, 3.25-19 and 4.00-18, 200 mm drums, 4 speeds, shaft).
        BikeDesign d = moto("Reise 750", "Hartwin", "1973", "boxer tourer", FrameStyle::Naked, BikeKind::Motorbike,
                            "hartwin-reise-750");
        d.engine = EngineLayout::Boxer;
        d.cylinders = 2;
        d.displacement = 745.0f;
        d.mass = 210.0f;
        d.wheelbase = 1.435f;
        front(d, 19.0f, inchTyre(19.0f, 3.25f), 0.083f);
        rear(d, 18.0f, inchTyre(18.0f, 4.0f), 0.102f);
        d.rakeDegrees = 28.0f;
        d.trail = 0.085f;
        d.comHeight = 0.72f; // the cylinders sit low
        d.comForward = -0.02f;
        d.bikeComHeight = 0.52f;
        d.frontTravel = 0.21f;
        d.rearTravel = 0.125f;
        d.maxSteerDegrees = 40.0f;
        d.maxLeanDegrees = 40.0f; // the cylinder heads
        d.frontBrakeTorque = 380.0f;
        d.rearBrakeTorque = 240.0f;
        d.tyreGrip = 0.95f;
        d.dragArea = 0.62f;
        d.torqueCurve = {{900, 36.0f}, {2000, 45.0f}, {3000, 50.0f}, {4000, 53.0f}, {5000, 54.0f}, {6000, 52.0f},
                         {6800, 46.0f}, {7300, 38.0f}};
        d.idleRpm = 900.0f;
        d.redlineRpm = 7000.0f;
        d.limiterRpm = 7600.0f;
        d.gearRatios = {3.896f, 2.578f, 1.875f, 1.5f};
        d.primaryRatio = 1.0f;
        d.finalRatio = 3.36f;
        d.driveEfficiency = 0.89f;
        d.shaftDrive = true;
        d.launchRpm = 3000.0f;
        d.engineBraking = 18.0f;
        d.shiftTime = 0.4f; // a slow, clunky box
        d.saddle = {0.0f, 0.88f, -0.18f};
        d.grips = {0.0f, 1.08f, 0.36f};
        d.barWidth = 0.78f;
        d.pegs = {0.20f, 0.33f, -0.08f};
        d.stand = 1;
        d.frameColour = {0.08f, 0.08f, 0.09f};
        c.push_back(d);
    }
    {
        // Reise 1300 X: the adventure boxer (class: 1,300 cc flat twin, 107 kW at 7,750, 149 Nm at 6,500, 237 kg wet,
        // 1,519 mm, 63.8 deg / 112 mm, 120/70-19 and 170/60-17, 310/285 mm, wishbone fork, shaft drive).
        BikeDesign d = moto("Reise 1300 X", "Hartwin", "2026", "adventure boxer", FrameStyle::Tourer, BikeKind::Motorbike,
                            "hartwin-reise-1300-x");
        d.engine = EngineLayout::Boxer;
        d.cylinders = 2;
        d.displacement = 1300.0f;
        d.mass = 237.0f;
        d.wheelbase = 1.519f;
        front(d, 19.0f, tyre(19.0f, 120.0f, 0.7f), 0.120f);
        rear(d, 17.0f, tyre(17.0f, 170.0f, 0.6f), 0.170f);
        d.rakeDegrees = 26.2f;
        d.trail = 0.112f;
        d.comHeight = 0.78f;
        d.comForward = -0.01f;
        d.bikeComHeight = 0.58f;
        d.frontTravel = 0.19f;
        d.rearTravel = 0.20f;
        d.maxSteerDegrees = 38.0f;
        d.maxLeanDegrees = 48.0f;
        d.frontBrakeTorque = 1000.0f;
        d.rearBrakeTorque = 360.0f;
        d.tyreGrip = 1.1f;
        d.dragArea = 0.70f;
        d.torqueCurve = {{1000, 90.0f}, {2000, 112.0f}, {3000, 128.0f}, {4000, 136.0f}, {5000, 142.0f}, {6500, 149.0f},
                         {7750, 136.0f}, {8700, 115.0f}, {9200, 95.0f}};
        d.idleRpm = 1000.0f;
        d.redlineRpm = 9000.0f;
        d.limiterRpm = 9300.0f;
        d.gearRatios = {2.438f, 1.714f, 1.296f, 1.059f, 0.906f, 0.794f};
        d.primaryRatio = 1.65f;
        d.finalRatio = 2.91f;
        d.driveEfficiency = 0.9f;
        d.shaftDrive = true;
        d.launchRpm = 3500.0f;
        d.engineBraking = 32.0f;
        d.shiftTime = 0.08f;
        d.quickshifter = true;
        d.abs = true;
        d.wheelieControl = true;
        d.saddle = {0.0f, 0.93f, -0.20f};
        d.grips = {0.0f, 1.16f, 0.30f};
        d.barWidth = 0.92f;
        d.pegs = {0.20f, 0.42f, -0.14f};
        d.frameColour = {0.85f, 0.86f, 0.88f};
        c.push_back(d);
    }
    // -- Stelvar: the Austrian make (dirt and supermoto singles). --
    {
        // SM 700: the road supermoto (class: 690 cc single, 55 kW at 8,000, 73.5 Nm at 6,500, 160 kg wet, 1,475 mm,
        // 63.6 deg / 108 mm, 17 in wheels, 320/240 mm, 250 mm travel, a quickshifter and cornering ABS).
        BikeDesign d = moto("SM 700", "Stelvar", "2025", "supermoto", FrameStyle::Enduro, BikeKind::Motorbike, "stelvar-sm-700");
        d.engine = EngineLayout::Single;
        d.cylinders = 1;
        d.displacement = 690.0f;
        d.mass = 160.0f;
        d.wheelbase = 1.475f;
        front(d, 17.0f, tyre(17.0f, 120.0f, 0.7f), 0.120f);
        rear(d, 17.0f, tyre(17.0f, 160.0f, 0.6f), 0.160f);
        d.rakeDegrees = 26.4f;
        d.trail = 0.108f;
        d.comHeight = 0.80f;
        d.comForward = -0.02f;
        d.bikeComHeight = 0.60f;
        d.frontTravel = 0.215f;
        d.rearTravel = 0.24f;
        d.maxSteerDegrees = 38.0f;
        d.maxLeanDegrees = 52.0f;
        d.frontBrakeTorque = 880.0f;
        d.rearBrakeTorque = 330.0f;
        d.tyreGrip = 1.2f;
        d.dragArea = 0.62f;
        d.torqueCurve = {{1600, 45.0f}, {3000, 58.0f}, {4500, 67.0f}, {6500, 73.5f}, {7500, 70.0f}, {8000, 67.0f},
                         {8800, 56.0f}, {9200, 45.0f}};
        d.idleRpm = 1600.0f;
        d.redlineRpm = 8800.0f;
        d.limiterRpm = 9200.0f;
        d.gearRatios = {2.462f, 1.75f, 1.36f, 1.087f, 0.92f, 0.808f};
        d.primaryRatio = 79.0f / 36.0f;
        d.finalRatio = 40.0f / 16.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 4500.0f;
        d.engineBraking = 26.0f; // a big single's thump-thump-thump on a shut throttle (slipper clutch)
        d.shiftTime = 0.07f;
        d.quickshifter = true;
        d.abs = true;
        d.wheelieControl = true;
        d.saddle = {0.0f, 0.96f, -0.14f};
        d.grips = {0.0f, 1.16f, 0.30f};
        d.barWidth = 0.80f;
        d.pegs = {0.17f, 0.43f, -0.10f};
        d.pillion = false;
        d.frameColour = {0.95f, 0.45f, 0.05f};
        c.push_back(d);
    }
    {
        // MX 250: the 1978 motocrosser (class: 246 cc reed-valve two-stroke, 28 kW at 8,500, 32 Nm at 7,500, 108 kg,
        // 1,430 mm, 3.00-21 and 4.50-18 knobblies, drums, 279/254 mm travel, kick start).
        BikeDesign d = moto("MX 250", "Stelvar", "1978", "motocross", FrameStyle::Motocross, BikeKind::DirtBike, "stelvar-mx-250");
        d.engine = EngineLayout::TwoStroke;
        d.cylinders = 1;
        d.displacement = 246.0f;
        d.mass = 108.0f;
        d.wheelbase = 1.430f;
        front(d, 21.0f, inchTyre(21.0f, 3.0f), 0.076f);
        rear(d, 18.0f, inchTyre(18.0f, 4.5f), 0.114f);
        d.rakeDegrees = 29.0f;
        d.trail = 0.12f;
        d.comHeight = 0.88f;
        d.comForward = -0.04f;
        d.bikeComHeight = 0.62f;
        d.frontTravel = 0.279f;
        d.rearTravel = 0.254f;
        d.maxSteerDegrees = 40.0f;
        d.maxLeanDegrees = 50.0f;
        d.frontBrakeTorque = 330.0f; // drums
        d.rearBrakeTorque = 260.0f;
        d.tyreGrip = 1.0f;
        d.dragArea = 0.62f;
        d.torqueCurve = {{1500, 9.0f}, {3500, 15.0f}, {5500, 22.0f}, {6500, 28.0f}, {7500, 32.0f}, {8500, 31.0f},
                         {9200, 26.0f}, {9800, 18.0f}};
        d.idleRpm = 1500.0f;
        d.redlineRpm = 9500.0f;
        d.limiterRpm = 10000.0f;
        d.gearRatios = {2.333f, 1.733f, 1.375f, 1.13f, 0.954f};
        d.primaryRatio = 3.217f;
        d.finalRatio = 49.0f / 13.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 7000.0f;
        d.engineBraking = 4.0f; // a two-stroke barely holds back
        d.shiftTime = 0.2f;
        d.knobbly = true;
        d.saddle = {0.0f, 1.00f, -0.10f};
        d.grips = {0.0f, 1.18f, 0.32f};
        d.barWidth = 0.84f;
        d.pegs = {0.17f, 0.42f, -0.08f};
        d.pillion = false;
        d.stand = 2; // no stand: it leans on whatever's there (drawn upright)
        d.frameColour = {0.95f, 0.95f, 0.92f};
        c.push_back(d);
    }
    {
        // MX 450: the four-stroke motocrosser (class: 450 cc single, 47 kW at 9,500, 50 Nm at 7,000, 106 kg ready to
        // ride, 1,485 mm, 80/100-21 and 110/90-19, 260/220 mm, 310/300 mm travel, launch and traction control).
        BikeDesign d = moto("MX 450", "Stelvar", "2026", "motocross", FrameStyle::Motocross, BikeKind::DirtBike, "stelvar-mx-450");
        d.engine = EngineLayout::Single;
        d.cylinders = 1;
        d.displacement = 450.0f;
        d.mass = 106.0f;
        d.wheelbase = 1.485f;
        front(d, 21.0f, tyre(21.0f, 80.0f, 1.0f), 0.080f);
        rear(d, 19.0f, tyre(19.0f, 110.0f, 0.9f), 0.110f);
        d.rakeDegrees = 26.5f;
        d.trail = 0.115f;
        d.comHeight = 0.90f;
        d.comForward = -0.03f;
        d.bikeComHeight = 0.64f;
        d.frontTravel = 0.31f;
        d.rearTravel = 0.30f;
        d.maxSteerDegrees = 42.0f;
        d.maxLeanDegrees = 52.0f;
        d.frontBrakeTorque = 600.0f;
        d.rearBrakeTorque = 330.0f;
        d.tyreGrip = 1.05f;
        d.dragArea = 0.62f;
        d.torqueCurve = {{1900, 30.0f}, {3500, 38.0f}, {5000, 45.0f}, {7000, 50.0f}, {8500, 49.0f}, {9500, 47.3f},
                         {11000, 40.0f}, {12500, 31.0f}, {13400, 24.0f}};
        d.idleRpm = 1900.0f;
        d.redlineRpm = 13000.0f;
        d.limiterRpm = 13400.0f;
        d.gearRatios = {2.0f, 1.588f, 1.316f, 1.118f, 0.96f};
        d.primaryRatio = 76.0f / 31.0f;
        d.finalRatio = 48.0f / 13.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 8000.0f;
        d.engineBraking = 14.0f;
        d.shiftTime = 0.15f;
        d.wheelieControl = true; // the traction control map
        d.knobbly = true;
        d.saddle = {0.0f, 1.02f, -0.10f};
        d.grips = {0.0f, 1.20f, 0.32f};
        d.barWidth = 0.81f;
        d.pegs = {0.17f, 0.44f, -0.08f};
        d.pillion = false;
        d.stand = 2;
        d.frameColour = {0.95f, 0.45f, 0.05f};
        c.push_back(d);
    }
    // -- Ironwake: the American make (V-twins from 1948 on, the chopper, the baggers). --
    {
        // Drifter: the 1948 springer bobber (class: 1,200 cc overhead-valve 45 degree V-twin, 37 kW at 4,800, 95 Nm at
        // 3,000, ~255 kg, 1,510 mm, 5.00-16 tyres, rigid rear, drums, hand shift and foot clutch, 4 speeds).
        BikeDesign d = moto("Drifter", "Ironwake", "1948", "bobber", FrameStyle::Cruiser, BikeKind::Motorbike, "ironwake-drifter");
        d.engine = EngineLayout::VTwin;
        d.cylinders = 2;
        d.displacement = 1200.0f;
        d.mass = 255.0f;
        d.wheelbase = 1.510f;
        front(d, 16.0f, inchTyre(16.0f, 5.0f), 0.127f);
        rear(d, 16.0f, inchTyre(16.0f, 5.0f), 0.127f);
        d.rakeDegrees = 29.0f;
        d.trail = 0.11f;
        d.comHeight = 0.72f;
        d.comForward = -0.04f;
        d.bikeComHeight = 0.52f;
        d.frontTravel = 0.06f; // the springer's short swing
        d.rearTravel = 0.02f;  // a rigid frame: the tyre and the sprung saddle
        d.maxSteerDegrees = 40.0f;
        d.maxLeanDegrees = 32.0f; // the footboards drag early
        d.frontBrakeTorque = 260.0f;
        d.rearBrakeTorque = 340.0f;
        d.tyreGrip = 0.9f;
        d.dragArea = 0.70f;
        d.torqueCurve = {{800, 60.0f}, {1500, 78.0f}, {2200, 88.0f}, {3000, 95.0f}, {3800, 92.0f}, {4500, 84.0f},
                         {4800, 77.0f}, {5300, 62.0f}};
        d.idleRpm = 800.0f;
        d.redlineRpm = 5000.0f;
        d.limiterRpm = 5400.0f;
        d.gearRatios = {3.0f, 1.82f, 1.23f, 1.0f};
        d.primaryRatio = 37.0f / 22.0f;
        d.finalRatio = 51.0f / 23.0f;
        d.driveEfficiency = 0.9f;
        d.launchRpm = 1800.0f;
        d.engineBraking = 30.0f;
        d.shiftTime = 0.7f; // the hand lever by the tank, foot on the clutch rocker
        d.saddle = {0.0f, 0.80f, -0.22f};
        d.grips = {0.0f, 1.04f, 0.38f};
        d.barWidth = 0.80f;
        d.pegs = {0.22f, 0.28f, 0.10f}; // footboards, forward
        d.pillion = false;
        d.frameColour = {0.10f, 0.11f, 0.10f};
        c.push_back(d);
    }
    {
        // Longhorn: the 1971 long-fork chopper (1,200 cc V-twin, ~45 kW, 100 Nm; rigid, 40 deg rake, 1,730 mm, a skinny
        // 21 in front with next to no brake, 5.00-16 rear, ape hangers, 4 speeds).
        BikeDesign d = moto("Longhorn", "Ironwake", "1971", "chopper", FrameStyle::Cruiser, BikeKind::Motorbike, "ironwake-longhorn");
        d.engine = EngineLayout::VTwin;
        d.cylinders = 2;
        d.displacement = 1200.0f;
        d.mass = 240.0f;
        d.wheelbase = 1.730f;
        front(d, 21.0f, inchTyre(21.0f, 2.75f), 0.070f);
        rear(d, 16.0f, inchTyre(16.0f, 5.0f), 0.127f);
        d.rakeDegrees = 40.0f;
        d.trail = 0.16f; // slow to turn in, it flops at walking pace
        d.comHeight = 0.74f;
        d.comForward = -0.10f;
        d.bikeComHeight = 0.52f;
        d.frontTravel = 0.10f;
        d.rearTravel = 0.02f;
        d.maxSteerDegrees = 30.0f;
        d.maxLeanDegrees = 34.0f;
        d.frontBrakeTorque = 120.0f; // a spool hub: the old builders' "brakes slow you down"
        d.rearBrakeTorque = 360.0f;
        d.tyreGrip = 0.9f;
        d.dragArea = 0.78f; // arms up on the apes
        d.torqueCurve = {{800, 65.0f}, {1500, 84.0f}, {2400, 96.0f}, {3200, 100.0f}, {4000, 95.0f}, {4800, 84.0f},
                         {5400, 72.0f}, {5800, 58.0f}};
        d.idleRpm = 800.0f;
        d.redlineRpm = 5400.0f;
        d.limiterRpm = 5800.0f;
        d.gearRatios = {3.0f, 1.82f, 1.23f, 1.0f};
        d.primaryRatio = 37.0f / 22.0f;
        d.finalRatio = 51.0f / 23.0f;
        d.driveEfficiency = 0.9f;
        d.launchRpm = 2000.0f;
        d.engineBraking = 30.0f;
        d.shiftTime = 0.45f;
        d.saddle = {0.0f, 0.76f, -0.30f};
        d.grips = {0.0f, 1.45f, 0.34f};
        d.barWidth = 0.86f;
        d.pegs = {0.20f, 0.36f, 0.36f}; // forward controls
        d.frameColour = {0.62f, 0.12f, 0.55f};
        c.push_back(d);
    }
    {
        // Highwayman: the 1965 dresser (class: 1,200 cc electric-start touring V-twin, 45 kW at 5,400, 98 Nm at 3,200,
        // ~355 kg dressed, 1,524 mm, 5.10-16, drums, twin shocks, floorboards, hard bags, 4 speeds).
        BikeDesign d = moto("Highwayman", "Ironwake", "1965", "dresser", FrameStyle::Cruiser, BikeKind::Motorbike,
                            "ironwake-highwayman");
        d.engine = EngineLayout::VTwin;
        d.cylinders = 2;
        d.displacement = 1200.0f;
        d.mass = 355.0f;
        d.wheelbase = 1.524f;
        front(d, 16.0f, inchTyre(16.0f, 5.1f), 0.130f);
        rear(d, 16.0f, inchTyre(16.0f, 5.1f), 0.130f);
        d.rakeDegrees = 29.0f;
        d.trail = 0.15f;
        d.comHeight = 0.74f;
        d.comForward = -0.06f;
        d.bikeComHeight = 0.56f;
        d.frontTravel = 0.10f;
        d.rearTravel = 0.075f;
        d.maxSteerDegrees = 40.0f;
        d.maxLeanDegrees = 30.0f;
        d.frontBrakeTorque = 300.0f;
        d.rearBrakeTorque = 380.0f;
        d.tyreGrip = 0.9f;
        d.dragArea = 0.80f; // the fairing, the bags, the crash bars
        d.panniers = true;
        d.torqueCurve = {{800, 64.0f}, {1500, 82.0f}, {2400, 94.0f}, {3200, 98.0f}, {4000, 94.0f}, {4800, 86.0f},
                         {5400, 79.0f}, {5800, 64.0f}};
        d.idleRpm = 800.0f;
        d.redlineRpm = 5400.0f;
        d.limiterRpm = 5800.0f;
        d.gearRatios = {3.0f, 1.82f, 1.23f, 1.0f};
        d.primaryRatio = 37.0f / 22.0f;
        d.finalRatio = 51.0f / 22.0f;
        d.driveEfficiency = 0.9f;
        d.launchRpm = 1800.0f;
        d.engineBraking = 30.0f;
        d.shiftTime = 0.45f;
        d.saddle = {0.0f, 0.82f, -0.24f};
        d.grips = {0.0f, 1.10f, 0.34f};
        d.barWidth = 0.86f;
        d.pegs = {0.22f, 0.34f, 0.10f}; // floorboards
        d.frameColour = {0.08f, 0.28f, 0.22f};
        c.push_back(d);
    }
    {
        // Highwayman ST: the performance bagger (class: 1,923 cc 45 degree V-twin, 79 kW at 5,020, 176 Nm at 3,500,
        // 380 kg, 1,625 mm, 26 deg / 173 mm, 130/60-19 and 180/55-18, 6 speeds, belt drive).
        BikeDesign d = moto("Highwayman ST", "Ironwake", "2026", "bagger", FrameStyle::Cruiser, BikeKind::Motorbike,
                            "ironwake-highwayman-st");
        d.engine = EngineLayout::VTwin;
        d.cylinders = 2;
        d.displacement = 1923.0f;
        d.mass = 380.0f;
        d.wheelbase = 1.625f;
        front(d, 19.0f, tyre(19.0f, 130.0f, 0.6f), 0.130f);
        rear(d, 18.0f, tyre(18.0f, 180.0f, 0.55f), 0.180f);
        d.rakeDegrees = 26.0f;
        d.trail = 0.173f;
        d.comHeight = 0.72f;
        d.comForward = -0.06f;
        d.bikeComHeight = 0.56f;
        d.frontTravel = 0.117f;
        d.rearTravel = 0.076f;
        d.maxSteerDegrees = 36.0f;
        d.maxLeanDegrees = 32.0f;
        d.frontBrakeTorque = 1000.0f;
        d.rearBrakeTorque = 450.0f;
        d.tyreGrip = 1.05f;
        d.dragArea = 0.75f;
        d.panniers = true;
        d.torqueCurve = {{850, 120.0f}, {1500, 145.0f}, {2500, 166.0f}, {3500, 176.0f}, {4200, 172.0f}, {5020, 150.0f},
                         {5600, 128.0f}, {6000, 105.0f}};
        d.idleRpm = 850.0f;
        d.redlineRpm = 5600.0f;
        d.limiterRpm = 6000.0f;
        d.gearRatios = {3.34f, 2.31f, 1.72f, 1.39f, 1.18f, 1.0f};
        d.primaryRatio = 34.0f / 22.0f;
        d.finalRatio = 68.0f / 32.0f;
        d.driveEfficiency = 0.93f;
        d.beltDrive = true;
        d.launchRpm = 1800.0f;
        d.engineBraking = 40.0f;
        d.shiftTime = 0.3f; // the famous clunk
        d.abs = true;
        d.saddle = {0.0f, 0.78f, -0.26f};
        d.grips = {0.0f, 1.08f, 0.30f};
        d.barWidth = 0.86f;
        d.pegs = {0.22f, 0.32f, 0.12f};
        d.frameColour = {0.06f, 0.06f, 0.07f};
        c.push_back(d);
    }
    {
        // Nightfall 1250: the performance cruiser (class: 1,252 cc liquid-cooled 60 degree V-twin, 90 kW at 7,500,
        // 127 Nm at 6,000, 228 kg, 1,520 mm, 30 deg / 148 mm, 160/70-17 and 180/70-16, one disc, belt drive).
        BikeDesign d = moto("Nightfall 1250", "Ironwake", "2026", "sport cruiser", FrameStyle::Cruiser, BikeKind::Motorbike,
                            "ironwake-nightfall-1250");
        d.engine = EngineLayout::VTwin;
        d.cylinders = 2;
        d.displacement = 1252.0f;
        d.mass = 228.0f;
        d.wheelbase = 1.520f;
        front(d, 17.0f, tyre(17.0f, 160.0f, 0.7f), 0.160f);
        rear(d, 16.0f, tyre(16.0f, 180.0f, 0.7f), 0.180f);
        d.rakeDegrees = 30.0f;
        d.trail = 0.148f;
        d.comHeight = 0.70f;
        d.comForward = -0.04f;
        d.bikeComHeight = 0.52f;
        d.frontTravel = 0.092f;
        d.rearTravel = 0.051f;
        d.maxSteerDegrees = 33.0f;
        d.maxLeanDegrees = 34.0f;
        d.frontBrakeTorque = 720.0f;
        d.rearBrakeTorque = 320.0f;
        d.tyreGrip = 1.1f;
        d.dragArea = 0.66f;
        d.torqueCurve = {{1000, 82.0f}, {2000, 100.0f}, {3000, 110.0f}, {4000, 116.0f}, {5000, 122.0f}, {6000, 127.0f},
                         {7500, 114.0f}, {8500, 95.0f}, {9500, 70.0f}};
        d.idleRpm = 1000.0f;
        d.redlineRpm = 9000.0f;
        d.limiterRpm = 9500.0f;
        d.gearRatios = {2.71f, 1.86f, 1.43f, 1.17f, 1.0f, 0.88f};
        d.primaryRatio = 1.5f;
        d.finalRatio = 2.75f;
        d.driveEfficiency = 0.93f;
        d.beltDrive = true;
        d.launchRpm = 3200.0f;
        d.engineBraking = 32.0f;
        d.shiftTime = 0.15f;
        d.abs = true;
        d.wheelieControl = true;
        d.saddle = {0.0f, 0.78f, -0.22f};
        d.grips = {0.0f, 1.02f, 0.34f};
        d.barWidth = 0.80f;
        d.pegs = {0.20f, 0.36f, 0.22f}; // forward controls
        d.pillion = false;
        d.frameColour = {0.10f, 0.10f, 0.11f};
        c.push_back(d);
    }
    for (size_t k = c.size() - 19; k < c.size(); ++k)
        fromPack(c[k]);
}


namespace {

// The figures every engined bike of Motorcycles-01 sets, in one call (the rest each bike sets itself).
struct Sport {
    float mass, wheelbase, rake, trail, comHeight, comForward, bikeCom, frontTravel, rearTravel, steer, lean, frontBrake, rearBrake,
        grip, drag;
};
void sport(BikeDesign& d, const Sport& s)
{
    d.mass = s.mass;
    d.wheelbase = s.wheelbase;
    d.rakeDegrees = s.rake;
    d.trail = s.trail;
    d.comHeight = s.comHeight;
    d.comForward = s.comForward;
    d.bikeComHeight = s.bikeCom;
    d.frontTravel = s.frontTravel;
    d.rearTravel = s.rearTravel;
    d.maxSteerDegrees = s.steer;
    d.maxLeanDegrees = s.lean;
    d.frontBrakeTorque = s.frontBrake;
    d.rearBrakeTorque = s.rearBrake;
    d.tyreGrip = s.grip;
    d.dragArea = s.drag;
}
void engine(BikeDesign& d, EngineLayout layout, int cylinders, float cc, float idle, float redline, float limiter)
{
    d.engine = layout;
    d.cylinders = cylinders;
    d.displacement = cc;
    d.idleRpm = idle;
    d.redlineRpm = redline;
    d.limiterRpm = limiter;
}

} // namespace

void addCity3Bikes(std::vector<BikeDesign>& c)
{
    // vvslov's city set 3 (01-02, release originals-city3-270102): four small scooters and mopeds and three
    // Voltra e-bikes. Each starts from a drawn one of its kind (the Rondine Postino 125, the Lake Cycle E) and takes
    // its class's published figures; wheels, wheelbase, rake, seat and bars come from its pack (fromPack).
    const size_t first = c.size();
    auto like = [&](const char* name) {
        for (const BikeDesign& d : c)
            if (d.name == std::string(name))
                return d;
        return c.front();
    };
    const BikeDesign scooter = like("Rondine Postino 125"), ebike = like("Lake Cycle E");
    auto small = [&](const char* name, const char* maker, const char* year, const char* style, const char* pack) {
        BikeDesign d = scooter;
        d.name = name;
        d.maker = maker;
        d.year = year;
        d.style = style;
        d.pack = pack;
        d.topBox = false;
        return d;
    };
    {
        // Suzume 50: a 50 cc four-stroke scooter (class: 49 cc air-cooled single, 2.6 kW at 8,000, 3.5 Nm at 6,500,
        // 80 kg, CVT, governed about 60 km/h).
        BikeDesign d = small("Suzume 50", "Minato", "2012", "50 cc scooter", "minato-suzume-50");
        engine(d, EngineLayout::Single, 1, 49.0f, 1800.0f, 8500.0f, 9000.0f);
        d.mass = 80.0f;
        d.torqueCurve = {{1800, 2.2f}, {4000, 3.0f}, {6500, 3.5f}, {8000, 3.1f}, {9000, 2.2f}};
        d.cvtLow = 24.0f;
        d.cvtHigh = 9.0f;
        d.speedLimiter = 60.0f / 3.6f;
        d.frameColour = {0.93f, 0.93f, 0.91f};
        c.push_back(d);
    }
    {
        // Hashi 150: the commuter scooter (class: 149 cc liquid-cooled single, 10 kW at 8,500, 14 Nm at 6,500, 130 kg,
        // CVT, about 105 km/h).
        BikeDesign d = small("Hashi 150", "Minato", "2018", "150 cc scooter", "minato-hashi-150");
        engine(d, EngineLayout::Single, 1, 149.0f, 1700.0f, 9000.0f, 9500.0f);
        d.mass = 130.0f;
        d.torqueCurve = {{1700, 8.0f}, {3500, 11.5f}, {5000, 13.2f}, {6500, 14.0f}, {8500, 11.8f}, {9500, 8.0f}};
        d.abs = true;
        d.frameColour = {0.08f, 0.08f, 0.09f};
        c.push_back(d);
    }
    {
        // Sparrow 50: the 1978 pedal moped (class: 49 cc two-stroke, 1.1 kW, one speed through a centrifugal clutch,
        // 45 kg, about 48 km/h).
        BikeDesign d = small("Sparrow 50", "Stelvar", "1978", "pedal moped", "stelvar-sparrow-50");
        engine(d, EngineLayout::TwoStroke, 1, 49.0f, 2000.0f, 5500.0f, 6000.0f);
        d.mass = 45.0f;
        d.torqueCurve = {{2000, 1.6f}, {3500, 2.3f}, {4500, 2.4f}, {5500, 2.0f}, {6000, 1.4f}};
        d.cvtLow = 18.0f;
        d.cvtHigh = 14.0f;
        d.speedLimiter = 48.0f / 3.6f;
        d.abs = false;
        d.frameColour = {0.78f, 0.52f, 0.16f};
        c.push_back(d);
    }
    {
        // Cicala 50: the 1999 step-through moped (class: 49 cc two-stroke, variator, 1.3 kW, 48 kg, 45 km/h).
        BikeDesign d = small("Cicala 50", "Montresca", "1999", "moped", "montresca-cicala-50");
        engine(d, EngineLayout::TwoStroke, 1, 49.0f, 2000.0f, 6500.0f, 7000.0f);
        d.mass = 48.0f;
        d.torqueCurve = {{2000, 1.8f}, {4000, 2.6f}, {5500, 2.7f}, {6500, 2.2f}, {7000, 1.5f}};
        d.cvtLow = 20.0f;
        d.cvtHigh = 12.0f;
        d.speedLimiter = 45.0f / 3.6f;
        d.abs = false;
        d.frameColour = {0.62f, 0.10f, 0.10f};
        c.push_back(d);
    }
    auto pedal = [&](const char* name, const char* year, const char* style, const char* pack, FrameStyle frame, float mass,
                     float watts, float wh) {
        BikeDesign d = ebike;
        d.name = name;
        d.maker = "Voltra";
        d.year = year;
        d.style = style;
        d.pack = pack;
        d.frame = frame;
        d.mass = mass;
        d.assistPower = watts;
        d.assistCutoff = 20.0f * 0.44704f; // (a class 2: 20 mph)
        d.batteryWh = wh;
        return d;
    };
    c.push_back(pedal("Tiffin", "2024", "delivery e-bike", "voltra-tiffin", FrameStyle::Hybrid, 32.0f, 750.0f, 720.0f));
    c.push_back(pedal("Magpie", "2024", "longtail e-bike", "voltra-magpie", FrameStyle::Hybrid, 38.0f, 750.0f, 1000.0f));
    c.push_back(pedal("Hamper", "2025", "box e-bike", "voltra-hamper", FrameStyle::CargoBox, 52.0f, 750.0f, 1000.0f));
    for (size_t k = first; k < c.size(); ++k)
        fromPack(c[k]);
}

void addMotorcyclesOne(std::vector<BikeDesign>& c)
{
    const size_t first = c.size();
    // Each studied from a real class (research/vehicles.md in the handoff names it); engine, gearbox, mass and brake
    // figures are that class's published ones (makers' sheets, motorcyclespecs.co.za, bikez.com, en.wikipedia.org).
    {
        // Merlo RC: the hand-built sport bike (class: 1,099 cc 90 degree L-twin, 118 kW at 9,750, 123 Nm at 8,000,
        // ~190 kg wet, 1,435 mm, 24.5 deg / 98 mm, 120/70 and 180/55-17, 320 mm discs, six speeds, 15/39 on chain).
        BikeDesign d = moto("Merlo RC", "Montresca", "2008", "sport bike", FrameStyle::Supersport, BikeKind::Motorbike, "montresca-merlo-rc");
        engine(d, EngineLayout::VTwin, 2, 1099.0f, 1300.0f, 10500.0f, 11000.0f);
        sport(d, {190.0f, 1.435f, 24.5f, 0.098f, 0.74f, 0.04f, 0.56f, 0.12f, 0.13f, 26.0f, 56.0f, 1150.0f, 280.0f, 1.3f, 0.45f});
        front(d, 17.0f, tyre(17.0f, 120.0f, 0.7f), 0.120f);
        rear(d, 17.0f, tyre(17.0f, 180.0f, 0.55f), 0.180f);
        d.torqueCurve = {{1300, 55.0f}, {3000, 80.0f}, {5000, 100.0f}, {7000, 116.0f}, {8000, 123.0f}, {9000, 121.0f},
                         {9750, 115.0f}, {10500, 103.0f}, {11000, 92.0f}};
        d.gearRatios = {37.0f / 15.0f, 30.0f / 17.0f, 27.0f / 20.0f, 24.0f / 22.0f, 23.0f / 24.0f, 22.0f / 25.0f};
        d.primaryRatio = 59.0f / 32.0f;
        d.finalRatio = 39.0f / 15.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 6500.0f;
        d.engineBraking = 26.0f;
        d.shiftTime = 0.08f;
        d.abs = true;
        d.pillion = false;
        d.frameColour = {0.92f, 0.92f, 0.9f};
        c.push_back(d);
    }
    {
        // Nottola 1200: the muscle cruiser (class: 1,198 cc 90 degree L-twin, 119 kW at 9,500, 127.5 Nm at 8,000,
        // 239 kg wet, 1,590 mm, 28 deg / 130 mm, 120/70 and 240/45-17, two 320 mm discs, six speeds, 15/43 on chain).
        BikeDesign d = moto("Nottola 1200", "Montresca", "2011", "muscle cruiser", FrameStyle::Naked, BikeKind::Motorbike,
                            "montresca-nottola-1200");
        engine(d, EngineLayout::VTwin, 2, 1198.0f, 1300.0f, 10000.0f, 10500.0f);
        sport(d, {239.0f, 1.590f, 28.0f, 0.130f, 0.70f, -0.02f, 0.53f, 0.12f, 0.12f, 32.0f, 41.0f, 1100.0f, 320.0f, 1.2f, 0.56f});
        front(d, 17.0f, tyre(17.0f, 120.0f, 0.7f), 0.120f);
        rear(d, 17.0f, tyre(17.0f, 240.0f, 0.45f), 0.240f);
        d.torqueCurve = {{1300, 60.0f}, {3000, 92.0f}, {5000, 110.0f}, {7000, 123.0f}, {8000, 127.5f}, {9000, 124.0f},
                         {9500, 120.0f}, {10200, 104.0f}, {10800, 88.0f}};
        d.gearRatios = {37.0f / 15.0f, 30.0f / 17.0f, 28.0f / 20.0f, 26.0f / 22.0f, 24.0f / 23.0f, 23.0f / 24.0f};
        d.primaryRatio = 1.84f;
        d.finalRatio = 43.0f / 15.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 6000.0f;
        d.engineBraking = 28.0f;
        d.shiftTime = 0.12f;
        d.abs = true;
        d.wheelieControl = true;
        d.speedLimiter = 270.0f / 3.6f;
        d.frameColour = {0.08f, 0.08f, 0.09f};
        c.push_back(d);
    }
    {
        // Perno 985: the hub-steered cafe racer (class: 999 cc 90 degree L-twin, 110 kW at 9,750, 112 Nm at 8,000,
        // ~175 kg wet, 1,395 mm, 17 deg / 94 mm through the hub, 120/75 and 190/50-17, two 320 mm discs).
        BikeDesign d = moto("Perno 985", "Montresca", "2011", "hub-steered cafe racer", FrameStyle::Supersport, BikeKind::Motorbike,
                            "montresca-perno-985");
        engine(d, EngineLayout::VTwin, 2, 999.0f, 1300.0f, 10500.0f, 11000.0f);
        // (a hub-steered front doesn't dive: the swingarm takes the braking, so it stops flat and hard)
        sport(d, {175.0f, 1.395f, 17.0f, 0.094f, 0.72f, 0.05f, 0.52f, 0.11f, 0.12f, 24.0f, 55.0f, 1150.0f, 260.0f, 1.3f, 0.45f});
        front(d, 17.0f, tyre(17.0f, 120.0f, 0.75f), 0.120f);
        rear(d, 17.0f, tyre(17.0f, 190.0f, 0.5f), 0.190f);
        d.torqueCurve = {{1300, 50.0f}, {3000, 72.0f}, {5000, 92.0f}, {7000, 106.0f}, {8000, 112.0f}, {9000, 110.0f},
                         {9750, 106.0f}, {10500, 94.0f}, {11000, 82.0f}};
        d.gearRatios = {37.0f / 15.0f, 30.0f / 17.0f, 27.0f / 20.0f, 24.0f / 22.0f, 23.0f / 24.0f, 22.0f / 25.0f};
        d.primaryRatio = 59.0f / 32.0f;
        d.finalRatio = 39.0f / 15.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 6500.0f;
        d.engineBraking = 24.0f;
        d.shiftTime = 0.08f;
        d.quickshifter = true;
        d.pillion = false;
        d.frameColour = {0.78f, 0.62f, 0.28f};
        c.push_back(d);
    }
    {
        // Sentiero 800: the scrambler (class: 803 cc air-cooled 90 degree L-twin, 55 kW at 8,250, 68 Nm at 5,750,
        // 186 kg wet, 1,445 mm, 24 deg / 112 mm, 110/80-18 and 180/55-17, one 330 mm disc, six speeds, 15/46).
        BikeDesign d = moto("Sentiero 800", "Montresca", "2015", "scrambler", FrameStyle::Naked, BikeKind::Motorbike,
                            "montresca-sentiero-800");
        engine(d, EngineLayout::VTwin, 2, 803.0f, 1200.0f, 9000.0f, 9500.0f);
        sport(d, {186.0f, 1.445f, 24.0f, 0.112f, 0.75f, 0.0f, 0.55f, 0.15f, 0.15f, 34.0f, 45.0f, 820.0f, 300.0f, 1.1f, 0.62f});
        front(d, 18.0f, tyre(18.0f, 110.0f, 0.8f), 0.110f);
        rear(d, 17.0f, tyre(17.0f, 180.0f, 0.55f), 0.180f);
        d.torqueCurve = {{1200, 40.0f}, {2500, 55.0f}, {4000, 63.0f}, {5750, 68.0f}, {7000, 66.0f}, {8250, 63.0f},
                         {9000, 55.0f}, {9500, 46.0f}};
        d.gearRatios = {32.0f / 13.0f, 30.0f / 18.0f, 28.0f / 21.0f, 26.0f / 23.0f, 22.0f / 22.0f, 24.0f / 26.0f};
        d.primaryRatio = 1.85f;
        d.finalRatio = 46.0f / 15.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 4500.0f;
        d.engineBraking = 20.0f;
        d.shiftTime = 0.18f;
        d.abs = true;
        d.frameColour = {0.95f, 0.72f, 0.06f};
        c.push_back(d);
    }
    {
        // Rondine Postino 125: the delivery scooter (class: 124 cc air-cooled four-stroke single, 7.6 kW at 7,750,
        // 10 Nm at 6,000, 114 kg, 1,345 mm, 80/90-15 and 100/80-14, a CVT and a centrifugal clutch, ~95 km/h).
        BikeDesign d = moto("Rondine Postino 125", "Montresca", "2011", "delivery scooter", FrameStyle::StepThrough, BikeKind::Moped,
                            "montresca-rondine-postino-125");
        engine(d, EngineLayout::Single, 1, 124.0f, 1600.0f, 8500.0f, 9200.0f);
        sport(d, {114.0f, 1.345f, 26.0f, 0.080f, 0.74f, -0.14f, 0.40f, 0.08f, 0.08f, 38.0f, 40.0f, 240.0f, 160.0f, 0.95f, 0.70f});
        front(d, 15.0f, tyre(15.0f, 80.0f, 0.9f), 0.080f);
        rear(d, 14.0f, tyre(14.0f, 100.0f, 0.8f), 0.100f);
        d.torqueCurve = {{1600, 5.8f}, {2500, 7.4f}, {3500, 8.7f}, {5000, 9.7f}, {6000, 10.0f}, {7000, 9.7f}, {7750, 9.4f}, {8700, 7.2f},
                         {9200, 5.8f}};
        d.cvt = true;
        d.clutchInRpm = 3200.0f;
        d.cvtRpm = 7600.0f;
        d.cvtLow = 22.0f;
        d.cvtHigh = 7.2f;
        d.gearRatios = {1.0f};
        d.primaryRatio = 1.0f;
        d.finalRatio = 1.0f;
        d.driveEfficiency = 0.8f;
        d.engineBraking = 2.0f;
        d.topBox = true; // the delivery box
        d.stand = 1;
        d.saddle = {0.0f, 0.87f, -0.18f}; // (790 mm bench)
        d.grips = {0.0f, 1.04f, 0.24f};
        d.barWidth = 0.66f;
        d.pegs = {0.12f, 0.22f, 0.05f};
        d.pillion = false;
        d.frameColour = {0.86f, 0.12f, 0.10f};
        c.push_back(d);
    }
    // -- Kazehara --
    {
        // Arashi 1000R (2009), the first version: the superbike (class: 999 cc inline four, 131 kW at 12,000, 112 Nm at
        // 8,500, 199 kg wet, 1,407 mm, 23.3 deg / 96.2 mm, 120/70 and 190/50-17, 320/220 mm, six speeds, 16/42).
        BikeDesign d = moto("Arashi 1000R (2009)", "Kazehara", "2009", "superbike", FrameStyle::Supersport, BikeKind::Motorbike,
                            "kazehara-arashi-1000r-2009");
        engine(d, EngineLayout::InlineFour, 4, 999.0f, 1300.0f, 13000.0f, 13400.0f);
        sport(d, {199.0f, 1.407f, 23.3f, 0.096f, 0.73f, 0.04f, 0.56f, 0.12f, 0.135f, 27.0f, 56.0f, 1150.0f, 260.0f, 1.3f, 0.36f});
        front(d, 17.0f, tyre(17.0f, 120.0f, 0.7f), 0.120f);
        rear(d, 17.0f, tyre(17.0f, 190.0f, 0.5f), 0.190f);
        d.torqueCurve = {{1300, 42.0f}, {3000, 64.0f}, {5000, 82.0f}, {7000, 100.0f}, {8500, 112.0f}, {10000, 110.0f},
                         {11000, 108.0f}, {12000, 104.0f}, {13000, 92.0f}, {13500, 78.0f}};
        d.gearRatios = {2.286f, 1.778f, 1.500f, 1.333f, 1.214f, 1.138f};
        d.primaryRatio = 1.717f;
        d.finalRatio = 42.0f / 16.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 8000.0f;
        d.engineBraking = 20.0f;
        d.shiftTime = 0.12f;
        d.speedLimiter = 299.0f / 3.6f;
        d.frameColour = {0.80f, 0.06f, 0.06f};
        c.push_back(d);
    }
    {
        // Arashi 1000N: the neo-cafe naked (class: 998 cc inline four, 107 kW at 10,500, 104 Nm at 8,250, 212 kg wet,
        // 1,455 mm, 24.7 deg / 96.1 mm, 120/70 and 190/55-17, 310/256 mm, six speeds, 15/44 on 525 chain).
        BikeDesign d = moto("Arashi 1000N", "Kazehara", "2019", "neo cafe naked", FrameStyle::Naked, BikeKind::Motorbike,
                            "kazehara-arashi-1000n");
        engine(d, EngineLayout::InlineFour, 4, 998.0f, 1300.0f, 11500.0f, 12000.0f);
        sport(d, {212.0f, 1.455f, 24.7f, 0.096f, 0.73f, 0.02f, 0.56f, 0.12f, 0.13f, 30.0f, 52.0f, 1000.0f, 280.0f, 1.25f, 0.54f});
        front(d, 17.0f, tyre(17.0f, 120.0f, 0.7f), 0.120f);
        rear(d, 17.0f, tyre(17.0f, 190.0f, 0.55f), 0.190f);
        d.torqueCurve = {{1300, 45.0f}, {3000, 70.0f}, {5000, 86.0f}, {7000, 98.0f}, {8250, 104.0f}, {9500, 102.0f},
                         {10500, 97.0f}, {11500, 86.0f}, {12000, 76.0f}};
        d.gearRatios = {2.286f, 1.778f, 1.500f, 1.333f, 1.214f, 1.138f};
        d.primaryRatio = 1.717f;
        d.finalRatio = 44.0f / 15.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 6500.0f;
        d.engineBraking = 20.0f;
        d.shiftTime = 0.07f;
        d.quickshifter = true;
        d.abs = true;
        d.wheelieControl = true;
        d.frameColour = {0.16f, 0.17f, 0.18f};
        c.push_back(d);
    }
    {
        // Arashi 600: the affordable naked four (class: 599 cc inline four, 70 kW at 12,000, 63 Nm at 10,500, 199 kg
        // wet, 1,420 mm, 25.5 deg / 96 mm, 130/70-16 and 180/55-17, two 296 mm discs, six speeds, 15/43 on chain).
        BikeDesign d = moto("Arashi 600", "Kazehara", "1998", "naked four", FrameStyle::Naked, BikeKind::Motorbike, "kazehara-arashi-600");
        engine(d, EngineLayout::InlineFour, 4, 599.0f, 1300.0f, 12800.0f, 13300.0f);
        sport(d, {199.0f, 1.420f, 25.5f, 0.096f, 0.74f, 0.0f, 0.55f, 0.12f, 0.13f, 32.0f, 50.0f, 760.0f, 250.0f, 1.1f, 0.58f});
        front(d, 16.0f, tyre(16.0f, 130.0f, 0.7f), 0.130f);
        rear(d, 17.0f, tyre(17.0f, 180.0f, 0.55f), 0.180f);
        d.torqueCurve = {{1300, 22.0f}, {3000, 36.0f}, {5000, 46.0f}, {7000, 53.0f}, {9000, 58.0f}, {10500, 63.0f},
                         {12000, 58.0f}, {12800, 52.0f}, {13300, 45.0f}};
        d.gearRatios = {2.750f, 1.938f, 1.556f, 1.348f, 1.208f, 1.095f};
        d.primaryRatio = 1.822f;
        d.finalRatio = 43.0f / 15.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 7500.0f;
        d.engineBraking = 14.0f;
        d.shiftTime = 0.2f;
        d.frameColour = {0.12f, 0.30f, 0.70f};
        c.push_back(d);
    }
    // -- Minato --
    {
        // Sabaku 650: the big-single dual-sport (class: 644 cc air-cooled four-valve single, 28 kW at 6,000, 52 Nm at
        // 5,000, 160 kg wet, 1,455 mm, 27 deg / 102 mm, 3.00-21 and 4.60-18 knobblies, 295 mm of fork travel, five
        // speeds, 15/45 on chain).
        BikeDesign d = moto("Sabaku 650", "Minato", "1993", "dual-sport", FrameStyle::Enduro, BikeKind::DirtBike, "minato-sabaku-650");
        engine(d, EngineLayout::Single, 1, 644.0f, 1300.0f, 6800.0f, 7200.0f);
        sport(d, {160.0f, 1.455f, 27.0f, 0.102f, 0.82f, 0.0f, 0.60f, 0.295f, 0.28f, 42.0f, 46.0f, 520.0f, 260.0f, 0.95f, 0.66f});
        front(d, 21.0f, inchTyre(21.0f, 3.0f), 0.076f);
        rear(d, 18.0f, inchTyre(18.0f, 4.6f), 0.117f);
        d.knobbly = true;
        d.torqueCurve = {{1300, 30.0f}, {2500, 42.0f}, {3500, 48.0f}, {5000, 52.0f}, {6000, 47.0f}, {6800, 38.0f}, {7200, 30.0f}};
        d.gearRatios = {2.500f, 1.722f, 1.272f, 1.000f, 0.818f};
        d.primaryRatio = 2.379f;
        d.finalRatio = 45.0f / 15.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 3200.0f;
        d.engineBraking = 16.0f;
        d.shiftTime = 0.25f;
        d.frameColour = {0.90f, 0.90f, 0.88f};
        c.push_back(d);
    }
    // -- Ironwake --
    {
        // Halfmile 1200: the street tracker (class: 1,202 cc air-cooled 45 degree pushrod V-twin, 67 kW at 7,000, 100 Nm
        // at 3,700, 260 kg wet, 1,519 mm, 29.3 deg / 130 mm, 120/70-18 and 180/55-17, five speeds, belt drive).
        BikeDesign d = moto("Halfmile 1200", "Ironwake", "2009", "street tracker", FrameStyle::Naked, BikeKind::Motorbike,
                            "ironwake-halfmile-1200");
        engine(d, EngineLayout::VTwin, 2, 1202.0f, 1000.0f, 7300.0f, 7600.0f);
        sport(d, {260.0f, 1.519f, 29.3f, 0.130f, 0.74f, 0.0f, 0.55f, 0.11f, 0.10f, 32.0f, 44.0f, 860.0f, 330.0f, 1.1f, 0.62f});
        front(d, 18.0f, tyre(18.0f, 120.0f, 0.7f), 0.120f);
        rear(d, 17.0f, tyre(17.0f, 180.0f, 0.55f), 0.180f);
        d.torqueCurve = {{1000, 70.0f}, {2000, 88.0f}, {3000, 97.0f}, {3700, 100.0f}, {5000, 98.0f}, {6000, 92.0f},
                         {7000, 82.0f}, {7600, 70.0f}};
        d.gearRatios = {2.69f, 1.86f, 1.42f, 1.15f, 1.0f};
        d.primaryRatio = 57.0f / 34.0f;
        d.finalRatio = 68.0f / 30.0f;
        d.driveEfficiency = 0.93f;
        d.beltDrive = true;
        d.launchRpm = 2800.0f;
        d.engineBraking = 30.0f;
        d.shiftTime = 0.28f;
        d.frameColour = {0.90f, 0.42f, 0.06f};
        c.push_back(d);
    }
    {
        // Drifter II: the big-twin bobber (class: 1,746 cc 45 degree pushrod V-twin, 64 kW at 5,020, 145 Nm at 3,000,
        // 304 kg wet, 1,630 mm, 30 deg / 147 mm, 130/90 and 150/80-16 on wire wheels, six speeds, belt drive).
        BikeDesign d = moto("Drifter II", "Ironwake", "2018", "bobber", FrameStyle::Cruiser, BikeKind::Motorbike, "ironwake-drifter-ii");
        engine(d, EngineLayout::VTwin, 2, 1746.0f, 900.0f, 5500.0f, 5800.0f);
        sport(d, {304.0f, 1.630f, 30.0f, 0.147f, 0.68f, -0.06f, 0.50f, 0.13f, 0.086f, 36.0f, 31.0f, 760.0f, 380.0f, 1.0f, 0.72f});
        front(d, 16.0f, tyre(16.0f, 130.0f, 0.9f), 0.130f);
        rear(d, 16.0f, tyre(16.0f, 150.0f, 0.8f), 0.150f);
        d.torqueCurve = {{900, 110.0f}, {1500, 128.0f}, {2200, 140.0f}, {3000, 145.0f}, {4000, 138.0f}, {5020, 122.0f},
                         {5500, 108.0f}, {5800, 96.0f}};
        d.gearRatios = {3.34f, 2.31f, 1.72f, 1.39f, 1.18f, 1.0f};
        d.primaryRatio = 34.0f / 22.0f;
        d.finalRatio = 68.0f / 32.0f;
        d.driveEfficiency = 0.93f;
        d.beltDrive = true;
        d.launchRpm = 1800.0f;
        d.engineBraking = 36.0f;
        d.shiftTime = 0.3f;
        d.abs = true;
        d.pillion = false;
        d.frameColour = {0.06f, 0.06f, 0.07f};
        c.push_back(d);
    }
    {
        // Stub 1200: the peanut-tank bobber (class: 1,202 cc air-cooled 45 degree pushrod V-twin, 49 kW at 6,000,
        // 96 Nm at 3,500, 252 kg wet, 1,519 mm, 30 deg / 135 mm, 130/90 and 150/80-16, five speeds, belt drive).
        BikeDesign d = moto("Stub 1200", "Ironwake", "2015", "bobber", FrameStyle::Cruiser, BikeKind::Motorbike, "ironwake-stub-1200");
        engine(d, EngineLayout::VTwin, 2, 1202.0f, 1000.0f, 6000.0f, 6300.0f);
        sport(d, {252.0f, 1.519f, 30.0f, 0.135f, 0.68f, -0.04f, 0.50f, 0.092f, 0.041f, 36.0f, 28.0f, 620.0f, 330.0f, 1.0f, 0.68f});
        front(d, 16.0f, tyre(16.0f, 130.0f, 0.9f), 0.130f);
        rear(d, 16.0f, tyre(16.0f, 150.0f, 0.8f), 0.150f);
        d.torqueCurve = {{1000, 66.0f}, {2000, 86.0f}, {3000, 94.0f}, {3500, 96.0f}, {4500, 92.0f}, {5500, 84.0f},
                         {6000, 78.0f}, {6300, 70.0f}};
        d.gearRatios = {2.69f, 1.86f, 1.42f, 1.15f, 1.0f};
        d.primaryRatio = 57.0f / 34.0f;
        d.finalRatio = 68.0f / 29.0f;
        d.driveEfficiency = 0.93f;
        d.beltDrive = true;
        d.launchRpm = 2400.0f;
        d.engineBraking = 28.0f;
        d.shiftTime = 0.3f;
        d.pillion = false;
        d.frameColour = {0.55f, 0.08f, 0.06f};
        c.push_back(d);
    }
    {
        // Girder 132: the machined-metal chopper (class: 2,163 cc 56 degree V-twin, 98 kW at 5,000, 203 Nm at 3,000,
        // ~255 kg wet, 1,588 mm, 23.5 deg / 97 mm, 120/70 and 190/55-17, five speeds, chain).
        BikeDesign d = moto("Girder 132", "Ironwake", "2014", "chopper", FrameStyle::Cruiser, BikeKind::Motorbike, "ironwake-girder-132");
        engine(d, EngineLayout::VTwin, 2, 2163.0f, 900.0f, 5800.0f, 6100.0f);
        sport(d, {255.0f, 1.588f, 23.5f, 0.097f, 0.70f, -0.02f, 0.52f, 0.10f, 0.09f, 32.0f, 38.0f, 1000.0f, 360.0f, 1.15f, 0.62f});
        front(d, 17.0f, tyre(17.0f, 120.0f, 0.7f), 0.120f);
        rear(d, 17.0f, tyre(17.0f, 190.0f, 0.55f), 0.190f);
        d.torqueCurve = {{900, 140.0f}, {1500, 172.0f}, {2200, 194.0f}, {3000, 203.0f}, {4000, 196.0f}, {5000, 187.0f},
                         {5600, 165.0f}, {6100, 140.0f}};
        d.gearRatios = {2.44f, 1.66f, 1.27f, 1.07f, 0.93f};
        d.primaryRatio = 1.5f;
        d.finalRatio = 48.0f / 21.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 2200.0f;
        d.engineBraking = 44.0f;
        d.shiftTime = 0.25f;
        d.pillion = false;
        d.frameColour = {0.32f, 0.31f, 0.30f};
        c.push_back(d);
    }
    {
        // Stillwater E: the electric street bike (class: 78 kW, 116 Nm, 15.5 kWh, 249 kg, 1,491 mm, 24.5 deg / 108 mm,
        // 120/70 and 180/55-17, two 300 mm discs, one belt ratio, 0-100 in 3.0 s, 177 km/h limited, regen).
        BikeDesign d = moto("Stillwater E", "Ironwake", "2020", "electric street bike", FrameStyle::ElectricNaked, BikeKind::Motorbike,
                            "ironwake-stillwater-e");
        engine(d, EngineLayout::Electric, 0, 0.0f, 0.0f, 14500.0f, 15000.0f);
        sport(d, {249.0f, 1.491f, 24.5f, 0.108f, 0.72f, 0.0f, 0.54f, 0.115f, 0.115f, 31.0f, 46.0f, 900.0f, 300.0f, 1.15f, 0.56f});
        front(d, 17.0f, tyre(17.0f, 120.0f, 0.7f), 0.120f);
        rear(d, 17.0f, tyre(17.0f, 180.0f, 0.55f), 0.180f);
        d.torqueCurve = {{0, 116.0f}, {6400, 116.0f}, {8000, 93.0f}, {10000, 74.5f}, {12000, 62.0f}, {14500, 51.4f}, {15000, 30.0f}};
        d.gearRatios = {1.0f};
        d.primaryRatio = 1.0f;
        d.finalRatio = 9.2f; // the bevel then the belt
        d.driveEfficiency = 0.9f;
        d.engineBraking = 30.0f; // regen
        d.abs = true;
        d.wheelieControl = true;
        d.beltDrive = true;
        d.batteryWh = 15500.0f;
        d.speedLimiter = 177.0f / 3.6f;
        d.frameColour = {0.06f, 0.06f, 0.07f};
        c.push_back(d);
    }
    {
        // Barnacle: the rat bike, an old 1,200 cc 45 degree V-twin kept alive fifty years (class: 49 kW at 5,200,
        // 90 Nm at 3,600, ~300 kg with its junk, 1,540 mm, 30 deg / 135 mm, 130/90 and 150/80-16, four speeds, chain,
        // a hand shift, drum at the back).
        BikeDesign d = moto("Barnacle", "Ironwake", "1972", "rat bike", FrameStyle::Cruiser, BikeKind::Motorbike, "ironwake-barnacle");
        engine(d, EngineLayout::VTwin, 2, 1207.0f, 800.0f, 5400.0f, 5700.0f);
        sport(d, {300.0f, 1.540f, 30.0f, 0.135f, 0.70f, -0.05f, 0.52f, 0.12f, 0.08f, 36.0f, 30.0f, 460.0f, 260.0f, 0.95f, 0.80f});
        front(d, 16.0f, tyre(16.0f, 130.0f, 0.9f), 0.130f);
        rear(d, 16.0f, tyre(16.0f, 150.0f, 0.8f), 0.150f);
        d.torqueCurve = {{800, 58.0f}, {1500, 74.0f}, {2500, 86.0f}, {3600, 90.0f}, {4500, 84.0f}, {5200, 74.0f}, {5700, 60.0f}};
        d.gearRatios = {3.0f, 2.0f, 1.35f, 1.0f};
        d.primaryRatio = 1.57f;
        d.finalRatio = 2.3f;
        d.driveEfficiency = 0.9f;
        d.launchRpm = 2000.0f;
        d.engineBraking = 30.0f;
        d.shiftTime = 0.6f; // the hand shift by the tank
        d.frameColour = {0.08f, 0.08f, 0.07f};
        c.push_back(d);
    }
    {
        // Longbow: the hand-built power cruiser (class: 2,032 cc 45 degree V-twin, 91 kW at 5,500, 165 Nm at 3,000,
        // ~265 kg wet, 1,661 mm, 25.2 deg / 102 mm, 120/70 and 240/45-17 on carbon wheels, six speeds, chain).
        BikeDesign d = moto("Longbow", "Ironwake", "2023", "power cruiser", FrameStyle::Cruiser, BikeKind::Motorbike, "ironwake-longbow");
        engine(d, EngineLayout::VTwin, 2, 2032.0f, 900.0f, 6000.0f, 6300.0f);
        sport(d, {265.0f, 1.661f, 25.2f, 0.102f, 0.70f, -0.03f, 0.51f, 0.12f, 0.10f, 33.0f, 38.0f, 1050.0f, 360.0f, 1.2f, 0.62f});
        front(d, 17.0f, tyre(17.0f, 120.0f, 0.7f), 0.120f);
        rear(d, 17.0f, tyre(17.0f, 240.0f, 0.45f), 0.240f);
        d.torqueCurve = {{900, 112.0f}, {1500, 138.0f}, {2200, 158.0f}, {3000, 165.0f}, {4000, 162.0f}, {5000, 150.0f},
                         {5500, 141.0f}, {6000, 125.0f}, {6300, 110.0f}};
        d.gearRatios = {3.34f, 2.31f, 1.72f, 1.39f, 1.18f, 1.0f};
        d.primaryRatio = 34.0f / 22.0f;
        d.finalRatio = 2.2f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 2300.0f;
        d.engineBraking = 40.0f;
        d.shiftTime = 0.2f;
        d.abs = true;
        d.pillion = false;
        d.frameColour = {0.10f, 0.10f, 0.11f};
        c.push_back(d);
    }
    // -- Voltra, Orlo --
    {
        // Kiir: the electric superbike (class: 107 kW, 200 Nm, 21.5 kWh, 258 kg, 1,465 mm, 24.5 deg / 99 mm, 120/70 and
        // 180/55-17, 330/240 mm, one ratio, 0-100 in 2.6 s, 240 km/h limited, regen).
        BikeDesign d = moto("Kiir", "Voltra", "2019", "electric superbike", FrameStyle::ElectricNaked, BikeKind::Motorbike, "voltra-kiir");
        engine(d, EngineLayout::Electric, 0, 0.0f, 0.0f, 10500.0f, 10800.0f);
        sport(d, {258.0f, 1.465f, 24.5f, 0.099f, 0.72f, 0.03f, 0.55f, 0.12f, 0.13f, 27.0f, 54.0f, 1150.0f, 300.0f, 1.3f, 0.40f});
        front(d, 17.0f, tyre(17.0f, 120.0f, 0.7f), 0.120f);
        rear(d, 17.0f, tyre(17.0f, 180.0f, 0.55f), 0.180f);
        d.torqueCurve = {{0, 200.0f}, {5100, 200.0f}, {6500, 157.0f}, {8000, 128.0f}, {9500, 107.5f}, {10500, 97.0f}, {10800, 60.0f}};
        d.gearRatios = {1.0f};
        d.primaryRatio = 1.0f;
        d.finalRatio = 5.1f;
        d.driveEfficiency = 0.92f;
        d.engineBraking = 38.0f; // regen
        d.abs = true;
        d.wheelieControl = true;
        d.batteryWh = 21500.0f;
        d.speedLimiter = 240.0f / 3.6f;
        d.frameColour = {0.92f, 0.92f, 0.94f};
        c.push_back(d);
    }
    {
        // Tiger Beetle: the turbine superbike (class: a 239 kW turboshaft, ~576 Nm at the output shaft low down, 230 kg
        // fuelled, 1,727 mm, 27 deg / 100 mm, 120/70 and 240/40-17, about 340 km/h). Its free power turbine needs no
        // clutch and pulls from a standstill, so it rides on the direct-drive path (one ratio); its "battery" is the
        // 34 litre tank's worth of shaft energy. Until a recorded turbine is cut, it sounds as the electric motors do.
        BikeDesign d = moto("Tiger Beetle", "Orlo", "2000", "turbine superbike", FrameStyle::Supersport, BikeKind::Motorbike,
                            "orlo-tiger-beetle");
        engine(d, EngineLayout::Electric, 0, 0.0f, 0.0f, 6400.0f, 6700.0f);
        sport(d, {230.0f, 1.727f, 27.0f, 0.100f, 0.74f, 0.0f, 0.56f, 0.12f, 0.12f, 26.0f, 50.0f, 1150.0f, 300.0f, 1.25f, 0.42f});
        front(d, 17.0f, tyre(17.0f, 120.0f, 0.7f), 0.120f);
        rear(d, 17.0f, tyre(17.0f, 240.0f, 0.4f), 0.240f);
        d.torqueCurve = {{0, 520.0f}, {1000, 560.0f}, {2000, 576.0f}, {3000, 540.0f}, {4000, 480.0f}, {5000, 430.0f},
                         {6000, 380.0f}, {6400, 356.0f}, {6700, 200.0f}};
        d.gearRatios = {1.0f};
        d.primaryRatio = 1.0f;
        d.finalRatio = 2.4f;
        d.driveEfficiency = 0.9f;
        d.engineBraking = 6.0f; // a free turbine barely holds it back
        d.wheelieControl = true;
        d.batteryWh = 85000.0f;
        d.pillion = false;
        d.frameColour = {0.82f, 0.56f, 0.10f};
        c.push_back(d);
    }
    for (size_t k = first; k < c.size(); ++k)
        fromPack(c[k]);
}

} // namespace sandbox::bikes
