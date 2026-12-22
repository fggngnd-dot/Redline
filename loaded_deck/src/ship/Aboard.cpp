#include "Aboard.h"
#include "Pool.h"

#include "../Attire.h"

#include <Jolt/Physics/Collision/Shape/MeshShape.h>

#include <algorithm>

namespace deck {
using hall::Thing;
using redline::Key;

namespace {
constexpr int kKeyPrice = 60;
glm::vec3 facing(float yaw, float pitch) { return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)}; }

void addSolid(redline::physics::PhysicsWorld& world, const redline::MeshData& d)
{
    JPH::TriangleList tris;
    for (size_t i = 0; i + 2 < d.indices.size(); i += 3) {
        JPH::Float3 v[3];
        for (size_t k = 0; k < 3; ++k) {
            const glm::vec3 p = d.vertices[d.indices[i + k]].position + d.origin;
            v[k] = JPH::Float3(p.x, p.y, p.z);
        }
        tris.push_back(JPH::Triangle(v[0], v[1], v[2]));
    }
    const JPH::Ref<JPH::Shape> shape = JPH::MeshShapeSettings(tris).Create().Get();
    world.addStatic(shape, glm::vec3(0.0f));
}
} // namespace

Aboard::Aboard(const Kit& kit, const People& people, uint64_t seed) : m_kit(kit), m_people(people), m_company(seed), m_hall(kit), m_cabin(kit), m_rivals(m_props, seed), m_ship(seed), m_pumps(kit, seed)
{
    for (const hall::Spot& s : hall::spots())
        switch (s.thing) {
        case Thing::Roulette: m_tables.push_back(makeRoulette(s, kit, m_props)); break;
        case Thing::Craps: m_tables.push_back(makeCraps(s, kit, m_props)); break;
        case Thing::Blackjack: m_tables.push_back(makeBlackjack(s, kit, m_props, seed + m_tables.size())); break;
        case Thing::Slot: m_tables.push_back(makeSlot(s, kit, m_props, seed + m_tables.size())); break;
        case Thing::Pusher: m_tables.push_back(makePusher(s, kit, m_props)); break;
        case Thing::Pool: m_tables.push_back(makePool(s, kit, m_props, people, seed)); break;
        case Thing::Stud: m_tables.push_back(makeStud(s, kit, m_props, m_rivals, seed)); break;
        default: m_tables.push_back(nullptr); break; // the bar, the cage and the doors
        }
    addSolid(m_physics, Hall::solid());
    addSolid(m_physics, Cabin::solid());
    redline::MeshBuilder pumps;
    PumpRoom::solid(pumps);
    addSolid(m_physics, pumps.data());
    m_feet = std::make_unique<redline::physics::CharacterController>(m_physics, redline::physics::CharacterSettings{.height = 1.72f}, glm::vec3(0, 0.02f, 18.6f));
}

void Aboard::showPool(float seconds, float lean, float bow)
{
    for (size_t i = 0; i < m_tables.size(); ++i)
        if (hall::spots()[i].thing == Thing::Pool) {
            deck::showPool(*m_tables[i], seconds, lean, bow);
            sit(int(i));
        }
}

void Aboard::enter() { stand({0.0f, 0.02f, 18.6f}, 0.0f, 0.0f); }

void Aboard::stand(const glm::vec3& feet, float yaw, float pitch)
{
    m_feet->teleport(feet);
    m_yaw = yaw;
    m_pitch = pitch;
    m_at = -1;
    m_leaving = m_below = false;
    m_going = Going::No;
}

void Aboard::below()
{
    stand(PumpRoom::inside(), 0.0f, 0.0f);
    m_below = true;
    m_pumps.enter();
}

