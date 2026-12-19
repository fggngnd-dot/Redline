#pragma once
// Draws the hero structures (HeroSystem.h): the smokestacks and water towers
// standing (the plant's are part of the city), each piece of a collapse as it
// plays, and the heap left after.

#include "destruction/HeroSystem.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <array>
#include <map>
#include <memory>
#include <vector>

namespace sandbox::destruction {

class HeroView {
public:
    void draw(const HeroSystem& system, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out);
    void clear();

    // A piece's geometry about its centre (tests: no renderer needed).
    static redline::MeshData pieceMesh(const HeroPiece& p);
    // The heap a collapse leaves, in the site's frame.
    static redline::MeshData ruinMesh(const HeroBake& bake);

private:
    std::array<std::unique_ptr<redline::Mesh>, size_t(HeroKind::Count)> m_intact;
    std::array<std::vector<std::unique_ptr<redline::Mesh>>, size_t(HeroKind::Count)> m_pieces;
    std::array<std::unique_ptr<redline::Mesh>, size_t(HeroKind::Count)> m_ruin;
};

} // namespace sandbox::destruction
