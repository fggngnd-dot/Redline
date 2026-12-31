#include "aircraft/Pilot.h"

#include "aircraft/Aircraft.h"
#include "aircraft/Rotorcraft.h"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cmath>

namespace sandbox::aircraft {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kGlide = 0.0524f;      // tan 3 deg
constexpr float kAimPast = 300.0f;     // m past the threshold the glide path meets the runway
constexpr float kMaxBank = 0.436f;     // 25 deg
constexpr float kGentleBank = 0.175f;  // 10 deg
constexpr float kSteadyBank = 0.05f;   // 3 deg
constexpr float kTaxiSpeed = 8.0f;     // m/s (about 15 kt)

float wrap(float x)
{
    while (x > kPi)
        x -= 2.0f * kPi;
    while (x < -kPi)
        x += 2.0f * kPi;
    return x;
}
float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

glm::vec3 nose(const Aircraft& a) { return a.rotation * glm::vec3(0.0f, 0.0f, 1.0f); }
float pitchOf(const Aircraft& a) { return std::asin(std::clamp(nose(a).y, -1.0f, 1.0f)); }
float bankOf(const Aircraft& a) { return std::asin(std::clamp(-(a.rotation * glm::vec3(-1, 0, 0)).y, -1.0f, 1.0f)); }
// Headings: radians, + clockwise seen from above (to the right), 0 = +Z.
float headingOf(const glm::vec2& d) { return -std::atan2(d.x, d.y); }
float headingOf(const Aircraft& a)
{
    const glm::vec3 f = nose(a);
    return headingOf(glm::vec2(f.x, f.z));
}
glm::vec2 xz(const glm::vec3& p) { return {p.x, p.z}; }
// The right of a direction along the ground (+Y up, so right = forward x up).
glm::vec2 rightOf(const glm::vec2& d) { return {-d.y, d.x}; }

// The wheels' bottom below the aircraft's origin, standing level (m, positive).
float gearDrop(const Aircraft& a)
{
    float lo = 0.0f;
    for (const auto& l : aircraftCatalogue()[size_t(a.model)].legs)
        lo = std::min(lo, l.axle.y - l.radius);
    return -lo;
}

int detentFor(const FlightSpec& spec, float degrees)
{
    int best = 0;
    for (size_t i = 0; i < spec.detents.size(); ++i)
        if (float(spec.detents[i].degrees) <= degrees + 0.5f)
            best = int(i);
    return best;
}
int detentNear(const FlightSpec& spec, int degrees)
{
    int best = 0;
    for (size_t i = 0; i < spec.detents.size(); ++i)
        if (std::abs(spec.detents[i].degrees - degrees) < std::abs(spec.detents[size_t(best)].degrees - degrees))
            best = int(i);
    return best;
}

} // namespace

float Runway::length() const { return glm::length(xz(end) - xz(start)); }
glm::vec2 Runway::dir() const
{
    const glm::vec2 d = xz(end) - xz(start);
    const float l = glm::length(d);
    return l > 1.0f ? d / l : glm::vec2(0.0f, 1.0f);
}

const char* pilotPhaseName(PilotPhase p)
{
    switch (p) {
    case PilotPhase::Off: return "off";
    case PilotPhase::LineUp: return "lining up";
    case PilotPhase::TakeoffRoll: return "take-off roll";
    case PilotPhase::Climb: return "climbing out";
    case PilotPhase::Route: return "en route";
    case PilotPhase::Approach: return "on approach";
    case PilotPhase::Flare: return "flare";
    case PilotPhase::Rollout: return "rollout";
    case PilotPhase::TaxiIn: return "taxiing in";
    case PilotPhase::Parked: return "parked";
    case PilotPhase::Pushback: return "pushing back";
    case PilotPhase::TaxiOut: return "taxiing out";
    }
    return "?";
}

float Pilot::stallSpeed(const FlightSpec& spec, int detent, float altitude)
{
    float clMax = spec.CLmax;
    if (!spec.detents.empty())
        clMax = spec.detents[size_t(std::clamp(detent, 0, int(spec.detents.size()) - 1))].CLmax;
    return std::sqrt(2.0f * spec.mass * 9.81f / (airDensity(altitude) * spec.wingArea * std::max(clMax, 0.5f)));
}

float Pilot::approachSpeed(const FlightSpec& spec)
{
    return 1.3f * stallSpeed(spec, int(spec.detents.size()) - 1);
}

void Pilot::setPhase(PilotPhase p)
{
    if (p == m_phase)
        return;
    if (std::getenv("REDLINE_PILOT_TRACE"))
        std::printf("    [pilot] %s -> %s (leg %d of %d, land %d)\n", pilotPhaseName(m_phase), pilotPhaseName(p), m_leg,
                    int(m_plan.route.size()), int(m_landWanted));
    m_phase = p;
    m_phaseTime = 0.0f;
    m_vsIntegral = 0.0f;
    m_rollIntegral = 0.0f;
    m_onFinal = false;
    m_goingAround = false;
}

const Waypoint* Pilot::nextWaypoint() const
{
    if (m_phase != PilotPhase::Route && m_phase != PilotPhase::Climb)
        return nullptr;
    if (m_leg < 0 || m_leg >= int(m_plan.route.size()))
        return nullptr;
    return &m_plan.route[size_t(m_leg)];
}

bool Pilot::takeArrived()
{
    const bool r = m_arrived;
    m_arrived = false;
    return r;
}

int Pilot::takeReached()
{
    const int r = m_reached;
    m_reached = -1;
    return r;
}

void Pilot::landNow()
{
    m_landWanted = true;
    if (m_phase == PilotPhase::Route && m_plan.hasArrival)
        setPhase(PilotPhase::Approach);
}

void Pilot::joinRoute(const Aircraft& a)
{
    // The nearest waypoint, or the one after it if it's nearly reached already. (A route flown once, a tour
    // that ends with a landing: on with the leg it was flying, in order, or it would skip the rest and land.)
    if (!m_plan.repeat) {
        m_leg = std::clamp(m_leg, 0, std::max(0, int(m_plan.route.size()) - 1));
        if (!m_plan.route.empty() && glm::length(m_plan.route[size_t(m_leg)].at - xz(a.position)) < 2500.0f &&
            m_leg + 1 < int(m_plan.route.size()))
            ++m_leg;
        return;
    }
    m_leg = 0;
    m_legBest = 1e9f, m_legStuck = 0.0f, m_windLow = 0.0f;
    float best = 1e30f;
    for (size_t i = 0; i < m_plan.route.size(); ++i) {
        const float d = glm::length(m_plan.route[i].at - xz(a.position));
        if (d < best) {
            best = d;
            m_leg = int(i);
        }
    }
    if (best < 2500.0f && !m_plan.route.empty())
        m_leg = (m_leg + 1) % int(m_plan.route.size());
}

void Pilot::fly(const Aircraft& a, const FlightPlan& plan)
{
    m_plan = plan;
    m_leg = 0;
    m_landWanted = false;
    m_taxiPoint = m_pushPoint = m_outPoint = 0;
    m_arrived = false;
    m_phase = PilotPhase::Off;
    resume(a);
}

void Pilot::resume(const Aircraft& a)
{
    m_gearHeight = gearDrop(a);
    m_leverTrim = std::clamp(a.state.throttleLever, 0.3f, 0.7f);
    m_iasAverage = a.state.airspeed;
    m_gust = 0.0f;
    m_bankCmd = bankOf(a);
    const FlightSpec* own = aircraftCatalogue()[size_t(a.model)].flight;
    if (own && (own->rotor.present || own->envelope.present)) {
        // A helicopter takes off from wherever it stands and lands on its arrival spot.
        m_accelIntegral = glm::vec2(0.0f);
        m_collectiveIntegral = 0.0f;
        m_pitchIntegral = 0.0f;
        if (a.state.onGround || a.moored)
            setPhase(!m_landWanted && !m_plan.route.empty() ? PilotPhase::LineUp : PilotPhase::Parked);
        else if ((m_landWanted || m_plan.route.empty()) && m_plan.hasArrival)
            setPhase(PilotPhase::Approach);
        else
            setPhase(PilotPhase::Route), joinRoute(a);
        return;
    }
    if (a.state.onGround) {
        if (a.speed() > kTaxiSpeed * 1.5f) {
            setPhase(PilotPhase::Rollout);
        } else if (m_plan.hasDeparture && !m_landWanted) {
            // (From a gate: pushed back, then taxied out, unless it's already done those.)
            setPhase(m_pushPoint < int(m_plan.pushback.size()) ? PilotPhase::Pushback
                     : m_outPoint < int(m_plan.taxiOut.size()) ? PilotPhase::TaxiOut
                                                               : PilotPhase::LineUp);
        } else {
            setPhase(PilotPhase::Parked);
        }
        return;
    }
    if ((m_landWanted || m_plan.route.empty()) && m_plan.hasArrival) {
        setPhase(PilotPhase::Approach);
        return;
    }
    joinRoute(a);
    setPhase(PilotPhase::Route);
}

