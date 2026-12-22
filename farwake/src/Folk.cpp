// Everybody and everything else: settlers and raiders, other ships, weather
// that turns, quakes, falling stars, shots in the air, smoke.
#include "Game.h"

#include "destruction/Blast.h"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace farwake {

using glm::dvec3;
using glm::vec3;

void Game::addPuffs(Puff::Kind k, const dvec3& at, int n, float size, float speed, float life, float strength)
{
    const dvec3 up = m_near >= 0 ? world().up(at) : dvec3(0);
    for (int i = 0; i < n && m_puffs.size() < 900; ++i) {
        Puff p;
        p.kind = k;
        p.at = at;
        const vec3 d = vec3(m_rng.range(-1, 1), m_rng.range(-1, 1), m_rng.range(-1, 1));
        p.velocity = d * speed * m_rng.range(0.4f, 1.0f) + vec3(up) * speed * (k == Puff::Spark ? 0.6f : 0.35f);
        p.at += dvec3(d) * double(size) * 0.4;
        p.size = size * m_rng.range(0.6f, 1.2f);
        p.grow = k == Puff::Spark ? 0.0f : size * 0.7f;
        p.life = life * m_rng.range(0.7f, 1.2f);
        p.strength = strength;
        m_puffs.push_back(p);
    }
}

void Game::puffs(float dt)
{
    const vec3 up = m_near >= 0 ? vec3(upHere()) : vec3(0);
    const float g = m_near >= 0 ? world().gravity : 0.0f;
    const bool air = m_near >= 0 && !world().airless();
    for (Puff& p : m_puffs) {
        p.age += dt;
        p.at += dvec3(p.velocity) * double(dt);
        if (p.kind == Puff::Spark)
            p.velocity -= up * g * dt;
        else {
            p.velocity *= std::exp(-dt * (air ? 2.0f : 0.3f));
            if (p.kind == Puff::Dust)
                p.velocity -= up * g * 0.03f * dt;
            else
                p.velocity += up * 1.2f * dt;
            p.size += p.grow * dt;
        }
    }
    std::erase_if(m_puffs, [](const Puff& p) { return p.age > p.life; });
}

// ---- Shots ----

