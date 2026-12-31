#pragma once
// One video memory budget for every vehicle's meshes: cars' near bodies, the light packs of supercars, boats,
// aircraft (and whatever kind of vehicle comes next). The roster keeps growing (300 car models on 12-28, boats,
// aircraft, RVs), but only the few near the camera need their detailed meshes on the card, so:
//
//   * each system tells this one what it holds (hold), what it drew or is about to draw (use), and what it let
//     go of by itself (release);
//   * once a frame trim() keeps the total under the budget by asking the owners to drop sets nothing has used
//     for a while, the longest unused first (a set used in the last kGraceSeconds is never dropped: it is on
//     screen or about to be, and dropping it would pop);
//   * under the card's own budget (redline::VideoMemoryBudget, Direct3D 12) it registers as a category that
//     gives back the same way, so a tight card lowers the vehicles' share before the world's detail goes.
//
// A set is whatever an owner can drop and bring back without a visible change: a car model's near body (its far
// and mid bodies still draw past 32 m, and it comes back from the copy in RAM before a car of it is that close),
// a supercar's light pack, a boat's or an aircraft's model. Owners drop on the callback at their next safe point
// (never a mesh in a draw list not yet rendered).
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace redline {
class VideoMemoryBudget;
}

namespace sandbox {

class VehicleMemory {
public:
    using Drop = std::function<void(uint64_t key)>;

    // A set used this recently is never dropped (s).
    static constexpr double kGraceSeconds = 3.0;
    // Under the budget a set nobody used for this long goes anyway (s): it would come back in well under a second.
    static constexpr double kIdleSeconds = 120.0;
    // The default share of the card for vehicles (MB): settings graphics.vehicle_memory_mb.
    static constexpr double kDefaultBudgetMB = 1024.0;

    VehicleMemory() = default;
    ~VehicleMemory();
    VehicleMemory(const VehicleMemory&) = delete;
    VehicleMemory& operator=(const VehicleMemory&) = delete;

    // A kind of set ("car near bodies", "boats"...) and how to drop one of its sets (by its owner's key).
    int addGroup(const std::string& name, Drop drop);

    // The clock (seconds of play, or of wall time: anything that only goes up). Once a frame, first.
    void frame(double now);
    // Came onto the card (or changed size).
    void hold(int group, uint64_t key, size_t bytes);
    // Drawn this frame, or about to be (a car within reach of its near body). Cheap: call per draw.
    void use(int group, uint64_t key);
    // Its owner let it go by itself (or it was dropped on the callback).
    void release(int group, uint64_t key);

    // Keeps the total under the budget (see the top). Returns how many sets it asked to go.
    int trim();

    void setBudgetMB(double mb) { m_budgetMB = mb; }
    double budgetMB() const { return m_budgetMB; }
    // The budget now: the set one, less what the card's own budget asked back (Direct3D 12).
    double effectiveBudgetMB() const;
    size_t heldBytes() const { return m_held; }
    size_t heldBytes(int group) const;
    size_t heldSets() const { return m_sets.size(); }
    uint64_t dropped() const { return m_dropped; }
    // Over the budget with every set in use (more vehicles near than the budget holds): times seen.
    uint64_t overInUse() const { return m_overInUse; }
    // "car near bodies 412 MB (61), boats 96 MB (3)... of 1024".
    std::string summary() const;

    // Give back under the card's budget (null: stop).
    void useBudget(redline::VideoMemoryBudget* budget);

private:
    struct Set {
        int group = 0;
        uint64_t key = 0;
        size_t bytes = 0;
        double used = 0.0;
        bool dropping = false; // asked to go, not released yet
    };
    struct Group {
        std::string name;
        Drop drop;
        size_t bytes = 0;
        size_t sets = 0;
    };
    static uint64_t id(int group, uint64_t key) { return (uint64_t(uint32_t(group)) << 48) ^ key; }
    // Asks the oldest unused sets to go until `wantBytes` are on their way out. Returns what they hold.
    size_t dropOldest(size_t wantBytes, double minUnused);

    std::vector<Group> m_groups;
    std::unordered_map<uint64_t, Set> m_sets;
    double m_now = 0.0;
    double m_budgetMB = kDefaultBudgetMB;
    double m_cardCutMB = 0.0; // what the card's budget asked back, eased out again over time
    size_t m_held = 0;
    uint64_t m_dropped = 0, m_overInUse = 0;
    bool m_warned = false;
    redline::VideoMemoryBudget* m_budget = nullptr;
    int m_budgetId = 0;
};

} // namespace sandbox
