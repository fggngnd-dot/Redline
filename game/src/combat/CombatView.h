#pragma once
// Everything about fighting that you see, hear and touch: reads the mouse
// and keys into CombatInput (with the weapon wheel), draws the weapons in
// the player's hands, muzzle flashes, tracers, sparks, dust, glass, spent
// cases, bullet holes in walls and cars, the range dummies, and the HUD
// (crosshair, hit marker, ammo, the wheel), and plays the gun sounds.
//
// The simulation (Combat) knows none of this.

#include "Combat.h"
#include "GunEffects.h"
#include "GunAudio.h"
#include "WeaponMeshes.h"

#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>
#include <redline/Skinning.h>
#include <redline/physics/Vehicle.h>

#include <deque>
#include <map>
#include <memory>
#include <random>
#include <unordered_map>
#include <vector>

namespace redline {
class MeshBuilder;
class Window;
namespace audio { class AudioDevice; }
} // namespace redline

namespace sandbox {
class Simulation;
}

namespace sandbox::combat {

class CombatView {
public:
    CombatView(const redline::physics::HumanoidRig& rig, redline::audio::AudioDevice& audio);
    // The renderer's bone palette: range dummies are bent on the GPU (CPU skinning when null).
    std::vector<glm::vec4>* bonePalette = nullptr;
    ~CombatView();

    // Bakes the HUD font into the renderer's overlay image (once).
    void loadHud(redline::Renderer& renderer);

    // Reads the controls for this frame. `onFoot`: walking (not flying, not
    // driving). While the weapon wheel is open, wheelOpen() is true: slow
    // the game down and keep the mouse off the camera.
    CombatInput readInput(const redline::Window& window, const Combat& combat, bool onFoot, bool driving,
                          const glm::vec3& cameraPos, const glm::vec3& cameraDir);
    bool wheelOpen() const { return m_wheelOpen; }
    // Is R (reload) taken by the weapon in hand? Then R doesn't ragdoll.
    static bool reloadKeyTaken(const Combat& combat) { return usesAmmo(combat.current()); }
    // G sets off sticky charges while any are placed (else it drops a test prop).
    static bool detonateKeyTaken(const Combat& combat) { return combat.stickiesPlaced() > 0; }

    // After the simulation has stepped: turns this frame's shots and hits
    // into effects and sounds. Returns the recoil kick for the camera
    // (degrees: x up, y right).
    glm::vec2 update(Simulation& sim, float dt, const glm::vec3& viewPos, const glm::vec3& viewRight);

    // Wet roads (weather W3): spray thrown up behind a tyre rolling through
    // water. `water` 0..1 (a wet road .. a running film / puddles); call each
    // frame per wheel on the ground. Leaves room in the particle budget for gunfights.
    void tyreSpray(const glm::vec3& contact, const glm::vec3& carVelocity, float water, float dt);
    // Winter (S2): what a tyre throws up off a snowy road. Slush: heavy grey-brown
    // clumps and spatter that fly in an arc and land; loose snow: a fine white
    // powder that hangs and drifts. `spin` = m/s the tread is slipping (a
    // spinning wheel throws a rooster tail back, a locked one plows a little
    // ahead). Call each frame per wheel on the ground.
    void wheelThrow(const glm::vec3& contact, const glm::vec3& carVelocity, const glm::vec3& wheelForward, float slush,
                    float snow, float spin, float dt);
    // Boats (water milestone 6): the sheet of spray a hull throws off where it meets the water,
    // flung out and back to one side (`outward`, world, flat) at `speed` m/s; call each frame per side.
    // A hydrant sheared off its flange: the city main (~4-5 bar) drives a
    // column of water about 8-10 m straight up out of the stub, breaking up
    // into drops that rain back over a few metres round it. Call each frame.
    void hydrantGeyser(const glm::vec3& stub, float dt);
    void bowSpray(const glm::vec3& root, const glm::vec3& outward, const glm::vec3& boatVelocity, float strength, float dt);
    // A splash: something hitting the water (a hull slamming down, a body going in). `strength` ~ 0.3..3.
    void waterSplash(const glm::vec3& at, const glm::vec3& velocity, float strength);
    // A tyre's bad moment (vehicle V1): a blowout's puff of rubber dust and
    // shreds, strips of tread flung off a shredding flat, a kerb hit's dust.
    void tyreEvent(const redline::physics::TyreEvent& e);
    // A bare rim grinding along the road: a stream of sparks off the back of
    // the contact patch. Call each frame per sparking wheel.
    void rimSparks(const glm::vec3& contact, const glm::vec3& carVelocity, bool digging, float dt);

