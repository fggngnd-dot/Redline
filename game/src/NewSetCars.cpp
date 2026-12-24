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
    std::vector<std::string> parents;
    std::map<std::string, float> eases;
    std::map<std::string, std::vector<glm::vec3>> paths;
    struct Stretch { std::string control; glm::vec3 centre{0.0f}, dir{0.0f}; std::vector<glm::vec2> table; };
    std::map<std::string, Stretch> stretches;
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
        else if (key == "mass")
            in >> out.mass;
        else if (key == "drive")
            in >> out.drive;
        else if (key == "heavy")
            out.heavy = true;
        else if (key == "towed")
            out.towed = true;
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
            // path NAME x y z  x y z ...: a sliding door's track (offsets from shut, the first 0 0 0).
            std::string name;
            in >> name;
            std::vector<glm::vec3>& track = paths[name];
            float x, y, z;
            while (in >> x >> y >> z)
                track.emplace_back(x, y, z);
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
        }
    }
    // Parents by index (a parent is listed before or after its children: look it up by name).
    for (size_t i = 0; i < out.parts.size(); ++i)
        for (size_t k = 0; k < out.parts.size(); ++k)
            if (parents[i] != "-" && out.parts[k].name == parents[i])
                out.parts[i].parent = int(k);
    for (PiecePart& p : out.parts)
        if (const auto it = eases.find(p.name); it != eases.end())
            p.ease = it->second;
    for (PiecePart& p : out.parts)
        if (const auto it = paths.find(p.name); it != paths.end() && it->second.size() >= 2)
            p.path = it->second;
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
    if (s.travel > 0.0f) {
        // The files give the bump: how far the wheel rises from rest before it would touch its arch. In the
        // game's suspension (physics/Vehicle.cpp) the bump is the travel less the spring's sag under the car.
        const float hz = std::max(d.physics.frontSpringHz, d.physics.rearSpringHz); // (the stiffer axle: the softer one rises less)
        const float sag = 9.81f / ((6.2831853f * hz) * (6.2831853f * hz));
        d.physics.suspensionTravel = s.travel + sag;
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
