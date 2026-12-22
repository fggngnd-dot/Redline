#pragma once
// Drawing the city's crews (city/CityServices.h): the garbage carts at the
// kerb and beside the houses, carts being wheeled and tipped into the
// hopper, the orange "no parking: street cleaning" signs, tickets under
// wipers, the sweeper's spinning gutter brooms and its dust, and the cars
// riding on tow trucks' flatbeds (main.cpp draws those with the other cars),
// potholes and their patches, a road crew's cones, hot patch and arrow board,
// the animal control officer's catch pole, ComEdy line trucks' booms, bucket
// and outriggers, the rats, their burrows and the baiter's bait, and the
// building sites' excavators and contractors' trucks (dump bodies, mixer
// drums, boom truck cranes), the medical examiner's cot and body bag, and
// the mail carrier's satchel, and the street vendors' carts.

#include "../Cars.h"
#include "../OneOffCars.h"

#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace sandbox {
class Simulation;
}

namespace sandbox::city {

struct Crew;

class CityView {
public:
    CityView();
    ~CityView();

    // (detail: the full vehicle models held just now.)
    void draw(const Simulation& sim, float blend, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out,
              const OneOffDetail* detail = nullptr);

    // What a crew has out on its truck, for a truck whose model has its own (CarModelData::gear). time: a clock for what spins.
    static GearPose crewGear(const Crew& crew, float time);

    // Cars riding on tow trucks (model, paint pick, where), for the game's own car drawing.
    struct Towed {
        int model = 0;
        uint32_t paint = 0;
        glm::vec3 position{0.0f};
        glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    };
    std::vector<Towed> towedCars(const Simulation& sim, float blend) const;

    // A short notice at the top of the screen ("Parking ticket: $60"), shown whatever the subtitle setting.
    void notice(const std::string& text, float time) { m_notice = text; m_noticeTime = time; }
    void drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, float time, bool hidden) const;
    // In an excavator: its name card over the minimap as he climbs in, then the levers' prompts
    // at the bottom right once he's sat down (pad names when the pad's in use).
    void drawExcavatorHud(redline::OverlayCanvas& hud, glm::ivec2 size, const Simulation& sim, bool pad, bool hidden) const;

    float boomUp = 0.0f; // (--boom-up F: the player's line truck drawn with its boom this far up, 0..1)
    float cartDistance = 110.0f, signDistance = 140.0f;

private:
    std::unique_ptr<redline::Mesh> m_cart[3][2]; // colour, lid shut / open
    std::unordered_map<int, std::vector<std::unique_ptr<redline::Mesh>>> m_booms; // modelled line trucks' booms, by model
    std::string m_notice;
    float m_noticeTime = -100.0f;
    std::unique_ptr<redline::Mesh> m_sign, m_ticket, m_broom, m_dust;
    std::unique_ptr<redline::Mesh> m_cone, m_hole, m_patch, m_fill, m_arrow, m_pole;
    std::unique_ptr<redline::Mesh> m_turret, m_boomLower, m_boomUpper, m_bucket, m_outrigger, m_rat, m_burrow, m_bait;
    float potholeDistance = 120.0f;
    // Building sites: the excavator, the contractors' trucks' moving parts.
    void buildSiteMeshes();
    void drawSites(const Simulation& sim, float blend, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out);
    std::unique_ptr<redline::Mesh> m_exTracks, m_exHouse, m_exBoom, m_exStick, m_exBucket, m_dirt;
    std::unique_ptr<redline::Mesh> m_exShoesTop, m_exShoesBottom, m_exDoor, m_exRamBarrel, m_exRamRod, m_exPin;
    std::unique_ptr<redline::Mesh> m_dumpBody, m_dumpLoad, m_drum, m_chute, m_craneTurret, m_craneBoom, m_hook, m_rope, m_liftLoad;
    std::unordered_map<uint32_t, float> m_drumAngle; // by traffic agent id
    // The medical examiner's cot and body bag; the mail carrier's satchel.
    std::unique_ptr<redline::Mesh> m_cot, m_bodyBag, m_satchel;
    std::unique_ptr<redline::Mesh> m_busRed, m_busAmber, m_stopArm, m_armLamp;
    std::unique_ptr<redline::Mesh> m_trailer, m_trailerGate, m_mower, m_trimmer, m_blower;
    std::unique_ptr<redline::Mesh> m_rake, m_leafBag, m_leafPile, m_leafBits; // autumn S11 fall cleanups
    void buildYardMeshes();
    // Snow Command (SnowPlowView.cpp): the spreader's spinner and salt, snow off the blade, kerb ridges.
    void buildWinterMeshes();
    void drawWinter(const Simulation& sim, float blend, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out);
    std::unique_ptr<redline::Mesh> m_spinner, m_snowPuff, m_saltGrain, m_saltBeet, m_berm[3];
    std::unique_ptr<redline::Mesh> m_banSign, m_routeSign, m_dibs[7]; // (m_dibs[2] unused: the cone)
    std::unordered_map<uint64_t, std::vector<ParkedSlot>> m_slotCache; // parked-car slots by block (dibs)
    void drawBusesAndYards(const Simulation& sim, float blend, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out);
    // Street vendors: the carts, the tamale man's cooler, the umbrellas, the StreetWiser seller's bag.
    void buildVendorMeshes();
    void drawVendors(const Simulation& sim, float blend, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out);
    // TV news (NewsView.cpp): the live trucks' masts and dishes, the camera on its tripod, the helicopter.
    void buildNewsMeshes();
    void drawNews(const Simulation& sim, float blend, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out);
    std::unique_ptr<redline::Mesh> m_mast[7], m_mastHead, m_satDish, m_tripod, m_tripodCamera, m_cameraLight;
    std::unique_ptr<redline::Mesh> m_newsHeli[4], m_newsRotor, m_newsTail, m_newsRed, m_newsGreen, m_newsWhite;
    std::unique_ptr<redline::Mesh> m_paletaCart, m_eloteCart, m_hotDogCart, m_cooler, m_umbrellaElote, m_umbrellaDog, m_umbrellaShut, m_paperBag;
    float m_lastTime = 0.0f;
};

} // namespace sandbox::city
