// Saving: one text file, one thing a line, the first word saying what it is.
// Planets are written out whole, so a world somebody has found stays the
// world they found even when the game that made it changes.
#include "Game.h"

#include <redline/Log.h>

#include <charconv>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace farwake {

using glm::dvec3;
using glm::vec3;

namespace {
constexpr int kVersion = 1;

struct Out {
    std::ostringstream s;
    Out() { s << std::setprecision(17); }
    template <typename T>
    Out& operator<<(const T& v)
    {
        if constexpr (std::is_same_v<T, std::string>)
            s << std::quoted(v) << ' ';
        else if constexpr (std::is_same_v<T, float>)
            s << std::setprecision(9) << v << std::setprecision(17) << ' ';
        else
            s << v << ' ';
        return *this;
    }
    Out& operator<<(const vec3& v) { return *this << v.x << v.y << v.z; }
    Out& operator<<(const dvec3& v) { return *this << v.x << v.y << v.z; }
    Out& operator<<(const glm::vec4& v) { return *this << v.x << v.y << v.z << v.w; }
    Out& operator<<(const glm::dmat3& m) { return *this << m[0] << m[1] << m[2]; }
    Out& operator<<(const SystemAddress& a) { return *this << a.universe << a.galaxy << a.x << a.y << a.z << a.star; }
    Out& line(const char* tag)
    {
        s << '\n' << tag << ' ';
        return *this;
    }
};
struct In {
    std::istringstream s;
    explicit In(const std::string& l) : s(l) {}
    template <typename T>
    In& operator>>(T& v)
    {
        if constexpr (std::is_same_v<T, std::string>)
            s >> std::quoted(v);
        else
            s >> v;
        return *this;
    }
    In& operator>>(vec3& v) { return *this >> v.x >> v.y >> v.z; }
    In& operator>>(dvec3& v) { return *this >> v.x >> v.y >> v.z; }
    In& operator>>(glm::vec4& v) { return *this >> v.x >> v.y >> v.z >> v.w; }
    In& operator>>(glm::dmat3& m) { return *this >> m[0] >> m[1] >> m[2]; }
    In& operator>>(SystemAddress& a) { return *this >> a.universe >> a.galaxy >> a.x >> a.y >> a.z >> a.star; }
    explicit operator bool() const { return !s.fail(); }
};
std::filesystem::path saveFile(const std::string& asked)
{
    if (!asked.empty())
        return asked;
    char* base = nullptr;
    size_t n = 0;
    _dupenv_s(&base, &n, "APPDATA");
    const std::filesystem::path p = std::filesystem::path(base ? base : ".") / "Farwake" / "save.txt";
    std::free(base);
    return p;
}
} // namespace

