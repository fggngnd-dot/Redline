// The building sites: what happens there. What it looks like is in WorksView.cpp.
#include "Works.h"

#include "../Hud.h"
#include "../Night.h"
#include "../ship/Games.h"
#include "WorksPlan.h"

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>

#include <algorithm>

namespace deck::tokyo {
using redline::Key;
using namespace plan;

namespace {
glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }

bool inside(const std::vector<glm::vec2>& q, glm::vec2 p)
{
    bool in = false;
    for (size_t a = 0, b = q.size() - 1; a < q.size(); b = a++)
        if ((q[a].y > p.y) != (q[b].y > p.y) && p.x < (q[b].x - q[a].x) * (p.y - q[a].y) / (q[b].y - q[a].y) + q[a].x)
            in = !in;
    return in;
}
// Does a lot stand anywhere on this rectangle?
bool stands(const Lot& l, const glm::vec3& at, float yaw, glm::vec2 lo, glm::vec2 hi)
{
    if (l.points.size() < 3 || glm::distance(l.middle, flat(at)) > 120.0f)
        return false;
    const glm::mat3 turn = yawed(yaw);
    for (const glm::vec2& p : l.points) {
        const glm::vec3 q = glm::transpose(turn) * (glm::vec3(p.x, 0, p.y) - at);
        if (q.x > lo.x && q.x < hi.x && q.z > lo.y && q.z < hi.y)
            return true;
    }
    for (float x = lo.x; x <= hi.x; x += 1.5f)
        for (float z = lo.y; z <= hi.y; z += 1.5f)
            if (inside(l.points, flat(at + turn * glm::vec3(x, 0, z))))
                return true;
    return false;
}
} // namespace

void Works::clear(City& city)
{
    city.clear([](const Lot& l) { return stands(l, kShibaAt, kShibaYaw, kShibaLo, kShibaHi) || stands(l, kYardAt, kYardYaw, kYardLo, kYardHi); });
}

Works::Works(const City& city, redline::physics::PhysicsWorld& physics)
    : m_city(city), m_physics(physics), m_turn(yawed(kShibaYaw)), m_yardTurn(yawed(kYardYaw)), m_at(kShibaAt), m_yard(kYardAt), m_book(PileBook::chalk(1964))
{
    // Where the spoil goes: the edge of the road nearest the Harumi warehouses.
    const City::Near n = city.nearestRoad({1559.0f, 1754.0f}, 4);
    m_tip = {n.at.x, 0.0f, n.at.y};
    // What you can stand on and bump into.
    for (int yardToo = 0; yardToo < 2; ++yardToo) {
        JPH::TriangleList tris;
        for (const Solid& b : yardToo ? yardSolids() : shibaSolids()) {
            glm::vec3 c[8];
            for (int k = 0; k < 8; ++k)
                c[k] = b.at + b.turn * (b.half * glm::vec3(k & 1 ? 1 : -1, k & 2 ? 1 : -1, k & 4 ? 1 : -1));
            constexpr int f[12][3] = {{0, 2, 3}, {0, 3, 1}, {4, 5, 7}, {4, 7, 6}, {0, 1, 5}, {0, 5, 4}, {2, 6, 7}, {2, 7, 3}, {0, 4, 6}, {0, 6, 2}, {1, 3, 7}, {1, 7, 5}};
            for (const auto& t : f)
                tris.push_back(JPH::Triangle(JPH::Float3(c[t[0]].x, c[t[0]].y, c[t[0]].z), JPH::Float3(c[t[1]].x, c[t[1]].y, c[t[1]].z), JPH::Float3(c[t[2]].x, c[t[2]].y, c[t[2]].z)));
        }
        physics.addStatic(JPH::MeshShapeSettings(tris).Create().Get(), yardToo ? m_yard : m_at, glm::angleAxis(yardToo ? kYardYaw : kShibaYaw, glm::vec3(0, 1, 0)));
    }
    m_rig = physics.addKinematic(new JPH::BoxShape(JPH::Vec3(1.6f, 1.7f, 2.9f)), shiba({kRowX, 1.7f, kRowZ - 4.4f}), glm::angleAxis(kShibaYaw, glm::vec3(0, 1, 0)));
}