void Aboard::watch(float dt, Night& night)
{
    // A list the sea didn't give her: the pit feels it, and in the end the bridge puts it right.
    const float lean = std::abs(m_ship.ballast());
    if (lean > 0.3f && !m_below)
        night.heat = std::min(99.0f, night.heat + (lean - 0.3f) * 0.45f * dt);
    m_list = lean > 0.3f ? m_list + lean * dt : 0.0f;
    if (m_list > 210.0f && !m_levelling && !m_below) {
        m_levelling = true;
        night.say("The bridge has felt the list. They're pumping her level.", 6.0f);
    }
    if (m_levelling) {
        m_ship.pump(m_ship.ballast() > 0.0f ? -1.0f : 1.0f);
        if (lean < 0.02f) {
            m_ship.pump(0.0f);
            m_ship.setBallast(0.0f);
            m_levelling = false;
            m_list = 0.0f;
        }
    }
    if (night.heat > 70.0f && !m_warned) {
        m_warned = true;
        night.say("The pit boss is watching you. Lie low, or have a drink.", 6.0f);
    } else if (night.heat < 50.0f)
        m_warned = false;
    if (night.heat >= 100.0f && m_going == Going::No && (m_at < 0 || m_tables[size_t(m_at)]->mayLeave()))
        m_going = Going::Out;
    // Through doors in the dark.
    if (m_going == Going::No) {
        m_dark = std::max(0.0f, m_dark - dt * 1.6f);
        return;
    }
    m_dark += dt * 1.8f;
    if (m_dark < 1.0f)
        return;
    m_dark = 1.0f;
    const Going to = std::exchange(m_going, Going::No);
    if (to == Going::Down) {
        below();
        night.say("The pump room. The engineer comes round now and then.", 6.0f);
    } else if (to == Going::Up)
        stand({8.0f, 0.02f, 18.9f}, 0.0f, 0.0f);
    else { // two men in dinner jackets
        const int fine = night.cash / 4;
        night.cash -= fine;
        night.heat = 35.0f;
        night.barredUntil = night.hour + 1.0f;
        ++night.thrownOut;
        m_ship.pump(0.0f);
        stand({0.0f, 0.02f, 18.6f}, 0.0f, 0.0f);
        if (to == Going::Caught)
            night.key = false;
        night.say(std::string(to == Going::Caught ? "Caught below decks." : "\"The house has had enough of you.\"") + (fine > 0 ? " They keep " + dollars(fine) + " and" : " They") +
                      " put you on the launch.", 8.0f);
        m_leaving = true;
    }
}

Stage Aboard::stage() const
{
    Stage s;
    s.turn = yawed(kHeading) * glm::mat3(glm::rotate(glm::mat4(1.0f), -m_ship.pitch(), glm::vec3(1, 0, 0)) * glm::rotate(glm::mat4(1.0f), -m_ship.roll(), glm::vec3(0, 0, 1)));
    s.at = kAnchorage + glm::vec3(0, m_ship.heave(), 0);
    return s;
}

void Aboard::walk(float dt, const redline::Window& w)
{
    if (w.isCursorCaptured()) {
        m_yaw += w.mouseDelta().x * 0.0022f;
        m_pitch = std::clamp(m_pitch - w.mouseDelta().y * 0.0022f, -1.4f, 1.4f);
    }
    const glm::vec3 ahead = facing(m_yaw, 0.0f), side{-ahead.z, 0, ahead.x};
    glm::vec3 go = ahead * float(int(w.isKeyDown(Key::W)) - int(w.isKeyDown(Key::S))) + side * float(int(w.isKeyDown(Key::D)) - int(w.isKeyDown(Key::A)));
    if (glm::length(go) > 0.01f) {
        go = glm::normalize(go) * (w.isKeyDown(Key::LeftShift) ? 3.4f : 1.8f);
        // Uphill is slower, and she shoves you about.
        const glm::vec3 g = m_ship.gravity();
        go += glm::vec3(g.x, 0, g.z) * 0.22f;
    }
    m_fall = m_feet->onGround() ? -0.5f : m_fall - kG * dt;
    m_feet->update(dt, go + glm::vec3(0, m_fall, 0));
    m_bob += glm::length(glm::vec2(go.x, go.z)) * dt;
}

