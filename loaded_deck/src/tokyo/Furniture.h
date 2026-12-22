#pragma once
// What stands on the streets: signals, telephone boxes, noodle carts, lanterns,
// bicycles, tram stops. furnish() decides where; StreetThings draws them.
#include "../Kit.h"
#include "Network.h"

#include <redline/Renderer.h>

namespace deck::tokyo {

// Fills the cells' sets, wires and blocks. Before the city is built.
void furnish(City& city, const Network& net);

class StreetThings {
public:
    StreetThings(const City& city, const Network& net, const Kit& kit) : m_city(city), m_net(net), m_kit(kit) {}
    void draw(const glm::vec3& eye, float seconds, float nightLights, std::vector<redline::MeshInstance>& instances, std::vector<redline::LocalLight>& lights) const;

private:
    const City& m_city;
    const Network& m_net;
    const Kit& m_kit;
};

} // namespace deck::tokyo
