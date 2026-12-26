#include "water/BoatPacks.h"

#include "OneOffCars.h"

#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>

namespace sandbox::water {

namespace {

std::string packFile(const std::string& slug, const std::string& name) { return vehicleAssetPath(slug + "/" + name); }

std::unique_ptr<BoatPackInfo> readInfo(const std::string& slug)
{
    std::ifstream f(packFile(slug, slug + ".boat"));
    if (!f)
        return nullptr;
    auto info = std::make_unique<BoatPackInfo>();
    info->slug = slug;
    auto v3 = [](std::istringstream& s) {
        glm::vec3 v{0.0f};
        s >> v.x >> v.y >> v.z;
        return v;
    };
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream s(line);
        std::string what;
        s >> what;
        if (what == "name") {
            std::getline(s >> std::ws, info->name);
        } else if (what == "key") {
            s >> info->key;
        } else if (what == "bounds") {
            info->boundsLo = v3(s);
            info->boundsHi = v3(s);
        } else if (what == "hull") {
            info->hullLo = v3(s);
            info->hullHi = v3(s);
        } else if (what == "wet") {
            info->wetLo = v3(s);
            info->wetHi = v3(s);
        } else if (what == "piece") {
            BoatPiece p;
            std::string kind;
            s >> p.name >> p.parent;
            p.pivot = v3(s);
            p.axis = v3(s);
            s >> kind;
            if (kind == "turn") {
                p.kind = BoatPiece::Kind::Turn;
                s >> p.lo >> p.hi;
            } else if (kind == "spin") {
                p.kind = BoatPiece::Kind::Spin;
            } else if (kind == "slide") {
                p.kind = BoatPiece::Kind::Slide;
                p.slide = v3(s);
            }
            info->pieces.push_back(std::move(p));
        } else if (what == "point") {
            std::string n;
            s >> n;
            info->points[n] = v3(s);
        }
    }
    for (BoatPiece& p : info->pieces)
        p.parentIndex = p.parent == "body" ? -1 : info->piece(p.parent);
    return info;
}

} // namespace

const BoatPackInfo* boatPackInfo(const std::string& slug)
{
    if (slug.empty())
        return nullptr;
    static std::mutex lock;
    static std::map<std::string, std::unique_ptr<BoatPackInfo>> infos;
    std::lock_guard<std::mutex> hold(lock);
    auto it = infos.find(slug);
    if (it == infos.end())
        it = infos.emplace(slug, readInfo(slug)).first;
    return it->second.get();
}

std::vector<std::pair<std::string, redline::MeshData>> readBoatPack(const std::string& slug, bool near)
{
    return readOneOffPack(packFile(slug, slug + (near ? ".near.boatpack" : ".boatpack")));
}

} // namespace sandbox::water
