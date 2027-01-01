// The rules: walking, driving, parking, points, abilities, saving.
#include "Game.h"

#include <redline/Profiler.h>
#include <redline/Log.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <glm/geometric.hpp>

namespace bay {

using glm::vec2;
using glm::vec3;
using redline::Key;
using redline::Rgba;

namespace {
constexpr float kPi = 3.14159265f;
constexpr float kStep = 1.0f / 60.0f;
constexpr float kEyes = 1.66f;
const Rgba kGood{0.36f, 0.93f, 0.45f, 1}, kBad{1.0f, 0.42f, 0.36f, 1}, kGold{1.0f, 0.82f, 0.30f, 1}, kPlain{1, 1, 1, 1};
// Nothing here breaks: no dents (the game never makes any), and a tyre popped on a kerb is whole again at once.
void keepWhole(redline::physics::Vehicle& v)
{
    for (int i = 0; i < 4; ++i)
        if (v.tyre(i).condition != redline::physics::TyreCondition::Inflated)
            v.setTyreCondition(i, redline::physics::TyreCondition::Inflated);
    v.takeTyreEvents();
}
glm::quat turnOf(float yaw) { return glm::angleAxis(yaw, vec3(0, 1, 0)); }
float wrap(float a) { return std::remainder(a, 2.0f * kPi); }
vec2 flat(const vec3& v) { return {v.x, v.z}; }
} // namespace

Game::Game(redline::Window& window, redline::Renderer& renderer, const SignSheet& sheet, Fleet& fleet, const Options& options)
    : m_window(window), m_renderer(renderer), m_sheet(sheet), m_fleet(fleet), m_options(options)
{
    std::vector<Lot::Size> sizes;
    for (size_t i = 0; i < fleet.tidy(); ++i)
        sizes.push_back({fleet.models()[i].group, {fleet.models()[i].half.x, fleet.models()[i].half.z}});
    m_lot.build(sizes);
    m_world = std::make_unique<redline::physics::PhysicsWorld>();
    m_bikes = std::make_unique<sandbox::bikes::BikeSystem>(*m_world);
    buildWorld();
    const bool loaded = !options.fresh && load();
    if (!loaded)
        newLot();
    m_world->optimizeBroadPhase();
    redline::physics::CharacterSettings body;
    body.radius = 0.25f;
    m_feet = std::make_unique<redline::physics::CharacterController>(*m_world, body, vec3(m_lot.start.x, 0.02f, m_lot.start.y));

    m_hud.loadFont(redline::assetPath("fonts/barlow/Barlow-SemiBold.ttf"));
    m_bold = std::max(0, m_hud.addFont(redline::assetPath("fonts/archivoblack/ArchivoBlack-Regular.ttf"), {22, 40, 72}));
    renderer.setOverlayImage(m_hud.imageWidth(), m_hud.imageHeight(), m_hud.image());

    m_audio = std::make_unique<redline::audio::AudioDevice>(!options.mute);
    m_bikeSound = std::make_unique<sandbox::bikes::BikeAudio>(*m_audio);
    auto& bank = redline::audio::SoundBank::shared();
    auto loop = [&](const char* name) {
        auto v = std::make_shared<redline::audio::LoopVoice>(bank.get(name));
        m_audio->add(v);
        return v;
    };
    m_road = loop("cars/road");
    m_squeal = loop("cars/tyre_squeal");
    m_horn = loop("cars/horn_hold");
    m_wind = loop("amb/park");
    m_wind->gain = 0.22f;
    setPanel(loaded || options.script ? Panel::None : Panel::Help);
    if (!options.script)
        m_window.setCursorCaptured(m_panel == Panel::None);
}

Game::~Game()
{
    m_engine.reset();
    m_bikeSound.reset();
    endRide();
    m_bikes.reset();
    m_feet.reset();
}

Box Game::boxOf(const Car& c) const
{
    const Model& m = m_fleet.models()[size_t(c.model)];
    return {flat(c.at), c.yaw, {m.half.x, m.half.z}};
}

// --- The lot ---------------------------------------------------------------

void Game::newLot()
{
    for (int i = 0; i < int(m_cars.size()); ++i)
        unsolid(i);
    m_cars.clear();
    for (auto& b : m_lot.bays)
        b.car = -1;
    for (auto& s : m_lot.sections)
        s.parked = 0;
    m_parked = m_points = m_speed = m_jumpTo = m_glowUp = 0;
    m_sprint = m_jump = false;
    m_played = 0;
    m_focus = m_glowSection = -1;
    m_teleportIn = m_glowIn = m_valetIn = m_glowLeft = 0;
    std::mt19937 rng(m_options.script ? 7u : std::random_device{}());
    m_cars.resize(m_fleet.tidy());
    std::vector<int> order;
    for (int i = 0; i < int(m_cars.size()); ++i) {
        m_cars[size_t(i)].model = i;
        m_cars[size_t(i)].section = m_lot.sectionOfGroup(m_fleet.models()[size_t(i)].group);
        order.push_back(i);
    }
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return m_fleet.models()[size_t(a)].half.z > m_fleet.models()[size_t(b)].half.z; });
    std::vector<Box> taken;
    int crammed = 0;
    for (int i : order) {
        Car& c = m_cars[size_t(i)];
        const Model& m = model(c);
        Box b;
        if (!m_lot.scatter(rng, c.section, {m.half.x, m.half.z}, taken, b)) {
            ++crammed;
            redline::log::error("bay: no room in the mess for " + m.name);
            continue;
        }
        taken.push_back(b);
        c.at = {b.at.x, 0, b.at.y};
        c.yaw = b.yaw;
        solid(i);
    }
    char line[160];
    std::snprintf(line, sizeof line, "bay: %zu vehicles, %zu sections, lot %.0f x %.0f m, %d without room", m_cars.size(), m_lot.sections.size(),
                  double(m_lot.half.x * 2), double(m_lot.half.y * 2), crammed);
    redline::log::info(line);
}

void Game::save()
{
    if (m_options.savePath.empty())
        return;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(m_options.savePath).parent_path(), ec);
    const std::string part = m_options.savePath + ".part";
    {
        std::ofstream f(part);
        f << "baybybay 1\n";
        f << "you " << m_points << ' ' << m_speed << ' ' << m_jumpTo << ' ' << m_glowUp << ' ' << m_sprint << ' ' << m_jump << ' ' << m_played << ' ' << m_clock << '\n';
        for (const Car& c : m_cars) {
            int slot = -1;
            if (c.bay >= 0) {
                const auto& l = m_lot.sections[size_t(c.section)].bays;
                slot = int(std::find(l.begin(), l.end(), c.bay) - l.begin());
            }
            const bool flying = m_mode == Mode::Valet && &c == &m_cars[size_t(m_driving)];
            const vec3 at = flying ? m_valetFrom : c.at;
            f << "car " << m_fleet.models()[size_t(c.model)].slug << ' ' << at.x << ' ' << at.z << ' ' << (flying ? m_valetYaw : c.yaw) << ' ' << slot << '\n';
        }
        if (!f)
            return;
    }
    std::filesystem::rename(part, m_options.savePath, ec);
}

