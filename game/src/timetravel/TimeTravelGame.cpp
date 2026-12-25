#include "timetravel/TimeTravelGame.h"

#include "CarModels.h"
#include "Cars.h"
#include "Random.h"
#include "ShyTown.h"

#include <redline/Image.h>
#include <redline/MeshBuilder.h>
#include <redline/Textures.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::timetravel {

using redline::Rgba;

namespace {
constexpr float kCarryKg = 25.0f;       // an armful
constexpr float kReach = 1.9f;          // to a bin
constexpr float kLoadReach = 2.3f;      // to the fuel hatch, over the side
constexpr float kTakeSeconds = 0.9f;

// Phosphor colours of the three rows: where to, now, where from.
const Rgba kTo{1.0f, 0.22f, 0.16f, 1.0f}, kNow{0.30f, 1.0f, 0.42f, 1.0f}, kFrom{1.0f, 0.68f, 0.20f, 1.0f};

float yawOf(const glm::quat& q)
{
    const glm::vec3 f = q * glm::vec3(0, 0, 1);
    return std::atan2(f.x, f.z);
}

// A digit on a seven-segment display, every segment there (the dark ones faintly).
void segmentDigit(redline::OverlayCanvas& c, int digit, glm::vec2 at, glm::vec2 size, Rgba lit)
{
    //  bit: 0 top, 1 top right, 2 bottom right, 3 bottom, 4 bottom left, 5 top left, 6 middle
    static const int shapes[] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
    const int on = digit >= 0 && digit <= 9 ? shapes[digit] : 0;
    const float t = size.x * 0.17f, g = t * 0.18f, slant = size.y * 0.07f, half = size.y * 0.5f;
    auto p = [&](float x, float y) { return at + glm::vec2(x + slant * (1.0f - y / size.y), y); };
    auto across = [&](float y, bool l) { // pointed at both ends
        const Rgba k = lit.withAlpha(l ? 1.0f : 0.07f);
        const float a = t * 0.5f + g, b = size.x - t * 0.5f - g, h = t * 0.5f;
        c.quad(p(a + h, y - h), p(b - h, y - h), p(b - h, y + h), p(a + h, y + h), k);
        c.triangle(p(a, y), p(a + h, y - h), p(a + h, y + h), k);
        c.triangle(p(b, y), p(b - h, y + h), p(b - h, y - h), k);
    };
    auto down = [&](float x, float y0, float y1, bool l) {
        const Rgba k = lit.withAlpha(l ? 1.0f : 0.07f);
        const float h = t * 0.5f;
        y0 += g;
        y1 -= g;
        c.quad(p(x - h, y0 + h), p(x + h, y0 + h), p(x + h, y1 - h), p(x - h, y1 - h), k);
        c.triangle(p(x, y0), p(x + h, y0 + h), p(x - h, y0 + h), k);
        c.triangle(p(x, y1), p(x - h, y1 - h), p(x + h, y1 - h), k);
    };
    const float h = t * 0.5f;
    across(h, on & 1);
    down(size.x - h, h, half, on & 2);
    down(size.x - h, half, size.y - h, on & 4);
    across(size.y - h, on & 8);
    down(h, half, size.y - h, on & 16);
    down(h, h, half, on & 32);
    across(half, on & 64);
}

// "NOV 05 1955 06:15 PM" in the dash's own order; what is dark stays dark.
constexpr float kRowWide = 13.0f * 0.72f + 5.2f * 0.42f + 0.72f; // for a row 1 tall
void dateRow(redline::OverlayCanvas& c, const DashRow& r, glm::vec2 at, float height, Rgba lit)
{
    const glm::vec2 d{height * 0.56f, height};
    const float step = height * 0.72f, gap = height * 0.42f;
    float x = at.x;
    auto digits = [&](const std::string& text) {
        for (char k : text) {
            segmentDigit(c, k >= '0' && k <= '9' ? k - '0' : -1, {x, at.y}, d, lit);
            x += step;
        }
        x += gap;
    };
    c.setFont(0);
    if (r.month[0] >= 'A') // letters, in the narrow face the signs use
        c.text(r.month, {x, at.y + height}, height * 1.32f, lit);
    else
        for (size_t i = 0; i < 2; ++i)
            segmentDigit(c, r.month[i] >= '0' && r.month[i] <= '9' ? r.month[i] - '0' : -1, {x + step * float(i), at.y}, d, lit);
    x += step * 2.6f + gap;
    digits(r.day);
    digits(r.year);
    digits(r.hour);
    for (float y : {0.32f, 0.68f})
        c.disc({x - gap * 0.75f, at.y + height * y}, height * 0.055f, lit.withAlpha(r.colon ? 1.0f : 0.1f));
    digits(r.minute);
    c.setFont(1);
    c.text("AM", {x, at.y + height * 0.44f}, height * 0.5f, lit.withAlpha(r.half == 0 ? 1.0f : 0.12f));
    c.text("PM", {x, at.y + height}, height * 0.5f, lit.withAlpha(r.half == 1 ? 1.0f : 0.12f));
}

// A flame 1 m long down -Z from a mouth 1 m across: bright and fat, then pinching out.
redline::MeshData flameMesh(const glm::vec3& hot, const glm::vec3& cool)
{
    redline::MeshBuilder mb;
    constexpr int kRound = 20, kAlong = 12;
    auto at = [](int a, int l) {
        const float t = float(l) / float(kAlong), angle = glm::two_pi<float>() * float(a) / float(kRound);
        const float r = 0.5f * std::pow(1.0f - t, 0.7f) * (1.0f + 0.16f * std::sin(t * 22.0f) * (1.0f - t)); // the shock diamonds' bulges
        return glm::vec3(std::cos(angle) * r, std::sin(angle) * r, -t);
    };
    for (int l = 0; l < kAlong; ++l) {
        const float t = float(l) / float(kAlong);
        for (int a = 0; a < kRound; ++a)
            mb.quad(at(a, l), at(a, l + 1), at(a + 1, l + 1), at(a + 1, l), glm::mix(hot, cool, t), redline::Material::Emissive);
    }
    for (const redline::Vertex& v : mb.data().vertices)
        mb.data().bounds.include(v.position);
    return mb.data();
}

// The booster on the stand-in car: a ribbed bell, its mouth at z = 0, 0.5 m back into the body.
redline::MeshData nozzleMesh()
{
    redline::MeshBuilder mb;
    constexpr int kRound = 40;
    struct Ring { float z, r; glm::vec3 color; };
    const glm::vec3 steel{0.62f, 0.62f, 0.64f}, burnt{0.42f, 0.36f, 0.42f}, dark{0.12f, 0.12f, 0.13f};
    std::vector<Ring> rings{{0.5f, 0.1f, steel}, {0.34f, 0.1f, steel}, {0.3f, 0.15f, steel}, {0.28f, 0.15f, steel}, {0.26f, 0.12f, steel}};
    for (int i = 0; i <= 10; ++i) { // the bell's curve, with a cooling rib on every other step
        const float t = float(i) / 10.0f, r = 0.11f + 0.1f * std::sqrt(t);
        rings.push_back({0.24f - 0.24f * t, r + (i % 2 ? 0.008f : 0.0f), glm::mix(steel, burnt, t)});
    }
    rings.push_back({-0.004f, 0.198f, burnt}); // the lip, then back inside
    for (int i = 0; i <= 8; ++i) {
        const float t = float(i) / 8.0f;
        rings.push_back({0.22f * t, 0.195f - 0.13f * t * t, glm::mix(burnt, dark, t)});
    }
    for (size_t i = 0; i + 1 < rings.size(); ++i)
        for (int a = 0; a < kRound; ++a) {
            auto p = [&](const Ring& r, int k) {
                const float angle = glm::two_pi<float>() * float(k) / float(kRound);
                return glm::vec3(std::cos(angle) * r.r, std::sin(angle) * r.r, r.z);
            };
            mb.quad(p(rings[i], a), p(rings[i + 1], a), p(rings[i + 1], a + 1), p(rings[i], a + 1), rings[i].color, redline::Material::Metal);
        }
    for (const redline::Vertex& v : mb.data().vertices)
        mb.data().bounds.include(v.position);
    return mb.data();
}

float dateRowWidth(float height) { return kRowWide * height; }

// One arc crawling over the car: a jagged line along an ellipsoid a hand's
// width off the body, forking once or twice.
redline::MeshData boltMesh(uint64_t seed, const glm::vec3& half)
{
    redline::MeshBuilder mb;
    Random rng(hashOf(seed, 88));
    const glm::vec3 blue{0.62f, 0.8f, 1.0f};
    auto surface = [&](float a, float e) {
        const float off = rng.range(1.02f, 1.12f);
        return glm::vec3(std::sin(a) * std::cos(e) * half.x, std::sin(e) * half.y, std::cos(a) * std::cos(e) * half.z) * off +
               glm::vec3(rng.range(-0.05f, 0.05f), rng.range(-0.04f, 0.04f), rng.range(-0.05f, 0.05f));
    };
    auto segment = [&](const glm::vec3& a, const glm::vec3& b, float w) {
        const glm::vec3 d = b - a;
        if (glm::length(d) < 1e-3f)
            return;
        const glm::vec3 n = glm::normalize(d);
        const glm::vec3 s = glm::normalize(glm::cross(n, std::abs(n.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0))) * w;
        const glm::vec3 u = glm::normalize(glm::cross(s, n)) * w;
        for (const glm::vec3& k : {s, u}) { // two crossed ribbons, seen from both sides
            mb.quad(a - k, b - k, b + k, a + k, blue, redline::Material::Emissive);
            mb.quad(a + k, b + k, b - k, a - k, blue, redline::Material::Emissive);
        }
    };
    float a = rng.range(0.0f, glm::two_pi<float>()), e = rng.range(-0.2f, 1.1f);
    const float da = rng.range(-0.16f, 0.16f), de = rng.range(-0.05f, 0.05f);
    glm::vec3 at = surface(a, e);
    const int steps = rng.range(9, 16);
    for (int i = 0; i < steps; ++i) {
        a += da + rng.range(-0.09f, 0.09f);
        e = std::clamp(e + de + rng.range(-0.1f, 0.1f), -0.35f, 1.3f);
        const glm::vec3 next = surface(a, e);
        const float w = 0.011f * (1.0f - 0.6f * float(i) / float(steps));
        segment(at, next, w);
        if (rng.chance(0.2f)) {
            glm::vec3 from = next;
            for (int k = 0; k < 3; ++k) {
                const glm::vec3 to = from + glm::vec3(rng.range(-0.22f, 0.22f), rng.range(-0.12f, 0.22f), rng.range(-0.22f, 0.22f));
                segment(from, to, w * 0.5f);
                from = to;
            }
        }
        at = next;
    }
    for (const redline::Vertex& v : mb.data().vertices)
        mb.data().bounds.include(v.position);
    return mb.data();
}

} // namespace

