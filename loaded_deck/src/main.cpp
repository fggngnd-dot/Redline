// Loaded Deck: one night in Tokyo, September 1964.
#include "Hud.h"
#include "Kit.h"
#include "Look.h"
#include "Night.h"
#include "Timetable.h"
#include "People.h"
#include "Priority.h"
#include "Script.h"
#include "Soundscape.h"
#include "bay/Liner.h"
#include "bay/Trip.h"
#include "rooms/Rooms.h"
#include "ship/Aboard.h"
#include "tokyo/CityView.h"
#include "tokyo/Furniture.h"
#include "tokyo/Crowd.h"
#include "tokyo/Landmarks.h"
#include "tokyo/Lender.h"
#include "tokyo/Lost.h"
#include "tokyo/StreetMap.h"
#include "tokyo/Happenings.h"
#include "tokyo/Outfitters.h"
#include "tokyo/StreetLife.h"
#include "tokyo/Tear.h"
#include "tokyo/Awnings.h"
#include "tokyo/Knock.h"
#include "tokyo/Traffic.h"
#include "tokyo/Wheel.h"

#include "Rain.h"

#include <redline/Graphics.h>
#include <redline/Log.h>
#include <redline/physics/CharacterController.h>
#include <redline/physics/PhysicsWorld.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <map>
#include <string>

namespace {
struct Options {
    std::string hear;       // --hear f.wav: write what was heard (no speakers) beside a --shot
    std::string shot;       // save a picture here and quit
    int frames = 90;        // after this many frames
    float hour = 18.2f;
    bool hourSet = false;
    glm::vec3 at{-14.0f, 0.3f, 14.0f}; // feet
    float yaw = 0.0f, pitch = 0.0f, fly = -1.0f; // degrees; fly: eye height over 0 for pictures
    int width = 1600, height = 900, textures = 2048, dlss = -1;
    std::string play;       // --play "steps": the run plays the game by itself (Script.h); with --shot
    bool vsync = true;
    bool begin = false;     // --begin: where a played night begins, in a picture run
    float thin = 0.35f;     // --thin: how faint a far lamp may be before it goes out (0 keeps all)
    bool ahead = false;     // --ahead: a picture run at the priority the game has when played
    bool aboard = false;    // --aboard x,z,yaw,pitch: start in the casino, standing there (ship's frame)
    glm::vec4 deckAt{0.0f, 18.6f, 0.0f, 0.0f};
    int sit = -1;
    float trip = -1.0f;      // --trip 0..1: on the launch, that far out (above 1: coming back)
    float heat = 0.0f;      // --heat 0..100: how closely the house is watching
    float gas = -1.0f;       // --gas N: test drive, flat out for N seconds
    bool drive = false;      // --drive: start at the wheel of your van
    int purses = -1; // --purses dollars: all the rivals start with that
    int cash = 200, debt = 25000;
    float pumps = -1.0f;     // --pumps N: in the pump room, the engineer N seconds into his round (0: alone)
    float ballast = 0.0f, drunk = 0.0f;
    float buzz = 0.0f, wet = 0.0f; // --buzz -1..1: how the room has taken to you; --wet 0..1
    glm::vec2 look{0.0f};    // --look x,y: seated, glancing round the room (-1..1, as the pointer)
    bool book = false;       // --book: the barman's book open
    int win = 0;             // --win N: that much won, a second before the picture
    int night = 1964;        // --night N: which night's timetable a picture run gets
    std::string event;       // --event ID: standing by that event, once it has begun
    bool police = false;     // --police: near a police box
    std::vector<int> carry;  // --carry 2,9: start with these of Lost::kinds() in hand
    int lost = -1;           // --lost 0 to 13: standing over something dropped in the street
    int shop = -1;           // --shop 0 or 1: outside the bathhouse or the pawnshop
    bool lender = false;     // --lender: at his door
    bool ending = false;     // --ending: the last page
    glm::vec3 pool{-1.0f, 0.0f, 0.0f}; // --pool seconds,lean,bow: that far into a game on the promenade
    int room = -1;           // --room den|cards|pachinko,seconds: that far into the game there; no seconds: just inside the door
    float roomFor = -1.0f;
    bool den = false;        // --den: at its door
    bool title = false;      // --title: the first one
    float soft = 0.45f;      // --soft how rough a wet wall is; 0: the engine's own
    float bounce = 0.8f;     // --bounce brightest a bounced ray may be; 0: no limit
    float lighter = 12.0f;   // --lighter metres: from where people wear the lighter clothes; 12: nowhere, until a quiet PC says 4 is worth it
    bool calm = false;       // --calm: no wind on anything, to see what it costs
    float tear = -1.0f;      // --tear seconds[,blade|roof|board]: the nearest sign goes, that long in
    std::string tears = "blade";
    bool street = false;    // --street: move --at to the nearest street, yaw counted from its direction
};
Options parse(int argc, char** argv)
{
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const char* v = i + 1 < argc ? argv[i + 1] : "";
        auto is = [&](const char* name) { return a == name && ++i < argc; };
        if (is("--shot")) o.shot = v;
        else if (a == "--begin") o.begin = true;
        else if (is("--hear")) o.hear = v;
        else if (is("--play")) o.play = v;
        else if (is("--frames")) o.frames = std::atoi(v);
        else if (is("--hour")) { o.hour = float(std::atof(v)); o.hourSet = true; }
        else if (is("--at")) std::sscanf(v, "%f,%f,%f,%f", &o.at.x, &o.at.z, &o.yaw, &o.pitch);
        else if (is("--street")) { std::sscanf(v, "%f,%f,%f,%f", &o.at.x, &o.at.z, &o.yaw, &o.pitch); o.street = true; }
        else if (is("--aboard")) { std::sscanf(v, "%f,%f,%f,%f", &o.deckAt.x, &o.deckAt.y, &o.deckAt.z, &o.deckAt.w); o.aboard = true; }
        else if (is("--trip")) o.trip = float(std::atof(v));
        else if (is("--gas")) o.gas = float(std::atof(v));
        else if (is("--sit")) { o.sit = std::atoi(v); o.aboard = true; }
        else if (is("--cash")) o.cash = std::atoi(v);
        else if (is("--purses")) o.purses = std::atoi(v);
        else if (is("--thin")) o.thin = float(std::atof(v));
        else if (is("--heat")) o.heat = float(std::atof(v));
        else if (is("--debt")) o.debt = std::atoi(v);
        else if (is("--pumps")) { o.pumps = float(std::atof(v)); o.aboard = true; }
        else if (is("--ballast")) o.ballast = float(std::atof(v));
        else if (is("--drunk")) o.drunk = float(std::atof(v));
        else if (is("--pool")) { std::sscanf(v, "%f,%f,%f", &o.pool.x, &o.pool.y, &o.pool.z); o.aboard = true; }
        else if (is("--buzz")) o.buzz = float(std::atof(v));
        else if (is("--look")) std::sscanf(v, "%f,%f", &o.look.x, &o.look.y);
        else if (is("--wet")) o.wet = float(std::atof(v));
        else if (is("--win")) o.win = std::atoi(v);
        else if (is("--night")) o.night = std::atoi(v);
        else if (is("--event")) o.event = v;
        else if (is("--carry")) { for (const char* c = v; *c; ++c) if (*c >= '0' && *c <= '9') o.carry.push_back(*c - '0'); }
        else if (is("--lost")) o.lost = std::atoi(v);
        else if (is("--shop")) o.shop = std::atoi(v);
        else if (a == "--book") o.book = true;
        else if (a == "--police") o.police = true;
        else if (a == "--lender") o.lender = true;
        else if (a == "--den") o.den = true;
        else if (is("--room")) { o.room = v[0] == 'c' ? 1 : v[0] == 'p' ? 2 : 0; std::sscanf(v, "%*[a-z],%f", &o.roomFor); }
        else if (a == "--ending") o.ending = true;
        else if (a == "--title") o.title = true;
        else if (is("--tear")) { const std::string t = v; o.tear = float(std::atof(v)); if (const size_t c = t.find(','); c != t.npos) o.tears = t.substr(c + 1); }
        else if (is("--fly")) o.fly = float(std::atof(v));
        else if (is("--size")) std::sscanf(v, "%dx%d", &o.width, &o.height);
        else if (is("--textures")) o.textures = std::atoi(v);
        else if (is("--dlss")) o.dlss = std::atoi(v);
        else if (a == "--calm") o.calm = true;
        else if (is("--soft")) o.soft = float(std::atof(v));
        else if (is("--bounce")) o.bounce = float(std::atof(v));
        else if (is("--lighter")) o.lighter = float(std::atof(v));
        else if (a == "--drive") o.drive = true;
        else if (a == "--no-vsync") o.vsync = false;
        else if (a == "--ahead") o.ahead = true;
    }
    return o;
}
glm::vec3 facing(float yaw, float pitch) // yaw 0 = north, clockwise
{
    return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
}
} // namespace