void Aboard::useThings(const redline::Window& w, Night& night)
{
    // The thing nearest in front of you.
    m_near = -1;
    float best = 1.0f;
    const glm::vec3 feet = m_feet->position(), ahead = facing(m_yaw, 0.0f);
    const auto& spots = hall::spots();
    for (size_t i = 0; i < spots.size(); ++i) {
        const hall::Spot& s = spots[i];
        const glm::vec3 local = glm::transpose(yawed(s.yaw)) * (feet - s.at);
        const glm::vec2 out = glm::max(glm::abs(glm::vec2(local.x, local.z)) - glm::vec2(s.half.x, s.half.z), glm::vec2(0.0f));
        glm::vec3 to = s.at - feet;
        to.y = 0;
        const float d = glm::length(out);
        if (d < best && (glm::length(to) < 0.4f || glm::dot(glm::normalize(to), ahead) > 0.25f)) {
            best = d;
            m_near = int(i);
        }
    }
    if (m_near < 0)
        return;
    const hall::Spot& s = spots[size_t(m_near)];
    if (s.thing == Thing::Bar && !night.key && w.wasKeyPressed(Key::F)) {
        if (night.pay(kKeyPrice)) {
            night.key = true;
            night.sound("coins/drop_metal", s.at + glm::vec3(0, 1.1f, 0));
            night.say("He wipes the counter. When the cloth moves on, there's a key under your hand.", 6.0f);
        } else
            night.say("\"" + dollars(kKeyPrice) + ", sir, and I never saw you.\"");
    }
    if (!w.wasKeyPressed(Key::E))
        return;
    switch (s.thing) {
    case Thing::Bar:
        if (night.drunk > 0.85f)
            night.say("\"I think you've had enough, sir. Sea's rough tonight.\"");
        else if (night.pay(3)) {
            night.drunk = std::min(1.0f, night.drunk + 0.22f);
            night.heat = std::max(0.0f, night.heat - 14.0f);
            night.sound("room/glass_clink", s.at + glm::vec3(0, 1.1f, 0));
            night.say("Whisky, $3. Nobody watches a drunk so closely.");
        }
        break;
    case Thing::Cashier:
        if (night.debt <= 0)
            night.say("\"Your friend in Shimbashi has been paid, sir.\"");
        else if (night.cash >= night.debt) {
            night.cash -= night.debt;
            night.debt = 0;
            night.sound("chips/pile_push", s.at + glm::vec3(0, 1.1f, 0));
        } else
            night.say("\"We can wire it to Shimbashi when you have all " + dollars(night.debt) + ". He won't take part.\"", 6.0f);
        break;
    case Thing::Gangway: m_leaving = true; break;
    case Thing::CrewDoor: 
        if (!night.key)
            night.say("Locked. The pump room is somewhere below. The barman might know a way.");
        else if (night.heat > 70.0f)
            night.say("The guard shakes his head. Too many eyes on you just now.");
        else {
            m_going = Going::Down;
            night.sound("metal/bang", s.at);
        }
        break;
    case Thing::DeckDoor: {
        const bool out = feet.x < 11.3f;
        stand(out ? pool::kDoorOut : pool::kDoorIn, out ? kPi * 0.75f : -kPi * 0.5f, 0.0f);
        night.sound("metal/bang", s.at, 0.5f);
        break;
    }
    case Thing::CabinDoor:
        if (cabin::holds(feet))
            stand(cabin::kOut, kPi, 0.0f);
        else if (night.hour < cabin::kFrom) {
            night.say("Locked. \"The Captain receives at ten, sir. A thousand dollars to sit down.\"", 5.0f);
            break;
        } else if (!cabin::open(night.hour)) {
            night.say("Locked. The Captain's on the bridge.");
            break;
        } else if (night.cash < 1000) {
            night.say("\"The Captain's game, sir. You'd want a thousand dollars to sit down.\"", 5.0f);
            break;
        } else
            stand(cabin::kIn, 0.0f, 0.0f);
        m_dark = 1.0f; // and it lifts
        night.sound("metal/bang", s.at, 0.35f);
        break;
    default:
        sit(m_near);
        break;
    }
}