void Works::begin(uint64_t seed, Traffic& traffic)
{
    m_rng = Rng(seed ^ 0x51e5u);
    m_ground = Ground::night(m_rng);
    m_counts.clear();
    for (int k = 0; k < 2; ++k) // driven before you came
        m_counts.push_back(Pile::count(m_ground.here(m_rng)));
    m_pile = Pile(m_ground.here(m_rng));
    m_drive = Drive::Lift;
    m_t = m_stroke = 0.0f;
    m_row = 0;
    m_bet = 0;
    m_line = -1;
    m_mode = Mode::None;
    m_hot.clear();
    m_clods.clear();
    m_shifts = m_joint = m_loads = 0;
    m_tin = m_hauling = m_loading = false;
    m_load = {};
    Parked p;
    p.model = Model::Lorry;
    p.at = yard(kLorryAt);
    p.turn = glm::angleAxis(kYardYaw + kLorryYaw, glm::vec3(0, 1, 0));
    if (traffic.parkedNear(p.at, 2.5f) < 0)
        traffic.leave(p);
}

float Works::pileX() const
{
    const float going = m_drive == Drive::Shift ? glm::smoothstep(0.0f, kMoving, m_t) : 0.0f;
    return kRowX + kRowStep * (float(std::min(m_row, kPiles - 1)) + (m_row + 1 < kPiles ? going : 0.0f));
}

// --- The piles -----------------------------------------------------------------------------
void Works::pileDriving(float dt, Night& night, float near)
{
    if (!m_on[0]) {
        if (m_bet > 0) { // the wind stopped the work: the stake comes back
            night.cash += m_bet;
            night.say("The gale has stopped the piling. The gang hands your " + dollars(m_bet) + " back.", 7.0f);
            m_bet = 0;
            m_line = -1;
        }
        return;
    }
    if (m_drive == Drive::Finished || (near > 260.0f && m_drive == Drive::Lift && m_bet == 0)) // nobody to see it: they are having their tea
        return;
    m_t += dt;
    switch (m_drive) {
    case Drive::Lift:
        if (m_t > kLifting) {
            m_drive = Drive::Open;
            m_t = 0.0f;
        }
        break;
    case Drive::Open:
        if (m_t > kOpen && !(m_mode == Mode::Book && m_bet == 0 && m_t < 60.0f)) {
            m_drive = Drive::Driving;
            m_t = m_stroke = 0.0f;
            if (m_mode == Mode::Book && m_bet == 0)
                m_said = "\"That's the book shut. Next pile.\"";
        }
        break;
    case Drive::Driving:
        m_stroke += dt / Pile::kPeriod;
        if (m_stroke < 1.0f)
            break;
        m_stroke -= 1.0f;
        m_flash = 1.0f;
        m_pile.blow();
        noise("site/pile_blow", shiba({pileX(), Pile::kDrive - m_pile.depth() + 1.0f, kRowZ}), 1.0f, 16.0f, m_rng.range(0.97f, 1.03f));
        if (m_pile.home()) {
            const int n = m_pile.blows(), line = m_book.line(n);
            m_counts.push_back(n);
            m_drive = Drive::Home;
            m_t = 0.0f;
            if (m_bet > 0) {
                const bool won = line == m_line;
                const int back = won ? int(float(m_bet) * m_book.odds[size_t(m_line)]) : 0;
                night.cash += back;
                m_said = std::to_string(n) + " blows. " + (won ? "He counts " + dollars(back) + " into your hand." : "Your " + dollars(m_bet) + " stays in the tin.");
                if (m_mode != Mode::Book)
                    night.say("The Shiba pile took " + m_said, 7.0f);
                if (won)
                    noise("coins/drop_coins", shiba(kBookAt) + glm::vec3(0, 1.0f, 0), 0.6f, 2.0f);
                m_bet = 0;
                m_line = -1;
            } else if (m_mode == Mode::Book)
                m_said = std::to_string(n) + " blows.";
        }
        break;
    case Drive::Home:
        if (m_t > 5.0f) {
            m_drive = m_row + 1 < kPiles ? Drive::Shift : Drive::Finished;
            m_t = 0.0f;
        }
        break;
    case Drive::Shift:
        if (m_t > kMoving) {
            ++m_row;
            m_pile = Pile(m_ground.here(m_rng));
            m_drive = Drive::Lift;
            m_t = 0.0f;
        }
        break;
    case Drive::Finished: break;
    }
    m_physics.moveKinematic(m_rig, shiba({pileX(), 1.7f, kRowZ - 4.4f}), glm::angleAxis(kShibaYaw, glm::vec3(0, 1, 0)), dt);
}