void Game::bolts(float dt)
{
    std::vector<std::pair<dvec3, float>> bangs;
    for (Bolt& b : m_bolts) {
        b.life -= dt;
        if (b.falls && m_near >= 0)
            b.velocity -= world().up(b.at) * double(world().gravity * dt);
        const dvec3 from = b.at, step = b.velocity * double(dt);
        const double len = glm::length(step);
        const dvec3 dir = len > 1e-9 ? step / len : dvec3(0, 0, 1);
        double reach = len;
        bool struck = false;
        // The nearest thing on its way this frame
        auto near = [&](const dvec3& at, double r) {
            const double t = std::clamp(glm::dot(at - from, dir), 0.0, reach);
            if (glm::distance(from + dir * t, at) < r) {
                reach = t;
                return true;
            }
            return false;
        };
        if (m_solids && m_near >= 0) {
            const vec3 a = m_frame.toLocal(from), c = m_frame.toLocal(from + step);
            if (glm::length(a) < 1600)
                if (const auto h = m_solids->ray(a, c); h.hit) {
                    reach = len * double(h.fraction);
                    struck = true;
                }
            const double h = glm::length(fromCentre(from + step)) - world().radius - double(m_globes[size_t(m_near)]->heightAt(from + step));
            if (h < 0 && !struck)
                struck = true;
            if (b.mine) {
                double d = reach;
                if (const int a2 = m_fauna->hit(from, dir, reach, &d); a2 >= 0) {
                    m_fauna->hurt(size_t(a2), b.damage, from);
                    reach = d;
                    struck = true;
                }
            }
            for (Person& p : m_people) {
                if (p.dead >= 0 || (!b.mine && p.role == Person::Raider))
                    continue;
                const dvec3 body = world().center + p.at + world().up(from) * 1.1;
                if (near(body, 0.75)) {
                    p.health -= b.damage;
                    struck = true;
                    if (b.mine && p.role != Person::Raider && !p.angry) {
                        for (Person& q : m_people)
                            if (q.site == p.site)
                                q.angry = true;
                        m_reach[2] = std::max(-1.0f, m_reach[2] - 0.35f);
                        say("The settlers will remember that.");
                    }
                }
            }
        }
        for (Craft& c : m_crafts)
            if (c.hull > 0 && (b.mine || !c.hostile) && near(c.at, double(m_types[size_t(c.type)].length) * 0.5 + 1.5)) {
                c.hull -= b.damage;
                struck = true;
                if (b.mine && !c.hostile) {
                    c.hostile = true;
                    m_reach[int(c.side)] = std::max(-1.0f, m_reach[int(c.side)] - 0.2f);
                    say(c.name + " returns fire.");
                }
            }
        if (b.mine)
            for (Rock& k : m_rocks)
                if (near(k.at, double(k.radius) * 0.9)) {
                    k.health -= b.damage;
                    struck = true;
                }
        if (!b.mine) {
            if (m_mode == Mode::OnFoot && near(m_at + upHere() * 1.0, 0.5)) {
                hurt(b.damage, "a stray argument");
                struck = true;
            } else if ((m_mode == Mode::Flying || m_mode == Mode::Aboard) && near(m_shipAt, double(type().length) * 0.4)) {
                shipHit(b.damage, from);
                struck = true;
            }
        }
        b.at = from + dir * reach;
        if (struck) {
            b.life = 0;
            if (b.blast > 0)
                bangs.push_back({b.at - dir * 0.1, b.blast});
            else {
                addPuffs(Puff::Spark, b.at, 3, b.size * 0.5f, 5, 0.35f, 1);
                if (m_solids && m_near >= 0) {
                    addPuffs(Puff::Dust, b.at, 1, 0.25f, 1.2f, 0.8f, 0.35f);
                    m_solids->shot(fromCentre(b.at), m_frame.dirToLocal(dir), b.damage * 90.0f);
                    if (m_mode == Mode::OnFoot)
                        sound("guns/impact_hard", b.at, 0.4f);
                }
            }
        } else if (b.life <= 0 && b.blast > 0)
            bangs.push_back({b.at, b.blast});
        if (b.falls && m_rng.chance(dt * 40))
            addPuffs(Puff::Smoke, b.at, 1, 0.12f, 0.3f, 0.8f, 0.4f);
    }
    std::erase_if(m_bolts, [](const Bolt& b) { return b.life <= 0; });
    for (const auto& [at, kg] : bangs)
        blast(at, kg, true);
}

// ---- People ----

