#pragma once
// Draws a planet from any distance: a cube blown up into a sphere, each face a
// tree of square patches, split finer the nearer they are. The same patches
// carry you from a dot in the sky to pebbles underfoot. Patches are worked out
// on worker threads and swapped in when their whole family is ready.
#include "Terrain.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <thread>

namespace farwake {

// Threads for building ground.
class Workers {
public:
    explicit Workers(int threads);
    ~Workers();
    void run(std::function<void()> job, bool urgent = false);
    size_t waiting() const;

private:
    void loop();
    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<std::function<void()>> m_jobs;
    std::vector<std::thread> m_threads;
    bool m_stop = false;
};

// A direction from a cube face (0..5) and a place on it (-1..1 each way), and back.
glm::dvec3 cubeToSphere(int face, double u, double v);
int sphereToCube(const glm::dvec3& dir, double& u, double& v);

struct PatchKey {
    int face = 0, level = 0;
    uint32_t x = 0, y = 0;
    uint64_t packed() const { return (uint64_t(face) << 60) | (uint64_t(level) << 54) | (uint64_t(x) << 27) | uint64_t(y); }
};

struct LookLayers { // texture layers for soil and rock, by Planet::soilTexture / rockTexture
    std::array<int, 4> soil{-1, -1, -1, -1};
    std::array<int, 2> rock{-1, -1};
};

class Globe {
public:
    Globe(const Planet& p, Workers& workers, const LookLayers& layers);
    ~Globe();
    const Planet& planet() const { return m_terrain->planet(); }
    const Terrain& terrain() const { return *m_terrain; }
    const Edits& edits() const { return *m_edits; }
    void setEdits(EditsPtr edits); // everything again (loading)
    void addEdit(const Edit& e);   // the ground changes here; nearby patches are rebuilt first
    // Adds the patches to draw. eye: system metres.
    void draw(const glm::dvec3& eye, const Frame& frame, std::vector<redline::MeshInstance>& out);
    bool settled() const { return m_building == 0; } // nothing still on its way
    // Ground height under a point, and the point itself on the ground.
    float heightAt(const glm::dvec3& at) const { return m_terrain->height(planet().up(at), m_edits.get()); }
    glm::dvec3 onGround(const glm::dvec3& at, double over = 0.0) const;
    size_t patchCount() const { return m_patches.size(); }

private:
    struct Built {
        redline::MeshData ground, water;
    };
    struct Patch {
        PatchKey key;
        glm::dvec3 center{0.0}; // from the planet's centre
        double size = 0.0;      // metres along an edge
        glm::vec4 offset{0.0f}; // instance params
        std::unique_ptr<redline::Mesh> ground, water;
        bool ready = false, building = false, stale = false;
        uint64_t used = 0;
        float lowest = 0.0f, highest = 0.0f;
    };
    struct Finished {
        uint64_t key;
        std::shared_ptr<Built> built;
        float lowest, highest;
        uint32_t version;
    };
    Patch& patch(const PatchKey& k);
    void request(Patch& p, bool urgent);
    void visit(const PatchKey& k, const glm::dvec3& eye);
    void show(Patch& p);
    void collect(int most);
    static Built build(const Terrain& t, const Edits& e, const PatchKey& k, const LookLayers& layers, float& lowest, float& highest);

    std::shared_ptr<const Terrain> m_terrain;
    EditsPtr m_edits = std::make_shared<Edits>();
    Workers& m_workers;
    LookLayers m_layers;
    int m_deepest = 10;
    uint32_t m_version = 0;
    std::map<uint64_t, Patch> m_patches;
    std::vector<Patch*> m_shown;
    uint64_t m_frame = 0;
    int m_building = 0;
    struct Inbox {
        std::mutex mutex;
        std::vector<Finished> done;
    };
    std::shared_ptr<Inbox> m_inbox = std::make_shared<Inbox>();
};

} // namespace farwake