void Pilot::bankTo(const Aircraft& a, float bank, float dt, FlightInput& in)
{
    // Proportional on the bank, damped by the roll rate, with an integral that takes out a steady roll (a
    // sideslip in a crosswind, a gust).
    const glm::vec3 w = glm::inverse(a.rotation) * a.angularVelocity;
    const float p = w.z; // roll rate, + right
    const float err = bank - bankOf(a);
    m_rollIntegral = std::clamp(m_rollIntegral + err * dt * 0.6f, -0.35f, 0.35f);
    in.roll = std::clamp(2.2f * err - 1.0f * p + m_rollIntegral, -1.0f, 1.0f);
}

void Pilot::pitchTo(const Aircraft& a, float pitch, float gain, FlightInput& in) const
{
    const glm::vec3 w = glm::inverse(a.rotation) * a.angularVelocity;
    const float q = -w.x; // pitch rate, + nose up
    in.pitch = std::clamp(gain * (pitch - pitchOf(a)) - 3.0f * q, -1.0f, 1.0f);
}

float Pilot::climbPitch(const Aircraft& a, float vsWanted, float dt)
{
    // The flight path for the climb wanted, plus the wing's angle of attack (as the aircraft flies it now),
    // with the integral taking out what's left (weight, thrust, the turn).
    const float v = std::max(a.state.airspeed, 30.0f);
    const float err = vsWanted - a.velocity.y;
    m_vsIntegral = std::clamp(m_vsIntegral + err * dt * 0.002f, -0.08f, 0.08f);
    const float gamma = std::asin(std::clamp(vsWanted / v, -0.3f, 0.3f));
    const float pitch = gamma + std::clamp(a.state.alpha, -0.05f, 0.25f) * std::cos(bankOf(a)) + 0.008f * err + m_vsIntegral;
    return std::clamp(pitch, -0.2f, 0.3f);
}

void Pilot::speedTo(const Aircraft& a, float speed, float dt, FlightInput& in)
{
    // The levers to a setting: a trim that drifts with the error (the thrust the speed needs) plus a share of
    // the error itself. Gentle, because the engines take seconds to spool to what the levers ask.
    const float err = speed - a.state.airspeed;
    m_leverTrim = std::clamp(m_leverTrim + 0.0022f * err * dt, 0.0f, 1.0f);
    const float want = std::clamp(m_leverTrim + 0.022f * err, 0.0f, 1.0f);
    in.throttle = std::clamp((want - a.state.throttleLever) * 6.0f, -1.0f, 1.0f);
    // Much too fast with the levers back (coming down): the speed brake.
    const bool wantBrake = err < -12.0f && a.state.throttleLever < 0.06f && !a.state.onGround;
    if (wantBrake != a.state.speedBrake && m_pressWait <= 0.0f && (wantBrake || err > -4.0f)) {
        in.spoilers = true;
        m_pressWait = 0.5f;
    }
}

void Pilot::flapsTo(const Aircraft& a, int detent, FlightInput& in)
{
    if (m_pressWait > 0.0f || a.state.flapLever == detent)
        return;
    in.flaps = detent > a.state.flapLever ? 1 : -1;
    m_pressWait = 0.6f;
}

void Pilot::steerOnGround(const Aircraft& a, const Runway& rw, FlightInput& in) const
{
    // On the centreline: a heading that closes on it over a few seconds' run, held with the rudder pedals
    // (rudder and nosewheel), damped by the yaw rate; slow, the tiller helps.
    const glm::vec2 d = rw.dir();
    const float right = glm::dot(xz(a.position) - xz(rw.start), rightOf(d));
    const float v = a.speed();
    const float wantHeading = headingOf(d) - std::atan2(right, std::max(120.0f, 5.0f * v));
    const float err = wrap(wantHeading - headingOf(a));
    // (The heading's rate is -angularVelocity.y: + to the right.)
    in.yaw = std::clamp(1.6f * err + 1.6f * a.angularVelocity.y, -1.0f, 1.0f);
    if (v < 20.0f)
        in.tiller = std::clamp(0.25f * in.yaw, -0.3f, 0.3f);
}

