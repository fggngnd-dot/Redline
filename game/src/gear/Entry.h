#pragma once
// Breaking in (milestone T2): which tool opens which lock, how long it takes,
// how loud it is, what it leaves behind, and the attempt itself, step by
// step, while the use button is held. Pure rules: the places, interiors,
// cars and containers say what kind of lock they have and are told when it
// gives; GearView plays the work and draws the progress.
//
// Numbers come from how the real tools work on the real locks: a snap gun
// opens a common pin-tumbler door lock in seconds and can't touch security
// pins; picking takes a practised hand half a minute or more; a slim jim only
// reaches the rod linkage of older cars (shielded since the late 1990s); a
// 3" cut-off wheel goes through a container's lock rod or a hardened padlock
// shackle in seconds but is heard a block away; a key cloner reads a modern
// keyless car's fob signal or programs a blank through the OBD port.

#include "gear/Gear.h"

#include <cstdint>
#include <string>

namespace sandbox::gear {

enum class LockKind : uint8_t {
    PinTumbler,    // a house or shop door's knob/lever lock
    Deadbolt,      // a deadbolt on a back or apartment door
    HighSecurity,  // security pins, sidebar (offices, bank back doors): no snap gun
    Padlock,       // a gate, a shed, a locker
    ContainerBar,  // a shipping container: lock rods with a padlock or bolt seal
    CarRodLinkage, // older cars (before ~2000): rods from the lock to the latch, reachable
    CarModern,     // shielded linkage, an alarm: in through the glass
    CarKeyless,    // high-end exotics: proximity key and immobiliser
    ShopGlass,     // a shopfront or display case: through the glass
    Safe,          // a floor or wall safe, a vault's time lock
    Count
};
constexpr int kLockCount = int(LockKind::Count);
const char* lockName(LockKind k);

struct EntryMethod {
    GearId tool = GearId::Count;
    LockKind lock = LockKind::Count;
    float seconds = 0.0f;     // holding the use button, for a practised hand
    float noiseMetres = 0.0f; // how far a person notices it working (quiet street)
    float marks = 0.0f;       // 0..1: what's left for the police (0 nothing .. 1 a smashed frame)
    float failChance = 0.0f;  // it slips, binds or the pick breaks at the end: start again
    float alarmChance = 0.0f; // sets off the car alarm / contact sensor
    int consumes = 0;         // count used up (cut-off wheels, thermal drill bits)
    float wear = 0.0f;        // condition taken off the tool
    const char* verb = "";    // "picking", "snapping", "prying"...
};

// How `tool` opens `lock`; nullptr if it can't.
const EntryMethod* entryMethod(GearId tool, LockKind lock);
// The quickest tool he owns that would do (Count: none). Quiet beats quick when `quiet`.
GearId bestTool(LockKind lock, bool (*owns)(GearId, const void*), const void* kit, bool quiet);

// One attempt on one lock: hold use to work at it; let go and the progress stays
// (except picks, which lose their set pins).
class EntryAttempt {
public:
    enum class Result : uint8_t { Working, Opened, Failed, Alarm, Cancelled, CantOpen };

    void start(GearId tool, LockKind lock, uint32_t seed);
    // Holding use (`working`) for `dt` seconds. Returns Working until it ends.
    Result step(bool working, float dt);
    bool active() const { return m_method != nullptr && !m_done; }
    float progress() const { return m_progress; }    // 0..1
    const EntryMethod* method() const { return m_method; }
    GearId tool() const { return m_tool; }
    LockKind lock() const { return m_lock; }
    void cancel() { m_done = true; }

private:
    float roll();
    const EntryMethod* m_method = nullptr;
    GearId m_tool = GearId::Count;
    LockKind m_lock = LockKind::Count;
    float m_progress = 0.0f;
    bool m_done = false;
    bool m_alarmRung = false;
    uint32_t m_seed = 1;
};

} // namespace sandbox::gear