void Game::talkTo(Person& p)
{
    Rng r(hashOf(p.id, int64_t(m_time / 20)));
    if (p.role == Person::Trader) {
        m_panel = Panel::Trade;
        m_page = 0;
        return;
    }
    m_readTitle = p.name;
    if (p.role == Person::Survivor) {
        if (int(m_crew.size()) + 1 >= std::max(2, type().crew)) {
            m_readText = "\"You have a ship. Does it have a second seat?\"\n\nThe " + type().name + " has no bunk to spare. Come back with a bigger ship.";
        } else {
            m_readText = "\"You are real? Say something only a real person would say.\"\n\n" + p.name + " picks up a small bag, looks once at the wreck, and walks to your ship.\n\nCrew put out fires and mend the hull while you fly.";
            record(m_near).looted.insert(p.id);
            Person c = p;
            c.role = Person::Crew;
            c.at = dvec3(type().inside.entry);
            c.home = c.at;
            m_crew.push_back(c);
            p.health = -1e6f; // gone from here
            p.dead = 1e6f;
            m_reach[2] = std::min(1.0f, m_reach[2] + 0.15f);
        }
        m_panel = Panel::Read;
        return;
    }
    if (p.role == Person::Crew) {
        static const char* k[] = {"\"I slept. Actually slept. Did you know the hull hums in B flat?\"", "\"If we find another wreck, let me go in first. I know what they leave by the door.\"",
                                  "\"I have mended worse with less. Do not tell me how much worse.\"", "\"There is a planet behind us I would not have minded staying on. Keep flying.\"", "\"Raiders shoot at the engines first. So I live near the engines.\""};
        m_readText = k[r.pick(5)];
        m_panel = Panel::Read;
        return;
    }
    static const char* k[] = {"\"We came for a season. That was eleven seasons ago.\"", "\"The rain here tastes of coins. You get used to it, and then you miss it.\"", "\"Do not dig east of the well. We dug east of the well.\"",
                              "\"The ships with red lamps are not here to trade.\"", "\"My daughter named the hill. My son named the thing that lives under it.\"", "\"If you build near us, build something with windows.\""};
    m_readText = k[r.pick(6)];
    // They tell you about something nearby.
    const Site* best = nullptr;
    for (const Site& s : m_sites)
        if (s.kind != SiteKind::Settlement && glm::distance(s.at, fromCentre(m_at)) > 150 && (!best || r.chance(0.4f)))
            best = &s;
    if (best) {
        m_readText += "\n\nThey point you to " + best->name + ", " + distanceText(glm::distance(best->at, fromCentre(m_at))) + " away. It is on your compass.";
        m_pinged.push_back({siteName(best->kind), world().center + best->at, {1.0f, 0.75f, 0.3f}});
        m_ping = 0;
    }
    m_panel = Panel::Read;
}