// --- The rivets ----------------------------------------------------------------------------
void Works::rivets(float dt, const redline::Window& w, const Weather& weather, Night& night)
{
    // The bucket: the mouse, or W A S D.
    glm::vec2 go(float(int(w.isKeyDown(Key::D)) - int(w.isKeyDown(Key::A))), float(int(w.isKeyDown(Key::W)) - int(w.isKeyDown(Key::S))));
    if (w.isCursorCaptured())
        m_bucket += glm::vec2(w.mouseDelta().x, -w.mouseDelta().y) * 0.0021f;
    m_bucket = glm::clamp(m_bucket + go * (1.7f * dt), glm::vec2(-0.85f, 0.65f), glm::vec2(0.85f, 1.95f));

    m_next -= dt;
    m_swing = m_thrown < kShift && m_dropped < kDrops ? std::clamp(1.0f - m_next / 0.9f, 0.0f, 1.0f) : 0.0f;
    if (m_next <= 0.0f && m_thrown < kShift && m_dropped < kDrops) {
        // Tongs, one easy swing. He is good; the later ones come quicker, and wider.
        const float late = float(m_thrown) / float(kShift);
        const glm::vec3 from = kHeater + glm::vec3(-0.55f, 1.15f, 0.12f), to = kCatcher + glm::vec3(kReach, m_rng.range(0.95f, 1.65f), m_rng.range(-1.0f, 1.0f) * (0.35f + 0.30f * late));
        Hot h;
        h.r.at = from;
        h.r.v = Rivet::toss(from, to, m_rng.range(0.92f, 1.08f) - 0.16f * late);
        h.r.live = true;
        m_hot.push_back(h);
        ++m_thrown;
        m_next = 2.9f - 0.9f * late;
        noise("chips/single", shiba(from), 0.25f, 1.5f, 0.6f);
    }
    if (m_thrown > 0 && m_next < 0.8f && (m_thrown >= kShift || m_dropped >= kDrops)) { // that's the shift
        const bool sent = m_dropped >= kDrops;
        night.say(sent ? "\"Four on the deck. Somebody will lose an eye. Off you get.\" " + dollars(m_earned) + " for the ones you caught."
                       : std::to_string(m_caught) + " of " + std::to_string(kShift) + " caught, " + dollars(m_earned) + " in your hand. The gang nods.",
                  7.0f);
        ++m_shifts;
        stepBack();
    }
    (void)weather;
}

void Works::stepBack()
{
    m_mode = Mode::None;
    m_orbit = m_tilt = 0.0f;
}

