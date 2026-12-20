#pragma once
// The clerk behind every gas station kiosk's counter (shops S2b), and the two
// crimes a c-store sees most: the hold-up and shoplifting.
//
// The clerk stands at the till (a stationed member of staff: they keep to
// their post and duck rather than run) while the player is near.
//
// Hold-up: point a gun at the clerk from inside about 14 m. Hands go up, and
// about half the time a knee finds the hold-up button under the counter (a
// silent alarm: the police are told at once). The clerk empties the drawer
// onto the counter (a c-store keeps $50-200 in it; the rest goes down the
// drop slot), and the drop safe under the counter has a time-delay lock:
// make the clerk start it and hold the store for two minutes for what's in it.
// Leave and the timer's lost. Afterwards the store is closed while the police
// take statements.
//
// Shoplifting: at a shelf, a cooler or the coffee bar, E pockets one thing
// (into the body's pocket). If the clerk can see you (in front of them, and
// the convex mirror covers the far corner), they call it in.
//
// Saved as "kiosk_robbed site closedUntil safeTaken".

#include <cstdint>
#include <glm/vec3.hpp>
#include <iosfwd>
#include <string>
#include <vector>

namespace sandbox {
class Simulation;
class PlaceSystem;
class World;
} // namespace sandbox

namespace sandbox::shops {

class Kiosks;

struct ClerkInput {
    glm::vec3 viewPos{0.0f}, viewDir{0.0f, 0.0f, 1.0f}; // the camera (aiming down it)
    bool interact = false;                               // E pressed this step
    bool interactHeld = false;                           // E held
};

enum class HoldUpStage : uint8_t {
    None,
    HandsUp,  // a gun on them: hands up, then the drawer
    Emptying, // cash going onto the counter
    Cash,     // the drawer's cash on the counter: take it
    Safe,     // the time-delay lock running
    SafeOpen, // the drop safe open: take it
    Over,     // done (the store's closed until the police are through)
};

struct ClerkState {
    uint32_t staffId = 0;
    bool here = false;
    HoldUpStage stage = HoldUpStage::None;
    float timer = 0.0f;
    uint32_t incident = 0;
    int till = 0, safe = 0;    // dollars waiting on the counter / in the safe
    double closedUntil = -1.0; // game seconds
    float liftCooldown = 0.0f; // seconds before the shelves notice another thing missing
    bool alarmPressed = false;
};

class KioskClerks {
public:
    explicit KioskClerks(const World& world);
    void update(Simulation& sim, PlaceSystem& places, const Kiosks& kiosks, const ClerkInput& in, float dt);
    // Despawn everyone (dev reset, a new game).
    void forget(Simulation& sim);

    // Whether the till's open for business (a clerk at it, no hold-up, not closed after one).
    // Without people (tests, --nopeds) the till serves itself.
    bool serving(const Simulation& sim, int site) const;
    const ClerkState& state(size_t site) const { return m_sites[site]; }

    bool keysTaken() const { return m_keys; }
    const std::string& prompt() const { return m_prompt; }
    float progress() const { return m_progress; }    // the hold-E bar (-1: none)
    const std::string& toast() const { return m_toast; }
    float toastAge() const { return m_toastAge; }
    int heldUp = 0, lifted = 0, caught = 0;          // stats

    // Seconds on the drop safe's time-delay lock (real ones run 2-10 minutes).
    static constexpr float kSafeDelay = 120.0f;
    // How long the store stays closed after a hold-up (game seconds).
    static constexpr float kClosedFor = 1800.0f;

    void save(std::ostream& f) const;
    bool loadLine(const std::string& line);

private:
    void say(const std::string& s);
    bool hold(const std::string& label, float seconds, const ClerkInput& in, float dt);
    const World& m_world;
    std::vector<ClerkState> m_sites;
    bool m_keys = false;
    std::string m_prompt, m_toast;
    float m_toastAge = 100.0f, m_progress = -1.0f;
    std::string m_holding;
    uint32_t m_rng = 0xC1E4u;
};

} // namespace sandbox::shops
