#include "DoorCuts.h"

#include <glm/common.hpp>
#include <glm/vector_relational.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <future>
#include <mutex>
#include <unordered_map>

namespace sandbox {

namespace {

std::mutex g_lock;
std::unordered_map<int, std::shared_ptr<const DoorCut>> g_cuts;
std::atomic<int> g_generation{0};
std::unordered_map<int, int> g_asked;              // model -> the packVersion a cut was sent for
std::vector<std::future<void>> g_jobs;             // (kept until done: a future from std::async waits when dropped)

// Points of the full pack, each tagged with its panel (-1 = the rest), in a hash grid.
struct Cloud {
    float cell = 0.03f;
    std::unordered_map<uint64_t, std::vector<std::pair<glm::vec3, int8_t>>> cells;
    static uint64_t key(int x, int y, int z)
    {
        return (uint64_t(uint32_t(x) & 0x1fffffu) << 42) | (uint64_t(uint32_t(y) & 0x1fffffu) << 21) | uint64_t(uint32_t(z) & 0x1fffffu);
    }
    void add(const glm::vec3& p, int8_t tag)
    {
        const glm::ivec3 c = glm::ivec3(glm::floor(p / cell));
        cells[key(c.x, c.y, c.z)].push_back({p, tag});
    }
    // The tag of the nearest point within one cell's reach, or -2 if none is that close.
    int nearest(const glm::vec3& p) const
    {
        const glm::ivec3 c = glm::ivec3(glm::floor(p / cell));
        float best = cell * cell;
        int tag = -2;
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy)
                for (int dz = -1; dz <= 1; ++dz) {
                    const auto it = cells.find(key(c.x + dx, c.y + dy, c.z + dz));
                    if (it == cells.end())
                        continue;
                    for (const auto& [q, t] : it->second) {
                        const glm::vec3 d = q - p;
                        const float d2 = glm::dot(d, d);
                        if (d2 < best) {
                            best = d2;
                            tag = t;
                        }
                    }
                }
        return tag;
    }
};

bool startsWith(const std::string& s, const char* p)
{
    const size_t n = std::char_traits<char>::length(p);
    return s.size() >= n && s.compare(0, n, p) == 0;
}

} // namespace

DoorCutSource doorCutSource(int model, const CarModelData& md)
{
    DoorCutSource s;
    s.model = model;
    s.packVersion = md.packVersion;
    const redline::MeshData* meshes[3] = {&md.body, &md.glass, &md.bodyFar};
    for (int v = 0; v < 3; ++v) {
        const redline::MeshData& m = *meshes[v];
        s.points[size_t(v)].reserve(m.indices.size());
        for (uint32_t i : m.indices)
            s.points[size_t(v)].push_back(m.vertices[i].position + m.origin);
    }
    for (const PiecePart& p : md.parts) {
        s.partNames.push_back(p.name);
        s.partParent.push_back(p.parent);
        s.partDriver.push_back(p.driver);
        s.partWhich.push_back(p.which);
        const int panel = p.driver == PieceDriver::Door && p.which >= 0 && p.which < 4 ? 2 + p.which
                          : p.driver == PieceDriver::Hood                              ? 0
                          : p.driver == PieceDriver::Trunk                             ? 1
                                                                                       : -1;
        if (panel >= 0 && s.hinge[size_t(panel)].piece.empty()) {
            s.hinge[size_t(panel)].piece = p.name;
            s.hinge[size_t(panel)].pivot = p.pivot;
            s.hinge[size_t(panel)].axis = p.axis;
            s.hinge[size_t(panel)].degrees = p.degrees;
        }
    }
    if (md.parts.empty() && md.oneOff) {
        // A Collection one-off: its panels by name, each only if it has a hinge (as OneOffDetail::upload: hinges
        // are measured on the left, the right side is their mirror image; a two-door car's are "door_left/right").
        s.collection = true;
        struct Named { const char* name; const char* hinge; PieceDriver driver; int which; };
        static const Named kNamed[] = {
            {"door_front_left", "door_front", PieceDriver::Door, 0}, {"door_front_right", "door_front", PieceDriver::Door, 1},
            {"door_rear_left", "door_rear", PieceDriver::Door, 2},   {"door_rear_right", "door_rear", PieceDriver::Door, 3},
            {"door_left", "door", PieceDriver::Door, 0},             {"door_right", "door", PieceDriver::Door, 1},
            {"hood", "hood", PieceDriver::Hood, -1},                 {"trunk", "trunk", PieceDriver::Trunk, -1},
        };
        for (const Named& n : kNamed)
            for (const PieceHinge& h : md.hinges) {
                if (h.piece != n.hinge)
                    continue;
                const bool right = n.driver == PieceDriver::Door && (n.which & 1) != 0;
                const int panel = n.driver == PieceDriver::Door ? 2 + n.which : n.driver == PieceDriver::Hood ? 0 : 1;
                s.partNames.push_back(n.name);
                s.partParent.push_back(-1);
                s.partDriver.push_back(n.driver);
                s.partWhich.push_back(n.which);
                PieceHinge& out = s.hinge[size_t(panel)];
                if (out.piece.empty()) {
                    out = h;
                    out.piece = n.name;
                    if (right) {
                        out.pivot = glm::vec3(-h.pivot.x, h.pivot.y, h.pivot.z);
                        out.axis = glm::vec3(h.axis.x, -h.axis.y, -h.axis.z);
                        out.slide = glm::vec3(-h.slide.x, h.slide.y, h.slide.z);
                    }
                    out.axis = glm::normalize(out.axis);
                }
                break;
            }
    }
    return s;
}

