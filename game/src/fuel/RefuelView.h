#pragma once
// Draws refuelling (shops S1): the hose and nozzle while they're out of the
// pump, the pump's own screen (sale, gallons, price, grades, the prompts on
// it) the way a real dispenser's display reads, the counter's prepay menu,
// and the fuel gauge beside the minimap (it shows for a few seconds after
// getting in, while filling up, and whenever the tank is below a quarter;
// the low-fuel lamp lights at an eighth).

#include "fuel/Refuel.h"

#include <memory>
#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>
#include <vector>

namespace sandbox {
class Simulation;
}

namespace sandbox::fuel {

class RefuelView {
public:
    RefuelView();
    ~RefuelView();
    void loadHud();

    // The hose and nozzle (world).
    void draw(const Refuel& refuel, const Simulation& sim, std::vector<redline::MeshInstance>& out);
    // The pump screen, the counter, the gauge, prompts and the last sale.
    void drawHud(const Refuel& refuel, const Simulation& sim, redline::Renderer& renderer, glm::ivec2 size, float realTime,
                 bool hidden);
    // Tells FuelView which holster is empty (so the nozzle isn't drawn twice): site, pump, side or -1.
    void holster(const Refuel& refuel, int& site, int& pump, int& side) const;

private:
    void drawGauge(const Tank& tank, const TankSpec& spec, float W, float H, float u, float t, float alpha);
    void drawScreen(const Refuel& refuel, const Simulation& sim, float W, float H, float u, float t);
    void drawCounter(const Refuel& refuel, const Simulation& sim, float W, float H, float u);

    redline::OverlayCanvas m_hud;
    bool m_ready = false;
    std::unique_ptr<redline::Mesh> m_hoseSegment, m_nozzle;
    uint32_t m_gaugeCar = 0;
    float m_gaugeSince = 0.0f; // real time the gauge was last asked for
    float m_lastReal = 0.0f;
};

} // namespace sandbox::fuel
