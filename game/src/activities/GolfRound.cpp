#include "activities/GolfRound.h"

#include "Pedestrians.h"
#include "Simulation.h"
#include "places/PlaceSystem.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::activities {

namespace {
const char* scoreName(int strokes, int par)
{
    if (strokes == 1)
        return "HOLE IN ONE!";
    switch (strokes - par) {
    case -2: return "Eagle!";
    case -1: return "Birdie!";
    case 0: return "Par.";
    case 1: return "Bogey.";
    case 2: return "Double bogey.";
    default: return "Picked up.";
    }
}
} // namespace

int GolfRound::takeCash()
{
    const int c = m_cashOut;
    m_cashOut = 0;
    return c;
}

std::vector<GolfSound> GolfRound::takeSounds()
{
    std::vector<GolfSound> s;
    s.swap(m_sounds);
    return s;
}

int GolfRound::total() const
{
    int t = 0;
    for (int s : m_strokes)
        t += s;
    return t;
}

int GolfRound::parSoFar() const
{
    int p = 0;
    for (int k = 0; k < 9; ++k)
        if (m_strokes[size_t(k)] > 0 && (k < m_hole || m_phase == Phase::Card || (k == m_hole && m_phase == Phase::Holed)))
            p += golfCourse()[size_t(k)].par;
    return p;
}

glm::vec3 GolfRound::toWorld(glm::vec2 local, float height) const
{
    const glm::vec2 c = hole().offset + local;
    return m_origin + m_ux * c.x + m_uy * c.y + glm::vec3(0.0f, height, 0.0f);
}

void GolfRound::say(const std::string& text, float now)
{
    m_line = text;
    m_lineTime = now;
}

void GolfRound::standAtBall(Simulation& sim)
{
    // Teo stands side-on to the ball, the putter behind it, facing across the line.
    const glm::vec2 dir(-std::sin(m_aim), std::cos(m_aim));
    const glm::vec2 side(dir.y, -dir.x);
    const glm::vec3 at = toWorld(m_ball->position() + side * 0.42f - dir * 0.05f);
    const glm::vec3 face = m_ux * (-side.x) + m_uy * (-side.y);
    sim.dropPlayerAt(at.x, at.z, std::atan2(face.x, face.z));
}

void GolfRound::startHole(Simulation& sim, int hole)
{
    m_hole = hole;
    m_ball = std::make_unique<GolfBall>(golfCourse()[size_t(hole)]);
    m_ball->setTime(m_time);
    const glm::vec2 to = this->hole().cup - this->hole().tee;
    m_aim = std::atan2(-to.x, to.y);
    m_phase = Phase::Aim;
    m_power = 0.0f;
    m_drawing = false;
    say("Hole " + std::to_string(hole + 1) + ": " + this->hole().name + ", par " + std::to_string(this->hole().par), float(sim.time()));
    standAtBall(sim);
}

void GolfRound::demo(Simulation& sim, const PlaceSystem& places, int hole)
{
    m_phase = Phase::Away;
    m_anywhere = true; // the demo finds the place from anywhere in town
    update(sim, places, GolfInput{}, 1000, 0.0f);
    m_anywhere = false;
    if (!m_hasCourse)
        return;
    m_strokes = {};
    for (int k = 0; k < std::clamp(hole - 1, 0, 8); ++k)
        m_strokes[size_t(k)] = golfCourse()[size_t(k)].par + (k % 3 == 1 ? 1 : 0);
    startHole(sim, std::clamp(hole - 1, 0, 8));
}