bool Game::load()
{
    std::ifstream f(m_options.savePath);
    std::string line, word;
    if (!f || !std::getline(f, line) || line != "baybybay 1")
        return false;
    newLot(); // (vehicles the save doesn't know keep a fresh place)
    std::vector<bool> known(m_cars.size(), false);
    while (std::getline(f, line)) {
        std::istringstream s(line);
        s >> word;
        if (word == "you")
            s >> m_points >> m_speed >> m_jumpTo >> m_glowUp >> m_sprint >> m_jump >> m_played >> m_clock;
        else if (word == "car") {
            std::string slug;
            float x, z, yaw;
            int slot;
            if (!(s >> slug >> x >> z >> yaw >> slot))
                continue;
            const int i = m_fleet.find(slug);
            if (i < 0 || size_t(i) >= known.size() || known[size_t(i)]) // (trailers stood here once)
                continue;
            known[size_t(i)] = true;
            Car& c = m_cars[size_t(i)];
            Section& sec = section(c);
            unsolid(i);
            c.at = {x, 0, z};
            c.yaw = yaw;
            if (slot >= 0 && slot < int(sec.bays.size()) && m_lot.bays[size_t(sec.bays[size_t(slot)])].car < 0) {
                c.bay = sec.bays[size_t(slot)];
                Bay& b = m_lot.bays[size_t(c.bay)];
                b.car = i;
                ++sec.parked;
                ++m_parked;
                // (Bays move when new vehicles join the fleet: go with them.)
                const vec2 off = b.box.local({x, z});
                if (std::abs(off.x) > b.box.half.x || std::abs(off.y) > b.box.half.y) {
                    c.at = {b.box.at.x, 0, b.box.at.y};
                    c.yaw = b.box.yaw;
                }
            }
            solid(i);
        }
    }
    // A vehicle new since the save may have been put down where a saved one stands: find it another place.
    // So may a saved one whose place is now a kerb (the lot grows with the fleet).
    for (size_t i = 0; i < m_cars.size(); ++i)
        if (known[i] && m_cars[i].bay < 0) {
            const Box me = boxOf(m_cars[i]);
            bool bad = std::abs(me.at.x) > m_lot.half.x - 1 || std::abs(me.at.y) > m_lot.half.y - 1;
            for (const Section& x : m_lot.sections)
                bad = bad || overlap(me, x.median, 0.1f);
            for (const Car& o : m_cars)
                bad = bad || (o.bay >= 0 && overlap(me, boxOf(o)));
            if (bad)
                known[i] = false;
        }
    std::mt19937 rng(std::random_device{}());
    for (size_t i = 0; i < m_cars.size(); ++i)
        if (!known[i]) {
            std::vector<Box> others;
            for (size_t k = 0; k < m_cars.size(); ++k)
                if (k != i)
                    others.push_back(boxOf(m_cars[k]));
            Box b;
            if (m_lot.scatter(rng, m_cars[i].section, boxOf(m_cars[i]).half, others, b)) {
                unsolid(int(i));
                m_cars[i].at = {b.at.x, 0, b.at.y};
                m_cars[i].yaw = b.yaw;
                solid(int(i));
            }
        }
    return true;
}

void Game::solid(int i)
{
    Car& c = m_cars[size_t(i)];
    unsolid(i);
    c.body = m_world->addStatic(model(c).shape, c.at, turnOf(c.yaw));
    m_byBody[c.body.GetIndexAndSequenceNumber()] = i;
}

void Game::unsolid(int i)
{
    Car& c = m_cars[size_t(i)];
    if (c.body.IsInvalid())
        return;
    m_byBody.erase(c.body.GetIndexAndSequenceNumber());
    m_world->removeAndDestroy(c.body);
    c.body = JPH::BodyID();
}

// --- Input -----------------------------------------------------------------

Controls Game::read(float dt)
{
    if (m_options.script) {
        Controls c = m_scripted;
        Controls& s = m_scripted; // presses last one frame, held things stay
        s.use = s.teleport = s.highlight = s.valet = s.upgrades = s.map = s.view = s.flip = s.clock = s.back = s.help = s.jump = false;
        s.look = vec2(0.0f);
        s.zoom = 0;
        return c;
    }
    using namespace redline::input;
    Controls c;
    const auto& w = m_window;
    const vec2 ls = w.padStick(false);
    c.ahead = std::clamp(float(w.isKeyDown(Key::W) || w.isKeyDown(Key::Up)) - float(w.isKeyDown(Key::S) || w.isKeyDown(Key::Down)) +
                             (m_mode == Mode::Drive ? float(w.rawDown(padAxis(RightTrigger, true))) - float(w.rawDown(padAxis(LeftTrigger, true))) : -ls.y), -1.0f, 1.0f);
    c.side = std::clamp(float(w.isKeyDown(Key::D) || w.isKeyDown(Key::Right)) - float(w.isKeyDown(Key::A) || w.isKeyDown(Key::Left)) + ls.x, -1.0f, 1.0f);
    const vec2 d = w.mouseDelta();
    if (w.isCursorCaptured() || w.gamepadConnected())
        c.look = vec2(d.x, -d.y) * 0.0021f;
    c.sprint = w.isKeyDown(Key::LeftShift) || w.rawDown(pad(PadLS));
    c.jump = w.wasKeyPressed(Key::Space) || (m_mode == Mode::Walk && w.rawPressed(pad(PadA)));
    c.handbrake = w.isKeyDown(Key::Space) || w.rawDown(pad(PadA));
    c.horn = w.isKeyDown(Key::G) || w.rawDown(pad(PadLS));
    c.use = w.wasKeyPressed(Key::E) || w.wasKeyPressed(Key::F) || w.rawPressed(pad(PadX));
    c.teleport = w.wasKeyPressed(Key::Num1) || w.rawPressed(pad(PadUp));
    c.highlight = w.wasKeyPressed(Key::Num2) || w.rawPressed(pad(PadRight));
    c.valet = w.wasKeyPressed(Key::Num3) || w.rawPressed(pad(PadDown));
    c.upgrades = w.wasKeyPressed(Key::Tab) || w.rawPressed(pad(PadY));
    c.map = w.wasKeyPressed(Key::M) || w.rawPressed(pad(PadBack));
    c.view = w.wasKeyPressed(Key::V) || w.rawPressed(pad(PadRS));
    c.flip = w.wasKeyPressed(Key::R) || w.rawPressed(pad(PadLeft));
    c.clock = w.wasKeyPressed(Key::T);
    c.help = w.wasKeyPressed(Key::H);
    c.back = w.wasKeyPressed(Key::Escape) || w.rawPressed(pad(PadStart));
    c.zoom = w.scrollDelta();
    (void)dt;
    return c;
}

void Game::setPanel(Panel p)
{
    m_panel = p;
    m_asked = false;
    if (!m_options.script)
        m_window.setCursorCaptured(p == Panel::None);
}

// --- One frame ---------------------------------------------------------------