glm::vec3 Works::shove(const glm::vec3& feet) const
{
    const glm::vec3 p = local(feet);
    if (p.y < 3.0f || p.x < kFrame.x - 2.0f || p.x > kFrame.x + kBayX * 2 + 2.0f || p.z < kFrame.z - 3.5f || p.z > kFrame.z + kBayZ * 2 + 2.0f)
        return glm::vec3(0.0f);
    // A person leans into a steady wind; it is the gust over it that moves you.
    const float up = 1.0f + 0.035f * p.y, push = std::max(0.0f, m_wind * up - 13.0f) * 0.06f + std::max(0.0f, m_wind * (m_gust - 1.0f) * up - 1.5f) * 0.10f;
    return glm::vec3(m_toward.x, 0, m_toward.y) * std::min(push, 2.4f);
}

// --- The spoil -----------------------------------------------------------------------------
void Works::haul(float dt, const Wheel* wheel, float wet, Night& night)
{
    for (Clod& c : m_clods)
        if (c.at.y > 0.03f) {
            c.v.y -= kG * dt;
            c.at += c.v * dt;
            if (c.at.y <= 0.03f) {
                c.at.y = 0.02f;
                c.v = glm::vec3(0.0f);
            }
        }
    if (!m_hauling)
        return;
    if (!wheel || !wheel->driving() || (wheel->model() != Model::Lorry && wheel->model() != Model::ThreeWheeler)) {
        m_loading = false; // got down: it waits
        m_was = glm::vec3(0.0f);
        return;
    }
    const auto& s = wheel->state();
    const glm::mat3 turn = glm::mat3_cast(s.rotation);
    if (m_loading) {
        if (glm::distance(flat(s.position), flat(yard(kLoadAt))) > 9.0f || std::abs(s.forwardSpeed) > 1.5f || m_load.left >= 1.0f) {
            m_loading = false;
            night.say(m_load.left > 0.95f ? "Loaded. \"Harumi, by the warehouses. What falls off, you don't get paid for.\"" : "You pull away with " + std::to_string(int(m_load.left * 100.0f)) + " percent of a load.", 7.0f);
        } else {
            m_load.left = std::min(1.0f, m_load.left + dt / 7.0f);
            if ((m_loose -= dt) < 0.0f) {
                m_loose = 0.75f;
                noise("metal/drag", s.position + glm::vec3(0, 1.4f, 0), 0.35f, 4.0f, m_rng.range(1.3f, 1.7f));
            }
        }
        m_was = s.velocity;
        return;
    }
    // What the bed is doing, smoothed over a fifth of a second as the heap would.
    const glm::vec3 a = glm::transpose(turn) * ((s.velocity - m_was) / std::max(dt, 1e-3f));
    m_was = s.velocity;
    const float k = 1.0f - std::exp(-dt * 5.0f);
    m_side += (std::clamp(a.x, -20.0f, 20.0f) - m_side) * k;
    m_along += (std::clamp(a.z, -20.0f, 20.0f) - m_along) * k;
    m_up += (std::clamp(a.y, -20.0f, 20.0f) - m_up) * k;
    m_loose += m_load.shift(dt, m_side, m_along, m_up, wet) * 90.0f;
    while (m_loose > 1.0f) {
        m_loose -= 1.0f;
        const float side = m_side > 0.0f ? -1.0f : 1.0f; // over the outside of the bend
        Clod c;
        c.at = s.position + turn * glm::vec3(side * 1.15f, 1.35f, m_rng.range(-3.2f, 0.4f));
        c.v = s.velocity * 0.75f + turn * glm::vec3(side * m_rng.range(0.4f, 1.6f), m_rng.range(0.2f, 1.2f), 0.0f);
        c.yaw = m_rng.range(0.0f, kTau);
        c.size = m_rng.range(0.6f, 1.5f);
        if (m_clods.size() < 90)
            m_clods.push_back(c);
        else
            m_clods[m_clod++ % 90] = c;
    }
}

