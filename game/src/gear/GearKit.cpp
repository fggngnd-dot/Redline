#include "gear/GearKit.h"

#include <cstdlib>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace sandbox::gear {

GearKit::GearKit() = default;

void GearKit::give(GearId id)
{
    if (id == GearId::Count)
        return;
    GearState& s = state(id);
    const GearInfo& g = gearInfo(id);
    s.owned = true;
    s.condition = 1.0f;
    s.charge = 1.0f;
    s.count = std::max(s.count, g.startCount);
    if (id == GearId::Mask && m_masks == 0)
        giveMask(MaskKind::Balaclava);
}

void GearKit::take(GearId id)
{
    if (id == GearId::Count)
        return;
    state(id) = GearState{};
    m_worn[size_t(index(id))] = false;
    if (m_held == id)
        m_held = GearId::Count;
}

void GearKit::giveAll()
{
    for (int i = 0; i < kGearCount; ++i)
        give(GearId(i));
    for (int k = 0; k < kMaskCount; ++k)
        giveMask(MaskKind(k));
}

void GearKit::giveMask(MaskKind k)
{
    m_masks |= 1u << int(k);
    state(GearId::Mask).owned = true;
}

bool GearKit::worn(GearId id) const
{
    return id != GearId::Count && m_worn[size_t(index(id))];
}

void GearKit::setWorn(GearId id, bool on)
{
    if (id == GearId::Count)
        return;
    m_worn[size_t(index(id))] = on && owns(id);
    // Goggles and a full face mask don't go on together with the scuba mask.
    if (on && id == GearId::Scuba)
        m_worn[size_t(GearId::NightVision)] = false;
    if (on && id == GearId::NightVision)
        m_worn[size_t(GearId::Scuba)] = false;
}

bool GearKit::select(GearId id)
{
    if (id == GearId::Count) {
        holster();
        return true;
    }
    if (!owns(id))
        return false;
    switch (gearInfo(id).carry) {
    case Carry::Hand:
        m_held = m_held == id ? GearId::Count : id;
        return true;
    case Carry::Worn:
    case Carry::Switch:
        setWorn(id, !worn(id));
        return true;
    }
    return false;
}

bool GearKit::useCount(GearId id, int n)
{
    GearState& s = state(id);
    if (!s.owned || s.count < n)
        return false;
    s.count -= n;
    return true;
}

void GearKit::drain(GearId id, float seconds)
{
    const GearInfo& g = gearInfo(id);
    if (g.runtimeSeconds <= 0.0f || seconds <= 0.0f)
        return;
    GearState& s = state(id);
    s.charge = std::max(0.0f, s.charge - seconds / g.runtimeSeconds);
}

void GearKit::wear(GearId id, float amount)
{
    GearState& s = state(id);
    s.condition = std::clamp(s.condition - amount, 0.0f, 1.0f);
}

bool GearKit::usable(GearId id) const
{
    if (id == GearId::Count)
        return false;
    const GearState& s = state(id);
    const GearInfo& g = gearInfo(id);
    if (!s.owned || s.condition <= 0.0f)
        return false;
    switch (g.power) {
    case Power::Battery:
    case Power::Air:
        return s.charge > 0.0f;
    case Power::Consumable:
        return s.count > 0;
    case Power::Fuel:
        return id == GearId::Lighter ? s.charge > 0.0f : s.count > 0;
    case Power::None:
        return true;
    }
    return true;
}

void GearKit::refill(GearId id, int n)
{
    GearState& s = state(id);
    s.count += n;
}

std::string GearKit::statusText(GearId id) const
{
    const GearState& s = state(id);
    const GearInfo& g = gearInfo(id);
    if (!s.owned)
        return "$" + std::to_string(g.price);
    if (s.condition <= 0.0f)
        return "Broken";
    char buf[64];
    switch (g.power) {
    case Power::Battery:
    case Power::Air:
        std::snprintf(buf, sizeof buf, "%d%%", int(std::round(s.charge * 100.0f)));
        break;
    case Power::Consumable:
        std::snprintf(buf, sizeof buf, "%d %s%s", s.count, g.unit ? g.unit : "", s.count == 1 ? "" : "s");
        break;
    case Power::Fuel:
        if (id == GearId::Lighter)
            std::snprintf(buf, sizeof buf, "%d%%", int(std::round(s.charge * 100.0f)));
        else
            std::snprintf(buf, sizeof buf, "%d L", s.count);
        break;
    case Power::None:
        buf[0] = 0;
        break;
    }
    std::string out = buf;
    if (id == GearId::CutOffTool)
        out += ", " + std::to_string(s.count) + (s.count == 1 ? " wheel" : " wheels");
    if (g.carry != Carry::Hand && worn(id))
        out = std::string(g.carry == Carry::Switch ? "On" : "Worn") + (out.empty() ? "" : " - " + out);
    return out;
}