    // Adds everything to draw.
    void draw(const Simulation& sim, float blend, const glm::vec3& viewPos, const glm::vec3& viewForward,
              std::vector<redline::MeshInstance>& out);

    // Fills renderer.overlay with the HUD.
    void drawHud(redline::Renderer& renderer, glm::ivec2 size, const Simulation& sim, bool flying, float fovY);
    // The HUD canvas (after drawHud, other views can add to it this frame).
    redline::OverlayCanvas& hud() { return m_hud; }

    // Its gun sounds (the game sets GunAudio::tailAt).
    GunAudio& audio() { return m_audio; }

private:
    struct Particle {
        glm::vec3 position{0.0f}, velocity{0.0f};
        glm::vec3 color{1.0f};
        float size = 0.02f, grow = 0.0f;
        float life = 0.0f, maxLife = 1.0f;
        float gravity = 9.81f;
        float drag = 0.0f;
        float stretch = 0.0f; // > 0: drawn as a streak along its velocity (sparks, tracers)
        bool glow = false;
        bool bounce = false;
        float floor = -1e9f;
    };
    struct Decal {
        glm::vec3 position{0.0f}, normal{0.0f, 1.0f, 0.0f};
        float size = 1.0f;
        float spin = 0.0f;
        glm::vec3 hole{0.02f}, ring{0.3f}; // the material's look (GunEffects.h ImpactLook)
    };
    struct CarDecals {
        std::vector<Decal> holes; // in the car's own frame
        std::unique_ptr<redline::Mesh> mesh;
        bool dirty = false;
        bool seen = false;
    };
    struct Casing {
        glm::vec3 position{0.0f}, velocity{0.0f};
        glm::quat rotation{1, 0, 0, 0};
        glm::vec3 spin{0.0f};
        float floor = 0.0f, life = 0.0f;
        CaseKind kind = CaseKind::Pistol;
        bool resting = false;
        float scale = 1.0f;       // the mesh to this calibre's length
        float wakeAt = 0.0f;      // thrown at this time (worked by hand: a moment after the shot)
        float restitution = 0.35f; // off what it lands on
        float drag = 0.0f;        // paper confetti flutters
        bool sinks = false;
        bool bounced = false;
    };
    CaseKind caseKindOf(const SpentCase& sc) const;
    void spawnCases(const Simulation& sim, const SpentCase& sc, const glm::vec3& port, const glm::vec3& fwd,
                    const glm::vec3& right, const glm::vec3& up, int count);
    struct DummyBody {
        std::unique_ptr<redline::Mesh> mesh;
        bool seen = false;
    };

    void onShot(const ShotEvent& s, const Simulation& sim);
    void onImpact(const ImpactEvent& e);
    void addDecal(const glm::vec3& p, const glm::vec3& n, float size, const glm::vec3& hole = glm::vec3(0.02f),
                  const glm::vec3& ring = glm::vec3(0.3f));
    void rebuildDecals();
    void addHoleGeometry(redline::MeshBuilder& mb, const Decal& d, const glm::vec3& anchor) const;
    void burst(const glm::vec3& p, const glm::vec3& n, const glm::vec3& dir, int count, float speed, const glm::vec3& color,
               float size, float life, bool glow, float stretch, float gravity, float spreadUp = 0.5f);
    void puff(const glm::vec3& p, const glm::vec3& n, int count, const glm::vec3& color, float size, float life);
    // Where the weapon in the player's hands is this frame (false if not drawn).
    bool weaponTransform(const Simulation& sim, float blend, glm::vec3& pos, glm::mat3& rot);
    float random() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(m_rng); }
    glm::vec3 randomDir() ;