// --- All of it -----------------------------------------------------------------------------
void Works::update(float dt, const redline::Window& w, const glm::vec3& feet, const Wheel* wheel, float hour, float seconds, const Weather& weather, const Tonight& tonight, Night& night)
{
    m_empty = !tonight.on("works_shiba") && hour > 21.5f; // the gale has sent them home; before that they are only late
    m_on[0] = tonight.on("works_shiba");
    m_on[1] = tonight.on("works_ginza");
    m_wind = weather.wind;
    m_gust = weather.gust;
    m_wet = weather.wet;
    m_toward = weather.toward;
    m_flash *= std::exp(-dt * 9.0f);
    m_ring += dt;
    const float near = glm::distance(feet, m_at);
    pileDriving(dt, night, near);
    haul(dt, wheel, weather.wet, night);

    const bool act = w.wasKeyPressed(Key::E);
    if (m_mode != Mode::None && !m_on[0]) {
        night.say("\"That's enough! Everybody down!\" The gale has stopped the work.", 7.0f);
        if (m_mode == Mode::Rivets && m_earned > 0)
            ++m_shifts;
        stepBack();
    } else if (m_mode == Mode::Rivets) {
        if (act && m_ring > 0.4f) {
            ++m_shifts;
            stepBack();
        } else
            rivets(dt, w, weather, night);
    } else if (m_mode == Mode::Book) {
        const bool open = m_drive == Drive::Lift || m_drive == Drive::Open;
        for (int k = 0; k < PileBook::kLines; ++k)
            if (w.wasKeyPressed(Key(int(Key::Num1) + k)))
                m_pick = k;
        m_pick = (m_pick + int(w.wasKeyPressed(Key::S)) - int(w.wasKeyPressed(Key::W)) + PileBook::kLines) % PileBook::kLines;
        m_step = std::clamp(m_step + int(w.wasKeyPressed(Key::D)) - int(w.wasKeyPressed(Key::A)), 0, 5);
        if (w.wasKeyPressed(Key::F)) {
            if (!open || m_drive == Drive::Finished)
                m_said = "\"Not once she's knocking. Wait for the next.\"";
            else if (m_bet > 0)
                m_said = "\"One bet a pile. You've had yours.\"";
            else if (!night.pay(stake(m_step)))
                m_said = "\"Show me the money first.\"";
            else {
                m_bet = stake(m_step);
                m_line = m_pick;
                m_said = "\"" + dollars(m_bet) + " on " + m_book.name(m_line) + ".\" He chalks it up.";
                noise("coins/drop_coins", shiba(kBookAt) + glm::vec3(0, 1.0f, 0), 0.4f, 2.0f);
            }
        }
        if (act && m_ring > 0.4f)
            stepBack();
    }

    // Rivets in the air, whoever is or isn't there to catch them.
    const glm::vec3 wind = glm::transpose(m_turn) * glm::vec3(weather.toward.x, 0, weather.toward.y) * (weather.wind * weather.gust * 0.7f); // the frame breaks some of it
    const float plane = kCatcher.x + kReach;
    for (Hot& h : m_hot) {
        if (!h.r.live) {
            h.r.hot = std::max(0.0f, h.r.hot - dt * 0.05f);
            continue;
        }
        const float was = h.r.at.x;
        const int parts = std::max(1, int(dt * 240.0f));
        for (int k = 0; k < parts && h.r.live; ++k) {
            h.r.step(dt / float(parts), wind);
            if (!h.past && was > plane && h.r.at.x <= plane) {
                h.past = true;
                const glm::vec3 bucket = kCatcher + glm::vec3(kReach, m_bucket.y, m_bucket.x);
                const float off = glm::length(glm::vec2(h.r.at.z - bucket.z, h.r.at.y - bucket.y));
                if (m_mode == Mode::Rivets && off < kMouth) {
                    h.r.live = false;
                    h.r.at = glm::vec3(-100.0f); // in the bucket, and out of it with the tongs
                    ++m_caught;
                    ++m_run;
                    const int pay = kPerRivet + (m_run % 5 == 0 ? kFive : 0);
                    m_earned += pay;
                    night.cash += pay;
                    m_glowing = 1.0f;
                    m_gun = 1.3f;
                    noise("coins/drop_metal", shiba(bucket), 0.9f, 2.0f, 0.62f);
                } else {
                    if (m_mode == Mode::Rivets) {
                        ++m_dropped;
                        m_run = 0;
                    }
                    if (off < kMouth + 0.06f) { // off the rim
                        h.r.v = glm::vec3(-h.r.v.x * 0.25f, 1.2f, h.r.v.z + (h.r.at.z - bucket.z) * 12.0f);
                        noise("metal/bang", shiba(bucket), 0.35f, 2.0f, 1.9f);
                    }
                }
            }
            const float floor = h.r.at.x < kFrame.x - 0.1f ? 0.0f : kDeckY + 0.02f;
            if (h.r.at.y < floor) {
                h.r.at.y = floor;
                noise("coins/drop_metal", shiba(h.r.at), std::min(0.8f, 0.12f * glm::length(h.r.v)), 3.0f, 0.75f);
                h.r.v = glm::vec3(h.r.v.x * 0.45f, -h.r.v.y * 0.28f, h.r.v.z * 0.45f);
                h.r.live = glm::length(h.r.v) > 0.7f;
            }
        }
    }
    std::erase_if(m_hot, [](const Hot& h) { return !h.r.live && (h.r.hot <= 0.0f || h.r.at.x < -50.0f); });
    m_glowing = std::max(0.0f, m_glowing - dt * 0.05f);
    if (m_gun > 0.0f && (m_gun -= dt) <= 0.0f) { // in the hole, and the gun on it
        m_joint = (m_joint + 1) % 24;
        noise("site/rivet_gun", shiba(kGunAt), 0.75f, 5.0f);
        m_gun = -1.0f;
    }
    // Somebody is always welding something.
    m_arc = std::max(0.0f, m_arc - dt);
    if (m_on[0] && near < 200.0f && m_arc <= 0.0f && m_rng.unit() < dt / 5.0f) {
        m_arc = m_rng.range(1.4f, 2.4f);
        noise("site/arc", shiba(kWeldAt), 0.5f, 4.0f);
    }
    (void)seconds;
}

