#include "activities/Raceway.h"

#include "Player.h"

#include <redline/physics/Humanoid.h>
#include "Simulation.h"
#include "places/PlaceSystem.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::activities {

namespace {
// The regulars: the evening crowd who rent a kart most weeks. First names and nicknames only.
const char* const kRegulars[] = {"Dee", "Big Lou", "Hector", "Tamsin", "Gus", "Priya", "Wendell", "Junie", "Ozzie", "Nadia", "Rollo", "Kit"};
constexpr int kRegularCount = int(sizeof(kRegulars) / sizeof(kRegulars[0]));
constexpr int kTeoSlot = 4; // fifth on the grid

uint32_t nextRand(uint32_t& s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}
float unit(uint32_t& s) { return float(nextRand(s) & 0xffffff) / float(0x1000000); }

std::string lapText(float t)
{
    char b[24];
    std::snprintf(b, sizeof b, "%.2f", t);
    return b;
}
} // namespace

int Raceway::takeCash()
{
    const int c = m_cashOut;
    m_cashOut = 0;
    return c;
}

std::vector<RacewaySound> Raceway::takeSounds()
{
    std::vector<RacewaySound> s;
    s.swap(m_sounds);
    return s;
}

void Raceway::say(const std::string& text, float now)
{
    m_line = text;
    m_lineTime = now;
}

glm::vec3 Raceway::toWorld(glm::vec2 p, float y) const { return m_origin + m_ax * p.x + m_ay * p.y + glm::vec3(0.0f, y, 0.0f); }
glm::vec3 Raceway::worldDir(glm::vec2 d) const { return m_ax * d.x + m_ay * d.y; }

std::vector<std::pair<glm::vec3, glm::vec3>> Raceway::pitKarts() const
{
    // Nose-in to the pit wall beside the booth, side by side.
    std::vector<std::pair<glm::vec3, glm::vec3>> out;
    for (int k = 0; k < 4; ++k)
        out.push_back({toWorld({31.0f + 1.5f * float(k), 11.2f}), worldDir({0.0f, 1.0f})});
    return out;
}

int Raceway::lightsOn() const
{
    if (m_phase != Phase::Grid)
        return 0;
    return std::clamp(int(m_phaseTime - 2.0f) + 1, 0, 5) * (m_phaseTime >= 2.0f ? 1 : 0);
}

int Raceway::position() const
{
    if (!m_results.empty())
        for (size_t i = 0; i < m_results.size(); ++i)
            if (m_results[i] == kTeo)
                return int(i) + 1;
    const std::vector<int> o = m_race.order();
    for (size_t i = 0; i < o.size(); ++i)
        if (o[i] == kTeo)
            return int(i) + 1;
    return kKarts;
}

int Raceway::lap() const { return std::clamp(m_race.karts()[kTeo].laps, 1, kLaps); }