int main(int argc, char** argv)
{
    using redline::Key;
    Options opt = parse(argc, argv);
    redline::Graphics graphics = redline::createGraphics({.title = "Loaded Deck", .width = opt.width, .height = opt.height, .vsync = opt.vsync && opt.shot.empty(), .visible = opt.shot.empty()});
    if (opt.shot.empty() || opt.ahead)
        deck::goAheadOfBackgroundWork();
    redline::Window& window = *graphics.window;
    redline::Renderer& renderer = *graphics.renderer;
    renderer.resetExposure = true;
    renderer.shadowDistance = 260.0f;
    renderer.lensEffects = false; // with this much neon the lens ghosts swamp the picture
    renderer.setCloudMap(deck::stormClouds());
    if (renderer.dlssSupported)
        renderer.dlssMode = opt.dlss >= 0 ? opt.dlss : 2;

    redline::TextureLibrary textures;
    deck::registerLook(textures);
    deck::tokyo::registerFinishes(textures);
    deck::People::registerTextures(textures);
    deck::rooms::Rooms::registerTextures(textures);
    deck::People people;
    people.lighterFrom = opt.lighter;
    if (!people.load())
        return 2;
    deck::Kit kit;
    if (!kit.load(textures))
        return 2;
    deck::Kit streetKit;
    if (!streetKit.load(textures, "tokyo_street.gltf"))
        return 2;
    deck::Kit denKit;
    if (!denKit.load(textures, "tokyo_kit.gltf"))
        return 2;
    deck::Garage garage;
    if (!garage.load(textures))
        return 2;
    deck::tokyo::Landmarks landmarks;
    if (!landmarks.load(textures))
        return 2;
    deck::tokyo::StreetLife::registerTextures(textures);
    renderer.setTextures(textures.build(uint32_t(opt.textures)));
    kit.upload();
    streetKit.upload();
    denKit.upload();
    garage.upload();
    people.upload();

    deck::tokyo::City city;
    if (!city.load(redline::assetPath("deck/city/tokyo.bin")))
        return 2;
    deck::tokyo::Landmarks::clearGround(city);
    deck::tokyo::Lender lender(city);
    deck::tokyo::Outfitters outfitters(city, lender.door());
    const deck::tokyo::Network network(city);
    deck::tokyo::furnish(city, network);
    lender.clearFront(city);
    outfitters.clearFront(city);
    deck::tokyo::Lost lost(city, opt.shot.empty() ? uint64_t(std::time(nullptr)) : 1964);
    deck::tokyo::StreetThings things(city, network, streetKit);
    if (opt.street) {
        const auto r = city.nearestRoad({opt.at.x, opt.at.z}, 4);
        opt.at = {r.at.x, 0.05f, r.at.y};
        opt.yaw += deck::degrees(std::atan2(r.along.x, -r.along.y));
    }
    redline::physics::PhysicsWorld physics;
    landmarks.upload(physics);
    deck::Trip trip(city, physics);
    trip.build();
    lender.build();
    outfitters.build();
    lost.build();
    for (int k : opt.carry)
        lost.carry(k);
    if (opt.police && !lost.boxes().empty())
        opt.at = {lost.boxes()[0].x, 0.3f, lost.boxes()[0].y + 9.0f};
    if (opt.lost >= 0 && size_t(opt.lost) < lost.things().size()) {
        lost.allNow();
        const auto& t = lost.things()[size_t(opt.lost)];
        opt.at = {t.at.x, 0.3f, t.at.y + 1.3f};
        opt.yaw = 0.0f;
        opt.pitch = -48.0f;
    }
    if (opt.shop >= 0) {
        const glm::vec3 n = outfitters.door(opt.shop) + outfitters.out(opt.shop) * 6.0f;
        opt.at = {n.x, 0.3f, n.z};
        opt.yaw = deck::degrees(std::atan2(-outfitters.out(opt.shop).x, outfitters.out(opt.shop).z));
    }
    if (opt.lender) {
        const glm::vec3 n = lender.door() + lender.out() * 5.0f;
        opt.at = {n.x, 0.3f, n.z};
        opt.yaw = deck::degrees(std::atan2(-lender.out().x, lender.out().z));
    }
    deck::rooms::Rooms rooms(denKit, people, city, lender.door(), lender.out(), outfitters.door(outfitters.Parlour), outfitters.out(outfitters.Parlour), opt.shot.empty() ? uint64_t(std::time(nullptr)) : 1964);
    if (opt.den) {
        const glm::vec3 out = rooms.out(rooms.Den), n = rooms.door(rooms.Den) + out * 4.5f;
        opt.at = {n.x, 0.3f, n.z};
        opt.yaw = deck::degrees(std::atan2(-out.x, out.z));
    }
    if (opt.room >= 0) {
        const glm::vec3 n = rooms.door(deck::rooms::Rooms::Which(opt.room)) + rooms.out(deck::rooms::Rooms::Which(opt.room));
        opt.at = {n.x, 0.3f, n.z};
    }
    deck::Bay bay;
    const deck::Liner liner;
    deck::tokyo::CityView view(city, physics);
    deck::tokyo::Traffic traffic(city, network, physics, 7);
    deck::tokyo::Crowd crowd(city, network, 24);
    deck::tokyo::Wheel wheel(garage, physics);
    deck::tokyo::Gale gale(city, physics, streetKit);
    gale.upload();
    deck::tokyo::Tear tear(city, physics, view.signs(), gale);
    deck::tokyo::Awnings awnings(gale.wind());
    awnings.built = {outfitters.door(0), outfitters.door(1), outfitters.door(2), lender.door(), rooms.door(rooms.Den), rooms.door(rooms.Cards)};
    deck::tokyo::Knock knock; // you, met by any of it
    if (!opt.calm)
        crowd.wind = [&](deck::Person& p, float dt) { return gale.carry(p, dt); };
    if (!opt.calm)
        traffic.wind = [&](uint32_t id, deck::Model m, const glm::vec3& at, const glm::mat3& turn, float speed) { return gale.rock(id, m, at, turn, speed); };
    if (!opt.calm)
        things.swing = [&](const deck::tokyo::City::Set& s) { return gale.swing(s); };
    double windMs = 0.0, windWorst = 0.0, windSigns = 0.0, windShops = 0.0; // what all that costs, for the log
    int windSteps = 0;
    const deck::tokyo::StreetMap map(city);
    bool mapOpen = false;
    float mapZoom = 0.0f;
    const glm::vec3 van = traffic.yourVan(opt.at);
    if (opt.shot.empty() || opt.begin) { // the night begins on the pavement, a few steps in front of it
        const glm::quat q = traffic.van()->turn;
        const glm::vec3 to = q * glm::vec3(0, 0, -1);
        opt.at = van + q * glm::vec3(2.7f, 0.0f, 8.0f);
        opt.at.y = 0.3f;
        opt.yaw = glm::degrees(std::atan2(to.x, -to.z)) - 6.0f;
        opt.pitch = 0.0f;
    }
    redline::log::info("Your van stands at " + std::to_string(int(van.x)) + ", " + std::to_string(int(van.z)) + ", " + std::to_string(int(glm::distance(van, opt.at))) + " m away");
    wheel.test = opt.gas;
    if (opt.drive)
        wheel.enter(traffic.take(traffic.parkedNear(van, 1.0f)));
    const redline::Mesh rainDrops(sandbox::rainMesh(9000));

    view.preload(opt.at);
    deck::Hud hud(renderer);
    deck::Night night(uint64_t(opt.shot.empty() ? std::time(nullptr) : 1964));
    night.cash = opt.cash;
    night.debt = opt.debt;
    night.heat = opt.heat;
    night.drunk = opt.drunk;
    deck::Aboard ship(kit, people, 1964);
    if (opt.purses >= 0)
        for (size_t i = 0; i < deck::kGamblers; ++i)
            ship.rivals().habits().of(deck::Rival(i)).money = opt.purses;
    bool aboard = opt.aboard;
    if (aboard)
        ship.stand({opt.deckAt.x, 0.02f, opt.deckAt.y}, deck::radians(opt.deckAt.z), deck::radians(opt.deckAt.w));
    if (opt.pumps >= 0.0f) {
        ship.below();
        if (opt.deckAt.y < 5.0f) // --aboard after --pumps: where in the room
            ship.look(deck::PumpRoom::kAt + glm::vec3(opt.deckAt.x, 0.02f, opt.deckAt.y), deck::radians(opt.deckAt.z), deck::radians(opt.deckAt.w));
        if (opt.pumps > 0.0f)
            ship.pumps().showRound(opt.pumps);
    }
    ship.setBallast(opt.ballast);
    deck::Attire wear{opt.wet};
    if (opt.buzz != 0.0f)
        ship.company().hearOf(opt.buzz, opt.buzz > 0.0f ? 5 : -5);
    ship.company().openBook(opt.book);
    if (opt.trip >= 0.0f) {
        trip.start(opt.trip > 1.0f ? deck::Trip::Going::Back : deck::Trip::Going::Out);
        trip.jump(opt.trip > 1.0f ? opt.trip - 1.0f : opt.trip);
    }
    // When the last launch goes: the wind decides, so it differs from night to night.
    float yaw = deck::radians(opt.yaw), pitch = deck::radians(opt.pitch), hour = opt.hour, fall = 0.0f, bob = 0.0f;
    deck::tokyo::Happenings events(city, network, physics);
    deck::tokyo::StreetLife street(city, network, 64);
    if (!opt.calm)
        street.wind = [&](deck::tokyo::Actor& a, float dt) { gale.carry(a, dt); };
    if (!street.load())
        return 2;
    street.upload();
    float lastBoat = 26.0f;
    auto plan = [&](uint64_t seed) {
        events.begin(seed, hour);
        lastBoat = events.lastBoat();
        if (const int m = int(lastBoat * 60.0f) % 720; lastBoat > 0.0f)
            ship.company().rumour("\"Last launch out of Harumi tonight is " + std::to_string(m < 60 ? 12 : m / 60) + (m % 60 < 10 ? ":0" : ":") + std::to_string(m % 60) + ". After that nobody else comes.\"");
    };
    if (!events.load(redline::assetPath("deck/data/timetable.txt")))
        return 2;
    plan(opt.shot.empty() ? uint64_t(std::time(nullptr)) : uint64_t(opt.night));
    if (!opt.event.empty()) {
        if (!events.view(opt.event, opt.at, yaw, hour)) {
            redline::log::error("--event: " + opt.event + " isn't on that night");
            return 1;
        }
        events.begin(uint64_t(opt.night), hour);
        view.preload(opt.at);
        redline::log::info("At " + opt.event + ": " + std::to_string(opt.at.x) + ", " + std::to_string(opt.at.z) + ", hour " + std::to_string(hour));
    }
    if (opt.room >= 0) {
        rooms.enter(deck::rooms::Rooms::Which(opt.room));
        if (opt.roomFor >= 0.0f)
            rooms.show(opt.roomFor, night);
        else if (opt.aboard) // --aboard x,z,yaw,pitch with --room: where in it
            rooms.stand({opt.deckAt.x, 0.32f, opt.deckAt.y}, deck::radians(opt.deckAt.z), deck::radians(opt.deckAt.w));
        aboard = false;
    }
    if (opt.pool.x >= 0.0f)
        ship.showPool(opt.pool.x, deck::radians(opt.pool.y), deck::radians(opt.pool.z));
    if (opt.sit >= 0)
        ship.sit(opt.sit);
    if (opt.look != glm::vec2(0.0f))
        ship.glance(opt.look);
    redline::physics::CharacterController walker(physics, {.height = 1.72f}, opt.at);

    // A picture run is silent; --hear mixes its sound into a file instead.
    std::unique_ptr<deck::Sound> sound;
    if (opt.shot.empty() || !opt.hear.empty())
        sound = std::make_unique<deck::Sound>(opt.shot.empty());
    deck::Soundscape scape;
    scape.parlour = outfitters.door(outfitters.Parlour) + glm::vec3(0, 1.6f, 0);
    float walked = 0.0f;
    double heard = 0.0, loudest = 0.0;
    bool wasInside = rooms.inside(), wasAboard = aboard, wasUnder = trip.under();
    std::vector<const redline::Mesh*> meshes;
    std::vector<redline::MeshInstance> instances;
    double last = window.time(), slowest = 0.0, gpu = 0.0, cpu = 0.0;
    int counted = 0;
    std::map<std::string, double> passes; // the graphics card's work, by kind
    // Where a slow frame's time went (picture runs): named laps since the frame began.
    std::vector<std::pair<const char*, double>> laps;
    auto lap = [&](const char* name) { laps.emplace_back(name, window.time()); };
    struct Slow { double ms; std::string what; };
    std::vector<Slow> slow;                            // the worst of the whole run
    std::map<std::string, std::pair<int, double>> why; // what took longest in each: how many, and the worst
    // Waiting for the screen is smooth only while every frame is ready in time: one that just
    // misses a refresh is shown for two. So stop waiting where the graphics card can't keep up.
    const float refreshMs = 1000.0f / float(std::max(window.desktopMode().refreshRate, 30));
    float cardMs = 0.0f;
    std::vector<float> times; // every frame, ms
    std::vector<float> cardTimes; // the graphics card's own, each frame
    glm::vec2 lastSeen{0.0f};
    glm::vec3 dry = opt.at; // the last solid place you stood, for when you go in the harbour
    float drowned = 0.0f;   // seconds under
    std::unique_ptr<deck::Script> script;
    std::string state;
    if (!opt.play.empty() && !opt.shot.empty()) {
        script = std::make_unique<deck::Script>(opt.play);
        if (!script->problem().empty()) { // a test that plays nothing must not look like a pass
            redline::log::error("Script: can't read \"" + script->problem() + "\"");
            return 1;
        }
        window.pretend({});
        opt.frames = 1 << 30;
    }
    bool paused = false, title = opt.shot.empty() || opt.title, over = opt.ending;
    char clock[32];
    std::string hint;
    for (int frame = 0; window.isOpen(); ++frame) {
        renderer.beginFrame();
        const double now = window.time();
        if (!opt.shot.empty() && frame > 60 && renderer.screenshotPath.empty() && now - last > 0.0167) {
            std::string where = "Slow frame " + std::to_string(frame - 1) + ", " + std::to_string(int((now - last) * 1000.0)) + " ms:", most = "begin";
            double was = last, longest = 0.0;
            for (const auto& [name, at] : laps) {
                char part[48];
                std::snprintf(part, sizeof part, " %s %.1f", name, (at - was) * 1000.0);
                where += part;
                if (at - was > longest)
                    longest = at - was, most = name;
                was = at;
            }
            if (now - was > longest)
                most = "begin";
            auto& [count, worst] = why[most];
            ++count;
            worst = std::max(worst, (now - last) * 1000.0);
            char place[96];
            std::snprintf(place, sizeof place, " begin %.1f | %s at %.0f, %.0f, hour %.2f, ", (now - was) * 1000.0, aboard ? "aboard" : rooms.inside() ? "in a room" : wheel.driving() ? "driving" : "on foot", double(lastSeen.x), double(lastSeen.y), double(hour));
            slow.push_back({(now - last) * 1000.0, where + place + (script ? script->doing() : "")});
            if (slow.size() >= 400) {
                std::sort(slow.begin(), slow.end(), [](const Slow& a, const Slow& b) { return a.ms > b.ms; });
                slow.resize(60);
            }
        }
        laps.clear();
        if (opt.vsync && opt.shot.empty() && frame > 60) {
            cardMs += (float(renderer.stats().gpuFrameMs) - cardMs) * 0.05f;
            if (window.vsync() ? cardMs > refreshMs * 0.92f : cardMs < refreshMs * 0.75f)
                window.setVsync(!window.vsync());
        }
        const float dt = opt.shot.empty() ? float(std::min(now - last, 0.05)) : 1.0f / 60.0f;
        if (frame > 60 && (opt.shot.empty() || frame <= opt.frames)) { // (the last frame saves the picture)
            slowest = std::max(slowest, now - last);
            cpu += now - last;
            times.push_back(float(now - last) * 1000.0f);
            gpu += double(renderer.stats().gpuFrameMs);
            cardTimes.push_back(renderer.stats().gpuFrameMs);
            ++counted;
            if (!opt.shot.empty())
                for (const auto& p : renderer.stats().gpuPasses)
                    passes[p.name] += double(p.ms);
        }
        last = now;
        const float seconds = float(frame ? now : 0.0);
        if ((opt.shot.empty() || script) && !paused && !title && !over)
            hour = std::min(deck::kNightTo, hour + dt / 300.0f); // five minutes to the hour

        if (opt.win && frame == opt.frames - 60)
            night.collect(opt.win, 0);
        night.hour = hour;
        night.noteFor -= dt;
        if (window.wasKeyPressed(Key::Escape)) {
            if (paused || over)
                break;
            paused = true;
        }
        if (hour >= deck::kNightTo && !trip.under())
            over = true;
        if (window.wasMousePressed(redline::MouseButton::Left)) {
            if (over && !paused) { // the same night, from the top
                night = deck::Night(uint64_t(std::time(nullptr)));
                wear = {};
                hour = opt.hour;
                plan(uint64_t(std::time(nullptr)));
                aboard = over = false;
                rooms.restart(uint64_t(std::time(nullptr)));
                street.again();
                things.loose.clear();
                gale.again();
                tear.again();
                awnings.again();
                knock.again();
                ship.setBallast(0.0f);
                if (wheel.driving())
                    traffic.leave(wheel.leave());
                traffic.yourVan(opt.at);
                mapOpen = false;
                walker.teleport(dry = opt.at);
                drowned = 0.0f;
                yaw = deck::radians(opt.yaw);
                pitch = fall = 0.0f;
                title = true;
            } else
                paused = title = false;
        }
        const bool stopped = paused || title || over;
        const bool pointer = stopped || (aboard && ship.wantsPointer()) || rooms.wantsPointer();
        if ((opt.shot.empty() || script) && window.isCursorCaptured() == pointer)
            window.setCursorCaptured(!pointer);

        const deck::Weather weather = deck::weatherAt(hour, seconds);
        redline::Environment env = deck::lightAt(hour, weather, seconds);
        deck::Eye eye;
        glm::vec3 feet = aboard ? opt.at : wheel.driving() ? wheel.position() : walker.position();
        eye.at = opt.fly >= 0.0f ? opt.at : feet;
        instances.clear();
        renderer.localLights.clear();
        bay.update(weather, seconds);
        if (!stopped && !aboard)
            ship.ride(dt, weather);
        if (!stopped && !trip.under())
            trip.rest(bay, dt);
        float dark = 0.0f;
        if (!stopped) {
            outfitters.step(dt);
            wear.step(dt, aboard || rooms.inside() || trip.under() || wheel.driving() ? 0.0f : weather.rain);
        }
        if (trip.under()) {
            deck::Trip::Arrived done = deck::Trip::Arrived::No;
            if (!stopped)
                done = trip.update(dt, window, bay, hour);
            eye = trip.eye();
            feet = eye.at;
            dark = trip.dark();
            if (done == deck::Trip::Arrived::Ship) {
                aboard = true;
                ship.enter();
            } else if (done == deck::Trip::Arrived::Quay) {
                dry = trip.ashore(&yaw);
                walker.teleport(dry);
                pitch = fall = 0.0f;
            }
        } else if (rooms.inside()) {
            if (!stopped && !rooms.update(dt, window, ship.frame(), night)) {
                walker.teleport(rooms.ashore().feet);
                yaw = rooms.ashore().yaw;
                pitch = fall = 0.0f;
            }
            if (rooms.inside()) {
                dark = rooms.dark();
                eye = rooms.draw(instances, renderer.localLights, renderer.bonePalette, seconds);
            } else
                eye.at = walker.position() + glm::vec3(0, 1.6f, 0);
            env.wetness = env.rain = 0.0f;
            env.fogDensity = 0.0003f;
        } else if (aboard) {
            if (!stopped && !ship.update(dt, window, weather, night))
{
                aboard = false; // back on the launch
                trip.start(deck::Trip::Going::Back);
            }
            dark = ship.dark();
            eye = ship.draw(instances, renderer.localLights, renderer.bonePalette, seconds);
            env.wetness = 0.0f; // carpets, not streets
            env.rain = 0.0f;
            env.fogDensity = 0.0003f; // the air in here is clear, bar the smoke
        } else {
            const bool atWheel = wheel.driving();
            if (window.isCursorCaptured() && !atWheel) {
                yaw += window.mouseDelta().x * 0.0022f;
                pitch = std::clamp(pitch - window.mouseDelta().y * 0.0022f, -1.45f, 1.45f);
            }
            const glm::vec3 ahead = facing(yaw, 0.0f), side{-ahead.z, 0, ahead.x};
            glm::vec3 go = ahead * float(int(window.isKeyDown(Key::W)) - int(window.isKeyDown(Key::S))) + side * float(int(window.isKeyDown(Key::D)) - int(window.isKeyDown(Key::A)));
            if (glm::length(go) > 0.01f)
                go = glm::normalize(go) * (window.isKeyDown(Key::LeftShift) ? 5.2f : 1.9f);
            fall = walker.onGround() ? (window.wasKeyPressed(Key::Space) ? 3.4f : -0.5f) : fall - deck::kG * dt;
            if (!stopped) {
                std::vector<deck::tokyo::Traffic::Obstacle> inTheWay;
                const glm::vec3 v = atWheel ? wheel.velocity() : walker.velocity();
                if (atWheel) { // its true shape: as wide as it is, nose to tail
                    const glm::vec2 on(wheel.position().x, wheel.position().z), nose(std::sin(wheel.yaw()), std::cos(wheel.yaw()));
                    for (float along : {-0.33f, 0.0f, 0.33f})
                        inTheWay.push_back({on + nose * (wheel.length() * along), {v.x, v.z}, wheel.size(), nose});
                } else
                    inTheWay.push_back({{feet.x, feet.z}, {v.x, v.z}, 0.35f});
                for (const glm::vec2& p : crowd.inTheRoad())
                    inTheWay.push_back({p});
                for (const glm::vec2& p : events.inTheRoad())
                    inTheWay.push_back({p});
                for (const glm::vec2& p : street.inTheRoad())
                    inTheWay.push_back({p});
                if (!opt.calm) {
                    const double from = window.time();
                    gale.update(dt, feet, eye.at, hour, seconds, true, things);
                    if (const int f = events.tonight().find("sign_falls"); f >= 0) { // the timetable's own sign over the Ginza crossing
                        const deck::Tonight::Entry& e = events.tonight().entries()[size_t(f)];
                        using Stage = deck::Tonight::Stage;
                        if (e.stage == Stage::On || e.stage == Stage::Over || e.stage == Stage::Cleared) {
                            const auto& how = events.tonight().eventOf(e).outcomes;
                            tear.order(events.tonight().where(f, hour), e.outcome >= 0 && how[size_t(e.outcome)].id == "hangs_by_a_cable", hour < e.start + 0.05f);
                        }
                    }
                    if (opt.tear >= 0.0f && (opt.tear -= dt) < 0.0f) {
                        using Shape = deck::tokyo::SignShape;
                        const glm::vec3 up = tear.drop(feet, opt.tears == "roof" ? Shape::Rooftop : opt.tears == "board" ? Shape::Fascia : Shape::Blade);
                        redline::log::info("Tearing down the sign at " + std::to_string(up.x) + ", " + std::to_string(up.y) + ", " + std::to_string(up.z));
                    }
                    const double tearing = window.time();
                    tear.update(dt, feet, eye.at, hour, seconds);
                    const double shading = window.time();
                    awnings.update(dt, eye.at, eye.forward, hour);
                    windShops += (window.time() - shading) * 1000.0;
                    const glm::vec3 tile = gale.struck(), sign = tear.struck(feet);
                    if (!atWheel && opt.fly < 0.0f && knock.hit(glm::length(sign) > 0.0f ? sign : tile, night))
                        redline::log::info("Knocked down by " + std::to_string(int(glm::length(sign) > 0.0f ? glm::length(sign) : glm::length(tile))) + " newton seconds");
                    knock.step(dt, hour, night);
                    if (knock.down())
                        go = glm::vec3(0.0f);
                    for (const auto& w : tear.inTheWay())
                        inTheWay.push_back({w.at, w.velocity, w.radius});
                    const double ms = (window.time() - from) * 1000.0;
                    windMs += ms;
                    if (frame > 60 && ms > windWorst) {
                        windWorst = ms;
                        windSigns = (window.time() - tearing) * 1000.0;
                    }
                    ++windSteps;
                }
                traffic.update(dt, feet, hour, seconds, inTheWay);
                crowd.update(dt, feet, hour, seconds, env.rain);
                events.update(dt, feet, hour, seconds, env.rain);
                street.update(dt, {feet, {v.x, v.z}, !atWheel}, hour, seconds, env.rain, events.tonight(), night);
                if (night.noteFor <= 0.0f)
                    if (const std::string news = events.news(); !news.empty())
                        night.say(news, 6.0f);
                    else if (const std::string down = tear.news(); !down.empty())
                        night.say(down, 5.0f);
                if (atWheel) {
                    wheel.drive(dt, window, env.wetness);
                    if (!opt.calm)
                        gale.push(wheel.body(), wheel.model());
                }
                else {
                    walker.update(dt, (opt.calm ? go : gale.walk(dt, feet, go) + knock.shove()) + glm::vec3(0, fall, 0));
                    bob += glm::length(go) * dt;
                }
                physics.step(dt);
                if (atWheel)
                    wheel.settle(dt);
                // Off the edge of a quay: down, black, and out again on a boathook.
                const glm::vec3 now = atWheel ? wheel.position() : walker.position();
                if (now.y > -0.5f && frame % 12 == 0) {
                    bool land = true;
                    for (const glm::vec2 d : {glm::vec2(0, 0), glm::vec2(3, 0), glm::vec2(-3, 0), glm::vec2(0, 3), glm::vec2(0, -3)})
                        land = land && city.groundAt(glm::vec2(now.x, now.z) + d) >= 0;
                    if (land)
                        dry = {now.x, 0.2f, now.z};
                }
                if (now.y < deck::tokyo::kSea - 0.3f) {
                    if (drowned <= 0.0f)
                        night.sound("ship/wave_hit", now, 0.9f);
                    drowned += dt;
                    fall = std::max(fall, -1.3f);
                    if (drowned > 1.8f) {
                        if (atWheel)
                            if (const deck::tokyo::Parked p = wheel.leave(); p.yours) {
                                traffic.leave(p);
                                traffic.yourVan(dry);
                            }
                        walker.teleport(dry);
                        pitch = fall = drowned = 0.0f;
                        wear.wet = 1.0f;
                        wear.jacket = false;
                        lost.drop();
                        hour += 0.25f; // he had to find the hook first
                        night.say(atWheel ? "A tug crew fishes you out, and winches out what you were driving. You're soaked to the skin." : "A boatman gets a hook in your collar and heaves. You're out, and soaked to the skin.", 7.0f);
                    }
                } else
                    drowned = 0.0f;
            }
            hint.clear();
            if (wheel.driving()) {
                feet = wheel.position();
                eye = wheel.eye(window, dt);
                dark = std::max(dark, glm::smoothstep(0.0f, 0.7f, drowned));
                if (std::abs(wheel.state().forwardSpeed) < 1.5f && !stopped && window.wasKeyPressed(Key::E)) {
                    yaw = deck::kPi - wheel.yaw();
                    walker.teleport(wheel.door());
                    traffic.leave(wheel.leave());
                    fall = 0.0f;
                }
            } else {
                feet = walker.position();
                dark = std::max(dark, glm::smoothstep(0.0f, 0.7f, drowned));
                eye.forward = facing(yaw, pitch);
                eye.at = opt.fly >= 0.0f ? glm::vec3(opt.at.x, opt.fly, opt.at.z) : feet + glm::vec3(0, 1.60f + 0.018f * std::sin(bob * 4.4f), 0);
                if (opt.fly < 0.0f && !stopped && !opt.calm) {
                    gale.sway(eye.at, eye.up);
                    knock.see(eye.at, eye.up, eye.forward);
                    dark = std::max(dark, knock.dark());
                }
                if (const auto [key, what] = rooms.hint(feet, hour); key == "E") {
                    hint = what;
                    if (!stopped && rooms.use(feet, window, night))
                        hint.clear();
                } else if (!stopped && key == "F" && rooms.use(feet, window, night)) {
                } else if (trip.atLanding(feet)) {
                    const bool barred = hour < night.barredUntil;
                    const bool sails = hour <= lastBoat && !barred && wear.welcome();
                    hint = !barred && hour <= lastBoat && !sails ? "\"Not dripping like that, sir.\" Try the bathhouse in Tsukiji, or the pawnshop in Shimbashi" : sails ? "Take the launch to the Bellwether" : barred ? "\"Not you. Come back in a while.\"" : "No more launches tonight";
                    if (sails && !stopped && window.wasKeyPressed(Key::E)) {
                        trip.start(deck::Trip::Going::Out);
                        hint.clear();
                    }
                } else if (outfitters.at(outfitters.Pawn, feet) && lost.pawn(!stopped && window.wasKeyPressed(Key::E), night, hint)) {
                } else if (outfitters.use(feet, !stopped && window.wasKeyPressed(Key::E), hour, night, wear, hint)) {
                    dark = outfitters.dark();
                } else if (lender.atDoor(feet)) {
                    const int all = std::min(night.debt, night.cash / 100 * 100);
                    hint = night.debt <= 0 ? "Nothing more to say to him" : all <= 0 ? "Come back with money" : "Pay " + deck::dollars(all) + (all == night.debt ? ", all of it" : " toward it");
                    if (all > 0 && !stopped && window.wasKeyPressed(Key::E)) {
                        night.cash -= all;
                        night.debt -= all;
                        night.say(night.debt > 0 ? "He counts it twice. \"First light,\" he says." : "He tears your note in half and gives you both pieces.", 7.0f);
                    }
                } else if (lost.use(feet, hour, !stopped && window.wasKeyPressed(Key::E), night, hint)) {
                } else if (const int near = traffic.parkedNear(feet, 1.4f); near >= 0) {
                    const deck::tokyo::Parked& p = traffic.parked(near);
                    hint = p.yours ? "Your van" : std::string("Take the ") + deck::Garage::spec(p.model).title;
                    if (!stopped && window.wasKeyPressed(Key::E)) {
                        wheel.enter(traffic.take(near));
                        walker.park(feet);
                        hint.clear();
                    }
                } else if (!street.offer().empty()) {
                    hint = street.offer();
                    if (!stopped && window.wasKeyPressed(Key::E))
                        street.act(events.tonight(), night);
                }
            }
        }
        lap("world");
        view.update(eye.at, eye.forward, {feet});
        lap("stream");
        meshes.clear();
        const size_t gridThings = instances.size(), gridLamps = renderer.localLights.size();
        renderer.blackouts.clear();
        if (!rooms.inside()) { // no windows: the city can wait
            view.draw(eye.at, hour, seconds, env.nightLights, meshes, instances, renderer.localLights);
            const size_t signs = instances.size();
            outfitters.draw(people, eye.at, hour, seconds, instances, renderer.localLights, renderer.bonePalette);
            lender.draw(people, eye.at, seconds, env.nightLights, instances, renderer.localLights, renderer.bonePalette);
            lost.draw(eye.at, hour, instances);
            landmarks.draw(eye.at, hour, seconds, env.nightLights, instances, renderer.localLights);
            things.draw(eye.at, seconds, env.nightLights, instances, renderer.localLights);
            renderer.blackouts = events.dark();
            if (!renderer.blackouts.empty()) { // everything up to here hangs on the city's power
                for (size_t i = gridThings; i < instances.size(); ++i)
                    if ((int(instances[i].params.w + 0.5f) & 64) == 0)
                        instances[i].params.w += 64.0f;
                for (size_t i = gridThings; i < signs; ++i)
                    instances[i].params.x *= events.sign(instances[i].position);
                for (size_t i = gridLamps; i < renderer.localLights.size(); ++i)
                    renderer.localLights[i].color *= events.power(renderer.localLights[i].position);
            }
            bay.draw(eye.at, env, instances);
            deck::Stage afloat = ship.frame();
            afloat.out = &instances;
            afloat.lights = &renderer.localLights;
            liner.draw(afloat, eye.at, seconds, aboard);
            trip.draw(garage, people, eye.at, seconds, env.nightLights, instances, renderer.localLights, renderer.bonePalette);
            if (!aboard) {
                gale.draw(eye.at, instances, renderer.localLights);
                tear.draw(eye.at, instances);
                awnings.draw(eye.at, instances);
                street.draw(eye.at, eye.forward, seconds, env.nightLights, instances, renderer.localLights, renderer.bonePalette);
                events.draw(people, eye.at, eye.forward, seconds, instances, renderer.localLights, renderer.bonePalette);
                crowd.draw(people, eye.at, eye.forward, seconds, instances, renderer.localLights, renderer.bonePalette);
                if (wheel.driving())
                    wheel.draw(people, eye.at, seconds, env.nightLights, instances, renderer.localLights, renderer.bonePalette);
                traffic.draw(garage, people, eye.at, seconds, env.nightLights, instances, renderer.localLights, renderer.bonePalette);
            }
            rooms.drawDoors(eye.at, hour, seconds, instances, renderer.localLights, renderer.bonePalette);
        }
        if (env.rain > 0.0f) {
            redline::MeshInstance r;
            r.mesh = &rainDrops;
            r.position = eye.at;
            r.params = {0.10f + 0.14f * env.rain, 0.0f, 0.0f, 32.0f + 256.0f};
            instances.push_back(r);
        }
        // Far lamps too faint to notice go out, gently: in the avenues there are hundreds.
        std::erase_if(renderer.localLights, [&](redline::LocalLight& l) {
            const float d = std::max(glm::distance(l.position, eye.at) - l.radius - glm::length(l.lineHalf), 0.0f);
            const float seen = std::max({l.color.r, l.color.g, l.color.b}) * l.radius * l.radius / std::max(d * d, 1.0f);
            const float keep = opt.thin > 0.0f ? glm::smoothstep(opt.thin, opt.thin * 2.0f, seen) : 1.0f;
            l.color *= keep;
            return keep <= 0.0f;
        });
        renderer.shadowsEnabled = env.sunIntensity > 0.002f;
        renderer.bounceLimit = opt.bounce;
        renderer.wetWallRoughness = opt.soft;
        renderer.sceneProbe = !aboard || !ship.inCabin(); // small room, bare bulb: the probe smears it over the walls
        lap("lists");
        if (sound) {
            const float far = aboard ? ship.walked() : rooms.inside() ? rooms.walked() : bob;
            const float step = std::abs(far - walked) < 2.0f ? far - walked : 0.0f;
            walked = far;
            sound->hush(paused);
            sound->begin(dt, eye.at, eye.forward, eye.up, aboard != wasAboard || trip.under() != wasUnder || rooms.inside() != wasInside);
            wasInside = rooms.inside();
            wasAboard = aboard;
            wasUnder = trip.under();
            scape.hear(*sound, {eye.at, feet, hour, dt, step, aboard && !trip.under(), window.isKeyDown(Key::LeftShift), rooms.inside() ? int(rooms.which()) : -1, events.tonight().on("fire_watch"), weather, ship, trip, city, traffic, crowd, wheel}, night.cues);
            if (!aboard && !rooms.inside())
            {
                street.sound(*sound);
                gale.sound(*sound);
                tear.sound(*sound);
                awnings.sound(*sound);
            }
            sound->end();
            if (!opt.hear.empty()) {
                const double rms = double(sound->hear(dt));
                heard += rms * rms;
                loudest = std::max(loudest, rms);
            }
        } else
            night.cues.clear();
        // What you've drunk, and the end of the night.
        redline::ScreenEffects& fx = renderer.screenEffects;
        fx = {};
        const float gone = glm::smoothstep(0.15f, 1.0f, night.drunk);
        fx.doubleVision = 0.75f * gone;
        fx.wobble = 0.8f * gone;
        fx.blur = 0.5f * gone;
        fx.vignette = 0.45f * gone;
        fx.time = seconds;
        if (over)
            fx.blur = 2.4f;
        const glm::ivec2 size = window.framebufferSize();
        redline::CameraView camera;
        camera.view = glm::lookAt(eye.at, eye.at + eye.forward, eye.up);
        camera.projection = glm::perspective(deck::radians(eye.fov), float(size.x) / float(std::max(size.y, 1)), 0.08f, 9000.0f);
        camera.position = eye.at;
        lastSeen = {eye.at.x, eye.at.z};
        // What you owe, what you have, what time it is.
        hud.begin(renderer, size);
        const float mid = hud.width() * 0.5f;
        if (!title && !over) {
            hud.text(deck::dollars(night.cash), {60.0f, 84.0f}, 46.0f, deck::Hud::kGold, redline::TextAlign::Left, deck::Hud::Face::Deco);
            hud.text(night.debt > 0 ? "You owe " + deck::dollars(night.debt) : "Paid in full", {60.0f, 118.0f}, 24.0f, deck::Hud::kCream);
            const int minutes = int(hour * 60.0f) % 1440;
            std::snprintf(clock, sizeof clock, "%d:%02d %s", (minutes / 60 + 11) % 12 + 1, minutes % 60, minutes < 720 ? "am" : "pm");
            hud.text(clock, {hud.width() - 60.0f, 84.0f}, 36.0f, deck::Hud::kCream, redline::TextAlign::Right, deck::Hud::Face::Deco);
            if (aboard) {
                hud.text("Heat", {60.0f, 158.0f}, 20.0f, deck::Hud::kCream);
                hud.meter({106.0f, 149.0f}, 180.0f, night.heat / 100.0f, night.heat > 70.0f ? deck::Hud::kRed : deck::Hud::kGold);
                if (!stopped)
                    ship.hud(hud, night);
            }
            if (!aboard && !rooms.inside() && !stopped && !lost.carried().empty())
                hud.text(lost.line(), {60.0f, wear.line()[0] ? 188.0f : 158.0f}, 22.0f, deck::Hud::kCream);
            if (!aboard && !rooms.inside() && !stopped && wear.line()[0])
                hud.text(wear.line(), {60.0f, 158.0f}, 22.0f, wear.welcome() ? deck::Hud::kCream : redline::Rgba{1.0f, 0.47f, 0.36f, 1.0f});
            if (rooms.inside() && !stopped)
                rooms.hud(hud, night);
            else if (trip.under() && !stopped)
                hud.keys({{"E", "Skip"}});
            else if (!aboard && !stopped && !mapOpen) {
                if (wheel.driving()) {
                    hud.text(std::to_string(int(std::abs(wheel.state().forwardSpeed) * 3.6f + 0.5f)), {hud.width() - 130.0f, 1010.0f}, 64.0f, deck::Hud::kCream, redline::TextAlign::Right, deck::Hud::Face::Deco);
                    hud.text("km/h", {hud.width() - 60.0f, 1010.0f}, 24.0f, deck::Hud::kCream, redline::TextAlign::Right);
                    if (std::abs(wheel.state().forwardSpeed) < 1.5f)
                        hud.keys({{"E", "Get out"}, {"C", "Camera"}, {"L", "Lamps"}, {"M", "Map"}});
                } else if (!hint.empty()) {
                    if (const auto [key, what] = rooms.hint(feet, hour); key == "F")
                        hud.keys({{"E", hint}, {key, what}, {"M", "Map"}});
                    else
                        hud.keys({{"E", hint}, {"M", "Map"}});
                } else
                    hud.keys({{"M", "Map"}});
            }
            if (!aboard && !rooms.inside() && !trip.under() && !stopped) {
                const glm::vec2 you{feet.x, feet.z};
                const float way = std::atan2(eye.forward.x, -eye.forward.z);
                std::vector<deck::tokyo::StreetMap::Mark> marks{{"The launch", deck::Trip::pier()}, {"The lender", {lender.door().x, lender.door().z}}};
                marks.push_back({"Bathhouse", {outfitters.door(0).x, outfitters.door(0).z}});
                marks.push_back({"Pachinko", {outfitters.door(2).x, outfitters.door(2).z}});
                marks.push_back({"Pawnshop", {outfitters.door(1).x, outfitters.door(1).z}});
                if (const auto* t = lost.nearest(feet, hour, deck::tokyo::Lost::kSpotted); t && !wheel.driving())
                    marks.push_back({"Something lying there", t->at});
                if (lost.named())
                    marks.push_back({"Police box", lost.box(feet)});
                for (const auto& m : events.marks(hour))
                    marks.push_back({m.name, m.at});
                marks.push_back({"The arches", {rooms.door(rooms.Den).x, rooms.door(rooms.Den).z}});
                if (const deck::tokyo::Parked* p = traffic.van())
                    marks.push_back({"Your van", {p->at.x, p->at.z}});
                if (window.wasKeyPressed(Key::M))
                    mapOpen = !mapOpen;
                if (mapOpen) {
                    mapZoom = std::clamp(mapZoom + window.scrollDelta() * 0.5f, 0.0f, 4.0f);
                    map.draw(hud, you, way, mapZoom, marks);
                    hud.keys({{"M", "Fold it away"}, {"Wheel", "Closer"}});
                } else
                    map.compass(hud, you, way, marks);
            } else
                mapOpen = false;
            if (night.noteFor > 0.0f)
                hud.text(night.note, {hud.width() * 0.5f, 890.0f}, 30.0f, deck::Hud::kCream.withAlpha(std::min(1.0f, night.noteFor * 2.0f)), redline::TextAlign::Center);
            if (dark > 0.0f)
                hud.rect({0, 0}, {hud.width(), 1080.0f}, {0, 0, 0, dark});
        }
        using Face = deck::Hud::Face;
        constexpr auto kMid = redline::TextAlign::Center;
        if (over) {
            const bool paid = night.debt <= 0;
            hud.rect({0, 0}, {hud.width(), 1080.0f}, {0.02f, 0.02f, 0.03f, 0.62f});
            hud.text("First light", {mid, 330.0f}, 110.0f, deck::Hud::kGold, kMid, Face::Deco);
            const char* line = paid ? night.cash >= 25000 ? "Your note is paid, and you could buy his house." : "Your note is paid. The day is your own."
                               : night.debt < 25000     ? "He has some of his money. He wanted all of it."
                                                        : "He wanted it at first light. This is first light.";
            hud.text(line, {mid, 410.0f}, 34.0f, deck::Hud::kCream, kMid);
            const std::pair<const char*, std::string> rows[] = {{"In your pocket", deck::dollars(night.cash)}, {"Still owed", deck::dollars(night.debt)},
                                                                {"Won at the tables", deck::dollars(night.won)}, {"Lost at the tables", deck::dollars(night.lost)},
                                                                {"Put off the ship", std::to_string(night.thrownOut) + (night.thrownOut == 1 ? " time" : " times")}};
            float y = 520.0f;
            for (const auto& [name, value] : rows) {
                hud.text(name, {mid - 260.0f, y}, 28.0f, deck::Hud::kCream);
                hud.text(value, {mid + 260.0f, y}, 32.0f, deck::Hud::kGold, redline::TextAlign::Right, Face::Deco);
                y += 52.0f;
            }
            hud.text("Click for another night. Esc to quit.", {mid, 860.0f}, 28.0f, deck::Hud::kCream, kMid);
        } else if (title && !paused) {
            hud.rect({0, 0}, {hud.width(), 1080.0f}, {0.02f, 0.02f, 0.04f, 0.45f});
            hud.text("Loaded Deck", {mid, 430.0f}, 170.0f, deck::Hud::kGold, kMid, Face::Deco);
            hud.text("Tokyo, Thursday 24 September 1964. A typhoon is on its way up the coast.", {mid, 510.0f}, 32.0f, deck::Hud::kCream, kMid);
            hud.text("You owe " + deck::dollars(night.debt) + " to a man in Shimbashi, and he wants it at first light. You have " + deck::dollars(night.cash) + ".", {mid, 556.0f}, 32.0f,
                     deck::Hud::kCream, kMid);
            hud.text("The launch to the casino ship leaves from the Harumi pier.", {mid, 602.0f}, 32.0f, deck::Hud::kCream, kMid);
            hud.text("Click to begin", {mid, 740.0f}, 40.0f, deck::Hud::kGold, kMid, Face::Deco);
        }
        if (paused) {
            hud.rect({0, 0}, {hud.width(), 1080.0f}, {0, 0, 0, 0.55f});
            hud.text("Loaded Deck", {hud.width() * 0.5f, 500.0f}, 96.0f, deck::Hud::kGold, redline::TextAlign::Center, deck::Hud::Face::Deco);
            hud.text("Click to carry on. Esc again to quit.", {hud.width() * 0.5f, 570.0f}, 30.0f, deck::Hud::kCream, redline::TextAlign::Center);
        }
        if (!opt.shot.empty() && frame == opt.frames)
            renderer.screenshotPath = opt.shot;
        if (script) {
            char line[200];
            std::snprintf(line, sizeof line, "%s | $%d, owes $%d, heat %d, key %d | %s | %s", rooms.inside() ? rooms.wantsPointer() ? "at a mat" : "in a room" : trip.under() ? "launch" : aboard ? ship.wantsPointer() ? "at a table" : ship.isBelow() ? "pump room" : "ship" : wheel.driving() ? "driving" : "street",
                          night.cash, night.debt, int(night.heat / 10.0f) * 10, int(night.key), night.noteFor > 0.0f ? night.note.c_str() : "", aboard ? "" : hint.c_str());
            if (state != line)
                redline::log::info(std::string("  ") + (state = line));
            deck::Script::Sense you;
            you.driving = wheel.driving() && !aboard;
            you.street = !aboard && !rooms.inside();
            you.busy = trip.under();
            you.offered = you.street && !hint.empty();
            const glm::vec3 look = aboard ? glm::transpose(ship.frame().turn) * eye.forward : eye.forward, here = aboard ? ship.feet() : rooms.inside() ? rooms.feet() : feet;
            you.at = {here.x, here.z};
            you.ahead = you.driving ? glm::vec2(std::sin(wheel.yaw()), std::cos(wheel.yaw())) : glm::normalize(glm::vec2(look.x, look.z) + glm::vec2(1e-6f, 0.0f));
            you.speed = you.driving ? wheel.state().forwardSpeed : 0.0f;
            if (you.driving)
                for (const auto& p : traffic.passing(feet, 30.0f)) {
                    const glm::vec2 to = glm::vec2(p.at.x, p.at.z) - you.at;
                    const float on = glm::dot(to, you.ahead), beside = std::abs(to.x * you.ahead.y - to.y * you.ahead.x);
                    if (on > 0.0f && beside < (glm::dot(glm::vec2(p.velocity.x, p.velocity.z), you.ahead) < -0.5f ? 1.6f : 1.8f))
                        you.gap = std::min(you.gap, on - 2.0f);
                }
            if (you.driving && you.gap < 9.0f)
                you.whom = traffic.stuck(4.0f, feet, 14.0f);
            you.route = [&](glm::vec2 a, glm::vec2 b, bool wheels) {
                auto dryAll = [&](glm::vec2 to) {
                    for (float t = 0.0f; t < 1.0f; t += 2.0f / std::max(glm::distance(a, to), 2.0f))
                        if (city.groundAt(glm::mix(a, to, t)) < 0 && glm::distance(glm::mix(a, to, t), deck::Trip::pier()) > 6.0f)
                            return false;
                    return true;
                };
                if (!wheels && glm::distance(a, b) < 260.0f && dryAll(b))
                    return std::vector<glm::vec2>{};
                auto way = network.route(a, b, !wheels);
                size_t first = 0; // the nearest street may be across the water
                while (first < way.size() && first < 60 && !dryAll(way[first]))
                    ++first;
                if (first < way.size() && first < 60)
                    way.erase(way.begin(), way.begin() + std::ptrdiff_t(first));
                return way;
            };
            you.find = [&](const std::string& name, glm::vec2& at) {
                std::vector<std::pair<std::string, glm::vec3>> all;
                if (aboard)
                    all = {{"roulette", {0.4f, 0, 0.1f}}, {"craps", {-3.45f, 0, 4.2f}}, {"blackjack", {3.9f, 0, 1.2f}}, {"slots", {-2.8f, 0, 11.6f}}, {"bar", {-2.4f, 0, -15.6f}}, {"cashier", {-6.6f, 0, 18.4f}}, {"crew", {8.0f, 0, 19.2f}}, {"gangway", {0.0f, 0, 19.2f}}, {"captain", {-8.2f, 0, -19.2f}}};
                else if (rooms.inside())
                    all = {{"mat", rooms.which() == rooms.Den ? glm::vec3(0.6f, 0, 1.25f) : rooms.which() == rooms.Cards ? glm::vec3(0.0f, 0, 1.0f) : glm::vec3(-2.03f, 0, 0.1f)}, {"prizes", {0.9f, 0, -4.6f}}, {"out", rooms.wayOut()}};
                else {
                    all = {{"pier", {deck::Trip::pier().x, 0, deck::Trip::pier().y}}, {"lender", lender.door()}, {"cards", rooms.door(rooms.Cards)}, {"den", rooms.door(rooms.Den)}, {"bathhouse", outfitters.door(0)}, {"pawnshop", outfitters.door(1)}, {"pachinko", outfitters.door(2)}};
                    if (const deck::tokyo::Parked* p = traffic.van())
                        all.push_back({"van", p->at});
                    if (const auto* t = lost.nearest(feet, hour, 1e6f))
                        all.push_back({"lost", {t->at.x, 0, t->at.y}});
                    const glm::vec2 box = lost.box(feet);
                    all.push_back({"police", {box.x, 0, box.y}});
                }
                for (const auto& [n, p] : all)
                    if (n == name) {
                        at = {p.x, p.z};
                        return true;
                    }
                return false;
            };
            if (const std::string snap = script->step(window, dt, you, hour); !snap.empty())
                renderer.screenshotPath = snap;
            if (script->done() && opt.frames == 1 << 30)
                opt.frames = frame + 20;
        }
        lap("sound+hud");
        renderer.render(meshes, instances, camera, env, size);
        lap("render");
        window.endFrame();
        lap("end");
        if (!opt.shot.empty() && frame > opt.frames + 1)
            break;
        if (window.wasKeyPressed(Key::F12))
            renderer.screenshotPath = "loaded_deck.bmp";
    }
    if (!opt.hear.empty()) {
        sound->save(opt.hear);
        char line[120];
        std::snprintf(line, sizeof line, "Heard: %.1f dB on average, %.1f dB at the loudest", 10.0 * std::log10(heard / std::max(1, opt.frames) + 1e-12), 20.0 * std::log10(loudest + 1e-12));
        redline::log::info(line);
    }
    if (counted > 0) {
        std::vector<std::pair<double, std::string>> dear;
        for (const auto& [name, ms] : passes)
            dear.push_back({ms / counted, name});
        std::sort(dear.rbegin(), dear.rend());
        std::string list;
        for (const auto& [ms, name] : dear)
            if (ms > 0.05)
                list += (list.empty() ? "" : ", ") + name + " " + std::to_string(ms).substr(0, 4);
        const auto& st = renderer.stats();
        redline::log::info("On the card, ms: " + list);
        redline::log::info("Drew " + std::to_string(st.renderWidth) + "x" + std::to_string(st.renderHeight) + " for " + std::to_string(st.outputWidth) + "x" + std::to_string(st.outputHeight) + ", " + st.upscaler + "; " +
                           std::to_string(renderer.localLights.size()) + " lamps, " + std::to_string(st.triangles / 1000) + "k triangles");
        char line[200];
        if (wheel.driving()) {
            const auto& s = wheel.state();
            std::snprintf(line, sizeof line, "At the wheel: %.0f km/h, gear %d, %.0f rpm, %d wheels down, at %.1f %.2f %.1f", s.forwardSpeed * 3.6f, s.gear, s.rpm, s.wheelsOnGround,
                          s.position.x, s.position.y, s.position.z);
            redline::log::info(line);
        }
        std::snprintf(line, sizeof line, "%zu vehicles and %zu people about", traffic.moving(), crowd.size());
        redline::log::info(line);
        redline::log::info(street.roll());
        redline::log::info(gale.roll());
        redline::log::info(tear.roll());
        redline::log::info(awnings.roll());
        std::snprintf(line, sizeof line, "The wind took %.2f ms a step on the processor, %.2f at the worst (%.2f of it signs and awnings); awnings %.2f a step", windMs / std::max(windSteps, 1), windWorst, windSigns, windShops / std::max(windSteps, 1));
        redline::log::info(line);
        {
            const auto n = city.nearestRoad(lastSeen);
            if (n.road >= 0)
                redline::log::info("The street here is " + std::to_string(city.roads[size_t(n.road)].width) + " m wide, class " + std::to_string(city.roads[size_t(n.road)].cls));
        }
        if (const std::string s = traffic.stuck(60.0f); !s.empty())
            redline::log::info("Standing still:" + s);
        std::sort(slow.begin(), slow.end(), [](const Slow& a, const Slow& b) { return a.ms > b.ms; });
        for (size_t i = 0; i < std::min(slow.size(), size_t(script ? 60 : 14)); ++i)
            redline::log::info(slow[i].what);
        for (const auto& [name, n] : why) {
            std::snprintf(line, sizeof line, "Slow for %s: %d frames, worst %.1f ms", name.c_str(), n.first, n.second);
            redline::log::info(line);
        }
        std::sort(times.begin(), times.end());
        std::snprintf(line, sizeof line, "99%% of frames within %.1f ms; %d of %d over 16.7 ms, %d over 33.3 ms", double(times[times.size() * 99 / 100]),
                      int(std::count_if(times.begin(), times.end(), [](float t) { return t > 16.7f; })), counted, int(std::count_if(times.begin(), times.end(), [](float t) { return t > 33.3f; })));
        redline::log::info(line);
        const auto s = view.stats();
        if (!cardTimes.empty()) { // its quickest tenth: about what it takes with the card to ourselves
            std::sort(cardTimes.begin(), cardTimes.end());
            std::snprintf(line, sizeof line, "Graphics card, quickest tenth %.2f ms, half %.2f ms", double(cardTimes[cardTimes.size() / 10]), double(cardTimes[cardTimes.size() / 2]));
            redline::log::info(line);
        }
        std::snprintf(line, sizeof line, "%.1f ms a frame (graphics card %.1f ms), slowest %.1f ms; %zu chunks, %.0f MB of buildings", cpu / counted * 1000.0,
                      gpu / counted, slowest * 1000.0, s.chunksLoaded, double(s.gpuMegabytes));
        redline::log::info(line);
    }
    return script && !script->problem().empty() ? 1 : 0;
}
