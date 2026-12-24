#pragma once
// Fishing (wildlife W8): a spinning rod from Earl's, a tackle box of lures, and
// the whole business at the water's edge. Get the rod out (E by the water),
// hold the left mouse to load the cast and let go to throw it; the lure flies,
// lands with a plop, and sinks to its own depth. Hold the left mouse to reel:
// a spinner thumps along, a crankbait dives, a jig hops when you lift the rod
// (right mouse), a worm hangs under its bobber, cut bait lies on the bottom.
// When a fish takes it the bobber dives or the line jumps: lift the rod in
// time (right mouse) to set the hook. Then the fight: the fish runs and the
// drag pays out line, you reel when it stops, keep the rod up to cushion it,
// and lean against its runs to tire it; reel into a hard run and the line
// breaks. Bring it in played out and land it (E), then keep it (E) for Earl
// or let it go (R).

#include "wildlife/Fish.h"

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <string>
#include <vector>

namespace sandbox {
class World;
}

namespace sandbox::hunting {

struct FishingInput {
    bool toggle = false;      // E pressed by the water: rod out / away (and land / keep)
    bool castHeld = false;    // left mouse held: load the cast, then reel
    bool rodUpHeld = false;   // right mouse held: rod up (set the hook, cushion, hop a jig)
    bool rodUpPressed = false;
    bool release = false;     // R: let the fish go
    int lureStep = 0;         // mouse wheel: change lures (+1 / -1)
    glm::vec3 aim{0.0f, 0.0f, 1.0f}; // the camera's look direction (the cast goes this way)
    // The equipment wheel (gear/) has the rod: 1 = it's in his hands, 0 = it isn't, -1 = no
    // wheel (E by the water gets it out). With the wheel, the rod comes out and goes away with it.
    int gearRod = -1;
};

// A fish kept in the creel.
struct Catch {
    wildlife::FishKind kind = wildlife::FishKind::Bluegill;
    float cm = 0.0f, kg = 0.0f;
    bool legend = false;
    int value = 0;
};

enum class RodState : uint8_t { Away, Ready, Loading, Flying, Fishing, Hooked, Holding };

class Fishing {
public:
    // Returns true while fishing takes over the player's hands (no weapons, and from the
    // cast on, no walking).
    bool step(const FishingInput& in, const World& world, wildlife::FishSystem& fish, glm::vec3 feet, float yaw, bool onFoot,
              bool licensed, float dt);

    bool owned = false;           // bought the rod and tackle box at Earl's
    RodState state() const { return m_state; }
    bool active() const { return m_state != RodState::Away; }
    // The rod is out in his hands (the gear thread hides its own rod, pose and HUD then).
    bool rodOut() const { return m_state != RodState::Away; }
    bool pinned() const { return m_state >= RodState::Loading && m_state != RodState::Holding; }
    // For the fish: what the lure's doing this step.
    const wildlife::LureState& lure() const { return m_lure; }
    int lureKind() const { return m_lureKind; }

    // Drawing: the rod from the butt to the tip (bent toward the line), the line's points,
    // the lure / bobber, and the hands' grips.
    glm::vec3 butt() const { return m_butt; }
    glm::vec3 tip() const { return m_tip; }
    glm::vec3 reelHand() const { return m_reelHand; }
    glm::vec3 gripHand() const { return m_gripHand; }
    float bend() const { return m_bend; }
    glm::vec3 lurePosition() const { return m_lurePos; }
    bool bobber() const { return m_lureKind == wildlife::LureWorm; }
    glm::vec3 bobberPosition() const { return m_bobberPos; }
    float facing() const { return m_facing; }
    // The line: tip to lure with its sag (8 points).
    void linePoints(std::vector<glm::vec3>& out) const;

    // HUD.
    const std::string& prompt() const { return m_prompt; }
    float load() const { return m_load; }                 // the cast being loaded, 0..1
    float tension() const { return m_tension; }           // N on the line now
    float strength() const { return m_strength; }         // N the line breaks at
    float dragSetting() const { return m_drag; }
    float lineOut() const { return m_lineLength; }
    float fishStamina() const;
    uint32_t hookedFish() const { return m_hooked; }
    bool dragSinging() const { return m_dragSinging; } // the drag paying out line (the reel's buzz)
    const wildlife::Fish* held() const { return m_holding ? &m_heldFish : nullptr; }
    std::string takeMessage();

    // The creel: fish kept, for Earl.
    std::vector<Catch> creel;
    int creelValue() const;
    int fine = 0;                 // kept without a licence, or an illegal fish (added to the warden's fine)
    int caught = 0, released = 0, lost = 0;
    float biggestKg = 0.0f;

    void reset();
    // Screenshots: 0 the rod out over a school of fish in the shallows, 1 a bass on, the rod
    // bent, 2 a landed bass held up. The player stands at `feet` facing the water along `out`.
    void stage(int scene, const World& world, wildlife::FishSystem& fish, glm::vec3 feet, glm::vec2 out);

private:
    void hold(const wildlife::Fish& f);
    void say(const std::string& s) { m_message = s; }
    void rodGeometry(glm::vec3 feet, float yaw, float dt);
    float lureDepth(float bottomDepth) const;

    RodState m_state = RodState::Away;
    int m_lureKind = wildlife::LureSpinner;
    wildlife::LureState m_lure;
    glm::vec3 m_lurePos{0.0f}, m_lureVel{0.0f}, m_bobberPos{0.0f};
    glm::vec3 m_butt{0.0f}, m_tip{0.0f}, m_reelHand{0.0f}, m_gripHand{0.0f};
    float m_facing = 0.0f;
    float m_rodLift = 0.0f;       // 0 rod low .. 1 straight up
    float m_bend = 0.0f;
    float m_load = 0.0f;
    float m_lineLength = 0.0f;
    float m_tension = 0.0f;
    float m_strength = 53.0f;     // 12 lb monofilament
    float m_drag = 22.0f;
    float m_biteWindow = 0.0f;
    uint32_t m_biter = 0;
    uint32_t m_hooked = 0;
    float m_hookedTime = 0.0f;
    bool m_holding = false;
    wildlife::Fish m_heldFish;
    float m_sinceSplash = 0.0f;
    float m_jigHop = 0.0f;
    bool m_onBottom = false;
    float m_surface = 0.0f;
    bool m_upHeld = false;
    bool m_onLand = false;
    float m_tensionKick = 0.0f;
    float m_slack = 0.0f;
    float m_staminaShown = 1.0f;
    float m_reelStress = 0.0f;
    bool m_dragSinging = false;
    bool m_inJump = false;
    bool m_lockFacing = false; // staged for a screenshot: don't turn with the camera
    std::string m_prompt, m_message;
};

} // namespace sandbox::hunting
