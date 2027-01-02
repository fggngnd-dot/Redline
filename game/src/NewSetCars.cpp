#include "NewSetCars.h"

#include <cstring>
#include <utility>

#include "OneOffCars.h"

#include <redline/Textures.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace sandbox {

namespace {

glm::vec3 read3(std::istringstream& in)
{
    glm::vec3 v{0.0f};
    in >> v.x >> v.y >> v.z;
    return v;
}

PieceDriver driverOf(const std::string& word, int& which, std::vector<std::string>& work)
{
    which = 0;
    // The heavy trucks' drivers (heavy.py).
    if (word == "steerslide")
        return PieceDriver::SteerSlide;
    if (word == "spin:engine" || word == "spin:drive" || word == "spin:wheel") {
        which = word == "spin:drive" ? 1 : word == "spin:wheel" ? 2 : 0;
        return PieceDriver::Spin;
    }
    if (word.rfind("beam:", 0) == 0) {
        which = std::atoi(word.c_str() + 5) >= 2 ? 2 : 0;
        return PieceDriver::Beam;
    }
    if (word == "level")
        return PieceDriver::Level;
    if (word == "strap")
        return PieceDriver::Strap;
    if (word == "dangle")
        return PieceDriver::Dangle;
    if (word == "tread")
        return PieceDriver::Tread;
    if (word == "crank")
        return PieceDriver::Crank;
    if (word.rfind("aim:", 0) == 0)
        return PieceDriver::Aim; // (its partner is looked up by name once every piece is read)
    if (word.rfind("work:", 0) == 0) {
        const std::string name = word.substr(5);
        const auto it = std::find(work.begin(), work.end(), name);
        which = int(it - work.begin());
        if (it == work.end())
            work.push_back(name);
        return PieceDriver::Work;
    }
    if (word.rfind("door", 0) == 0 && word.size() == 5) {
        which = word[4] - '0';
        return PieceDriver::Door;
    }
    if (word.rfind("window", 0) == 0 && word.size() == 7) {
        which = word[6] - '0';
        return PieceDriver::Window;
    }
    if (word == "hood")
        return PieceDriver::Hood;
    if (word == "popup")
        return PieceDriver::PopUp;
    if (word == "trunk")
        return PieceDriver::Trunk;
    if (word == "steer")
        return PieceDriver::Steer;
    if (word == "needle:speed" || word == "needle:tach") {
        which = word == "needle:tach" ? 1 : 0;
        return PieceDriver::Needle;
    }
    if (word == "pedal:throttle" || word == "pedal:brake") {
        which = word == "pedal:brake" ? 1 : 0;
        return PieceDriver::Pedal;
    }
    if (word == "gear")
        return PieceDriver::Gear;
    if (word == "flap")
        return PieceDriver::Flap;
    if (word == "spoiler")
        return PieceDriver::Spoiler;
    if (word == "wiper")
        return PieceDriver::Wiper;
    if (word == "wiper:hinge")
        return PieceDriver::WiperHinge;
    if (word == "wiper:clip")
        return PieceDriver::WiperClip;
    if (word.rfind("wheel:arm", 0) == 0)
        return PieceDriver::Arm;
    if (word.rfind("wheel:axle", 0) == 0) {
        which = word.find("front") != std::string::npos ? 0 : 2;
        return PieceDriver::Axle;
    }
    return PieceDriver::Fixed;
}

// A heavy truck or trailer (heavy.py): the rig's coupling, a tandem drawn as two axles, a trailer's load.
void applyHeavy(CarDesign& d, const NewSetSpec& s)
{
    auto point = [&](const char* name, glm::vec3& at) {
        const auto it = s.points.find(name);
        if (it == s.points.end())
            return false;
        at = it->second;
        return true;
    };
    if (s.mass > 0.0f && !s.towed)
        d.physics.mass = s.mass;
    d.tandemSpread = s.tandem;
    glm::vec3 at;
    if (point("fifth_wheel_kingpin", at)) {
        // The tractor: the kingpin's place on the fifth wheel's plate.
        d.fifthWheelZ = at.z;
        d.couplingHeight = at.y;
    }
    if (!s.towed) {
        // A heavy truck's clutch (a twin-plate 15.5 in): firm enough to put a 15 litre's torque into 30 t without
        // sitting on the governor while it slips. (Jolt's clutch strength grows with what it has to move.)
        // (A tractor's: for the 80,000 lb gross it pulls, not the bobtail.)
        const float pulls = s.points.count("fifth_wheel_kingpin") ? 36300.0f : d.physics.mass + s.load;
        d.physics.clutchStrength = std::max(d.physics.clutchStrength, 3.0f * pulls / 1000.0f);
        // Fleet trucks leave the factory governed at 105-115 km/h (a tuned one can lift it in the shop).
        if (d.physics.governedSpeed <= 0.0f)
            d.physics.governedSpeed = 110.0f / 3.6f;
        // A truck with a body full of its own (a dump truck's gravel): carried loaded, its weight high over the
        // tandem; the empty truck's centre of mass is the one it was designed with.
        // (Its load's centre: the heap's piece, or a mixer's drum.)
        auto it = std::find_if(s.parts.begin(), s.parts.end(), [](const PiecePart& p) { return p.name == "load"; });
        if (it == s.parts.end())
            it = std::find_if(s.parts.begin(), s.parts.end(), [](const PiecePart& p) { return p.name == "drum"; });
        if (s.load > 0.0f && it != s.parts.end()) {
            const float empty = d.physics.mass, mass = empty + s.load;
            d.cargoMass = s.load;
            d.emptyComHeight = d.physics.centerOfMassHeight;
            d.emptyComForward = d.physics.centerOfMassForward;
            d.loadComHeight = it->pivot.y - (it->name == "load" ? 0.25f : 0.15f); // (a heap's pivot is its top middle)
            d.loadComForward = it->pivot.z - d.physics.axleCenter;
            d.physics.mass = mass;
            d.physics.centerOfMassHeight = (empty * d.emptyComHeight + s.load * d.loadComHeight) / mass;
            d.physics.centerOfMassForward = (empty * d.emptyComForward + s.load * d.loadComForward) / mass;
            // Where it pours from: a mixer's chute lip; a dump body's floor at its tailgate (the heap's foot).
            // (Loose crushed stone about 1.6 t/m3; wet concrete 2.4.)
            auto piece = [&](const char* n) {
                return std::find_if(s.parts.begin(), s.parts.end(), [&](const PiecePart& p) { return p.name == n; });
            };
            if (point("chute_end", at) && piece("chute_2") != s.parts.end()) {
                d.pourKind = 2;
                d.pourPiece = "chute_2";
                d.pourPoint = at;
                d.pourVolume = s.load / 2400.0f;
            } else if (it->name == "load" && it->parent >= 0) {
                // (The body the heap rides in: a dump body, a chip body.)
                const auto gate = piece("tailgate");
                d.pourKind = 1;
                d.pourPiece = s.parts[size_t(it->parent)].name;
                d.pourPoint = glm::vec3(0.0f, it->stretchCentre.y, gate != s.parts.end() ? gate->pivot.z : -0.5f * s.size.x);
                d.pourVolume = s.load / 1600.0f;
            }
        }
        return;
    }
    // A trailer: its "front" and "rear" physics axles are its tandem's two; the kingpin rides on the tractor.
    if (point("kingpin", at)) {
        d.fifthWheelZ = at.z;
        d.couplingHeight = at.y;
        d.frontOverhang = 0.5f * s.size.x - at.z; // (how far back the kingpin is from the nose: buildTrailerModel)
    }
    d.hitch = s.hitch;
    d.singleAxle = s.singleAxle;
    d.wheelbase = s.frontAxleZ - s.rearAxleZ;
    d.physics.axleCenter = 0.5f * (s.frontAxleZ + s.rearAxleZ);
    // Its load: a van or flatbed full (80,000 lb gross with the tractor), a tanker as part full as its slosh.
    const float load = d.tankFill > 0.0f ? s.load * d.tankFill : s.load;
    d.cargoMass = load;
    d.physics.mass = s.mass + load;
    float loadZ = 0.0f;
    if (point("load_floor", at) || point("slosh_centre", at))
        loadZ = at.z;
    const float emptyZ = 0.5f * (d.fifthWheelZ + d.physics.axleCenter); // a bare trailer's weight sits between its ends
    const float comZ = (s.mass * emptyZ + load * loadZ) / std::max(d.physics.mass, 1.0f);
    d.physics.centerOfMassForward = comZ - d.physics.axleCenter;
    // The tandem's springs carry only its share (the kingpin takes the rest), by levers about the kingpin.
    const float share = std::clamp((d.fifthWheelZ - comZ) / std::max(d.fifthWheelZ - d.physics.axleCenter, 0.5f), 0.2f, 1.0f);
    d.physics.frontWheelLoad = d.physics.rearWheelLoad = d.physics.mass * share * 0.25f;
}

} // namespace

bool readNewSetSpec(const std::string& slug, NewSetSpec& out)
{
    std::ifstream f(vehicleAssetPath(slug + "/" + slug + ".parts"));
    if (!f)
        return false;
    std::vector<std::string> parents, aims;
    std::map<std::string, float> eases;
    std::map<std::string, std::vector<glm::vec3>> paths;
    std::map<std::string, std::vector<glm::vec4>> tracks;
    struct Stretch { std::string control; glm::vec3 centre{0.0f}, dir{0.0f}; std::vector<glm::vec2> table; };
    std::map<std::string, Stretch> stretches;
    // Linkages, ropes and hoses, hooks and track shoes (machine.py), tied to their pieces once all are read.
    struct Reach { std::string mine, other, control; std::vector<glm::vec2> table; };
    std::map<std::string, Reach> reaches;
    struct Grid { std::string control; std::vector<float> x, y, v; };
    std::map<std::string, Grid> grids;
    struct Line { std::string from, to; std::shared_ptr<PieceLine> line; };
    std::map<std::string, Line> lines;
    std::map<std::string, glm::vec3> hangs;
    std::vector<std::string> hangOrder;
    std::map<std::string, std::shared_ptr<TreadLoop>> loops;
    std::map<std::string, std::pair<std::string, float>> treads;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream in(line);
        std::string key;
        in >> key;
        if (key == "size")
            out.size = read3(in);
        else if (key == "wheelbase")
            in >> out.wheelbase;
        else if (key == "axles")
            in >> out.frontAxleZ >> out.rearAxleZ;
        else if (key == "track")
            in >> out.frontTrack >> out.rearTrack;
        else if (key == "tyre")
            in >> out.tyreRadius >> out.tyreWidth >> out.rimRadius;
        else if (key == "tyre_rear")
            in >> out.rearTyreRadius >> out.rearTyreWidth >> out.rearRimRadius;
        else if (key == "lock")
            in >> out.lock;
        else if (key == "travel")
            in >> out.travel;
        else if (key == "droop")
            in >> out.droop;
        else if (key == "mass")
            in >> out.mass;
        else if (key == "drive")
            in >> out.drive;
        else if (key == "heavy")
            out.heavy = true;
        else if (key == "brakes") {
            int f = 1, r = 1;
            in >> f >> r;
            out.frontBrakes = f != 0;
            out.rearBrakes = r != 0;
        }
        else if (key == "rear_steer")
            out.rearSteer = true;
        else if (key == "tracked")
            out.tracked = true;
        else if (key == "wear") {
            int on = 0;
            in >> on;
            out.worn = on != 0;
        }
        else if (key == "wheels_hidden")
            out.wheelsHidden = true;
        else if (key == "top_speed")
            in >> out.topSpeed;
        else if (key == "seat_on")
            in >> out.seatOn;
        else if (key == "tip") {
            std::pair<std::string, glm::vec3> t;
            in >> t.first >> t.second.x >> t.second.y >> t.second.z;
            if (in)
                out.tips.push_back(t);
        } else if (key == "lever_range") {
            int n = -1;
            float lo = -1.0f, hi = 1.0f;
            in >> n >> lo >> hi;
            if (n >= 0 && n < 6) {
                out.leverLow[size_t(n)] = lo;
                out.leverHigh[size_t(n)] = hi;
            }
        } else if (key == "swing_wraps") {
            out.swingWraps = true;
        } else if (key == "lever") {
            int n = -1;
            std::string name;
            in >> n;
            std::getline(in >> std::ws, name);
            if (n >= 0 && n < 6)
                out.leverNames[size_t(n)] = name;
        }
        else if (key == "kneel")
            in >> out.kneel;
        else if (key == "work") {
            // A job control with no piece of its own (a bus's kneel: the game lowers the corner itself).
            std::string name;
            int which = 0;
            in >> name;
            driverOf("work:" + name, which, out.workNames);
        }
        else if (key == "towed")
            out.towed = true;
        else if (key == "hitch")
            in >> out.hitch;
        else if (key == "single_axle")
            out.singleAxle = true;
        else if (key == "load")
            in >> out.load;
        else if (key == "tandem")
            in >> out.tandem;
        else if (key == "paint")
            out.paint = read3(in);
        else if (key == "beacon") {
            std::string colour;
            in >> colour;
            CarModelData::Beacon b;
            b.red = colour == "red";
            b.lo = read3(in);
            b.hi = read3(in);
            out.beacons.push_back(b);
        }
        else if (key == "ease") {
            std::string name;
            float v = 0.0f;
            in >> name >> v;
            eases[name] = v;
        } else if (key == "path") {
            // Two kinds share the key. path NAME  x y z deg  x y z deg ...: rows in equal steps of the piece's
            // control, shut to open (service.py, heavy.py). path NAME  x y z  x y z ...: a sliding door's way
            // points from shut, the first 0 0 0, followed by distance (convert.py; three points, nine numbers).
            // A count that splits into threes but not fours is the second kind.
            std::string name;
            in >> name;
            std::vector<float> v;
            for (float x; in >> x;)
                v.push_back(x);
            if (v.size() % 3 == 0 && v.size() % 4 != 0) {
                std::vector<glm::vec3>& way = paths[name];
                for (size_t k = 0; k + 2 < v.size(); k += 3)
                    way.emplace_back(v[k], v[k + 1], v[k + 2]);
            } else {
                auto& rows = tracks[name];
                for (size_t k = 0; k + 3 < v.size(); k += 4)
                    rows.emplace_back(v[k], v[k + 1], v[k + 2], v[k + 3]);
            }
        } else if (key == "reach") {
            // reach PIECE MINE OTHER CONTROL  x0 L0 x1 L1 ...: PIECE turns so pin MINE stands L(control) from pin
            // OTHER (CONTROL "-": always L0, a link).
            std::string name;
            Reach r;
            in >> name >> r.mine >> r.other >> r.control;
            glm::vec2 t;
            while (in >> t.x >> t.y)
                r.table.push_back(t);
            reaches[name] = std::move(r);
        } else if (key == "grid") {
            // grid PIECE CONTROL2 NX NY  x.. y.. v..: a Work piece's degrees over its own control and CONTROL2's.
            std::string name;
            Grid g;
            size_t nx = 0, ny = 0;
            in >> name >> g.control >> nx >> ny;
            g.x.resize(nx);
            g.y.resize(ny);
            g.v.resize(nx * ny);
            for (float& f : g.x)
                in >> f;
            for (float& f : g.y)
                in >> f;
            for (float& f : g.v)
                in >> f;
            if (in || in.eof())
                grids[name] = std::move(g);
        } else if (key == "line") {
            // line NAME FROM fx fy fz TO tx ty tz LENGTH SEGMENTS [ox oy oz ix iy iz]: a rope (straight) or a hose
            // (its ways out of each fitting given); its segments are pieces NAME_0.. (NAME alone for one).
            std::string name;
            Line l;
            l.line = std::make_shared<PieceLine>();
            in >> name >> l.from;
            l.line->fromAt = read3(in);
            in >> l.to;
            l.line->toAt = read3(in);
            in >> l.line->length >> l.line->segments;
            glm::vec3 o = read3(in), i = read3(in);
            if (in && glm::length(o) > 1e-6f && glm::length(i) > 1e-6f) {
                l.line->fromOut = glm::normalize(o);
                l.line->toOut = glm::normalize(i);
            }
            l.line->segments = std::max(l.line->segments, 1);
            lines[name] = std::move(l);
        } else if (key == "dangle") {
            // dangle PIECE hx hy hz: a hook hanging from its pivot, its weight at h (car frame at rest).
            std::string name;
            in >> name;
            hangs[name] = read3(in);
            hangOrder.push_back(name);
        } else if (key == "loop") {
            // loop NAME METRES_PER_DEGREE  y z  y z ...: a crawler's track, round (height, forward).
            std::string name;
            auto t = std::make_shared<TreadLoop>();
            in >> name >> t->perDegree;
            glm::vec2 q;
            while (in >> q.x >> q.y)
                t->path.push_back(q);
            t->at.assign(1, 0.0f);
            for (size_t k = 0; k < t->path.size(); ++k)
                t->at.push_back(t->at.back() + glm::length(t->path[(k + 1) % t->path.size()] - t->path[k]));
            loops[name] = std::move(t);
        } else if (key == "tread") {
            // tread PIECE LOOP AT: a track shoe, AT metres round its loop at rest.
            std::string name, loop;
            float at = 0.0f;
            in >> name >> loop >> at;
            treads[name] = {loop, at};
        } else if (key == "stretch") {
            // stretch NAME CONTROL cx cy cz dx dy dz  c0 s0 c1 s1 ...: a tarp, a heap of load (from its centre).
            std::string name;
            Stretch st;
            in >> name >> st.control;
            st.centre = read3(in);
            st.dir = read3(in);
            glm::vec2 t;
            while (in >> t.x >> t.y)
                st.table.push_back(t);
            stretches[name] = std::move(st);
        } else if (key == "wheel" || key == "seat" || key == "point") {
            std::string name;
            in >> name;
            (key == "wheel" ? out.wheels : key == "seat" ? out.seats : out.points)[name] = read3(in);
        } else if (key == "piece") {
            PiecePart p;
            std::string parent, driver;
            int corner = -1;
            in >> p.name >> parent >> driver;
            p.pivot = read3(in);
            p.axis = read3(in);
            in >> p.degrees >> p.slide >> corner >> p.reach;
            const float len = std::sqrt(p.axis.x * p.axis.x + p.axis.y * p.axis.y + p.axis.z * p.axis.z);
            p.axis = len > 1e-6f ? p.axis / len : glm::vec3(0.0f, 1.0f, 0.0f);
            p.driver = driverOf(driver, p.which, out.workNames);
            if (p.driver == PieceDriver::Arm)
                p.which = corner;
            glm::vec2 t;
            while (in >> t.x >> t.y)
                p.table.push_back(t);
            out.parts.push_back(std::move(p));
            parents.push_back(parent);
            aims.push_back(driver.rfind("aim:", 0) == 0 ? driver.substr(4) : std::string());
        }
    }
    // Parents by index (a parent is listed before or after its children: look it up by name), and rams' partners.
    for (size_t i = 0; i < out.parts.size(); ++i)
        for (size_t k = 0; k < out.parts.size(); ++k) {
            if (parents[i] != "-" && out.parts[k].name == parents[i])
                out.parts[i].parent = int(k);
            if (!aims[i].empty() && out.parts[k].name == aims[i])
                out.parts[i].which = int(k);
        }
    for (size_t i = 0; i < out.parts.size(); ++i)
        if (out.parts[i].driver == PieceDriver::Aim && (aims[i].empty() || out.parts[i].which == int(i) || out.parts[aims[i].empty() ? i : size_t(out.parts[i].which)].name != aims[i]))
            out.parts[i].driver = PieceDriver::Fixed; // (no partner by that name: it stays put)
    auto partIndex = [&](const std::string& name) {
        for (size_t k = 0; k < out.parts.size(); ++k)
            if (out.parts[k].name == name)
                return int(k);
        return -1;
    };
    for (const auto& [name, r] : reaches) {
        const int i = partIndex(name), mine = partIndex(r.mine), other = partIndex(r.other);
        if (i < 0 || mine < 0 || other < 0)
            continue;
        PiecePart& p = out.parts[size_t(i)];
        p.driver = PieceDriver::Reach;
        p.reachMine = mine;
        p.reachOther = other;
        p.reachTable = r.table;
        p.reachControl = -1;
        if (r.control != "-") {
            int which = 0;
            driverOf("work:" + r.control, which, out.workNames);
            p.reachControl = which;
        }
    }
    for (const auto& [name, g] : grids)
        if (const int i = partIndex(name); i >= 0 && out.parts[size_t(i)].driver == PieceDriver::Work) {
            int which = 0;
            driverOf("work:" + g.control, which, out.workNames);
            out.parts[size_t(i)].gridControl = which;
            out.parts[size_t(i)].gridX = g.x;
            out.parts[size_t(i)].gridY = g.y;
            out.parts[size_t(i)].gridV = g.v;
        }
    for (auto& [name, l] : lines) {
        l.line->from = l.from == "-" ? -1 : partIndex(l.from);
        l.line->to = l.to == "-" ? -1 : partIndex(l.to);
        const std::shared_ptr<const PieceLine> shared = l.line;
        for (int k = 0; k < l.line->segments; ++k) {
            const int i = partIndex(l.line->segments == 1 ? name : name + "_" + std::to_string(k));
            if (i < 0)
                continue;
            out.parts[size_t(i)].driver = PieceDriver::Strap;
            out.parts[size_t(i)].line = shared;
            out.parts[size_t(i)].lineSeg = k;
        }
    }
    for (size_t k = 0; k < hangOrder.size(); ++k)
        if (const int i = partIndex(hangOrder[k]); i >= 0) {
            out.parts[size_t(i)].driver = PieceDriver::Dangle;
            out.parts[size_t(i)].hang = hangs[hangOrder[k]];
            out.parts[size_t(i)].which = int(k);
        }
    out.dangles = int(hangOrder.size());
    for (const auto& [name, t] : treads)
        if (const int i = partIndex(name); i >= 0)
            if (const auto it = loops.find(t.first); it != loops.end() && it->second->path.size() >= 2) {
                out.parts[size_t(i)].driver = PieceDriver::Tread;
                out.parts[size_t(i)].tread = it->second;
                out.parts[size_t(i)].treadAt = t.second;
            }
    for (PiecePart& p : out.parts)
        if (const auto it = eases.find(p.name); it != eases.end())
            p.ease = it->second;
    for (PiecePart& p : out.parts) {
        if (const auto it = paths.find(p.name); it != paths.end() && it->second.size() >= 2)
            p.path = it->second;
        if (const auto it = tracks.find(p.name); it != tracks.end())
            p.track = it->second;
    }
    for (PiecePart& p : out.parts)
        if (const auto it = stretches.find(p.name); it != stretches.end()) {
            int which = 0;
            driverOf("work:" + it->second.control, which, out.workNames);
            p.stretchControl = which;
            const float len = glm::length(it->second.dir);
            p.stretchDir = len > 1e-6f ? it->second.dir / len : glm::vec3(0.0f, 1.0f, 0.0f);
            p.stretch = it->second.table;
            p.stretchCentre = it->second.centre;
        }
    // A mixer's load has no piece of its own to follow it (the drum hides it), but it empties all the same.
    if (std::any_of(out.parts.begin(), out.parts.end(), [](const PiecePart& p) { return p.name == "drum"; })) {
        int which = 0;
        driverOf("work:fill", which, out.workNames);
    }
    return out.size.x > 0.0f && !out.parts.empty();
}