void GolfRound::update(Simulation& sim, const PlaceSystem& places, const GolfInput& in, int cash, float dt)
{
    m_prompt.clear();
    m_time += dt;
    if (m_sounds.size() > 16)
        m_sounds.clear();
    const glm::vec3 me = sim.player().feet();
    if (m_phase == Phase::Away) {
        m_hasCourse = false;
        float bestD = m_anywhere ? 1e9f : 40.0f;
        for (const PlaceState& p : places.places()) {
            // Spots: the booth (0), the course's corner (1), a metre along its x (2) and along its y (3).
            glm::vec3 pts[4]{};
            int found = 0;
            for (const Spot& s : p.design.spots)
                if (s.kind == SpotKind::MiniGolf && s.index >= 0 && s.index < 4) {
                    pts[s.index] = s.position;
                    found |= 1 << s.index;
                }
            if (found != 15)
                continue;
            const float d = glm::length(glm::vec2(pts[0].x - me.x, pts[0].z - me.z));
            if (d < bestD && (m_anywhere || std::abs(pts[0].y - me.y) < 3.0f)) {
                bestD = d;
                m_hasCourse = true;
                m_booth = pts[0];
                m_origin = pts[1];
                m_ux = glm::normalize(pts[2] - pts[1]);
                m_uy = glm::normalize(pts[3] - pts[1]);
            }
        }
        if (!m_hasCourse)
            return;
    }
    const float now = float(sim.time());
    const bool atBooth = glm::length(glm::vec2(me.x - m_booth.x, me.z - m_booth.z)) < 2.0f && !sim.playerCar() &&
                         sim.player().state() == Player::State::OnFoot;
    switch (m_phase) {
    case Phase::Away:
        if (atBooth) {
            m_prompt = m_free ? "E: your free round" : "E: nine holes of mini golf ($" + std::to_string(kPrice) + ")";
            if (in.act) {
                if (!m_free && cash < kPrice) {
                    say("Booth: Eight bucks a round, hon. Putter and ball included.", now);
                } else {
                    if (!m_free)
                        m_cashOut -= kPrice;
                    m_free = false;
                    m_strokes = {};
                    say("Booth: Here's your ball and a pencil. Mind the bridge on four.", now);
                    m_phase = Phase::Offer;
                    m_wait = 1.0f;
                }
            }
        }
        break;
    case Phase::Offer:
        m_wait -= dt;
        if (m_wait <= 0.0f)
            startHole(sim, 0);
        break;
    case Phase::Aim: {
        if (in.leave) {
            m_phase = Phase::Away;
            say("You hand the putter back. The kid at the booth doesn't look up.", now);
            break;
        }
        {
            // D turns the line right as Teo sees it, however the course's frame lies in the world.
            const glm::vec3 f = m_ux * -std::sin(m_aim) + m_uy * std::cos(m_aim);
            const glm::vec3 dAim = m_ux * -std::cos(m_aim) + m_uy * -std::sin(m_aim);
            const float sign = glm::dot(dAim, glm::cross(f, glm::vec3(0.0f, 1.0f, 0.0f))) > 0.0f ? 1.0f : -1.0f;
            m_aim += in.aim * sign * dt * 0.6f;
        }
        m_ball->setTime(m_time);
        m_prompt = "A/D: aim   hold Space: putter back, let go at the pace you want   F: quit";
        if (in.swing) {
            if (!m_drawing)
                m_drawing = true, m_drawT = 0.0f;
            m_drawT += dt;
            const float cycle = std::fmod(m_drawT, 2.4f) / 1.2f; // up over 1.2 s, back down over 1.2 s
            m_power = cycle < 1.0f ? cycle : 2.0f - cycle;
        } else if (m_drawing) {
            m_drawing = false;
            // Pace: square of the meter (fine control on short putts).
            const float speed = 0.15f + m_power * m_power * (m_ball->spec().maxPutt - 0.15f);
            m_ball->strike(m_aim, speed);
            ++m_strokes[size_t(m_hole)];
            m_sounds.push_back({GolfSound::Kind::Putt, toWorld(m_ball->position(), m_ball->height()), 0.3f + 0.7f * m_power});
            m_phase = Phase::Rolling;
        }
        break;
    }
    case Phase::Rolling: {
        if (in.leave) {
            m_phase = Phase::Away;
            break;
        }
        for (const GolfEvent& e : m_ball->step(dt)) {
            const glm::vec3 at = toWorld(e.at, m_ball->heightAt(e.at));
            switch (e.kind) {
            case GolfEvent::Wall:
            case GolfEvent::Bumper:
                if (e.strength > 0.08f)
                    m_sounds.push_back({GolfSound::Kind::Rail, at, std::min(1.0f, e.strength / 2.0f)});
                break;
            case GolfEvent::Cup: m_sounds.push_back({GolfSound::Kind::Cup, at, 1.0f}); break;
            case GolfEvent::Water:
                m_sounds.push_back({GolfSound::Kind::Splash, at, 1.0f});
                ++m_strokes[size_t(m_hole)]; // a stroke for the water
                say("Splash. Back where you hit it from, plus one.", now);
                break;
            default: break;
            }
        }
        m_time = m_ball->time();
        if (m_ball->holed()) {
            const int s = strokes();
            say(scoreName(s, hole().par), now);
            if (s == 1 && m_hole == 8) {
                m_free = true;
                say("HOLE IN ONE ON LAST CALL! The bell rings: your next round's free.", now);
            }
            m_phase = Phase::Holed;
            m_wait = 2.5f;
        } else if (!m_ball->moving()) {
            if (strokes() >= m_ball->spec().maxStrokes) {
                say("Six. Pick it up.", now);
                m_phase = Phase::Holed;
                m_wait = 2.0f;
            } else {
                const glm::vec2 to = hole().cup - m_ball->position();
                m_aim = std::atan2(-to.x, to.y);
                m_phase = Phase::Aim;
                standAtBall(sim);
            }
        }
        break;
    }
    case Phase::Holed:
        m_wait -= dt;
        if (m_wait <= 0.0f) {
            if (m_hole == 8) {
                m_phase = Phase::Card;
                m_wait = 8.0f;
                int par = 0;
                for (const GolfHole& h : golfCourse())
                    par += h.par;
                const int over = total() - par;
                say("Round of " + std::to_string(total()) + (over == 0 ? ", even par." : over > 0 ? ", " + std::to_string(over) + " over." : ", " + std::to_string(-over) + " under!"),
                    now);
            } else {
                startHole(sim, m_hole + 1);
            }
        }
        break;
    case Phase::Card:
        m_wait -= dt;
        m_prompt = "E: done";
        if (in.act || in.leave || m_wait <= 0.0f)
            m_phase = Phase::Away;
        break;
    }
}

} // namespace sandbox::activities
