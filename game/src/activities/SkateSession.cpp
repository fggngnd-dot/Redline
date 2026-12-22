#include "activities/SkateSession.h"

#include "Player.h"
#include "Simulation.h"
#include "places/PlaceSystem.h"

#include <redline/physics/Humanoid.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>

namespace sandbox::activities {

namespace {
constexpr float kPi = 3.14159265f;
constexpr float kDeckTop = 0.11f; // wheels, trucks and deck: the griptape's height over the ground
// Where you start: on the far quarter pipe's back deck, nose toward the coping (roll forward to drop in).
const glm::vec2 kDropIn{18.0f, kSkateD - 2.2f};
constexpr float kDropInHeading = kPi;

std::string thousands(int v)
{
    std::string s = std::to_string(std::abs(v));
    for (int i = int(s.size()) - 3; i > 0; i -= 3)
        s.insert(size_t(i), ",");
    return (v < 0 ? "-" : "") + s;
}

float smooth(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
} // namespace

int SkateSession::takeCash()
{
    const int c = m_cashOut;
    m_cashOut = 0;
    return c;
}

std::vector<SkateSound> SkateSession::takeSounds()
{
    std::vector<SkateSound> s;
    s.swap(m_sounds);
    return s;
}

void SkateSession::say(const std::string& text, float now)
{
    m_line = text;
    m_lineTime = now;
}

glm::vec3 SkateSession::toWorld(glm::vec2 p, float z) const { return m_origin + m_ax * p.x + m_ay * p.y + glm::vec3(0.0f, z, 0.0f); }
glm::vec3 SkateSession::worldDir(glm::vec3 d) const { return m_ax * d.x + m_ay * d.y + glm::vec3(0.0f, d.z, 0.0f); }

glm::vec3 SkateSession::boardPosition() const
{
    const glm::vec3 p = m_board.position();
    return toWorld({p.x, p.y}, p.z);
}

glm::vec3 SkateSession::boardNose() const
{
    const float h = m_board.heading();
    glm::vec3 nose = worldDir({-std::sin(h), std::cos(h), 0.0f});
    const glm::vec3 up = worldDir(m_board.mode() == Skateboard::Mode::Rolling ? m_board.normal() : glm::vec3(0, 0, 1));
    nose = glm::normalize(nose - up * glm::dot(nose, up));
    return nose;
}

glm::vec3 SkateSession::boardUp() const
{
    glm::vec3 up = glm::normalize(worldDir(m_board.mode() == Skateboard::Mode::Rolling ? m_board.normal() : glm::vec3(0, 0, 1)));
    const float flip = m_board.flipAngle();
    if (flip != 0.0f)
        up = glm::angleAxis(flip, boardNose()) * up;
    if (m_board.mode() == Skateboard::Mode::Bail) {
        // Kicked out from under him: it skitters off upside down, and he grabs it back as he gets up.
        const float t = m_board.bailTime();
        const float over = t < 1.0f ? std::min(1.0f, t * 3.0f) : 1.0f - smooth((t - 1.0f) / 0.5f);
        up = glm::angleAxis(over * kPi, boardNose()) * up;
    }
    return up;
}

bool SkateSession::findPlaza(const Simulation& sim, const PlaceSystem& places)
{
    const glm::vec3 me = sim.player().feet();
    const PlaceState* best = nullptr;
    float bestD = m_anywhere ? 1e9f : 80.0f;
    for (const PlaceState& p : places.places())
        for (const Spot& s : p.design.spots)
            if (s.kind == SpotKind::SkatePark && s.index == 0) {
                const float d = glm::length(glm::vec2(s.position.x - me.x, s.position.z - me.z));
                if (d < bestD && (m_anywhere || std::abs(s.position.y - me.y) < 4.0f)) {
                    bestD = d;
                    best = &p;
                }
            }
    if (!best)
        return false;
    glm::vec3 pts[4]{};
    int found = 0;
    for (const Spot& s : best->design.spots)
        if (s.kind == SpotKind::SkatePark && s.index >= 0 && s.index < 4) {
            pts[s.index] = s.position;
            found |= 1 << s.index;
        }
    if (found != 15)
        return false;
    m_shop = pts[0];
    m_origin = pts[1];
    m_ax = glm::normalize(pts[2] - pts[1]);
    m_ay = glm::normalize(pts[3] - pts[1]);
    return true;
}

void SkateSession::start(Simulation& sim, bool paid)
{
    if (paid) {
        m_cashOut -= kRent;
        m_rented = true;
    }
    m_board.place(kDropIn, kDropInHeading);
    m_travel = boardNose();
    m_travel.y = 0.0f;
    m_travel = glm::normalize(m_travel);
    m_riding = true;
    m_frozen = false;
    m_pushPhase = m_pushBlend = 0.0f;
    sim.player().enterCar();
    poseTeo(sim, SkateInput{}, 0.0f);
}

void SkateSession::stop(Simulation& sim)
{
    // Off the board where he is, facing the way it pointed; the board goes back under his arm (to the shop).
    const glm::vec3 at = boardPosition();
    const glm::vec3 n = boardNose();
    sim.player().exitCar(at, std::atan2(n.x, n.z), glm::vec3(0.0f));
    m_riding = false;
    m_frozen = false;
}

void SkateSession::handle(const std::vector<SkateEvent>& ev, float now)
{
    for (const SkateEvent& e : ev) {
        const glm::vec3 at = toWorld({e.at.x, e.at.y}, e.at.z);
        switch (e.kind) {
        case SkateEvent::Pop: m_sounds.push_back({SkateSound::Kind::Pop, at, 0.6f + 0.4f * e.strength}); break;
        case SkateEvent::Roll: m_sounds.push_back({SkateSound::Kind::Land, at, 0.4f + 0.6f * e.strength}); break;
        case SkateEvent::Push: m_sounds.push_back({SkateSound::Kind::Push, at, e.strength}); break;
        case SkateEvent::GrindStart: m_sounds.push_back({SkateSound::Kind::Lock, at, 1.0f}); break;
        case SkateEvent::Land:
        case SkateEvent::GrindEnd:
            m_lastTrick = e.trick + "  " + thousands(e.points);
            m_lastTrickAt = now;
            break;
        case SkateEvent::Bail:
            m_sounds.push_back({SkateSound::Kind::Bail, at, 0.5f + 0.5f * e.strength});
            say(e.trick, now);
            m_lastTrick.clear();
            break;
        case SkateEvent::Combo: {
            m_session += e.points;
            m_lastCombo = e.trick;
            m_lastComboPoints = e.points;
            m_lastComboAt = now;
            if (e.points > m_best)
                m_best = e.points;
            if (e.points > kRecord && !m_beaten) {
                m_beaten = true;
                m_cashOut += kPrize;
                say("The kids on the deck lose it. Wheel Bite's guy waves you over: $" + std::to_string(kPrize) +
                        " flow money, and your name goes on the board.",
                    now);
            }
            break;
        }
        default: break;
        }
    }
}

// Teo on the board: a regular stance (left foot at the nose), chest to the board's right, knees soft;
// a push with the back foot, the crouch before a pop, the tuck in the air, a lean into carves; the slam.
void SkateSession::poseTeo(Simulation& sim, const SkateInput& in, float dt)
{
    using namespace redline::physics;
    const Skateboard& b = m_board;
    const glm::vec3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
    const Skateboard::Mode mode = b.mode();
    const bool rolling = mode == Skateboard::Mode::Rolling;
    const bool air = mode == Skateboard::Mode::Air;
    // Pushing shows while the push is held on the flat below pushing pace.
    const bool pushing = rolling && in.push > 0.0f && !in.crouch && b.normal().z > 0.97f && std::abs(b.speed()) < 5.0f;
    m_pushBlend += ((pushing ? 1.0f : 0.0f) - m_pushBlend) * std::min(1.0f, dt * 6.0f);
    if (pushing)
        m_pushPhase = std::fmod(m_pushPhase + dt / 0.55f, 1.0f);
    const float wantCrouch = air ? 0.85f : mode == Skateboard::Mode::Grind ? 0.45f : std::max(b.crouch(), 0.12f);
    m_crouchShown += (wantCrouch - m_crouchShown) * std::min(1.0f, dt * 12.0f);
    if (dt <= 0.0f)
        m_crouchShown = wantCrouch;

    const glm::vec3 up = glm::normalize(worldDir(rolling ? b.normal() : glm::vec3(0, 0, 1)));
    const glm::vec3 nose = boardNose();
    const glm::vec3 right = glm::normalize(glm::cross(nose, up));
    glm::quat rot = glm::quat_cast(glm::mat3(glm::cross(up, right), up, right)); // body faces the board's right: +X (left) is the nose
    const float hip = sim.player().hipHeight();
    const float legSeg = hip * 0.5f;

    HumanoidPose p;
    // The legs: feet ~0.48 m apart over the bolts, knees bent by the crouch.
    const float bend = glm::radians(14.0f + 52.0f * m_crouchShown);
    const float spread = glm::radians(10.0f);
    const float lean = b.carveLean() * (rolling ? 0.22f : 0.0f) * std::clamp(std::abs(b.speed()) / 3.0f, 0.0f, 1.0f);
    float thighL = -bend, shinL = 2.0f * bend, thighR = -bend, shinR = 2.0f * bend;
    float thighRSide = -spread, thighLSide = spread;
    // A push: the front knee takes the weight, the back foot comes off, plants beside the board and drives back.
    const float ph = m_pushPhase * 2.0f * kPi;
    const float push = m_pushBlend;
    thighL = glm::mix(thighL, glm::radians(-38.0f), push);
    shinL = glm::mix(shinL, glm::radians(62.0f), push);
    thighRSide = glm::mix(thighRSide, glm::radians(-14.0f - 26.0f * (0.5f + 0.5f * std::sin(ph))), push);
    thighR = glm::mix(thighR, glm::radians(-8.0f), push);
    shinR = glm::mix(shinR, glm::radians(8.0f + 30.0f * std::max(0.0f, std::cos(ph))), push);
    p.local[ThighL] = glm::angleAxis(thighL, X) * glm::angleAxis(thighLSide, Z);
    p.local[ThighR] = glm::angleAxis(thighR, X) * glm::angleAxis(thighRSide, Z);
    p.local[ShinL] = glm::angleAxis(shinL, X);
    p.local[ShinR] = glm::angleAxis(shinR, X);
    // Feet flat on the grip, across the board (the way the chest faces), the front one angled a little toward the nose.
    p.local[FootL] = glm::angleAxis(-(shinL + thighL), X) * glm::angleAxis(glm::radians(15.0f), Y);
    p.local[FootR] = glm::angleAxis(-(shinR + thighR) * (1.0f - push), X) * glm::angleAxis(glm::radians(-50.0f) * push, Y);
    // The trunk: a forward lean with the crouch, turned toward the nose while pushing, into a carve.
    p.local[Spine] = glm::angleAxis(glm::radians(8.0f) + bend * 0.45f, X) * glm::angleAxis(glm::radians(35.0f) * push, Y) *
                     glm::angleAxis(-lean, Z);
    p.local[Chest] = glm::angleAxis(glm::radians(4.0f), X);
    // Looking where it's going: over the front shoulder (the tail's shoulder rolling fakie).
    const float look = b.fakie() ? -1.0f : 1.0f;
    p.local[Head] = glm::angleAxis(glm::radians(58.0f) * look * (1.0f - push * 0.5f), Y) * glm::angleAxis(-bend * 0.35f, X);
    // Arms out for balance, higher in the air and on a rail.
    const float armsUp = air ? 0.75f : mode == Skateboard::Mode::Grind ? 1.0f : 0.25f + 0.4f * std::abs(b.carveLean());
    p.local[UpperArmL] = glm::angleAxis(glm::radians(-10.0f), X) * glm::angleAxis(glm::radians(18.0f + 55.0f * armsUp), Z);
    p.local[UpperArmR] = glm::angleAxis(glm::radians(-10.0f - 20.0f * push * std::sin(ph)), X) * glm::angleAxis(glm::radians(-18.0f - 55.0f * armsUp), Z);
    p.local[ForeArmL] = glm::angleAxis(glm::radians(-25.0f), X);
    p.local[ForeArmR] = glm::angleAxis(glm::radians(-25.0f), X);
    // How high the hips are: the front leg's reach (the one standing on the board while pushing).
    const float reach = legSeg * std::cos(-thighL) + legSeg * std::cos(shinL + thighL);
    glm::vec3 hips = boardPosition() + up * (kDeckTop + reach * std::cos(spread));

    if (mode == Skateboard::Mode::Bail) {
        // The slam: thrown over the front, down on the hip and shoulder, a slide, a roll onto the back, then up.
        const float t = b.bailTime();
        const glm::vec2 d2 = b.bailDirection();
        const glm::vec3 throwDir = glm::normalize(worldDir({d2.x, d2.y, 0.0f}));
        const glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), throwDir));
        // Down on his back, rolled across the line he was going (a slam ends sideways, sliding on hip and shoulder).
        const glm::vec3 skyward(0.0f, 1.0f, 0.0f);
        const glm::quat lying = glm::quat_cast(glm::mat3(glm::cross(side, skyward), side, skyward));
        const float down = t < 0.45f ? smooth(t / 0.45f) : t < 1.05f ? 1.0f : 1.0f - smooth((t - 1.05f) / 0.55f);
        rot = glm::slerp(rot, lying, down);
        const glm::vec3 ground = boardPosition();
        const glm::vec3 standHips = ground + glm::vec3(0.0f, kDeckTop + reach, 0.0f);
        const glm::vec3 lyingHips = ground + glm::vec3(0.0f, 0.14f, 0.0f) - side * 0.35f;
        hips = glm::mix(standHips, lyingHips, down);
        // Limbs: arms flung out, knees up as he lands, then curled to get up.
        const float flail = std::sin(t * 17.0f) * (t < 0.5f ? 0.5f : 0.08f);
        p.local[UpperArmL] = glm::angleAxis(glm::radians(-70.0f) + flail, X) * glm::angleAxis(glm::radians(55.0f), Z);
        p.local[UpperArmR] = glm::angleAxis(glm::radians(-80.0f) - flail, X) * glm::angleAxis(glm::radians(-50.0f), Z);
        p.local[ForeArmL] = p.local[ForeArmR] = glm::angleAxis(glm::radians(-35.0f), X);
        const float knees = t < 1.05f ? 0.6f : 0.6f + 0.4f * smooth((t - 1.05f) / 0.3f) - 0.9f * smooth((t - 1.35f) / 0.25f);
        p.local[ThighL] = glm::angleAxis(glm::radians(-70.0f) * knees, X) * glm::angleAxis(glm::radians(12.0f), Z);
        p.local[ThighR] = glm::angleAxis(glm::radians(-40.0f) * knees, X) * glm::angleAxis(glm::radians(-12.0f), Z);
        p.local[ShinL] = glm::angleAxis(glm::radians(100.0f) * knees, X);
        p.local[ShinR] = glm::angleAxis(glm::radians(70.0f) * knees, X);
        p.local[FootL] = p.local[FootR] = glm::quat(1, 0, 0, 0);
        p.local[Spine] = glm::angleAxis(glm::radians(25.0f) * down, X);
        p.local[Head] = glm::angleAxis(glm::radians(30.0f) * down, X);
    }
    sim.player().holdPose(p, hips - rot * glm::vec3(0.0f, hip, 0.0f), rot);
}

