#include "VehicleMemory.h"

#include <redline/Log.h>
#include <redline/VideoMemoryBudget.h>

#include <algorithm>
#include <cstdio>

namespace sandbox {

namespace {
constexpr double kMB = 1024.0 * 1024.0;
} // namespace

VehicleMemory::~VehicleMemory() { useBudget(nullptr); }

int VehicleMemory::addGroup(const std::string& name, Drop drop)
{
    m_groups.push_back({name, std::move(drop), 0, 0});
    return int(m_groups.size()) - 1;
}

void VehicleMemory::frame(double now)
{
    // What the card's budget asked back comes back slowly (2% of the set budget a second) once it stops asking.
    if (m_cardCutMB > 0.0 && now > m_now)
        m_cardCutMB = std::max(0.0, m_cardCutMB - (now - m_now) * m_budgetMB * 0.02);
    m_now = std::max(m_now, now);
}

void VehicleMemory::hold(int group, uint64_t key, size_t bytes)
{
    if (group < 0 || size_t(group) >= m_groups.size())
        return;
    auto [it, fresh] = m_sets.try_emplace(id(group, key));
    Set& s = it->second;
    Group& g = m_groups[size_t(group)];
    if (fresh) {
        s.group = group;
        s.key = key;
        ++g.sets;
    } else {
        m_held -= s.bytes;
        g.bytes -= s.bytes;
    }
    s.bytes = bytes;
    s.used = m_now;
    s.dropping = false;
    m_held += bytes;
    g.bytes += bytes;
}

void VehicleMemory::use(int group, uint64_t key)
{
    const auto it = m_sets.find(id(group, key));
    if (it != m_sets.end()) {
        it->second.used = m_now;
        it->second.dropping = false; // wanted again before its owner let it go: it stays (and may be asked again)
    }
}

void VehicleMemory::release(int group, uint64_t key)
{
    const auto it = m_sets.find(id(group, key));
    if (it == m_sets.end())
        return;
    Group& g = m_groups[size_t(it->second.group)];
    m_held -= it->second.bytes;
    g.bytes -= it->second.bytes;
    --g.sets;
    m_sets.erase(it);
}

double VehicleMemory::effectiveBudgetMB() const { return std::max(m_budgetMB * 0.25, m_budgetMB - m_cardCutMB); }

size_t VehicleMemory::dropOldest(size_t wantBytes, double minUnused)
{
    std::vector<const Set*> unused;
    for (const auto& [k, s] : m_sets)
        if (!s.dropping && m_now - s.used >= minUnused)
            unused.push_back(&s);
    // The longest unused first; at the same age, the bigger first (fewer to bring back).
    std::sort(unused.begin(), unused.end(), [](const Set* a, const Set* b) {
        return a->used != b->used ? a->used < b->used : a->bytes > b->bytes;
    });
    size_t freed = 0;
    std::vector<std::pair<int, uint64_t>> drops;
    for (const Set* s : unused) {
        if (freed >= wantBytes)
            break;
        freed += s->bytes;
        drops.push_back({s->group, s->key});
    }
    for (const auto& [group, key] : drops) {
        auto it = m_sets.find(id(group, key));
        if (it == m_sets.end())
            continue;
        it->second.dropping = true;
        ++m_dropped;
        if (m_groups[size_t(group)].drop)
            m_groups[size_t(group)].drop(key); // (the owner may release() it right here)
    }
    return freed;
}

int VehicleMemory::trim()
{
    const uint64_t before = m_dropped;
    // Long unused: gone whatever the budget.
    dropOldest(SIZE_MAX, kIdleSeconds);
    // Over the budget: the longest unused go until it fits.
    const size_t budget = size_t(effectiveBudgetMB() * kMB);
    size_t going = 0;
    for (const auto& [k, s] : m_sets)
        going += s.dropping ? s.bytes : 0;
    const size_t staying = m_held - going;
    if (staying > budget) {
        const size_t freed = dropOldest(staying - budget, kGraceSeconds);
        if (staying - freed > budget) {
            ++m_overInUse;
            if (!m_warned) {
                m_warned = true;
                redline::log::warn("Vehicle memory: more vehicles near than the budget holds (" + summary() +
                                   "); the ones in view stay");
            }
        } else {
            m_warned = false;
        }
    }
    return int(m_dropped - before);
}

size_t VehicleMemory::heldBytes(int group) const
{
    return group >= 0 && size_t(group) < m_groups.size() ? m_groups[size_t(group)].bytes : 0;
}

std::string VehicleMemory::summary() const
{
    std::string out;
    for (const Group& g : m_groups) {
        if (g.sets == 0)
            continue;
        char part[160];
        std::snprintf(part, sizeof part, "%s%s %.0f MB (%zu)", out.empty() ? "" : ", ", g.name.c_str(), double(g.bytes) / kMB, g.sets);
        out += part;
    }
    char tail[96];
    std::snprintf(tail, sizeof tail, "%s%.0f of %.0f MB", out.empty() ? "" : "; ", double(m_held) / kMB, effectiveBudgetMB());
    return out + tail;
}

void VehicleMemory::useBudget(redline::VideoMemoryBudget* budget)
{
    if (m_budget)
        m_budget->remove(m_budgetId);
    m_budget = budget;
    m_budgetId = 0;
    if (!budget)
        return;
    redline::VideoMemoryBudget::Category c;
    c.name = "vehicles";
    c.order = 1; // after the world's cache of chunks already gone (order 0), before textures and detail
    c.usedMB = [this] { return double(m_held) / kMB; };
    c.shrink = [this](double want) {
        // Lower the vehicles' share (it eases back later) and drop what isn't in use now.
        m_cardCutMB = std::min(m_budgetMB * 0.75, m_cardCutMB + want);
        return double(dropOldest(size_t(want * kMB), kGraceSeconds)) / kMB;
    };
    m_budgetId = budget->add(std::move(c));
}

} // namespace sandbox
