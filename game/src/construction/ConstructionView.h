#pragma once
// Draws construction sites (construction/Construction.h) as each stage looks
// on a real job: temporary fence panels with green privacy screen, a roll-off
// dumpster and a porta-john by the gate; the bare dirt pad; footings with
// rebar; a timber frame going up storey by storey (studs at 16 in, joists,
// roof trusses) or a concrete frame for a walk-up; sheathing and house wrap;
// pipe scaffolding with planks and netting; the steel of a gas station's
// canopy; shoring towers under a bridge deck. Meshes are rebuilt when a site
// changes stage (and a few times as a stage gets along).

#include "construction/Construction.h"

#include <map>
#include <memory>
#include <redline/Mesh.h>
#include <redline/MeshBuilder.h>
#include <redline/Renderer.h>
#include <vector>

namespace sandbox { class World; }

namespace sandbox::construction {

class ConstructionView {
public:
    void draw(const ConstructionSystem& system, const World& world, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out,
              std::vector<redline::LocalLight>* lights, bool night);
    void clear() { m_built.clear(); }

    // The site's geometry at its stage (world space): for tests and the view.
    static redline::MeshData siteMesh(const Site& s, const World& world);

private:
    struct Built {
        uint32_t version = 0;
        int step = -1; // progress in eighths, so a stage visibly gets along
        std::unique_ptr<redline::Mesh> mesh;
    };
    std::map<uint32_t, Built> m_built; // by site id
};

} // namespace sandbox::construction
