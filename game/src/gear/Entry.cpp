#include "gear/Entry.h"

#include <algorithm>
#include <array>

namespace sandbox::gear {

const char* lockName(LockKind k)
{
    switch (k) {
    case LockKind::PinTumbler: return "door lock";
    case LockKind::Deadbolt: return "deadbolt";
    case LockKind::HighSecurity: return "high-security lock";
    case LockKind::Padlock: return "padlock";
    case LockKind::ContainerBar: return "container lock";
    case LockKind::CarRodLinkage: return "car door (older model)";
    case LockKind::CarModern: return "car door";
    case LockKind::CarKeyless: return "keyless car";
    case LockKind::ShopGlass: return "glass";
    case LockKind::Safe: return "safe";
    case LockKind::Count: break;
    }
    return "lock";
}

namespace {

using G = GearId;
using L = LockKind;

//                  tool            lock               s     noise  marks fail  alarm use wear  verb
const std::array<EntryMethod, 22> kMethods = {{
    {G::LockPicks,    L::PinTumbler,    25.0f,  1.0f, 0.0f, 0.10f, 0.0f, 0, 0.002f, "picking"},
    {G::SnapGun,      L::PinTumbler,     6.0f,  3.0f, 0.05f, 0.08f, 0.0f, 0, 0.004f, "snapping"},
    {G::PryBar,       L::PinTumbler,     4.0f, 25.0f, 1.0f, 0.0f, 0.15f, 0, 0.01f, "prying"},
    {G::LockPicks,    L::Deadbolt,      45.0f,  1.0f, 0.0f, 0.15f, 0.0f, 0, 0.003f, "picking"},
    {G::SnapGun,      L::Deadbolt,      10.0f,  3.0f, 0.05f, 0.12f, 0.0f, 0, 0.005f, "snapping"},
    {G::PryBar,       L::Deadbolt,       9.0f, 30.0f, 1.0f, 0.0f, 0.15f, 0, 0.015f, "prying"},
    {G::LockPicks,    L::HighSecurity, 120.0f,  1.0f, 0.0f, 0.35f, 0.0f, 0, 0.004f, "picking"},
    {G::ThermalDrill, L::HighSecurity,  60.0f, 15.0f, 1.0f, 0.0f, 0.3f, 1, 0.01f, "drilling"},
    {G::BoltCutters,  L::Padlock,        3.0f,  6.0f, 1.0f, 0.0f, 0.0f, 0, 0.01f, "cutting"},
    {G::LockPicks,    L::Padlock,       20.0f,  1.0f, 0.0f, 0.10f, 0.0f, 0, 0.002f, "picking"},
    {G::CutOffTool,   L::Padlock,       10.0f, 80.0f, 1.0f, 0.0f, 0.0f, 0, 0.01f, "cutting"},
    {G::CutOffTool,   L::ContainerBar,  25.0f,100.0f, 1.0f, 0.0f, 0.0f, 1, 0.02f, "cutting"},
    {G::ThermalDrill, L::ContainerBar,  50.0f, 15.0f, 1.0f, 0.0f, 0.0f, 1, 0.01f, "drilling"},
    {G::SlimJim,      L::CarRodLinkage, 12.0f,  2.0f, 0.0f, 0.15f, 0.05f, 0, 0.004f, "working the rods"},
    {G::GlassCutter,  L::CarRodLinkage, 15.0f,  3.0f, 0.6f, 0.0f, 0.2f, 0, 0.004f, "cutting the glass"},
    {G::GlassCutter,  L::CarModern,     15.0f,  3.0f, 0.6f, 0.0f, 0.7f, 0, 0.004f, "cutting the glass"},
    {G::PryBar,       L::CarModern,      2.0f, 40.0f, 1.0f, 0.0f, 0.95f, 0, 0.005f, "smashing the window"},
    {G::KeyCloner,    L::CarKeyless,    20.0f,  0.0f, 0.0f, 0.05f, 0.0f, 0, 0.0f, "cloning the key"},
    {G::KeyCloner,    L::CarModern,     30.0f,  0.0f, 0.0f, 0.1f, 0.0f, 0, 0.0f, "cloning the key"},
    {G::GlassCutter,  L::ShopGlass,     20.0f,  4.0f, 0.6f, 0.0f, 0.4f, 0, 0.004f, "cutting the glass"},
    {G::ThermalDrill, L::Safe,          90.0f, 20.0f, 1.0f, 0.0f, 0.0f, 1, 0.02f, "drilling"},
    {G::PryBar,       L::ShopGlass,      1.0f, 60.0f, 1.0f, 0.0f, 0.9f, 0, 0.005f, "smashing the glass"},
}};

} // namespace

const EntryMethod* entryMethod(GearId tool, LockKind lock)
{
    for (const EntryMethod& m : kMethods)
        if (m.tool == tool && m.lock == lock)
            return &m;
    return nullptr;
}

GearId bestTool(LockKind lock, bool (*owns)(GearId, const void*), const void* kit, bool quiet)
{
    const EntryMethod* best = nullptr;
    for (const EntryMethod& m : kMethods) {
        if (m.lock != lock || !owns(m.tool, kit))
            continue;
        auto key = [&](const EntryMethod& e) { return quiet ? e.noiseMetres * 10.0f + e.seconds : e.seconds; };
        if (!best || key(m) < key(*best))
            best = &m;
    }
    return best ? best->tool : GearId::Count;
}

float EntryAttempt::roll()
{
    m_seed ^= m_seed << 13;
    m_seed ^= m_seed >> 17;
    m_seed ^= m_seed << 5;
    return float(m_seed & 0xffffff) / float(0x1000000);
}

void EntryAttempt::start(GearId tool, LockKind lock, uint32_t seed)
{
    m_tool = tool;
    m_lock = lock;
    m_method = entryMethod(tool, lock);
    m_progress = 0.0f;
    m_done = false;
    m_alarmRung = false;
    m_seed = seed ? seed : 0x9e3779b9u;
}

EntryAttempt::Result EntryAttempt::step(bool working, float dt)
{
    if (!m_method)
        return Result::CantOpen;
    if (m_done)
        return Result::Cancelled;
    if (!working) {
        // Picks lose the pins they'd set when the tension comes off; everything else keeps its place.
        if (m_tool == GearId::LockPicks)
            m_progress = std::max(0.0f, m_progress - dt * 0.5f);
        return Result::Working;
    }
    const float before = m_progress;
    m_progress = std::min(1.0f, m_progress + dt / std::max(m_method->seconds, 0.05f));
    // An alarm goes off at the moment the glass gives or the frame splits (a third of the way in).
    if (!m_alarmRung && before < 0.33f && m_progress >= 0.33f) {
        m_alarmRung = true;
        if (roll() < m_method->alarmChance) {
            m_done = true;
            m_progress = 1.0f; // in, but everyone heard
            return Result::Alarm;
        }
    }
    if (m_progress >= 1.0f) {
        m_done = true;
        if (roll() < m_method->failChance) {
            m_progress = 0.0f;
            return Result::Failed;
        }
        return Result::Opened;
    }
    return Result::Working;
}

} // namespace sandbox::gear
