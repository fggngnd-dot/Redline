#pragma once
// Using the equipment, frame by frame: raising binoculars and the camera to
// the eye, zooming, the rangefinder, tagging people and cars, the flashlight's
// switch and strobe, the lighter, first aid, worn things going on and off, and
// what all of it costs in battery, fuel and wear. Pure simulation: GearView
// reads the keys into GearInput, draws the result and plays the sounds; the
// game answers questions about the world through GearWorld.

#include "gear/Detector.h"
#include "gear/GearKit.h"

#include <glm/vec3.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace sandbox::gear {

// The controls this frame (only read while a tool is out or something's worn).
struct GearInput {
    bool aim = false;          // right mouse / left trigger held: raise it (binoculars, camera) or point it
    bool use = false;          // left mouse / right trigger held: use it (keep working)
    bool usePressed = false;   // ...pressed this frame
    float zoom = 0.0f;         // mouse wheel notches (+ = in)
    int pick = -1;             // the gear wheel picked this (an int(GearId)), or -1
    bool holster = false;      // put the tool away (X)
    bool maskCycle = false;    // the wheel's mask entry, scrolled: the next mask he owns
};

// What the game knows about the world, for the gear (all optional).
struct GearWorld {
    float time = 0.0f;             // game seconds
    float hour = 12.0f;            // time of day
    bool onFoot = true;            // walking (not driving, swimming, ragdolled...)
    bool canUse = true;            // not in a fight, a cutscene, a menu...
    bool underwater = false;
    glm::vec3 eye{0.0f};           // Teo's eyes
    glm::vec3 viewPos{0.0f}, viewDir{0.0f, 0.0f, -1.0f}; // the camera (aim ray)
    // The distance along a ray to the first thing it hits (metres; <0: nothing within `max`).
    std::function<float(const glm::vec3& from, const glm::vec3& dir, float max)> rayDistance;
    // Who or what is in a narrow cone along the view: a person or car's id, kind and where it is.
    struct Target {
        uint32_t id = 0;
        int kind = 0;              // 0 person, 1 car, 2 animal
        glm::vec3 position{0.0f};
        std::string label;         // "Pedestrian", "Hoshida Serene"...
    };
    std::function<std::vector<Target>()> targets;
    // Where a tagged person or car is now (false: gone, despawned, out of range).
    std::function<bool(uint32_t id, int kind, glm::vec3& position)> locate;
    // Heal by `amount` health points; true if there was anything to heal (first aid).
    std::function<bool(float amount)> heal;
    // The metal detector: the world's seed (where things are buried), what the ground is at a
    // point and its height there, where the coil is now (world), and paying out a find.
    uint64_t seed = 0;
    std::function<Ground(glm::vec2 at, float& height)> ground;
    glm::vec3 coil{0.0f};
    std::function<void(const std::string& what, int dollars)> found;
};

// Something to hear (GearView plays it at `at`).
enum class GearSound : uint8_t {
    Equip,        // a tool coming out of a pocket / off the belt
    Stow,
    Raise,        // binoculars or camera up to the eye
    ClickOn,      // the flashlight's tail switch
    ClickOff,
    Shutter,      // the camera
    ZoomStep,     // the camera's zoom ring
    RangeBeep,    // the rangefinder / a tag
    MaskOn,       // pulling a mask down over the face (fabric, latex)
    MaskOff,
    HeadphonesOn,
    HeadphonesOff,
    BagOn,        // shouldering the duffel
    BagOff,
    Zipper,
    LighterOpen,  // flip lid + wheel strike
    LighterClose,
    Tear,         // first aid: wrapper and tape
    SwitchOn,     // a small electronic switch (jammer, scanner)
    SwitchOff,
    Empty,        // dead battery: the switch clicks, nothing happens
    DetectTone,   // the metal detector answering a target (pitch by its ID)
    DigSand,      // a trowel in sand / in soil
    DigSoil,
};
struct GearEvent {
    GearSound sound;
    glm::vec3 at{0.0f};
    float pitch = 1.0f;
    float gain = 1.0f;
};

// Someone or something tagged through the binoculars (shown on the HUD until it runs out).
struct Tag {
    uint32_t id = 0;
    int kind = 0;
    glm::vec3 lastSeen{0.0f};
    std::string label;
    float until = 0.0f; // game time
};

class GearSystem {
public:
    GearKit& kit() { return m_kit; }
    const GearKit& kit() const { return m_kit; }