bool doorCutWanted(const CarModelData& md)
{
    return !md.nearPack.empty() && !md.body.indices.empty() && (!md.parts.empty() || (md.oneOff && !md.hinges.empty()));
}

int doorPanelOf(const DoorCutSource& src, const std::string& piece)
{
    const std::string part = startsWith(piece, "glass_") ? piece.substr(6) : piece;
    for (size_t i = 0; i < src.partNames.size(); ++i) {
        if (src.partNames[i] != part)
            continue;
        int p = int(i);
        for (int guard = 0; p >= 0 && size_t(p) < src.partNames.size() && guard < 8; ++guard) {
            const PieceDriver d = src.partDriver[size_t(p)];
            if (d == PieceDriver::Door && src.partWhich[size_t(p)] >= 0 && src.partWhich[size_t(p)] < 4)
                return 2 + src.partWhich[size_t(p)];
            if (d == PieceDriver::Hood)
                return 0;
            if (d == PieceDriver::Trunk)
                return 1;
            p = src.partParent[size_t(p)];
        }
        return -1;
    }
    return -1;
}

void makeDoorCut(const DoorCutSource& src, const std::vector<std::pair<std::string, redline::MeshData>>& full)
{
    if (src.model < 0 || src.partNames.empty() || full.empty())
        return;
    // Each piece's panel: the door, hood or trunk it hangs from (a door's window rides on its door).
    auto panelOf = [&](int i) {
        for (int guard = 0; i >= 0 && size_t(i) < src.partNames.size() && guard < 8; ++guard) {
            const PieceDriver d = src.partDriver[size_t(i)];
            if (d == PieceDriver::Door && src.partWhich[size_t(i)] >= 0 && src.partWhich[size_t(i)] < 4)
                return 2 + src.partWhich[size_t(i)];
            if (d == PieceDriver::Hood)
                return 0;
            if (d == PieceDriver::Trunk)
                return 1;
            i = src.partParent[size_t(i)];
        }
        return -1;
    };
    auto cut = std::make_shared<DoorCut>();
    cut->packVersion = src.packVersion;
    cut->collection = src.collection;
    cut->hinge = src.hinge;
    for (size_t i = 0; i < src.partNames.size(); ++i) {
        const PieceDriver d = src.partDriver[i];
        const int panel = d == PieceDriver::Door && src.partWhich[i] >= 0 && src.partWhich[i] < 4 ? 2 + src.partWhich[i]
                          : d == PieceDriver::Hood                                                   ? 0
                          : d == PieceDriver::Trunk                                                  ? 1
                                                                                                     : -1;
        if (panel >= 0 && cut->part[size_t(panel)] < 0)
            cut->part[size_t(panel)] = int(i);
    }
    if (std::none_of(cut->part.begin(), cut->part.end(), [](int p) { return p >= 0; }))
        return;
    // The full pack's surface: corners and triangle middles (a big flat panel has few corners), tagged.
    // Each panel's own box in the full pack (with what rides on it), grown 3 cm: nothing past it is matched to it.
    glm::vec3 lo[6], hi[6];
    for (int k = 0; k < 6; ++k)
        lo[k] = glm::vec3(1e9f), hi[k] = glm::vec3(-1e9f);
    Cloud fine, coarse;
    fine.cell = 0.03f;   // the light body is the same surface thinned: within a few mm of it
    coarse.cell = 0.07f; // the far body's corners are merged within a few cm
    for (const auto& [name, m] : full) {
        if (startsWith(name, "wheel") || startsWith(name, "brake"))
            continue; // (in the wheel's own frame)
        const std::string part = startsWith(name, "glass_") ? name.substr(6) : name;
        int tag = -1;
        for (size_t i = 0; i < src.partNames.size(); ++i)
            if (src.partNames[i] == part) {
                tag = panelOf(int(i));
                break;
            }
        for (const redline::Vertex& v : m.vertices) {
            fine.add(v.position + m.origin, int8_t(tag));
            if (tag >= 0) {
                lo[tag] = glm::min(lo[tag], v.position + m.origin);
                hi[tag] = glm::max(hi[tag], v.position + m.origin);
            }
        }
        for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
            const glm::vec3 c = (m.vertices[m.indices[i]].position + m.vertices[m.indices[i + 1]].position + m.vertices[m.indices[i + 2]].position) / 3.0f + m.origin;
            fine.add(c, int8_t(tag));
            if (i % 9 == 0)
                coarse.add(c, int8_t(tag));
        }
        for (size_t k = 0; k < m.vertices.size(); k += 3)
            coarse.add(m.vertices[k].position + m.origin, int8_t(tag));
    }
    for (int v = 0; v < 3; ++v) {
        const std::vector<glm::vec3>& P = src.points[size_t(v)];
        const Cloud& cloud = v == 2 ? coarse : fine;
        std::vector<int8_t>& out = cut->panel[size_t(v)];
        out.assign(P.size() / 3, -1);
        for (size_t t = 0; t < out.size(); ++t) {
            // A triangle goes with a panel only when its middle and all three corners are nearest that panel's
            // surface: one that spans the shut line stays with the body.
            const glm::vec3 c = (P[t * 3] + P[t * 3 + 1] + P[t * 3 + 2]) / 3.0f;
            const int mid = cloud.nearest(c);
            if (mid < 0)
                continue;
            bool all = true;
            for (int k = 0; k < 3 && all; ++k) {
                const int corner = cloud.nearest(P[t * 3 + size_t(k)]);
                all = corner == mid || corner == -2; // (a corner past the reach: a long thin triangle's tip)
            }
            const float grow = v == 2 ? 0.06f : 0.03f;
            for (int k = 0; k < 3 && all; ++k) {
                const glm::vec3& q = P[t * 3 + size_t(k)];
                all = glm::all(glm::greaterThanEqual(q, lo[mid] - grow)) && glm::all(glm::lessThanEqual(q, hi[mid] + grow));
            }
            if (all)
                out[t] = int8_t(mid);
        }
    }
    cut->generation = ++g_generation;
    std::lock_guard<std::mutex> guard(g_lock);
    g_cuts[src.model] = std::move(cut);
}