std::string Works::offer(const glm::vec3& feet, const Wheel* wheel) const
{
    if (wheel) {
        const bool fits = wheel->model() == Model::Lorry || wheel->model() == Model::ThreeWheeler;
        if (!fits || std::abs(wheel->state().forwardSpeed) > 1.5f)
            return {};
        if (m_hauling && m_load.left > 0.02f && !m_loading && glm::distance(flat(feet), flat(m_tip)) < 16.0f)
            return "Tip the load for " + dollars(int(float(m_fare) * m_load.left + 0.5f));
        if (m_on[1] && !m_hauling && m_loads < kMostLoads && glm::distance(flat(feet), flat(yard(kLoadAt))) < 8.0f)
            return "Take a load of spoil to Harumi for " + dollars(wheel->model() == Model::Lorry ? kLorryFare : kSmallFare);
        return {};
    }
    if (m_on[0]) {
        const glm::vec3 p = local(feet);
        if (glm::distance(p, kCatcher) < 1.6f)
            return m_shifts < kMostShifts ? "Take the bucket and catch rivets, $2 each" : "";
        if (glm::distance(flat(p), flat(kBookAt)) < 2.2f && p.y < 1.5f && m_drive != Drive::Finished)
            return "Bet on how many blows the pile takes";
    } else if (m_empty && !m_tin && glm::distance(local(feet), kTinAt) < 1.5f)
        return "Take the foreman's pay tin";
    if (m_on[1] && glm::distance(flat(feet), flat(yard(kGanger))) < 2.2f)
        return "Ask about work";
    return {};
}