std::string Game::saveText()
{
    storeBuildings();
    Out o;
    o.s << "farwake " << kVersion;
    o.line("system") << m_system.at;
    // Half-way through a landing or a take-off counts as standing on the ground.
    Landing l = m_landing;
    dvec3 at = m_shipAt;
    glm::dmat3 axes = m_shipAxes;
    if (l == Landing::Rising)
        l = Landing::Landed, at = m_landFrom, axes = m_landFromAxes;
    if (l == Landing::Descending)
        l = Landing::Landed, at = m_landAt, axes = m_landAxes;
    int mode = int(m_mode);
    if (m_mode == Mode::Eva || m_mode == Mode::Flying)
        mode = int(Mode::Aboard);
    o.line("time") << m_time << m_lastSave;
    o.line("you") << mode << m_at << m_headAhead << m_yaw << m_pitch << m_inside << m_health << m_shield << m_guard << m_credits << int(m_tool) << m_kills;
    o.line("owned");
    for (const bool b : m_owned)
        o << int(b);
    o.line("bag");
    for (const int n : m_bag)
        o << n;
    o.line("hold");
    for (const int n : m_hold)
        o << n;
    o.line("standing") << m_reach[0] << m_reach[1] << m_reach[2];
    o.line("wake") << m_wakeSystem << m_wakePlanet << m_wakePlace;
    o.line("start") << m_startSystem << m_startPlanet << m_startPlace << m_startAhead;
    o.line("ship") << m_ship.type << m_ship.name << m_ship.hull << m_ship.fuel << m_ship.shield << m_ship.thruster << m_ship.pulse << m_ship.jump << m_ship.gulf << m_ship.veil << m_ship.shieldPart << m_ship.gun << m_ship.scanner
                   << m_ship.engineHurt << m_ship.paint << int(l) << at << axes;
    for (const glm::vec4& f : m_ship.fires)
        o.line("fire") << f;
    for (const glm::vec4& b : m_ship.breaches)
        o.line("breach") << b;
    for (const Person& c : m_crew)
        o.line("crew") << c.id << c.name << c.at;
    o.line("visited");
    for (const uint64_t v : m_visited)
        o << v;
    o.line("rocks");
    for (const uint64_t v : m_rocksGone)
        o << v;
    for (auto& [key, r] : m_records) {
        o.line("planet") << key.first << key.second << r.finder;
        eachField(r.planet, [&](const char* name, const auto& v) {
            o << std::string(name) << v;
        });
        for (const Edit& e : r.edits)
            o.line("edit") << int(e.kind) << e.at << e.radius << e.depth;
        auto list = [&](const char* tag, const auto& set) {
            o.line(tag);
            for (const auto v : set)
                o << v;
        };
        list("gone", r.gone);
        list("sites", r.sites);
        list("looted", r.looted);
        list("flora", r.flora);
        list("fauna", r.fauna);
        for (const auto& [id, state] : r.ruins)
            o.line("ruin") << id << state;
        for (const BaseRecord& b : r.bases) {
            o.line("base") << b.id << b.name << b.at << b.axes << b.state;
            for (const PlacedPiece& p : b.pieces)
                o.line("piece") << p.piece << p.at << p.turns << p.health << p.timer;
        }
    }
    o.line("end");
    return o.s.str() + "\n";
}

void Game::saveNow()
{
    if (m_mode == Mode::Dead)
        return;
    const std::filesystem::path file = saveFile(m_options.savePath);
    std::error_code ec;
    if (file.has_parent_path())
        std::filesystem::create_directories(file.parent_path(), ec);
    std::filesystem::path fresh = file, old = file;
    fresh += ".new";
    old += ".old";
    {
        std::ofstream f(fresh, std::ios::binary);
        f << saveText();
        if (!f.flush()) {
            say("Could not save the game.", 8);
            redline::log::error("farwake: could not write " + fresh.string());
            return;
        }
    }
    // The last good save is never the one being written.
    std::filesystem::rename(file, old, ec);
    std::filesystem::rename(fresh, file, ec);
    if (ec)
        say("Could not save the game.", 8);
}

void Game::keepOldSave()
{
    const std::filesystem::path file = saveFile(m_options.savePath);
    std::filesystem::path aside = file;
    aside += ".before";
    std::error_code ec;
    if (std::filesystem::exists(file, ec))
        std::filesystem::copy_file(file, aside, std::filesystem::copy_options::overwrite_existing, ec);
}