    void step(const GearInput& in, const GearWorld& world, float dt);
    // Another system works this tool while it's in his hands (the fishing rod: hunting's
    // fishing draws it, poses the arms and takes the mouse). Set each frame by the game.
    bool externalRod = false;
    bool handledElsewhere() const { return externalRod && m_kit.held() == GearId::FishingRod; }
    // This frame's sounds (cleared by step).
    const std::vector<GearEvent>& events() const { return m_events; }
    // A message for the HUD ("Battery dead", "Photo saved", ...), and how long it has left.
    const std::string& notice() const { return m_notice; }
    float noticeLeft() const { return m_noticeLeft; }
    void say(const std::string& text, float seconds = 2.5f);

    // Raised to the eye (0..1, eased): binoculars and the camera look through it at 1.
    float raise() const { return m_raise; }
    // The optic in use (binoculars, camera, night vision): its vertical field of view in degrees
    // (0: not looking through anything).
    float opticFov() const;
    bool lookingThrough() const { return m_raise > 0.92f && (m_kit.held() == GearId::Binoculars || m_kit.held() == GearId::Camera); }
    // Binoculars' rangefinder reading (metres; <0: no return) and what's in the reticle.
    float range() const { return m_range; }
    const GearWorld::Target* inReticle() const { return m_reticle.id ? &m_reticle : nullptr; }
    const std::vector<Tag>& tags() const { return m_tags; }
    // Camera: focal length (24..105 mm), a photo to take this frame, shots taken.
    float focalLength() const { return m_focal; }
    bool takePhoto() const { return m_photo; }
    int shots() const { return m_shots; }

    // The flashlight: on, and the strobe (on/off this instant).
    bool lightOn() const { return m_lightOn && m_kit.held() == GearId::Flashlight; }
    bool strobing() const { return m_strobe; }
    bool lightLit() const { return lightOn() && (!m_strobe || m_strobeLit); }
    // The lighter's flame (0..1, a flicker on top in GearView).
    bool flame() const { return m_flame && m_kit.held() == GearId::Lighter; }
    // First aid: 0..1 through patching up (-1: not doing it).
    float treating() const { return m_treat; }
    // Headphones: how far the world's sound is pulled down (0..1, eased).
    float hush() const { return m_hush; }
    // Mask: on (and eased 0..1 as it's pulled down).
    float maskBlend() const { return m_maskBlend; }
    // Working a tool (for the arms): 0..1 of a two-handed job, -1 idle.
    float working() const { return m_treat; }

    // The metal detector: what the coil is over, and digging (0..1, -1 not digging).
    const DetectorReading& reading() const { return m_reading; }
    float digging() const { return m_dig; }
    Ground groundUnderCoil() const { return m_coilGround; }

    // Equipment out in his hands that wants the arms (a weapon can't be drawn at the same time).
    bool handsBusy() const { return m_kit.held() != GearId::Count; }
    // Something about him a witness would describe (a mask, the bag, a tool in his hand).
    std::string maskDescription() const;
    std::string carryingDescription() const;
    std::string toolDescription() const;

private:
    void stepWorn(const GearInput& in, const GearWorld& w, float dt);
    void stepHeld(const GearInput& in, const GearWorld& w, float dt);
    void emit(GearSound s, const glm::vec3& at, float pitch = 1.0f, float gain = 1.0f) { m_events.push_back({s, at, pitch, gain}); }
    void stepDetector(const GearInput& in, const GearWorld& w, float dt);

    GearKit m_kit;
    std::vector<GearEvent> m_events;
    std::string m_notice;
    float m_noticeLeft = 0.0f;
    GearId m_lastHeld = GearId::Count;
    float m_raise = 0.0f;
    bool m_raisedSound = false;
    float m_range = -1.0f;
    float m_rangeTimer = 0.0f;
    GearWorld::Target m_reticle;
    std::vector<Tag> m_tags;
    float m_focal = 35.0f;
    bool m_photo = false;
    int m_shots = 0;
    float m_shutterCool = 0.0f;
    bool m_lightOn = false;
    bool m_strobe = false;
    bool m_strobeLit = true;
    float m_strobeClock = 0.0f;
    float m_lastClick = -10.0f;
    float m_clock = 0.0f;
    bool m_flame = false;
    float m_treat = -1.0f;
    float m_hush = 0.0f;
    float m_maskBlend = 0.0f;
    DetectorReading m_reading;
    Ground m_coilGround = Ground::None;
    float m_lastSignal = 0.0f;
    float m_dig = -1.0f;
    float m_digSound = 0.0f;
    uint64_t m_digUid = 0;
    std::vector<BuriedFind> m_near;
};

} // namespace sandbox::gear