void addSupercars(std::vector<CarDesign>& list)
{
    struct Entry {
        const char* make;
        const char* model;
        const char* slug;
        int year;
        EngineSound sound;
        int cylinders;
        redline::physics::DriveLayout drive;
        bool upDoors; // doors that swing up (dihedral, butterfly, scissor), not out
        std::vector<glm::vec3> paints;
    };
    // The handed-over colour goes first (applyNewSetCar); then the colours each make is known for (the handoff's
    // families: Sovrano two-tones and deep reds, Lancet's plain bare-carbon greys and racing colours, Halcyon's
    // silver-blue house colour).
    static const Entry entries[] = {
        {"Sovrano", "W16", "sovrano-w16", 2006, EngineSound::V8, 16, redline::physics::DriveLayout::AllWheel, false,
         {{0.06f, 0.07f, 0.09f}, {0.52f, 0.05f, 0.06f}, {0.70f, 0.72f, 0.74f}, {0.06f, 0.14f, 0.34f}, {0.93f, 0.93f, 0.91f}}},
        {"Lancet", "R", "lancet-r", 2019, EngineSound::V8, 8, redline::physics::DriveLayout::RearWheel, true,
         {{0.93f, 0.48f, 0.04f}, {0.11f, 0.12f, 0.13f}, {0.93f, 0.93f, 0.91f}, {0.05f, 0.22f, 0.55f}, {0.62f, 0.03f, 0.04f}}},
        {"Halcyon", "Seraph", "halcyon-seraph", 2022, EngineSound::V8, 12, redline::physics::DriveLayout::RearWheel, true,
         {{0.05f, 0.25f, 0.20f}, {0.10f, 0.10f, 0.11f}, {0.93f, 0.93f, 0.91f}, {0.68f, 0.70f, 0.72f}, {0.55f, 0.06f, 0.05f}}},
        // Group 1 of the other 21 (12-23). Valdoro: loud wedge colours; Redfield: racing blue and white stripes'
        // whites, liquid silver; Falke: silvers and racing white; Vargr: white, carbon, orange; Serafino: reds, yellow.
        {"Valdoro", "Umbra V12", "valdoro-umbra-v12", 2024, EngineSound::V8, 12, redline::physics::DriveLayout::AllWheel, true,
         {{0.38f, 0.62f, 0.06f}, {0.08f, 0.08f, 0.09f}, {0.93f, 0.93f, 0.91f}, {0.05f, 0.18f, 0.48f}, {0.70f, 0.72f, 0.74f}}},
        {"Redfield", "Stormhawk GTX", "redfield-stormhawk-gtx", 2017, EngineSound::V6, 6, redline::physics::DriveLayout::RearWheel, true,
         {{0.05f, 0.16f, 0.45f}, {0.93f, 0.93f, 0.91f}, {0.55f, 0.04f, 0.04f}, {0.09f, 0.09f, 0.10f}, {0.93f, 0.48f, 0.04f}}},
        {"Falke", "H8 Spyder", "falke-h8-spyder", 2014, EngineSound::V8, 8, redline::physics::DriveLayout::AllWheel, false,
         {{0.70f, 0.72f, 0.74f}, {0.93f, 0.93f, 0.91f}, {0.08f, 0.08f, 0.09f}, {0.48f, 0.05f, 0.06f}, {0.20f, 0.30f, 0.42f}}},
        {"Vargr", "V8", "vargr-v8", 2021, EngineSound::V8, 8, redline::physics::DriveLayout::RearWheel, true,
         {{0.10f, 0.10f, 0.11f}, {0.93f, 0.48f, 0.04f}, {0.05f, 0.22f, 0.55f}, {0.55f, 0.05f, 0.05f}, {0.70f, 0.72f, 0.74f}}},
        {"Serafino", "Lama", "serafino-lama", 2022, EngineSound::V8, 12, redline::physics::DriveLayout::RearWheel, true,
         {{0.93f, 0.75f, 0.05f}, {0.08f, 0.08f, 0.09f}, {0.93f, 0.93f, 0.91f}, {0.06f, 0.14f, 0.34f}, {0.70f, 0.72f, 0.74f}}},
        // Group 2. Voltra (new make, electric): deep metallic blues, white, bare-carbon grey.
        {"Redfield", "Stormhawk 05", "redfield-stormhawk-05", 2005, EngineSound::V8, 8, redline::physics::DriveLayout::RearWheel, false,
         {{0.05f, 0.16f, 0.45f}, {0.55f, 0.04f, 0.04f}, {0.93f, 0.93f, 0.91f}, {0.93f, 0.62f, 0.05f}, {0.09f, 0.09f, 0.10f}}},
        {"Valdoro", "Kestrel Terra", "valdoro-kestrel-terra", 2023, EngineSound::V8, 10, redline::physics::DriveLayout::AllWheel, false,
         {{0.38f, 0.62f, 0.06f}, {0.93f, 0.48f, 0.04f}, {0.36f, 0.40f, 0.30f}, {0.93f, 0.93f, 0.91f}, {0.08f, 0.08f, 0.09f}}},
        {"Serafino", "Aperta", "serafino-aperta", 2021, EngineSound::V8, 8, redline::physics::DriveLayout::RearWheel, true,
         {{0.62f, 0.03f, 0.04f}, {0.93f, 0.48f, 0.04f}, {0.08f, 0.08f, 0.09f}, {0.93f, 0.93f, 0.91f}, {0.70f, 0.72f, 0.74f}}},
        {"Voltra", "E-Two", "voltra-e-two", 2027, EngineSound::Electric, 0, redline::physics::DriveLayout::AllWheel, true,
         {{0.04f, 0.12f, 0.36f}, {0.93f, 0.93f, 0.91f}, {0.22f, 0.23f, 0.25f}, {0.05f, 0.40f, 0.42f}, {0.08f, 0.08f, 0.09f}}},
        {"Falke", "One", "falke-one", 2023, EngineSound::V6, 6, redline::physics::DriveLayout::AllWheel, true,
         {{0.70f, 0.72f, 0.74f}, {0.93f, 0.93f, 0.91f}, {0.08f, 0.08f, 0.09f}, {0.20f, 0.30f, 0.42f}, {0.48f, 0.05f, 0.06f}}},
        // Group 3. Minato (new make): championship white, red, silver, black.
        {"Halcyon", "Grace", "halcyon-grace", 1992, EngineSound::V6, 6, redline::physics::DriveLayout::RearWheel, false,
         {{0.68f, 0.70f, 0.72f}, {0.05f, 0.25f, 0.20f}, {0.20f, 0.24f, 0.32f}, {0.10f, 0.10f, 0.11f}, {0.55f, 0.06f, 0.05f}}},
        {"Halcyon", "Turbine", "halcyon-turbine", 2011, EngineSound::Electric, 0, redline::physics::DriveLayout::AllWheel, true,
         {{0.68f, 0.70f, 0.72f}, {0.93f, 0.48f, 0.04f}, {0.10f, 0.10f, 0.11f}, {0.05f, 0.25f, 0.20f}, {0.93f, 0.93f, 0.91f}}},
        {"Vargr", "Longtail", "vargr-longtail", 2023, EngineSound::V8, 8, redline::physics::DriveLayout::RearWheel, true,
         {{0.93f, 0.93f, 0.91f}, {0.10f, 0.10f, 0.11f}, {0.70f, 0.72f, 0.74f}, {0.05f, 0.22f, 0.55f}, {0.93f, 0.48f, 0.04f}}},
        {"Lancet", "LT", "lancet-lt", 1997, EngineSound::V8, 12, redline::physics::DriveLayout::RearWheel, true,
         {{0.93f, 0.48f, 0.04f}, {0.11f, 0.12f, 0.13f}, {0.93f, 0.93f, 0.91f}, {0.05f, 0.22f, 0.55f}, {0.62f, 0.03f, 0.04f}}},
        {"Minato", "Hayate N6", "minato-hayate-n6", 1991, EngineSound::V6, 6, redline::physics::DriveLayout::RearWheel, false,
         {{0.93f, 0.93f, 0.91f}, {0.62f, 0.03f, 0.04f}, {0.70f, 0.72f, 0.74f}, {0.08f, 0.08f, 0.09f}, {0.93f, 0.75f, 0.05f}}},
        // Group 4: the period cars and racers. (No rotary or flat-twelve engine sound yet: the nearest the game has.)
        {"Sovrano", "Type A", "sovrano-type-a", 1937, EngineSound::Inline6, 8, redline::physics::DriveLayout::RearWheel, false,
         {{0.06f, 0.14f, 0.34f}, {0.06f, 0.07f, 0.09f}, {0.52f, 0.05f, 0.06f}, {0.70f, 0.72f, 0.74f}, {0.93f, 0.93f, 0.91f}}},
        {"Falke", "K12", "falke-k12", 1970, EngineSound::Flat6, 12, redline::physics::DriveLayout::RearWheel, false,
         {{0.93f, 0.93f, 0.91f}, {0.93f, 0.48f, 0.04f}, {0.20f, 0.30f, 0.42f}, {0.48f, 0.05f, 0.06f}, {0.70f, 0.72f, 0.74f}}},
        {"Falke", "C86", "falke-c86", 1986, EngineSound::Flat6, 6, redline::physics::DriveLayout::RearWheel, false,
         {{0.93f, 0.93f, 0.91f}, {0.08f, 0.08f, 0.09f}, {0.70f, 0.72f, 0.74f}, {0.05f, 0.18f, 0.48f}, {0.48f, 0.05f, 0.06f}}},
        {"Minato", "Hayate R4", "minato-hayate-r4", 1992, EngineSound::Inline4, 4, redline::physics::DriveLayout::RearWheel, false,
         {{0.05f, 0.40f, 0.42f}, {0.93f, 0.48f, 0.04f}, {0.93f, 0.93f, 0.91f}, {0.08f, 0.08f, 0.09f}, {0.62f, 0.03f, 0.04f}}},
        {"Lancet", "S1", "lancet-s1", 1977, EngineSound::Inline4, 4, redline::physics::DriveLayout::RearWheel, false,
         {{0.93f, 0.93f, 0.91f}, {0.05f, 0.22f, 0.55f}, {0.93f, 0.75f, 0.05f}, {0.11f, 0.12f, 0.13f}, {0.62f, 0.03f, 0.04f}}},
        {"Serafino", "67 P", "serafino-67-p", 2020, EngineSound::V8, 8, redline::physics::DriveLayout::RearWheel, false,
         {{0.62f, 0.03f, 0.04f}, {0.70f, 0.72f, 0.74f}, {0.06f, 0.14f, 0.34f}, {0.93f, 0.93f, 0.91f}, {0.08f, 0.08f, 0.09f}}},
    };
    for (const Entry& e : entries) {
        CarDesign d;
        d.make = e.make;
        d.model = e.model;
        d.slug = e.slug;
        d.year = e.year;
        d.style = BodyStyle::Coupe;
        d.twoDoors = true;
        d.hasRearSeat = false;
        d.scissorDoors = e.upDoors;
        d.exotic = true;
        d.vehicleClass = VehicleClass::Supercar;
        // No glass at all: the Aperta (an air curtain where the windscreen would be) and the open Hayate R4.
        d.openCockpit = std::strcmp(e.slug, "serafino-aperta") == 0 || std::strcmp(e.slug, "minato-hayate-r4") == 0;
        d.sound = e.sound;
        d.cylinders = e.cylinders;
        d.physics.drive = e.drive;
        d.paints = e.paints;
        d.metallicShare = 0.8f;
        d.redCalipers = true;
        // Without its pack (a clone with no access to Redline-Vehicles: cmake/VehiclePacks.cmake) it stays in the
        // list, so every number after it holds, but nothing spawns, sells or shows it.
        if (!applyNewSetCar(d))
            d.hidden = true;
        list.push_back(d);
    }
}