void SkateSession::demo(Simulation& sim, const PlaceSystem& places, int line, float seconds)
{
    m_anywhere = true;
    m_hasPlaza = findPlaza(sim, places);
    m_anywhere = false;
    if (!m_hasPlaza)
        return;
    start(sim, false);
    glm::vec2 at = kDropIn;
    float heading = kDropInHeading;
    switch (line) {
    case 0: at = {18.0f, 5.0f}, heading = 0.0f; break;  // cruising down the middle toward the funbox
    case 1: at = {10.0f, 6.0f}, heading = 0.0f; break;  // a kickflip on the flat
    case 2: at = {6.75f, 5.0f}, heading = 0.0f; break;  // a 50-50 down the rail
    case 3: break;                                      // drop in, pump, air the near quarter
    case 4: at = {10.0f, 6.0f}, heading = 0.0f; break;  // a spin landed sideways
    default: break;
    }
    m_board.place(at, heading);
    if (seconds <= 0.0f) {
        static const float kMoment[] = {2.68f, 2.68f, 3.02f, 5.32f, 3.62f}; // on the funbox, mid-flip, on the rail, at the air's peak, mid-slam
        seconds = kMoment[std::clamp(line, 0, 4)];
    }
    const float h = 1.0f / 60.0f;
    int f = 0;
    for (float t = 0.0f; t < seconds; t += h, ++f) {
        SkateKeys k;
        switch (line) {
        case 0: k.push = f < 150 ? 1.0f : 0.0f; k.carve = f > 60 && f < 90 ? 0.3f : 0.0f; break;
        case 1: k.push = f < 120 ? 1.0f : 0.0f; k.crouch = f >= 130 && f < 150; k.flip = f == 152; break;
        case 2: k.push = f < 100 ? 1.0f : 0.0f; k.crouch = f >= 110 && f < 130; break;
        case 3: k.push = (f < 40 || (f >= 245 && f < 290)) ? 1.0f : 0.0f; k.crouch = f >= 60 && f < 75; break; // pump the far transition
        case 4: k.push = f < 120 ? 1.0f : 0.0f; k.crouch = f >= 130 && f < 150; k.carve = f > 150 && f < 172 ? 1.0f : 0.0f; break;
        default: break;
        }
        update(sim, places, k, 1000, h);
    }
    m_frozen = true; // hold the moment for the screenshot
    m_sounds.clear();
}

