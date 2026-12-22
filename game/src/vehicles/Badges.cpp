#include "Badges.h"

#include "../MeshPack.h"

#include <redline/Log.h>
#include <redline/Textures.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>

namespace sandbox::badges {

namespace {

struct Pack {
    std::map<std::string, redline::MeshData> meshes;
};

std::mutex gLock;
std::map<std::string, Pack, std::less<>> gPacks;

std::string lower(std::string_view s)
{
    std::string o(s);
    for (char& c : o)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return o;
}

const Pack& load(std::string_view make)
{
    auto it = gPacks.find(make);
    if (it != gPacks.end())
        return it->second;
    Pack& p = gPacks[std::string(make)];
    const std::string path = redline::assetPath("cars/badges/" + std::string(make) + ".badges");
    std::ifstream f(path, std::ios::binary);
    if (!f)
        return p;
    char magic[8];
    uint32_t count = 0;
    if (!f.read(magic, 8) || std::memcmp(magic, "RLBADGE2", 8) != 0 || !f.read(reinterpret_cast<char*>(&count), 4) ||
        count > 512) {
        redline::log::warn("Badge pack " + path + " is not an RLBADGE2 pack");
        return p;
    }
    for (uint32_t k = 0; k < count; ++k) {
        std::string name;
        redline::MeshData m;
        if (!meshpack::readPackMesh(f, name, m)) {
            redline::log::warn("Badge pack " + path + " is cut short");
            break;
        }
        p.meshes.emplace(std::move(name), std::move(m));
    }
    return p;
}

} // namespace

const char* eraOf(int year)
{
    return year < 1946 ? "classic" : year < 1970 ? "chrome" : year < 1990 ? "plastic" : year < 2015 ? "jewel" : "flat";
}

const redline::MeshData* mesh(std::string_view make, int year, Kind kind, std::string_view text)
{
    std::lock_guard<std::mutex> g(gLock);
    const Pack& p = load(make);
    if (kind == Kind::Word) {
        const std::string want = lower(text);
        const redline::MeshData* best = nullptr;
        int bestGap = 1 << 30;
        for (const auto& [name, m] : p.meshes) {
            // word-<year>-<text>
            if (name.rfind("word-", 0) != 0 || name.size() < 11 || lower(name.substr(10)) != want)
                continue;
            const int gap = std::abs(std::atoi(name.c_str() + 5) - year);
            if (gap < bestGap)
                bestGap = gap, best = &m;
        }
        return best;
    }
    static const char* kEras[] = {"classic", "chrome", "plastic", "jewel", "flat"};
    const std::string prefix = (kind == Kind::Cap || kind == Kind::Hub) ? "cap-" : "badge-";
    const std::string want = eraOf(year);
    int at = 0;
    for (int i = 0; i < 5; ++i)
        if (want == kEras[i])
            at = i;
    // The era asked for, else the nearest one the make had (a make founded in 1994 has no chrome era).
    for (int d = 0; d < 5; ++d)
        for (int s : {-1, 1}) {
            const int i = at + s * d;
            if (i < 0 || i > 4)
                continue;
            auto it = p.meshes.find(prefix + kEras[i]);
            if (it != p.meshes.end())
                return &it->second;
        }
    return nullptr;
}

bool append(redline::MeshData& dst, std::string_view make, int year, Kind kind, const glm::vec3& centre,
            const glm::vec3& normal, const glm::vec3& up, float width, std::string_view text, const glm::vec3& paint)
{
    const redline::MeshData* src = mesh(make, year, kind, text);
    if (!src || glm::length(normal) < 1e-6f)
        return false;
    const glm::vec3 n = glm::normalize(normal);
    glm::vec3 u = up - n * glm::dot(up, n);
    if (glm::length(u) < 1e-6f)
        u = std::abs(n.y) < 0.9f ? glm::vec3(0, 1, 0) - n * n.y : glm::vec3(0, 0, 1) - n * n.z;
    u = glm::normalize(u);
    const glm::vec3 r = glm::cross(u, n); // to the right as you face the badge
    const uint32_t base = uint32_t(dst.vertices.size());
    dst.vertices.reserve(dst.vertices.size() + src->vertices.size());
    for (redline::Vertex v : src->vertices) {
        const glm::vec3 p = v.position * width;
        v.position = centre + r * p.x + u * p.y + n * p.z;
        v.normal = glm::normalize(r * v.normal.x + u * v.normal.y + n * v.normal.z);
        if (int(v.material + 0.5f) == int(redline::Material::Paint))
            v.color = paint;
        dst.bounds.include(v.position);
        dst.vertices.push_back(v);
    }
    dst.indices.reserve(dst.indices.size() + src->indices.size());
    for (uint32_t i : src->indices)
        dst.indices.push_back(base + i);
    return true;
}

std::vector<std::string> makes()
{
    std::vector<std::string> out;
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(redline::assetPath("cars/badges"), ec))
        if (e.path().extension() == ".badges")
            out.push_back(e.path().stem().string());
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> names(std::string_view make)
{
    std::lock_guard<std::mutex> g(gLock);
    std::vector<std::string> out;
    for (const auto& [name, m] : load(make).meshes)
        out.push_back(name);
    return out;
}

} // namespace sandbox::badges