float trashIn(StreetPropKind kind)
{
    switch (kind) {
    case StreetPropKind::TrashCan: return 18.0f;
    case StreetPropKind::TrashBags: return 24.0f;
    case StreetPropKind::Dumpster: return 150.0f;
    default: return 0.0f;
    }
}

glm::vec3 arrivalSpot(const World& w, const glm::vec3& from, float& yaw)
{
    const int bx = w.blockX(from.x), bz = w.blockZ(from.z);
    const glm::vec2 lo = w.blockMin(bx, bz);
    const float size = w.settings().blockSize, rw = w.roadWidth(), pitch = w.pitch();
    const bool insideBlock = from.x > lo.x && from.z > lo.y && from.x < lo.x + size && from.z < lo.y + size;
    bool blocked = false;
    if (insideBlock) {
        const BlockPlan plan = w.planBlock(bx, bz);
        blocked = plan.kind == BlockKind::Landmark || plan.kind == BlockKind::Water || plan.kind == BlockKind::River;
        for (const Lot& l : plan.lots)
            blocked = blocked || (from.x > l.x0 - 2.5f && from.x < l.x1 + 2.5f && from.z > l.z0 - 2.5f && from.z < l.z1 + 2.5f);
    } else {
        // On a road strip: does the road run there in that year?
        const bool alongX = from.z <= lo.y, alongZ = from.x <= lo.x;
        blocked = alongX && alongZ ? !w.intersection(bx, bz) : alongX ? !w.roadAlongX(bx, bz) : !w.roadAlongZ(bx, bz);
    }
    if (!blocked)
        return from;
    glm::vec3 best = from;
    float bestD = 1e30f, bestYaw = yaw;
    const float lane = w.settings().laneWidth * 0.5f;
    for (int k = -12; k <= 12; ++k)
        for (int j = -12; j <= 12; ++j) {
            const int x = bx + k, z = bz + j;
            const glm::vec2 b = w.blockMin(x, z);
            if (w.roadX(x, z) == RoadKind::Street) {
                const float mid = b.y - rw * 0.5f;
                const float px = std::clamp(from.x, b.x + 6.0f, b.x + size - 6.0f);
                const float d = glm::length(glm::vec2(px - from.x, mid - from.z));
                if (d < bestD) {
                    const bool east = std::sin(yaw) >= 0.0f; // right-hand traffic: heading +X keeps to the +Z half
                    bestD = d;
                    best = {px, w.settings().kerbHeight, mid + (east ? lane : -lane)};
                    bestYaw = east ? glm::half_pi<float>() : -glm::half_pi<float>();
                }
            }
            if (w.roadZ(x, z) == RoadKind::Street) {
                const float mid = b.x - rw * 0.5f;
                const float pz = std::clamp(from.z, b.y + 6.0f, b.y + size - 6.0f);
                const float d = glm::length(glm::vec2(mid - from.x, pz - from.z));
                if (d < bestD) {
                    const bool south = std::cos(yaw) >= 0.0f; // heading +Z keeps to the -X half
                    bestD = d;
                    best = {mid + (south ? -lane : lane), w.settings().kerbHeight, pz};
                    bestYaw = south ? 0.0f : glm::pi<float>();
                }
            }
        }
    (void)pitch;
    yaw = bestYaw;
    return best;
}