bool Game::load()
{
    const std::filesystem::path file = saveFile(m_options.savePath);
    std::ifstream f(file, std::ios::binary);
    if (!f) {
        // A crash between the two renames leaves only the old one.
        std::filesystem::path old = file;
        old += ".old";
        f.clear();
        f.open(old, std::ios::binary);
        if (!f)
            return false;
    }
    std::string l;
    std::getline(f, l);
    if (l.rfind("farwake ", 0) != 0) {
        redline::log::error("farwake: " + file.string() + " is not a save");
        return false;
    }
    SystemAddress at;
    int mode = 0, landing = 0;
    dvec3 shipAt(0);
    glm::dmat3 shipAxes(1.0);
    PlanetRecord* r = nullptr;
    bool whole = false;
    while (std::getline(f, l)) {
        const size_t sp = l.find(' ');
        const std::string tag = l.substr(0, sp);
        In in(sp == std::string::npos ? "" : l.substr(sp + 1));
        auto numbers = [&](auto& set) {
            typename std::decay_t<decltype(set)>::value_type v;
            while (in.s >> v)
                set.insert(v);
        };
        if (tag == "system")
            in >> at;
        else if (tag == "time")
            in >> m_time >> m_lastSave;
        else if (tag == "you") {
            int tool = 0;
            in >> mode >> m_at >> m_headAhead >> m_yaw >> m_pitch >> m_inside >> m_health >> m_shield >> m_guard >> m_credits >> tool >> m_kills;
            m_tool = Tool(std::clamp(tool, 0, int(Tool::Count) - 1));
        } else if (tag == "owned") {
            for (bool& b : m_owned) {
                int v = 0;
                in >> v;
                b = v != 0;
            }
        } else if (tag == "bag") {
            for (int& n : m_bag)
                in >> n;
        } else if (tag == "hold") {
            for (int& n : m_hold)
                in >> n;
        } else if (tag == "standing")
            in >> m_reach[0] >> m_reach[1] >> m_reach[2];
        else if (tag == "wake")
            in >> m_wakeSystem >> m_wakePlanet >> m_wakePlace;
        else if (tag == "start")
            in >> m_startSystem >> m_startPlanet >> m_startPlace >> m_startAhead;
        else if (tag == "ship") {
            in >> m_ship.type >> m_ship.name >> m_ship.hull >> m_ship.fuel >> m_ship.shield >> m_ship.thruster >> m_ship.pulse >> m_ship.jump >> m_ship.gulf >> m_ship.veil >> m_ship.shieldPart >> m_ship.gun >> m_ship.scanner >>
                m_ship.engineHurt >> m_ship.paint >> landing >> shipAt >> shipAxes;
            m_ship.type = std::clamp(m_ship.type, 0, kShipCount - 1);
        } else if (tag == "fire" || tag == "breach") {
            glm::vec4 v;
            in >> v;
            (tag == "fire" ? m_ship.fires : m_ship.breaches).push_back(v);
        } else if (tag == "crew") {
            Person c;
            c.role = Person::Crew;
            in >> c.id >> c.name >> c.at;
            c.home = c.at;
            m_crew.push_back(c);
        } else if (tag == "visited")
            numbers(m_visited);
        else if (tag == "rocks")
            numbers(m_rocksGone);
        else if (tag == "planet") {
            uint64_t star = 0;
            int index = 0;
            in >> star >> index;
            r = &m_records[{star, index}];
            in >> r->finder;
            std::map<std::string, std::string> fields; // by name: a field added later keeps its default
            const std::string rest = std::string(std::istreambuf_iterator<char>(in.s), {});
            In again(rest);
            eachField(r->planet, [&](const char* name, auto& v) {
                std::string key;
                const auto back = again.s.tellg();
                again >> key;
                if (key != name) {
                    again.s.clear();
                    again.s.seekg(back);
                    return;
                }
                again >> v;
            });
        } else if (r && tag == "edit") {
            Edit e;
            int kind = 0;
            in >> kind >> e.at >> e.radius >> e.depth;
            e.kind = decltype(e.kind)(kind);
            r->edits.push_back(e);
        } else if (r && tag == "gone")
            numbers(r->gone);
        else if (r && tag == "sites")
            numbers(r->sites);
        else if (r && tag == "looted")
            numbers(r->looted);
        else if (r && tag == "flora")
            numbers(r->flora);
        else if (r && tag == "fauna")
            numbers(r->fauna);
        else if (r && tag == "ruin") {
            uint64_t id = 0;
            std::string state;
            in >> id >> state;
            r->ruins[id] = state;
        } else if (r && tag == "base") {
            BaseRecord b;
            in >> b.id >> b.name >> b.at >> b.axes >> b.state;
            r->bases.push_back(b);
        } else if (r && tag == "piece" && !r->bases.empty()) {
            PlacedPiece p;
            in >> p.piece >> p.at >> p.turns >> p.health >> p.timer;
            if (p.piece >= 0 && p.piece < int(Piece::Count))
                r->bases.back().pieces.push_back(p);
        } else if (tag == "end")
            whole = true;
    }
    if (!whole)
        redline::log::error("farwake: the save is cut short; loading what is there");
    enterSystem(at);
    m_shipAt = shipAt;
    m_shipAxes = shipAxes;
    m_landing = Landing(landing);
    m_mode = Mode(mode);
    if (m_mode == Mode::Dead)
        m_mode = Mode::Aboard;
    anchor(true);
    nearPlanet();
    say("Welcome back.");
    return true;
}

// ---- For tests and pictures ----

