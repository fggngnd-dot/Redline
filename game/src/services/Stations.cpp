#include "Stations.h"
#include "../ShyTown.h"
#include "../Streets.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <map>
#include <memory>
#include <mutex>

namespace sandbox::services {

namespace {

struct Planned {
    StationKind kind;
    std::string name;
    glm::vec2 map; // Shy Town map units
};

// From the Shy Town map draft (redline/mile-city/index.html): its police
// districts and hospitals, where the draft's layout puts them.
const std::vector<Planned>& shyTownStations()
{
    static const std::vector<Planned> list = {
        {StationKind::Police, "Shy Town P.D. 16th District", {305.2f, 179.7f}},
        {StationKind::Police, "Shy Town P.D. 19th District", {521.2f, 326.2f}},
        {StationKind::Police, "Shy Town P.D. 14th District", {357.0f, 502.7f}},
        {StationKind::Police, "Shy Town P.D. 18th District", {757.3f, 495.4f}},
        {StationKind::Police, "Oakview Village Police", {88.9f, 689.1f}},
        {StationKind::Police, "Shy Town P.D. 11th District", {376.5f, 660.8f}},
        {StationKind::Police, "Shy Town P.D. 1st District", {669.5f, 718.4f}},
        {StationKind::Police, "Cisney Town Police", {277.9f, 751.7f}},
        {StationKind::Police, "Shy Town P.D. 9th District", {491.6f, 914.3f}},
        {StationKind::Police, "Shy Town P.D. 7th District", {444.4f, 1059.6f}},
        {StationKind::Police, "Shy Town P.D. 4th District", {881.7f, 1204.6f}},
        {StationKind::Police, "Shy Town P.D. 8th District", {488.8f, 1336.2f}},
        {StationKind::Police, "Shy Town P.D. 5th District", {639.8f, 1211.3f}},
        {StationKind::Hospital, "St. Olaf Hospital", {271.7f, 415.9f}},
        {StationKind::Hospital, "Northlake Memorial Hospital", {685.6f, 521.7f}},
        {StationKind::Hospital, "Lakeside Mercy Hospital", {634.0f, 913.1f}},
        {StationKind::Hospital, "University Medical Center", {653.3f, 1043.4f}},
        // Firehouses: the draft has none yet, so these are spread over the city.
        {StationKind::Fire, "Shy Town Fire Dept. Engine 5", {650.0f, 640.0f}},
        {StationKind::Fire, "Shy Town Fire Dept. Engine 13", {700.0f, 420.0f}},
        {StationKind::Fire, "Shy Town Fire Dept. Engine 44", {420.0f, 300.0f}},
        {StationKind::Fire, "Shy Town Fire Dept. Engine 98", {220.0f, 160.0f}},
        {StationKind::Fire, "Shy Town Fire Dept. Engine 57", {300.0f, 560.0f}},
        {StationKind::Fire, "Shy Town Fire Dept. Engine 18", {150.0f, 720.0f}},
        {StationKind::Fire, "Shy Town Fire Dept. Engine 29", {560.0f, 820.0f}},
        {StationKind::Fire, "Shy Town Fire Dept. Engine 16", {400.0f, 1000.0f}},
        {StationKind::Fire, "Shy Town Fire Dept. Engine 62", {700.0f, 1120.0f}},
        {StationKind::Fire, "Shy Town Fire Dept. Engine 84", {540.0f, 1300.0f}},
        // The Kaskaw National Guard: the base south of the city (by its main gate) and two armories
        // in town, so the trucks don't take a quarter of an hour to arrive.
        {StationKind::Army, "Fort Ironclad Main Gate", {690.0f, 1700.0f}},
        {StationKind::Army, "Kaskaw National Guard Armory (North Side)", {520.0f, 400.0f}},
        {StationKind::Army, "Kaskaw National Guard Armory (South Side)", {560.0f, 1150.0f}},
    };
    return list;
}

const char* ordinal(int n)
{
    static const char* const names[] = {"1st", "2nd", "3rd", "4th", "5th", "6th"};
    return names[std::clamp(n, 0, 5)];
}

// Puts a station on the nearest city block with a sidewalk, its front on the
// side of the block whose street is busiest (any street will do).
bool place(const World& w, StationKind kind, const std::string& name, glm::vec2 at, std::vector<Station>& out)
{
    const int cbx = w.blockX(at.x), cbz = w.blockZ(at.y);
    // The army's base is out past the edge of town: its gate goes on the nearest street, however far.
    const int rings = kind == StationKind::Army ? 24 : 4;
    for (int ring = 0; ring <= rings; ++ring)
        for (int dz = -ring; dz <= ring; ++dz)
            for (int dx = -ring; dx <= ring; ++dx) {
                if (std::max(std::abs(dx), std::abs(dz)) != ring)
                    continue;
                const int bx = cbx + dx, bz = cbz + dz;
                if (w.blockKind(bx, bz) != BlockKind::Urban)
                    continue;
                bool taken = false;
                for (const Station& s : out)
                    if (s.bx == bx && s.bz == bz)
                        taken = true;
                if (taken)
                    continue;
                // The four sides: low z (road at line bz), high z (line bz+1), low x, high x.
                struct Side { RoadKind road; glm::vec2 normal; };
                const Side sides[4] = {{w.roadX(bx, bz), {0, -1}}, {w.roadX(bx, bz + 1), {0, 1}},
                                       {w.roadZ(bx, bz), {-1, 0}}, {w.roadZ(bx + 1, bz), {1, 0}}};
                int pick = -1;
                for (int k = 0; k < 4 && pick < 0; ++k)
                    if (sides[k].road == RoadKind::Street)
                        pick = k;
                if (pick < 0)
                    continue;
                const glm::vec2 lo = w.blockMin(bx, bz);
                const float size = w.settings().blockSize;
                const glm::vec2 mid = lo + glm::vec2(size * 0.5f);
                const glm::vec2 n = sides[pick].normal;
                Station s;
                s.kind = kind;
                s.name = name;
                s.bx = bx;
                s.bz = bz;
                s.door = mid + n * (size * 0.5f - 3.0f);
                // Traffic on this side of the street drives with the block on its right.
                const glm::vec2 drive{-n.y, n.x};
                const float kerbToLane = w.roadWidth() * 0.5f - streets::laneOffset(w);
                s.bay = mid + n * (size * 0.5f + kerbToLane);
                s.yaw = std::atan2(n.x, n.y);
                s.headingYaw = std::atan2(drive.x, drive.y);
                out.push_back(s);
                return true;
            }
    return false;
}

// The 1st District is the hand-built police HQ (places/): its front door and the lane outside.
bool placeAtHQ(const World& w, const std::string& name, std::vector<Station>& out)
{
    const PlaceSite& site = w.placeSite(PlaceId::PoliceHQ);
    if (!site.valid())
        return false;
    const float width = std::min(site.facing <= 1 ? site.x1 - site.x0 : site.z1 - site.z0, 34.0f); // as the design
    glm::vec2 door, n;
    switch (site.facing) {
    case 0: door = {site.x0 + width * 0.5f, site.z0}; n = {0, -1}; break;
    case 1: door = {site.x1 - width * 0.5f, site.z1}; n = {0, 1}; break;
    case 2: door = {site.x0, site.z1 - width * 0.5f}; n = {-1, 0}; break;
    default: door = {site.x1, site.z0 + width * 0.5f}; n = {1, 0}; break;
    }
    const RoadKind road = site.facing == 0 ? w.roadX(site.bx, site.bz) : site.facing == 1 ? w.roadX(site.bx, site.bz + 1)
                        : site.facing == 2 ? w.roadZ(site.bx, site.bz) : w.roadZ(site.bx + 1, site.bz);
    if (road != RoadKind::Street)
        return false;
    const float size = w.settings().blockSize;
    const glm::vec2 edge = w.blockMin(site.bx, site.bz) + glm::vec2(size * 0.5f) + n * (size * 0.5f);
    const float kerbToLane = w.roadWidth() * 0.5f - streets::laneOffset(w);
    Station s;
    s.kind = StationKind::Police;
    s.name = name;
    s.bx = site.bx;
    s.bz = site.bz;
    s.door = door + n * 1.5f; // on the sidewalk outside the glass doors (respawns land here, not on the roof)
    s.bay = door + n * (glm::dot(edge - door, n) + kerbToLane);
    const glm::vec2 drive{-n.y, n.x};
    s.yaw = std::atan2(n.x, n.y);
    s.headingYaw = std::atan2(drive.x, drive.y);
    out.push_back(s);
    return true;
}

std::vector<Station> build(const World& w)
{
    std::vector<Station> out;
    for (const Planned& p : shyTownStations())
        if (p.name != std::string("Shy Town P.D. 1st District") || !placeAtHQ(w, p.name, out))
            place(w, p.kind, p.name, shytown::toWorld(p.map, w.origin()), out);
    // The other towns: a sheriff's office and a firehouse each, and a hospital in each county seat.
    const auto& counties = w.counties();
    std::map<int, int> perCounty;
    for (size_t i = 0; i < w.settlements().size(); ++i) {
        const Settlement& t = w.settlements()[i];
        if (t.isCity)
            continue;
        const std::string county = t.county >= 0 && t.county < int(counties.size()) ? counties[size_t(t.county)].name : "County";
        const int n = perCounty[t.county]++;
        place(w, StationKind::Police, county + " Sheriff, " + ordinal(n) + " Precinct (" + t.name + ")", t.centre + glm::vec2(40.0f, 30.0f), out);
        place(w, StationKind::Fire, t.name + " Fire Dept.", t.centre + glm::vec2(-60.0f, -40.0f), out);
        const bool seat = t.county >= 0 && t.county < int(counties.size()) &&
                          glm::length(counties[size_t(t.county)].seat - t.centre) < 50.0f;
        if (seat || n == 0)
            place(w, StationKind::Hospital, t.name + " General Hospital", t.centre + glm::vec2(90.0f, -80.0f), out);
    }
    return out;
}

} // namespace

const std::vector<Station>& stations(const World& w)
{
    static std::mutex lock;
    static std::map<std::pair<uint64_t, int>, std::shared_ptr<std::vector<Station>>> cache; // by world seed and year
    const std::pair<uint64_t, int> key(w.settings().seed, w.settings().year);
    std::lock_guard<std::mutex> guard(lock);
    auto it = cache.find(key);
    if (it == cache.end())
        it = cache.emplace(key, std::make_shared<std::vector<Station>>(build(w))).first;
    return *it->second;
}

const Station* nearest(const World& w, StationKind kind, glm::vec2 p)
{
    const Station* best = nullptr;
    float bestD = 1e30f;
    for (const Station& s : stations(w))
        if (s.kind == kind) {
            const float d = glm::length(s.door - p);
            if (d < bestD) {
                bestD = d;
                best = &s;
            }
        }
    return best;
}

const char* kindName(StationKind kind)
{
    switch (kind) {
    case StationKind::Police: return "police station";
    case StationKind::Hospital: return "hospital";
    case StationKind::Army: return "army post";
    default: return "firehouse";
    }
}

} // namespace sandbox::services