TimeTravelGame::TimeTravelGame(redline::audio::AudioDevice* audio) : m_audio(audio)
{
    deeds.sound = [this](DeedSound s, float gain) {
        switch (s) {
        case DeedSound::Spark: playOneOf("power/spark", 3, gain); break;
        case DeedSound::Switch: playOneOf("gear/switch", 3, gain); break;
        case DeedSound::Dig: playOneOf("gear/dig_soil", 4, gain); break;
        case DeedSound::Leaves:
        case DeedSound::Paper: playOneOf("loot/paper", 3, gain); break;
        }
    };
}

void TimeTravelGame::begin(const Date& start)
{
    deeds.record.clear();
    deeds.restore(story::StoryState());
    paper.clear();
    paper.take(start);
    paper.refresh(deeds.record, flags);
    m_bulletin.clear();
    m_bulletinTime = 0.0f;
}

void TimeTravelGame::save(story::StoryState& out) const
{
    auto date = [&](const std::string& key, const Date& d, bool set) {
        out.set(key + "_day", set ? d.year * 10000 + d.month * 100 + d.day : 0);
        out.set(key + "_time", d.hour * 60 + d.minute);
    };
    date("tt.present", circuits.present, true);
    date("tt.destination", circuits.destination, circuits.hasDestination);
    date("tt.departed", circuits.departed, circuits.hasDeparted);
    out.set("tt.trips", int(circuits.history.size()));
    for (size_t i = 0; i < circuits.history.size(); ++i)
        date("tt.trip" + std::to_string(i), circuits.history[i], true);
    out.set("tt.primed", circuits.primed ? 1 : 0);
    out.set("tt.trash_g", int(circuits.fuel.trashKg() * 1000.0f));
    out.set("tt.cores", circuits.fuel.coreJumps());
    out.set("tt.carried_g", int(m_carriedKg * 1000.0f));
    out.set("tt.carried_core", m_carryingCore ? 1 : 0);
    purse.save(out);
    deeds.save(out);
    paper.save(out);
}

void TimeTravelGame::restore(const story::StoryState& saved)
{
    auto date = [&](const std::string& key, Date& d) {
        const int day = saved.get(key + "_day"), time = std::clamp(saved.get(key + "_time"), 0, 24 * 60 - 1);
        const Date read{day / 10000, day / 100 % 100, day % 100, time / 60, time % 60};
        if (!read.valid())
            return false;
        d = read;
        return true;
    };
    circuits = {};
    if (!date("tt.present", circuits.present))
        circuits.present = home;
    circuits.hasDestination = date("tt.destination", circuits.destination);
    circuits.primed = circuits.hasDestination && saved.get("tt.primed") != 0;
    hover.reset();
    circuits.hasDeparted = date("tt.departed", circuits.departed);
    for (int i = 0, n = std::clamp(saved.get("tt.trips"), 0, int(TimeCircuits::kLogKept)); i < n; ++i)
        if (Date d; date("tt.trip" + std::to_string(i), d))
            circuits.history.push_back(d);
    if (circuits.history.empty() && circuits.hasDeparted) // saved before it kept a log
        circuits.history.push_back(circuits.departed);
    circuits.fuel.set(float(saved.get("tt.trash_g")) * 0.001f, saved.get("tt.cores", FuelBay::kJumpsPerCore));
    m_carriedKg = float(saved.get("tt.carried_g")) * 0.001f;
    m_carryingCore = saved.get("tt.carried_core") != 0;
    purse.restore(saved, circuits.present.year);
    saucerDay = saved.get("tt.did.saucer");
    m_taken.clear();
    m_keypad = false;
    deeds.restore(saved);
    paper.restore(saved);
    if (paper.papers().empty()) // saved before there were any
        paper.take(home);
    paper.refresh(deeds.record, flags);
}

int TimeTravelGame::carModel()
{
    const std::vector<CarDesign>& cars = carCatalogue();
    for (size_t i = 0; i < cars.size(); ++i)
        if (cars[i].slug == "aeon")
            return int(i);
    for (size_t i = 0; i < cars.size(); ++i)
        if (cars[i].scissorDoors)
            return int(i);
    return 0;
}

void TimeTravelGame::load()
{
    m_ready = m_canvas.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
    m_canvas.addFont(redline::assetPath("fonts/barlow/Barlow-SemiBold.ttf"), {24.0f, 44.0f});
    const CarDesign& d = carCatalogue()[size_t(carModel())];
    const glm::vec3 half{d.width * 0.5f + 0.12f, d.roofHeight * 0.62f, d.length * 0.5f + 0.12f};
    for (uint64_t i = 0; i < 14; ++i)
        m_bolts.push_back(std::make_unique<redline::Mesh>(boltMesh(i, half)));
    m_parts.load();
    paper.load();
    deeds.drawing = true;
    m_plume = std::make_unique<redline::Mesh>(flameMesh({0.45f, 0.7f, 1.0f}, {0.1f, 0.2f, 0.75f}));
    m_core = std::make_unique<redline::Mesh>(flameMesh({1.0f, 1.0f, 1.0f}, {0.6f, 0.82f, 1.0f}));
    m_nozzle = std::make_unique<redline::Mesh>(nozzleMesh());
}

void TimeTravelGame::play(const char* name, float gain, float pitch)
{
    if (!m_audio)
        return;
    const redline::audio::ClipPtr clip = redline::audio::SoundBank::shared().get(name);
    if (!clip)
        return;
    redline::audio::OneShotVoice::Params p;
    p.gain = gain;
    p.pitch = pitch;
    m_audio->add(std::make_shared<redline::audio::OneShotVoice>(clip, p));
}

void TimeTravelGame::playOneOf(const char* name, int takes, float gain)
{
    m_roll = m_roll * 1664525u + 1013904223u;
    play((std::string(name) + "_" + std::to_string(1 + int((m_roll >> 8) % uint32_t(takes)))).c_str(), gain);
}

void TimeTravelGame::toggleHover()
{
    hover.toggle();
    play("city/hydraulic", 0.7f);
    play("vehicle/window_motor_1", 0.6f, 0.8f);
}