void Game::frame(float dt)
{
    dt = std::min(dt, 0.1f);
    m_time += dt;
    const bool click = !m_options.script && m_window.rawPressed(redline::input::mouse(redline::MouseButton::Left));
    m_click = click;
    Controls c = read(dt);
    if (!m_options.script && m_window.focusLost() && m_panel == Panel::None)
        setPanel(Panel::Pause);
    if (c.back)
        setPanel(m_panel == Panel::None ? Panel::Pause : Panel::None);
    else if (c.upgrades)
        setPanel(m_panel == Panel::Upgrades ? Panel::None : Panel::Upgrades);
    else if (c.map)
        setPanel(m_panel == Panel::Map ? Panel::None : Panel::Map);
    else if (c.help)
        setPanel(m_panel == Panel::Help ? Panel::None : Panel::Help);
    if (m_panel != Panel::None)
        c = Controls{};
    else {
        m_played += dt;
        m_teleportIn = std::max(0.0f, m_teleportIn - dt);
        m_glowIn = std::max(0.0f, m_glowIn - dt);
        m_valetIn = std::max(0.0f, m_valetIn - dt);
        m_glowLeft = std::max(0.0f, m_glowLeft - dt);
        if (c.clock)
            m_clock = (m_clock + 1) % int(redline::Environment::TimeOfDay::Count), m_renderer.resetExposure = true;
        if (c.view)
            m_above = !m_above;
        if (c.use) {
            if (m_mode == Mode::Drive) {
                if (std::abs(motion().ahead) < 3.0f)
                    leave(false);
                else
                    note("Slow down to get out", kBad);
            } else if (m_mode == Mode::Walk && m_looking >= 0) {
                const Car& car = m_cars[size_t(m_looking)];
                if (car.bay >= 0)
                    note("That one is home already", kGood);
                else
                    enter(m_looking);
            }
        }
        if (c.teleport)
            teleport();
        if (c.highlight)
            highlight();
        if (c.valet)
            valet();
        if (c.flip && m_mode == Mode::Drive) {
            const Motion s = motion();
            const vec3 f = s.turn * vec3(0, 0, 1);
            putDown({s.at.x, 0.25f, s.at.z}, std::atan2(f.x, f.z));
        }
        if (c.jump)
            m_wantJump = true;
        m_left += dt;
        for (int n = 0; m_left >= kStep && n < 6; ++n, m_left -= kStep)
            step(kStep), m_mode == Mode::Walk ? walk(c, kStep) : m_mode == Mode::Drive ? drive(c, kStep) : void();
        if (m_left > kStep)
            m_left = 0;
        if (m_mode == Mode::Valet) {
            m_valetTime += dt / 2.2f;
            Car& car = m_cars[size_t(m_driving)];
            const Bay& b = m_lot.bays[size_t(m_valetBay)];
            const float t = std::min(m_valetTime, 1.0f), s = t * t * (3 - 2 * t);
            car.at = glm::mix(m_valetFrom, vec3(b.box.at.x, 0, b.box.at.y), s);
            car.at.y = std::sin(s * kPi) * std::min(14.0f, 4.0f + 0.12f * glm::distance(m_valetFrom, vec3(b.box.at.x, 0, b.box.at.y)));
            car.yaw = m_valetYaw + wrap(b.box.yaw - m_valetYaw) * s;
            if (t >= 1.0f) {
                const int i = m_driving;
                car.at.y = 0;
                m_mode = Mode::Walk;
                m_driving = -1;
                park(i, m_valetBay, false);
                m_feet->teleport(besideCar(car));
                m_yaw = car.yaw;
            }
        }
        if ((m_saveIn -= dt) < 0 && m_mode != Mode::Valet) {
            m_saveIn = 30;
            if (!m_options.script)
                save();
        }
    }
    for (Note& n : m_notes)
        n.age += dt;
    std::erase_if(m_notes, [](const Note& n) { return n.age > 3.5f; });
    camera(c, dt);
    sounds(c, dt);
    draw(dt);
}

void Game::step(float dt)
{
    m_world->step(dt);
    m_thudIn -= dt;
    for (const auto& hit : m_world->takeImpacts())
        if (hit.speed > 1.6f && m_thudIn <= 0) {
            play(hit.speed > 7 ? "cars/crash_heavy" : hit.speed > 3.5f ? "cars/crash_light_1" : "cars/crash_light_2", std::min(0.7f, hit.speed * 0.07f));
            m_thudIn = 0.35f;
        }
}

void Game::walk(const Controls& c, float dt)
{
    const vec3 f{std::sin(m_yaw), 0, std::cos(m_yaw)}, r{-f.z, 0, f.x};
    vec3 want = f * c.ahead + r * c.side;
    const float l = glm::length(want);
    if (l > 1)
        want /= l;
    const float pace = (c.sprint && m_sprint ? 9.5f : 4.6f);
    vec3 v = m_feet->velocity();
    const bool ground = m_feet->onGround();
    vec2 h = glm::mix(vec2(v.x, v.z), vec2(want.x, want.z) * pace, std::min(1.0f, dt * (ground ? 14.0f : 3.0f)));
    float y = ground ? std::max(0.0f, m_feet->groundVelocity().y) : v.y - 15.0f * dt;
    if (m_wantJump && ground) {
        if (m_jump)
            y = 6.4f;
        else
            note("Jump is an upgrade: press Tab", kPlain);
    }
    m_wantJump = false;
    m_feet->update(dt, {h.x, y, h.y});
    const vec3 p = m_feet->position();
    if (p.y < -3 || std::abs(p.x) > m_lot.half.x + 2 || std::abs(p.z) > m_lot.half.y + 2)
        m_feet->teleport({m_lot.start.x, 0.05f, m_lot.start.y});
    const float speed = glm::length(h);
    if (ground && speed > 0.6f) {
        m_bob += speed * dt;
        if ((m_stepIn -= speed * dt) < 0) {
            const bool run = speed > 6;
            m_stepIn = run ? 2.3f : 1.55f;
            play(std::string(run ? "steps/concrete_run_" : "steps/concrete_walk_") + std::to_string(1 + (m_stepNo = (m_stepNo * 5 + 3) % 8)), 0.28f);
        }
    }
}

void Game::drive(const Controls& c, float dt)
{
    if (m_bike)
        return ride(c, dt);
    // (This step's physics has run; read it, then set the pedals for the next.)
    m_vehicle->afterPhysics();
    keepWhole(*m_vehicle);
    const auto& s = m_vehicle->state();
    Car& car = m_cars[size_t(m_driving)];
    car.at = s.position;
    const vec3 f = s.rotation * vec3(0, 0, 1);
    car.yaw = std::atan2(f.x, f.z);
    const float limit = speedLimit() / 3.6f, back = std::min(limit, 6.5f), v = s.forwardSpeed;
    redline::physics::DriverInput in;
    in.steer = c.side;
    in.handbrake = c.handbrake;
    // The lot's speed limit: the pedal fades over the last stretch under it.
    if (c.ahead > 0)
        in.throttle = c.ahead * std::clamp((limit - v) / 1.2f, 0.0f, 1.0f);
    else if (c.ahead < 0)
        in.brake = -c.ahead * (v < 0.8f ? std::clamp((back + v) / 1.0f, 0.0f, 1.0f) : 1.0f);
    else if (v > 0.7f)
        in.brake = 0.35f; // off the pedal it slows by itself
    else
        in.handbrake = true; // and stays where you leave it
    if (v > limit + 1.5f)
        in.brake = std::max(in.brake, 0.4f);
    m_vehicle->drive(in, dt);
    m_lightsOn = (in.brake > 0.05f && v > 0.3f ? 2 : 0) | (v < -0.2f ? 4 : 0);
    afterDriving(c, dt);
}

