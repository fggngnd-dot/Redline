#pragma once
// The buildings with lifts and walkable floors (Sentinel Tower, Marina Towers):
// one place for the game to find them all.

#include "buildings/WheeliesTower.h"

#include <vector>

namespace sandbox::buildings {

// Every building in this world that has lifts (layouts live as long as the world).
std::vector<const TowerLayout*> liftBuildings(const World& world);
// Is a point inside one of them, up off the street? (Keeps the city detailed round you.)
bool upInBuilding(const World& world, const glm::vec3& p);
// Chunk geometry and physics, in the landmark's anchor block / chunk.
void buildBuildingInteriors(redline::MeshBuilder& mb, const World& world, const LandmarkPlacement& site);
void buildingColliders(const World& world, int chunkX, int chunkZ, std::vector<redline::Bounds>& out);

} // namespace sandbox::buildings
