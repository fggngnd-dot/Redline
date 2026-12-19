#pragma once
// The property empire in the world (plan: E1 "Buy almost anything"):
//
//   * Every property has a spot on the pavement out front (Properties.h).
//     Stand there on foot: "E: buy it" (twice, to be sure), "E: collect the
//     safe", "E: rest here (saves)". Listings have a "for sale" sign out front.
//   * Two phone apps: Zellout (the listings, your properties, buying and
//     selling from anywhere) and Chased (the bank: balances, deposits and
//     withdrawals at a branch, activity, the audit risk).
//   * Cars left standing in a property's kerb spots are kept there, and
//     stand there again whenever Teo comes back.
//
// The money rules live in Holdings; this is the glue to the simulation, the
// phone and the HUD.

#include "empire/Holdings.h"
#include "empire/Properties.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace sandbox {
class Simulation;
namespace phone { class PhoneApp; }
} // namespace sandbox

namespace sandbox::empire {

struct EmpireInput {
    bool interact = false; // E pressed this frame
    bool keyFree = true;   // nothing else wants E here (places, payphones, dice, hunting...)
};

// A Chased Bank branch (where cash goes in and out).
struct Branch {
    std::string name;
    glm::vec2 position{0.0f};
};

class Empire {
public:
    Empire(const World& world);
    ~Empire();

    Holdings& holdings() { return *m_holdings; }
    const Holdings& holdings() const { return *m_holdings; }
    const Properties& properties() const { return *m_props; }
    Properties& properties() { return *m_props; }

    // The wallet (cash on hand) is the places system's: tell the empire how to reach it.
    void setWallet(Wallet w) { m_wallet = std::move(w); }
    const Wallet& wallet() const { return m_wallet; }

    void update(Simulation& sim, const EmpireInput& in, float dt);
    // Takes away every kept car it spawned (before the simulation goes, or a reload).
    void shutdown(Simulation& sim);

    // ---- HUD ----
    const std::string& prompt() const { return m_prompt; }
    const std::string& message() const { return m_message; }
    float messageAge() const { return m_messageAge; }
    void say(const std::string& text);
    // Listings with a sign out front near `at` (door, facing, sold?).
    struct Sign {
        glm::vec3 position;
        float yaw;
        bool sold;
    };
    void signsNear(const glm::vec3& at, float reach, std::vector<Sign>& out) const;

    // ---- Phone ----
    phone::PhoneApp* zelloutApp();
    phone::PhoneApp* chasedApp();
    // Banners for the phone (daily takings, audits, rent).
    std::vector<EmpireNote> takeNotes() { return m_holdings->takeNotes(); }

    // ---- Where Teo is (the apps read it) ----
    glm::vec3 playerAt() const { return m_player; }
    float distanceTo(const Property& p) const;
    // The nearest Chased branch and how far (metres); null if there are none.
    const Branch* nearestBranch(float* distance = nullptr) const;
    bool atBranch() const;

    // ---- Hooks main sets ----
    std::function<void(glm::vec2)> onWaypoint;           // set the GPS (the map's waypoint)
    std::function<void(const Property&)> onRest;         // sleep at an owned home (main sleeps and saves)
    std::function<void()> onPersist;                     // something worth saving happened

    // Kerb spots where a property keeps its cars (world, with the way a car faces).
    int kerbSlots(const Property& p) const;
    void slot(const Property& p, int i, glm::vec3& at, float& yaw) const;

private:
    void updatePrompt(Simulation& sim, const EmpireInput& in);
    void updateCars(Simulation& sim);

    const World& m_world;
    std::unique_ptr<Properties> m_props;
    std::unique_ptr<Holdings> m_holdings;
    std::unique_ptr<phone::PhoneApp> m_zellout, m_chased;
    std::vector<Branch> m_branches;
    Wallet m_wallet;
    glm::vec3 m_player{0.0f};
    std::string m_prompt, m_message;
    float m_messageAge = 100.0f;
    float m_clock = 0.0f;
    int m_confirmId = -1;     // pressed E once to buy: again within a few seconds buys
    float m_confirmUntil = 0.0f;
};

} // namespace sandbox::empire