void Game::folk(float dt)
{
    for (Person& c : m_crew) { // wander about the ship
        c.think -= dt;
        const Interior& in = type().inside;
        if (c.think < 0) {
            c.think = m_rng.range(3, 12);
            const Station& s = in.stations[size_t(m_rng.pick(int(in.stations.size())))];
            c.home = m_ship.fires.empty() ? dvec3(s.at) : dvec3(vec3(m_ship.fires.front()));
        }
        const vec3 at(c.at), to = vec3(c.home) - at;
        const float d = glm::length(glm::vec2(to.x, to.z));
        c.pace = d > 0.9f ? 1.2f : 0.0f;
        if (c.pace > 0) {
            const vec3 dir = glm::normalize(vec3(to.x, 0, to.z));
            const vec3 next = in.walk(at, dir * c.pace * dt);
            if (glm::distance(next, at) < c.pace * dt * 0.2f)
                c.think = std::min(c.think, 0.3f);
            c.at = dvec3(next);
            c.ahead = glm::normalize(c.ahead + dvec3(dir) * double(dt) * 6.0);
            c.stride += c.pace * dt * 0.7f;
        }
    }
    if (m_near < 0 || !m_fauna)
        return;
    const Planet& p = world();
    const bool foot = m_mode == Mode::OnFoot;
    const dvec3 me = foot ? m_at : m_shipAt;
    const float day = float(glm::dot(m_system.toStar(m_time), p.up(me)));
    const FaunaEvents ev = m_fauna->update(dt, me, foot, smooth(0.1f, -0.15f, day));
    if (ev.bitten > 0)
        hurt(ev.bitten, "something with teeth");
    for (const auto& [k, at] : ev.calls) {
        const Beast& b = m_fauna->kinds()[size_t(k)];
        sound(b.voice.c_str(), at, 0.9f, b.voicePitch);
    }
    for (const int k : ev.killed) {
        give(Item::Carbon, 3 + int(m_fauna->kinds()[size_t(k)].size * 6));
        ++m_kills;
    }
    for (Person& c : m_people) {
        if (c.dead >= 0) {
            c.dead += dt;
            continue;
        }
        if (c.health <= 0) {
            c.dead = 0;
            record(m_near).looted.insert(c.id);
            if (c.role == Person::Raider) {
                m_credits += 80;
                say("Raider down. 80 credits.", 3);
                m_reach[1] = std::max(-1.0f, m_reach[1] - 0.05f);
                m_reach[2] = std::min(1.0f, m_reach[2] + 0.05f);
                if (m_rng.chance(0.4f))
                    give(m_rng.chance(0.5f) ? Item::Charge : Item::Circuit, 1);
            }
            continue;
        }
        const dvec3 at = p.center + c.at;
        const double away = glm::distance(at, me);
        if (away > 500)
            continue;
        const dvec3 up = p.up(at);
        const bool fight = foot && away < 90 && (c.role == Person::Raider || c.angry);
        dvec3 goal = c.home;
        c.think -= dt;
        c.cool -= dt;
        float want = 0;
        if (fight) {
            const dvec3 to = fromCentre(me) - c.at;
            if (away > 28)
                goal = fromCentre(me), want = 4.2f;
            else {
                if (c.think < 0) {
                    c.think = m_rng.range(1.0f, 2.6f);
                    c.home = c.at + glm::normalize(glm::cross(up, to)) * double(m_rng.range(-7, 7));
                }
                goal = c.home;
                want = 2.8f;
            }
            if (away < 60 && c.cool <= 0) {
                c.cool = m_rng.range(0.5f, 1.5f);
                const dvec3 from = at + up * 1.35;
                const vec3 a = m_frame.toLocal(from), b = m_frame.toLocal(m_at + up * 1.3);
                if (const auto h = m_solids->ray(a, b); !h.hit || h.fraction > 0.97f) {
                    Bolt s;
                    s.at = from + glm::normalize(to) * 0.7;
                    const double miss = away * 0.035;
                    s.velocity = glm::normalize(m_at + up * 1.1 + dvec3(m_rng.range(-1, 1), m_rng.range(-1, 1), m_rng.range(-1, 1)) * miss - from) * 160.0;
                    s.damage = 9.0f * m_universe.hostility;
                    s.mine = false;
                    s.color = {1.0f, 0.2f, 0.1f};
                    m_bolts.push_back(s);
                    sound("guns/pistol", from, 0.8f, 1.1f);
                }
            }
        } else if (c.think < 0 && c.role != Person::Survivor && c.role != Person::Trader) {
            c.think = m_rng.range(4, 14);
            const glm::dmat3 a = axesFor(up, c.ahead);
            const Site* s = nullptr;
            for (const Site& q : m_sites)
                if (q.id == c.site)
                    s = &q;
            if (s)
                c.home = s->at + (a[0] * double(m_rng.range(-1, 1)) + a[2] * double(m_rng.range(-1, 1))) * double(c.role == Person::Raider ? s->radius + 6 : 9.0f);
            goal = c.home;
        }
        dvec3 to = goal - c.at;
        to -= up * glm::dot(to, up);
        const double left = glm::length(to);
        if (want == 0)
            want = 1.3f;
        c.pace += ((left > 0.8 ? want : 0.0f) - c.pace) * std::min(1.0f, dt * 5);
        if (left > 0.8) {
            const dvec3 dir = to / left;
            const vec3 a = m_frame.toLocal(at + up * 1.0);
            if (m_solids->ray(a, a + m_frame.dirToLocal(dir) * 0.7f).hit) { // a wall: try elsewhere
                c.think = std::min(c.think, 0.2f);
                c.pace = 0;
                c.home = c.at;
            } else {
                const dvec3 next = at + dir * double(c.pace * dt);
                c.at = fromCentre(m_globes[size_t(m_near)]->onGround(next));
                c.ahead = glm::normalize(c.ahead + dir * double(dt) * 7.0);
            }
            c.stride += c.pace * dt * 0.62f;
        }
        if (fight || (away < 4 && foot)) {
            const dvec3 look = fromCentre(me) - c.at;
            c.ahead = glm::normalize(c.ahead + glm::normalize(look - up * glm::dot(look, up)) * double(dt) * 10.0);
        }
    }
}