    const redline::physics::HumanoidRig& m_rig;
    GunAudio m_audio;
    redline::OverlayCanvas m_hud;
    bool m_hudReady = false;

    std::array<WeaponModel, kWeaponCount> m_models;
    std::array<std::unique_ptr<redline::Mesh>, kWeaponCount> m_weaponMeshes;
    // Roster guns other than the slot defaults, built the first time one is held.
    float m_flashScale = 1.0f;
    WeaponId m_dumpWeapon = WeaponId::Fists; // revolver empties: dumped when it's opened
    ReloadStage m_lastStageForDump = ReloadStage::Start;
    int m_lastInGun = 0;
    std::array<std::unique_ptr<redline::Mesh>, kAttachmentCount> m_attachmentMeshes;
    std::array<WeaponModel, kGunModelCount> m_rosterModels;
    std::array<std::unique_ptr<redline::Mesh>, kGunModelCount> m_rosterMeshes;
    const WeaponModel& heldModel(const Combat& combat, WeaponId id);
    redline::Mesh* heldMesh(const Combat& combat, WeaponId id);
    std::unique_ptr<redline::Mesh> m_flashSmall, m_flashBig;
    std::array<std::unique_ptr<redline::Mesh>, size_t(CaseKind::Count)> m_casingMeshes;
    std::unique_ptr<redline::Mesh> m_arrowMesh;   // flying and nocked arrows
    std::unique_ptr<redline::Mesh> m_rocketMesh;  // the RPG's rocket, loaded and flying
    // Rockets' smoke trails: how far each has flown since its last puff (by index in the ordnance list).
    std::vector<float> m_trailCarry;
    void ordnanceEffects(const Combat& combat, float dt);
    std::unique_ptr<redline::Mesh> m_stringMesh;  // the bow string, rebuilt each frame
    void drawBow(const Simulation& sim, float blend, const glm::vec3& gunPos, const glm::mat3& gunRot,
                 std::vector<redline::MeshInstance>& out);
    std::array<redline::SkinnedMeshData, 4> m_dummySkins;
    std::array<std::unique_ptr<redline::Mesh>, 4> m_dummyGpu; // shared per look, bent on the GPU
    bool m_dummySkinned = false;
    std::unordered_map<uint32_t, DummyBody> m_dummyBodies;
    std::vector<redline::Vertex> m_skinScratch;
    std::vector<glm::mat4> m_boneScratch;

    // Effects.
    std::vector<Particle> m_particles;
    std::unique_ptr<redline::Mesh> m_particleMesh;
    redline::MeshData m_particleData;
    std::deque<Decal> m_decals;
    std::unique_ptr<redline::Mesh> m_decalMesh;
    glm::vec3 m_decalAnchor{0.0f};
    bool m_decalsDirty = false;
    std::unordered_map<uint32_t, CarDecals> m_carDecals;
    std::deque<Casing> m_casings;
    float m_recoilDebt = 0.0f;  // degrees of kick still to settle back
    float m_sinceKick = 0.0f;
    float m_flash = 0.0f;       // seconds the muzzle flash still shows
    float m_flashRoll = 0.0f;
    bool m_flashBigNow = false;
    glm::vec3 m_flashCarPos{0.0f}, m_flashCarDir{0.0f};
    bool m_flashFromCar = false;
    glm::quat m_gunRelative{1, 0, 0, 0}; // weapon vs forearm, from the last posed frame
    float m_time = 0.0f;

    // HUD and the wheel.
    bool m_wheelOpen = false;
    glm::vec2 m_wheelCursor{0.0f};
    int m_wheelHover = -1;
    bool m_wasCaptured = false;
    float m_hitMarker = 0.0f;
    float m_hintTime = 0.0f;
    std::mt19937 m_rng{77u};
};

} // namespace sandbox::combat