void TimeTravelGame::step(Simulation& sim, float dt)
{
    const Car* car = sim.cars().byId(carId);
    const bool driving = car && sim.playerCar() == car;
    sim.today = today();
    beSeen(sim, car, dt);
    if (!driving && hover.mode() != HoverDrive::Mode::Wheels && hover.mode() != HoverDrive::Mode::Landing)
        hover.toggle(); // nobody in it: it sets itself down
    hover.step(sim.physics(), sim.world(), car, driving ? hoverInput : HoverInput{}, dt);
}

void TimeTravelGame::beSeen(Simulation& sim, const Car* car, float dt)
{
    m_arriving = std::max(m_arriving - dt, 0.0f);
    if (!car)
        return;
    constexpr uint32_t kCarSource = 0x7FFFFE00u;
    const glm::vec3 at = car->current.position;
    if (m_arriving > 0.0f)
        sim.showOff(Shock::OutOfNowhere, at, kCarSource | uint32_t(circuits.history.size() & 0xFF));
    const PedestrianSystem& people = sim.pedestrians();
    int gapers = 0;
    for (ShockReaction r : {ShockReaction::Watch, ShockReaction::Comment, ShockReaction::BackAway, ShockReaction::Flee, ShockReaction::Point, ShockReaction::Faint})
        gapers += people.shockReactions(Shock::FlyingCar, r);
    if (hover.lift() > 0.3f && hover.height() > 0.3f) {
        sim.showOff(Shock::FlyingCar, at, kCarSource);
        // Between the papers finding the word and a man on the moon.
        constexpr int kEnough = 5;
        if (saucerDay == 0 && sim.today >= 19470626 && sim.today < 19690720 && gapers - m_gapersBefore >= kEnough)
            saucerDay = sim.today;
    } else {
        m_gapersBefore = gapers;
        if (glm::length(car->vehicle->state().velocity) < 9.0f)
            sim.showOff(Shock::OddCar, at, kCarSource);
    }
}

void TimeTravelGame::sounds(const Car* car, float dt)
{
    if (!m_audio)
        return;
    auto loop = [&](std::shared_ptr<redline::audio::LoopVoice>& voice, const char* name) {
        if (voice)
            return;
        if (const redline::audio::ClipPtr clip = redline::audio::SoundBank::shared().get(name)) {
            voice = std::make_shared<redline::audio::LoopVoice>(clip);
            m_audio->add(voice);
        }
    };
    const float near = car ? 1.0f : 0.0f;
    if (hover.lift() > 0.0f || m_burner) {
        loop(m_burner, "fire/jet_fire_1"); // a hot-air balloon's burner, recorded
        loop(m_coils, "power/hum");
    }
    const float ease = std::min(dt * 8.0f, 1.0f);
    if (m_burner) {
        m_burner->gain = glm::mix(m_burner->gain.load(), near * hover.lift() * (0.16f + 0.6f * hover.thrust()), ease);
        m_burner->pitch = 0.75f + 0.45f * hover.thrust();
    }
    if (m_coils) {
        m_coils->gain = glm::mix(m_coils->gain.load(), near * std::max(0.45f * hover.lift(), 0.9f * circuits.charge()), ease);
        m_coils->pitch = 1.0f + 0.35f * hover.thrust() + 0.8f * circuits.charge();
    }
}

int TimeTravelGame::today() const
{
    const Date& d = circuits.present;
    return d.year * 10000 + d.month * 100 + d.day;
}

void TimeTravelGame::placeCar(Simulation& sim, const glm::vec3& near)
{
    sim.today = today();
    // The kerb lane of the road beside them, a few steps along.
    const World& w = sim.world();
    float yaw = glm::half_pi<float>();
    const int bx = w.blockX(near.x), bz = w.blockZ(near.z);
    const glm::vec2 lo = w.blockMin(bx, bz);
    const bool farSide = near.z - lo.y > w.settings().blockSize * 0.5f;
    const float mid = lo.y - w.roadWidth() * 0.5f + (farSide ? w.pitch() : 0.0f);
    glm::vec3 at{near.x + 5.0f, w.settings().kerbHeight, mid + w.settings().laneWidth * 0.5f};
    at = arrivalSpot(w, at, yaw);
    if (Car* old = sim.cars().byId(carId); old && old != sim.playerCar())
        sim.cars().remove(old);
    if (Car* car = sim.spawnCar(carModel(), 0, at, yaw)) {
        car->keep = true;
        carId = car->id;
    }
}

void TimeTravelGame::openKeypad(bool open)
{
    if (open != m_keypad)
        play(open ? "ui/move" : "ui/back", 0.6f);
    m_keypad = open;
    circuits.clearTyped();
}

void TimeTravelGame::tap(const std::string& key)
{
    m_parts.panel.press(key);
    if (key.size() == 5 && key.back() >= '0' && key.back() <= '9') {
        const int d = key.back() - '0';
        circuits.digit(d);
        play("ui/move", 0.55f, 0.94f + 0.02f * float(d));
    } else if (key == "key_clear") {
        circuits.clearTyped();
        play("ui/back", 0.5f);
    } else if (key == "key_ampm") {
        circuits.toggleHalf();
        play("ui/move", 0.55f, 0.85f);
    } else if (key == "key_up" || key == "key_down") {
        // Up is toward the newest at the top of the screen, down goes back through the older ones.
        circuits.scrollLog(key == "key_up" ? -1 : 1);
        play("ui/move", 0.45f, 1.2f);
    } else if (key == "lever_jump") {
        if (circuits.hasDestination) {
            circuits.primed = !circuits.primed;
            play("city/hydraulic", 0.5f, 1.4f);
        } else {
            m_parts.panel.showError();
            play("ui/error", 0.5f);
        }
    } else if (key == "key_enter") {
        const bool toggles = circuits.typed().empty() && !circuits.picked();
        const Entry e = circuits.enter();
        if (e == Entry::Bad) {
            play("ui/error", 0.7f);
            m_parts.panel.showError();
            m_note = "NO SUCH DATE: MONTH, DAY AND YEAR, " + std::to_string(firstYear()) + " TO " + std::to_string(kLastYear);
            m_noteTime = 3.5f;
        } else if (e == Entry::Set) {
            play("ui/confirm", 0.8f);
            if (toggles)
                play("city/hydraulic", 0.5f, 1.4f); // the handle goes over with it
        }
    }
}

void TimeTravelGame::readKeypad(const redline::Window& window)
{
    namespace in = redline::input;
    using redline::Key;
    if (!m_keypad)
        return;
    for (int d = 0; d <= 9; ++d)
        if (window.rawPressed(in::key(Key(int(Key::Num0) + d))) || window.rawPressed(320 + d)) // the row, or the number pad
            tap("key_" + std::to_string(d));
    if (window.rawPressed(in::key(Key::Backspace))) {
        circuits.backspace();
        play("ui/back", 0.4f);
    }
    if (window.rawPressed(in::key(Key::A)) || window.rawPressed(in::key(Key::P))) {
        const int want = window.rawPressed(in::key(Key::P)) ? 1 : 0;
        if (circuits.typedHalf() != want) {
            if (circuits.typedHalf() < 0 && want == 0)
                circuits.toggleHalf(); // (a first press is PM)
            tap("key_ampm");
        }
    }
    if (window.rawPressed(in::key(Key::Up)))
        tap("key_up");
    if (window.rawPressed(in::key(Key::Down)))
        tap("key_down");
    if (window.rawPressed(in::key(Key::Enter)) || window.rawPressed(335))
        tap("key_enter");
}