// ---- Other ships ----

void Game::crafts(float dt)
{
    const bool docked = m_landing == Landing::Docked;
    double alt = 1e18;
    const int near = m_system.nearest(m_shipAt, &alt);
    m_craftIn -= dt;
    if (m_craftIn < 0 && m_landing == Landing::Air && !docked && m_warp < 0 && m_crafts.size() < 5 && glm::length(m_shipVelocity) < 6000) {
        m_craftIn = m_rng.range(35, 90);
        const bool pirates = m_rng.chance(m_system.piracy * 0.55f * m_universe.hostility * (m_reach[1] > 0.4f ? 0.2f : 1.0f));
        const int n = pirates ? 1 + m_rng.pick(2 + int(m_system.piracy * 2)) : 1;
        const dvec3 d = glm::normalize(dvec3(m_rng.range(-1, 1), m_rng.range(-0.3f, 0.3f), m_rng.range(-1, 1)));
        for (int i = 0; i < n; ++i) {
            Craft c;
            c.id = m_rng.next();
            c.side = pirates ? Faction::Pirates : Faction::Traders;
            c.type = pirates ? m_rng.pick(2) : 1 + m_rng.pick(3);
            c.hostile = pirates || m_reach[0] < -0.5f;
            c.name = makeName(c.id, 1) + (pirates ? "'s Teeth" : " Freight");
            c.at = m_shipAt + d * 2600.0 + dvec3(double(i) * 60, 0, double(i) * 40);
            if (near >= 0 && m_system.planets[size_t(near)].altitude(c.at) < 1500)
                c.at += m_system.planets[size_t(near)].up(c.at) * 3500.0;
            c.goal = pirates ? m_shipAt : m_system.station;
            c.hull = m_types[size_t(c.type)].hull * (pirates ? 0.45f : 0.7f);
            c.velocity = -d * 200.0;
            m_crafts.push_back(c);
        }
        say(pirates ? "Ships closing. Red lamps." : "A freighter on the scope.", 5);
        if (pirates)
            m_sounds->flat("ui/sting_hit", 0.6f);
    }
    for (Craft& c : m_crafts) {
        const ShipType& t = m_types[size_t(c.type)];
        const dvec3 to = (c.hostile ? m_shipAt : c.goal) - c.at;
        const double d = std::max(1.0, glm::length(to));
        c.think -= dt;
        c.cool -= dt;
        if (c.landed >= 0) { // a trader on a base's pad
            c.landed += dt;
            if (c.landed > 90)
                c.hull = -1e9f;
            continue;
        }
        dvec3 want = to / d;
        if (c.hostile) {
            if (c.think < 0)
                c.think = m_rng.range(5, 10);
            if (d < 260 || c.think < 2.2f) // break off, come round again
                want = glm::normalize(-want + c.axes[0] * 1.2 + c.axes[1] * 0.5);
        } else if (d < 500)
            c.hull = -1e9f; // docked
        for (const Planet& p : m_system.planets) // keep out of the ground
            if (const double a = p.altitude(c.at); a < 1500)
                want = glm::normalize(want + p.up(c.at) * (1.0 - a / 1500.0) * 3.0);
        const dvec3 ahead = glm::normalize(-c.axes[2] + want * double(dt) * double(t.agility) * 1.3);
        const dvec3 lean = glm::normalize(c.axes[1] + want * double(dt) * 1.5);
        c.axes[2] = -ahead;
        c.axes[0] = glm::normalize(glm::cross(lean, c.axes[2]));
        c.axes[1] = glm::cross(c.axes[2], c.axes[0]);
        const double speed = c.hostile ? std::clamp(glm::length(m_shipVelocity) * 1.05 + 60.0, 160.0, 1400.0) * (d > 1500 ? 1.8 : 1.0) : 320.0;
        c.velocity += (ahead * speed - c.velocity) * std::min(1.0, double(dt) * 1.2);
        c.at += c.velocity * double(dt);
        if (c.hostile && d < 1300 && glm::dot(ahead, to / d) > 0.985 && c.cool <= 0 && !docked) {
            c.cool = 0.32f;
            Bolt b;
            b.at = c.at + ahead * double(t.length) * 0.6;
            const double when = d / 1100.0;
            const dvec3 aim = m_shipAt + m_shipVelocity * when + dvec3(m_rng.range(-1, 1), m_rng.range(-1, 1), m_rng.range(-1, 1)) * (d * 0.02);
            b.velocity = glm::normalize(aim - b.at) * 1100.0 + m_shipVelocity * 0.0;
            b.damage = 5.0f * m_universe.hostility * (0.7f + type().hull / 700.0f);
            b.mine = false;
            b.life = 1.8f;
            b.size = 0.4f;
            b.color = {1.0f, 0.2f, 0.1f};
            m_bolts.push_back(b);
        }
        if (c.hull <= 0 && c.hull > -1e8f) {
            addPuffs(Puff::Fire, c.at, 26, t.length * 0.22f, 30, 1.4f, 1);
            addPuffs(Puff::Smoke, c.at, 12, t.length * 0.3f, 14, 5, 0.6f);
            addPuffs(Puff::Spark, c.at, 40, 0.5f, 70, 2, 1);
            m_sounds->flat("fire/explosion_far", 0.9f);
            m_shake = std::max(m_shake, 0.25f);
            if (c.side == Faction::Pirates) {
                m_credits += 260;
                m_reach[0] = std::min(1.0f, m_reach[0] + 0.06f);
                m_reach[2] = std::min(1.0f, m_reach[2] + 0.04f);
                m_reach[1] = std::max(-1.0f, m_reach[1] - 0.08f);
                say("Pirate destroyed. 260 credits.");
                if (m_rng.chance(0.2f))
                    give(Item(int(Item::PartPulse) + m_rng.pick(2)), 1);
            } else {
                m_reach[0] = std::max(-1.0f, m_reach[0] - 0.4f);
                m_reach[1] = std::min(1.0f, m_reach[1] + 0.2f);
                give(Item::Circuit, 5);
            }
        }
    }
    std::erase_if(m_crafts, [&](const Craft& c) { return c.hull <= 0 || glm::distance(c.at, m_shipAt) > 30000; });
}