void addCityServiceVehicles(std::vector<CarDesign>& list)
{
    // This set's numbers are 170-199 (the other vehicle sets have the blocks below it): numbers up to 170 that
    // nothing has taken yet are held by hidden placeholders, which their sets replace in place when they land,
    // and a vehicle whose packs are missing keeps its number the same way, so a save or mission never sees a
    // number move.
    constexpr size_t kFirst = 170;
    auto placeholder = [&]() {
        CarDesign d = list.front();
        d.model = "Reserved";
        d.slug = "reserved";
        d.livery = Livery::None;
        d.hidden = true;
        d.commercial = false;
        d.transitBus = false;
        d.piecePack = d.heavyPack = d.exotic = false;
        d.madeFrom = 0;
        d.share = 0.0f;
        return d;
    };
    while (list.size() < kFirst)
        list.push_back(placeholder());
    auto add = [&](CarDesign& d) {
        // Its list in the dev menu (copied from an old truck, it carries that one's: set it again).
        static const std::pair<const char*, VehicleClass> classes[] = {
            {"garrity-3500-parcel", VehicleClass::Van},           {"garland-haulmate-work-van", VehicleClass::Van},
            {"garland-haulmate-passenger", VehicleClass::Van},    {"garrity-3500-prisoner-transport", VehicleClass::Emergency},
            {"garland-g-650-mover-26", VehicleClass::Work},       {"kazehara-hikari-16", VehicleClass::Work},
            {"prairie-coach-metroline-40", VehicleClass::Transit}, {"hollis-sidewinder-28", VehicleClass::CityService},
            {"hollis-overhand-28", VehicleClass::CityService},    {"halberd-skyline-107", VehicleClass::Emergency},
        };
        for (const auto& [slug, cls] : classes)
            if (d.slug == slug)
                d.vehicleClass = cls;
        if (applyNewSetCar(d))
            list.push_back(d);
        else
            list.push_back(placeholder());
    };
    // The old trucks each one starts from (their brakes, gearing and springs), by livery.
    auto base = [&](Livery l) {
        for (const CarDesign& d : list)
            if (d.livery == l)
                return d;
        return CarDesign{};
    };
    const CarDesign van = base(Livery::Ambulance), truck = base(Livery::Garbage);
    struct Entry {
        const char* make;
        const char* model;
        const char* slug;
        int year;
        bool big;          // a medium or heavy truck (the packer's running gear), not a van's
        float torque;      // Nm at the crank
        float redline;     // rpm
        std::vector<float> gears;
        float finalDrive;
        float frontal;     // m2
        bool commercial;   // seen in everyday traffic now and then
        std::vector<glm::vec3> paints; // after the colour it was handed over in
    };
    static const glm::vec3 white{0.93f, 0.93f, 0.91f}, silver{0.70f, 0.72f, 0.74f}, grey{0.36f, 0.38f, 0.40f}, navy{0.07f, 0.12f, 0.24f};
    // Group 1 (12-23): the vans and box trucks people pass every day.
    static const Entry entries[] = {
        // A 3.0 l V6 turbo diesel van (the Garrity 3500's 188 hp, 440 Nm), seven-speed automatic.
        {"Garrity", "3500 Parcel", "garrity-3500-parcel", 2020, false, 440.0f, 4600.0f, {4.38f, 2.86f, 1.92f, 1.37f, 1.0f, 0.82f, 0.73f}, 3.92f, 6.4f, true, {white}},
        // The Haulmate (Garland's full-size van): 3.5 l V6, 10-speed automatic.
        {"Garland", "Haulmate Work Van", "garland-haulmate-work-van", 2021, false, 542.0f, 6000.0f, {4.70f, 2.99f, 2.15f, 1.77f, 1.52f, 1.28f, 1.0f, 0.85f, 0.69f, 0.64f}, 3.73f, 6.6f, true, {white, silver}},
        {"Garland", "Haulmate Passenger", "garland-haulmate-passenger", 2021, false, 542.0f, 6000.0f, {4.70f, 2.99f, 2.15f, 1.77f, 1.52f, 1.28f, 1.0f, 0.85f, 0.69f, 0.64f}, 3.73f, 6.0f, true, {white, silver, navy}},
        {"Garrity", "3500 Prisoner Transport", "garrity-3500-prisoner-transport", 2020, false, 440.0f, 4600.0f, {4.38f, 2.86f, 1.92f, 1.37f, 1.0f, 0.82f, 0.73f}, 3.92f, 6.4f, false, {}},
        // The Garland G-650 (a 6.7 l V8 turbo diesel, 1,000 Nm, six-speed Allison) under a 26 ft box.
        {"Garland", "G-650 Mover 26", "garland-g-650-mover-26", 2022, true, 1000.0f, 3200.0f, {3.10f, 1.81f, 1.41f, 1.0f, 0.71f, 0.61f}, 5.38f, 9.0f, true, {}},
        // A cab-over 16 ft box truck: a 5.2 l four-cylinder diesel, 568 Nm, six-speed automatic.
        {"Kazehara", "Hikari 16 Box Truck", "kazehara-hikari-16", 2021, true, 568.0f, 3200.0f, {3.49f, 1.86f, 1.41f, 1.0f, 0.75f, 0.65f}, 5.13f, 7.5f, true, {white, silver}},
    };
    for (const Entry& e : entries) {
        CarDesign d = e.big ? truck : van;
        d.make = e.make;
        d.model = e.model;
        d.slug = e.slug;
        d.year = e.year;
        d.livery = Livery::None;
        d.commercial = e.commercial;
        d.paints = e.paints;
        d.metallicShare = 0.1f;
        d.sound = EngineSound::Diesel;
        d.cylinders = e.big && e.torque > 800.0f ? 8 : 6;
        d.physics.drive = redline::physics::DriveLayout::RearWheel;
        d.physics.engineTorque = e.torque;
        d.physics.redlineRpm = e.redline;
        d.physics.shiftUpRpm = e.redline * 0.88f;
        d.physics.gearRatios = e.gears;
        d.physics.finalDrive = e.finalDrive;
        d.physics.frontalArea = e.frontal;
        // A van tops out by its gearing and drag (about 145 km/h); a box truck is governed like the fleet's.
        if (!e.big)
            d.physics.governedSpeed = 145.0f / 3.6f;
        add(d);
    }
    // Group 2: the city's transit buses (city/CityBuses.cpp runs them).
    static const Entry buses[] = {
        // A 40 ft low-floor transit bus: an 8.9 l six-cylinder diesel (about 280 hp, 1,220 Nm) and a six-speed
        // Allison, governed at 65 mph.
        {"Prairie Coach", "Metroline 40", "prairie-coach-metroline-40", 2022, true, 1220.0f, 2200.0f, {3.51f, 1.91f, 1.43f, 1.0f, 0.75f, 0.64f}, 5.67f, 8.4f, false, {}},
    };
    const CarDesign coach = base(Livery::SchoolBus);
    for (const Entry& e : buses) {
        CarDesign d = coach;
        d.make = e.make;
        d.model = e.model;
        d.slug = e.slug;
        d.year = e.year;
        d.livery = Livery::None;
        d.transitBus = true;
        d.paints = e.paints;
        d.sound = EngineSound::Diesel;
        d.cylinders = 6;
        d.physics.drive = redline::physics::DriveLayout::RearWheel;
        d.physics.engineTorque = e.torque;
        d.physics.redlineRpm = e.redline;
        d.physics.shiftUpRpm = e.redline * 0.9f;
        d.physics.gearRatios = e.gears;
        d.physics.finalDrive = e.finalDrive;
        d.physics.frontalArea = e.frontal;
        d.physics.governedSpeed = 105.0f / 3.6f;
        add(d);
    }
    // Group 2: the private haulers' refuse trucks (seen on their rounds in everyday traffic) and the fire
    // department's aerial (EmergencyServices sends it to building fires with the engines).
    struct Truck {
        Entry e;
        Livery livery;  // the old truck it starts from (and keeps, for the aerial: the fire department's)
        int cylinders;
        float governed; // km/h
    };
    static const Truck trucks[] = {
        // An automated side loader on a 28 yd body: a 8.9 l six (380 hp, 1,695 Nm: a 17 t loader needs it to hold 100
        // km/h; the 350 hp rating topped out at 98), a six-speed refuse Allison.
        {{"Hollis", "Sidewinder 28", "hollis-sidewinder-28", 2023, true, 1695.0f, 2200.0f, {3.49f, 1.86f, 1.41f, 1.0f, 0.75f, 0.65f}, 6.14f, 8.6f, true, {white, grey}},
         Livery::Garbage, 6, 105.0f},
        // A front loader for the dumpsters behind shops and flats: a 11.9 l six (450 hp, 2,030 Nm).
        {{"Hollis", "Overhand 28", "hollis-overhand-28", 2023, true, 2030.0f, 2100.0f, {4.70f, 2.21f, 1.53f, 1.0f, 0.76f, 0.67f}, 5.57f, 8.8f, true, {white, grey}},
         Livery::Garbage, 6, 105.0f},
        // A 107 ft rear-mount aerial on a custom cab: a 11.9 l six (500 hp, 2,300 Nm), a six-speed Allison.
        {{"Halberd", "Skyline 107", "halberd-skyline-107", 2022, true, 2300.0f, 2100.0f, {3.51f, 1.91f, 1.43f, 1.0f, 0.75f, 0.64f}, 5.29f, 8.2f, false, {}},
         Livery::FireEngine, 6, 113.0f},
    };
    for (const Truck& t : trucks) {
        const Entry& e = t.e;
        CarDesign d = base(t.livery);
        d.make = e.make;
        d.model = e.model;
        d.slug = e.slug;
        d.year = e.year;
        d.livery = t.livery == Livery::FireEngine ? Livery::FireEngine : Livery::None;
        d.aerialLadder = t.livery == Livery::FireEngine;
        d.commercial = e.commercial;
        if (!e.paints.empty())
            d.paints = e.paints;
        d.sound = EngineSound::Diesel;
        d.cylinders = t.cylinders;
        d.physics.drive = redline::physics::DriveLayout::RearWheel;
        d.physics.engineTorque = e.torque;
        d.physics.redlineRpm = e.redline;
        d.physics.shiftUpRpm = e.redline * 0.9f;
        d.physics.gearRatios = e.gears;
        d.physics.finalDrive = e.finalDrive;
        d.physics.frontalArea = e.frontal;
        d.physics.governedSpeed = t.governed / 3.6f;
        if (d.aerialLadder) {
            // Its cab sits behind a 0.75 m bumper extension (hose and tool wells): the windscreen's foot is
            // 0.93 m back from the nose (the wipers' pivots, 5.35 m on a 6.28 m nose), not the old pumper's 0.32.
            // The crash structure folds the bumper and the cab's nose ahead of it before the cab.
            d.windshieldBase = 0.93f;
            d.roofFront = 1.25f;
        }
        add(d);
    }
}

bool applyNewSetCar(CarDesign& d)
{
    NewSetSpec s;
    if (!readNewSetSpec(d.slug, s) || !redline::fileExists(oneOffPackPath(d.slug, false)))
        return false;
    d.piecePack = true;
    d.physics.axleLoadSprings = true; // springs rated for each axle's share (VehicleSettings::axleLoadSprings)
    if (s.paint.x >= 0.0f) {
        // The colour vvslov handed it over in: a liveried car's (the police car's black) is its only paint; any
        // other car gets it first in its list, with the city's usual colours after it.
        // (A highway tractor's fleets and owner-operators paint it every colour: its blue goes first among them.)
        if (d.livery != Livery::None && d.livery != Livery::SemiTractor)
            d.paints = {s.paint};
        else
            d.paints.insert(d.paints.begin(), s.paint);
    }
    d.length = s.size.x;
    d.width = s.size.y;
    d.roofHeight = s.size.z;
    d.wheelbase = s.wheelbase;
    d.frontOverhang = 0.5f * s.size.x - s.frontAxleZ;
    d.frontTrack = s.frontTrack;
    d.rearTrack = s.rearTrack;
    d.wheelRadius = s.tyreRadius;
    d.tyreWidth = s.tyreWidth;
    d.rimRadius = s.rimRadius;
    if (s.rearTyreRadius > 0.0f && std::abs(s.rearTyreRadius - s.tyreRadius) > 0.003f) {
        d.rearWheelRadius = s.rearTyreRadius;
        d.rearTyreWidth = s.rearTyreWidth;
    }
    d.physics.maxSteerDegrees = s.lock;
    d.physics.rearSteer = s.rearSteer;
    if (s.tracked)
        d.physics.tracked = true;
    d.wheelsHidden = s.tracked || s.wheelsHidden;
    d.seatOn = s.seatOn;
    if (s.topSpeed > 0.0f)
        d.physics.governedSpeed = s.topSpeed / 3.6f;
    if (s.travel > 0.0f) {
        // The files give the bump: how far the wheel rises from rest before it would touch its arch. In the
        // game's suspension (physics/Vehicle.cpp) the bump is the travel less the spring's sag under the car.
        const float hz = std::max(d.physics.frontSpringHz, d.physics.rearSpringHz); // (the stiffer axle: the softer one rises less)
        const float sag = 9.81f / ((6.2831853f * hz) * (6.2831853f * hz));
        d.physics.suspensionTravel = s.travel + sag;
        if (s.droop > 0.0f) // (the wheel hangs the spring's sag below rest, plus the extra: here less)
            d.physics.extraDroop = s.droop - sag;
    }
    const auto drv = s.seats.find("seat_driver");
    if (drv != s.seats.end())
        d.driverHips = drv->second;
    d.hasRearSeat = false;
    for (const auto& [name, at] : s.seats)
        if (name.rfind("seat_rear", 0) == 0) {
            d.hasRearSeat = true;
            d.rearSeatZ = at.z;
        }
    d.tailpipes.clear();
    for (const auto& [name, at] : s.points)
        if (name.rfind("exhaust_tip", 0) == 0)
            d.tailpipes.push_back(at);
    d.heavyPack = s.heavy;
    if (s.heavy)
        applyHeavy(d, s);
    return true;
}

void addCityCars(std::vector<CarDesign>& list)
{
    struct Entry { const char* make; const char* model; const char* slug; const char* base; int year; bool police; };
    static const Entry entries[] = {
        // (Each starts from the everyday car it is built on, for its engine, sound and colours; its own files then
        // give it its size, axles, seats and pieces.)
        {"Checkered", "Metro Cab", "checkered-metro-cab", "toyoyo-calmly", 1978, false},
        {"Hoshida", "Serene Hybrid Cab", "hoshida-serene-hybrid-cab", "toyoyo-calmly", 0, false},
        {"Hoshida", "Haven Access Cab", "hoshida-haven-access-cab", "toyoyo-calmly", 0, false},
        {"Garland", "Trailmaster Pursuit", "garland-trailmaster-pursuit", "fraud-exploiter", 0, true},
        // From the realistic set: a modern limousine, handed over as "Regent Sovereign" and renamed (vvslov's pick
        // 12-23: the 1954 car keeps that name). Built on the modern saloon, not the 1954 car: that one is only in the
        // list with the time car, so the limo came out different in the game and in the checks.
        {"Regent", "Laureate", "regent-laureate", "toyoyo-calmly", 2018, false},
    };
    for (const Entry& e : entries) {
        CarDesign d;
        for (const CarDesign& b : list)
            if (b.slug == e.base)
                d = b;
        d.make = e.make;
        d.model = e.model;
        d.slug = e.slug;
        if (e.year)
            d.year = e.year;
        d.piecePack = false;
        // (A copy keeps its source's class: set it again. Cabs are Transit, the patrol SUV Emergency, the limousine Luxury.)
        d.vehicleClass = e.police ? VehicleClass::Emergency : d.slug == "regent-laureate" ? VehicleClass::Luxury : VehicleClass::Transit;
        if (e.police)
            d.duty = Livery::Police;
        // Read when one is about to appear (CarDesign::lazyLight), except the patrol SUV, which turns up any time.
        d.lazyLight = !e.police;
        if (d.slug == "regent-laureate") { // a V12 (no V12 sound yet: the V8's, with its own cylinder count)
            d.sound = EngineSound::V8;
            d.cylinders = 12;
            d.style = BodyStyle::Sedan;
        }
        // Without its pack (no access to Redline-Vehicles) it stays in the list, so every number after it holds.
        if (!applyNewSetCar(d))
            d.hidden = true;
        list.push_back(d);
    }
}