void Raceway::seatTeo(Simulation& sim)
{
    const Kart& k = m_race.karts()[kTeo];
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 fwd = glm::normalize(worldDir(k.forward()));
    const glm::vec3 hips = toWorld(k.pos, 0.17f) - fwd * 0.14f;
    // A kart's seat is a laid-back shell on the floor tray: legs out almost straight to the pedals,
    // back reclined, arms bent to a small wheel at the chest. Leans into the turns.
    using namespace redline::physics;
    HumanoidPose p;
    const glm::vec3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
    const float lean = std::clamp(k.speed * k.yawRate * 0.04f, -0.25f, 0.25f) * handed(); // into the turn
    p.local[Spine] = glm::angleAxis(glm::radians(-22.0f), X) * glm::angleAxis(lean, Z);
    p.local[Chest] = glm::angleAxis(glm::radians(8.0f), X);
    p.local[Head] = glm::angleAxis(glm::radians(16.0f), X);
    p.local[ThighL] = glm::angleAxis(glm::radians(-78.0f), X) * glm::angleAxis(glm::radians(7.0f), Z);
    p.local[ThighR] = glm::angleAxis(glm::radians(-78.0f), X) * glm::angleAxis(glm::radians(-7.0f), Z);
    p.local[ShinL] = glm::angleAxis(glm::radians(18.0f + 10.0f * m_controls[kTeo].brake), X);
    p.local[ShinR] = glm::angleAxis(glm::radians(18.0f + 10.0f * m_controls[kTeo].throttle), X);
    p.local[FootL] = p.local[FootR] = glm::angleAxis(glm::radians(-10.0f), X);
    const float turn = m_steer * 0.35f; // the wheel turned: one arm up, the other down
    p.local[UpperArmL] = glm::angleAxis(glm::radians(-48.0f) - turn, X) * glm::angleAxis(glm::radians(-14.0f), Z);
    p.local[UpperArmR] = glm::angleAxis(glm::radians(-48.0f) + turn, X) * glm::angleAxis(glm::radians(14.0f), Z);
    p.local[ForeArmL] = glm::angleAxis(glm::radians(-48.0f), X) * glm::angleAxis(glm::radians(-18.0f), Z);
    p.local[ForeArmR] = glm::angleAxis(glm::radians(-48.0f), X) * glm::angleAxis(glm::radians(18.0f), Z);
    (void)Y;
    const glm::quat rot = glm::quat_cast(glm::mat3(glm::cross(up, fwd), up, fwd));
    sim.player().holdPose(p, hips - rot * glm::vec3(0.0f, sim.player().hipHeight(), 0.0f), rot);
}

void Raceway::start(Simulation& sim)
{
    m_race = KartRace(kKarts);
    // Teo goes fifth on the grid: swap kart 0 (pole) with slot 4.
    std::swap(m_race.karts()[kTeo], m_race.karts()[kTeoSlot]);
    // Five of the regulars, each with their own pace.
    std::array<int, kRegularCount> pick{};
    for (int i = 0; i < kRegularCount; ++i)
        pick[size_t(i)] = i;
    for (int i = kRegularCount - 1; i > 0; --i)
        std::swap(pick[size_t(i)], pick[size_t(nextRand(m_seed) % uint32_t(i + 1))]);
    m_names[kTeo] = "Teo";
    for (int k = 1; k < kKarts; ++k) {
        m_names[size_t(k)] = kRegulars[pick[size_t(k)]];
        m_skill[size_t(k)] = 0.35f + 0.6f * unit(m_seed);
    }
    m_skill[kTeo] = 1.0f;
    m_finishedAt.fill(-1.0f);
    m_controls.fill(KartControls{});
    m_results.clear();
    m_phase = Phase::Grid;
    m_phaseTime = 0.0f;
    m_hold = 0.2f + 1.6f * unit(m_seed); // how long the lights stay lit before they go out
    m_raceTime = m_penalty = 0.0f;
    m_lastLight = 0;
    m_flag = m_jumped = false;
    m_steer = 0.0f;
    sim.player().enterCar();
    seatTeo(sim);
}

void Raceway::finish(Simulation& sim, bool walkOff)
{
    // Out of the kart at the pit, by the booth.
    const glm::vec3 at = m_booth - m_ay * 1.2f + m_ax * 2.0f;
    const glm::vec3 face = -m_ay;
    sim.player().exitCar(at, std::atan2(face.x, face.z), glm::vec3(0.0f));
    m_phase = Phase::Away;
    (void)walkOff;
}

void Raceway::demo(Simulation& sim, const PlaceSystem& places, float seconds)
{
    m_phase = Phase::Away;
    m_anywhere = true; // the demo finds the place from anywhere in town
    update(sim, places, RacewayInput{}, 1000, 0.0f);
    m_anywhere = false;
    if (!m_hasTrack)
        return;
    start(sim); // the demo's race is on the house
    // Run it forward: the lights, then the race with Teo driving like a regular.
    const float h = 1.0f / 60.0f;
    for (float t = 0.0f; t < seconds; t += h) {
        RacewayInput in;
        if (m_phase == Phase::Racing) {
            const KartControls c = m_race.drive(kTeo, 0.9f, 11);
            in.throttle = c.throttle;
            in.brake = c.brake;
            in.steer = c.steer;
        }
        update(sim, places, in, 1000, h);
    }
    m_sounds.clear();
}

