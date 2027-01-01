#include "bikes/BikePacks.h"

#include "OneOffCars.h"
#include "bikes/Bikes.h"

#include <redline/Textures.h>
#include <redline/Log.h>

#include <fstream>
#include <mutex>
#include <sstream>
#include <unordered_map>

namespace sandbox::bikes {

namespace {

std::string packFile(const std::string& slug, const char* ext) { return vehicleAssetPath(slug + "/" + slug + ext); }

std::unique_ptr<BikePackInfo> readInfo(const std::string& slug)
{
    std::ifstream f(packFile(slug, ".bike"));
    if (!f)
        return nullptr;
    auto info = std::make_unique<BikePackInfo>();
    info->slug = slug;
    std::string line;
    auto v3 = [](std::istringstream& s) {
        glm::vec3 v{0.0f};
        s >> v.x >> v.y >> v.z;
        return v;
    };
    bool front = false, rear = false;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream s(line);
        std::string what;
        s >> what;
        if (what == "name") {
            std::getline(s >> std::ws, info->name);
        } else if (what == "year") {
            s >> info->year;
        } else if (what == "size") {
            info->size = v3(s);
        } else if (what == "wheelbase") {
            s >> info->wheelbase;
        } else if (what == "wheel") {
            std::string n;
            s >> n;
            const int k = n == "wheel_front" ? 0 : n == "wheel_rear" ? 1 : -1;
            if (k < 0)
                continue;
            info->wheelCentre[k] = v3(s);
            float rim = 0.0f;
            s >> info->wheelRadius[k] >> info->wheelWidth[k] >> rim;
            (k == 0 ? front : rear) = true;
        } else if (what == "seat") {
            std::string n;
            s >> n;
            const glm::vec3 p = v3(s);
            if (n == "seat_driver")
                info->seat = p;
        } else if (what == "piece") {
            std::string n;
            s >> n;
            BikePackPiece p;
            p.pivot = v3(s);
            p.axis = v3(s);
            s >> p.lo >> p.hi;
            info->pieces[n] = p;
        } else if (what == "point") {
            std::string n;
            s >> n;
            info->points[n] = v3(s);
        } else if (what == "paint") {
            info->paint = v3(s);
        } else if (what == "triangles") {
            for (int& t : info->triangles)
                s >> t;
        }
    }
    if (!front || !rear || !info->piece("steering")) {
        redline::log::warn("Bike pack " + slug + ": its .bike file has no wheels or steering");
        return nullptr;
    }
    // The packs have to be there too.
    if (!redline::fileExists(packFile(slug, ".bikepack")))
        return nullptr;
    return info;
}

} // namespace

const BikePackInfo* bikePackInfo(const BikeDesign& d)
{
    if (d.pack.empty())
        return nullptr;
    static std::mutex lock;
    static std::unordered_map<std::string, std::unique_ptr<BikePackInfo>> cache;
    std::lock_guard<std::mutex> g(lock);
    auto it = cache.find(d.pack);
    if (it == cache.end())
        it = cache.emplace(d.pack, readInfo(d.pack)).first;
    return it->second.get();
}

bool bikeAvailable(const BikeDesign& d) { return d.pack.empty() || bikePackInfo(d) != nullptr; }

std::vector<std::pair<std::string, redline::MeshData>> readBikePack(const std::string& slug, bool near)
{
    return readOneOffPack(packFile(slug, near ? ".near.bikepack" : ".bikepack"));
}

} // namespace sandbox::bikes