// A motorbike: the same pedals on two wheels. Nobody falls off: a hit that would throw a rider leaves it standing
// where it hit, pointing the way it was.
void Game::ride(const Controls& c, float dt)
{
    m_bikes->afterPhysics(dt);
    Car& car = m_cars[size_t(m_driving)];
    for (auto& e : m_bikes->takeEvents())
        if (e.kind != sandbox::bikes::BikeEventKind::Thrown && e.kind != sandbox::bikes::BikeEventKind::EngineStop)
            m_bikeEvents.push_back(e);
    if (!m_bike->ridden || m_bike->down || std::abs(m_bike->lean) > 1.0f || std::abs(m_bike->pitch) > 0.9f) {
        ++m_rescues;
        if (m_options.script) {
            char out[160];
            std::snprintf(out, sizeof out, "bay: stood up again at %.1f %.1f, was doing %.1f m/s, lean %.2f pitch %.2f", double(car.at.x), double(car.at.z), double(glm::length(m_bike->velocityBefore)), double(m_bike->lean), double(m_bike->pitch));
            redline::log::info(out);
        }
        putDown({car.at.x, 0.01f, car.at.z}, car.yaw);
    }
    const Motion s = motion();
    car.at = s.at;
    const vec3 f = s.turn * vec3(0, 0, 1);
    car.yaw = std::atan2(f.x, f.z);
    const float limit = speedLimit() / 3.6f, v = s.ahead;
    auto& b = m_bike->controls;
    b = {};
    // The bars move at the speed of hands, and only as far as an easy lean allows: no key can tip it over.
    const auto& d = m_bikes->design(*m_bike);
    const float most = std::atan(d.wheelbase * 9.81f * std::tan(0.5f) / std::max(v * v, 0.1f)) / (d.maxSteerDegrees * kPi / 180);
    const float bars = c.side * std::min(1.0f, most);
    m_bars += std::clamp(bars - m_bars, -3.5f * dt, 3.5f * dt);
    b.steer = m_bars;
    if (c.ahead > 0)
        b.pedal = c.ahead * std::clamp((limit - v) / 1.2f, 0.0f, 1.0f);
    else if (c.ahead < 0 && v > 0.5f)
        b.brake = -c.ahead;
    else if (c.ahead < 0) { // walked backwards, a good deal faster than feet would
        const float push = std::clamp((2.4f + v) * 2.5f, -3.0f, 3.0f) * -c.ahead;
        m_world->bodies().AddForce(m_bike->body, redline::physics::toJolt(-f * (push * (d.mass + d.riderMass))));
    } else if (v > 0.7f)
        b.brake = 0.5f;
    else
        b.brake = 0.4f, b.rearBrake = 1;
    if (c.handbrake)
        b.rearBrake = 1;
    b.brake *= std::clamp(1.3f - std::abs(m_bike->lean) * 1.6f, 0.3f, 1.0f); // (gently while leaning)
    if (v > limit + 1.5f)
        b.brake = std::max(b.brake, 0.4f);
    m_lightsOn = b.brake > 0.05f && v > 0.3f ? 2 : 0;
    m_bikes->beforePhysics(dt);
    m_leaned = std::max(m_leaned, std::abs(m_bike->lean));
    afterDriving(c, dt);
}

void Game::afterDriving(const Controls& c, float dt)
{
    const Motion s = motion();
    Car& car = m_cars[size_t(m_driving)];
    m_fit = fitOf(boxOf(car), car.section, m_fitBay);
    const bool still = glm::length(s.velocity) < 0.25f && std::abs(c.ahead) < 0.1f;
    m_still = m_fit == Fit::Inside && still ? m_still + dt : 0.0f;
    if (m_still > 0.55f) {
        const int i = m_driving, bay = m_fitBay;
        leave(true);
        park(i, bay, true);
    } else if (s.at.y < -3 || std::abs(s.at.x) > m_lot.half.x + 3 || std::abs(s.at.z) > m_lot.half.y + 3)
        putDown({m_lot.start.x, 0.3f, m_lot.start.y}, 0);
}

Game::Motion Game::motion() const
{
    Motion r;
    if (m_vehicle) {
        const auto& s = m_vehicle->state();
        r = {s.position, s.velocity, s.rotation, s.forwardSpeed};
    } else if (m_bike)
        r = {m_bike->current.position, m_bike->velocity, m_bike->current.rotation, m_bikes->speed(*m_bike)};
    return r;
}

void Game::putDown(const vec3& at, float yaw)
{
    if (m_vehicle)
        return m_vehicle->teleport(at, turnOf(yaw));
    if (!m_bike)
        return;
    const int kind = m_bike->model;
    m_bars = 0;
    m_bikes->remove(m_bike);
    m_bike = m_bikes->spawn(kind, {at.x, 0.01f, at.z}, yaw);
    m_bikes->take(*m_bike);
    m_bikes->takeEvents(); // (the engine never stopped)
}

void Game::endRide()
{
    m_vehicle.reset();
    if (m_bike)
        m_bikes->remove(m_bike);
    m_bike = nullptr;
    m_bikeEvents.clear();
}

Game::Fit Game::fitOf(const Box& car, int sec, int& bayOut) const
{
    bayOut = m_lot.bayAt(car.at);
    if (bayOut < 0)
        return Fit::None;
    const Bay& b = m_lot.bays[size_t(bayOut)];
    if (b.car >= 0)
        return Fit::None;
    if (b.section != sec)
        return Fit::Wrong;
    for (int k = 0; k < 4; ++k) {
        const vec2 corner = car.at + car.across() * car.half.x * (k & 1 ? 1.0f : -1.0f) + car.along() * car.half.y * (k & 2 ? 1.0f : -1.0f);
        const vec2 q = glm::abs(b.box.local(corner));
        if (q.x > b.box.half.x + 0.12f || q.y > b.box.half.y + 0.45f)
            return Fit::Outside;
    }
    return Fit::Inside;
}

void Game::enter(int i)
{
    Car& c = m_cars[size_t(i)];
    unsolid(i);
    m_driving = i;
    m_focus = c.section;
    m_mode = Mode::Drive;
    const Model& m = model(c);
    if (m.bike >= 0) {
        m_bike = m_bikes->spawn(m.bike, {c.at.x, 0.01f, c.at.z}, c.yaw);
        m_bikes->take(*m_bike);
        m_bars = 0;
    } else {
        m_vehicle = std::make_unique<redline::physics::Vehicle>(*m_world, m.data.physics, c.at + vec3(0, 0.03f, 0), turnOf(c.yaw));
        m_vehicle->setBulletproofTyres(true);
        m_vehicle->afterPhysics();
    }
    m_feet->park(c.at); // (waits deep underground)
    m_orbit = 0;
    m_orbitPitch = 0.30f;
    m_orbitIdle = 9;
    m_still = 0;
    m_fit = Fit::None;
    m_yaw = c.yaw;
    if (m.bike >= 0)
        return; // (its stand and its starter are heard instead)
    m_engine = std::make_unique<sandbox::EnginePlayer>(*m_audio, m.engine, m.electric, m.data.physics.redlineRpm, uint32_t(i));
    play("doors/close_1", 0.5f);
}