void addRealisticCars(std::vector<CarDesign>& list)
{
    using redline::physics::DriveLayout;
    struct Entry {
        const char* make;
        const char* model;
        const char* slug;
        int year;
        BodyStyle style;
        EngineSound sound;
        int cylinders;
        DriveLayout drive;
        bool twoDoors, rearSeat, exotic;
    };
    // (Years from the handoff's badges; engines from the class each car was sized from. No V10 or V12 sound yet:
    // the V8's, with its own cylinder count.)
    static const Entry entries[] = {
        {"Ashcombe", "Vesper GT8", "ashcombe-vesper-gt8", 2014, BodyStyle::Coupe, EngineSound::V8, 8, DriveLayout::RearWheel, true, false, true},
        {"Valdoro", "Kestrel V10", "valdoro-kestrel-v10", 2012, BodyStyle::Coupe, EngineSound::V8, 10, DriveLayout::RearWheel, true, false, true},
        {"Falke", "6R", "falke-6r", 2022, BodyStyle::Coupe, EngineSound::Flat6, 6, DriveLayout::RearWheel, true, true, false},
        {"Kazehara", "Kensei", "kazehara-ronin-gtr-6", 1995, BodyStyle::Coupe, EngineSound::Inline6, 6, DriveLayout::RearWheel, true, false, false},
        {"Redfield", "Mustero 68", "redfield-mustero-68", 1968, BodyStyle::Muscle, EngineSound::V8, 8, DriveLayout::RearWheel, true, false, false},
        {"Harlan", "Hexen WB", "harlan-hexen-wb", 2016, BodyStyle::Muscle, EngineSound::V8, 8, DriveLayout::RearWheel, true, false, false},
        {"Montresca", "Volpe HF4", "montresca-volpe-hf4", 1988, BodyStyle::Hatchback, EngineSound::Inline4, 4, DriveLayout::AllWheel, false, true, false},
        {"Hartwin", "Baron S8", "hartwin-baron-s8", 2020, BodyStyle::Sedan, EngineSound::V8, 8, DriveLayout::AllWheel, false, true, false},
        {"Voltra", "E-One", "voltra-e-one", 2022, BodyStyle::Coupe, EngineSound::Electric, 0, DriveLayout::AllWheel, true, false, true},
        {"Serafino", "V12", "serafino-v12", 2014, BodyStyle::Coupe, EngineSound::V8, 12, DriveLayout::RearWheel, true, false, true},
        {"Redfield", "Dustwolf R", "redfield-dustwolf-r", 2020, BodyStyle::Pickup, EngineSound::V6, 6, DriveLayout::AllWheel, false, true, false},
        {"Nordlund", "Kodiak 4x4", "nordlund-kodiak-4x4", 2019, BodyStyle::SUV, EngineSound::V8, 8, DriveLayout::AllWheel, false, true, false},
        {"Valdoro", "Tauron SV", "valdoro-tauron-sv", 2022, BodyStyle::SUV, EngineSound::V8, 8, DriveLayout::AllWheel, false, true, false},
        {"Corliss", "La Reina 64", "corliss-la-reina-64", 1964, BodyStyle::Muscle, EngineSound::V8, 8, DriveLayout::RearWheel, true, true, false},
        {"Redfield", "Coyle 32", "redfield-coyle-32", 1932, BodyStyle::Coupe, EngineSound::V8, 8, DriveLayout::RearWheel, true, false, false},
        {"Kazehara", "Kitsune D-Spec", "kazehara-kitsune-d-spec", 1998, BodyStyle::Coupe, EngineSound::Inline4, 4, DriveLayout::RearWheel, true, false, false},
        {"Minato", "Pixel 660", "minato-pixel-660", 1995, BodyStyle::Coupe, EngineSound::Inline4, 3, DriveLayout::RearWheel, true, false, false},
        {"Minato", "Zephyr R", "minato-zephyr-r", 2015, BodyStyle::Coupe, EngineSound::Inline4, 4, DriveLayout::RearWheel, true, false, false},
        {"Valdoro", "Cuneo 512", "valdoro-cuneo-512", 1985, BodyStyle::Coupe, EngineSound::V8, 12, DriveLayout::RearWheel, true, false, true},
        {"Nordlund", "Boreal RS Estate", "nordlund-boreal-rs-estate", 2020, BodyStyle::Sedan, EngineSound::V8, 8, DriveLayout::AllWheel, false, true, false},
        {"Harlan", "Nomad Boogie", "harlan-nomad-boogie", 1976, BodyStyle::SUV, EngineSound::V8, 8, DriveLayout::RearWheel, true, true, false},
        {"Ashcombe", "Apex GT3-R", "ashcombe-apex-gt3-r", 2016, BodyStyle::Coupe, EngineSound::V8, 8, DriveLayout::RearWheel, true, false, true},
        {"Redfield", "Stormhawk 66", "redfield-stormhawk-66", 1966, BodyStyle::Coupe, EngineSound::V8, 8, DriveLayout::RearWheel, true, false, true},
    };
    for (const Entry& e : entries) {
        CarDesign d;
        d.make = e.make;
        d.model = e.model;
        d.slug = e.slug;
        d.year = e.year;
        d.style = e.style;
        d.twoDoors = e.twoDoors;
        d.hasRearSeat = e.rearSeat;
        d.exotic = e.exotic;
        d.sound = e.sound;
        d.cylinders = e.cylinders;
        d.physics.drive = e.drive;
        // Its class in the dev menu (project files redline/vehicles/vehicle-classes.md). The ones flagged exotic
        // (the lazy supercar packs) sit with the supercars, whatever their age.
        static const std::pair<const char*, VehicleClass> classes[] = {
            {"falke-6r", VehicleClass::Sports}, {"kazehara-ronin-gtr-6", VehicleClass::Sports},
            {"montresca-volpe-hf4", VehicleClass::Sports}, {"kazehara-kitsune-d-spec", VehicleClass::Sports},
            {"minato-zephyr-r", VehicleClass::Sports}, {"redfield-mustero-68", VehicleClass::Muscle},
            {"harlan-hexen-wb", VehicleClass::Muscle}, {"hartwin-baron-s8", VehicleClass::Sedan},
            {"nordlund-boreal-rs-estate", VehicleClass::Sedan}, {"minato-pixel-660", VehicleClass::Compact},
            {"redfield-dustwolf-r", VehicleClass::Pickup}, {"nordlund-kodiak-4x4", VehicleClass::OffRoad},
            {"valdoro-tauron-sv", VehicleClass::OffRoad}, {"corliss-la-reina-64", VehicleClass::Classic},
            {"redfield-coyle-32", VehicleClass::Classic}, {"harlan-nomad-boogie", VehicleClass::Van},
        };
        d.vehicleClass = e.exotic ? VehicleClass::Supercar : VehicleClass::None;
        for (const auto& [slug, c] : classes)
            if (d.slug == slug)
                d.vehicleClass = c;
        // The handed-over colour first (applyNewSetCar), then plain everyday colours.
        d.paints = {{0.93f, 0.93f, 0.91f}, {0.08f, 0.08f, 0.09f}, {0.62f, 0.64f, 0.66f}, {0.05f, 0.16f, 0.40f}, {0.48f, 0.05f, 0.06f}};
        d.metallicShare = 0.6f;
        // The two lightest (720 kg and 1050 kg) take softer crumple zones (CarDesign::crumple; handling.py matches).
        if (d.slug == "minato-pixel-660")
            d.crumple = 0.8f;
        else if (d.slug == "redfield-coyle-32")
            d.crumple = 0.65f;
        d.lazyLight = true; // (read when one is about to appear: CarDesign::lazyLight)
        if (!applyNewSetCar(d))
            d.hidden = true; // (stays in the list, so every number after it holds)
        list.push_back(d);
    }
}

// A catalogue number held for a block that hasn't landed yet: a hidden copy of entry 0 that is never spawned
// (slug "reserved", the checks skip it). Numbers are positions, so a block that lands early pads up to its start.
static CarDesign reservedEntry(const std::vector<CarDesign>& list)
{
    CarDesign r = list.front();
    r.slug = "reserved";
    r.model = "Reserved";
    r.hidden = true;
    r.share = 0.0f;
    r.duty = Livery::None;
    // No packs of its own: a copy of entry 0 would read the Serene's light copy into memory and onto the GPU once for
    // every held number (67 of them before the luxury block, about 2 GB with the software renderer).
    r.piecePack = false;
    r.lazyLight = false;
    return r;
}

// Puts a design at catalogue number `at`: over a held number if one is there, else at the end once the list is
// padded up to it.
static void putAt(std::vector<CarDesign>& list, size_t at, const CarDesign& d)
{
    while (list.size() < at)
        list.push_back(reservedEntry(list));
    if (list.size() == at)
        list.push_back(d);
    else if (list[at].slug == "reserved")
        list[at] = d;
    else
        list.push_back(d); // (taken: never happens while blocks keep to redline-car-numbers.md)
}

namespace {

// One handed-over car of a numbered block: its names, year, body, engine and drive.
struct HandedOver {
    const char* make;
    const char* model;
    const char* slug;
    int year;
    BodyStyle style;
    EngineSound sound;
    int cylinders;
    redline::physics::DriveLayout drive;
    bool twoDoors, rearSeat, exotic;
    VehicleClass vehicleClass;
};

// Puts a block of handed-over cars at catalogue numbers from `at` on.
template <size_t N>
void addBlock(std::vector<CarDesign>& list, const HandedOver (&entries)[N], size_t at)
{
    for (const HandedOver& e : entries) {
        CarDesign d;
        d.make = e.make;
        d.model = e.model;
        d.slug = e.slug;
        d.year = e.year;
        d.style = e.style;
        d.twoDoors = e.twoDoors;
        d.hasRearSeat = e.rearSeat;
        d.exotic = e.exotic;
        d.sound = e.sound;
        d.cylinders = e.cylinders;
        d.physics.drive = e.drive;
        d.vehicleClass = e.vehicleClass;
        d.lazyLight = true; // (read when one is about to appear: CarDesign::lazyLight)
        if (d.slug == "redfield-marshal") {
            d.duty = Livery::Police; // modelled as a police car (light bar, lettering): on the beat, not civilian traffic
            d.lazyLight = false;     // (a patrol car turns up any time: kept in, like the other patrol cars)
        }
        // The handed-over colour first (applyNewSetCar), then plain colours of their day.
        d.paints = {{0.93f, 0.93f, 0.91f}, {0.08f, 0.08f, 0.09f}, {0.62f, 0.64f, 0.66f}, {0.05f, 0.16f, 0.40f}, {0.48f, 0.05f, 0.06f}};
        d.metallicShare = e.year < 1975 ? 0.2f : 0.6f;
        if (!applyNewSetCar(d))
            d.hidden = true; // (stays in the list, so every number after it holds)
        putAt(list, at++, d);
    }
}

} // namespace

void addTrueToLifeCars(std::vector<CarDesign>& list)
{
    using redline::physics::DriveLayout;
    static const HandedOver entries[] = {
        {"Hartwin", "Baron 3S", "hartwin-baron-3s", 1988, BodyStyle::Sedan, EngineSound::Inline4, 4, DriveLayout::RearWheel, true, true, false, VehicleClass::Sports},
        {"Minato", "Hayate RE-T", "minato-hayate-re-t", 1995, BodyStyle::Coupe, EngineSound::Inline4, 2, DriveLayout::RearWheel, true, false, false, VehicleClass::Sports},
        {"Kazehara", "Suzaku 240", "kazehara-suzaku-240", 1970, BodyStyle::Coupe, EngineSound::Inline6, 6, DriveLayout::RearWheel, true, false, false, VehicleClass::Classic},
        {"Kazehara", "Kitsune 86", "kazehara-kitsune-86", 1986, BodyStyle::Hatchback, EngineSound::Inline4, 4, DriveLayout::RearWheel, true, true, false, VehicleClass::Sports},
        {"Kazehara", "Tanuki 22", "kazehara-tanuki-22", 1998, BodyStyle::Coupe, EngineSound::Flat6, 4, DriveLayout::AllWheel, true, true, false, VehicleClass::Sports},
        {"Pembrey", "Wren", "pembrey-wren", 1965, BodyStyle::Hatchback, EngineSound::Inline4, 4, DriveLayout::FrontWheel, true, true, false, VehicleClass::Classic},
        {"Lindau", "Eins", "lindau-eins", 1963, BodyStyle::Coupe, EngineSound::Flat6, 4, DriveLayout::RearWheel, true, true, false, VehicleClass::Classic},
        {"Redfield", "Marshal", "redfield-marshal", 2008, BodyStyle::Sedan, EngineSound::V8, 8, DriveLayout::RearWheel, false, true, false, VehicleClass::Emergency},
        {"Boreal", "Kort", "boreal-kort", 1984, BodyStyle::Coupe, EngineSound::Inline6, 5, DriveLayout::AllWheel, true, true, false, VehicleClass::Sports},
        {"Corliss", "La Reina 57", "corliss-la-reina-57", 1957, BodyStyle::Coupe, EngineSound::V8, 8, DriveLayout::RearWheel, true, true, false, VehicleClass::Classic},
        {"Corliss", "Argent", "corliss-argent", 1981, BodyStyle::Coupe, EngineSound::V6, 6, DriveLayout::RearWheel, true, false, false, VehicleClass::Sports},
        {"Falke", "F2", "falke-f2", 1967, BodyStyle::Coupe, EngineSound::Flat6, 6, DriveLayout::RearWheel, true, true, false, VehicleClass::Classic},
        {"Kazehara", "Ronin GTR-6", "kazehara-ronin-gtr-6-89", 1989, BodyStyle::Coupe, EngineSound::Inline6, 6, DriveLayout::AllWheel, true, true, false, VehicleClass::Sports},
        {"Corliss", "Rampart Turbo", "corliss-rampart-turbo", 1987, BodyStyle::Coupe, EngineSound::V6, 6, DriveLayout::RearWheel, true, true, false, VehicleClass::Muscle},
        {"Corliss", "Bastille", "corliss-bastille", 1969, BodyStyle::Muscle, EngineSound::V8, 8, DriveLayout::RearWheel, true, true, false, VehicleClass::Muscle},
        {"Harlan", "Hexen 440", "harlan-hexen-440", 1970, BodyStyle::Muscle, EngineSound::V8, 8, DriveLayout::RearWheel, true, true, false, VehicleClass::Muscle},
        {"Corliss", "Halyard", "corliss-halyard", 1963, BodyStyle::Coupe, EngineSound::V8, 8, DriveLayout::RearWheel, true, false, false, VehicleClass::Classic},
        {"Valdoro", "Falcata", "valdoro-falcata", 1987, BodyStyle::Coupe, EngineSound::V8, 8, DriveLayout::RearWheel, true, false, true, VehicleClass::Supercar},
        {"Valdoro", "Branchia", "valdoro-branchia", 1984, BodyStyle::Coupe, EngineSound::Flat6, 12, DriveLayout::RearWheel, true, false, true, VehicleClass::Supercar},
        {"Ashcombe", "Vesper Six", "ashcombe-vesper-six", 1961, BodyStyle::Coupe, EngineSound::Inline6, 6, DriveLayout::RearWheel, true, false, false, VehicleClass::Classic},
    };
    addBlock(list, entries, 133);
}

void addTrueToLifeCars2(std::vector<CarDesign>& list)
{
    using redline::physics::DriveLayout;
    // vvslov's true-to-life cars, group 2 (made-up makes and names, each following one real car closely), catalogue
    // numbers 280-299.
    static const HandedOver entries[] = {
        {"Kazehara", "Ronin GTR-6 Final", "kazehara-ronin-gtr-6-final", 2002, BodyStyle::Coupe, EngineSound::Inline6, 6, DriveLayout::AllWheel, true, true, false, VehicleClass::Sports},
        {"Kazehara", "Tengu VI", "kazehara-tengu-vi", 1999, BodyStyle::Sedan, EngineSound::Inline4, 4, DriveLayout::AllWheel, false, true, false, VehicleClass::Sports},
        {"Hartwin", "Baron 3S mk3", "hartwin-baron-3s-mk3", 2005, BodyStyle::Coupe, EngineSound::Inline6, 6, DriveLayout::RearWheel, true, true, false, VehicleClass::Sports},
        {"Hartwin", "Kanzler Kompakt 16V", "hartwin-kanzler-kompakt-16v", 1990, BodyStyle::Sedan, EngineSound::Inline4, 4, DriveLayout::RearWheel, false, true, false, VehicleClass::Sports},
        {"Hartwin", "Baron 2.0 Turbo", "hartwin-baron-2-0-turbo", 1973, BodyStyle::Sedan, EngineSound::Inline4, 4, DriveLayout::RearWheel, true, true, false, VehicleClass::Classic},
        {"Minato", "Zephyr VT-R", "minato-zephyr-vt-r", 1997, BodyStyle::Coupe, EngineSound::Inline4, 4, DriveLayout::FrontWheel, true, true, false, VehicleClass::Sports},
        {"Minato", "Zephyr mk1", "minato-zephyr-mk1", 1990, BodyStyle::Coupe, EngineSound::Inline4, 4, DriveLayout::RearWheel, true, false, false, VehicleClass::Sports},
        {"Minato", "Zephyr R mk1", "minato-zephyr-r-mk1", 2007, BodyStyle::Hatchback, EngineSound::Inline4, 4, DriveLayout::FrontWheel, false, true, false, VehicleClass::Sports},
        {"Hartwin", "Baron S5", "hartwin-baron-s5", 1995, BodyStyle::Sedan, EngineSound::Inline6, 6, DriveLayout::RearWheel, false, true, false, VehicleClass::Sports},
        {"Nordlund", "Boreal Turbo Estate", "nordlund-boreal-turbo-estate", 1994, BodyStyle::Hatchback, EngineSound::Inline6, 5, DriveLayout::AllWheel, false, true, false, VehicleClass::Sedan},
        {"Nordlund", "Timmer", "nordlund-timmer", 1991, BodyStyle::Hatchback, EngineSound::Inline4, 4, DriveLayout::RearWheel, false, true, false, VehicleClass::Sedan},
        {"Lindau", "G1 Sport", "lindau-g1-sport", 1983, BodyStyle::Hatchback, EngineSound::Inline4, 4, DriveLayout::FrontWheel, true, true, false, VehicleClass::Compact},
        {"Redfield", "Mustero 87", "redfield-mustero-87", 1987, BodyStyle::Coupe, EngineSound::V8, 8, DriveLayout::RearWheel, true, true, false, VehicleClass::Muscle},
        {"Corliss", "Bastille 77", "corliss-bastille-77", 1977, BodyStyle::Muscle, EngineSound::V8, 8, DriveLayout::RearWheel, true, true, false, VehicleClass::Muscle},
        {"Harlan", "Stickleback", "harlan-stickleback", 1971, BodyStyle::Muscle, EngineSound::V8, 8, DriveLayout::RearWheel, true, true, false, VehicleClass::Muscle},
        {"Corliss", "Rampart 454", "corliss-rampart-454", 1970, BodyStyle::Muscle, EngineSound::V8, 8, DriveLayout::RearWheel, true, true, false, VehicleClass::Muscle},
        {"Armorique", "Maree", "armorique-maree", 1970, BodyStyle::Sedan, EngineSound::Inline4, 4, DriveLayout::FrontWheel, false, true, false, VehicleClass::Classic},
        {"Montresca", "Pulce", "montresca-pulce", 1963, BodyStyle::Hatchback, EngineSound::Inline4, 2, DriveLayout::RearWheel, true, true, false, VehicleClass::Classic},
        {"Montresca", "Volpe 1600 Leggera", "montresca-volpe-1600-leggera", 1966, BodyStyle::Coupe, EngineSound::Inline4, 4, DriveLayout::RearWheel, true, true, false, VehicleClass::Classic},
        {"Harlan", "Cayuse Wagon", "harlan-cayuse-wagon", 1984, BodyStyle::SUV, EngineSound::V6, 6, DriveLayout::AllWheel, true, true, false, VehicleClass::OffRoad},
    };
    addBlock(list, entries, 280);
}

