#include "activities/BattingCage.h"

#include "Simulation.h"
#include "places/PlaceSystem.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::activities {

namespace {
constexpr float kCageHalfWidth = 2.1f, kCageHeight = 3.6f, kCageLength = 18.0f;
constexpr float kDeg = 3.14159265f / 180.0f;
} // namespace

float BattingCage::cageSpeed(int cage)
{
    static const float speeds[] = {40.0f, 50.0f, 60.0f, 70.0f, 75.0f};
    return speeds[std::clamp(cage, 0, 4)];
}

int BattingCage::takeCash()
{
    const int c = m_cashOut;
    m_cashOut = 0;
    return c;
}

std::vector<CageSound> BattingCage::takeSounds()
{
    std::vector<CageSound> s;
    s.swap(m_sounds);
    return s;
}

glm::vec3 BattingCage::toWorld(const glm::vec3& c) const { return m_plate + m_x * c.x + glm::vec3(0.0f, c.y, 0.0f) + m_z * c.z; }

void BattingCage::say(const std::string& text, float now)
{
    m_line = text;
    m_lineTime = now;
}

void BattingCage::standIn(Simulation& sim)
{
    // In the right-handed box: beside the plate on the pull side, facing across it.
    const glm::vec3 at = toWorld({0.78f, 0.0f, 0.15f});
    const glm::vec3 face = -m_x;
    sim.dropPlayerAt(at.x, at.z, std::atan2(face.x, face.z));
}

void BattingCage::demo(Simulation& sim, const PlaceSystem& places, int cage)
{
    m_phase = Phase::Away;
    m_anywhere = true; // the demo finds the place from anywhere in town
    update(sim, places, CageInput{}, 1000, 0.0f);
    m_anywhere = false;
    if (!m_hasCage)
        return;
    // The nearest cage was found; take the one asked for at the same place.
    float best = 60.0f;
    for (const PlaceState& p : places.places())
        for (const Spot& s : p.design.spots)
            if (s.kind == SpotKind::BattingCage && s.index == std::clamp(cage, 0, 4)) {
                const float d = glm::length(s.position - m_plate);
                if (d < best) {
                    best = d;
                    m_plate = s.position;
                    m_cage = s.index;
                }
            }
    m_phase = Phase::Batting;
    m_left = kPitches;
    m_hits = m_lines = 0;
    m_untilPitch = 1.0f;
    standIn(sim);
}