void Works::use(const glm::vec3& feet, const Wheel* wheel, Night& night)
{
    if (offer(feet, wheel).empty())
        return;
    if (wheel) {
        if (m_hauling) {
            const int pay = int(float(m_fare) * m_load.left + 0.5f);
            night.cash += pay;
            night.say(m_load.left > 0.95f ? "\"Every shovelful!\" " + dollars(pay) + ", and he waves you round for another." : dollars(pay) + ". \"The rest is all over Tsukiji, is it?\"", 7.0f);
            noise("metal/crash", feet, 0.5f, 6.0f, 0.7f);
            m_hauling = false;
            m_load = {};
            ++m_loads;
        } else {
            m_hauling = m_loading = true;
            m_load = {};
            m_loose = 0.0f;
            m_fare = wheel->model() == Model::Lorry ? kLorryFare : kSmallFare;
            night.say("Hold her still. The shovels are going.", 5.0f);
        }
        return;
    }
    if (m_on[1] && glm::distance(flat(feet), flat(yard(kGanger))) < 2.2f) {
        night.say(m_loads < kMostLoads ? "\"Can you drive? Back that lorry up to the heap. " + dollars(kLorryFare) + " a load to Harumi, less what you spill.\"" : "\"That's the heap gone. Go home before the wind does it for you.\"", 8.0f);
        return;
    }
    if (!m_on[0]) {
        const int found = 120 + 10 * int(m_rng.below(13));
        m_tin = true;
        night.cash += found;
        night.say("Under the plank, where the foreman left it: " + dollars(found) + ". Now get down.", 7.0f);
        noise("coins/drop_coins", feet, 0.8f, 2.0f);
        return;
    }
    m_from = feet;
    m_said.clear();
    m_ring = 0.0f;
    m_orbit = m_tilt = 0.0f;
    if (glm::distance(local(feet), kCatcher) < 1.6f) {
        m_mode = Mode::Rivets;
        m_from = shiba(kCatcher);
        m_bucket = {0.0f, 1.25f};
        m_thrown = m_caught = m_run = m_dropped = m_earned = 0;
        m_next = 2.6f;
    } else {
        m_mode = Mode::Book;
        m_said = m_bet > 0 ? "" : m_drive == Drive::Driving ? "\"She's half in. You can have the next one.\"" : "\"How many knocks to put her down to the paint?\"";
    }
}

std::vector<Works::Mark> Works::marks() const
{
    std::vector<Mark> m;
    if (m_hauling)
        m.push_back({"Tip the spoil", flat(m_tip)});
    return m;
}

glm::vec3 Works::spot(int which, float* yaw) const
{
    // The walker's yaw looks along (sin, -cos).
    auto facing = [&](const glm::mat3& turn, glm::vec3 d) {
        d = turn * d;
        if (yaw)
            *yaw = std::atan2(d.x, -d.z);
    };
    switch (which) {
    case 0: facing(m_turn, {1, 0, 0.15f}); return shiba({-2.0f, 0.1f, 0.0f});
    case 1: facing(m_turn, kHeater - kCatcher); return shiba(kCatcher + glm::vec3(0, 0.05f, 0));
    case 2: facing(m_turn, kBookAt - kBookFrom); return shiba(kBookFrom + glm::vec3(0, 0.1f, 0));
    case 3: facing(m_turn, {-1, 0, 0.3f}); return shiba(kTinAt + glm::vec3(0.0f, 0.1f, -0.9f));
    default: facing(m_yardTurn, kGanger - kYardFrom); return yard(kYardFrom + glm::vec3(0, 0.1f, 0));
    }
}

std::string Works::roll() const
{
    std::string s = "Works: piles";
    for (int c : m_counts)
        s += " " + std::to_string(c);
    s += ", now " + std::to_string(m_pile.blows()) + "; rivets " + std::to_string(m_caught) + "/" + std::to_string(m_thrown) + ", dropped " + std::to_string(m_dropped) + ", earned " + std::to_string(m_earned) + "; load " +
         std::to_string(int(m_load.left * 100.0f)) + "%";
    return s;
}

} // namespace deck::tokyo