void addTrueToLifeCars3(std::vector<CarDesign>& list)
{
    using redline::physics::DriveLayout;
    // vvslov's true-to-life cars, group 3 (made-up makes and names, each following one real car closely), catalogue
    // numbers 300-319. The plain "Rampart" of the handoff is the Rampart 400 here (the military Rampart truck has the
    // name). No flat-four sound: the Tanuki Hopper takes the flat six's with its own four cylinders.
    static const HandedOver entries[] = {
        {"Ashcombe", "Croft 90", "ashcombe-croft-90", 1995, BodyStyle::SUV, EngineSound::Diesel, 4, DriveLayout::AllWheel, true, true, false, VehicleClass::OffRoad},
        {"Hoshida", "Tableland", "hoshida-tableland", 1993, BodyStyle::SUV, EngineSound::Inline6, 6, DriveLayout::AllWheel, false, true, false, VehicleClass::OffRoad},
        {"Sorano", "Treble", "sorano-treble", 2004, BodyStyle::Coupe, EngineSound::Inline4, 4, DriveLayout::RearWheel, true, false, false, VehicleClass::Sports},
        {"Kazehara", "Ronin GTR-6 mk2", "kazehara-ronin-gtr-6-mk2", 2009, BodyStyle::Coupe, EngineSound::V6, 6, DriveLayout::AllWheel, true, true, false, VehicleClass::Sports},
        {"Corliss", "Halyard Aft", "corliss-halyard-aft", 2020, BodyStyle::Coupe, EngineSound::V8, 8, DriveLayout::RearWheel, true, false, false, VehicleClass::Sports},
        {"Kazehara", "Itachi", "kazehara-itachi", 2021, BodyStyle::Hatchback, EngineSound::Inline4, 3, DriveLayout::AllWheel, true, true, false, VehicleClass::Sports},
        {"Corliss", "La Reina SS", "corliss-la-reina-ss", 1996, BodyStyle::Sedan, EngineSound::V8, 8, DriveLayout::RearWheel, false, true, false, VehicleClass::Muscle},
        {"Hoshida", "Sprig", "hoshida-sprig", 2016, BodyStyle::Hatchback, EngineSound::Inline4, 4, DriveLayout::FrontWheel, false, true, false, VehicleClass::Compact},
        {"Harlan", "Cottonmouth", "harlan-cottonmouth", 2003, BodyStyle::Coupe, EngineSound::V10, 10, DriveLayout::RearWheel, true, false, false, VehicleClass::Sports},
        {"Harlan", "Cottonmouth II", "harlan-cottonmouth-ii", 2013, BodyStyle::Coupe, EngineSound::V10, 10, DriveLayout::RearWheel, true, false, false, VehicleClass::Sports},
        {"Hartwin", "Kurier", "hartwin-kurier", 1977, BodyStyle::Coupe, EngineSound::V8, 8, DriveLayout::RearWheel, true, true, false, VehicleClass::Sports},
        {"Harlan", "Hexen Four", "harlan-hexen-four", 2006, BodyStyle::Sedan, EngineSound::V8, 8, DriveLayout::RearWheel, false, true, false, VehicleClass::Muscle},
        {"Corliss", "Regatta", "corliss-regatta", 1971, BodyStyle::Coupe, EngineSound::V8, 8, DriveLayout::RearWheel, true, true, false, VehicleClass::Classic},
        {"Minato", "Zephyr VT", "minato-zephyr-vt", 1990, BodyStyle::Hatchback, EngineSound::Inline4, 4, DriveLayout::FrontWheel, true, false, false, VehicleClass::Sports},
        {"Corliss", "Rampart 400", "corliss-rampart-400", 1967, BodyStyle::Muscle, EngineSound::V8, 8, DriveLayout::RearWheel, true, true, false, VehicleClass::Muscle},
        {"Pembrey", "Wren GTi", "pembrey-wren-gti", 1998, BodyStyle::Hatchback, EngineSound::Inline4, 4, DriveLayout::FrontWheel, true, true, false, VehicleClass::Compact},
        {"Kazehara", "Raijin V10", "kazehara-raijin-v10", 2011, BodyStyle::Coupe, EngineSound::V10, 10, DriveLayout::RearWheel, true, false, true, VehicleClass::Supercar},
        {"Kazehara", "Tanuki Hopper", "kazehara-tanuki-hopper", 1978, BodyStyle::Pickup, EngineSound::Flat6, 4, DriveLayout::AllWheel, true, false, false, VehicleClass::Pickup},
        {"Redfield", "Dustwolf Pup", "redfield-dustwolf-pup", 1983, BodyStyle::Pickup, EngineSound::V6, 6, DriveLayout::RearWheel, true, false, false, VehicleClass::Pickup},
        {"Redfield", "Coyle 34 Sedan", "redfield-coyle-34-sedan", 1934, BodyStyle::Sedan, EngineSound::V8, 8, DriveLayout::RearWheel, false, true, false, VehicleClass::Classic},
    };
    addBlock(list, entries, 300);
}

void addCity3Vehicles(std::vector<CarDesign>& list)
{
    using redline::physics::DriveLayout;
    // vvslov's city set 3 (01-02, release originals-city3-270102): the everyday sedans, crossovers, minivans and
    // vans of the needed list, catalogue numbers 460-470, then its vans, paratransit shuttle, heavy rescue and
    // articulated bus on the city service set's running gear, 471-475.
    static const HandedOver entries[] = {
        {"Hoshida", "Almanac", "hoshida-almanac", 1998, BodyStyle::Sedan, EngineSound::Inline4, 4, DriveLayout::FrontWheel, false, true, false, VehicleClass::Sedan},
        {"Garland", "Bivouac", "garland-bivouac", 2012, BodyStyle::SUV, EngineSound::Inline4, 4, DriveLayout::FrontWheel, false, true, false, VehicleClass::OffRoad},
        {"Voltaic", "Detour", "voltaic-detour", 2022, BodyStyle::SUV, EngineSound::Electric, 0, DriveLayout::AllWheel, false, true, false, VehicleClass::OffRoad},
        {"Hoshida", "Foothill", "hoshida-foothill", 2021, BodyStyle::SUV, EngineSound::Inline4, 4, DriveLayout::FrontWheel, false, true, false, VehicleClass::OffRoad},
        {"Garland", "Jackdaw", "garland-jackdaw", 2018, BodyStyle::Hatchback, EngineSound::Inline4, 4, DriveLayout::FrontWheel, false, false, false, VehicleClass::Van},
        {"Garland", "Midland", "garland-midland", 2009, BodyStyle::Sedan, EngineSound::Inline4, 4, DriveLayout::FrontWheel, false, true, false, VehicleClass::Sedan},
        {"Halden", "Parley", "halden-parley", 2016, BodyStyle::Sedan, EngineSound::Inline4, 4, DriveLayout::FrontWheel, false, true, false, VehicleClass::Sedan},
        {"Sorano", "Quaver", "sorano-quaver", 2018, BodyStyle::SUV, EngineSound::V6, 6, DriveLayout::FrontWheel, false, true, false, VehicleClass::Van},
        {"Sorano", "Refrain", "sorano-refrain", 2024, BodyStyle::Sedan, EngineSound::Inline4, 4, DriveLayout::FrontWheel, false, true, false, VehicleClass::Sedan},
        {"Halden", "Roundtrip", "halden-roundtrip", 2009, BodyStyle::SUV, EngineSound::V6, 6, DriveLayout::FrontWheel, false, true, false, VehicleClass::Van},
        {"Sorano", "Skipjack", "sorano-skipjack", 2015, BodyStyle::Hatchback, EngineSound::Inline4, 4, DriveLayout::FrontWheel, false, true, false, VehicleClass::Compact},
    };
    addBlock(list, entries, 460);
    auto base = [&](Livery l) {
        for (const CarDesign& d : list)
            if (d.livery == l)
                return d;
        return list.front();
    };
    struct Service {
        const char* make;
        const char* model;
        const char* slug;
        int year;
        Livery from;         // the old vehicle whose running gear it starts from
        VehicleClass cls;
        float torque, redline; // Nm, rpm
        std::vector<float> gears;
        float finalDrive, frontal, governed; // -, m2, km/h
        int cylinders;
    };
    static const Service service[] = {
        // High-roof cargo vans (a 2.0 l four-cylinder turbo diesel, 450 Nm, nine-speed automatic).
        {"Hollweg", "Werktag", "hollweg-werktag", 2022, Livery::Ambulance, VehicleClass::Van, 450.0f, 4600.0f, {5.50f, 3.38f, 2.13f, 1.56f, 1.27f, 1.0f, 0.84f, 0.67f, 0.60f}, 3.92f, 6.4f, 145.0f, 4},
        {"Halden", "Stevedore 2500", "halden-stevedore-2500", 2021, Livery::Ambulance, VehicleClass::Van, 542.0f, 6000.0f, {4.70f, 2.99f, 2.15f, 1.77f, 1.52f, 1.28f, 1.0f, 0.85f, 0.69f, 0.64f}, 3.73f, 6.6f, 145.0f, 6},
        // A high-roof paratransit shuttle with a wheelchair lift on the Haulmate's 3.5 l V6.
        {"Garland", "Haulmate Paratransit", "garland-haulmate-paratransit", 2021, Livery::Ambulance, VehicleClass::Transit, 542.0f, 6000.0f, {4.70f, 2.99f, 2.15f, 1.77f, 1.52f, 1.28f, 1.0f, 0.85f, 0.69f, 0.64f}, 4.10f, 7.0f, 130.0f, 6},
        // A walk-in heavy rescue on a custom tilt cab: an 11.9 l six (450 hp, 2,030 Nm), a six-speed Allison.
        {"Halberd", "Vanguard Heavy Rescue", "halberd-vanguard-heavy-rescue", 2023, Livery::FireEngine, VehicleClass::Emergency, 2030.0f, 2100.0f, {3.51f, 1.91f, 1.43f, 1.0f, 0.75f, 0.64f}, 5.29f, 8.4f, 113.0f, 6},
        // A 60 ft articulated low-floor bus: an 8.9 l six (330 hp, 1,490 Nm), a six-speed Allison.
        {"Prairie Coach", "Metroline 60", "prairie-coach-metroline-60", 2023, Livery::SchoolBus, VehicleClass::Transit, 1490.0f, 2200.0f, {3.51f, 1.91f, 1.43f, 1.0f, 0.75f, 0.64f}, 6.20f, 8.6f, 105.0f, 6},
    };
    size_t at = 471;
    for (const Service& e : service) {
        CarDesign d = base(e.from);
        d.make = e.make;
        d.model = e.model;
        d.slug = e.slug;
        d.year = e.year;
        // (Not on the bus routes or fire calls yet: the bus bends in the middle and the rescue has no crew job.
        // Drivable and in the dev menu until those land.)
        d.livery = Livery::None;
        d.aerialLadder = false;
        d.transitBus = false;
        d.share = 0.0f;
        d.commercial = e.cls == VehicleClass::Van;
        d.vehicleClass = e.cls;
        d.paints = {{0.93f, 0.93f, 0.91f}};
        d.metallicShare = 0.1f;
        d.sound = EngineSound::Diesel;
        d.cylinders = e.cylinders;
        d.physics.drive = DriveLayout::RearWheel;
        d.physics.engineTorque = e.torque;
        d.physics.redlineRpm = e.redline;
        d.physics.shiftUpRpm = e.redline * 0.88f;
        d.physics.gearRatios = e.gears;
        d.physics.finalDrive = e.finalDrive;
        d.physics.frontalArea = e.frontal;
        d.physics.governedSpeed = e.governed / 3.6f;
        d.lazyLight = true;
        if (!applyNewSetCar(d))
            d.hidden = true; // (keeps its number)
        putAt(list, at++, d);
    }
}

void addAirportSetCars(std::vector<CarDesign>& list)
{
    using redline::physics::DriveLayout;
    // vvslov's airport set (12-25): its four everyday cars and the follow-me car, catalogue numbers 320-324 (the
    // airport's ground vehicles follow from 325).
    static const HandedOver entries[] = {
        {"Garland", "Homeward", "garland-homeward", 1996, BodyStyle::SUV, EngineSound::V6, 6, DriveLayout::FrontWheel, false, true, false, VehicleClass::Van},
        {"Hoshida", "Fernway", "hoshida-fernway", 2023, BodyStyle::SUV, EngineSound::V6, 6, DriveLayout::FrontWheel, false, true, false, VehicleClass::Van},
        {"Hoshida", "Thimble", "hoshida-thimble", 1995, BodyStyle::Hatchback, EngineSound::Inline4, 4, DriveLayout::FrontWheel, true, true, false, VehicleClass::Compact},
        {"Pembrey", "Tuppence", "pembrey-tuppence", 2022, BodyStyle::Hatchback, EngineSound::Inline4, 3, DriveLayout::FrontWheel, false, true, false, VehicleClass::Compact},
        {"Garland", "Trailmaster Pathlight", "garland-pathlight", 2020, BodyStyle::SUV, EngineSound::V6, 6, DriveLayout::RearWheel, false, true, false, VehicleClass::CityService},
    };
    addBlock(list, entries, 320);
    // The follow-me car works the airport's aprons: never in town traffic, and only ever in its yellow and black.
    CarDesign& pathlight = list[324];
    pathlight.share = 0.0f;
    if (pathlight.paints.size() > 1)
        pathlight.paints.resize(1);
}