void Pilot::step(const Aircraft& a, const FlightSpec& spec, const std::function<float(float, float)>& ground, float dt,
                 FlightInput& in)
{
    m_lastYoke = in.pitch; // (what the yoke held last step: the flare starts from it)
    in = FlightInput{};
    if (m_phase == PilotPhase::Off)
        return;
    m_phaseTime += dt;
    m_pressWait -= dt;
    m_gentleTime = gentle ? m_gentleTime + dt : 0.0f;
    const glm::vec2 here = xz(a.position);
    const float groundY = ground ? ground(a.position.x, a.position.z) : 0.0f;
    const float agl = a.position.y - m_gearHeight - groundY; // the wheels over the ground
    const float heading = headingOf(a);
    const int flapsNow = detentFor(spec, a.state.flapDegrees);
    const float minSpeed = 1.3f * stallSpeed(spec, flapsNow, a.position.y);
    if (spec.rotor.present) {
        stepRotor(a, spec, ground, groundY, agl, dt, in);
        return;
    }
    if (spec.envelope.present) {
        stepAirship(a, spec, ground, groundY, agl, dt, in);
        return;
    }

    // Flying toward a heading, a height and a speed: the airborne loops together.
    // Gusts: how far the airspeed drops below its own half-minute average; half of that is flown on top of
    // every speed (as pilots add half the gust to the approach speed).
    if (!a.state.onGround) {
        m_iasAverage += (a.state.airspeed - m_iasAverage) * std::min(dt / 20.0f, 1.0f);
        m_gust = std::max(m_gust - dt * 0.2f, m_iasAverage - a.state.airspeed);
    } else {
        m_iasAverage = a.state.airspeed;
        m_gust = 0.0f;
    }
    const float gustAdd = std::clamp(0.5f * m_gust, 0.0f, 10.0f);
    auto flyHeading = [&](float wantHeading, float wantAlt, float wantSpeedIn, float climbMax, float vsFeed = 0.0f,
                          bool track = true) {
        const float wantSpeed = wantSpeedIn + gustAdd;
        const float herr = wrap(wantHeading - heading);
        // (Someone up and about: held near level the first while, then gentle turns.)
        // Slow, under 1.3 times the stall (a gust or a wind shift took the airspeed away): the wings nearer level,
        // the nose let down to trade height for speed, full thrust, until it's back. (Turning onto a 50 m/s wind
        // with the nose up, the Solstice stalled in a 38 deg bank and spun into the city.)
        const float spare = a.state.airspeed - minSpeed;
        const bool slow = spare < 0.0f;
        const float maxBank = std::min(gentle ? (m_gentleTime < 45.0f ? kSteadyBank : kGentleBank) : kMaxBank,
                                       slow ? std::max(0.09f, kMaxBank + spare * 0.03f) : kMaxBank);
        // Rolled into and out of turns at a passenger's pace (about 4 deg/s), never snapped.
        // (Below 25 m/s a bank turns it far quicker: an ultralight banks less for the same error, or it weaves.)
        const float slowTurn = std::clamp(a.state.airspeed / 25.0f, 0.35f, 1.0f);
        const float bankWanted = track ? std::clamp(1.6f * slowTurn * slowTurn * herr, -maxBank, maxBank) : 0.0f;
        m_bankCmd += std::clamp(bankWanted - m_bankCmd, -0.07f * dt, 0.07f * dt);
        bankTo(a, m_bankCmd, dt, in);
        // (Gentle: climbs and descents of 600 ft/min, the floor within a degree or two of level.)
        float vs = std::clamp(vsFeed + 0.06f * (wantAlt - a.position.y), gentle ? -3.0f : -9.0f, gentle ? std::min(climbMax, 3.0f) : climbMax);
        // Short of speed: climb less (the thrust can't do both).
        vs = std::min(vs, climbMax * smooth(-12.0f, 2.0f, a.state.airspeed - std::max(wantSpeed, minSpeed) + 6.0f) + 1.0f);
        // (Eased in, not switched at the line; and not on the climb-out, which is flown at full thrust on its own
        // speed schedule: there a Permafrost just over its 1.3 times the stall had the climb cut to nothing and
        // back every few seconds, the nose swung through 20 deg, and it stalled at the top of a swing.)
        if (m_phase != PilotPhase::Climb && spare < 5.0f)
            vs = std::min(vs, spare < 0.0f ? std::max(spare * 0.6f, -8.0f) : 2.0f * spare);
        float pitch = climbPitch(a, vs, dt);
        // (The floor within a few degrees of level for whoever walks about: but never below the attitude that
        // holds the height. Slow and heavy, a big jet's wing needs 6-8 deg; held under that it sank through
        // every tour, down into the lake.)
        if (gentle)
            pitch = std::clamp(pitch, -0.05f, std::max(0.12f, a.state.alpha + 0.05f));
        pitchTo(a, pitch, 6.0f, in);
        speedTo(a, std::max(wantSpeed, minSpeed + gustAdd), dt, in);
        if (slow && spare < -5.0f) {
            in.throttleFull = true;
            in.throttle = 0.0f;
        }
        // The ball in the middle: the rudder turns the nose into the sideslip (+ beta, the air from the right:
        // right rudder), and a yaw damper against the yaw rate keeps the dutch roll out of it.
        const float yawRate = -(glm::inverse(a.rotation) * a.angularVelocity).y; // + nose right
        in.yaw = std::clamp(2.0f * a.state.beta - 1.5f * yawRate, -0.3f, 0.3f);
    };
    // Clear of the ground ahead along the way it's going.
    auto safeHeight = [&](float wantAlt) {
        float top = groundY;
        const glm::vec2 v = glm::length(xz(a.velocity)) > 1.0f ? glm::normalize(xz(a.velocity)) : glm::vec2(xz(nose(a)));
        if (ground)
            for (int i = 1; i <= 8; ++i) {
                const glm::vec2 p = here + v * (500.0f * float(i));
                top = std::max(top, ground(p.x, p.y));
            }
        return std::max(wantAlt, top + 300.0f);
    };

    switch (m_phase) {
    case PilotPhase::Off:
        return;

    case PilotPhase::LineUp: {
        const Runway& rw = m_plan.departure;
        const glm::vec2 d = rw.dir();
        in.throttleIdle = true;
        // Off the runway's start: taxi there, then onto its heading.
        const float along = glm::dot(here - xz(rw.start), d);
        const float right = glm::dot(here - xz(rw.start), rightOf(d));
        const bool onIt = std::abs(right) < 12.0f && along > -40.0f && along < rw.length() * 0.3f &&
                          std::abs(wrap(headingOf(d) - heading)) < 0.08f;
        if (!onIt) {
            const glm::vec2 target = std::abs(right) < 25.0f && along > -60.0f ? xz(rw.start) + d * (std::max(along, 0.0f) + 250.0f)
                                                                               : xz(rw.start) + d * 30.0f;
            const glm::vec2 to = target - here;
            const float err = wrap(headingOf(to) - heading);
            in.tiller = std::clamp(2.5f * err, -1.0f, 1.0f);
            const float want = kTaxiSpeed * (1.0f - 0.6f * smooth(0.3f, 1.2f, std::abs(err)));
            in.throttleIdle = false;
            in.throttle = a.speed() < want ? (a.state.throttleLever < 0.25f ? 1.0f : 0.0f) : -1.0f;
            in.brakes = a.speed() > want + 2.0f ? 0.4f : 0.0f;
            if (a.state.parkingBrake && m_pressWait <= 0.0f) {
                in.parkingBrake = true;
                m_pressWait = 0.5f;
            }
            return;
        }
        in.brakes = 1.0f;
        flapsTo(a, detentNear(spec, 20), in);
        if (a.state.parkingBrake && m_pressWait <= 0.0f && in.flaps == 0) {
            in.parkingBrake = true;
            m_pressWait = 0.5f;
        }
        if (std::abs(a.state.flapDegrees - float(spec.detents[size_t(detentNear(spec, 20))].degrees)) < 0.5f &&
            !a.state.parkingBrake && a.speed() < 3.0f)
            setPhase(PilotPhase::TakeoffRoll);
        return;
    }

    case PilotPhase::TakeoffRoll: {
        in.throttleFull = true;
        const float vr = 1.21f * stallSpeed(spec, flapsNow, a.position.y);
        // (A wing as lightly loaded as the 1903 flyer's, about 6 kg a square metre (an ultralight like the Treecreeper carries nearly twice that, and climbs), has barely more power than it
        // needs: off the ground it stays low, nose only just up, gathering speed in ground effect to climb.)
        const bool lightWing = spec.mass / spec.wingArea < 8.0f;
        if (lightWing && !a.state.onGround) {
            const float vs = stallSpeed(spec, flapsNow, a.position.y);
            pitchTo(a, glm::radians(std::clamp(3.0f + 1.5f * (a.state.airspeed - 1.45f * vs), 1.0f, 9.0f)), 6.0f, in);
            // It can't climb out of ground effect (nor could the real one: its flights were 12 to 59 s, a few
            // metres up), so it flies a hop down the runway and lands on its skids: forty seconds in the air, or
            // half a kilometre of runway left.
            const float left = glm::dot(xz(m_plan.departure.end) - here, m_plan.departure.dir());
            if (a.sinceGround > 40.0f || left < 500.0f) {
                setPhase(PilotPhase::Flare);
                return;
            }
        } else if (a.state.airspeed > vr) {
            // Rotate firmly toward 8 deg on the runway (clear of a tail strike), 12 once flying. (A taildragger
            // flies itself off from tail-up at 6.)
            pitchTo(a, a.state.onGround ? (spec.tailwheel ? 0.1f : lightWing ? 0.12f : 0.14f) : 0.21f, a.state.onGround ? 14.0f : 6.0f, in);
        } else if (spec.tailwheel && a.state.airspeed > 0.45f * vr) {
            pitchTo(a, 0.03f, 10.0f, in); // stick forward: the tail up, the nose down to see over it
        }
        bankTo(a, 0.0f, dt, in);
        if (a.state.onGround)
            steerOnGround(a, m_plan.departure, in);
        if (spec.dropsGear && !a.state.onGround && a.sinceGround > 1.0f && a.state.gearLeverDown && m_pressWait <= 0.0f) {
            in.gear = true; // (its trolley let go, as soon as it's flying)
            m_pressWait = 0.5f;
        }
        if (!a.state.onGround && agl > 10.0f)
            setPhase(PilotPhase::Climb);
        return;
    }

    case PilotPhase::Climb: {
        // Take-off thrust to a safe height, gear up once climbing, then the flaps away on the speed schedule.
        const Waypoint* wp = m_plan.route.empty() ? nullptr : &m_plan.route[size_t(std::clamp(m_leg, 0, int(m_plan.route.size()) - 1))];
        const float wantAlt = safeHeight(wp ? wp->altitude : groundY + 900.0f);
        const float runwayHeading = headingOf(m_plan.departure.dir());
        const bool low = agl < 300.0f;
        const float wantHeading = low || !wp ? runwayHeading : headingOf(wp->at - here);
        const float flapSpeed = 1.35f * stallSpeed(spec, std::max(a.state.flapLever - 1, 0), a.position.y);
        flyHeading(wantHeading, wantAlt, low ? minSpeed + 8.0f : std::max(flapSpeed + 10.0f, minSpeed), 13.0f);
        if (low) {
            in.throttleFull = true;
            in.throttle = 0.0f;
            m_leverTrim = 0.6f; // (the climb thrust it settles on once clear)
        }
        // (A trolley it takes off from is let go as soon as it's flying: the 1903 flyer left its own on the rail.)
        const bool clear = spec.dropsGear ? a.sinceGround > 1.0f : a.velocity.y > 2.0f && agl > 25.0f;
        if (!a.state.onGround && clear && a.state.gearLeverDown && m_pressWait <= 0.0f) {
            in.gear = true;
            m_pressWait = 0.5f;
        }
        if (!low && a.state.flapLever > 0 && a.state.airspeed > flapSpeed)
            flapsTo(a, a.state.flapLever - 1, in);
        if (!low && a.state.flapLever == 0 && a.state.flapDegrees < 0.5f)
            setPhase(PilotPhase::Route);
        return;
    }

    case PilotPhase::Route: {
        if (m_plan.route.empty()) {
            if (m_plan.hasArrival)
                setPhase(PilotPhase::Approach);
            else
                flyHeading(heading, safeHeight(a.position.y), 115.0f, 8.0f);
            return;
        }
        m_leg = std::clamp(m_leg, 0, int(m_plan.route.size()) - 1);
        const Waypoint& wp = m_plan.route[size_t(m_leg)];
        const glm::vec2 to = wp.at - here;
        flyHeading(headingOf(to), safeHeight(wp.altitude), wp.speed, 10.0f);
        if (a.state.flapLever > 0)
            flapsTo(a, 0, in);
        if (a.state.gearLeverDown && m_pressWait <= 0.0f && agl > 50.0f) {
            in.gear = true;
            m_pressWait = 0.5f;
        }
        // Reached: near it, or abeam it (turning inside the last bit would spiral round it).
        const glm::vec2 v = glm::length(xz(a.velocity)) > 1.0f ? glm::normalize(xz(a.velocity)) : glm::vec2(0.0f, 1.0f);
        // (Abeam counts out to about its turn's width: in gentle turns with someone up and about, an airliner's
        // circle is 12 km across, and a stop just off to the side was circled for ever, off the map and into
        // the hills.)
        // (The wider reach only once the leg's been flown a while: the next stop can be behind it too.)
        const float wide = a.state.airspeed * a.state.airspeed / (9.81f * std::tan(gentle ? kGentleBank : kMaxBank));
        m_legTime += dt;
        const float abeamOut = m_legTime > 30.0f ? std::clamp(1.2f * wide, 4000.0f, 9000.0f) : 4000.0f;
        if (glm::length(to) < 1800.0f || (glm::length(to) < abeamOut && glm::dot(to, v) < 0.0f)) {
            m_legTime = 0.0f;
            m_reached = m_leg;
            ++m_leg;
            if (m_leg >= int(m_plan.route.size())) {
                m_leg = 0;
                if (m_plan.hasArrival && (!m_plan.repeat || m_landWanted)) {
                    m_landWanted = true; // (the route's done: handed back on the approach, it lands, not round again)
                    setPhase(PilotPhase::Approach);
                }
            }
        }
        return;
    }

    case PilotPhase::Approach: {
        const Runway& rw = m_plan.arrival;
        const glm::vec2 d = rw.dir();
        const glm::vec2 aim = xz(rw.start) + d * kAimPast;
        const float along = glm::dot(here - aim, d);      // < 0 short of the aim point
        const float right = glm::dot(here - aim, rightOf(d));
        const float out = -along;                         // m out from the aim point
        const float rwHeading = headingOf(d);
        const float aimY = rw.start.y + m_gearHeight;     // the origin's height at touchdown
        // Join the extended centreline 20 km out: fly to that point first unless already lined up on it.
        // (Once on final it stays there, down to the flare, unless it goes around.)
        // (A slow light aircraft flies a smaller pattern: every distance here by the square of its approach
        // speed over a jet's; the airliners and jets keep the whole of it.)
        const float k = std::clamp(std::pow(approachSpeed(spec) / 60.0f, 2.0f), 0.2f, 1.0f);
        // (Its turns are this wide, at the bank it flies them with (gentle ones with someone up and about): the
        // light ones fly a small pattern but not a small turn.)
        const float turnRadius = a.state.airspeed * a.state.airspeed / (9.81f * std::tan(gentle ? kGentleBank : kMaxBank));
        if (!m_onFinal)
            m_onFinal = out > 6000.0f * k && out < 30000.0f * k &&
                        (std::abs(right) < std::max(6000.0f * k, 1.5f * turnRadius) || std::abs(right) < out * 0.35f) &&
                        std::abs(wrap(rwHeading - heading)) < 1.9f;
        const bool onFinal = m_onFinal;
        if (std::getenv("REDLINE_PILOT_TRACE") && std::fmod(m_phaseTime, 10.0f) < dt)
            std::printf("    [pilot] approach: out %.0f right %.0f heading off %.2f k %.2f turn %.0f final %d\n", out, right,
                        wrap(rwHeading - heading), k, turnRadius, int(m_onFinal));
        const float glideY = aimY + std::max(out, 0.0f) * kGlide;
        const float holdY = std::max(aimY + 900.0f * k, safeHeight(aimY + 900.0f * k));
        // (Only after it's been on final: coming in from beyond the far end, it flies on over to the start of the
        // approach. A Whinchat coming from the east was turned back east at 6 km by this, then west again at
        // 6 km, and went to and fro there for hours.)
        if (m_onFinal && out <= -1000.0f)
            m_goingAround = true;
        if (along >= 6000.0f)
            m_goingAround = false;
        if (m_goingAround) {
            m_onFinal = false;
            // Past the aim point still flying (a go-around): take-off thrust, climb away straight ahead, and
            // once well beyond the runway come round to the start of the approach again.
            flyHeading(rwHeading, holdY, minSpeed + 10.0f, 10.0f);
            in.throttleFull = true;
            in.throttle = 0.0f;
            if (a.state.flapLever > detentNear(spec, 20))
                flapsTo(a, detentNear(spec, 20), in);
            if (a.velocity.y > 2.0f && a.state.gearLeverDown && m_pressWait <= 0.0f) {
                in.gear = true;
                m_pressWait = 0.5f;
            }
            return;
        }
        if (!onFinal) {
            // (Far enough out for a clean, quick light aircraft to turn onto the centreline and settle by 2 km out:
            // three and a half minutes at its approach speed.)
            const glm::vec2 ip = aim - d * std::max(20000.0f * k, 220.0f * approachSpeed(spec));
            // (A light aircraft slows toward its pattern speed on the way: half again its approach speed.)
            const float legSpeed = std::min(105.0f, spec.cruiseSpeed);
            flyHeading(headingOf(ip - here), holdY, std::max(minSpeed, k < 1.0f ? std::min(legSpeed, 1.5f * approachSpeed(spec)) : legSpeed), 8.0f);
            return;
        }
        // The localiser: a heading pursuing the centreline 2.5 km ahead; the glide path, 3 deg.
        // (Steering the track, not the nose: in a crosswind the nose points upwind of the way it goes, and steering
        // the nose alone left a Brambling 85 m to the side of the runway all the way down.)
        const glm::vec2 gv = xz(a.velocity);
        const float drift = glm::length(gv) > 10.0f ? std::clamp(wrap(headingOf(gv) - heading), -0.35f, 0.35f) : 0.0f;
        const float wantHeading = rwHeading - std::atan2(right, std::max(450.0f, 2500.0f * k)) - drift;
        // Flaps and gear out on the way in, the speed coming back with them.
        int wantFlaps = 0;
        if (out < 30000.0f * k) wantFlaps = detentNear(spec, 5);
        if (out < 22000.0f * k) wantFlaps = detentNear(spec, 10);
        if (out < 17000.0f * k) wantFlaps = detentNear(spec, 20);
        if (out < 12000.0f * k) wantFlaps = int(spec.detents.size()) - 1;
        // Out with each only below its placard (or the flaps blow back up).
        if (wantFlaps > a.state.flapLever && a.state.airspeed < spec.detents[size_t(a.state.flapLever + 1)].maxSpeed - 6.0f)
            flapsTo(a, a.state.flapLever + 1, in);
        if (out < 16000.0f * k && !a.state.gearLeverDown && m_pressWait <= 0.0f && a.state.airspeed < spec.gearMaxSpeed - 8.0f) {
            in.gear = true;
            m_pressWait = 0.5f;
        }
        const float vapp = approachSpeed(spec);
        // (A light aircraft at idle hardly slows on a 3 deg slope: it is down to its approach speed by the time it
        // meets the glide path.)
        const float slowFrom = k < 1.0f ? (holdY - aimY) / kGlide + 1500.0f * k : 5000.0f * k;
        const float wantSpeed = std::max(vapp + std::clamp((out - slowFrom) * 0.004f, 0.0f, 40.0f * k), minSpeed);
        // Above the glide path still (or below it): down to it; level till it's met from below.
        const float wantY = std::min(glideY, holdY);
        const float feed = a.position.y > glideY - 30.0f ? -a.state.airspeed * kGlide : 0.0f;
        flyHeading(wantHeading, wantY, wantSpeed, 6.0f, feed);
        // (By the height over the runway, not the ground under it: a bank 14 m high short of the threshold
        // started the flare 30 m up, and it sank into the bank.)
        if (a.position.y - m_gearHeight - rw.start.y < 15.0f && out < 2500.0f)
            setPhase(PilotPhase::Flare);
        return;
    }

    case PilotPhase::Flare: {
        const Runway& rw = m_plan.arrival;
        const glm::vec2 d = rw.dir();
        if (spec.mass / spec.wingArea < 8.0f) {
            // The 1903 flyer's hop ends with the power eased back, the nose held just up, and it settles onto its
            // skids at little more than its flying speed (no flare to speak of: pull up and it stalls).
            const float vs = stallSpeed(spec, 0, a.position.y);
            in.throttleIdle = agl < 1.2f;
            if (!in.throttleIdle)
                in.throttle = std::clamp((std::clamp(0.7f + 0.3f * (1.35f * vs - a.state.airspeed), 0.4f, 1.0f) - a.state.throttleLever) * 6.0f, -1.0f, 1.0f);
            pitchTo(a, glm::radians(std::clamp(2.0f + 1.5f * (a.state.airspeed - 1.4f * vs), 0.0f, 6.0f)), 6.0f, in);
            bankTo(a, 0.0f, dt, in);
            if (a.state.onGround)
                setPhase(PilotPhase::Rollout);
            return;
        }
        // Levers back, wings level, nose along the runway (the rudder takes out any crab), and the sink
        // checked to a firm touch of a metre a second or so.
        // (Over the runway's own height: short of it the ground may stand higher.)
        const float agl = a.position.y - m_gearHeight - std::max(rw.start.y, glm::dot(here - xz(rw.start), d) > 0.0f ? groundY : rw.start.y);
        // (A propeller at idle pulls nothing at landing speed, so a propeller aircraft keeps a little power on
        // till lower: closed at 9 m, the Brambling met the runway at 3.1 m/s. A draggy slow one, an ultralight,
        // keeps it on till it's nearly down, or it bleeds off to the stall in the flare.)
        // (Floating level in the flare with the power on, eight seconds: closed, as a pilot would. The heavy
        // Permafrost held 15 m up on power for a minute and climbed away.)
        in.throttleIdle = (agl < (spec.propPower > 0.0f ? 4.5f : 9.0f) || m_phaseTime > 8.0f) &&
                          a.state.airspeed > 1.12f * stallSpeed(spec, a.state.flapLever, a.position.y);
        if (!in.throttleIdle)
            speedTo(a, approachSpeed(spec) - 2.0f, dt, in);
        const float right = glm::dot(here - xz(rw.start), rightOf(d));
        bankTo(a, std::clamp(-right * 0.004f, -0.05f, 0.05f), dt, in);
        // The flare: the nose up about 3 deg from the approach attitude as the wheels near the runway, more
        // if it's still sinking fast.
        if (m_phaseTime <= dt * 1.5f) {
            m_flarePitch = pitchOf(a);
            m_flareYoke = m_lastYoke; // the pull that held the approach: kept, or the nose drops as the flare starts
        }
        const float vs = -std::max(0.6f, agl * 0.12f);
        const float raise = 0.055f * (1.0f - std::clamp(agl / 15.0f, 0.0f, 1.0f)) + 0.012f * (vs - a.velocity.y);
        pitchTo(a, std::clamp(m_flarePitch + std::max(raise, 0.0f), 0.0f, 0.16f), 7.0f, in);
        in.pitch = std::clamp(in.pitch + m_flareYoke, -1.0f, 1.0f);
        // (The offset's share of the rudder held small: 10 m off the line it kicked in 0.4 of the rudder at 80 m/s,
        // the skid rolled the Solstice 5 deg onto one wing as it met the runway, it bounced and dragged an engine.)
        in.yaw = std::clamp(2.0f * wrap(headingOf(d) - heading) - std::clamp(0.04f * right, -0.12f, 0.12f), -1.0f, 1.0f);
        // (Down, whatever the wheels say: a tail-dragger held tail-down sat on its tail wheel with the main wheels
        // just light, and never left the flare.)
        if (a.state.onGround || (agl < 0.8f && std::abs(a.velocity.y) < 0.5f && a.state.airspeed < stallSpeed(spec, 0, a.position.y)))
            setPhase(PilotPhase::Rollout);
        return;
    }

    case PilotPhase::Rollout: {
        const Runway& rw = m_plan.hasArrival ? m_plan.arrival : m_plan.departure;
        in.throttleIdle = true;
        if (m_phaseTime <= dt * 1.5f)
            m_rollIntegral = 0.0f; // (what held the bank in the air would roll it on its wheels)
        bankTo(a, 0.0f, dt, in);
        // The nose down gently, then held there. (A taildragger: the stick held back, the tail wheel kept down.)
        if (spec.tailwheel) { // tail up while it's fast (or it flies again), then the stick back
            if (a.state.airspeed > 0.85f * stallSpeed(spec, 0, a.position.y))
                pitchTo(a, 0.03f, 4.0f, in);
            else
                in.pitch = 1.0f;
        } else
            pitchTo(a, 0.0f, m_phaseTime < 3.0f ? 1.5f : 4.0f, in);
        steerOnGround(a, rw, in);
        const float v = a.speed();
        in.reverse = v > 32.0f && m_phaseTime > 1.0f && spec.reverseShare > 0.0f; // (a piston single has none)
        // Autobrake (medium): firm, then gentle at taxi speed. (A taildragger's brakes gently, or it noses over.)
        in.brakes = m_phaseTime > 1.5f ? (v > 20.0f ? 0.35f : 0.55f) : 0.0f;
        if (spec.tailwheel)
            in.brakes *= 0.5f;
        if (v < kTaxiSpeed + 1.0f && a.state.reverse < 0.05f) {
            if (m_plan.taxiFrom)
                if (auto again = m_plan.taxiFrom(here); !again.empty()) {
                    m_plan.taxiIn = std::move(again);
                    m_taxiPoint = 0;
                }
            setPhase(m_plan.taxiIn.empty() ? PilotPhase::Parked : PilotPhase::TaxiIn);
        }
        return;
    }

    case PilotPhase::Pushback: {
        in.throttleIdle = true;
        if (a.state.parkingBrake && m_pressWait <= 0.0f) {
            in.parkingBrake = true;
            m_pressWait = 0.5f;
        }
        if (m_pushPoint >= int(m_plan.pushback.size())) {
            // The tug's off: brakes on, then away on its own engines.
            in.brakes = 1.0f;
            if (a.speed() < 0.3f)
                setPhase(m_outPoint < int(m_plan.taxiOut.size()) ? PilotPhase::TaxiOut : PilotPhase::LineUp);
            return;
        }
        // Tail first: the nose points away from where it's going, and the tug turns the nose wheel the other
        // way to swing the tail round.
        const glm::vec2 to = m_plan.pushback[size_t(m_pushPoint)] - here;
        const float err = wrap(headingOf(-to) - heading);
        in.tiller = std::clamp(-2.5f * err, -1.0f, 1.0f);
        const bool last = m_pushPoint + 1 == int(m_plan.pushback.size());
        // (A tug pushes at a walking pace, slowing onto the last point.)
        in.tug = last ? std::clamp(glm::length(to) * 0.2f, 0.3f, 1.5f) : 1.5f;
        in.brakes = 0.0f;
        if (glm::length(to) < (last ? 1.0f : 5.0f))
            ++m_pushPoint;
        return;
    }

    case PilotPhase::TaxiOut: {
        if (m_outPoint >= int(m_plan.taxiOut.size())) {
            setPhase(PilotPhase::LineUp);
            return;
        }
        if (a.state.parkingBrake && m_pressWait <= 0.0f) {
            in.parkingBrake = true;
            m_pressWait = 0.5f;
        }
        const glm::vec2 to = m_plan.taxiOut[size_t(m_outPoint)] - here;
        const float err = wrap(headingOf(to) - heading);
        in.tiller = std::clamp(2.5f * err, -1.0f, 1.0f);
        const float want = kTaxiSpeed * (1.0f - 0.6f * smooth(0.3f, 1.2f, std::abs(err)));
        in.throttle = a.speed() < want ? (a.state.throttleLever < 0.25f ? 1.0f : 0.0f) : -1.0f;
        in.brakes = a.speed() > want + 1.5f ? 0.5f : 0.0f;
        if (glm::length(to) < 25.0f)
            ++m_outPoint;
        return;
    }

    case PilotPhase::TaxiIn: {
        if (m_taxiPoint >= int(m_plan.taxiIn.size())) {
            setPhase(PilotPhase::Parked);
            m_arrived = !m_plan.arrivalStand.empty();
            return;
        }
        const glm::vec2 to = m_plan.taxiIn[size_t(m_taxiPoint)] - here;
        const float err = wrap(headingOf(to) - heading);
        in.tiller = std::clamp(2.5f * err, -1.0f, 1.0f);
        const bool last = m_taxiPoint + 1 == int(m_plan.taxiIn.size());
        // (Onto the last point, the stand's stop mark, it creeps in and stops on it.)
        const float want = std::min(kTaxiSpeed * (1.0f - 0.6f * smooth(0.3f, 1.2f, std::abs(err))),
                                    last ? std::clamp(glm::length(to) * 0.2f, 0.5f, kTaxiSpeed) : kTaxiSpeed);
        // (Stuck at a standstill, on a tail wheel in the grass seam or into the wind: a little more power, as a
        // pilot would, till it rolls.)
        m_taxiPush = std::clamp(m_taxiPush + (a.speed() < 0.5f * want ? 0.05f : -0.2f) * dt, 0.0f, 0.4f);
        in.throttle = a.speed() < want ? (a.state.throttleLever < 0.22f + m_taxiPush ? 1.0f : 0.0f) : -1.0f;
        in.brakes = a.speed() > want + (last ? 0.4f : 1.5f) ? 0.5f : 0.0f;
        if (last && glm::length(to) < 8.0f)
            in.tiller = 0.0f; // (lined up by then: straight on to the mark)
        // (Past the mark: as good as on it.)
        // (A stand's stop mark to half a metre; just clear of the runway on the taxiway, within a few metres will do:
        // held to half a metre there a Solstice circled for the spot, off the taxiway and into the apron.)
        const bool mark = !m_plan.arrivalStand.empty();
        const bool past = last && glm::dot(to, glm::vec2(nose(a).x, nose(a).z)) < 0.0f && glm::length(to) < (mark ? 3.0f : 30.0f);
        if (glm::length(to) < (last ? (mark ? 0.5f : 6.0f) : 25.0f) || past)
            ++m_taxiPoint;
        return;
    }

    case PilotPhase::Parked: {
        in.throttleIdle = true;
        in.brakes = a.speed() > 3.0f ? 0.6f : 1.0f;
        if (a.speed() > 0.5f && m_plan.hasArrival)
            steerOnGround(a, m_plan.arrival, in);
        if (a.speed() < 0.3f && !a.state.parkingBrake && m_pressWait <= 0.0f) {
            in.parkingBrake = true;
            m_pressWait = 0.5f;
        }
        return;
    }
    }
}

} // namespace sandbox::aircraft

