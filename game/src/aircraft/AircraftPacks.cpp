#include "aircraft/AircraftPacks.h"

#include "aircraft/Aircraft.h"
#include "OneOffCars.h"

#include <redline/Log.h>
#include <redline/Textures.h>

#include <fstream>
#include <mutex>
#include <sstream>

namespace sandbox::aircraft {

namespace {

std::string packFile(const std::string& slug, const std::string& name) { return vehicleAssetPath(slug + "/" + name); }

std::unique_ptr<AirPackInfo> readInfo(const std::string& slug)
{
    std::ifstream f(packFile(slug, slug + ".air"));
    if (!f)
        return nullptr;
    auto info = std::make_unique<AirPackInfo>();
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
        } else if (what == "ground") {
            s >> info->noseUpDeg >> info->wheelRadius;
            info->mainWheel = v3(s);
        } else if (what == "piece") {
            AirPiece p;
            std::string kind;
            s >> p.name >> p.parent;
            p.pivot = v3(s);
            p.axis = v3(s);
            s >> kind;
            if (kind == "turn") {
                p.kind = AirPiece::Kind::Turn;
                s >> p.lo >> p.hi;
            } else if (kind == "spin") {
                p.kind = AirPiece::Kind::Spin;
            } else if (kind == "slide") {
                p.kind = AirPiece::Kind::Slide;
                p.slide = v3(s);
            } else if (kind == "path") {
                p.kind = AirPiece::Kind::Path;
                glm::vec3 q;
                while (s >> q.x >> q.y >> q.z)
                    p.path.push_back(q);
            }
            info->pieces.push_back(std::move(p));
        } else if (what == "point") {
            std::string n;
            s >> n;
            info->points[n] = v3(s);
        } else if (what == "skin") {
            int k = -1;
            s >> k;
            if (k >= 0 && k < 3)
                s >> info->skins[k].color >> info->skins[k].normal >> info->skins[k].orm;
        } else if (what == "cabin") {
            info->hasCabin = true;
            s >> info->cabinHalfWidth >> info->cabinLoY >> info->cabinHiY >> info->cabinLoZ >> info->cabinHiZ;
        }
    }
    // Parents by index (the body is -1); a parent listed after its child is fine.
    for (AirPiece& p : info->pieces)
        p.parentIndex = p.parent == "body" ? -1 : info->piece(p.parent);
    return info;
}

std::mutex g_infoLock;
std::map<std::string, std::unique_ptr<AirPackInfo>>& infos()
{
    static std::map<std::string, std::unique_ptr<AirPackInfo>> m;
    return m;
}

AirPackInfo* infoFor(const std::string& slug)
{
    std::lock_guard<std::mutex> lock(g_infoLock);
    auto& m = infos();
    auto it = m.find(slug);
    if (it == m.end())
        it = m.emplace(slug, readInfo(slug)).first;
    return it->second.get();
}

} // namespace

const AirPackInfo* airPackInfo(const std::string& slug) { return infoFor(slug); }

void registerAircraftTextures(redline::TextureLibrary& lib)
{
    for (const AircraftDesign& d : aircraftCatalogue()) {
        AirPackInfo* info = infoFor(d.slug);
        if (!info)
            continue;
        for (int k = 0; k < 3; ++k) {
            AirPackInfo::Skin& s = info->skins[k];
            if (s.color.empty() || s.color == "-")
                continue;
            redline::TextureLayerDesc t;
            t.name = "aircraft/" + d.slug + "/skin_" + char('a' + k);
            t.albedo = packFile(d.slug, s.color);
            if (s.normal != "-")
                t.normal = packFile(d.slug, s.normal);
            if (s.orm != "-")
                t.arm = packFile(d.slug, s.orm); // glTF's occlusion / roughness / metal = the engine's ARM
            t.tileMetres = 1.0f;
            s.layer = lib.add(t);
            if (s.layer < 0)
                redline::log::warn("No texture layer left for the " + d.name + "'s paint");
        }
    }
}

std::vector<std::pair<std::string, redline::MeshData>> readAirPack(const std::string& slug, bool near)
{
    auto pack = readOneOffPack(packFile(slug, slug + (near ? ".near.airpack" : ".airpack")));
    const AirPackInfo* info = infoFor(slug);
    for (auto& e : pack)
        for (redline::Vertex& v : e.second.vertices)
            if (v.material >= 200.0f) {
                const int k = int(v.material) - 200;
                v.material = float(redline::Material::Plain);
                v.layer = info && k >= 0 && k < 3 ? float(info->skins[k].layer) : -1.0f;
                if (v.layer < 0.0f) // no layer (out of room): the paint's deep blue rather than white
                    v.color = {0.05f, 0.06f, 0.16f};
            }
    return pack;
}

} // namespace sandbox::aircraft
