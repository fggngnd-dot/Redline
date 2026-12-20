#pragma once
// The gas station kiosk you can walk into (shops S2b): a block building with
// an aluminium storefront, a pair of glass doors that swing out as you come
// up to them, a vinyl tile floor and a drop ceiling of lay-in lights. Inside,
// like a real US c-store: the sales counter along one side wall with the
// tobacco rack behind the clerk, the walk-in coolers along the back wall,
// the coffee bar and an ATM on the other side wall, gondola runs of shelving
// with end caps down the middle, and the ice chest outside by the door.
//
// Everything is in the forecourt's local frame (fuel/Forecourt.h: x along the
// street, the kiosk's front faces +z). The furniture comes from the Blender
// kit (tools/blender/make_kiosk_kit.py -> assets/models/kiosk/kiosk_kit.gltf),
// one node per piece; each piece has its own key so the destruction thread can
// break or burn it on its own.
//
// The storefront panes break like any other window: blasts (by the same
// overpressure model as destruction/GlassSystem), bullets, a car or a body
// through them, and the kiosk catching fire. Plywood goes up a few minutes
// later and new glass after twenty, out of the player's sight. Saved as
// "kiosk_glass site mask seconds".

#include "fuel/Forecourt.h"
#include "WorldMeshes.h"

#include <cstdint>
#include <glm/vec3.hpp>
#include <iosfwd>
#include <redline/Mesh.h>
#include <string>
#include <vector>

namespace sandbox {
class World;
struct FuelSite;
} // namespace sandbox

namespace sandbox::fuel {
class FuelSystem;
}

namespace sandbox::destruction {
struct GlassBreak;
}

namespace sandbox::shops {

// One piece of furniture: a node of the kit, where it stands and which way it faces
// (yaw about +y, 0 = the kit's front toward +z).
struct KioskItem {
    std::string node;
    glm::vec3 local{0.0f};
    float yaw = 0.0f;
    uint64_t key = 0;     // stable per station + slot (save files, the destruction thread)
    redline::Bounds box;  // what it takes up (local), for collision
    bool outside = false; // the ice chest by the door
};

// One storefront pane: an upright rectangle in the glass line (local, normal +z).
struct KioskPane {
    float x0 = 0.0f, x1 = 0.0f, y0 = 0.0f, y1 = 0.0f;
};

struct KioskLayout {
    glm::vec3 shellMin{0.0f}, shellMax{0.0f}; // outside of the walls (fuel kioskMin / kioskMax)
    glm::vec3 inMin{0.0f}, inMax{0.0f};       // the shop floor inside the walls, floor to ceiling
    float glassZ = 0.0f;                      // the storefront's glass line
    float doorX = 0.0f;                       // the middle of the pair of doors
    static constexpr float kDoorHalf = 0.92f; // two 0.92 m leaves
    static constexpr float kDoorTop = 2.13f;
    static constexpr float kTransom = 2.3f;   // the storefront's middle rail
    static constexpr float kCeiling = 3.0f;
    std::vector<KioskItem> items;
    std::vector<KioskPane> panes;
    glm::vec3 customer{0.0f};  // where a customer stands to be served
    glm::vec3 clerk{0.0f};     // where the clerk stands, behind the counter
    glm::vec3 register_{0.0f}; // the till on the counter top
    glm::vec3 staffDoor{0.0f}; // the back-room door, back wall, clerk's side
};

KioskLayout kioskLayout(const FuelSite& site);
KioskLayout kioskLayout(const fuel::ForecourtLayout& L, uint64_t seed);

// Collision (local, like fuel::forecourtColliders): walls with the door gap, the
// storefront, the roof, and each piece of furniture.
void kioskColliders(const KioskLayout& k, std::vector<redline::Bounds>& out);

enum class KioskPart {
    Shell,      // walls, storefront frame, floor, ceiling, roof, fascia and the walk in front
    ShellBurnt, // the same gutted by fire: sooted, ceiling down, nothing lit
    Lights,     // the lay-in ceiling lights, the lit fascia band and the OPEN sign (power on)
    Count
};
redline::MeshData buildKiosk(const FuelSite& site, const KioskLayout& k, KioskPart part);
// One pane of glass, 1 x 1 m (scale it), and the plywood over a broken one.
redline::MeshData buildKioskPane();
redline::MeshData buildKioskBoard();

// The world positions of the customer's spot at the counter and which way they face (yaw).
glm::vec3 kioskCustomerPoint(const World& world, const FuelSite& site, float* yaw = nullptr);

enum class PaneState : uint8_t { Intact = 0, Broken = 1, Boarded = 2 };

struct KioskGlass {
    std::vector<PaneState> panes;
    float brokenFor = 0.0f;
    uint32_t version = 0;
};

// The state of every kiosk's storefront.
class Kiosks {
public:
    explicit Kiosks(const World& world);
    // A charge (kg TNT) at `centre`: panes whose load beats their strength break.
    void blast(const glm::vec3& centre, float tntKg, float reach, std::vector<destruction::GlassBreak>& out);
    // Something through the glass at `point` (bullet ~0, a body or car ~1-2 m).
    int strike(const glm::vec3& point, float radius, const glm::vec3& from, std::vector<destruction::GlassBreak>& out);
    // Fire breaks the lot; plywood and new glass come while nobody's looking.
    void step(float dt, const fuel::FuelSystem& fuel, const glm::vec3& viewer, std::vector<destruction::GlassBreak>& out);
    const KioskGlass& glass(size_t site) const { return m_glass[site]; }
    const KioskLayout& layout(size_t site) const { return m_layouts[site]; }
    size_t size() const { return m_layouts.size(); }
    int brokenPanes() const;
    // The world corners of one pane (the destruction thread's WindowPane).
    WindowPane pane(size_t site, size_t pane) const;

    void save(std::ostream& f) const;
    bool loadLine(const std::string& line);
    void reset();

    static constexpr float kBoardAfter = 180.0f;
    static constexpr float kGlazeAfter = 1200.0f;
    static constexpr float kOutOfSight = 90.0f;

private:
    void breakPane(size_t site, size_t i, const glm::vec3& from, std::vector<destruction::GlassBreak>& out);
    const World& m_world;
    std::vector<KioskLayout> m_layouts;
    std::vector<KioskGlass> m_glass;
};

} // namespace sandbox::shops