void addAirportSetMachines(std::vector<CarDesign>& list)
{
    // vvslov's airport set, its ground machines (12-25), catalogue numbers 325-334: none of them in town traffic
    // (they work the aprons), each in its handed-over livery only. Their working equipment (lifts, conveyors, stairs,
    // booms, reels, stabilizers) follows the work switch (the trunk switch: service.py). The towed power cart
    // (Kessel Groundswell 90, 335) rides behind the tug.
    auto base = [&](Livery l) {
        for (const CarDesign& d : list)
            if (d.livery == l)
                return d;
        return CarDesign{};
    };
    const CarDesign van = base(Livery::Ambulance), truck = base(Livery::Garbage), coach = base(Livery::SchoolBus);
    struct Entry {
        const char* make;
        const char* model;
        const char* slug;
        int year;
        int kind;          // 0 a small machine (a van's running gear), 1 a truck's, 2 a bus's
        float torque;      // Nm at the crank
        float redline;     // rpm
        std::vector<float> gears;
        float finalDrive;
        float frontal;     // m2
        float governed;    // km/h, 0 = by its gearing
        int cylinders;
        VehicleClass vehicleClass;
    };
    static const Entry entries[] = {
        // Baggage tractor (studied from a 25 kN tug: a 2.5 l four-cylinder diesel, 30 km/h) with its three carts.
        {"Kessel", "Towline 25", "kessel-towline-25", 2022, 0, 300.0f, 3000.0f, {3.0f, 1.6f, 1.0f}, 8.0f, 2.6f, 30.0f, 4, VehicleClass::Airport},
        // Belt loader: a small diesel and a hydrostatic drive, 24 km/h.
        {"Kessel", "Beltline 75", "kessel-beltline-75", 2022, 0, 220.0f, 3000.0f, {3.0f, 1.6f, 1.0f}, 8.0f, 2.8f, 24.0f, 4, VehicleClass::Airport},
        // Container loader: 16.5 t on a 4.5 l diesel, 16 km/h.
        {"Kessel", "Uplift 15", "kessel-uplift-15", 2022, 1, 550.0f, 2600.0f, {3.5f, 1.8f, 1.0f}, 9.0f, 9.5f, 16.0f, 4, VehicleClass::Airport},
        // The Garland G-550 (a 6.7 l V8 turbo diesel, about 1,260 Nm, ten-speed automatic) as the stairs truck.
        {"Garland", "G-550 Gangway", "garland-g-550-gangway", 2023, 1, 1260.0f, 3200.0f, {4.70f, 2.99f, 2.15f, 1.77f, 1.52f, 1.28f, 1.0f, 0.85f, 0.69f, 0.64f}, 4.88f, 8.8f, 105.0f, 8, VehicleClass::Airport},
        // The Garland G-750 (6.7 l V8 turbo diesel, about 1,000 Nm, six-speed Allison) under the catering box,
        // the 5,000 gallon tank and the de-icing rig.
        {"Garland", "G-750 Galley Lift", "garland-g-750-galley-lift", 2023, 1, 1000.0f, 3200.0f, {3.10f, 1.81f, 1.41f, 1.0f, 0.71f, 0.61f}, 5.38f, 9.5f, 105.0f, 8, VehicleClass::Airport},
        {"Garland", "G-750 Tarmac Refueler", "garland-g-750-tarmac-refueler", 2023, 1, 1000.0f, 3200.0f, {3.10f, 1.81f, 1.41f, 1.0f, 0.71f, 0.61f}, 5.38f, 8.6f, 105.0f, 8, VehicleClass::Airport},
        {"Garland", "G-750 Frostbreaker", "garland-g-750-frostbreaker", 2023, 1, 1000.0f, 3200.0f, {3.10f, 1.81f, 1.41f, 1.0f, 0.71f, 0.61f}, 5.38f, 8.6f, 105.0f, 8, VehicleClass::Airport},
        // Apron bus on the Metroline 40's frame and engine: 60 km/h airside.
        {"Prairie Coach", "Concourse 40", "prairie-coach-concourse-40", 2023, 2, 1220.0f, 2200.0f, {3.51f, 1.91f, 1.43f, 1.0f, 0.75f, 0.64f}, 5.67f, 8.4f, 60.0f, 6, VehicleClass::Airport},
        {"Garland", "G-550 Bluewater", "garland-g-550-bluewater", 2023, 1, 1260.0f, 3200.0f, {4.70f, 2.99f, 2.15f, 1.77f, 1.52f, 1.28f, 1.0f, 0.85f, 0.69f, 0.64f}, 4.88f, 7.5f, 105.0f, 8, VehicleClass::Airport},
        // Wheelchair lift truck on the Hikari cab-over: a 5.2 l four-cylinder diesel, 568 Nm.
        {"Kazehara", "Hikari Helpmate", "kazehara-hikari-helpmate", 2023, 1, 568.0f, 3200.0f, {3.49f, 1.86f, 1.41f, 1.0f, 0.75f, 0.65f}, 5.13f, 8.5f, 105.0f, 4, VehicleClass::Airport},
    };
    size_t at = 325;
    for (const Entry& e : entries) {
        CarDesign d = e.kind == 2 ? coach : e.kind == 1 ? truck : van;
        d.make = e.make;
        d.model = e.model;
        d.slug = e.slug;
        d.year = e.year;
        d.livery = Livery::None;
        d.commercial = false;
        d.transitBus = false;
        d.share = 0.0f;
        d.paints.clear();
        d.metallicShare = 0.0f;
        d.sound = EngineSound::Diesel;
        d.cylinders = e.cylinders;
        d.physics.drive = redline::physics::DriveLayout::RearWheel;
        if (d.slug == std::string("kessel-uplift-15"))
            d.physics.drive = redline::physics::DriveLayout::FrontWheel; // (its drive axle is under the platform end)
        d.physics.engineTorque = e.torque;
        d.physics.redlineRpm = e.redline;
        d.physics.shiftUpRpm = e.redline * 0.88f;
        d.physics.gearRatios = e.gears;
        d.physics.finalDrive = e.finalDrive;
        d.physics.frontalArea = e.frontal;
        d.physics.governedSpeed = e.governed > 0.0f ? e.governed / 3.6f : 0.0f;
        d.vehicleClass = e.vehicleClass;
        d.lazyLight = true;
        if (!applyNewSetCar(d))
            d.hidden = true; // (stays in the list, so every number after it holds)
        if (d.paints.empty())
            d.paints = {{0.93f, 0.93f, 0.91f}};
        // The tug pulls the power cart by the pin at its tail (CarSystem::spawnRig with the cart).
        NewSetSpec spec;
        if (d.slug == std::string("kessel-towline-25") && readNewSetSpec(d.slug, spec) && spec.points.count("tow_rear")) {
            d.drawbar = true;
            d.fifthWheelZ = spec.points.at("tow_rear").z;
            d.couplingHeight = spec.points.at("tow_rear").y;
        }
        putAt(list, at++, d);
    }
    // Catalogue 335: the towed power cart (Kessel Groundswell 90, a 90 kVA diesel set on a four-wheel cart). No seat
    // and no drive: it stands on its own four wheels, and a tug pulls it by its drawbar, the front axle turning on the
    // turntable after the drawbar (VehicleSettings::dolly; CarSystem::spawnRig(tug, cart)).
    {
        CarDesign d = van;
        d.make = "Kessel";
        d.model = "Groundswell 90";
        d.slug = "kessel-groundswell-90";
        d.year = 2020;
        d.livery = Livery::None;
        d.commercial = false;
        d.transitBus = false;
        d.share = 0.0f;
        d.paints.clear();
        d.metallicShare = 0.0f;
        d.sound = EngineSound::Diesel;
        d.vehicleClass = VehicleClass::Airport;
        d.lazyLight = true;
        d.drawbar = true;
        if (!applyNewSetCar(d))
            d.hidden = true;
        NewSetSpec spec;
        if (readNewSetSpec(d.slug, spec) && spec.points.count("tow_front")) {
            d.fifthWheelZ = spec.points.at("tow_front").z;
            d.couplingHeight = spec.points.at("tow_front").y;
        }
        d.physics.trailer = true;
        d.physics.dolly = true;
        d.physics.engineTorque = 1.0f;
        d.physics.governedSpeed = 0.0f;
        d.physics.maxSteerDegrees = 45.0f;
        if (d.paints.empty())
            d.paints = {{0.93f, 0.93f, 0.91f}};
        putAt(list, 335, d);
    }
    // Catalogue 336: the tug's covered baggage cart (cut off the Towline 25's own files with its train), one of a train
    // of three: each one's drawbar on the pin at the tail of the one ahead, its front axle turning after the drawbar
    // like the power cart's (CarSystem::spawnRig brings the tug and three).
    {
        CarDesign d = van;
        d.make = "Kessel";
        d.model = "Towline Baggage Cart";
        d.slug = "kessel-towline-baggage-cart";
        d.year = 2020;
        d.livery = Livery::None;
        d.commercial = false;
        d.transitBus = false;
        d.share = 0.0f;
        d.paints.clear();
        d.metallicShare = 0.0f;
        d.sound = EngineSound::Diesel;
        d.vehicleClass = VehicleClass::Airport;
        d.lazyLight = true;
        d.drawbar = true;
        d.train = 3;
        if (!applyNewSetCar(d))
            d.hidden = true;
        NewSetSpec spec;
        if (readNewSetSpec(d.slug, spec) && spec.points.count("tow_front") && spec.points.count("tow_rear")) {
            d.fifthWheelZ = spec.points.at("tow_front").z;
            d.couplingHeight = spec.points.at("tow_front").y;
            d.rearPinZ = spec.points.at("tow_rear").z;
            d.rearPinHeight = spec.points.at("tow_rear").y;
        }
        d.physics.trailer = true;
        d.physics.dolly = true;
        d.physics.engineTorque = 1.0f;
        d.physics.governedSpeed = 0.0f;
        d.physics.maxSteerDegrees = 45.0f;
        if (d.paints.empty())
            d.paints = {{0.93f, 0.93f, 0.91f}};
        putAt(list, 336, d);
    }
}

void addAnyKindVehicles(std::vector<CarDesign>& list)
{
    using redline::physics::DriveLayout;
    // vvslov's "any kind" set (12-25), its cars: the Pip 200 bubble car, two Volante Corse open-wheel racers (1967 and
    // 2026) and the Salt Spear land-speed streamliner, catalogue numbers 340-343. None of them in town traffic: the
    // racers and the streamliner are for the track and the dev menu, the Pip one of a kind. Handling: handling.txt.
    static const HandedOver entries[] = {
        {"Pip", "200", "pip-200", 1957, BodyStyle::Hatchback, EngineSound::Inline4, 1, DriveLayout::RearWheel, true, false, false, VehicleClass::Classic},
        {"Scuderia", "Volante 67", "scuderia-volante-67", 1967, BodyStyle::Coupe, EngineSound::V8, 8, DriveLayout::RearWheel, true, false, false, VehicleClass::Sports},
        {"Volante Corse", "Volante 26", "volante-corse-volante-26", 2026, BodyStyle::Coupe, EngineSound::V6, 6, DriveLayout::RearWheel, true, false, false, VehicleClass::Sports},
        {"Volante Corse", "Salt Spear", "volante-corse-salt-spear", 2024, BodyStyle::Coupe, EngineSound::V8, 8, DriveLayout::RearWheel, true, false, false, VehicleClass::Special},
    };
    addBlock(list, entries, 340);
    for (size_t i = 340; i < 344 && i < list.size(); ++i) {
        CarDesign& d = list[i];
        d.share = 0.0f;
        if (d.paints.size() > 1)
            d.paints.resize(1); // (each in the colours vvslov gave it)
        if (d.slug == std::string("scuderia-volante-67") || d.slug == std::string("volante-corse-volante-26"))
            d.openCockpit = true; // no windscreen: the driver sits in the open
    }

    // Its two buses, 344-345: the 1954 Alder Road Duchess open-platform double-decker (a 9.6 l diesel six, about
    // 115 bhp, four-speed preselector) and the 1937 Grassland Silverliner highway coach (a 707 cubic inch petrol six
    // across the tail, four speeds, dual rear wheels). Not on the city's routes: period pieces, driven by the player.
    CarDesign coach;
    for (const CarDesign& d : list)
        if (d.livery == Livery::SchoolBus) {
            coach = d;
            break;
        }
    struct Bus {
        const char* make;
        const char* model;
        const char* slug;
        int year;
        float torque, redline;
        std::vector<float> gears;
        float finalDrive, frontal, governed;
        EngineSound sound;
    };
    const Bus buses[] = {
        {"Alder Road", "Duchess", "alder-road-duchess", 1954, 520.0f, 1900.0f, {5.0f, 2.9f, 1.7f, 1.0f}, 5.2f, 7.6f, 55.0f, EngineSound::Diesel},
        {"Grassland", "Silverliner", "grassland-silverliner", 1937, 700.0f, 2400.0f, {6.0f, 3.4f, 1.8f, 1.0f}, 4.9f, 7.4f, 95.0f, EngineSound::Inline6},
    };
    size_t at = 344;
    for (const Bus& b : buses) {
        CarDesign d = coach;
        d.make = b.make;
        d.model = b.model;
        d.slug = b.slug;
        d.year = b.year;
        d.livery = Livery::None;
        d.commercial = false;
        d.transitBus = false;
        d.share = 0.0f;
        d.paints.clear();
        d.metallicShare = 0.0f;
        d.sound = b.sound;
        d.cylinders = 6;
        d.physics.drive = DriveLayout::RearWheel;
        d.physics.engineTorque = b.torque;
        d.physics.redlineRpm = b.redline;
        d.physics.shiftUpRpm = b.redline * 0.88f;
        d.physics.gearRatios = b.gears;
        d.physics.finalDrive = b.finalDrive;
        d.physics.frontalArea = b.frontal;
        d.physics.governedSpeed = b.governed / 3.6f;
        d.vehicleClass = VehicleClass::Transit;
        d.lazyLight = true;
        if (!applyNewSetCar(d))
            d.hidden = true;
        if (d.paints.empty())
            d.paints = {{0.93f, 0.93f, 0.91f}};
        putAt(list, at++, d);
    }
}