bool TimeTravelGame::panelCamera(const Simulation& sim, glm::vec3& eye, glm::vec3& at) const
{
    const Car* car = sim.playerCar();
    if (!m_parts.ready() || !car || car->id != carId || m_lean <= 0.0f || (!m_keypad && m_lean < 0.25f))
        return false;
    const TimeCarSpec& spec = timeCarSpec();
    const float blend = sim.blend(), t = m_lean * m_lean * (3.0f - 2.0f * m_lean);
    const glm::quat r = glm::slerp(car->previous.rotation, car->current.rotation, blend);
    const glm::vec3 p = glm::mix(car->previous.position, car->current.position, blend);
    eye = p + r * glm::mix(spec.driverEye, spec.panel.eye, t);
    at = p + r * glm::mix(spec.driverEye + glm::vec3(0.0f, -0.05f, 1.0f), spec.panel.target, t);
    return true;
}

void TimeTravelGame::clickPanel(const Simulation& sim, const glm::vec3& from, const glm::vec3& along)
{
    const Car* car = sim.playerCar();
    if (!m_keypad || !car || car->id != carId)
        return;
    const glm::quat back = glm::conjugate(car->current.rotation);
    const glm::vec3 eye = back * (from - car->current.position), ray = back * along;
    if (const TimePanelSpec::Key* k = m_parts.panel.keyAt(eye, ray))
        tap(k->name);
    else if (m_parts.leverAt(eye, ray))
        tap("lever_jump");
}

void TimeTravelGame::forage(Simulation& sim, float dt, bool held)
{
    m_prompt.clear();
    bool atHatch = false;
    struct Lid { // it opens as he comes with something to put in, and shuts behind him
        float& at;
        const bool& open;
        float dt;
        ~Lid() { at = std::clamp(at + (open ? dt : -dt) / 0.7f, 0.0f, 1.0f); }
    } lid{m_hatch, atHatch, dt};
    if (!held) {
        m_hold = 0.0f;
        m_holdDone = false;
    }
    if (sim.playerCar() || sim.player().state() != Player::State::OnFoot)
        return;
    const glm::vec3 feet = sim.player().feet();
    const World& w = sim.world();

    enum class Act { None, Load, Take, Core, Deed } act = Act::None;
    DeedAct deed = DeedAct::None;
    uint64_t bin = 0;
    float left = 0.0f;
    const Car* car = sim.cars().byId(carId);
    const bool full = circuits.fuel.trashKg() >= FuelBay::kHopperKg - 0.5f;
    if ((m_carriedKg > 0.0f || m_carryingCore) && car && glm::distance(glm::vec2(fuelPort(*car).x, fuelPort(*car).z), glm::vec2(feet.x, feet.z)) < kLoadReach) {
        atHatch = true;
        if (m_carryingCore && circuits.fuel.coreJumps() + FuelBay::kJumpsPerCore > FuelBay::kMaxCoreJumps)
            m_prompt = "THE REACTOR HAS NO ROOM FOR ANOTHER CORE";
        else if (!m_carryingCore && full)
            m_prompt = "THE HOPPER IS FULL";
        else {
            act = Act::Load;
            m_prompt = m_carryingCore ? "HOLD T: LOAD THE CORE" : "HOLD T: LOAD THE TRASH";
        }
    } else if (deed = deeds.offer(sim, circuits.present, m_prompt); deed != DeedAct::None) {
        act = Act::Deed;
    } else if (!m_carryingCore) {
        const int bx = w.blockX(feet.x), bz = w.blockZ(feet.z);
        std::vector<StreetProp> props;
        for (int k = -1; k <= 1; ++k)
            for (int j = -1; j <= 1; ++j)
                streetPropsForBlock(w, bx + k, bz + j, props);
        float nearest = kReach;
        for (const StreetProp& p : props) {
            const float holds = trashIn(p.kind);
            const float d = glm::distance(glm::vec2(p.position.x, p.position.z), glm::vec2(feet.x, feet.z)) -
                            (p.kind == StreetPropKind::Dumpster ? 0.7f : 0.0f);
            if (holds <= 0.0f || d > nearest || streetPropKnocked(p))
                continue;
            nearest = d;
            bin = streetPropId(p);
            const auto it = m_taken.find(bin);
            left = holds - (it == m_taken.end() ? 0.0f : it->second);
        }
        if (bin && left < 0.5f)
            m_prompt = "NOTHING LEFT IN IT";
        else if (bin && m_carriedKg >= kCarryKg - 0.5f)
            m_prompt = "YOUR ARMS ARE FULL";
        else if (bin) {
            act = Act::Take;
            m_prompt = "HOLD T: TAKE THE TRASH";
        } else if (circuits.present.year >= kNuclearAge && m_carriedKg <= 0.0f) {
            // Springfield never had a reactor of its own: the cores sit in City Utilities' substation yards.
            if (w.springfield())
                for (const UtilitySite& u : w.utilitySites())
                    if (glm::distance(u.centre, glm::vec2(feet.x, feet.z)) < 24.0f) {
                        act = Act::Core;
                        m_prompt = "HOLD T: TAKE A FUEL CORE";
                    }
            for (const LandmarkPlacement& l : w.landmarks())
                if (l.id == LandmarkId::KaskawPoint && feet.x > l.min.x && feet.x < l.max.x && feet.z > l.min.y && feet.z < l.max.y) {
                    act = Act::Core;
                    m_prompt = "HOLD T: TAKE A FUEL CORE";
                }
        }
    }
    if (act == Act::None || !held || m_holdDone)
        return;
    m_hold += dt / kTakeSeconds;
    if (m_hold < 1.0f)
        return;
    m_hold = 0.0f;
    m_holdDone = true;
    if (act == Act::Deed) {
        deeds.act(deed, sim, circuits.present);
        if (deed == DeedAct::TakePaper) {
            paper.take(circuits.present);
            paper.refresh(deeds.record, flags);
            paper.setOpen(true);
        } else if (deed != DeedAct::TakeSeedling) {
            m_readAgain = 0.0f;
            m_bulletin = deed == DeedAct::SwitchOff ? "THE SIGN IS OFF. NOTHING BURNS DOWN TONIGHT." : "PLANTED. COME BACK IN SEVENTY YEARS.";
            m_bulletinTime = 7.0f;
        }
    } else if (act == Act::Take) {
        const float kg = std::min(left, kCarryKg - m_carriedKg);
        m_taken[bin] += kg;
        m_carriedKg += kg;
        playOneOf("city/prop_clatter", 3, 0.5f);
    } else if (act == Act::Core) {
        m_carryingCore = true;
        play("city/hydraulic", 0.5f);
    } else if (m_carryingCore) {
        m_carryingCore = !circuits.fuel.loadCore();
        play("city/hydraulic", 0.6f);
    } else {
        m_carriedKg -= circuits.fuel.loadTrash(m_carriedKg);
        playOneOf("city/prop_clatter", 3, 0.6f);
    }
}