std::vector<WheelEntry> GearKit::wheelEntries() const
{
    std::vector<WheelEntry> out;
    out.reserve(kGearCount);
    for (int i = 0; i < kGearCount; ++i) {
        const GearId id = GearId(i);
        const GearInfo& g = gearInfo(id);
        const GearState& s = state(id);
        WheelEntry e;
        e.id = id;
        e.name = id == GearId::Mask ? std::string(maskInfo(m_mask).name) : std::string(g.name);
        e.brand = g.brand;
        e.category = categoryName(g.category);
        e.blurb = g.blurb;
        e.status = statusText(id);
        e.icon = g.icon;
        e.owned = s.owned;
        e.active = m_held == id || worn(id);
        if (s.owned) {
            if (g.power == Power::Battery || g.power == Power::Air || (g.power == Power::Fuel && id == GearId::Lighter))
                e.level = s.charge;
            else if (g.power == Power::Consumable || g.power == Power::Fuel)
                e.level = g.startCount > 0 ? std::min(1.0f, float(s.count) / float(g.startCount)) : -1.0f;
        }
        out.push_back(std::move(e));
    }
    return out;
}

float GearKit::carriedKg() const
{
    float kg = 0.0f;
    for (int i = 0; i < kGearCount; ++i)
        if (m_state[size_t(i)].owned && GearId(i) != GearId::Scuba)
            kg += gearInfo(GearId(i)).weightKg;
    if (worn(GearId::Scuba))
        kg += gearInfo(GearId::Scuba).weightKg;
    if (owns(GearId::JerryCan))
        kg += 0.74f * float(state(GearId::JerryCan).count); // petrol: 0.74 kg a litre
    return kg;
}

float GearKit::duffelLitresUsed() const
{
    float l = 0.0f;
    for (int i = 0; i < kGearCount; ++i) {
        const GearInfo& g = gearInfo(GearId(i));
        if (m_state[size_t(i)].owned && g.stow == Stow::Bag && m_held != GearId(i))
            l += g.volumeL;
    }
    return l;
}

std::vector<std::string> GearKit::save() const
{
    std::vector<std::string> out;
    char buf[160];
    for (int i = 0; i < kGearCount; ++i) {
        const GearState& s = m_state[size_t(i)];
        if (!s.owned)
            continue;
        std::snprintf(buf, sizeof buf, "gear %s %.3f %.4f %d %d", gearInfo(GearId(i)).key, double(s.condition),
                      double(s.charge), s.count, m_worn[size_t(i)] ? 1 : 0);
        out.push_back(buf);
    }
    std::snprintf(buf, sizeof buf, "gear_masks %u %d %s", m_masks, int(m_mask),
                  m_held == GearId::Count ? "-" : gearInfo(m_held).key);
    out.push_back(buf);
    // Dug finds, 64 to a line (hex uids).
    std::string line;
    int n = 0;
    for (uint64_t uid : m_dug) {
        if (n == 0)
            line = "gear_dug";
        std::snprintf(buf, sizeof buf, " %llx", static_cast<unsigned long long>(uid));
        line += buf;
        if (++n == 64) {
            out.push_back(line);
            n = 0;
        }
    }
    if (n > 0)
        out.push_back(line);
    return out;
}

bool GearKit::load(const std::string& line)
{
    std::istringstream in(line);
    std::string tag;
    in >> tag;
    if (tag == "gear") {
        std::string key;
        GearState s;
        int worn = 0;
        in >> key >> s.condition >> s.charge >> s.count >> worn;
        const GearId id = gearByKey(key);
        if (id == GearId::Count || in.fail())
            return true; // ours, but from a newer or older build: skip it
        s.owned = true;
        s.condition = std::clamp(s.condition, 0.0f, 1.0f);
        s.charge = std::clamp(s.charge, 0.0f, 1.0f);
        s.count = std::max(0, s.count);
        m_state[size_t(index(id))] = s;
        m_worn[size_t(index(id))] = worn != 0;
        return true;
    }
    if (tag == "gear_dug") {
        std::string hex;
        while (in >> hex)
            m_dug.insert(std::strtoull(hex.c_str(), nullptr, 16));
        return true;
    }
    if (tag == "gear_masks") {
        int mask = 0;
        std::string held;
        in >> m_masks >> mask >> held;
        m_mask = MaskKind(std::clamp(mask, 0, kMaskCount - 1));
        const GearId h = gearByKey(held);
        m_held = h != GearId::Count && owns(h) && gearInfo(h).carry == Carry::Hand ? h : GearId::Count;
        return true;
    }
    return false;
}

} // namespace sandbox::gear