void addAnyKindMachines(std::vector<CarDesign>& list)
{
    // vvslov's "any kind" set, its working machines (tools/cars/newset/machine.py), catalogue 380 on: none of them in
    // town traffic, each in the colours vvslov gave it, in "Construction & work". The crawlers' tracks are their
    // bodies' own (no wheels drawn); the wheeled ones' wheels are pieces of their own (on a loader's front frame, a
    // crane's knuckles). Their top speed is the .parts' top_speed. Their working gear on the levers: I / K, Q / E,
    // T / G, and with Shift (CarModelData::leverNames says which does what).
    CarDesign truck;
    for (const CarDesign& d : list)
        if (d.livery == Livery::Garbage) {
            truck = d;
            break;
        }
    struct Entry {
        const char* make;
        const char* model;
        const char* slug;
        int year;
        float torque;  // Nm at the crank
        float redline; // rpm (a machine's diesel: rated speed)
        int cylinders;
        float comHeight; // m: its centre of mass above the ground
        // Which wheels drive: all, or only the big pair when the two axles' tyres differ (a tractor's back wheels, a
        // combine's front ones) so the axles don't fight. Geared by the driven pair's tyres.
        redline::physics::DriveLayout drive = redline::physics::DriveLayout::AllWheel;
        EngineSound sound = EngineSound::Diesel;
    };
    static const Entry entries[] = {
        // A 33 t crawler excavator: a 7 l six, about 200 kW at 2,000 rpm.
        {"Grizzard", "GX33", "grizzard-gx33", 2024, 1150.0f, 2000.0f, 6, 1.25f},
        // A 20 t crawler dozer: a 9 l six, about 150 kW.
        {"Grizzard", "Ox", "grizzard-ox", 2022, 1000.0f, 2000.0f, 6, 1.10f},
        // A 25 t wheel loader, articulated: a 9 l six, about 200 kW.
        {"Grizzard", "L90", "grizzard-l90", 2023, 1300.0f, 2100.0f, 6, 1.30f},
        // A 165 t mining haul truck (empty): a 32 l V12, about 1,700 kW.
        {"Grizzard", "Colossus", "grizzard-colossus", 2024, 9000.0f, 1900.0f, 12, 2.60f},
        // A 12 t soil compactor: a 4.5 l four, about 110 kW.
        {"Grizzard", "R12", "grizzard-r12", 2023, 600.0f, 2200.0f, 4, 1.00f},
        // A 5 t counterbalance forklift (8 t with its counterweight): a 3.6 l four.
        {"Grizzard", "F50", "grizzard-f50", 2024, 400.0f, 2400.0f, 4, 0.70f},
        // A 19 t motor grader: a 9 l six, about 190 kW.
        {"Grizzard", "G14", "grizzard-g14", 2024, 1100.0f, 2000.0f, 6, 1.20f},
        // A 60 t all-terrain crane (36 t on the road): an 8 l six, about 300 kW.
        {"Grizzard", "AT60", "grizzard-at60", 2024, 2300.0f, 1900.0f, 6, 1.50f},
        // An 8 t backhoe loader: a 4.4 l four, about 75 kW.
        {"Grizzard", "B3", "grizzard-b3", 2023, 500.0f, 2200.0f, 4, 0.90f},
        // A port straddle carrier, 62 t: a 13 l six, about 330 kW; its weight low in its legs' frame.
        {"Grizzard", "Highlegs", "grizzard-highlegs", 2024, 1500.0f, 2100.0f, 6, 3.20f},
        // Farm and forest (390-394). A 1951 row-crop tractor: a 4.2 l petrol four, 27 kW at 1,450 rpm; back wheels
        // only, tall on its narrow front.
        {"Hartland", "40", "hartland-40", 1951, 190.0f, 1450.0f, 4, 0.85f, redline::physics::DriveLayout::RearWheel, EngineSound::Inline4},
        // A 2025 large tractor: a 9 l six, about 300 kW (its front axle's lead taken as the back's: back drive).
        {"Hartland", "900", "hartland-900", 2025, 1650.0f, 2100.0f, 6, 1.20f, redline::physics::DriveLayout::RearWheel},
        // A 2024 combine harvester: a 13 l six, about 400 kW; the big front pair drives.
        {"Hartland", "Harvester", "hartland-harvester", 2024, 2200.0f, 2100.0f, 6, 1.90f, redline::physics::DriveLayout::FrontWheel},
        // A 2024 forest harvester on six wheels: a 7 l six, about 210 kW; all of them drive.
        {"Grizzard", "Timberjaw 8", "grizzard-timberjaw-8", 2024, 1250.0f, 2000.0f, 6, 1.35f},
        // A 1922 steam traction engine: two-cylinder compound, about 30 kW on the drawbar at 200 rpm, geared down to
        // the back wheels; its weight high in the boiler.
        // Real steam traction engines chuffing (engines/steam), and a chime whistle for its horn.
        {"Hartland", "Traction 8", "hartland-traction-8", 1922, 1400.0f, 260.0f, 2, 1.40f, redline::physics::DriveLayout::RearWheel, EngineSound::Steam},
        // Airport, fire and the rink (395-398). A 2023 6x6 airport crash tender: a 16 l V8, about 520 kW.
        {"Watchfire", "Firebreak 6x6", "watchfire-firebreak-6x6", 2023, 3300.0f, 2100.0f, 8, 1.45f},
        // A 1934 open-cab pumper: a 12-cylinder of about 180 kW; its weight high in its tank and hose bed.
        {"Watchfire", "Imperial 1000", "watchfire-imperial-1000", 1934, 700.0f, 3000.0f, 12, 0.95f,
         redline::physics::DriveLayout::RearWheel, EngineSound::V12},
        // A 2022 electric ice resurfacer: a 30 kW motor driving all four wheels.
        {"Boreas", "Glaze", "boreas-glaze", 2022, 240.0f, 3000.0f, 0, 0.75f, redline::physics::DriveLayout::AllWheel,
         EngineSound::Electric},
        // A 2021 pushback tug: a 7 l six, about 200 kW, its 38 t of ballast low between the axles.
        {"Kessel", "Pushline 40", "kessel-pushline-40", 2021, 1250.0f, 2100.0f, 6, 0.90f},
        // Snow, war and the moon (399-404). A 1956 four-track polar crawler with bunks inside: a 7 l six, about
        // 120 kW; its weight high in its cabin.
        {"Boreas", "Longnight", "boreas-longnight", 1956, 900.0f, 2100.0f, 6, 1.45f},
        // A 2022 snow groomer on two wide tracks: a 13 l six, about 370 kW.
        {"Boreas", "600", "boreas-600", 2022, 1900.0f, 1900.0f, 6, 1.10f},
        // A 1948 snow coach: a 4 l petrol six of about 70 kW; skis in front, so only its tracks behind drive.
        {"Boreas", "Coach", "boreas-coach", 1948, 270.0f, 3400.0f, 6, 0.85f, redline::physics::DriveLayout::RearWheel,
         EngineSound::Inline6},
        // A 1942 armoured half-track: a 6.3 l petrol six of about 110 kW, the front wheels and the tracks driving.
        {"Corvane", "M-Half", "corvane-m-half", 1942, 440.0f, 3000.0f, 6, 1.15f, redline::physics::DriveLayout::AllWheel,
         EngineSound::Inline6},
        // A 1943 amphibious light truck (on land: afloat comes with the boats): a 2.2 l petrol four, 45 kW.
        {"Corvane", "Duckling", "corvane-duckling", 1943, 150.0f, 3600.0f, 4, 0.75f,
         redline::physics::DriveLayout::AllWheel, EngineSound::Inline4},
        // A 2034 pressurised moon rover on six wheels (driven on four here): hub motors, about 60 kW in all.
        {"Selene", "Rover", "selene-rover", 2034, 600.0f, 3000.0f, 0, 1.40f, redline::physics::DriveLayout::AllWheel,
         EngineSound::Electric},
        // A 2025 crossover snowmobile (405), ridden astride: an 850 cc two-stroke twin, about 120 kW at 7,900 rpm,
        // through a belt drive to its track.
        {"Boreas", "Ermine 850", "boreas-ermine-850", 2025, 125.0f, 8000.0f, 2, 0.55f,
         redline::physics::DriveLayout::RearWheel, EngineSound::Inline4},
    };
    size_t at = 380;
    for (const Entry& e : entries) {
        CarDesign d = truck;
        d.make = e.make;
        d.model = e.model;
        d.slug = e.slug;
        d.year = e.year;
        d.livery = Livery::None;
        d.commercial = false;
        d.transitBus = false;
        d.share = 0.0f;
        d.paints.clear();
        d.metallicShare = 0.0f;
        d.sound = e.sound;
        d.whistle = e.sound == EngineSound::Steam;
        d.cylinders = e.cylinders;
        d.physics.drive = e.drive;
        d.physics.engineTorque = e.torque;
        d.physics.redlineRpm = e.redline;
        d.physics.idleRpm = std::min(750.0f, e.redline * 0.4f);
        d.physics.shiftUpRpm = e.redline * 0.9f;
        d.physics.gearRatios = {6.0f};
        d.physics.finalDrive = 10.0f;
        d.vehicleClass = VehicleClass::Work;
        d.lazyLight = true;
        if (!applyNewSetCar(d))
            d.hidden = true; // (stays in the list, so every number after it holds)
        // One gear (a machine's powershift, as the game drives it): its drive geared to reach its top speed a little
        // under its engine's rated speed. (A crawler's is its tracks'.)
        // (Its tyres' size comes from the pack when the model is built: read it here.)
        NewSetSpec spec;
        if (!d.physics.tracked && d.physics.governedSpeed > 0.0f && readNewSetSpec(d.slug, spec) && spec.tyreRadius > 0.1f) {
            const float driven = e.drive == redline::physics::DriveLayout::RearWheel && spec.rearTyreRadius > 0.1f
                                     ? spec.rearTyreRadius : spec.tyreRadius;
            // (One built for the road, an airport crash tender at 115 km/h: a six-speed automatic instead.)
            if (d.physics.governedSpeed * 3.6f >= 90.0f)
                d.physics.gearRatios = {3.49f, 1.86f, 1.41f, 1.0f, 0.75f, 0.65f};
            d.physics.finalDrive = e.redline / 60.0f * 6.2831853f * driven /
                                   (d.physics.governedSpeed * 1.15f * d.physics.gearRatios.back());
            // Its brakes: wet discs in the axles, about 0.7 g on a dry site whatever it weighs.
            d.physics.brakeTorque = d.physics.mass * 9.81f * 0.7f * driven / 4.0f;
            d.physics.handbrakeTorque = std::max(d.physics.handbrakeTorque, d.physics.brakeTorque);
        }
        // Its weight over the middle of its tracks (an excavator's counterweight balances its arm), low down.
        d.physics.centerOfMassForward = 0.0f;
        d.physics.centerOfMassHeight = e.comHeight;
        if (d.paints.empty())
            d.paints = {{0.93f, 0.72f, 0.10f}};
        // Used, not abandoned (vvslov 12-28): the pack carries its dust, worn steel and grease (wear.py); the paint's
        // road grime and sun are the game's, kept under the mud wash (dirt 4 of 7 and over films the whole machine). Site machines muddy, farm and forest a little less, the kept ones (the ice
        // resurfacer, the 1934 engine, the crash tender) clean, and the moon rover's dust is the pack's own grey.
        {
            static const std::map<std::string, std::pair<float, int>> kept = {
                {"grizzard-gx33", {0.43f, 1}}, {"grizzard-ox", {0.43f, 1}}, {"grizzard-l90", {0.43f, 1}},
                {"grizzard-colossus", {0.43f, 1}}, {"grizzard-r12", {0.29f, 1}}, {"grizzard-f50", {0.29f, 1}},
                {"grizzard-g14", {0.43f, 1}}, {"grizzard-at60", {0.29f, 1}}, {"grizzard-b3", {0.43f, 1}},
                {"grizzard-highlegs", {0.29f, 1}}, {"hartland-40", {0.43f, 1}}, {"hartland-900", {0.43f, 1}},
                {"hartland-harvester", {0.43f, 1}}, {"hartland-traction-8", {0.29f, 0}}, {"grizzard-timberjaw-8", {0.43f, 1}},
                {"watchfire-firebreak-6x6", {0.14f, 0}}, {"watchfire-imperial-1000", {0.0f, 0}}, {"boreas-glaze", {0.0f, 0}},
                {"kessel-pushline-40", {0.29f, 1}}, {"boreas-longnight", {0.29f, 1}}, {"boreas-600", {0.29f, 1}},
                {"boreas-coach", {0.29f, 1}}, {"boreas-ermine-850", {0.29f, 1}}, {"corvane-m-half", {0.43f, 1}},
                {"corvane-duckling", {0.43f, 1}}, {"selene-rover", {0.0f, 0}}};
            if (const auto w = kept.find(e.slug); w != kept.end()) {
                d.workDirt = w->second.first;
                d.workAge = w->second.second;
            }
        }
        if (std::string(e.slug) == "hartland-40")
            // The little row-crop tractor: engine and hood from the dash (in front of the steering column) to the
            // grille, its driver out back over the rear axle. With the body's own windscreen line its crumple
            // zone was the last 30 cm, and a wall at 56 km/h only broke its front axle.
            d.hoodRear = -0.35f;
        if (std::string(e.slug) == "boreas-ermine-850") {
            // The snowmobile: ridden astride like a quad, among them; its skis and track want snow
            // (VehicleSettings::snowRunner): on bare ground it steers poorly and is held to 35 km/h.
            d.astride = true;
            d.openCockpit = true;
            d.vehicleClass = VehicleClass::Quad;
            d.physics.snowRunner = true;
            d.physics.bareSpeed = 35.0f / 3.6f;
            d.physics.centerOfMassForward = 0.10f; // (the engine's over the skis)
            d.physics.lateralLimitG = 0.7f;         // (a rider on it tips it near a quad's 0.7 g)
            d.physics.frontalArea = 0.95f;          // (rider and windscreen, not the truck it was copied from)
            d.physics.dragCoefficient = 0.75f;
            d.physics.brakeTorque *= 1.4f;          // (a disc on the track's drive shaft, sized for a rider aboard)
        }
        putAt(list, at++, d);
    }
}

void addRvs(std::vector<CarDesign>& list)
{
    using redline::physics::DriveLayout;
    // vvslov's RVs and campers (rvs-models-*.zip, 12-26): first the nine that drive themselves on four wheels
    // (catalogue 360-368), then the six bigger ones with a third axle (369-374, below); 375-379 for the trailers. None of them in town traffic yet, each in the colours vvslov gave it. Handling:
    // handling.txt (tools/cars/newset/handling.py, from each one's research sheet and the vehicle it studied).
    static const HandedOver entries[] = {
        {"Harlan", "Nomad Hightop", "harlan-nomad-hightop", 1978, BodyStyle::SUV, EngineSound::V8, 8, DriveLayout::RearWheel, false, true, false, VehicleClass::Camper},
        {"Hollweg", "Fernweh 4x4", "hollweg-fernweh-4x4", 2025, BodyStyle::SUV, EngineSound::Diesel, 6, DriveLayout::AllWheel, false, true, false, VehicleClass::Camper},
        {"Lindau", "Wander", "lindau-wander", 1963, BodyStyle::SUV, EngineSound::Flat6, 4, DriveLayout::RearWheel, false, true, false, VehicleClass::Camper},
        {"Lindau", "Wander E", "lindau-wander-e", 2022, BodyStyle::SUV, EngineSound::Electric, 0, DriveLayout::RearWheel, false, true, false, VehicleClass::Camper},
        {"Minato", "Hako Camper", "minato-hako-camper", 2016, BodyStyle::SUV, EngineSound::Inline4, 3, DriveLayout::RearWheel, false, true, false, VehicleClass::Camper},
        {"Harlan", "Bandera Camper", "harlan-bandera-camper", 1986, BodyStyle::Pickup, EngineSound::V8, 8, DriveLayout::RearWheel, false, false, false, VehicleClass::Camper},
        {"Halloran", "Brightwater 74", "halloran-brightwater-74", 1974, BodyStyle::SUV, EngineSound::V8, 8, DriveLayout::RearWheel, false, true, false, VehicleClass::Camper},
        {"Halloran", "Cresthaven 31", "halloran-cresthaven-31", 2024, BodyStyle::SUV, EngineSound::V8, 8, DriveLayout::RearWheel, false, true, false, VehicleClass::Camper},
        {"Redfield", "House Car", "redfield-house-car", 1937, BodyStyle::SUV, EngineSound::V8, 8, DriveLayout::RearWheel, false, true, false, VehicleClass::Camper},
    };
    addBlock(list, entries, 360);
    for (size_t i = 360; i < 369 && i < list.size(); ++i) {
        CarDesign& d = list[i];
        d.share = 0.0f;
        if (d.paints.size() > 1)
            d.paints.resize(1); // (each in the colours vvslov gave it)
    }

    // The big ones, 369-374 (tools/cars/newset/service.py, as the buses): the 1975 Redfield Pathway 26 (front drive,
    // a free-rolling back tandem), the 2025 Halloran Brightwater 34 class A, the 2026 Ostrander Meridienne 45 diesel
    // pusher and the 2020 Ostrander Nocturne star coach (both on a tag axle), the 1996 Halloran Second Bell school bus
    // conversion (the 250 hp option of its 7.6 l diesel six and a five-speed automatic with the overdrive, as converters
    // fit for the highway) and the 2023 Nordlund
    // Fjell Polar 6x6. Started from the school bus's heavy handling, each given its
    // real one's engine and gearbox (research sheets, rvs/research).
    CarDesign coach;
    for (const CarDesign& d : list)
        if (d.livery == Livery::SchoolBus) {
            coach = d;
            break;
        }
    struct Big {
        const char* make;
        const char* model;
        const char* slug;
        int year;
        float torque, redline;
        std::vector<float> gears;
        float finalDrive, frontal, governed; // (governed 0: the heavy packs' 110 km/h, applyNewSetCar)
        EngineSound sound;
        int cylinders;
        DriveLayout drive;
    };
    const Big bigs[] = {
        {"Redfield", "Pathway 26", "redfield-pathway-26", 1975, 447.0f, 4400.0f, {2.48f, 1.48f, 1.0f}, 3.07f, 6.5f, 0.0f, EngineSound::V8, 8, DriveLayout::FrontWheel},
        {"Halloran", "Brightwater 34", "halloran-brightwater-34", 2025, 635.0f, 5500.0f, {3.97f, 2.32f, 1.52f, 1.15f, 0.86f, 0.67f}, 5.38f, 8.6f, 120.0f, EngineSound::V8, 8, DriveLayout::RearWheel},
        {"Ostrander", "Meridienne 45", "ostrander-meridienne-45", 2026, 2644.0f, 2100.0f, {4.70f, 2.21f, 1.53f, 1.0f, 0.76f, 0.67f}, 4.10f, 9.5f, 120.0f, EngineSound::Diesel, 6, DriveLayout::RearWheel},
        {"Ostrander", "Nocturne", "ostrander-nocturne", 2020, 2373.0f, 2100.0f, {4.70f, 2.21f, 1.53f, 1.0f, 0.76f, 0.67f}, 4.10f, 9.5f, 120.0f, EngineSound::Diesel, 6, DriveLayout::RearWheel},
        {"Halloran", "Second Bell", "halloran-second-bell", 1996, 895.0f, 2600.0f, {3.45f, 2.01f, 1.42f, 1.0f, 0.75f}, 4.33f, 7.5f, 110.0f, EngineSound::Diesel, 6, DriveLayout::RearWheel},
        {"Nordlund", "Fjell Polar 6x6", "nordlund-fjell-polar-6x6", 2023, 2100.0f, 2400.0f, {7.0f, 4.4f, 2.8f, 1.8f, 1.25f, 1.0f, 0.8f}, 4.77f, 9.0f, 110.0f, EngineSound::Diesel, 6, DriveLayout::AllWheel},
    };
    size_t at = 369;
    for (const Big& b : bigs) {
        CarDesign d = coach;
        d.make = b.make;
        d.model = b.model;
        d.slug = b.slug;
        d.year = b.year;
        d.livery = Livery::None;
        d.commercial = false;
        d.transitBus = false;
        d.share = 0.0f;
        d.paints.clear();
        d.metallicShare = 0.0f;
        d.sound = b.sound;
        d.cylinders = b.cylinders;
        d.physics.drive = b.drive;
        d.physics.engineTorque = b.torque;
        d.physics.redlineRpm = b.redline;
        d.physics.shiftUpRpm = b.redline * 0.88f;
        d.physics.gearRatios = b.gears;
        d.physics.finalDrive = b.finalDrive;
        d.physics.frontalArea = b.frontal;
        d.physics.governedSpeed = b.governed / 3.6f;
        d.vehicleClass = VehicleClass::Camper;
        d.lazyLight = true;
        if (!applyNewSetCar(d))
            d.hidden = true;
        // Air brakes sized for its own weight (the 18-tonne 6x6 on the school bus's would take 80 m from 100 km/h).
        if (coach.physics.mass > 0.0f)
            d.physics.brakeTorque *= std::max(1.0f, d.physics.mass / coach.physics.mass);
        if (d.paints.empty())
            d.paints = {{0.93f, 0.93f, 0.91f}};
        putAt(list, at++, d);
    }

    // The towed ones, 375-379 (service.py and heavy.py, `towed`): the 1961 Larkmoor Skylight 26 travel trailer, the
    // 1947 Larkmoor Dewdrop teardrop, the 2025 Halloran Summit Ridge 40 fifth wheel, the 2023 Halloran Payload 28 toy
    // hauler and the 1984 Halloran Pop-Top 10 folding camper. No engine, no driver: a pickup tows each one, on its
    // ball or (the Summit Ridge) the fifth wheel in its bed (CarDesign::hitch, towPartner; CarSystem::spawnRig). Their
    // brakes go on with the pickup's pedal, as an electric brake controller works them.
    struct Towed {
        const char* make;
        const char* model;
        const char* slug;
        int year;
    };
    const Towed towed[] = {
        {"Larkmoor", "Skylight 26", "larkmoor-skylight-26", 1961},
        {"Larkmoor", "Dewdrop", "larkmoor-dewdrop", 1947},
        {"Halloran", "Summit Ridge 40", "halloran-summit-ridge-40", 2025},
        {"Halloran", "Payload 28", "halloran-payload-28", 2023},
        {"Halloran", "Pop-Top 10", "halloran-pop-top-10", 1984},
    };
    at = 375;
    for (const Towed& t : towed) {
        CarDesign d = coach;
        d.make = t.make;
        d.model = t.model;
        d.slug = t.slug;
        d.year = t.year;
        d.livery = Livery::None;
        d.commercial = false;
        d.transitBus = false;
        d.share = 0.0f;
        d.paints.clear();
        d.metallicShare = 0.0f;
        d.sound = EngineSound::Diesel;
        d.cylinders = 0;
        d.vehicleClass = VehicleClass::Camper;
        d.lazyLight = true;
        d.physics.trailer = true;
        d.physics.engineTorque = 1.0f;
        d.physics.governedSpeed = 0.0f;
        d.physics.maxSteerDegrees = 0.0f;
        if (!applyNewSetCar(d))
            d.hidden = true;
        d.physics.trailer = true;
        // Its axles where the pack has them (applyHeavy measured a semi trailer's overhang to its kingpin), and its
        // weight on the hitch as a caravan's is loaded: 10-15% of it on a ball (12 here), 15-25% on a fifth wheel (20).
        NewSetSpec spec;
        if (readNewSetSpec(d.slug, spec)) {
            const float axle = 0.5f * (spec.frontAxleZ + spec.rearAxleZ);
            d.frontOverhang = 0.5f * spec.size.x - spec.frontAxleZ;
            const float onHitch = d.hitch == 2 ? 0.2f : 0.12f;
            d.physics.centerOfMassForward = onHitch * (d.fifthWheelZ - axle);
            d.physics.frontWheelLoad = d.physics.rearWheelLoad = d.physics.mass * (1.0f - onHitch) * 0.25f;
            // A box on wheels: its weight sits about 0.37 of its height up (floor, cupboards, tanks low, the roof light).
            d.physics.centerOfMassHeight = 0.37f * spec.size.z;
            // Unhitched, it stands on its tongue jack (a fifth wheel on its front legs), wound down to the road so its
            // coupler waits at the height it's built at (Vehicle::lowerLandingGear; a box of its own, as a semi's).
            auto piece = [&](const char* n) {
                return std::find_if(spec.parts.begin(), spec.parts.end(), [&](const PiecePart& p) { return p.name == n; });
            };
            if (const auto jack = piece("tongue_jack"); jack != spec.parts.end()) {
                const float y = std::max(jack->pivot.y, 0.2f);
                d.physics.extraBoxes.push_back({{0.0f, y, jack->pivot.z}, {0.07f, 0.04f, 0.07f}});
                d.physics.landingGearReach = y - 0.04f + 0.02f;
            } else if (const auto leg = piece("leg_front_L"); leg != spec.parts.end()) {
                const float y = 0.9f;
                d.physics.extraBoxes.push_back({{0.0f, y, leg->pivot.z}, {std::abs(leg->pivot.x) + 0.08f, 0.04f, 0.08f}});
                d.physics.landingGearReach = y - 0.04f + 0.02f;
            }
        }
        // Drum brakes on each wheel, sized for the trailer's own weight (the school bus's for its 11 t).
        if (coach.physics.mass > 0.0f)
            d.physics.brakeTorque = coach.physics.brakeTorque * std::clamp(d.physics.mass / coach.physics.mass, 0.08f, 1.0f);
        if (d.paints.empty())
            d.paints = {{0.93f, 0.93f, 0.91f}};
        putAt(list, at++, d);
    }
}