namespace sandbox::aircraft {

void Pilot::stepRotor(const Aircraft& a, const FlightSpec& spec, const std::function<float(float, float)>& ground,
                      float groundY, float agl, float dt, FlightInput& in)
{
    constexpr float g = 9.81f;
    const glm::vec2 here = xz(a.position);
    const glm::vec2 vh = xz(a.velocity);
    const float heading = headingOf(a);
    const glm::vec3 w = glm::inverse(a.rotation) * a.angularVelocity; // aircraft frame
    const float q = -w.x, p = w.z, r = -w.y;                          // pitch up, roll right, yaw right rates
    const glm::vec2 fwd(nose(a).x, nose(a).z);
    const glm::vec2 d = glm::length(fwd) > 1e-3f ? glm::normalize(fwd) : glm::vec2(0.0f, 1.0f);
    const glm::vec2 rt = rightOf(d);
    const float maxBank = gentle ? 0.12f : 0.42f; // 25 deg in turns (7 with someone up and about)
    // The inner loops: the cyclic holds an attitude, the pedals a heading, the collective a climb rate.
    // (The integrals hold the cyclic the disc's flapping back needs at speed.)
    auto attitude = [&](float pitch, float bank) {
        const float pe = pitch - pitchOf(a), be = bank - bankOf(a);
        if (!a.state.onGround) {
            m_vsIntegral = std::clamp(m_vsIntegral + 1.5f * pe * dt, -0.7f, 0.7f);
            m_rollIntegral = std::clamp(m_rollIntegral + 1.0f * be * dt, -0.4f, 0.4f);
        }
        in.pitch = std::clamp(4.0f * pe - 1.2f * q + m_vsIntegral, -1.0f, 1.0f);
        in.roll = std::clamp(3.0f * be - 0.6f * p + m_rollIntegral, -1.0f, 1.0f);
    };
    auto headTo = [&](float want) { in.yaw = std::clamp(2.0f * wrap(want - heading) - 1.5f * r, -1.0f, 1.0f); };
    auto climbAt = [&](float vs) {
        const float tilt = std::max(0.5f, std::cos(pitchOf(a)) * std::cos(bankOf(a)));
        const float err = vs - a.velocity.y;
        m_collectiveIntegral = std::clamp(m_collectiveIntegral + 0.04f * err * dt, -0.3f, 0.3f);
        const float want = hoverCollective(spec, a.position.y) / tilt + 0.07f * err + m_collectiveIntegral;
        in.throttle = std::clamp((std::clamp(want, 0.0f, 1.0f) - a.state.collective) * 8.0f, -1.0f, 1.0f);
        m_climbShort = err;
    };
    // The outer loop: a velocity over the ground (world x/z) by tilting the disc that way (and the drag at speed
    // taken out ahead of time).
    auto moveAt = [&](glm::vec2 want, float hold) {
        const glm::vec2 err = want - vh;
        m_accelIntegral += err * (0.04f * dt);
        const float il = glm::length(m_accelIntegral);
        if (il > 1.5f)
            m_accelIntegral *= 1.5f / il;
        glm::vec2 acc = 0.45f * err + m_accelIntegral;
        // (Less with the collective near the top: the rotor can't climb and speed up hard at once.)
        // (Out of power, the collective at the top and still sinking: the height first, the disc nearer level,
        // the speed let go. Into a strong headwind the Shoebill held its nose 17 deg down for the ground speed it
        // wanted, at full collective, and sank into the lake.)
        const float starved = smooth(0.9f, 1.0f, a.state.collective) * smooth(0.5f, 3.0f, m_climbShort);
        const float most = (0.6f + 2.4f * (1.0f - smooth(0.8f, 1.0f, a.state.collective))) * (1.0f - 0.8f * starved);
        const float al = glm::length(acc);
        if (al > most)
            acc *= most / al;
        const float rho = airDensity(a.position.y);
        acc += vh * (0.5f * rho * glm::length(vh) * spec.rotor.flatPlate / spec.mass) * (1.0f - 0.8f * starved);
        const float af = glm::dot(acc, d), ar = glm::dot(acc, rt);
        attitude(std::clamp(-std::atan(af / g), -0.3f + 0.22f * starved, gentle ? 0.08f : 0.2f), std::clamp(std::atan(ar / g), -maxBank, maxBank));
        (void)hold;
    };
    // The route's height: its own, but always well clear of the ground ahead.
    auto clearHeight = [&](float want) {
        float top = groundY;
        const glm::vec2 v = glm::length(vh) > 1.0f ? glm::normalize(vh) : d;
        // (Looking 45 s ahead at its speed, at least 1.5 km: at 60 m/s a ridge seen 1.5 km off rose faster than it
        // could climb, and the tour flew into the hill.)
        const int steps = int(std::max(1500.0f, glm::length(vh) * 45.0f) / 250.0f);
        if (ground)
            for (int i = 1; i <= steps; ++i) {
                const glm::vec2 at = here + v * (250.0f * float(i));
                top = std::max(top, ground(at.x, at.y));
            }
        return std::max(want, top + 150.0f);
    };
    auto cruiseTo = [&](const glm::vec2& at, float alt, float speed) {
        const glm::vec2 to = at - here;
        const float dist = glm::length(to);
        const glm::vec2 dir = dist > 1.0f ? to / dist : d;
        // Well under the height it wants (ground rising ahead): slower, so the climb keeps up.
        speed *= std::clamp(1.0f - (alt - a.position.y - 60.0f) / 300.0f, 0.3f, 1.0f);
        moveAt(dir * std::min(speed, std::sqrt(2.0f * 1.2f * dist) + 2.0f), 0.0f);
        if (glm::length(vh) > 12.0f)
            headTo(headingOf(vh)); // nose along the way it goes (pedals keep it in trim)
        else
            headTo(headingOf(dir));
        climbAt(std::clamp(0.08f * (alt - a.position.y), gentle ? -2.5f : -6.0f, gentle ? 2.5f : 7.0f));
    };
    // The thrust levers are the engines' condition (Aircraft.cpp runs them while it's crewed).
    const float cruise = std::max(spec.cruiseSpeed, 20.0f);
    switch (m_phase) {
    case PilotPhase::Off:
        return;
    case PilotPhase::LineUp: {
        // On the ground with the brakes on, collective down, while the rotor comes up to speed.
        in.throttleIdle = true;
        in.brakes = 1.0f;
        if (a.state.parkingBrake && a.state.rotorSpeed > 0.9f && m_pressWait <= 0.0f) {
            in.parkingBrake = true;
            m_pressWait = 0.5f;
        }
        if (a.state.rotorSpeed > 0.98f && !a.state.parkingBrake)
            setPhase(PilotPhase::TakeoffRoll);
        return;
    }
    case PilotPhase::TakeoffRoll: {
        // Straight up into a hover a few metres off, then away.
        moveAt(glm::vec2(0.0f), 0.0f);
        headTo(heading);
        if (a.state.onGround)
            attitude(pitchOf(a), 0.0f);
        climbAt(agl < 10.0f ? 2.0f : 0.0f);
        if (agl > 9.0f && glm::length(vh) < 2.0f && m_phaseTime > 4.0f)
            setPhase(PilotPhase::Climb);
        return;
    }
    case PilotPhase::Climb:
    case PilotPhase::Route: {
        if (a.state.gearLeverDown && agl > 30.0f && m_pressWait <= 0.0f) {
            in.gear = true;
            m_pressWait = 0.5f;
        }
        if (m_plan.route.empty()) {
            if (m_plan.hasArrival)
                setPhase(PilotPhase::Approach);
            else
                cruiseTo(here + d * 1000.0f, clearHeight(a.position.y), cruise);
            return;
        }
        m_leg = std::clamp(m_leg, 0, int(m_plan.route.size()) - 1);
        const Waypoint& wp = m_plan.route[size_t(m_leg)];
        // (Gathering speed off the hover, not all at once.)
        const float speed = m_phase == PilotPhase::Climb ? std::min(wp.speed, 8.0f + 1.2f * m_phaseTime) : wp.speed;
        cruiseTo(wp.at + (wp.at - here) * 10.0f, clearHeight(wp.altitude), std::min(speed, cruise * 1.1f));
        if (m_phase == PilotPhase::Climb && m_phaseTime > 40.0f)
            setPhase(PilotPhase::Route);
        // Reached: over it, or gone by it (a strong tailwind can carry it wide: it doesn't circle back for a view
        // it has had), or blown well past what it had made good on this leg.
        const float togo = glm::length(wp.at - here);
        m_legBest = std::min(m_legBest, togo);
        if (togo < 400.0f || (togo < 1500.0f && glm::dot(wp.at - here, vh) < 0.0f) || togo > m_legBest + 3000.0f) {
            m_legBest = 1e9f;
            m_reached = m_leg;
            ++m_leg;
            if (m_leg >= int(m_plan.route.size())) {
                m_leg = 0;
                if (m_plan.hasArrival && (!m_plan.repeat || m_landWanted)) {
                    m_landWanted = true; // (the route's done: handed back on the approach, it lands, not round again)
                    setPhase(PilotPhase::Approach);
                }
            }
        }
        return;
    }
    case PilotPhase::Approach: {
        // Slowing down a steady path toward the spot, the height coming off with the distance; to a hover just
        // over it.
        const glm::vec2 pad = xz(m_plan.arrival.start);
        const float padY = ground ? ground(pad.x, pad.y) : groundY;
        const glm::vec2 to = pad - here;
        const float dist = glm::length(to);
        const glm::vec2 dir = dist > 1.0f ? to / dist : d;
        const float speed = std::min({cruise, std::sqrt(2.0f * 0.9f * dist), 0.35f * dist});
        moveAt(dir * speed, 0.0f);
        const float wantHeading = dist > 80.0f ? headingOf(dir) : headingOf(m_plan.arrival.dir());
        headTo(wantHeading);
        const float hoverAt = padY + m_gearHeight + 8.0f;
        const float wantY = std::max(hoverAt + std::min(dist * 0.12f, 400.0f), dist > 500.0f ? clearHeight(hoverAt) : hoverAt);
        climbAt(std::clamp(0.1f * (wantY - a.position.y), -5.0f, 4.0f));
        if (!a.state.gearLeverDown && dist < 1500.0f && m_pressWait <= 0.0f) {
            in.gear = true;
            m_pressWait = 0.5f;
        }
        if (dist < 2.5f && glm::length(vh) < 1.0f && std::abs(a.position.y - hoverAt) < 3.0f)
            setPhase(PilotPhase::Flare);
        return;
    }
    case PilotPhase::Flare: {
        // Settling straight down onto the spot.
        const glm::vec2 pad = xz(m_plan.arrival.start);
        glm::vec2 want = (pad - here) * 0.4f;
        if (glm::length(want) > 1.5f)
            want *= 1.5f / glm::length(want);
        moveAt(want, 0.0f);
        headTo(headingOf(m_plan.arrival.dir()));
        climbAt(-std::clamp(0.25f * agl, 0.5f, 1.5f));
        if (a.state.onGround)
            setPhase(PilotPhase::Rollout);
        return;
    }
    case PilotPhase::Rollout:
    default: {
        // Down: collective right down, brakes on, the rotor left to run down once it's parked.
        in.throttleIdle = true;
        in.brakes = 1.0f;
        attitude(pitchOf(a), 0.0f);
        if (m_phase == PilotPhase::Rollout && m_phaseTime > 3.0f)
            setPhase(PilotPhase::Parked);
        if (m_phase == PilotPhase::Parked && !a.state.parkingBrake && m_pressWait <= 0.0f && a.speed() < 0.3f) {
            in.parkingBrake = true;
            m_pressWait = 0.5f;
        }
        return;
    }
    }
}

void Pilot::stepAirship(const Aircraft& a, const FlightSpec& spec, const std::function<float(float, float)>& ground,
                        float groundY, float agl, float dt, FlightInput& in)
{
    const glm::vec2 here = xz(a.position);
    const glm::vec2 vh = xz(a.velocity);
    const float heading = headingOf(a);
    const glm::vec3 w = glm::inverse(a.rotation) * a.angularVelocity;
    const float q = -w.x, r = -w.y; // pitch up, yaw right rates
    const glm::vec2 fwd(nose(a).x, nose(a).z);
    const glm::vec2 d = glm::length(fwd) > 1e-3f ? glm::normalize(fwd) : glm::vec2(0.0f, 1.0f);
    const float along = glm::dot(vh, d); // speed over the ground, ahead
    // The inner loops: the rudders a heading, the elevator wheel a pitch (the gas holds it level; the elevators
    // only work with air over them), the throttles a speed.
    auto headTo = [&](float want) { in.yaw = std::clamp(2.5f * wrap(want - heading) - 10.0f * r, -1.0f, 1.0f); };
    auto pitchHold = [&](float want) {
        const float e = want - pitchOf(a);
        if (!a.state.onGround)
            m_pitchIntegral = std::clamp(m_pitchIntegral + 0.3f * e * dt, -0.6f, 0.6f);
        in.pitch = std::clamp(4.0f * e - 8.0f * q + m_pitchIntegral, -1.0f, 1.0f);
    };
    auto speedHold = [&](float want) {
        const float e = want - a.state.airspeed;
        m_leverTrim = std::clamp(m_leverTrim + 0.015f * e * dt, 0.0f, 1.0f);
        const float lever = std::clamp(m_leverTrim + 0.25f * e, 0.0f, 1.0f);
        in.throttle = std::clamp((lever - a.state.throttleLever) * 6.0f, -1.0f, 1.0f);
        // Too fast with the throttles closed: the propellers into reverse pitch (as blimp pilots slow down).
        if (e < -1.0f && a.state.throttleLever < 0.05f)
            in.reverse = true;
    };
    // A height by the nose: up or down with the hull's lift and the propellers' pull (gentler with someone up
    // and about in the gondola).
    const float most = gentle ? 0.12f : 0.3f;
    auto heightHold = [&](float want) {
        const float e = want - a.position.y;
        pitchHold(std::clamp(0.012f * e - 0.06f * a.velocity.y, -most * 0.7f, most));
    };
    auto clearHeight = [&](float want) {
        float top = groundY;
        const glm::vec2 v = glm::length(vh) > 1.0f ? glm::normalize(vh) : d;
        if (ground)
            for (int i = 1; i <= 6; ++i) {
                const glm::vec2 at = here + v * (150.0f * float(i));
                top = std::max(top, ground(at.x, at.y));
            }
        return std::max(want, top + 120.0f);
    };
    const float cruise = std::max(spec.cruiseSpeed, 5.0f);
    switch (m_phase) {
    case PilotPhase::Off:
        return;
    case PilotPhase::LineUp: {
        // Cast off (the mast lets go as the crew takes over), the engines warming at a fast idle, brake off.
        in.throttle = a.state.throttleLever < 0.3f ? 1.0f : 0.0f;
        headTo(heading);
        if (a.state.parkingBrake && m_pressWait <= 0.0f) {
            in.parkingBrake = true;
            m_pressWait = 0.5f;
        }
        if (m_phaseTime > 4.0f && !a.state.parkingBrake)
            setPhase(PilotPhase::TakeoffRoll);
        return;
    }
    case PilotPhase::TakeoffRoll: {
        // Full power, the elevator wheel back: it walks off its wheel and climbs away nose-up.
        in.throttleFull = true;
        headTo(heading);
        pitchHold(gentle ? 0.12f : 0.22f);
        if (agl > 40.0f)
            setPhase(PilotPhase::Climb);
        return;
    }
    case PilotPhase::Climb:
    case PilotPhase::Route: {
        if (m_plan.route.empty()) {
            if (m_plan.hasArrival)
                setPhase(PilotPhase::Approach);
            else
                headTo(heading), heightHold(clearHeight(a.position.y)), speedHold(cruise);
            return;
        }
        m_leg = std::clamp(m_leg, 0, int(m_plan.route.size()) - 1);
        const Waypoint& wp = m_plan.route[size_t(m_leg)];
        const float togo = glm::length(wp.at - here);
        // Against a headwind it can't beat (the wind grows with height, and a blimp makes 13 m/s): the
        // propellers flat out, and down where the wind is lighter, as low as the ground (or the towers) allow.
        const float headway = togo > 1.0f ? glm::dot(vh, (wp.at - here) / togo) : 0.0f;
        m_windLow = std::clamp(m_windLow + (headway < 4.0f ? 1.0f : -0.5f) * dt / 60.0f, 0.0f, 1.0f);
        const float lowest = clearHeight(std::max(wp.lowest, groundY + 130.0f));
        headTo(headingOf(wp.at - here));
        heightHold(clearHeight(glm::mix(wp.altitude, std::min(lowest, wp.altitude), m_windLow)));
        speedHold(m_windLow > 0.2f ? cruise * 1.6f : std::min(wp.speed, cruise * 1.3f));
        if (m_phase == PilotPhase::Climb && m_phaseTime > 30.0f)
            setPhase(PilotPhase::Route);
        // No nearer in ten minutes: on to the next stop (the wind has the last word with an airship).
        if (togo < m_legBest - 50.0f)
            m_legBest = togo, m_legStuck = 0.0f;
        else
            m_legStuck += dt;
        const bool givenUp = m_legStuck > 600.0f;
        if (togo < 250.0f || givenUp) {
            m_legBest = 1e9f;
            m_legStuck = 0.0f;
            m_reached = m_leg;
            ++m_leg;
            if (m_leg >= int(m_plan.route.size())) {
                m_leg = 0;
                if (m_plan.hasArrival && (!m_plan.repeat || m_landWanted)) {
                    m_landWanted = true; // (the route's done: handed back on the approach, it lands, not round again)
                    setPhase(PilotPhase::Approach);
                }
            }
        }
        return;
    }
    case PilotPhase::Approach:
    case PilotPhase::Flare: {
        // A long, slow, shallow approach straight at the spot, the speed coming off with the distance; the last
        // stretch low and slow, nose a little up, onto the wheel.
        const glm::vec2 spot = xz(m_plan.arrival.start);
        const float padY = ground ? ground(spot.x, spot.y) : groundY;
        const float wheelY = padY + m_gearHeight;
        // With a final line (700 m for the tours): first to a point that far short of the spot on the line it lands
        // along (the arrival's start to end), then straight in down that line; not straight at the spot from
        // wherever the tour ended, low over whatever is in the way (it came down among the terminal's piers).
        const glm::vec2 alongLine = xz(m_plan.arrival.end) - spot;
        const glm::vec2 into = glm::length(alongLine) > 1.0f ? glm::normalize(alongLine) : glm::vec2(1.0f, 0.0f);
        const float line = m_plan.finalLine;
        const glm::vec2 entry = spot - into * line;
        if (!m_onFinal && m_phase == PilotPhase::Approach &&
            (line <= 0.0f || glm::length(entry - here) < 150.0f || (glm::dot(spot - here, into) > 0.0f && glm::length(spot - here) < line &&
                                                    std::abs(glm::dot(spot - here, glm::vec2(-into.y, into.x))) < 60.0f)))
            m_onFinal = true;
        const bool toEntry = !m_onFinal && m_phase == PilotPhase::Approach;
        const glm::vec2 pad = toEntry ? entry : spot;
        const glm::vec2 to = pad - here;
        const float dist = glm::length(to);
        const float distSpot = toEntry ? dist + line : dist;
        headTo(dist > 15.0f ? headingOf(to) : heading);
        // (Into a wind it can't beat at the cruise: flat out till it's close.)
        const float headway = dist > 1.0f ? glm::dot(vh, to / dist) : 0.0f;
        m_windLow = std::clamp(m_windLow + (headway < 4.0f && distSpot > 600.0f ? 1.0f : -0.5f) * dt / 60.0f, 0.0f, 1.0f);
        // (On a tour's final line, at the cruise till the last 150 m: slower, a heavy ship's nose can't hold it up,
        // and it sank onto the ground short.)
        const float speed = std::clamp(std::max(2.5f + 0.012f * distSpot, line > 0.0f && distSpot > 150.0f ? cruise : 0.0f), 2.5f,
                                       m_windLow > 0.2f && distSpot > 600.0f ? cruise * 1.6f : cruise);
        speedHold(speed);
        // Down short of the spot (heavy, slow, pushed down by the wind): rolled the rest of the way on its wheel at
        // a walking pace, as the ground crew would walk it in. (It sat 185 m short for hours, throttles closed
        // for the airspeed the wind gave it.)
        // (Down and going nowhere for a minute and a half, the wind holding it: that's where it lands, if it's on the
        // airfield; the ground crew walks it to the mast from there.)
        if (a.state.onGround && along < 0.3f)
            m_legStuck += dt;
        else
            m_legStuck = 0.0f;
        if (a.state.onGround && m_legStuck > 90.0f && (!m_plan.arrivalInside || m_plan.arrivalInside(here))) {
            setPhase(PilotPhase::Rollout);
            return;
        }
        if (a.state.onGround && dist > 12.0f) {
            const float wantGs = std::clamp(0.5f + dist * 0.03f, 0.5f, 3.0f);
            m_leverTrim = std::clamp(m_leverTrim + 0.05f * (wantGs - along) * dt, 0.0f, 0.8f);
            const float lever = std::clamp(m_leverTrim + 0.2f * (wantGs - along), 0.0f, 0.8f);
            in.throttle = std::clamp((lever - a.state.throttleLever) * 6.0f, -1.0f, 1.0f);
            pitchHold(0.03f);
            return;
        }
        if (m_phase == PilotPhase::Approach) {
            // (No higher than 250 m over the spot, however far: blown back, it climbed with the distance into
            // still stronger wind, and was carried off the map.)
            const float wantY = toEntry ? std::max(wheelY + 120.0f, clearHeight(wheelY))
                                        : std::max(wheelY + 6.0f + std::min(dist * 0.07f, 250.0f), dist > 600.0f ? clearHeight(wheelY) : wheelY);
            const float e = std::min(wantY, a.position.y + 40.0f) - a.position.y;
            pitchHold(std::clamp(0.012f * e - 0.06f * a.velocity.y, -0.1f, most));
            if (!toEntry && dist < 90.0f)
                setPhase(PilotPhase::Flare);
        } else {
            // (Down the last few metres at a walking pace, the nose up for what lift there is.)
            pitchHold(agl > 3.0f ? 0.04f : 0.08f);
            if (dist < 10.0f && along > 1.0f) {
                in.throttle = -1.0f;
                in.reverse = a.state.throttleLever < 0.05f;
            }
        }
        if (a.state.onGround && a.sinceGround == 0.0f && m_phase == PilotPhase::Flare)
            setPhase(PilotPhase::Rollout);
        return;
    }
    case PilotPhase::Rollout:
    default: {
        // On the wheel: propellers reversed until it's stopped, then the throttles closed and the brake on; the
        // ground crew walks it onto the mast.
        headTo(heading);
        const bool moving = along > 0.4f;
        if (moving && m_phase == PilotPhase::Rollout) {
            in.throttle = -1.0f;
            in.reverse = a.state.throttleLever < 0.05f;
        } else {
            in.throttleIdle = true;
            in.brakes = 1.0f;
        }
        if (m_phase == PilotPhase::Rollout && !moving && a.speed() < 0.6f && m_phaseTime > 3.0f)
            setPhase(PilotPhase::Parked);
        if (m_phase == PilotPhase::Parked && !a.state.parkingBrake && m_pressWait <= 0.0f) {
            in.parkingBrake = true;
            m_pressWait = 0.5f;
        }
        return;
    }
    }
}

} // namespace sandbox::aircraft