glm::vec3 TimeTravelGame::fuelPort(const Car& car) const
{
    const TimeCarSpec& spec = timeCarSpec();
    return car.current.position + car.current.rotation * (spec.length > 0.0f ? spec.fuelPort : glm::vec3(0.0f, 0.7f, -1.0f));
}

bool TimeTravelGame::drawParts(const Car& car, const glm::vec3& position, const glm::quat& rotation, const glm::vec4& paint, float blend,
                               float distance, std::vector<redline::MeshInstance>& out, bool open) const
{
    if (!m_parts.ready())
        return false;
    TimeCarParts::Look look;
    look.car = &car;
    look.position = position;
    look.rotation = rotation;
    look.paint = paint;
    look.wheels = car.wheels;
    for (size_t i = 0; i < 4; ++i) // in the car's frame at the last step, carried to where it's drawn
        look.wheels[i].position = position + rotation * (glm::conjugate(glm::slerp(car.previous.rotation, car.current.rotation, blend)) *
                                                         (glm::mix(car.previousWheels[i].position, car.wheels[i].position, blend) -
                                                          glm::mix(car.previous.position, car.current.position, blend)));
    look.fold = hover.fold();
    look.hatch = open ? 1.0f : std::max(m_hatch * m_hatch * (3.0f - 2.0f * m_hatch), car.controls.trunk());
    look.hood = open ? 1.0f : car.controls.hood();
    look.distance = distance;
    look.doors = {open ? 1.0f : car.door[0], open ? 1.0f : car.door[1]};
    look.circuits = &circuits;
    look.lever = m_lever * m_lever * (3.0f - 2.0f * m_lever);
    m_parts.draw(look, out);
    return true;
}

bool TimeTravelGame::update(Simulation& sim, float dt, bool held)
{
    m_clock += dt;
    m_noteTime = std::max(m_noteTime - dt, 0.0f);
    m_parts.panel.update(dt);
    m_lean = std::clamp(m_lean + (m_keypad ? dt : -dt) / 0.45f, 0.0f, 1.0f);
    m_lever = std::clamp(m_lever + (circuits.primed ? dt : -dt) / 0.3f, 0.0f, 1.0f);
    circuits.followClock(sim.body().clock());
    forage(sim, dt, held);
    m_bulletinTime = std::max(m_bulletinTime - dt, 0.0f);
    if (deeds.update(sim, circuits.present, dt)) {
        std::string what = deeds.takeNews();
        for (char& c : what)
            c = char(std::toupper(static_cast<unsigned char>(c)));
        m_bulletin = "YOU HAVE BROUGHT DOWN " + what + ".";
        m_bulletinTime = 7.0f;
        m_readAgain = 0.0f;
    }
    m_readAgain -= dt; // (events and sightings change it too, so it looks every couple of seconds)
    if (m_readAgain <= 0.0f && !paper.open()) {
        m_readAgain = 2.0f;
        if (paper.refresh(deeds.record, flags))
            deeds.sound(DeedSound::Paper, 0.7f);
    }
    const Car* car = sim.playerCar();
    const bool inCar = car && car->id == carId;
    if (m_keypad && !inCar)
        m_keypad = false;
    const bool jump = circuits.update(dt, inCar ? car->vehicle->state().forwardSpeed : 0.0f, inCar);
    sounds(inCar ? car : nullptr, dt);
    const float q = circuits.charge();
    if (q > 0.02f && circuits.phase() == Phase::Charging) {
        m_sparkIn -= dt;
        if (m_sparkIn <= 0.0f) {
            playOneOf("power/spark", 3, 0.25f + 0.6f * q);
            m_sparkIn = 0.32f - 0.24f * q;
        }
    }
    if (jump) {
        m_flash = 1.0f;
        playOneOf("weather/thunder_near", 6, 0.9f);
    } else {
        m_flash = std::max(m_flash - dt * 1.1f, 0.0f);
    }
    return jump;
}

void TimeTravelGame::arrived(bool newCity)
{
    m_flash = 1.0f;
    m_keypad = false;
    m_arriving = 1.5f;
    if (newCity || circuits.hasDeparted)
        m_taken.clear(); // other bins, or the same ones on another day
    playOneOf("weather/thunder_near", 6, 0.8f);
}