void addLuxuryCars(std::vector<CarDesign>& list)
{
    using redline::physics::DriveLayout;
    // vvslov's luxury pack (made-up makes and names, each studied from a real car), catalogue numbers 220-239.
    // No V12 or straight-eight sound yet: the nearest one we have, with the car's own cylinder count.
    static const HandedOver entries[] = {
        {"Regent", "Sovereign I", "regent-sovereign-i", 1931, BodyStyle::Sedan, EngineSound::Inline6, 6, DriveLayout::RearWheel, false, true, false, VehicleClass::Luxury},
        {"Corliss", "Grand Eight", "corliss-grand-eight", 1932, BodyStyle::Coupe, EngineSound::Inline6, 8, DriveLayout::RearWheel, true, false, false, VehicleClass::Luxury},
        {"Regent", "Merrow", "regent-merrow", 1956, BodyStyle::Sedan, EngineSound::Inline6, 6, DriveLayout::RearWheel, false, true, false, VehicleClass::Luxury},
        {"Corliss", "Imperatrice", "corliss-imperatrice", 1959, BodyStyle::Coupe, EngineSound::V8, 8, DriveLayout::RearWheel, true, true, false, VehicleClass::Luxury},
        {"Regent", "Sovereign V", "regent-sovereign-v", 1962, BodyStyle::Sedan, EngineSound::V8, 8, DriveLayout::RearWheel, false, true, false, VehicleClass::Luxury},
        {"Hartwin", "Kanzler 63", "hartwin-kanzler-63", 1963, BodyStyle::Sedan, EngineSound::V8, 8, DriveLayout::RearWheel, false, true, false, VehicleClass::Luxury},
        {"Ashcombe", "Merrivale", "ashcombe-merrivale", 1986, BodyStyle::Sedan, EngineSound::V8, 12, DriveLayout::RearWheel, false, true, false, VehicleClass::Luxury},
        {"Kazehara", "Shirane", "kazehara-shirane", 1991, BodyStyle::Sedan, EngineSound::V8, 8, DriveLayout::RearWheel, false, true, false, VehicleClass::Luxury},
        {"Corliss", "Grand Avenue", "corliss-grand-avenue", 1998, BodyStyle::Sedan, EngineSound::V8, 8, DriveLayout::RearWheel, false, true, false, VehicleClass::Luxury},
        {"Regent", "Marquise", "regent-marquise", 2006, BodyStyle::Coupe, EngineSound::V8, 12, DriveLayout::AllWheel, true, true, false, VehicleClass::Luxury},
        {"Montresca", "Senatore", "montresca-senatore", 2016, BodyStyle::Sedan, EngineSound::V8, 8, DriveLayout::RearWheel, false, true, false, VehicleClass::Luxury},
        {"Kazehara", "Miyabi", "kazehara-miyabi", 2018, BodyStyle::Sedan, EngineSound::V8, 8, DriveLayout::RearWheel, false, true, false, VehicleClass::Luxury},
        {"Ashcombe", "Moorland II", "ashcombe-moorland-ii", 2020, BodyStyle::SUV, EngineSound::V8, 8, DriveLayout::AllWheel, false, true, false, VehicleClass::Luxury},
        {"Regent", "Highmoor", "regent-highmoor", 2022, BodyStyle::SUV, EngineSound::V8, 12, DriveLayout::AllWheel, false, true, false, VehicleClass::Luxury},
        {"Regent", "Tidewater", "regent-tidewater", 2023, BodyStyle::Coupe, EngineSound::V8, 12, DriveLayout::RearWheel, true, false, false, VehicleClass::Luxury},
        {"Corliss", "Paramount", "corliss-paramount", 2023, BodyStyle::SUV, EngineSound::V8, 8, DriveLayout::AllWheel, false, true, false, VehicleClass::Luxury},
        {"Regent", "Nocturne", "regent-nocturne", 2024, BodyStyle::Coupe, EngineSound::Electric, 0, DriveLayout::AllWheel, true, true, false, VehicleClass::Luxury},
        {"Hartwin", "Kanzler S12", "hartwin-kanzler-s12", 2024, BodyStyle::Sedan, EngineSound::V8, 12, DriveLayout::AllWheel, false, true, false, VehicleClass::Luxury},
        {"Hartwin", "Salon", "hartwin-salon", 2024, BodyStyle::SUV, EngineSound::Diesel, 4, DriveLayout::RearWheel, false, true, false, VehicleClass::Luxury},
        {"Voltra", "Lumen", "voltra-lumen", 2025, BodyStyle::Sedan, EngineSound::Electric, 0, DriveLayout::AllWheel, false, true, false, VehicleClass::Luxury},
    };
    addBlock(list, entries, 220);
}

} // namespace sandbox

namespace sandbox {

CarModelData::Astride astrideFromPack(const CarDesign& d, const NewSetSpec& s)
{
    CarModelData::Astride a;
    a.on = true;
    auto pivot = [&](const char* name, glm::vec3& at) {
        for (const PiecePart& p : s.parts)
            if (p.name == name) {
                at = p.pivot;
                return true;
            }
        return false;
    };
    // The bars turn about the head stock (the `steering` piece). A grip's middle sits a hand's width outboard of
    // its lever's perch (the clutch lever on the left, the brake lever on the right) and just behind it.
    glm::vec3 axis{0.0f, 1.0f, 0.0f};
    for (const PiecePart& p : s.parts)
        if (p.name == "steering") {
            a.steerPivot = p.pivot;
            axis = p.axis;
        }
    a.steerAxis = glm::normalize(axis.y < 0.0f ? -axis : axis);
    glm::vec3 brake{-0.28f, 1.0f, a.steerPivot.z - 0.2f}, clutch{0.0f};
    pivot("brake_lever", brake);
    if (!pivot("clutch_lever", clutch))
        clutch = brake * glm::vec3(-1.0f, 1.0f, 1.0f); // (a utility quad's left lever is the parking brake's)
    a.gripR = brake + glm::vec3(-0.075f, 0.005f, -0.03f);
    a.gripL = clutch + glm::vec3(0.075f, 0.005f, -0.03f);
    // The feet: on the pegs where it has them (the trike's forward controls), else on the footboards or pegs beside
    // the foot brake (a quad's right foot rests by the brake pedal, its left by the shifter).
    glm::vec3 peg{0.0f};
    if (pivot("footpeg_L", peg)) {
        a.footL = peg + glm::vec3(0.02f, 0.03f, 0.03f);
        a.footR = a.footL * glm::vec3(-1.0f, 1.0f, 1.0f);
        a.crouch = 0.05f; // sat back on a cruiser's seat, arms out to the bars
    } else {
        glm::vec3 pedal{-0.18f, 0.3f, d.driverHips.z + 0.2f};
        pivot("brake_pedal", pedal);
        a.footR = glm::vec3(-std::max(std::abs(pedal.x) + 0.05f, 0.2f), pedal.y + 0.03f, pedal.z + 0.1f);
        a.footL = a.footR * glm::vec3(-1.0f, 1.0f, 1.0f);
        a.crouch = 0.3f;
    }
    return a;
}

void addSmallVehicles(std::vector<CarDesign>& list)
{
    using redline::physics::DriveLayout;
    // Catalogue numbers 165-169 (memory: redline-car-numbers). Until the numbers before them are taken, hidden
    // placeholders hold their places so these never move.
    constexpr size_t kFirst = 165;
    // (The same kind of placeholder as the city service set's: model 0's frame, hidden, slug "reserved".)
    while (list.size() < kFirst) {
        CarDesign p = list.front();
        p.model = "Reserved";
        p.slug = "reserved";
        p.livery = Livery::None;
        p.hidden = true;
        p.commercial = false;
        p.transitBus = false;
        p.piecePack = p.heavyPack = p.exotic = false;
        p.madeFrom = 0;
        p.share = 0.0f;
        list.push_back(p);
    }
    struct Entry {
        const char* make;
        const char* model;
        const char* slug;
        int year;
        const char* table;   // its engine's recordings (assets/sounds/engines)
        EngineSound sound;   // (the kind, for anything that only knows the kinds)
        int cylinders;
        DriveLayout drive;
        float mass;          // kg, wet and with its rider
        float torque;        // Nm at the peak
        float idle, redline, shiftUp, shiftDown, shiftTime;
        std::vector<float> gears;
        float finalDrive;
        float comHeight, comForward;
        float cd, area;
        float frontHz, rearHz;
        float brake;         // Nm per wheel
        float wheelMass;
        float diffLock;
        bool doors;          // the side-by-side's half doors
    };
    // Real classes (handoff research/vehicles.md, makers' sheets):
    //  - Triad: a touring trike on the Nightfall's 1,252 cc V-twin (~90 kW, 127 Nm at 6,000), six speeds, belt drive
    //    to a live axle; ~480 kg wet, two thirds of it on the back wheels as on real touring trikes (the rear
    //    axle, fenders and trunk), which is what keeps a one-front-wheel trike up in a bend. Car wheels (0.324 m):
    //    6th at 9,000 rpm is ~190 km/h.
    //  - Bandit 350: 347 cc two-stroke twin (~30 kW at 8,000, ~39 Nm), six speeds, no reverse on the real one (a
    //    reverse is kept here so it can back out of a kerb), chain to a solid axle, 176 kg dry. ~120 km/h.
    //  - Bandit 700R: 686 cc four-stroke single (~34 kW, ~60 Nm), five speeds and reverse, 194 kg wet. ~120 km/h.
    //  - Packhorse 570: 567 cc single (~33 kW, ~48 Nm), belt CVT (as close-spaced quick steps), four-wheel drive,
    //    331 kg wet. ~95 km/h.
    //  - Sidewinder Turbo: turbocharged inline four (~168 kW, ~200 Nm) behind the seats, belt CVT, four-wheel drive,
    //    ~915 kg wet. ~130 km/h.
    static const Entry entries[] = {
        {"Ironwake", "Triad", "ironwake-triad", 2024, "moto_vtwin", EngineSound::V6, 2, DriveLayout::RearWheel, 560.0f, 127.0f,
         950.0f, 9500.0f, 9000.0f, 4200.0f, 0.18f, {2.92f, 2.06f, 1.58f, 1.29f, 1.12f, 1.0f}, 5.4f, 0.50f, -0.26f, 0.72f, 1.15f,
         1.7f, 1.9f, 1300.0f, 14.0f, 1.4f, false},
        {"Tarrock", "Bandit 350", "tarrock-bandit-350", 1988, "moto_twostroke", EngineSound::Inline4, 2, DriveLayout::RearWheel,
         266.0f, 39.0f, 1500.0f, 9000.0f, 8700.0f, 5600.0f, 0.12f, {2.64f, 1.81f, 1.38f, 1.13f, 0.96f, 0.84f}, 8.56f, 0.52f,
         -0.08f, 0.95f, 0.85f, 2.2f, 2.4f, 420.0f, 6.0f, 40.0f, false},
        {"Tarrock", "Bandit 700R", "tarrock-bandit-700r", 2026, "moto_single", EngineSound::Inline4, 1, DriveLayout::RearWheel,
         274.0f, 60.0f, 1500.0f, 8500.0f, 8200.0f, 5000.0f, 0.12f, {2.38f, 1.63f, 1.26f, 1.04f, 0.88f}, 7.73f, 0.52f, -0.08f,
         0.95f, 0.85f, 2.2f, 2.4f, 460.0f, 6.0f, 40.0f, false},
        {"Tarrock", "Packhorse 570", "tarrock-packhorse-570", 2025, "moto_single", EngineSound::Inline4, 1, DriveLayout::AllWheel,
         411.0f, 48.0f, 1250.0f, 6800.0f, 6300.0f, 4200.0f, 0.04f, {3.4f, 2.6f, 2.0f, 1.6f, 1.3f, 1.1f, 1.0f}, 8.2f, 0.62f, 0.0f,
         1.05f, 1.0f, 1.7f, 1.8f, 380.0f, 9.0f, 3.0f, false},
        {"Tarrock", "Sidewinder Turbo", "tarrock-sidewinder-turbo", 2026, "", EngineSound::Inline4, 4, DriveLayout::AllWheel,
         995.0f, 200.0f, 1100.0f, 8500.0f, 8000.0f, 5200.0f, 0.04f, {3.2f, 2.4f, 1.8f, 1.4f, 1.15f, 1.0f}, 10.0f, 0.62f, -0.1f,
         0.9f, 2.4f, 1.35f, 1.45f, 1100.0f, 18.0f, 3.0f, true},
    };
    for (const Entry& e : entries) {
        CarDesign d;
        d.make = e.make;
        d.model = e.model;
        d.slug = e.slug;
        d.year = e.year;
        d.style = BodyStyle::Coupe;
        d.twoDoors = true;
        d.hasRearSeat = false;
        d.grille = false;
        d.openCockpit = true;
        d.astride = !e.doors;
        d.sound = e.sound;
        d.engineTable = e.table;
        d.cylinders = e.cylinders;
        d.metallicShare = 0.3f;
        d.mudTyres = true; // knobblies all round
        // Body lines for the crash shell and the hull: low and open, nothing like a car's.
        d.clearance = e.doors ? 0.38f : 0.24f;
        d.bumperFront = d.bumperRear = d.clearance + 0.05f;
        d.beltFront = d.beltRear = 0.75f;
        d.noseHeight = 0.65f;
        d.cowlHeight = 0.8f;
        d.deckHeight = d.tailHeight = 0.75f;
        auto& p = d.physics;
        p.drive = e.drive;
        p.mass = e.mass;
        p.engineTorque = e.torque;
        p.idleRpm = e.idle;
        p.redlineRpm = e.redline;
        p.shiftUpRpm = e.shiftUp;
        p.shiftDownRpm = e.shiftDown;
        p.shiftTime = e.shiftTime;
        p.gearRatios = e.gears;
        p.reverseRatio = -e.gears.front();
        p.finalDrive = e.finalDrive;
        p.centerOfMassHeight = e.comHeight;
        p.centerOfMassForward = e.comForward;
        p.dragCoefficient = e.cd;
        p.frontalArea = e.area;
        p.frontSpringHz = e.frontHz;
        p.rearSpringHz = e.rearHz;
        p.brakeTorque = e.brake;
        p.handbrakeTorque = e.brake * 1.2f;
        p.wheelMass = e.wheelMass;
        p.diffLock = e.diffLock;
        // A small engine's crank and flywheel (a twin-cylinder trike's heavier, the side-by-side's four heavier still).
        p.engineInertia = e.doors ? 0.10f : e.cylinders >= 2 && e.mass > 400.0f ? 0.08f : 0.035f;
        d.powersport = true;
        // A rider sat on a quad tips it near 0.7 g (narrow track, the rider high on it), as dry tyres can pull:
        // the bars are held to that at speed, the trike's tighter still (below).
        if (!e.doors)
            p.lateralLimitG = 0.7f;
        // The trike is a motorcycle's class (one front wheel, bars, a rider astride); the quads and the
        // side-by-side are their own.
        d.vehicleClass = e.doors || std::string(e.model).find("Triad") == std::string::npos ? VehicleClass::Quad
                                                                                             : VehicleClass::Motorcycle;
        p.antiRollStiffness = e.doors ? 9000.0f : 1500.0f; // (a quad's only roll stiffness is its springs and the rider)
        // Without its pack (a clone with no access to Redline-Vehicles) it keeps its number but never appears.
        if (!applyNewSetCar(d))
            d.hidden = true;
        // A trike's front pair stands at its one wheel: a hair apart, so the physics has two contact points.
        if (d.frontTrack < 0.1f) {
            d.frontTrack = 0.04f;
            // A delta trike tips at about 0.6 g (its tipping line runs from the front tyre to the outside rear one,
            // with 0.5 m of centre of mass above it), under what dry tyres hold: like real three-wheelers' stability
            // systems, the bars are held to a turn that pulls 0.5 g, so a flick at highway speed can't roll it.
            p.lateralLimitG = 0.5f;
        }
        list.push_back(d);
    }
}

} // namespace sandbox
