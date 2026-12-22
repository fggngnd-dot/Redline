#pragma once
// What stands on the streets: signals, telephone boxes, noodle carts, lanterns,
// bicycles, tram stops. furnish() decides where; StreetThings draws them.
#include "../Kit.h"
#include "Network.h"

#include <redline/Renderer.h>

#include <functional>
#include <set>

namespace deck::tokyo {

// Fills the cells' sets, wires and blocks. Before the city is built.
void furnish(City& city, const Network& net);
std::vector<glm::vec2> policeBoxes(const City& city); // once furnished

class StreetThings {
public:
    StreetThings(const City& city, const Network& net, const Kit& kit) : m_city(city), m_net(net), m_kit(kit) {}
    void draw(const glm::vec3& eye, float seconds, float nightLights, std::vector<redline::MeshInstance>& instances, std::vector<redline::LocalLight>& lights) const;

    // What the wind has taken off its spot (Gale.h draws it now), and how a hanging lantern swings.
    std::set<const City::Set*> loose;
    std::function<glm::mat3(const City::Set&)> swing;
    // Things light enough to blow over, by their name in the kit; null for the rest.
    static const char* light(const City::Set& s);

private:
    const City& m_city;
    const Network& m_net;
    const Kit& m_kit;
};

} // namespace deck::tokyo