void SkateSession::update(Simulation& sim, const PlaceSystem& places, const SkateKeys& keys, int cash, float dt)
{
    m_prompt.clear();
    if (m_sounds.size() > 24)
        m_sounds.clear();
    const float now = float(sim.time());
    if (!m_riding) {
        m_hasPlaza = findPlaza(sim, places);
        if (!m_hasPlaza)
            return;
        const glm::vec3 me = sim.player().feet();
        const bool atShop = glm::length(glm::vec2(me.x - m_shop.x, me.z - m_shop.z)) < 1.8f && !sim.playerCar();
        if (!atShop)
            return;
        m_prompt = m_rented ? "E: take the board back out" : "E: rent a board, $" + std::to_string(kRent) + " (all day)";
        if (keys.act) {
            if (!m_rented && cash < kRent) {
                say("Five bucks, man. Boards don't grow on trees. Well. They kind of do.", now);
            } else {
                start(sim, !m_rented);
                say(m_session == 0 ? "Soft wheels, loose trucks, somebody's name scratched off the bottom. Drop in off the far deck."
                                   : "Back at it. Drop in off the far deck.",
                    now);
            }
        }
        return;
    }
    const bool anyKey = keys.act || keys.leave || keys.push > 0.0f || keys.brake > 0.0f || keys.carve != 0.0f || keys.crouch || keys.flip;
    if (m_frozen) {
        if (!anyKey) {
            poseTeo(sim, SkateInput{}, 0.0f);
            return;
        }
        m_frozen = false;
    }
    if (keys.leave && m_board.mode() == Skateboard::Mode::Rolling) {
        stop(sim);
        say(m_best > 0 ? "Board back over the counter. Best combo today: " + thousands(m_best) + "." : "Board back over the counter.", now);
        return;
    }
    SkateInput in;
    in.push = keys.push;
    in.brake = keys.brake;
    in.carve = keys.carve;
    in.crouch = keys.crouch;
    in.flip = keys.flip;
    handle(m_board.step(in, dt), now);
    if (m_board.mode() == Skateboard::Mode::Rolling || m_board.mode() == Skateboard::Mode::Grind) {
        glm::vec3 v = worldDir(m_board.velocity());
        v.y = 0.0f;
        if (glm::length(v) > 0.6f)
            m_travel = glm::normalize(v);
    }
    poseTeo(sim, in, dt);
    switch (m_board.mode()) {
    case Skateboard::Mode::Rolling: m_prompt = "W push  S drag  A/D carve  Space ollie  F off"; break;
    case Skateboard::Mode::Air: m_prompt = "A/D spin  Q kickflip"; break;
    case Skateboard::Mode::Grind: m_prompt = "Space: ollie out"; break;
    case Skateboard::Mode::Bail: break;
    }
}

} // namespace sandbox::activities
