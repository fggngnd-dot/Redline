#include "water/BoatPacks.h"

#include "OneOffCars.h"

#include <algorithm>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>

#include <glm/geometric.hpp>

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

namespace {
std::mutex g_rimLock;
std::map<std::string, float> g_rims; // slug -> the wheel's rim radius (m)
} // namespace

std::vector<std::pair<std::string, redline::MeshData>> readBoatPack(const std::string& slug, bool near)
{
    auto meshes = readOneOffPack(packFile(slug, slug + (near ? ".near.boatpack" : ".boatpack")));
    // The helm wheel's rim, where hands go round it: its farthest reach from the column less half the rim's thickness
    // (the full model's, read once it's in).
    const BoatPackInfo* info = near ? boatPackInfo(slug) : nullptr;
    const int wheel = info ? info->piece("steering_wheel") : -1;
    if (wheel >= 0) {
        const BoatPiece& p = info->pieces[size_t(wheel)];
        const glm::vec3 a = glm::dot(p.axis, p.axis) > 1e-6f ? glm::normalize(p.axis) : glm::vec3(0, 0, 1);
        float far = 0.0f;
        for (const auto& [name, m] : meshes)
            if (name.rfind("steering_wheel@", 0) == 0)
                for (const redline::Vertex& v : m.vertices) {
                    glm::vec3 d = v.position - p.pivot;
                    d -= a * glm::dot(d, a);
                    far = std::max(far, glm::length(d));
                }
        if (far > 0.1f && far < 0.5f) {
            std::lock_guard<std::mutex> lock(g_rimLock);
            g_rims[slug] = far - 0.013f;
        }
    }
    return meshes;
}

float helmWheelRim(const std::string& slug)
{
    std::lock_guard<std::mutex> lock(g_rimLock);
    const auto it = g_rims.find(slug);
    return it == g_rims.end() ? 0.0f : it->second;
}

} // namespace sandbox::water