vec3 Game::besideCar(const Car& c) const
{
    const Box b = boxOf(c);
    // The driver's door, the other side, the back, the front; on the roof if the car is boxed in.
    const float seat = m_fleet.models()[size_t(c.model)].data.driverDoor.z;
    const vec2 tries[] = {b.at + b.across() * (b.half.x + 0.55f) + b.along() * seat, b.at - b.across() * (b.half.x + 0.55f) + b.along() * seat,
                          b.at - b.along() * (b.half.y + 0.6f), b.at + b.along() * (b.half.y + 0.6f)};
    for (const vec2& p : tries) {
        const Box me{p, b.yaw, vec2(0.3f)};
        bool free = std::abs(p.x) < m_lot.half.x - 0.8f && std::abs(p.y) < m_lot.half.y - 0.8f;
        for (const Car& o : m_cars)
            if (&o != &c && free)
                free = !overlap(me, boxOf(o));
        if (free)
            return {p.x, 0.16f, p.y};
    }
    return {b.at.x, m_fleet.models()[size_t(c.model)].half.y + 0.1f, b.at.y};
}

void Game::leave(bool parkedNow)
{
    Car& c = m_cars[size_t(m_driving)];
    const Motion s = motion();
    const bool bike = m_bike != nullptr;
    const vec3 f = s.turn * vec3(0, 0, 1);
    c.at = {s.at.x, 0, s.at.z};
    c.yaw = std::atan2(f.x, f.z);
    const float look = m_yaw;
    m_engine.reset();
    endRide();
    solid(m_driving);
    m_driving = -1;
    m_mode = Mode::Walk;
    m_fit = Fit::None;
    m_feet->teleport(besideCar(c));
    m_yaw = look;
    m_pitch = -0.1f;
    play("vehicle/engine_off", 0.4f);
    play(bike ? "bikes/kickstand" : parkedNow ? "doors/close_2" : "doors/open_1", 0.5f);
}

void Game::park(int i, int bay, bool byHand)
{
    Car& c = m_cars[size_t(i)];
    Bay& b = m_lot.bays[size_t(bay)];
    Section& s = section(c);
    const vec2 off = b.box.local(flat(c.at));
    const float skew = std::abs(wrap(2.0f * (c.yaw - b.box.yaw))) * 0.5f; // nose in or backed in, both are straight
    const bool neat = byHand && std::abs(off.x) < 0.22f && skew < 0.045f;
    solid(i);
    c.bay = bay;
    b.car = i;
    ++s.parked;
    ++m_parked;
    m_focus = c.section;
    int won = 1 + (neat ? 1 : 0);
    note(neat ? "Dead straight!  +2" : "Parked  +1", neat ? kGold : kGood);
    play("vehicle/lock", 0.6f);
    play("ui/confirm", 0.45f);
    if (s.done()) {
        won += 3;
        note(std::string(groups()[size_t(s.group)].name) + " finished!  +3", kGold);
        play("ui/sting_hit", 0.5f);
    }
    m_points += won;
    if (m_parked == parkedGoal()) {
        setPanel(Panel::Won);
        play("ui/sting_rev", 0.7f);
    }
    m_saveIn = 0.1f;
}

// --- Abilities -----------------------------------------------------------------

int Game::nearestUnparked(int sec, const vec3& from) const
{
    int best = -1;
    float d = 1e9f;
    for (size_t i = 0; i < m_cars.size(); ++i) {
        const Car& c = m_cars[i];
        if (c.bay >= 0 || int(i) == m_driving || (sec >= 0 && c.section != sec))
            continue;
        if (const float e = glm::distance(c.at, from); e < d)
            d = e, best = int(i);
    }
    return best;
}

void Game::teleport()
{
    if (m_mode != Mode::Walk)
        return note("Get out first", kPlain);
    if (!m_jumpTo)
        return note("Teleport is an upgrade: press Tab", kPlain);
    if (m_teleportIn > 0)
        return;
    if (m_focus >= 0 && m_lot.sections[size_t(m_focus)].done()) {
        note("Every one of those is parked. On to the next kind", kGood);
        m_focus = -1;
    }
    const int i = nearestUnparked(m_focus, m_feet->position());
    if (i < 0)
        return;
    const Car& c = m_cars[size_t(i)];
    const vec3 p = besideCar(c);
    m_feet->teleport(p);
    const vec3 d = c.at - p;
    m_yaw = std::atan2(d.x, d.z);
    m_pitch = -0.15f;
    m_focus = c.section;
    m_teleportIn = teleportWait();
    play("vehicle/fob_chirp_1", 0.5f);
}

void Game::highlight()
{
    if (!m_glowUp)
        return note("Highlight is an upgrade: press Tab", kPlain);
    if (m_glowIn > 0)
        return;
    int s = m_mode == Mode::Walk && m_looking >= 0 ? m_cars[size_t(m_looking)].section : m_focus;
    if (s < 0 || m_lot.sections[size_t(s)].done()) {
        const int i = nearestUnparked(-1, m_eye);
        if (i < 0)
            return;
        s = m_cars[size_t(i)].section;
    }
    m_glowSection = m_focus = s;
    m_glowLeft = glowTime();
    m_glowIn = glowWait() + m_glowLeft;
    play("vehicle/fob_chirp_2", 0.5f);
}

void Game::valet()
{
    if (!allMaxed() || m_valetIn > 0)
        return;
    if (m_mode != Mode::Drive)
        return note("Sit in the car you want sent home", kPlain);
    Car& c = m_cars[size_t(m_driving)];
    int best = -1;
    float d = 1e9f;
    for (int b : section(c).bays) {
        const Bay& y = m_lot.bays[size_t(b)];
        bool free = y.car < 0;
        for (size_t i = 0; i < m_cars.size() && free; ++i) // (something else may be standing in it)
            free = int(i) == m_driving || !overlap(Box{y.box.at, y.box.yaw, boxOf(c).half}, boxOf(m_cars[i]));
        if (const float e = glm::distance(y.box.at, flat(c.at)); free && e < d)
            d = e, best = b;
    }
    if (best < 0)
        return note("Every free bay there has something in the way", kBad);
    m_engine.reset();
    endRide();
    m_fit = Fit::None;
    m_valetFrom = {c.at.x, 0, c.at.z};
    m_valetYaw = c.yaw;
    m_valetBay = best;
    m_valetTime = 0;
    m_mode = Mode::Valet;
    m_valetIn = 20;
    play("ui/sting_rev", 0.5f);
}

int Game::price(int what) const
{
    switch (what) {
    case 0: return m_speed < 10 ? 2 + m_speed : 0;
    case 1: return m_jumpTo < 10 ? 2 + m_jumpTo : 0;
    case 2: return m_glowUp < 10 ? 2 + m_glowUp : 0;
    case 3: return m_sprint ? 0 : 2;
    case 4: return m_jump ? 0 : 2;
    default: return 0;
    }
}

void Game::buy(int what)
{
    const int p = price(what);
    if (!p)
        return;
    if (p > m_points) {
        play("ui/error", 0.4f);
        return;
    }
    m_points -= p;
    const bool had = allMaxed();
    if (what == 0) ++m_speed;
    if (what == 1) ++m_jumpTo;
    if (what == 2) ++m_glowUp;
    if (what == 3) m_sprint = true;
    if (what == 4) m_jump = true;
    play("ui/confirm", 0.5f);
    if (!had && allMaxed())
        note("Valet unlocked: press 3 in a car and it flies itself home", kGold);
}

