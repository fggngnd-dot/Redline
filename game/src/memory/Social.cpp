#include "memory/Social.h"

#include "life/Census.h"

#include <algorithm>
#include <cmath>

namespace sandbox::memory {

std::vector<ResidentId> householdOf(const life::Census& census, ResidentId id)
{
    std::vector<ResidentId> out;
    const life::Resident r = census.resident(id);
    if (r.id == life::kNobody)
        return out;
    const life::BlockCensus& b = census.block(r.homeBx, r.homeBz);
    const int hs = std::max<int>(1, b.householdSize);
    for (int k = 0; k < hs; ++k) {
        const int unit = r.household * hs + k;
        if (unit == r.unit || unit >= b.homes)
            continue;
        const ResidentId o = census.residentOn(r.homeBx, r.homeBz, unit);
        if (o != life::kNobody && o != id)
            out.push_back(o);
    }
    return out;
}

int gossip(MemoryStore& store, const life::Census& census, double now, uint64_t seed)
{
    // Who has something to tell (gathered first: telling adds records to the store).
    struct Tale {
        ResidentId from;
        Deed deed;
        float attitude, fear;
        uint32_t outfit;
        glm::vec2 where;
    };
    std::vector<Tale> tales;
    for (auto& [id, m] : store.all()) {
        if (m.told || m.deeds.empty() || now - m.lastSeen > 48.0)
            continue;
        const Impression* best = nullptr;
        for (const Impression& i : m.deeds)
            if (deedWeight(i.deed) >= 3.0f && (!best || deedWeight(i.deed) > deedWeight(best->deed)))
                best = &i;
        if (!best)
            continue;
        m.told = true;
        tales.push_back({id, best->deed, m.attitude, m.fear, m.outfit, best->where});
    }
    int heard = 0;
    for (const Tale& t : tales) {
        std::vector<ResidentId> listeners = householdOf(census, t.from);
        const life::Resident r = census.resident(t.from);
        if (r.workBx >= 0) {
            const auto w = census.workersOn(r.workBx, r.workBz);
            for (int k = 0; k < 2 && w.second > 1; ++k) {
                const ResidentId o = w.first[(seed + uint64_t(t.from) * 31u + uint64_t(k) * 7919u) % uint64_t(w.second)];
                if (o != t.from)
                    listeners.push_back(o);
            }
        }
        for (ResidentId l : listeners) {
            PersonMemory* m = store.find(l);
            if (m && m->meetings > 0) {
                // They know him themselves: it colours what they think of him, a little.
                m->attitude = std::clamp(m->attitude + t.attitude * 0.25f, -1.0f, 1.0f);
                m->fear = std::clamp(std::max(m->fear, t.fear * 0.3f), 0.0f, 1.0f);
                ++heard;
                continue;
            }
            if (m && m->hearsay && std::abs(m->attitude) >= std::abs(t.attitude * 0.5f))
                continue; // heard worse already
            // Second-hand: they'd know him by the clothes they were told about.
            PersonMemory& h = store.note(l, t.deed == Deed::KinKilled ? Deed::KinKilled : Deed::SawCrime, now, t.where);
            h.meetings = 0;
            h.hearsay = true;
            h.told = true; // (one hop: a friend of a friend doesn't hear it)
            h.attitude = std::clamp(t.attitude * 0.5f, -1.0f, 1.0f);
            h.fear = std::clamp(t.fear * 0.4f, 0.0f, 1.0f);
            h.strength = 24.0f * 10.0f;
            h.outfit = t.outfit;
            if (!h.deeds.empty())
                h.deeds.back().deed = t.deed; // what they were told he did
            ++heard;
        }
    }
    return heard;
}

void Reputation::rebuild(const MemoryStore& store, const life::Census& census, double now)
{
    std::array<float, kDistricts> sum{}, weight{};
    std::array<int, kDistricts> count{};
    for (const auto& [id, m] : store.all()) {
        const int bx = life::Census::blockXOf(id), bz = life::Census::blockZOf(id);
        if (!census.inside(bx, bz))
            continue;
        const int d = census.block(bx, bz).district;
        if (d < 0 || d >= kDistricts)
            continue;
        const float w = std::max(0.0f, m.recall(now)) * (m.hearsay ? 0.5f : 1.0f);
        sum[size_t(d)] += m.attitude * w;
        weight[size_t(d)] += w;
        ++count[size_t(d)];
    }
    for (int d = 0; d < kDistricts; ++d) {
        DistrictStanding& s = m_districts[size_t(d)];
        s.people = count[size_t(d)];
        s.standing = weight[size_t(d)] > 0.0f ? std::clamp(sum[size_t(d)] / std::max(weight[size_t(d)], 3.0f), -1.0f, 1.0f) : 0.0f;
        s.fame = std::clamp(weight[size_t(d)] / 40.0f, 0.0f, 1.0f);
    }
}

const DistrictStanding& Reputation::district(int d) const
{
    return d >= 0 && d < kDistricts ? m_districts[size_t(d)] : m_none;
}

const DistrictStanding& Reputation::at(const life::Census& census, int bx, int bz) const
{
    return census.inside(bx, bz) ? district(census.block(bx, bz).district) : m_none;
}

} // namespace sandbox::memory
