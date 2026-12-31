// Headless checks of the vehicles' share of video memory (game/src/VehicleMemory.h): what goes first when it is
// over, what never goes (in use), what goes anyway (long unused), and how the card's own budget lowers it.
//
// Run RedlineVehicleMemoryChecks; non-zero exit if any check failed.
#include "VehicleMemory.h"

#include <redline/VideoMemoryBudget.h>

#include <cstdio>
#include <set>
#include <string>
#include <vector>

using sandbox::VehicleMemory;

namespace {

int g_failed = 0;
int g_passed = 0;

void check(bool ok, const std::string& what)
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    (ok ? g_passed : g_failed)++;
}

constexpr size_t MB = 1024 * 1024;

// An owner that lets go at once when asked (like the cars' near bodies at a frame start).
struct Owner {
    VehicleMemory& memory;
    int group = -1;
    std::set<uint64_t> held;
    std::vector<uint64_t> asked;
    Owner(VehicleMemory& m, const char* name) : memory(m)
    {
        group = memory.addGroup(name, [this](uint64_t key) {
            asked.push_back(key);
            held.erase(key);
            memory.release(group, key);
        });
    }
    void put(uint64_t key, size_t mb)
    {
        held.insert(key);
        memory.hold(group, key, mb * MB);
    }
};

void budgetOrder()
{
    VehicleMemory memory;
    memory.setBudgetMB(100.0);
    Owner cars(memory, "cars"), boats(memory, "boats");
    memory.frame(0.0);
    cars.put(1, 30); // used at 0 s
    memory.frame(10.0);
    boats.put(7, 30); // used at 10 s
    memory.frame(20.0);
    cars.put(2, 30); // used at 20 s
    memory.frame(30.0);
    check(memory.trim() == 0 && memory.heldBytes() == 90 * MB, "under the budget nothing goes (90 of 100 MB)");

    cars.put(3, 30); // 120 MB now: one has to go
    check(memory.trim() == 1 && cars.asked == std::vector<uint64_t>{1}, "over it, the longest unused goes first (the car from 0 s)");
    check(memory.heldBytes() == 90 * MB, "and the rest fits again");

    // Everything used just now: nothing may go, whatever the budget.
    memory.frame(31.0);
    boats.put(8, 50);
    memory.use(boats.group, 7);
    memory.use(cars.group, 2);
    memory.use(cars.group, 3);
    const uint64_t overBefore = memory.overInUse();
    check(memory.trim() == 0 && memory.heldBytes() == 140 * MB, "a set used in the last 3 s never goes (no popping)");
    check(memory.overInUse() == overBefore + 1, "being over with every set in use is counted (and logged once)");

    // A few seconds on, with only the new boat still drawn, the oldest unused go until it fits.
    memory.frame(36.0);
    memory.use(boats.group, 8);
    memory.trim();
    check(memory.heldBytes() <= 100 * MB && boats.held.count(8) == 1, "seconds later the unused go until it fits; the one in view stays");
}

void idleAndReuse()
{
    VehicleMemory memory;
    memory.setBudgetMB(1000.0);
    Owner cars(memory, "cars");
    memory.frame(0.0);
    cars.put(1, 10);
    cars.put(2, 10);
    memory.frame(VehicleMemory::kIdleSeconds - 1.0);
    memory.use(cars.group, 2);
    memory.frame(VehicleMemory::kIdleSeconds + 1.0);
    memory.trim();
    check(cars.asked == std::vector<uint64_t>{1}, "unused for two minutes it goes even under the budget; the one used since stays");

    // An owner that lets go later (boats: at its next update) and is drawn again meanwhile keeps it.
    VehicleMemory slow;
    slow.setBudgetMB(10.0);
    std::vector<uint64_t> asked;
    const int g = slow.addGroup("boats", [&asked](uint64_t key) { asked.push_back(key); });
    slow.frame(0.0);
    slow.hold(g, 5, 20 * MB);
    slow.frame(10.0);
    slow.trim();
    check(asked.size() == 1, "a slow owner is asked once");
    slow.trim();
    check(asked.size() == 1, "and not asked again while it is on its way out");
    slow.use(g, 5);
    slow.frame(20.0);
    slow.trim();
    check(asked.size() == 2, "drawn again before it went, it counts as held again (and is asked again later)");
    slow.release(g, 5);
    check(slow.heldBytes() == 0 && slow.heldSets() == 0, "released, nothing is counted");
}

void cardBudget()
{
    redline::VideoMemoryBudget vram;
    VehicleMemory memory;
    memory.setBudgetMB(1000.0);
    memory.useBudget(&vram);
    Owner cars(memory, "cars");
    memory.frame(0.0);
    for (uint64_t k = 0; k < 10; ++k)
        cars.put(k, 80); // 800 MB
    const std::string summary = memory.summary();
    check(summary.find("cars 800 MB (10)") != std::string::npos, "the summary names the groups: " + summary);
    memory.frame(10.0);
    // The card says 7,600 MB used of a 7,050 MB budget: over its target by ~900 MB.
    vram.update(7600.0, 7050.0);
    check(!cars.asked.empty(), "a full card asks the vehicles for some back, unused ones first");
    check(memory.effectiveBudgetMB() < 1000.0, "and lowers their share for a while (" + std::to_string(int(memory.effectiveBudgetMB())) + " MB)");
    const double low = memory.effectiveBudgetMB();
    memory.frame(40.0);
    check(memory.effectiveBudgetMB() > low, "the share eases back once the card stops asking");
    memory.useBudget(nullptr);
}

} // namespace

int main()
{
    budgetOrder();
    idleAndReuse();
    cardBudget();
    std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