void Game::note(const std::string& text, Rgba color)
{
    if (!m_notes.empty() && m_notes.back().text == text && m_notes.back().age < 1)
        return;
    m_notes.push_back({text, color, 0});
    if (m_notes.size() > 4)
        m_notes.erase(m_notes.begin());
}

// --- Sound ---------------------------------------------------------------------

void Game::play(const std::string& clip, float gain, float pitch)
{
    if (auto c = redline::audio::SoundBank::shared().get(clip)) {
        redline::audio::OneShotVoice::Params p;
        p.gain = gain;
        p.pitch = pitch;
        m_audio->add(std::make_shared<redline::audio::OneShotVoice>(c, p));
    }
}

void Game::sounds(const Controls& c, float)
{
    float road = 0, slide = 0, pace = 1;
    const bool riding = m_mode == Mode::Drive && m_bike;
    const vec3 ear = glm::normalize(glm::cross(vec3(std::sin(m_yaw + m_orbit), 0, std::cos(m_yaw + m_orbit)), vec3(0, 1, 0)));
    m_bikeSound->update(*m_bikes, riding ? m_bike : nullptr, m_bikeEvents, m_eye, ear, m_panel != Panel::None);
    m_bikeEvents.clear();
    if (m_mode == Mode::Drive && m_vehicle) {
        const auto& s = m_vehicle->state();
        const bool quiet = m_panel != Panel::None;
        m_engine->set(s.rpm, s.throttle, quiet ? 0.0f : 0.55f, 0.0f);
        road = quiet ? 0 : std::min(0.35f, std::abs(s.forwardSpeed) * 0.018f);
        pace = 0.7f + std::abs(s.forwardSpeed) * 0.02f;
        for (const auto& w : m_vehicle->wheels())
            if (w.onGround && glm::length(s.velocity) > 2.5f)
                slide = std::max(slide, std::clamp((std::abs(w.lateralSlip) - 0.16f) * 2.5f, 0.0f, 0.5f));
        if (c.handbrake && std::abs(s.forwardSpeed) > 3)
            slide = std::max(slide, 0.35f);
    }
    m_road->gain = road;
    m_road->pitch = pace;
    m_squeal->gain = slide;
    m_horn->gain = m_mode == Mode::Drive && c.horn ? 0.5f : 0.0f;
}

// --- Tests -----------------------------------------------------------------------