void TimeTravelGame::draw(const Simulation& sim, const glm::vec3& eye, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights) const
{
    const Car* c = nullptr; // (it draws and lands with nobody in it too)
    for (const auto& each : sim.cars().cars())
        if (each->id == carId)
            c = each.get();
    if (c && hover.lift() > 0.0f && m_plume) {
        // The four hubs pushing down, and the booster behind.
        const float blend = sim.blend();
        const glm::quat body = glm::slerp(c->previous.rotation, c->current.rotation, blend);
        const glm::vec3 where = glm::mix(c->previous.position, c->current.position, blend);
        const glm::mat3 r = glm::mat3_cast(body);
        const FoldPose pose = foldPose(hover.fold());
        const uint32_t beat = uint32_t(m_clock * 40.0f);
        auto flame = [&](const glm::vec3& at, const glm::mat3& facing, float wide, float length, uint64_t seed) {
            const float f = 0.88f + 0.24f * float(hashOf(beat, seed) & 0xFF) / 255.0f;
            for (int inner = 0; inner < 2; ++inner) {
                redline::MeshInstance m;
                m.mesh = (inner ? m_core : m_plume).get();
                const float w = wide * (inner ? 0.55f : 1.0f), l = length * f * (inner ? 0.55f : 1.0f);
                m.rotation = facing * glm::mat3(glm::vec3(w, 0, 0), glm::vec3(0, w, 0), glm::vec3(0, 0, l));
                m.position = at + facing * glm::vec3(0, 0, inner ? -0.01f : 0.0f);
                out.push_back(m);
            }
        };
        const auto wheels = hover.foldWheels(c->wheels, c->current.rotation);
        const TimeCarSpec& spec = timeCarSpec();
        const bool own = m_parts.ready();
        const glm::mat3 down = r * glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, 0, -1), glm::vec3(0, 1, 0)); // -Z to straight down
        for (size_t i = 0; i < 4; ++i) {
            const PartPose thruster = foldedHub(spec, i < 2, pose); // the hub's middle, wherever the fold has it
            glm::vec3 centre = thruster.rotation * glm::vec3(0.5f * (i < 2 ? spec.frontTrack : spec.rearTrack), i < 2 ? spec.frontRadius : spec.rearRadius,
                                                             i < 2 ? spec.frontAxleZ : spec.rearAxleZ) + thruster.offset;
            if (i % 2)
                centre.x = -centre.x;
            const glm::vec3 hub = own ? where + r * centre : where + body * (glm::conjugate(c->current.rotation) * (wheels[i].position - c->current.position));
            const float on = hover.lift() * pose.swing;
            if (on > 0.05f) {
                flame(hub - r[1] * 0.12f, down, 0.26f * on, 0.34f * on, i);
                redline::LocalLight l;
                l.position = hub - r[1] * 0.35f;
                l.color = glm::vec3(0.55f, 0.75f, 1.0f) * (7.0f * on);
                l.radius = 6.0f;
                lights.push_back(l);
            }
        }
        const CarDesign& d = carCatalogue()[size_t(c->model)];
        const glm::vec3 mouth = where + r * (own ? spec.nozzle + spec.boosterStowed * (1.0f - pose.booster)
                                                 : glm::vec3(0.0f, d.roofHeight * 0.5f, -d.length * 0.5f - 0.24f + 0.4f * (1.0f - pose.booster)));
        if (!own && pose.booster > 0.0f) {
            redline::MeshInstance m;
            m.mesh = m_nozzle.get();
            m.rotation = r;
            m.position = mouth;
            out.push_back(m);
        }
        if (pose.booster > 0.3f) {
            const float push = pose.booster * (0.12f + 0.88f * hover.thrust());
            flame(mouth + r[2] * 0.06f, r, 0.33f * std::sqrt(push), 2.1f * push, 9);
            redline::LocalLight l;
            l.position = mouth - r[2] * 0.7f;
            l.color = glm::vec3(0.5f, 0.7f, 1.0f) * (14.0f * push);
            l.radius = 13.0f;
            lights.push_back(l);
        }
    }
    deeds.draw(sim, eye, out, lights);
    // The coils charging, and the last of it crackling off after an arrival.
    const float q = std::max(circuits.charge(), m_flash * 0.8f);
    const Car* car = sim.playerCar();
    if (q < 0.03f || !car || car->id != carId || m_bolts.empty())
        return;
    const glm::mat3 rot = glm::mat3_cast(car->current.rotation);
    const glm::vec3 at = car->current.position + rot * glm::vec3(0.0f, 0.12f, 0.0f);
    const uint32_t tick = uint32_t(m_clock * 24.0f); // new arcs 24 times a second
    const int count = 1 + int(q * 7.0f);
    for (int i = 0; i < count; ++i) {
        const uint64_t h = hashOf(tick, uint64_t(i));
        redline::MeshInstance m;
        m.mesh = m_bolts[size_t(h % m_bolts.size())].get();
        m.rotation = rot;
        if (h & 0x10000) { // the same arc on the car's other side
            m.rotation[0] = -m.rotation[0];
            m.rotation[2] = -m.rotation[2];
        }
        m.position = at;
        out.push_back(m);
    }
    const float flicker = 0.6f + 0.4f * float(hashOf(tick, 99) & 0xFF) / 255.0f;
    redline::LocalLight l;
    l.color = glm::vec3(0.45f, 0.68f, 1.0f) * (9.0f * q * q * flicker);
    l.radius = 14.0f;
    for (float z : {-1.9f, 1.9f}) {
        l.position = at + rot * glm::vec3(0.0f, 1.1f, z);
        lights.push_back(l);
    }
}