// ---- Bases: raids, traders, turrets, planters ----

void Game::bases(float dt)
{
    if (m_near < 0)
        return;
    PlanetRecord& r = record(m_near);
    const dvec3 here = fromCentre(m_mode == Mode::OnFoot ? m_at : m_shipAt);
    for (BaseRecord& b : r.bases) {
        const double away = glm::distance(b.at, here);
        for (PlacedPiece& p : b.pieces) {
            if (Piece(p.piece) == Piece::Planter)
                p.timer += dt;
            if (Piece(p.piece) == Piece::Turret && away < 300) {
                p.timer -= dt;
                const dvec3 at = world().center + b.at + b.axes * dvec3(p.at) + b.axes[1] * 1.45;
                if (p.timer <= 0) {
                    dvec3 aim(0);
                    double best = 70;
                    for (const Person& q : m_people)
                        if (q.dead < 0 && (q.role == Person::Raider || q.angry))
                            if (const double d = glm::distance(world().center + q.at, at); d < best)
                                best = d, aim = world().center + q.at + b.axes[1];
                    for (const Animal& a : m_fauna->animals())
                        if (a.dead < 0 && m_fauna->kinds()[size_t(a.kind)].temper == Temper::Fierce)
                            if (const double d = glm::distance(world().center + a.at, at); d < best * 0.6)
                                best = d, aim = world().center + a.at + b.axes[1] * 0.6;
                    p.timer = 0.4f;
                    if (best < 70) {
                        Bolt s;
                        s.at = at + glm::normalize(aim - at) * 1.0;
                        s.velocity = glm::normalize(aim - at) * 300.0;
                        s.damage = 14;
                        m_bolts.push_back(s);
                        sound("guns/smg", at, 0.6f);
                    }
                }
            }
        }
        if (away > 90 || m_mode != Mode::OnFoot)
            continue;
        m_raidIn -= dt;
        if (m_raidIn > 0)
            continue;
        m_raidIn = m_rng.range(260, 520);
        const bool pad = std::any_of(b.pieces.begin(), b.pieces.end(), [](const PlacedPiece& p) { return Piece(p.piece) == Piece::Pad; });
        if (pad && m_reach[0] > -0.3f && m_rng.chance(0.55f)) {
            const auto p = std::find_if(b.pieces.begin(), b.pieces.end(), [](const PlacedPiece& q) { return Piece(q.piece) == Piece::Pad; });
            const dvec3 at = world().center + b.at + b.axes * dvec3(p->at);
            if (glm::distance(at, m_shipAt) > 20) {
                Craft c;
                c.type = 0;
                c.name = makeName(m_rng.next(), 1) + " Freight";
                c.at = at + b.axes[1] * double(m_types[0].legs + 0.2f);
                c.axes = b.axes;
                c.landed = 0;
                m_crafts.push_back(c);
                Person t;
                t.id = m_rng.next();
                t.role = Person::Trader;
                t.name = makeName(t.id, 1);
                t.at = t.home = fromCentre(m_globes[size_t(m_near)]->onGround(at + b.axes[0] * 4.0));
                m_people.push_back(t);
                say("A trader sets down on your pad.", 7);
                sound("fire/jet_fire_2", at, 0.9f);
            }
        } else if (m_rng.chance(0.3f + m_system.piracy * 0.5f) && m_reach[1] < 0.5f && b.structural() > 2) {
            const int n = 2 + m_rng.pick(3);
            const double a = double(m_rng.range(0, 6.28f));
            for (int i = 0; i < n; ++i) {
                Person q;
                q.id = m_rng.next();
                q.role = Person::Raider;
                q.name = "Raider";
                q.at = q.home = fromCentre(m_globes[size_t(m_near)]->onGround(world().center + b.at + (b.axes[0] * std::cos(a + i * 0.12) + b.axes[2] * std::sin(a + i * 0.12)) * 70.0));
                m_people.push_back(q);
            }
            say("Raiders at " + b.name + ".", 7);
            m_sounds->flat("ui/sting_hit", 0.7f);
        }
    }
}

