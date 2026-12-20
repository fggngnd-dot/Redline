#include "fuel/Tanks.h"

#include "CarModels.h"
#include "Random.h"

#include <redline/physics/Vehicle.h>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <ostream>
#include <sstream>

namespace sandbox::fuel {

namespace {

constexpr float kPetrolKgPerL = 0.745f;
constexpr float kDieselKgPerL = 0.832f;

// FNV-1a: the same on every compiler (std::hash isn't), so a model's filler is on the same side everywhere.
uint32_t fnv(const std::string& s)
{
    uint32_t h = 2166136261u;
    for (unsigned char c : s)
        h = (h ^ c) * 16777619u;
    return h;
}

bool isWorkTruck(const CarDesign& d) { return d.length > 6.0f || d.livery == Livery::FireEngine || d.livery == Livery::Garbage; }

} // namespace

const char* gradeName(Grade g)
{
    switch (g) {
    case Grade::Regular: return "Regular";
    case Grade::Midgrade: return "Plus";
    case Grade::Premium: return "Premium";
    case Grade::Diesel: return "Diesel";
    default: return "";
    }
}

const char* gradeOctane(Grade g)
{
    switch (g) {
    case Grade::Regular: return "87";
    case Grade::Midgrade: return "89";
    case Grade::Premium: return "93";
    case Grade::Diesel: return "DSL";
    default: return "";
    }
}

TankSpec tankSpecFor(const CarDesign& d)
{
    TankSpec s;
    s.electric = d.sound == EngineSound::Electric;
    // Size from the body: real tanks scale with the car (and work trucks carry a lot).
    if (isWorkTruck(d)) {
        s.diesel = true;
        s.capacity = std::clamp(15.0f * d.length, 50.0f, 100.0f); // a bus or a packer: 50-100 gal saddle tanks
    } else {
        switch (d.style) {
        case BodyStyle::Hatchback: s.capacity = 12.4f; break;
        case BodyStyle::Sedan: s.capacity = d.length > 4.9f ? 16.0f : 14.5f; break;
        case BodyStyle::Coupe: s.capacity = 16.9f; break;
        case BodyStyle::Muscle: s.capacity = 16.0f; break;
        case BodyStyle::SUV: s.capacity = d.length > 5.0f ? 24.0f : 18.5f; break;
        case BodyStyle::Pickup: s.capacity = d.length > 5.7f ? 36.0f : 26.0f; break;
        }
        // Heavy-duty pickups (long, eight cylinders, a bed) come with the diesel.
        s.diesel = d.style == BodyStyle::Pickup && d.length > 6.0f;
    }
    // Premium for the cars that ask for it: flat-sixes, the sportier V8s, small turbo sports cars.
    const bool sporty = d.sound == EngineSound::Flat6 || d.style == BodyStyle::Coupe ||
                        (d.sound == EngineSound::V8 && (d.style == BodyStyle::Muscle || d.twoDoors));
    s.wants = s.diesel ? Grade::Diesel : sporty ? Grade::Premium : Grade::Regular;
    // Idle flow with displacement: ~0.25 gal/h for a four, ~0.4 for a six, ~0.55 for a V8, more for big diesels.
    s.idleGph = s.diesel && isWorkTruck(d) ? 0.8f : 0.17f + 0.048f * float(std::max(d.cylinders, 3));
    s.bsfcBest = s.diesel ? 210.0f : 245.0f;
    // The filler: just behind the rear wheel arch, on the body side, at about belt height less a hand.
    const float halfLen = 0.5f * d.length;
    const float rearAxle = halfLen - d.frontOverhang - d.wheelbase;
    s.fillerZ = d.style == BodyStyle::Pickup ? rearAxle + 0.62f : rearAxle - 0.32f; // pickups: ahead of the rear wheel
    s.fillerY = std::max(0.55f, d.beltRear - 0.18f);
    s.fillerX = 0.5f * d.width + 0.02f;
    // Which side: makers differ (about half each way), but a model is always the same.
    s.fillerSide = (fnv(d.make + d.model) & 1u) ? 1 : -1;
    if (isWorkTruck(d))
        s.fillerSide = -1; // trucks: the saddle tank on the driver's side... of a left-hand-drive cab (car frame -X is right)
    return s;
}

Tank& FuelTanks::tank(uint32_t carId, const CarDesign& design)
{
    auto it = m_tanks.find(carId);
    if (it != m_tanks.end())
        return it->second;
    Tank t;
    const TankSpec spec = tankSpecFor(design);
    t.capacity = spec.electric ? 0.0f : spec.capacity;
    Random r(hashOf(0xF0E1ull, carId));
    t.gallons = t.capacity * (0.2f + 0.7f * r.unit());
    t.lastGrade = spec.wants;
    return m_tanks.emplace(carId, t).first->second;
}

Tank* FuelTanks::find(uint32_t carId)
{
    auto it = m_tanks.find(carId);
    return it == m_tanks.end() ? nullptr : &it->second;
}

const Tank* FuelTanks::find(uint32_t carId) const
{
    auto it = m_tanks.find(carId);
    return it == m_tanks.end() ? nullptr : &it->second;
}

float FuelTanks::burn(uint32_t carId, const CarDesign& design, const redline::physics::VehicleSettings& physics,
                      const redline::physics::VehicleState& state, float dt)
{
    const TankSpec spec = tankSpecFor(design);
    if (spec.electric || dt <= 0.0f)
        return 0.0f;
    Tank& t = tank(carId, design);
    if (t.gallons <= 0.0f) {
        t.gallons = 0.0f;
        t.dryFor += dt;
        return 0.0f;
    }
    // Power at the wheels: what it takes to move this car the way it's moving
    // (speeding it up, pushing the air aside, rolling its tyres, climbing),
    // from the car's own mass, drag and frontal area, as a real car's would.
    // (The game's gearbox revs high, so the throttle alone overstates the load.)
    const float v = state.forwardSpeed;
    const float dv = t.speedSeen ? v - t.lastSpeed : 0.0f;
    t.lastSpeed = v;
    t.speedSeen = true;
    t.accel += (dv / dt - t.accel) * std::min(1.0f, dt / 0.25f); // (smoothed: wheel hop isn't work)
    const float m = physics.mass;
    const float crr = design.length > 6.0f ? 0.008f : (design.style == BodyStyle::Pickup || design.style == BodyStyle::SUV) ? 0.012f : 0.010f;
    const float speed = std::abs(v);
    const float force = m * t.accel * (v < 0.0f ? -1.0f : 1.0f) + 0.5f * 1.2f * physics.dragCoefficient * physics.frontalArea * speed * speed +
                        crr * m * 9.81f;
    // Climbing: the work of lifting it (from how fast it's rising, not the body's pitch: cars squat).
    const float climbW = m * 9.81f * state.velocity.y;
    const float rpm = std::max(state.rpm, physics.idleRpm);
    const float maxKW = physics.engineTorque * physics.redlineRpm * 6.2831853f / 60.0f * 0.75f / 1000.0f;
    const float throttle = std::clamp(state.throttle, 0.0f, 1.0f);
    float kW = speed > 0.3f ? std::max(0.0f, force * speed + climbW) / 0.85f / 1000.0f : 0.0f; // 85 % through the drivetrain
    // Wheels spinning or the engine revved against the brakes: the throttle's own ask.
    kW = std::clamp(std::max(kW, throttle * throttle * maxKW * 0.6f), 0.0f, maxKW);
    if (throttle < 0.02f)
        kW = 0.0f; // off the gas: no work (and coasting in gear the injectors cut off)
    const float load = maxKW > 0.0f ? kW / maxKW : 0.0f;
    // Brake-specific consumption: best near full load, worse light (throttle losses).
    const float bsfc = spec.bsfcBest * (1.0f + 0.6f * (1.0f - load) * (1.0f - load));
    const float density = spec.diesel ? kDieselKgPerL : kPetrolKgPerL;
    const float workLps = kW * bsfc / 3600.0f / 1000.0f / density; // litres per second
    // The least it ever burns: idling against its own friction (a little more with revs);
    // coasting in gear above walking pace the fuel cut-off leaves only a trickle.
    float idleLps = spec.idleGph * kLitresPerGallon / 3600.0f * std::pow(rpm / std::max(physics.idleRpm, 500.0f), 0.25f);
    if (throttle < 0.02f && speed > 3.0f && state.gear > 0)
        idleLps *= 0.15f;
    const float gal = std::max(workLps, idleLps) * dt * burnScale / kLitresPerGallon;
    t.gallons = std::max(0.0f, t.gallons - gal);
    // The wrong fuel burns in proportion.
    if (t.wrongFuel > 0.0f && t.gallons + gal > 0.0f)
        t.wrongFuel = std::max(0.0f, t.wrongFuel - gal * t.wrongFuel / (t.gallons + gal));
    const float wrongShare = t.gallons > 0.01f ? t.wrongFuel / t.gallons : 0.0f;
    // A diesel on more than ~10 % petrol: knocking that gets worse as it runs.
    if (spec.diesel && wrongShare > 0.1f)
        t.knock = std::min(1.0f, t.knock + dt * (0.02f + 0.1f * wrongShare));
    else
        t.knock = std::max(0.0f, t.knock - dt * 0.05f);
    if (t.gallons <= 0.0f)
        t.dryFor = dt;
    return gal;
}

float FuelTanks::throttleFactor(uint32_t carId, float time) const
{
    const Tank* t = find(carId);
    if (!t || t->capacity <= 0.0f)
        return 1.0f;
    if (dead(carId))
        return 0.0f;
    float f = 1.0f;
    // Nearly dry: the pickup sucks air now and then (more often the emptier it gets).
    const float frac = t->fraction();
    if (frac < 0.02f) {
        const float how = 1.0f - frac / 0.02f; // 0 .. 1
        const float wobble = std::sin(time * 7.3f) * std::sin(time * 2.9f + 1.0f) * std::sin(time * 0.61f + 2.0f);
        if (wobble > 0.55f - 0.6f * how)
            f = 0.15f;
    }
    // Choking on the wrong fuel: misfires that come and go.
    if (t->knock > 0.0f) {
        const float m = std::sin(time * 11.0f + 0.4f) * std::sin(time * 3.7f);
        if (m > 0.8f - t->knock)
            f = std::min(f, 0.35f);
        f *= 1.0f - 0.4f * t->knock;
    }
    return f;
}

bool FuelTanks::dead(uint32_t carId) const
{
    const Tank* t = find(carId);
    if (!t || t->capacity <= 0.0f)
        return false;
    return t->gallons <= 0.0f || t->knock >= 1.0f;
}

float FuelTanks::add(uint32_t carId, const CarDesign& design, Grade grade, float gallons)
{
    const TankSpec spec = tankSpecFor(design);
    if (spec.electric)
        return 0.0f;
    Tank& t = tank(carId, design);
    const float fits = std::clamp(t.capacity - t.gallons, 0.0f, std::max(gallons, 0.0f));
    t.gallons += fits;
    const bool wrong = spec.diesel != (grade == Grade::Diesel);
    if (wrong)
        t.wrongFuel += fits;
    t.lastGrade = grade;
    if (t.gallons > 0.0f)
        t.dryFor = 0.0f;
    return fits;
}

void FuelTanks::save(std::ostream& out, uint32_t carId) const
{
    if (const Tank* t = find(carId))
        out << "fuel_tank " << carId << ' ' << t->gallons << ' ' << t->wrongFuel << ' ' << int(t->lastGrade) << ' '
            << t->capacity << '\n';
}

bool FuelTanks::loadLine(const std::string& line)
{
    if (line.rfind("fuel_tank ", 0) != 0)
        return false;
    std::istringstream in(line.substr(10));
    uint32_t id = 0;
    Tank t;
    int g = 0;
    if (in >> id >> t.gallons >> t.wrongFuel >> g >> t.capacity) {
        t.lastGrade = Grade(std::clamp(g, 0, int(Grade::Count) - 1));
        m_tanks[id] = t;
    }
    return true;
}

} // namespace sandbox::fuel
