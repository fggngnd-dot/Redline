#pragma once
// Everything about the equipment you see and hear: the stand-in gear wheel
// (hold J; the HUD thread's weapon grid takes it over with teal ITEMS
// entries), the controls while a tool is out, the tools drawn in Teo's hands
// and the worn things on him (mask, headphones, night vision, the duffel, the
// scuba tank), the flashlight's beam and the lighter's flame as real lights,
// the binocular and camera views, tags on people and cars, notices, and the
// recorded sounds. GearSystem knows none of this.

#include "gear/GearPose.h"
#include "gear/GearProps.h"
#include "gear/GearSystem.h"

#include <redline/Overlay.h>
#include <redline/Renderer.h>
#include <redline/SoundBank.h>
#include <redline/Skinning.h>
#include <redline/anim/Skeleton.h>
#include <redline/physics/Humanoid.h>

#include <glm/mat4x4.hpp>

#include <array>
#include <vector>

namespace redline {
class Window;
namespace audio { class AudioDevice; }
} // namespace redline

namespace sandbox::gear {

// The gear wheel's key is the ui/Controls action "gear_wheel" (J by default, rebindable).

class GearView {
public:
    explicit GearView(redline::audio::AudioDevice* audio);
    void loadHud();
    // The kit (assets/models/gear/gear_kit.gltf), after the graphics device exists.
    void build();
    // Fits the worn things (masks, headphones, goggles) to this character's head: where
    // the eyes really are, and how big the head is with the hair left out.
    void fitHead(const redline::SkinnedMeshData& skin);

    // Reads this frame's controls. `allowed`: on foot (or in a car, for the wheel's worn
    // things), playing, no other wheel or menu open. `gearOut`: a tool is in his hands (the
    // mouse buttons are the tool's, not the gun's).
    GearInput readInput(const redline::Window& window, const GearSystem& gear, bool allowed);
    bool wheelOpen() const { return m_wheelOpen; }
    bool holdWheel = false; // screenshots (--gear-wheel): as if J were held

    // After GearSystem::step: sounds (the listener at `ear`, facing `right`).
    void update(const GearSystem& gear, float dt, const glm::vec3& ear, const glm::vec3& right, bool paused);

    // The tool in hand, worn things, and the lights. `bones`: Teo's bones (world), `hold`:
    // what applyGearHold wrote this frame, `facing`/`feet`: his body. `inCar`: worn things only.
    void draw(const GearSystem& gear, const std::array<redline::physics::BoneTransform, redline::physics::BoneCount>& bones,
              const GearHold& hold, const glm::vec3& feet, const glm::quat& facing, float scale, bool inCar, float time,
              std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights);

    // A duffel carried by its handles from the closed hand on `side` (+1 right,
    // -1 left): its long side along his stride, hanging under the hand and
    // swung `swing` rad fore and aft. `hands`/`rig`: his fingers, for the grip.
    void drawHandBag(const std::array<redline::physics::BoneTransform, redline::physics::BoneCount>& bones,
                     const redline::anim::DetailPose& hands, const redline::anim::DetailRig& rig, int side, float swing,
                     std::vector<redline::MeshInstance>& out) const;

    // The HUD: the wheel, the optics' views, tags, notices. `viewProj` places tags.
    void drawHud(const GearSystem& gear, redline::Renderer& renderer, glm::ivec2 size, const glm::mat4& viewProj,
                 const glm::vec3& viewPos, float heading, bool hidden);
    // Teo's own view through night vision / the camera: what to add to the screen effects (0..1).
    float nightVision(const GearSystem& gear) const;

private:
    void playSound(GearSound s, const glm::vec3& at, const glm::vec3& ear, const glm::vec3& right, float pitch = 1.0f, float gain = 1.0f);
    void drawWheel(const GearSystem& gear, glm::ivec2 size);
    void drawDetector(const GearSystem& gear, glm::ivec2 size);
    void drawBinoculars(const GearSystem& gear, glm::ivec2 size, float heading);
    void drawViewfinder(const GearSystem& gear, glm::ivec2 size);

    redline::audio::AudioDevice* m_audio = nullptr;
    redline::OverlayCanvas m_hud;
    bool m_hudReady = false;
    GearProps m_props;

    // The wheel.
    bool m_wheelOpen = false;
    glm::vec2 m_cursor{0.0f};
    int m_hover = -1;
    int m_scroll = 0;

    // Sounds.
    struct Bank {
        std::vector<redline::audio::ClipPtr> click, shutter, zoom, zipper, cloth, latex, phones, lighterOpen, lighterClose,
            equip, raise, beep, sw, velcro, wrapper, bag, detector, digSand, digSoil;
    } m_s;
    uint32_t m_seed = 0x6e3a91u;
    float m_flicker = 0.0f;
    float m_shutterFlash = 0.0f;
    // The head (head bone's own frame, metres): where the masks' origin goes and their scale.
    glm::vec3 m_eyeLocal{0.0f, 0.112f, 0.088f};
    glm::vec3 m_maskLocal{0.0f, 0.112f, 0.088f};
    float m_maskScale = 1.0f;
    float m_wearScale = 1.0f;
    MaskKind m_lastMask = MaskKind::Balaclava;
};

} // namespace sandbox::gear