// ---- A world's moods ----

void Game::moods(float dt)
{
    m_sky.flash = std::max(0.0f, m_sky.flash - dt * 4.0f);
    if (m_near < 0) {
        m_sky.stormAmount = std::max(0.0f, m_sky.stormAmount - dt * 0.3f);
        m_quake = m_shower = 0;
        return;
    }
    const Planet& p = world();
    const dvec3 me = m_mode == Mode::OnFoot ? m_at : m_shipAt;
    // Weather comes and goes on its own slow clock, the same for everyone who is here at that time.
    const float w = noise3(uint32_t(p.seed), m_time / 260.0, 3.7, 9.1) * 0.5f + 0.5f;
    const float want = p.storm == 0 ? 0.0f : smooth(1.0f - p.storminess - 0.12f, 1.0f - p.storminess + 0.12f, w);
    m_sky.storm = Storm(p.storm);
    m_sky.stormAmount += (want - m_sky.stormAmount) * std::min(1.0f, dt * 0.25f);
    if (Storm(p.storm) == Storm::Rain && m_sky.stormAmount > 0.7f) {
        m_flashIn -= dt;
        if (m_flashIn < 0) {
            m_flashIn = m_rng.range(4, 16);
            m_sky.flash = 1;
            m_sounds->flat(m_rng.chance(0.4f) ? "weather/thunder_near" : "weather/thunder_far", 0.7f);
        }
    }
    m_moodIn -= dt;
    if (m_moodIn < 0 && m_mode == Mode::OnFoot) {
        m_moodIn = m_rng.range(150, 420);
        const float x = m_rng.unit();
        if (x < 0.4f && !p.sea) {
            m_quake = 9;
            say("The ground is moving.", 5);
        } else if (x < 0.55f) {
            m_quake = 7;
            say("The ground is moving.", 5);
        } else if (x < 0.85f || p.airless()) {
            m_shower = 40;
            say("Falling stars. Some of them are landing.", 7);
        }
    }
    if (m_quake > 0) {
        m_quake -= dt;
        m_shake = std::max(m_shake, 0.35f * smooth(0, 2, m_quake));
        m_sounds->loop("collapse/rubble_slide_1", 0.6f, 0.45f, 400);
        if (m_rng.chance(dt * 1.6f) && m_solids)
            for (auto& b : m_solids->buildings())
                if (b->structure && glm::distance(b->at, fromCentre(me)) < 160 && m_rng.chance(0.35f)) {
                    // Shake something loose, high up.
                    const auto& c = b->structure->chunks();
                    if (!c.empty()) {
                        const auto& k = c[size_t(m_rng.pick(int(c.size())))];
                        if (k.attached && k.centroid.y > b->spec.baseY + 1.0f && !b->base)
                            m_solids->shot(b->toPlanet(k.centroid), vec3(0, -1, 0), 4.0e5f);
                    }
                }
        if (m_fauna && m_rng.chance(dt))
            m_fauna->scare(me, 220);
    }
    if (m_shower > 0) {
        m_shower -= dt;
        if (m_rng.chance(dt * 0.9f)) {
            const dvec3 up = p.up(me);
            const glm::dmat3 a = axesFor(up, m_headAhead);
            Meteor m;
            const dvec3 land = me + (a[0] * double(m_rng.range(-1, 1)) + a[2] * double(m_rng.range(-1, 1))) * 420.0;
            const dvec3 in = glm::normalize(up * 1.0 + a[0] * 0.7 + a[2] * 0.3);
            m.at = land + in * 2600.0;
            m.velocity = -in * 620.0;
            m.size = m_rng.range(0.6f, 2.2f);
            m_meteors.push_back(m);
        }
    }
    for (Meteor& m : m_meteors) {
        m.at += m.velocity * double(dt);
        if (m_rng.chance(dt * 45)) {
            addPuffs(Puff::Fire, m.at, 1, m.size * 1.6f, 1, 0.7f, 1);
            addPuffs(Puff::Smoke, m.at, 1, m.size * 1.4f, 1, 3.5f, 0.35f);
        }
        if (glm::length(fromCentre(m.at)) < p.radius + double(m_globes[size_t(m_near)]->heightAt(m.at)) + 0.5) {
            const dvec3 at = m_globes[size_t(m_near)]->onGround(m.at, 0.1);
            const bool wet = p.sea && glm::length(fromCentre(at)) < p.radius;
            if (!wet) {
                blast(at, 3.0f * m.size, false);
                // What fell is worth having.
                m_pinged.push_back({"Fallen star", at, {1.0f, 0.6f, 0.3f}});
                m_ping = 0;
                m_fallen.push_back({fromCentre(at), int(m.size * 6) + 3});
            }
            m.size = 0;
        }
    }
    std::erase_if(m_meteors, [](const Meteor& m) { return m.size <= 0; });
    if (m_mode == Mode::OnFoot)
        for (size_t i = 0; i < m_fallen.size(); ++i)
            if (glm::distance(m_fallen[i].first, fromCentre(m_at)) < 3.0) {
                m_prompt = "E  Take the star iron";
                if (m_panel == Panel::None && m_window.wasKeyPressed(redline::Key::E)) {
                    give(Item::Voidglass, m_fallen[i].second);
                    m_fallen.erase(m_fallen.begin() + ptrdiff_t(i));
                }
                break;
            }
}

} // namespace farwake