bool Aboard::update(float dt, const redline::Window& w, const Weather& weather, Night& night)
{
    m_window = glm::vec2(w.framebufferSize());
    m_ship.setSea(weather.sea);
    m_ship.step(dt);
    const glm::vec3 g = m_ship.gravity();
    m_hall.step(dt, g);
    const glm::vec3 feet = m_feet->position();
    const bool cabin = inCabin();
    m_cabin.step(dt, g);
    m_company.others(m_rivals.discs());
    m_company.update(dt, {feet, m_at >= 0 ? m_tables[size_t(m_at)]->toShip(m_tables[size_t(m_at)]->seat().eye) : feet, m_yaw, cabin ? -1 : m_at, m_below || cabin}, m_ship, &w, night);
    m_rivals.update(dt, {feet, m_at >= 0 ? m_tables[size_t(m_at)]->toShip(m_tables[size_t(m_at)]->seat().eye) : feet, m_yaw, m_at, cabin, m_below}, m_tables, m_company, w.wasKeyPressed(Key::T), w.wasKeyPressed(Key::Y), night);
    watch(dt, night);
    if (m_going != Going::No && m_at < 0)
        ; // on the ladder
    else if (m_below) {
        walk(dt, w);
        if (m_pumps.update(dt, m_feet->position(), facing(m_yaw, 0.0f), w, m_ship, night))
            m_going = Going::Caught;
        else if (m_pumps.atDoor() && w.wasKeyPressed(Key::E)) {
            if (m_pumps.doorBusy())
                night.say("Not now. He'd walk straight into you.");
            else
                m_going = Going::Up;
        }
    } else if (m_at < 0) {
        walk(dt, w);
        useThings(w, night);
    } else {
        m_lean = std::min(1.0f, m_lean + dt * 2.2f);
        Table& t = *m_tables[size_t(m_at)];
        const Table::Seat seat = t.seat();
        Hands h;
        h.eye = t.toShip(seat.eye);
        const glm::vec3 f = glm::normalize(t.toShip(seat.look) - h.eye), r = glm::normalize(glm::cross(f, glm::vec3(0, 1, 0))), u = glm::cross(r, f);
        h.pointer = w.cursorPosition() / glm::max(m_window, glm::vec2(1.0f)) * 2.0f - 1.0f + unsteady(night.drunk, float(w.time()));
        const float tall = std::tan(radians(seat.fov) * 0.5f);
        h.ray = glm::normalize(f + r * (h.pointer.x * tall * m_window.x / std::max(m_window.y, 1.0f)) - u * (h.pointer.y * tall));
        h.click = w.wasMousePressed(redline::MouseButton::Left);
        h.rightClick = w.wasMousePressed(redline::MouseButton::Right);
        h.act = w.wasKeyPressed(Key::Space);
        const bool held = w.isKeyDown(Key::Space);
        h.actUp = m_spaceHeld && !held;
        h.actHeld = held;
        m_spaceHeld = held;
        h.again = w.wasKeyPressed(Key::R);
        h.tapBall = w.wasKeyPressed(Key::F);
        h.tapZero = w.wasKeyPressed(Key::G);
        constexpr Key num[] = {Key::Num1, Key::Num2, Key::Num3, Key::Num4};
        for (int i = 0; i < 4; ++i)
            h.key[i] = w.wasKeyPressed(num[i]);
        h.scroll = w.scrollDelta();
        const bool round = m_glancing || w.isKeyDown(Key::Q);
        if (round) { // eyes off the felt: nothing you click counts
            m_glance = m_glancing ? m_glance : h.pointer;
            h.click = h.rightClick = false;
        }
        m_round = std::clamp(m_round + (round ? dt : -dt) * 3.0f, 0.0f, 1.0f);
        t.play(h, night);
        if (w.wasKeyPressed(Key::E)) {
            if (t.mayLeave())
                m_at = -1;
            else
                night.say("Finish what you've started first.");
        }
    }
    for (size_t i = 0; i < m_tables.size(); ++i)
        if (m_tables[i])
            m_tables[i]->step(dt, g, night, int(i) == m_at);
    m_company.listen(night.cues); // the dealers' hands follow what happens at their tables
    m_physics.step(dt);
    night.heat = std::max(0.0f, night.heat - dt * 0.12f);
    night.drunk = std::max(0.0f, night.drunk - dt / 240.0f);
    return !std::exchange(m_leaving, false);
}

