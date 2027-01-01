#include "buildings/Buildings.h"
#include "buildings/ClassicTowers.h"

#include "buildings/MarinaPity.h"

#include <cmath>

namespace sandbox::buildings {

std::vector<const TowerLayout*> liftBuildings(const World& world)
{
    std::vector<const TowerLayout*> out;
    if (wheeliesPlacement(world))
        out.push_back(&wheeliesLayout(world));
    if (marinaPlacement(world))
        out.push_back(&marinaLayout(world));
    for (LandmarkId id : {LandmarkId::HandcuffTower, LandmarkId::TribulationTower, LandmarkId::WrigglyBuilding})
        if (classicPlacement(world, id))
            out.push_back(&classicLayout(world, id));
    return out;
}

bool upInBuilding(const World& world, const glm::vec3& p)
{
    for (const TowerLayout* L : liftBuildings(world)) {
        const glm::vec2 d{p.x - L->frame.centre.x, p.z - L->frame.centre.y};
        if (std::abs(d.x) < L->halfExtent.x + 2.0f && std::abs(d.y) < L->halfExtent.y + 2.0f && p.y > L->frame.base + 6.0f)
            return true;
    }
    return false;
}

void buildBuildingInteriors(redline::MeshBuilder& mb, const World& world, const LandmarkPlacement& site)
{
    if (site.id == LandmarkId::WheeliesTower)
        buildWheeliesInteriors(mb, world, site);
    else if (site.id == LandmarkId::MarinaPity)
        buildMarinaInteriors(mb, world, site);
    else if (isClassicTower(site.id))
        buildClassicStoreys(mb, world, site);
}

void buildingColliders(const World& world, int chunkX, int chunkZ, std::vector<redline::Bounds>& out)
{
    const int per = world.settings().blocksPerChunk;
    for (const LandmarkPlacement& l : world.landmarks()) {
        if (l.anchorX / per != chunkX || l.anchorZ / per != chunkZ)
            continue;
        if (l.id == LandmarkId::WheeliesTower)
            wheeliesColliders(world, out);
        else if (l.id == LandmarkId::MarinaPity)
            marinaColliders(world, out);
        else if (isClassicTower(l.id))
            classicColliders(world, l.id, out);
    }
}

} // namespace sandbox::buildings