void BattingCage::update(Simulation& sim, const PlaceSystem& places, const CageInput& in, int cash, float dt)
{
    m_prompt.clear();
    if (m_sounds.size() > 16)
        m_sounds.clear();
    const glm::vec3 me = sim.player().feet();
    if (m_phase == Phase::Away) {
        m_hasCage = false;
        float bestD = m_anywhere ? 1e9f : 30.0f;
        for (const PlaceState& p : places.places())
            for (const Spot& s : p.design.spots)
                if (s.kind == SpotKind::BattingCage) {
                    const float d = glm::length(glm::vec2(s.position.x - me.x, s.position.z - me.z));
                    if (d < bestD && (m_anywhere || std::abs(s.position.y - me.y) < 2.5f)) {
                        bestD = d;
                        m_hasCage = true;
                        m_plate = s.position;
                        m_z = glm::vec3(std::sin(s.yaw), 0.0f, std::cos(s.yaw));
                        m_x = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), m_z); // +x: left looking out at the machine (third base side)
                        m_cage = s.index;
                    }
                }
        if (!m_hasCage)
            return;
    }
    const float now = float(sim.time());
    const bool inside = std::abs(glm::dot(me - m_plate, m_x)) < kCageHalfWidth + 0.3f && glm::dot(me - m_plate, m_z) > -2.5f &&
                        glm::dot(me - m_plate, m_z) < 3.0f && !sim.playerCar();
    switch (m_phase) {
    case Phase::Away:
        if (inside) {
            m_prompt = "E: " + std::to_string(int(speed())) + " mph cage, $" + std::to_string(kPrice) + " for " + std::to_string(kPitches) + " pitches";
            if (in.act) {
                if (cash < kPrice) {
                    say("The token machine wants three bucks.", now);
                } else {
                    m_cashOut -= kPrice;
                    m_phase = Phase::Batting;
                    m_left = kPitches;
                    m_hits = m_lines = 0;
                    m_hasHit = false;
                    m_untilPitch = 2.5f;
                    say("Token in. The machine hums up to speed. Helmet's on the hook.", now);
                    standIn(sim);
                }
            }
        }
        break;
    case Phase::Batting: {
        if (in.leave) {
            m_phase = Phase::Away;
            m_ballLive = false;
            break;
        }
        m_aim = std::clamp(m_aim + in.aim, -1, 1);
        m_prompt = "Space: swing   W/S: look " + std::string(m_aim > 0 ? "up" : m_aim < 0 ? "down" : "middle") + " in the zone   F: walk out";
        if (m_swingT >= 0.0f)
            m_swingT += dt;
        if (m_swingT > 0.6f)
            m_swingT = -1.0f;
        if (in.swing && m_swingT < 0.0f && !m_swung) {
            m_swingT = 0.0f;
            if (m_sinceRelease >= 0.0f && !m_batted) {
                m_swung = true;
                m_hit = m_bat.swing(m_pitch, m_sinceRelease, aimHeight());
                m_hasHit = true;
            }
        }
        if (!m_ballLive) {
            m_untilPitch -= dt;
            if (m_untilPitch <= 0.0f && m_left > 0) {
                m_seed = m_seed * 1664525u + 1013904223u;
                m_pitch = m_bat.pitch(speed(), m_seed);
                m_ball = {m_pitch.release, m_pitch.velocity};
                m_ballLive = true;
                m_batted = m_swung = false;
                m_sinceRelease = 0.0f;
                --m_left;
                m_sounds.push_back({CageSound::Kind::Machine, toWorld(m_pitch.release), 1.0f});
            } else if (m_left == 0 && m_untilPitch <= -1.0f) {
                m_phase = Phase::Done;
                m_wait = 6.0f;
                say(std::to_string(m_hits) + " hits off " + std::to_string(kPitches) + ", " + std::to_string(m_lines) + " on a line.", now);
            }
            break;
        }
        m_sinceRelease += dt;
        // The ball: in on the pitch, or out off the bat once the swing meets it.
        const float h = 1.0f / 500.0f;
        for (float t = 0.0f; t < dt - 1e-6f; t += h) {
            const glm::vec3 before = m_ball.pos;
            m_bat.fly(m_ball, std::min(h, dt - t), m_batted && m_hit.launch > 0.0f);
            if (!m_batted && m_swung && m_hit.kind != HitKind::Whiff && before.z > m_bat.spec().contactAhead &&
                m_ball.pos.z <= m_bat.spec().contactAhead) {
                m_batted = true;
                const float l = m_hit.launch * kDeg, sp = m_hit.spray * kDeg;
                m_ball.vel = glm::vec3(std::sin(sp) * std::cos(l), std::sin(l), std::cos(sp) * std::cos(l)) * m_hit.exitSpeed;
                ++m_hits;
                m_lines += m_hit.kind == HitKind::LineDrive;
                const bool foul = m_hit.kind == HitKind::Foul;
                m_sounds.push_back({foul ? CageSound::Kind::Foul : CageSound::Kind::Crack, toWorld(m_ball.pos), std::min(1.0f, m_hit.exitSpeed / 45.0f)});
                std::string what = hitName(m_hit.kind);
                if (m_hit.kind == HitKind::LineDrive || m_hit.kind == HitKind::FlyBall)
                    what += "  " + std::to_string(int(std::lround(m_hit.exitSpeed * 2.237f))) + " mph off the bat, would've gone " +
                            std::to_string(int(std::lround(m_hit.carry * 3.281f))) + " ft";
                say(what, now);
            }
        }
        // Into the net (the cage's sides, roof and the far end) or the back stop behind the plate.
        const glm::vec3 p = m_ball.pos;
        const bool netted = std::abs(p.x) > kCageHalfWidth || p.y > kCageHeight || p.z > kCageLength || p.y < 0.03f;
        const bool backstop = p.z < -1.2f;
        if (netted || backstop || m_sinceRelease > 4.0f) {
            if (backstop && !m_batted)
                m_sounds.push_back({CageSound::Kind::Mitt, toWorld(p), 0.8f}); // the rubber backstop mat
            else if (m_batted)
                m_sounds.push_back({CageSound::Kind::Net, toWorld(p), std::min(1.0f, glm::length(m_ball.vel) / 35.0f)});
            if (!m_batted && m_swung && m_hit.kind == HitKind::Whiff)
                say("Swing and a miss.", now);
            else if (!m_batted && !m_swung)
                say("Watched it go by.", now);
            m_ballLive = false;
            m_sinceRelease = -1.0f;
            m_untilPitch = 3.5f; // the feeder drops the next ball every few seconds
        }
        break;
    }
    case Phase::Done:
        m_wait -= dt;
        m_prompt = "E: another token ($" + std::to_string(kPrice) + ")   F: done";
        if (in.leave || m_wait < -20.0f || !inside) {
            m_phase = Phase::Away;
        } else if (in.act && cash >= kPrice) {
            m_cashOut -= kPrice;
            m_phase = Phase::Batting;
            m_left = kPitches;
            m_hits = m_lines = 0;
            m_untilPitch = 2.0f;
        }
        break;
    }
}

} // namespace sandbox::activities