std::vector<std::pair<std::string, redline::MeshData>> readOneOffPack(const std::string& path); // (OneOffCars.cpp)

void requestDoorCut(int model, const CarModelData& md)
{
    if (!doorCutWanted(md))
        return;
    {
        std::lock_guard<std::mutex> guard(g_lock);
        const auto it = g_cuts.find(model);
        if (it != g_cuts.end() && it->second->packVersion == md.packVersion)
            return;
        const auto asked = g_asked.find(model);
        if (asked != g_asked.end() && asked->second == md.packVersion)
            return;
        g_jobs.erase(std::remove_if(g_jobs.begin(), g_jobs.end(),
                                    [](std::future<void>& f) { return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }),
                     g_jobs.end());
        // One match at a time, asked again later: a blast among eight parked cars asked for eight at once, eight
        // near packs read on a four-core machine while their corners were copied here, and the frame starved
        // (the blast-among-eight check: 66 ms drawing the damage). Its generic panels stand meanwhile.
        if (!g_jobs.empty())
            return;
        g_asked[model] = md.packVersion;
    }
    DoorCutSource source = doorCutSource(model, md);
    std::future<void> job = std::async(std::launch::async, [path = md.nearPack, source = std::move(source)]() {
        makeDoorCut(source, readOneOffPack(path));
    });
    std::lock_guard<std::mutex> guard(g_lock);
    g_jobs.push_back(std::move(job));
}

std::shared_ptr<const DoorCut> doorCut(int model)
{
    std::lock_guard<std::mutex> guard(g_lock);
    const auto it = g_cuts.find(model);
    return it == g_cuts.end() ? nullptr : it->second;
}

} // namespace sandbox