bool Game::command(const std::string& words)
{
    std::istringstream in(words);
    std::string c, a;
    in >> c;
    const dvec3 up = m_near >= 0 ? world().up(m_mode == Mode::OnFoot ? m_at : m_shipAt) : dvec3(0, 1, 0);
    auto stand = [&](const dvec3& at) { // on foot, at a place from the planet's centre
        m_mode = Mode::OnFoot;
        m_at = m_globes[size_t(m_near)]->onGround(world().center + at, 0.3);
        m_velocity = vec3(0);
        anchor(true);
        m_solids->around(m_frame.toLocal(m_at), *m_flora, record(m_near).gone);
        m_solids->walker().teleport(m_frame.toLocal(m_at));
    };
    if (c == "look") {
        in >> m_yaw >> m_pitch;
        m_yaw /= 57.3f;
        m_pitch /= 57.3f;
    } else if (c == "face") { // toward something nearby
        dvec3 to = m_shipAt;
        in >> a;
        for (const Site& s : m_sites)
            if (a == std::to_string(int(s.kind)))
                to = world().center + s.at + up * 2.0;
        const dvec3 d = to - m_at;
        m_headAhead = glm::normalize(d - up * glm::dot(d, up));
        m_yaw = 0;
        m_pitch = float(std::asin(glm::dot(glm::normalize(d - up * 1.6), up)));
    } else if (c == "goto") { // the nearest site of a kind, standing back a little
        int kind = 0;
        double back = 30;
        in >> kind >> back;
        const Site* best = nullptr;
        for (const Site& s : m_sites)
            if (int(s.kind) == kind && (!best || glm::distance(s.at, fromCentre(m_at)) < glm::distance(best->at, fromCentre(m_at))))
                best = &s;
        std::vector<Site> far;
        if (!best && m_near >= 0) {
            far = sitesNear(*m_globes[size_t(m_near)], m_system, fromCentre(m_at), 14000, m_look);
            for (const Site& s : far)
                if (int(s.kind) == kind && (!best || glm::distance(s.at, fromCentre(m_at)) < glm::distance(best->at, fromCentre(m_at))))
                    best = &s;
        }
        if (!best)
            return false;
        const Site s = *best;
        stand(s.at + s.axes[2] * back + s.axes[0] * (back * 0.35));
        const dvec3 d = world().center + s.at - m_at, u = world().up(m_at);
        m_headAhead = glm::normalize(d - u * glm::dot(d, u));
        m_yaw = m_pitch = 0;
        redline::log::info("farwake: at " + s.name);
    } else if (c == "enter") { // straight into it
        float x = 0, y = 0, z = 0;
        in >> x >> y >> z;
        const Site* best = nullptr;
        for (const Site& s : m_sites)
            if (!best || glm::distance(s.at, fromCentre(m_at)) < glm::distance(best->at, fromCentre(m_at)))
                best = &s;
        if (best) {
            m_at = world().center + best->at + best->axes * dvec3(x, y, z);
            m_velocity = vec3(0);
            m_solids->walker().teleport(m_frame.toLocal(m_at));
        }
    } else if (c == "give") {
        int i = 0, n = 0;
        in >> i >> n;
        give(Item(std::clamp(i, 0, kItems - 1)), n);
    } else if (c == "credits")
        in >> m_credits;
    else if (c == "ship") {
        in >> m_ship.type;
        m_ship.hull = type().hull;
        if (m_landing == Landing::Landed && m_near >= 0) {
            m_shipAt = m_globes[size_t(m_near)]->onGround(m_shipAt, double(type().legs));
            settleShip();
        }
    } else if (c == "parts") {
        m_ship.thruster = m_ship.pulse = m_ship.jump = m_ship.gulf = m_ship.veil = m_ship.shieldPart = m_ship.gun = m_ship.scanner = 1;
        m_ship.fuel = type().tank;
        m_ship.breaches.clear();
    } else if (c == "aboard") {
        m_mode = Mode::Aboard;
        m_inside = type().inside.entry;
        m_yaw = type().inside.entryYaw;
        if (vec3 v; in >> v.x >> v.y >> v.z)
            m_inside = v;
    } else if (c == "seat")
        m_mode = Mode::Flying;
    else if (c == "space") { // off in open space, over the nearest world
        double alt = 60000;
        in >> alt;
        const Planet& p = m_system.planets[size_t(std::max(0, m_system.nearest(m_shipAt)))];
        const dvec3 u = p.up(m_shipAt);
        m_shipAt = p.center + u * (p.radius + alt);
        m_shipAxes = axesFor(u, m_headAhead);
        m_landing = Landing::Air;
        m_mode = Mode::Flying;
        anchor(true);
    } else if (c == "thing") { // beside the Nth thing at the nearest site, looking at it
        int n = 0;
        in >> n;
        const Site* best = nullptr;
        for (const Site& s : m_sites)
            if (!s.things.empty() && (!best || glm::distance(s.at, fromCentre(m_at)) < glm::distance(best->at, fromCentre(m_at))))
                best = &s;
        if (!best)
            return false;
        const SiteThing t = best->things[size_t(n) % best->things.size()];
        const dvec3 at = best->at + best->axes * dvec3(t.at), side = best->axes * dvec3(glm::normalize(vec3(t.at.x, 0, t.at.z) + vec3(0.01f, 0, 0)));
        stand(at + side * 1.7);
        const dvec3 d = -side, u = glm::normalize(at);
        m_headAhead = glm::normalize(d - u * glm::dot(d, u));
        m_yaw = 0;
        m_pitch = -0.6f;
        redline::log::info("farwake: beside a " + std::to_string(int(t.kind)) + " holding " + (t.item >= 0 ? itemName(Item(t.item)) : "nothing"));
    } else if (c == "ore" || c == "beast" || c == "foe") { // beside the nearest of them, looking at it
        double back = 3, best = 1e18;
        in >> back;
        dvec3 at(0);
        float high = 0.6f;
        const auto offer = [&](const dvec3& p, float h) {
            if (const double d = glm::distance(p, fromCentre(m_at)); d < best)
                best = d, at = p, high = h;
        };
        if (c == "ore") {
            for (const Spot& s : m_flora->near(m_at, 500, record(m_near).gone))
                if (m_flora->species()[size_t(s.species)].growth == Growth::Ore)
                    offer(s.at, m_flora->species()[size_t(s.species)].height * s.scale * 0.5f);
        } else if (c == "beast") {
            for (const Animal& a : m_fauna->animals())
                if (a.dead < 0)
                    offer(a.at, 0.8f);
        } else
            for (const Person& p : m_people)
                if (p.role == Person::Raider && p.dead < 0)
                    offer(p.at, 1.3f);
        if (best > 1e17)
            return false;
        const dvec3 u = glm::normalize(at), from = glm::normalize(m_shipAxes[2] - u * glm::dot(m_shipAxes[2], u));
        stand(at + from * back);
        const dvec3 d = at + u * double(high) - (fromCentre(m_at) + u * 1.6);
        m_headAhead = glm::normalize(d - u * glm::dot(d, u));
        m_yaw = 0;
        m_pitch = float(std::asin(glm::dot(glm::normalize(d), u)));
    } else if (c == "aim") { // the ship's nose at the nearest pirate, a little ahead of it
        const Craft* best = nullptr;
        for (const Craft& k : m_crafts)
            if (k.hostile && (!best || glm::distance(k.at, m_shipAt) < glm::distance(best->at, m_shipAt)))
                best = &k;
        if (!best)
            return false;
        const double d = glm::distance(best->at, m_shipAt);
        const dvec3 to = glm::normalize(best->at + (best->velocity - m_shipVelocity) * (d / 1500.0) - m_shipAt);
        m_shipAxes = axesFor(glm::normalize(m_shipAxes[1] - to * glm::dot(m_shipAxes[1], to)), to);
        char t[120];
        std::snprintf(t, sizeof t, "farwake: pirate %.0f m off, its hull %.0f, my shield %.0f, bolts %zu", d, double(best->hull), double(m_ship.shield), m_bolts.size());
        redline::log::info(t);
    } else if (c == "toship") {
        stand(fromCentre(m_shipAt + m_shipAxes[2] * (double(type().length) * 0.5 + 2.0)));
        m_headAhead = -m_shipAxes[2];
        m_yaw = m_pitch = 0;
    } else if (c == "world") { // on foot in the morning light on world N of this system, the ship beside you
        int n = 0;
        in >> n;
        const Planet& p = m_system.planets[size_t(n) % m_system.planets.size()];
        const dvec3 star = glm::normalize(m_system.toStar(m_time)), side = glm::normalize(glm::cross(star, dvec3(0.2, 1, 0.1)));
        dvec3 u = star;
        const Terrain t(p);
        for (int i = 0; i < 400; ++i) { // dry, fairly level, the star some way up
            const double a = 0.9 + 0.3 * std::sin(i * 1.7), b = i * 2.4;
            u = glm::normalize(star * std::cos(a) + (side * std::cos(b) + glm::cross(star, side) * std::sin(b)) * std::sin(a));
            if (t.height(u) > (p.sea ? 6.0f : -1e9f) && glm::dot(t.normal(u, nullptr, 12.0), u) > 0.97)
                break;
        }
        m_shipAt = p.center + u * (p.radius + double(t.height(u)) + double(type().legs));
        m_shipAxes = axesFor(u, side);
        m_shipVelocity = dvec3(0);
        m_throttle = 0;
        m_landing = Landing::Landed;
        m_clearShip = true;
        m_mode = Mode::OnFoot;
        m_at = m_shipAt + m_shipAxes[2] * (double(type().length) * 0.5 + 16.0) + m_shipAxes[0] * 11.0;
        m_headAhead = -m_shipAxes[2];
        m_yaw = 0.35f;
        m_pitch = 0;
        anchor(true);
        nearPlanet();
        stand(fromCentre(m_at));
        redline::log::info("farwake: on " + p.name + ", " + biomeName(Biome(p.biome)));
    } else if (c == "throttle")
        in >> m_throttle;
    else if (c == "target") {
        std::getline(in >> std::ws, m_targetName);
        if (m_targetName == "station")
            m_targetName = m_system.stationName;
        if (m_targetName.rfind("planet ", 0) == 0)
            m_targetName = m_system.planets[size_t(std::atoi(m_targetName.c_str() + 7)) % m_system.planets.size()].name;
        m_auto = true;
    } else if (c == "dock")
        dock();
    else if (c == "panel") {
        int p = 0;
        in >> p >> m_page;
        m_panel = Panel(p);
    } else if (c == "hit") {
        float d = 30;
        in >> d;
        m_ship.shield = 0;
        shipHit(d, m_shipAt + m_shipAxes[0] * 30.0);
    } else if (c == "break") {
        const Interior& s = type().inside;
        m_ship.fires.push_back(glm::vec4(s.walk(s.entry, vec3(0.6f, 0, -1.4f)), 1.0f));
        m_ship.breaches.push_back(glm::vec4(s.walk(s.entry, vec3(-0.5f, 0, -0.9f)), 1.0f));
    } else if (c == "blast") {
        float x = 0, y = 0, z = -8, kg = 2;
        in >> x >> y >> z >> kg;
        const glm::mat3 cam = glm::transpose(glm::mat3(m_camera.view));
        blast(m_eye + m_frame.dirToWorld(cam * vec3(x, y, z)), kg, false);
    } else if (c == "charge") { // on the nearest building's wall: local place, kg
        float x = 0, y = 0, z = 0, kg = 2;
        in >> x >> y >> z >> kg;
        Building* best = nullptr;
        for (auto& b : m_solids->buildings())
            if (!best || glm::distance(b->at, fromCentre(m_at)) < glm::distance(best->at, fromCentre(m_at)))
                best = b.get();
        if (best)
            blast(world().center + best->toPlanet({x, y, z}), kg, false);
    } else if (c == "place") { // piece, x, y, z, turns: in the nearest base, or a new one here
        int p = 0, t = 0;
        dvec3 at(0);
        in >> p >> at.x >> at.y >> at.z >> t;
        BaseRecord* b = baseNear(fromCentre(m_at), 200);
        const PieceInfo& info = pieceInfo(Piece(p));
        for (const auto& [i, n] : info.cost)
            if (n > 0)
                give(i, n, true);
        place(b, Piece(p), b ? b->at + b->axes * at : fromCentre(m_at) + glm::normalize(m_headAhead) * 14.0, t);
    } else if (c == "storm")
        in >> m_sky.stormAmount;
    else if (c == "quake")
        m_quake = 8;
    else if (c == "shower")
        m_shower = 30;
    else if (c == "raid")
        m_raidIn = 0;
    else if (c == "pirates")
        m_craftIn = 0, m_system.piracy = 5;
    else if (c == "hour") { // 0: the star overhead, 0.5: midnight
        double h = 0, best = -2, t0 = m_time;
        in >> h;
        for (double t = 0; t < kDaySeconds; t += 5)
            if (const double d = glm::dot(m_system.toStar(m_time + t), up); d > best) {
                best = d;
                t0 = m_time + t;
            }
        m_time = t0 + h * kDaySeconds;
    } else if (c == "jump") {
        float within = 25;
        in >> within;
        for (const StarPin& p : starsNear(m_system.at, within))
            if (!(p.at == m_system.at)) {
                give(Item::JumpCell, 1, true);
                jump(p.at, 0);
                break;
            }
    } else if (c == "veil" || c == "gulf") {
        give(c == "veil" ? Item::VeilKey : Item::GulfCore, 1, true);
        if (c == "veil") {
            int planet = 0;
            jump(startingSystem(nextUniverse(m_system.at.universe, 0), &planet), 2);
        } else {
            SystemAddress s = m_system.at;
            s.galaxy = nextGalaxy(s.universe, s.galaxy, 0);
            while (starsNear(s, 14).empty())
                ++s.x;
            jump(starsNear(s, 14).front().at, 1);
        }
    } else if (c == "outside")
        m_outside = true;
    else if (c == "torch")
        m_torch = true;
    else if (c == "tool") {
        int t = 0;
        in >> t;
        t = std::clamp(t, 0, int(Tool::Count) - 1);
        m_tool = Tool(t);
        m_owned[t] = true;
    } else if (c == "piece") {
        int p = 0;
        in >> p;
        p = std::clamp(p, 0, int(m_pieceMeshes.size()) - 1);
        m_piece = Piece(p);
        m_buildMode = true;
    } else if (c == "well")
        m_health = m_shield = m_guard = 100;
    else if (c == "save")
        saveNow();
    else if (c == "key" || c == "hold" || c == "release") {
        int k = 0;
        in >> k;
        if (c == "key")
            m_window.pressed.insert(k);
        else if (c == "hold")
            m_window.down.insert(k), m_window.pressed.insert(k);
        else
            m_window.down.erase(k);
    } else if (c == "click") {
        in >> m_window.cursor.x >> m_window.cursor.y;
        m_window.pressed.insert(redline::input::mouse(redline::MouseButton::Left));
    } else if (c == "mouse")
        in >> m_window.mouse.x >> m_window.mouse.y;
    else if (c == "say") { // where everything stands, for checks
        int standing = 0, chunks = 0;
        if (m_solids)
            for (auto& b : m_solids->buildings())
                if (b->structure && glm::distance(b->at, fromCentre(m_at)) < 100) {
                    chunks += int(b->structure->chunks().size());
                    for (const auto& k : b->structure->chunks())
                        standing += k.attached;
                }
        char t[640];
        const dvec3 me = m_mode == Mode::OnFoot ? m_at : m_shipAt;
        std::snprintf(t, sizeof t, "farwake: mode %d landing %d planet %d over ground %.2f m, speed %.1f, ship %.1f m/s, health %.0f, hull %.0f, fuel %.1f, credits %lld, pack %d, chunks %d/%d, sites %zu, people %zu, beasts %zu, crafts %zu, records %zu, system %s, frame %.1f ms",
                      int(m_mode), int(m_landing), m_near, m_near >= 0 ? glm::length(fromCentre(me)) - world().radius - double(m_globes[size_t(m_near)]->heightAt(me)) : 0.0, double(glm::length(m_velocity)), glm::length(m_shipVelocity),
                      double(m_health), double(m_ship.hull), double(m_ship.fuel), (long long)m_credits, held(m_bag), standing, chunks, m_sites.size(), m_people.size(), m_fauna ? m_fauna->animals().size() : 0, m_crafts.size(), m_records.size(), m_system.name.c_str(), double(m_frameMs));
        redline::log::info(t);
        std::string s = "farwake: " + std::to_string(m_instances.size()) + " instances. ms:";
        for (const auto& [name, ms] : m_spent) {
            std::snprintf(t, sizeof t, "  %s %.2f", name.c_str(), double(ms));
            s += t;
        }
        redline::log::info(s);
    } else
        return false;
    return true;
}

} // namespace farwake