Eye Aboard::draw(std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones, float seconds) const
{
    Stage s = stage();
    s.out = &out;
    s.lights = &lights;
    s.bones = &bones;
    if (m_below)
        m_pumps.draw(s, m_people, m_ship, s.world(m_feet->position()), seconds);
    else if (inCabin()) {
        m_cabin.draw(s, seconds);
        for (const auto& t : m_tables)
            if (t && t->spot().thing == Thing::Stud)
                t->draw(s);
    } else {
        m_hall.draw(s, seconds);
        m_cabin.drawDoor(s);
        for (const auto& t : m_tables)
            if (t)
                t->draw(s);
    }
    Eye e;
    const glm::vec3 feet = m_feet->position();
    glm::vec3 at = feet + glm::vec3(0, 1.60f + 0.016f * std::sin(m_bob * 4.4f), 0), f = facing(m_yaw, m_pitch);
    if (m_at >= 0) { // lean in over the table
        const Table& t = *m_tables[size_t(m_at)];
        const Table::Seat seat = t.seat();
        const float k = glm::smoothstep(0.0f, 1.0f, m_lean);
        const glm::vec3 eye = t.toShip(seat.eye);
        at = glm::mix(at, eye, k);
        const glm::vec3 felt = glm::normalize(t.toShip(seat.look) - eye);
        f = glm::normalize(glm::mix(f, felt, k));
        e.fov = glm::mix(e.fov, seat.fov, k);
        if (m_round > 0.0f) { // the faces round the table
            const float r = glm::smoothstep(0.0f, 1.0f, m_round), yaw = std::atan2(felt.x, -felt.z) + 2.4f * m_glance.x, pitch = -0.10f - 0.5f * m_glance.y;
            const float from = std::atan2(f.x, -f.z), down = std::asin(std::clamp(f.y, -1.0f, 1.0f));
            f = facing(from + r * std::remainder(yaw - from, kTau), glm::mix(down, pitch, r));
            at.y = glm::mix(at.y, std::max(at.y, 1.45f), r);
            e.fov = glm::mix(e.fov, 62.0f, r);
        }
    }
    e.at = s.world(at);
    if (!m_below && !inCabin()) {
        m_company.draw(s, m_people, m_kit, m_props, e.at, seconds, m_ship.gravity());
        m_rivals.draw(s, m_tables, e.at, seconds, m_ship.gravity());
    }
    e.forward = s.turn * f;
    e.up = s.turn * glm::vec3(0, 1, 0);
    return e;
}

void Aboard::hud(Hud& h, const Night& night) const
{
    if (m_below) {
        m_pumps.hud(h, m_ship);
        return;
    }
    if (!inCabin())
        m_company.hud(h, night);
    if (m_at >= 0) {
        m_tables[size_t(m_at)]->hud(h, night);
        return;
    }
    h.disc({h.width() * 0.5f, 540.0f}, 2.5f, Hud::kCream.withAlpha(0.6f));
    if (m_rivals.hud(h, night) || m_near < 0)
        return;
    const hall::Spot& s = hall::spots()[size_t(m_near)];
    std::string does;
    switch (s.thing) {
    case Thing::Bar:
        if (!night.key) {
            h.keys({{"E", "Whisky, $3"}, {"F", "Ask for the crew key, " + dollars(kKeyPrice)}});
            return;
        }
        does = "Whisky, $3";
        break;
    case Thing::Cashier: does = "Cashier: pay your debt"; break;
    case Thing::CrewDoor: does = night.key ? "Down to the pump room" : "Crew only"; break;
    case Thing::DeckDoor: does = m_feet->position().x < 11.3f ? "Out on deck" : "In to the club"; break;
    case Thing::Gangway: does = "Back to the launch"; break;
    case Thing::CabinDoor: does = inCabin() ? "Out to the club" : "The Captain's cabin"; break;
    default: does = std::string("Play ") + (s.thing == Thing::Slot ? "the machine" : m_tables[size_t(m_near)]->name()); break;
    }
    h.keys({{"E", does}});
}

} // namespace deck