void Raceway::update(Simulation& sim, const PlaceSystem& places, const RacewayInput& in, int cash, float dt)
{
    m_prompt.clear();
    if (m_sounds.size() > 24)
        m_sounds.clear();
    const glm::vec3 me = sim.player().feet();
    if (m_phase == Phase::Away) {
        m_hasTrack = false;
        const PlaceState* best = nullptr;
        float bestD = m_anywhere ? 1e9f : 70.0f;
        for (const PlaceState& p : places.places())
            for (const Spot& s : p.design.spots)
                if (s.kind == SpotKind::KartTrack && s.index == 0) {
                    const float d = glm::length(glm::vec2(s.position.x - me.x, s.position.z - me.z));
                    if (d < bestD && (m_anywhere || std::abs(s.position.y - me.y) < 3.0f)) {
                        bestD = d;
                        best = &p;
                    }
                }
        if (!best)
            return;
        glm::vec3 pts[4]{};
        int found = 0;
        for (const Spot& s : best->design.spots)
            if (s.kind == SpotKind::KartTrack && s.index >= 0 && s.index < 4) {
                pts[s.index] = s.position;
                found |= 1 << s.index;
            }
        if (found != 15)
            return;
        m_hasTrack = true;
        m_booth = pts[0];
        m_origin = pts[1];
        m_ax = glm::normalize(pts[2] - pts[1]);
        m_ay = glm::normalize(pts[3] - pts[1]);
    }
    const float now = float(sim.time());
    switch (m_phase) {
    case Phase::Away: {
        const bool atBooth = glm::length(glm::vec2(me.x - m_booth.x, me.z - m_booth.z)) < 1.8f && !sim.playerCar();
        if (!atBooth)
            break;
        m_prompt = m_voucher ? "E: race on the house (five laps)" : "E: a five-lap race, $" + std::to_string(kPrice);
        if (in.act) {
            if (!m_voucher && cash < kPrice) {
                say("Twenty for five laps, hon. Helmet's included.", now);
            } else {
                if (m_voucher)
                    m_voucher = false;
                else
                    m_cashOut -= kPrice;
                start(sim);
                say("Helmet on, belt's a lap belt. Lights go out, you go. Don't touch the gas till then.", now);
            }
        }
        break;
    }
    case Phase::Grid:
        m_phaseTime += dt;
        if (in.leave) {
            finish(sim, true);
            break;
        }
        // Held on the brake: on the gas before the lights go out costs five seconds.
        if (in.throttle > 0.1f && m_phaseTime > 2.0f && !m_jumped) {
            m_jumped = true;
            m_penalty += 5.0f;
            say("Jump start. Five seconds on your time.", now);
        }
        if (lightsOn() > m_lastLight) {
            m_lastLight = lightsOn();
            m_sounds.push_back({RacewaySound::Kind::Light, toWorld(m_race.track().at(1.0f), 3.3f), 1.0f});
        }
        if (m_phaseTime > 7.0f + m_hold) {
            m_phase = Phase::Racing;
            m_raceTime = 0.0f;
            m_sounds.push_back({RacewaySound::Kind::Go, toWorld(m_race.track().at(1.0f), 3.3f), 1.0f});
        }
        m_prompt = "W: gas  S: brake  A/D: steer  F: out of the kart";
        seatTeo(sim);
        break;
    case Phase::Racing:
        stepRace(sim, in, dt);
        break;
    case Phase::Results:
        m_phaseTime += dt;
        m_prompt = "E / F: out of the kart";
        // Everyone still out there carries on round to the line.
        stepRace(sim, RacewayInput{}, dt);
        if (m_phase == Phase::Results && (in.act || in.leave || m_phaseTime > 25.0f))
            finish(sim, false);
        break;
    }
}