bool Game::command(const std::string& line)
{
    std::istringstream s(line);
    std::string w, a;
    s >> w;
    auto say = [](const std::string& t) { redline::log::info("bay: " + t); };
    if (w == "at") {
        float x, z, yaw, pitch = 0, y = 0.05f;
        s >> x >> z >> yaw >> pitch >> y;
        m_feet->teleport({x, y, z});
        m_yaw = yaw;
        m_pitch = pitch;
    } else if (w == "beside") {
        s >> a;
        const int i = m_fleet.find(a);
        if (i < 0 || size_t(i) >= m_cars.size() || m_mode != Mode::Walk)
            return false;
        const Car& c = m_cars[size_t(i)];
        const vec3 p = besideCar(c), d = c.at + vec3(0, 0.6f, 0) - p - vec3(0, kEyes, 0);
        m_feet->teleport(p);
        m_yaw = std::atan2(d.x, d.z);
        m_pitch = std::atan2(d.y, glm::length(flat(d)));
    } else if (w == "controls") {
        s >> m_scripted.ahead >> m_scripted.side >> m_scripted.handbrake >> m_scripted.sprint;
    } else if (w == "press") {
        s >> a;
        Controls& c = m_scripted;
        (a == "use" ? c.use : a == "teleport" ? c.teleport : a == "highlight" ? c.highlight : a == "valet" ? c.valet : a == "upgrades" ? c.upgrades
         : a == "map" ? c.map : a == "view" ? c.view : a == "flip" ? c.flip : a == "clock" ? c.clock : a == "back" ? c.back : a == "help" ? c.help : c.jump) = true;
    } else if (w == "line") { // the driven car to the mouth of its section's first free bay, pointing in: `line off skew`
        if (m_mode != Mode::Drive)
            return false;
        float off = 0, skew = 0, back = 0;
        s >> off >> skew >> back;
        const Car& c = m_cars[size_t(m_driving)];
        for (int b : section(c).bays) {
            const Bay& y = m_lot.bays[size_t(b)];
            if (y.car >= 0)
                continue;
            const vec2 p = y.box.at + y.box.across() * off - y.box.along() * back;
            Box way{(p + y.box.at) * 0.5f, y.box.yaw, boxOf(c).half + vec2(0.3f, back * 0.5f + 0.5f)};
            bool clear = true;
            for (const Car& o : m_cars)
                clear = clear && (&o == &c || !overlap(way, boxOf(o)));
            if (!clear)
                continue;
            putDown({p.x, 0.05f, p.y}, y.box.yaw + skew);
            return true;
        }
        return false;
    } else if (w == "points") {
        int n;
        s >> n;
        m_points += n;
    } else if (w == "buy") {
        int n;
        s >> n;
        buy(n);
    } else if (w == "max") {
        m_points += 1000;
        for (int k = 0; k < 10; ++k)
            buy(0), buy(1), buy(2);
        buy(3), buy(4);
        say("maxed " + std::to_string(allMaxed()));
    } else if (w == "ready") {
        m_teleportIn = m_glowIn = m_valetIn = 0;
    } else if (w == "parkrest") { // all but n of the vehicles, in the order they open
        int leaveOut = 0;
        s >> leaveOut;
        for (size_t sec = 0; sec < m_lot.sections.size(); ++sec)
            for (size_t i = 0; i < m_cars.size(); ++i) {
                Car& c = m_cars[i];
                if (c.section != int(sec) || c.bay >= 0 || int(i) == m_driving || parkedGoal() - m_parked <= leaveOut)
                    continue;
                for (int b : section(c).bays)
                    if (m_lot.bays[size_t(b)].car < 0) {
                        const Box& y = m_lot.bays[size_t(b)].box;
                        c.at = {y.at.x, 0, y.at.y};
                        c.yaw = y.yaw;
                        park(int(i), b, false);
                        break;
                    }
            }
    } else if (w == "drivetest") { // every vehicle: does it pull away, steer, stop and back up?
        int from = 0, step = 1, bad = 0, n = 0;
        s >> from >> step;
        for (size_t i = size_t(from); i < m_cars.size(); i += size_t(step)) {
            if (model(m_cars[i]).bike >= 0)
                continue; // (biketest)
            auto world = std::make_unique<redline::physics::PhysicsWorld>();
            world->addStatic(new JPH::BoxShape(JPH::Vec3(400, 1, 400)), {0, -1, 0});
            const Model& m = model(m_cars[i]);
            redline::physics::Vehicle v(*world, m.data.physics, {0, 0.03f, 0}, turnOf(0));
            auto run = [&](float gas, float brake, float steer, float seconds) {
                for (int k = 0; k < int(seconds * 60); ++k) {
                    redline::physics::DriverInput in;
                    in.throttle = gas * std::clamp((speedLimit() / 3.6f - v.state().forwardSpeed) / 1.2f, 0.0f, 1.0f);
                    in.brake = brake;
                    in.steer = steer;
                    in.handbrake = !gas && !brake;
                    v.drive(in, kStep);
                    world->step(kStep);
                    v.afterPhysics();
                }
            };
            run(0, 0, 0, 1);
            const float rest = v.state().position.y;
            run(1, 0, 0, 4);
            const float top = v.state().forwardSpeed * 3.6f;
            run(1, 0, 1, 3);
            const vec3 f = v.state().rotation * vec3(0, 0, 1);
            const float turned = std::atan2(f.x, f.z);
            run(0, 1, 0, 0);
            for (int k = 0; k < 600 && v.state().forwardSpeed > 0.3f; ++k)
                run(0, 1, 0, 1.0f / 60);
            const float upright = (v.state().rotation * vec3(0, 1, 0)).y;
            run(0, 1, 0, 2);
            const float back = v.state().forwardSpeed * 3.6f;
            const bool ok = top > 12 && std::abs(turned) > 0.3f && upright > 0.95f && back < -2 && std::abs(rest) < 0.12f;
            bad += ok ? 0 : 1;
            ++n;
            char out[200];
            std::snprintf(out, sizeof out, "%s %-34s rest %.2f  4 s: %.0f km/h  turned %.1f  up %.2f  back %.0f", ok ? "ok " : "BAD", m.slug.c_str(), double(rest), double(top), double(turned), double(upright), double(back));
            if (!ok)
                say(out);
        }
        say("drivetest " + std::to_string(n) + " vehicles, " + std::to_string(bad) + " bad");
    } else if (w == "parktest") { // every vehicle, alone on the lot: full pedal into its bay until the kerb stops it, let go. Parked?
        int from = 0, step = 1, n = 0, bad = 0, again = 0;
        s >> from >> step;
        for (int i = 0; i < int(m_cars.size()); ++i)
            unsolid(i);
        for (Car& c : m_cars)
            c.at = {500.0f + float(c.model) * 30, 0, 500}; // (out of the way)
        for (int i = from; i < int(m_cars.size()); i += step) {
            Car& c = m_cars[size_t(i)];
            const auto& l = section(c).bays;
            const int b = l[size_t(i) % l.size()];
            const Box y = m_lot.bays[size_t(b)].box;
            const vec2 p = y.at - y.along() * std::min(y.half.y + model(c).half.z + 3, 14.0f + 0.5f * y.half.y); // (not into the hedge behind)
            c.at = {p.x, 0, p.y};
            c.yaw = y.yaw;
            enter(i);
            Controls go;
            go.ahead = 1;
            auto run = [&](const Controls& k, int steps) {
                for (int t = 0; t < steps && m_mode == Mode::Drive; ++t)
                    this->step(kStep), drive(k, kStep);
            };
            run({}, 20);
            run(go, 420);
            run({}, 180);
            ++n;
            // (Floored into the hedge, a long one may end up askew, and a tank's gun goes over it: then once more, as you would.)
            if (c.bay != b) {
                ++again;
                c.at = {p.x, 0, p.y};
                putDown({p.x, 0.05f, p.y}, y.yaw);
                run({}, 40);
                for (int k = 0; k < 2400 && m_mode == Mode::Drive && y.local(flat(motion().at)).y < -0.15f - 0.25f * std::max(0.0f, motion().ahead); ++k) {
                    Controls slow;
                    slow.ahead = std::clamp((2.2f - motion().ahead) * 0.8f, 0.0f, 1.0f);
                    run(slow, 1);
                }
                run({}, 240);
            }
            if (c.bay != b) {
                ++bad;
                char out[240];
                const Motion z = motion();
                const vec2 q = y.local(flat(c.at));
                std::snprintf(out, sizeof out, "BAD %s fit %d off %.2f %.2f (bay %.2f, car %.2f) y %.2f v %.2f %.2f %.2f still %.2f", model(c).slug.c_str(), int(m_fit), double(q.x), double(q.y), double(y.half.y), double(model(c).half.z), double(c.at.y),
                              double(z.velocity.x), double(z.velocity.y), double(z.velocity.z), double(m_still));
                say(out);
                leave(false);
            }
            unsolid(i);
            if (c.bay >= 0) {
                m_lot.bays[size_t(c.bay)].car = -1;
                --section(c).parked;
                --m_parked;
                c.bay = -1;
            }
            c.at = {500.0f + float(c.model) * 30, 0, 500};
        }
        say("parktest " + std::to_string(n) + " vehicles, " + std::to_string(again) + " at a second go, " + std::to_string(bad) + " bad");
    } else if (w == "biketest") { // every motorbike on the empty lot: away, round, stop, back, then into the fence at 75 km/h
        int from = 0, step = 1, n = 0, bad = 0;
        s >> from >> step;
        for (int i = 0; i < int(m_cars.size()); ++i)
            unsolid(i);
        for (Car& c : m_cars)
            c.at = {500.0f + float(c.model) * 30, 0, 500};
        for (int i = 0, k = 0; i < int(m_cars.size()); ++i) {
            Car& c = m_cars[size_t(i)];
            if (model(c).bike < 0 || k++ % step != from)
                continue;
            const float z = -m_lot.half.y + 9;
            c.at = {-60, 0, z};
            c.yaw = kPi * 0.5f;
            enter(i);
            auto run = [&](float gas, float side, float seconds) {
                Controls k2;
                k2.ahead = gas;
                k2.side = side;
                for (int t = 0; t < int(seconds * 60) && m_mode == Mode::Drive; ++t)
                    this->step(kStep), drive(k2, kStep);
            };
            m_rescues = 0;
            m_leaned = 0;
            run(0, 0, 1);
            const float rest = motion().at.y;
            run(1, 0, 4);
            const float top = motion().ahead * 3.6f, lane = motion().at.z - z;
            const float before = c.yaw;
            run(1, 1, 1.5f); // (right: in from the fence)
            const float quarter = std::abs(wrap(c.yaw - before));
            run(1, 1, 7.0f); // (all the way round, over empty bays)
            const float turned = quarter, lean = m_leaned;
            run(0, 0, 4);
            const float stopped = motion().ahead * 3.6f;
            run(-1, 0, 2.5f);
            const float back = motion().ahead * 3.6f;
            const int fell = m_rescues;
            putDown({20, 0, z + 8}, kPi);
            m_world->bodies().SetLinearVelocity(m_bike->body, JPH::Vec3(0, 0, -75 / 3.6f));
            run(0, 0, 3);
            const int hits = m_rescues - fell;
            const float upright = (motion().turn * vec3(0, 1, 0)).y;
            putDown({20, 0, z}, kPi * 0.5f);
            run(1, 0, 4);
            const float after = motion().ahead * 3.6f;
            const bool ok = top > 18 && top < 32 && std::abs(lane) < 1 && turned > 0.5f && std::abs(stopped) < 1 && back < -3 && fell == 0 && hits > 0 && upright > 0.97f && after > 18 && std::abs(rest) < 0.1f;
            ++n;
            bad += !ok;
            char out[260];
            std::snprintf(out, sizeof out, "%s %-28s rest %.2f top %.0f drift %.2f turned %.2f lean %.2f stop %.1f back %.1f fell %d hits %d up %.2f after %.0f", ok ? "ok " : "BAD", model(c).slug.c_str(), double(rest), double(top),
                          double(lane), double(turned), double(lean), double(stopped), double(back), fell, hits, double(upright), double(after));
            say(out);
            if (m_mode == Mode::Drive)
                leave(false);
            unsolid(i);
            c.at = {500.0f + float(c.model) * 30, 0, 500};
        }
        say("biketest " + std::to_string(n) + " bikes, " + std::to_string(bad) + " bad");
    } else if (w == "sit") { // at the wheel of it, wherever you are
        s >> a;
        const int i = a[0] >= '0' && a[0] <= '9' ? std::atoi(a.c_str()) : m_fleet.find(a);
        if (i < 0 || i >= int(m_cars.size()) || m_mode != Mode::Walk || m_cars[size_t(i)].bay >= 0)
            return false;
        enter(i);
    } else if (w == "crashtest") { // every vehicle, at the fastest the lot ever allows, over a kerb and into a wall: still as good as new?
        int from = 0, step = 1, bad = 0, n = 0, popped = 0;
        s >> from >> step;
        for (size_t i = size_t(from); i < m_cars.size(); i += size_t(step)) {
            if (model(m_cars[i]).bike >= 0)
                continue; // (biketest)
            auto world = std::make_unique<redline::physics::PhysicsWorld>();
            world->addStatic(new JPH::BoxShape(JPH::Vec3(400, 1, 400)), {0, -1, 0});
            world->addStatic(new JPH::BoxShape(JPH::Vec3(40, 0.08f, 1.2f), 0.01f), {0, 0.08f, 20});
            world->addStatic(new JPH::BoxShape(JPH::Vec3(40, 3, 0.5f)), {0, 3, 45});
            redline::physics::Vehicle v(*world, model(m_cars[i]).data.physics, {0, 0.03f, 0}, turnOf(0));
            v.setBulletproofTyres(true);
            auto run = [&](float gas, int steps) {
                for (int k = 0; k < steps; ++k) {
                    redline::physics::DriverInput in;
                    in.throttle = gas;
                    v.drive(in, kStep);
                    world->step(kStep);
                    v.afterPhysics();
                    for (int t = 0; t < 4; ++t)
                        popped += v.tyre(t).condition != redline::physics::TyreCondition::Inflated;
                    keepWhole(v);
                }
            };
            run(0, 30);
            v.rollWheelsAt(75 / 3.6f);
            world->bodies().SetLinearVelocity(v.body(), JPH::Vec3(0, 0, 75 / 3.6f));
            run(0.3f, 240);
            bool whole = v.enginePower() > 0.99f && !v.driveLost();
            for (int t = 0; t < 4; ++t)
                whole = whole && !v.flat(t) && !v.wheelDetached(t);
            v.teleport({0, 0.1f, -100}, turnOf(kPi)); // and it still drives
            run(0, 30);
            run(1, 240);
            const float top = v.state().forwardSpeed * 3.6f;
            ++n;
            if (!whole || top < 12) {
                ++bad;
                say("BAD " + model(m_cars[i]).slug + " whole " + std::to_string(whole) + " speed after " + std::to_string(top));
            }
        }
        say("crashtest " + std::to_string(n) + " vehicles, " + std::to_string(bad) + " bad, tyres mended " + std::to_string(popped));
    } else if (w == "lineup") { // twelve of them side by side, at one level of detail: `lineup page level`
        int page = 0;
        s >> page >> m_fleet.forceLevel;
        std::vector<int> order;
        for (int i = 0; i < int(m_cars.size()); ++i)
            order.push_back(i);
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return model(m_cars[size_t(a)]).half.z < model(m_cars[size_t(b)]).half.z; });
        std::string names;
        m_lineup = 0;
        for (int k = 0; k < int(order.size()); ++k) {
            Car& c = m_cars[size_t(order[size_t(k)])];
            unsolid(order[size_t(k)]);
            c.at = {9000, 0, 9000};
            if (k / 12 == page) {
                m_lineup = std::max(m_lineup, model(c).half.z * 2 + 0.8f);
                names += " " + model(c).slug;
            }
        }
        for (int k = page * 12; k < std::min(int(order.size()), page * 12 + 12); ++k) {
            Car& c = m_cars[size_t(order[size_t(k)])];
            c.at = vec3(2000, 0, 2000) + vec3((1.5f - float(k % 4)) * m_lineup, 0, (1.0f - float(k % 12 / 4)) * m_lineup * 1.25f);
            c.yaw = 2.4f;
        }
        m_hide |= 4 | 8;
        say("lineup" + names);
    } else if (w == "shadows") { // how far they reach (m)
        s >> m_renderer.shadowDistance;
    } else if (w == "hide") {
        s >> m_hide;
        m_renderer.dlssMode = m_hide & 16 ? 0 : m_renderer.dlssMode;
        m_renderer.rayTracing = !(m_hide & 32) && m_renderer.rayTracing;
        m_renderer.volumetricSun = m_hide & 64 ? 0.0f : m_renderer.volumetricSun;
        m_renderer.ambientOcclusion = !(m_hide & 128);
        m_renderer.sceneProbe = !(m_hide & 256);
    } else if (w == "times") { // where the frame goes (ms)
        std::string out = "times";
        for (const auto& x : redline::profile::averages())
            if (x.ms > 0.15)
                out += " " + std::string(x.name) + " " + std::to_string(x.ms).substr(0, 5) + ";";
        say(out);
    } else if (w == "sizes") {
        for (const Model& m : m_fleet.models()) {
            char out[160];
            std::snprintf(out, sizeof out, "size %-38s %.2f x %.2f x %.2f  wheelbase %.2f", m.slug.c_str(), double(m.half.x * 2), double(m.half.y), double(m.half.z * 2), double(m.bike >= 0 ? sandbox::bikes::bikeCatalogue()[size_t(m.bike)].wheelbase : m.data.physics.wheelbase));
            say(out);
        }
    } else if (w == "list") {
        for (const Section& x : m_lot.sections) {
            std::string t = std::string(groups()[size_t(x.group)].name) + " (" + std::to_string(x.total) + "):";
            for (const Car& c : m_cars)
                if (&section(c) == &x)
                    t += " " + model(c).slug;
            say(t);
        }
    } else if (w == "state") {
        const vec3 p = m_mode == Mode::Walk ? m_feet->position() : m_cars[size_t(std::max(0, m_driving))].at;
        char out[240];
        std::snprintf(out, sizeof out, "mode %d parked %d/%d points %d at %.1f %.1f %.1f looking %s fit %d speed %.1f panel %d", int(m_mode), m_parked, parkedGoal(), m_points, double(p.x), double(p.y),
                      double(p.z), m_looking >= 0 ? model(m_cars[size_t(m_looking)]).slug.c_str() : "-", int(m_fit), double(motion().ahead * 3.6f), int(m_panel));
        say(out + std::string(" still ") + std::to_string(m_still));
    } else if (w == "save") {
        save();
    } else if (w == "panel") {
        int n;
        s >> n;
        setPanel(Panel(n));
    } else
        return false;
    return true;
}

} // namespace bay