void TimeTravelGame::drawHud(const Simulation& sim, redline::Renderer& renderer, glm::ivec2 size, bool hidden)
{
    if (!m_ready || size.x <= 0)
        return;
    m_canvas.append(renderer.overlay);
    redline::OverlayCanvas& c = m_canvas;
    const float s = float(size.y) / 1080.0f;
    const glm::vec2 screen(size);
    const Car* car = sim.playerCar();
    if (!hidden && car && car->id == carId && m_keypad && m_parts.ready()) {
        // The panel itself is in front of him: only what the keys do, and what it wants.
        const std::string help = "NUMBERS: MONTH  DAY  YEAR  HOUR  MIN     A / P: AM OR PM     ENTER: SET, OR PRIME     UP / DOWN: PAST TRIPS     T: DONE";
        const glm::vec2 bar{screen.x, 54.0f * s};
        c.rect({0.0f, screen.y - bar.y}, bar, Rgba{0.02f, 0.022f, 0.027f, 0.8f});
        c.setFont(1);
        c.text(help, {screen.x * 0.5f, screen.y - 19.0f * s}, 21.0f * s, Rgba::white(0.9f), redline::TextAlign::Center);
        std::string say = m_noteTime > 0.0f ? m_note : std::string();
        if (say.empty() && circuits.picked())
            say = "TRIP " + std::to_string(int(circuits.history.size()) - circuits.pickedRow()) + ": LEFT " + dateText(*circuits.picked()) + ". ENTER GOES BACK THERE";
        if (say.empty() && circuits.typed().empty() && circuits.hasDestination)
            say = circuits.primed ? "PRIMED FOR " + dateText(circuits.destination) : dateText(circuits.destination) + " IS SET, NOT PRIMED";
        if (!say.empty())
            c.shadowedText(say, {screen.x * 0.5f, screen.y - bar.y - 16.0f * s}, 24.0f * s, m_noteTime > 0.0f ? kTo : Rgba::white(0.95f), redline::TextAlign::Center);
    } else if (!hidden && car && car->id == carId) {
        const float row = 30.0f * s, pad = 16.0f * s, line = 50.0f * s;
        const float dates = dateRowWidth(row), side = 178.0f * s;
        const glm::vec2 box{dates + side + pad * 4.0f, line * 3.0f + pad * 1.6f};
        const glm::vec2 at{(screen.x - box.x) * 0.5f, screen.y - box.y - 34.0f * s};
        c.rect(at, box, Rgba{0.025f, 0.028f, 0.034f, 0.88f});
        c.frame(at, box, 1.5f * s, Rgba{0.5f, 0.54f, 0.6f, 0.35f});
        const bool typing = m_keypad;
        const bool blink = std::fmod(m_clock, 0.8f) < 0.5f;
        struct Row {
            const char* label;
            DashRow row;
            Rgba lit;
        };
        const Row rows[] = {
            {typing ? "TYPE MM DD YYYY, THEN ENTER" : circuits.hasDestination && !circuits.primed ? "DESTINATION, NOT PRIMED" : "DESTINATION",
             destinationRow(circuits), kTo},
            {"PRESENT", dashRow(circuits.present), kNow},
            {"LAST DEPARTED", circuits.hasDeparted ? dashRow(circuits.departed) : DashRow{}, kFrom},
        };
        for (int i = 0; i < 3; ++i) {
            const float y = at.y + pad + line * float(i);
            c.setFont(1);
            c.text(rows[i].label, {at.x + pad, y + 9.0f * s}, 14.0f * s, rows[i].lit.withAlpha(typing && i == 0 && !blink ? 0.4f : 0.75f));
            dateRow(c, rows[i].row, {at.x + pad, y + 14.0f * s}, row, rows[i].lit);
        }
        // Speed, the coils and the fuel.
        const float x = at.x + pad * 3.0f + dates;
        c.rect({x - pad, at.y + pad}, {1.0f * s, box.y - pad * 2.0f}, Rgba{0.5f, 0.54f, 0.6f, 0.3f});
        const int mph = int(std::abs(car->vehicle->state().forwardSpeed) / kMetresPerSecondPerMph + 0.5f);
        const Rgba speed = mph >= int(kJumpMph) ? kTo : Rgba::white(0.95f);
        const float dh = 46.0f * s;
        const int shown = std::min(mph, 999);
        for (int k = 0, div = 100; k < 3; ++k, div /= 10)
            segmentDigit(c, shown >= div || k == 2 ? shown / div % 10 : -1, {x + float(k) * dh * 0.7f, at.y + pad + 2.0f * s}, {dh * 0.54f, dh}, speed);
        c.setFont(1);
        c.text("MPH", {x + dh * 2.25f, at.y + pad + dh}, 18.0f * s, Rgba::white(0.6f));
        const float barY = at.y + pad + dh + 14.0f * s;
        c.rect({x, barY}, {side, 6.0f * s}, Rgba::white(0.12f));
        c.rect({x, barY}, {side * circuits.charge(), 6.0f * s}, Rgba{0.55f, 0.78f, 1.0f, 1.0f});
        const Fuel f = fuelFor(circuits.present.year);
        const int jumps = circuits.fuel.jumpsLeft(circuits.present.year);
        char text[64];
        if (f == Fuel::Core)
            std::snprintf(text, sizeof text, "NUCLEAR CORE");
        else
            std::snprintf(text, sizeof text, "TRASH %.0f / %.0f KG", double(circuits.fuel.trashKg()), double(FuelBay::kHopperKg));
        const Rgba low{1.0f, 0.36f, 0.28f, 1.0f};
        c.text(text, {x, barY + 32.0f * s}, 18.0f * s, Rgba::white(0.85f));
        std::snprintf(text, sizeof text, jumps == 1 ? "%d JUMP LEFT" : "%d JUMPS LEFT", jumps);
        c.text(text, {x, barY + 54.0f * s}, 18.0f * s, jumps > 0 ? kNow : low);

        std::string say = m_noteTime > 0.0f ? m_note : std::string();
        if (say.empty() && !typing)
            switch (circuits.phase()) {
            case Phase::Idle: say = "PRESS T TO SET A DATE"; break;
            case Phase::Safe: say = "PRESS T, THEN ENTER TO PRIME IT"; break;
            case Phase::Primed: say = "PRIMED: REACH 100 MPH AND HOLD IT"; break;
            case Phase::NoFuel:
                say = f == Fuel::Trash ? "NO FUEL: FILL THE HOPPER WITH TRASH" : "NO FUEL: IT NEEDS A CORE FROM KASKAW POINT";
                break;
            case Phase::Charging: break;
            }
        // The thrusters: how high, and the keys that fly it.
        if (hover.flying()) {
            std::snprintf(text, sizeof text, "%.0f M UP", double(std::max(hover.height(), 0.0f)));
            c.shadowedText(text, {at.x + box.x + 18.0f * s, at.y + 30.0f * s}, 26.0f * s, kNow);
            c.shadowedText("SPACE UP   CTRL DOWN   X LAND", {at.x + box.x + 18.0f * s, at.y + 58.0f * s}, 17.0f * s, Rgba::white(0.75f));
        } else {
            c.shadowedText("X: HOVER", {at.x + box.x + 18.0f * s, at.y + 30.0f * s}, 17.0f * s, Rgba::white(0.75f));
        }
        if (!say.empty())
            c.shadowedText(say, {screen.x * 0.5f, at.y - 14.0f * s}, 22.0f * s, circuits.phase() == Phase::NoFuel ? low : Rgba::white(0.92f),
                           redline::TextAlign::Center);
    } else if (!hidden && !car) {
        c.setFont(1);
        const glm::vec2 mid{screen.x * 0.5f, screen.y * 0.74f};
        if (!m_prompt.empty()) {
            c.shadowedText(m_prompt, mid, 24.0f * s, Rgba::white(0.95f), redline::TextAlign::Center);
            if (m_hold > 0.0f) {
                c.rect(mid + glm::vec2(-90.0f * s, 12.0f * s), {180.0f * s, 5.0f * s}, Rgba::white(0.2f));
                c.rect(mid + glm::vec2(-90.0f * s, 12.0f * s), {180.0f * s * m_hold, 5.0f * s}, kNow);
            }
        }
        char text[64] = "";
        if (m_carryingCore)
            std::snprintf(text, sizeof text, "CARRYING A FUEL CORE");
        else if (m_carriedKg > 0.0f)
            std::snprintf(text, sizeof text, "CARRYING %.0f KG OF TRASH", double(m_carriedKg));
        if (text[0])
            c.shadowedText(text, mid + glm::vec2(0.0f, 44.0f * s), 20.0f * s, kTo, redline::TextAlign::Center);
    }
    if (!hidden && !m_keypad) {
        // What he has just done, and the page in his pocket putting itself right.
        c.setFont(1);
        float y = 92.0f * s;
        if (m_bulletinTime > 0.0f) {
            c.shadowedText(m_bulletin, {screen.x * 0.5f, y}, 30.0f * s, Rgba::white(std::min(m_bulletinTime, 1.0f)), redline::TextAlign::Center);
            y += 40.0f * s;
        }
        if (paper.news() && !paper.open()) {
            const float beat = 0.72f + 0.28f * std::sin(m_clock * 4.2f);
            c.shadowedText(car ? "THE PAPER IN YOUR POCKET IS CHANGING     N, ON FOOT: READ IT" : "THE PAPER IN YOUR POCKET IS CHANGING     N: READ IT",
                           {screen.x * 0.5f, y}, 23.0f * s, kFrom.withAlpha(beat), redline::TextAlign::Center);
        }
    }
    paper.draw(c, size);
    if (m_flash > 0.0f) {
        const float a = m_flash >= 1.0f ? 1.0f : m_flash * m_flash;
        c.rect({0.0f, 0.0f}, screen, Rgba{0.93f, 0.97f, 1.0f, a});
    }
}

} // namespace sandbox::timetravel