void Raceway::stepRace(Simulation& sim, const RacewayInput& in, float dt)
{
    const float now = float(sim.time());
    m_raceTime += dt;
    if (m_phase == Phase::Racing && in.leave) {
        say("Into the pits. No time for that one.", now);
        finish(sim, true);
        return;
    }
    // Teo's wheel: a kart's steering is direct and heavy, it takes a moment to wind on.
    const float want = std::clamp(in.steer, -1.0f, 1.0f);
    const float rate = (std::abs(want) < std::abs(m_steer) || want * m_steer < 0.0f) ? 6.0f : 3.2f;
    m_steer += std::clamp(want - m_steer, -rate * dt, rate * dt);
    for (int k = 0; k < kKarts; ++k) {
        KartControls& c = m_controls[size_t(k)];
        if (finished(k)) {
            // Over the line: a slow cool-down lap, then stop in the pit lane.
            c = m_race.drive(k, 0.3f, uint32_t(k));
            c.throttle *= 0.3f;
            if (m_race.karts()[size_t(k)].speed > 6.0f)
                c.brake = 0.3f, c.throttle = 0.0f;
        } else if (k == kTeo) {
            c.throttle = m_phase == Phase::Racing ? std::clamp(in.throttle, 0.0f, 1.0f) : 0.0f;
            c.brake = std::clamp(in.brake, 0.0f, 1.0f);
            c.steer = m_steer;
        } else {
            c = m_race.drive(k, m_skill[size_t(k)], uint32_t(k) * 7919u);
        }
    }
    for (const KartEvent& e : m_race.step(std::vector<KartControls>(m_controls.begin(), m_controls.end()), dt)) {
        const glm::vec3 at = toWorld(e.at, 0.3f);
        switch (e.kind) {
        case KartEvent::Wall:
            m_sounds.push_back({RacewaySound::Kind::Wall, at, e.strength});
            if (e.kart == kTeo && e.strength > 0.5f)
                say("Into the tyres. That'll cost you.", now);
            break;
        case KartEvent::Bump: m_sounds.push_back({RacewaySound::Kind::Bump, at, e.strength}); break;
        case KartEvent::Marshal:
            m_sounds.push_back({RacewaySound::Kind::Marshal, at, 1.0f});
            if (e.kart == kTeo)
                say("A marshal jogs out, hauls the back end round and waves you on.", now);
            break;
        case KartEvent::Skid: break;
        case KartEvent::Lap: {
            const Kart& kart = m_race.karts()[size_t(e.kart)];
            if (kart.laps <= 1 || finished(e.kart))
                break; // the start, or already home
            if (e.kart == kTeo) {
                m_sounds.push_back({RacewaySound::Kind::Lap, at, 1.0f});
                const float lap = kart.lastLap;
                const bool pb = m_best <= 0.0f || lap < m_best;
                if (pb)
                    m_best = lap;
                if (lap < kRecord)
                    say("Lap " + lapText(lap) + ". That's under the track record. The booth's gone quiet.", now);
                else if (pb)
                    say("Lap " + lapText(lap) + ". Your best here.", now);
            }
            // The flag: out when the leader completes the last lap; everyone's done as they next cross.
            if (kart.laps > kLaps) {
                if (!m_flag) {
                    m_flag = true;
                    m_sounds.push_back({RacewaySound::Kind::Flag, at, 1.0f});
                }
                m_finishedAt[size_t(e.kart)] = m_raceTime + (e.kart == kTeo ? m_penalty : 0.0f);
                m_results.push_back(e.kart);
            } else if (m_flag) {
                m_finishedAt[size_t(e.kart)] = m_raceTime + (e.kart == kTeo ? m_penalty : 0.0f);
                m_results.push_back(e.kart);
            }
            if (e.kart == kTeo && finished(kTeo)) {
                // A jump start's five seconds can drop places.
                std::stable_sort(m_results.begin(), m_results.end(),
                                 [&](int a, int b) { return m_finishedAt[size_t(a)] < m_finishedAt[size_t(b)]; });
                m_phase = Phase::Results;
                m_phaseTime = 0.0f;
                const int p = position();
                if (p == 1) {
                    m_voucher = true;
                    say("Chequered flag. P1! The next one's on the house.", now);
                } else {
                    say("Chequered flag. P" + std::to_string(p) + " of " + std::to_string(kKarts) + ".", now);
                }
            }
            break;
        }
        }
    }
    seatTeo(sim);
}

} // namespace sandbox::activities
