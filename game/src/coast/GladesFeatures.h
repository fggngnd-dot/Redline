#pragma once
// The Neverglades' landmarks (see GladesFeatures.cpp): placed with the
// coast's features, built by Coast::buildForBlock.
#include "coast/CoastFeatures.h"

namespace sandbox::coast {

void placeGladesFeatures(const World& world, std::vector<Feature>& out);
// How far round a feature the ground is filled up to f.ground (0 = none).
float gladesFillRadius(const Feature& f);

void buildAirboatDock(redline::MeshBuilder& mb, const World& world, const Feature& f, bool far);
void buildLookoutTower(redline::MeshBuilder& mb, const World& world, const Feature& f, bool far);
void buildChickee(redline::MeshBuilder& mb, const World& world, const Feature& f, bool far);
void buildMissileSite(redline::MeshBuilder& mb, const World& world, const Feature& f, bool far);

} // namespace sandbox::coast
