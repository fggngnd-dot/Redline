#include "memory/Ties.h"

#include "life/Census.h"
#include "memory/Social.h"

#include <algorithm>
#include <cmath>

namespace sandbox::memory {

namespace {

uint64_t mix(uint64_t x)
{
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdull;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ull;
    x ^= x >> 33;
    return x;
}

float unit(uint64_t x) { return float(mix(x) >> 40) / float(1ull << 24); }

void add(std::vector<Tie>& out, ResidentId self, ResidentId id, TieKind kind, float strength)
{
    if (id == life::kNobody || id == self)
        return;
    for (Tie& t : out)
        if (t.id == id) {
            t.strength = std::max(t.strength, strength);
            return;
        }
    out.push_back({id, kind, strength});
}

// Someone living on block (bx, bz), picked by `h` (an adult if there is one among a few tries).
ResidentId someoneOn(const life::Census& census, int bx, int bz, uint64_t h)
{
    if (!census.inside(bx, bz))
        return life::kNobody;
    const life::BlockCensus& b = census.block(bx, bz);
    if (b.homes == 0)
        return life::kNobody;
    for (int k = 0; k < 4; ++k) {
        const ResidentId id = census.residentOn(bx, bz, int(mix(h + uint64_t(k)) % b.homes));
        if (id != life::kNobody && census.resident(id).age >= 18)
            return id;
    }
    return life::kNobody;
}

// Someone living within `reach` blocks of (bx, bz): a few random tries (many blocks are shops,
// yards, parks or road with nobody living there), then the nearest lived-in block to the last.
ResidentId someoneNear(const life::Census& census, int bx, int bz, int reach, uint64_t h)
{
    int tx = bx, tz = bz;
    for (int k = 0; k < 10; ++k) {
        const uint64_t g = mix(h + uint64_t(k) * 0x51ED27ull);
        tx = bx + int((g >> 8) % uint64_t(2 * reach + 1)) - reach;
        tz = bz + int((g >> 24) % uint64_t(2 * reach + 1)) - reach;
        if (const ResidentId id = someoneOn(census, tx, tz, g))
            return id;
    }
    for (int r = 1; r <= 4; ++r)
        for (int dz = -r; dz <= r; ++dz)
            for (int dx = -r; dx <= r; ++dx)
                if (std::max(std::abs(dx), std::abs(dz)) == r)
                    if (const ResidentId id = someoneOn(census, tx + dx, tz + dz, h ^ uint64_t(r * 131 + dx * 7 + dz)))
                        return id;
    return life::kNobody;
}

} // namespace

const char* tieName(TieKind k)
{
    switch (k) {
    case TieKind::Household: return "household";
    case TieKind::Kin: return "family";
    case TieKind::Friend: return "friend";
    case TieKind::Workmate: return "workmate";
    case TieKind::Neighbour: return "neighbour";
    default: return "?";
    }
}

std::vector<Tie> tiesOf(const life::Census& census, ResidentId id)
{
    std::vector<Tie> out;
    const life::Resident r = census.resident(id);
    if (r.id == life::kNobody)
        return out;
    for (ResidentId h : householdOf(census, id))
        add(out, id, h, TieKind::Household, 1.0f);
    // Family elsewhere: the household's own (everyone at home shares them), within a few
    // kilometres, mostly close by (families stay in the old neighbourhood).
    const int kin = 2 + int(mix(r.family * 7u) % 3u);
    for (int k = 0; k < kin; ++k) {
        const uint64_t h = mix(r.family * 31u + uint64_t(k) * 0x9E37u);
        const int reach = (h >> 50) % 4 == 0 ? 30 : 10; // one in four further afield
        add(out, id, someoneNear(census, r.homeBx, r.homeBz, reach, h), TieKind::Kin, 0.8f - 0.05f * float(k));
    }
    // Close friends: a couple, from the neighbourhood where they grew up or a hobby.
    for (int k = 0; k < 2; ++k) {
        const uint64_t h = mix(uint64_t(id) * 131u + uint64_t(k) * 977u);
        add(out, id, someoneNear(census, r.homeBx, r.homeBz, 4, h), TieKind::Friend, 0.6f);
    }
    // Workmates: two or three of the people on the same block's jobs.
    if (r.workBx >= 0) {
        const auto w = census.workersOn(r.workBx, r.workBz);
        for (int k = 0; k < 3 && w.second > 1; ++k) {
            const ResidentId o = w.first[mix(uint64_t(id) * 17u + uint64_t(k)) % uint64_t(w.second)];
            add(out, id, o, TieKind::Workmate, 0.35f);
        }
    }
    // Neighbours: a couple of the other homes on the block.
    const life::BlockCensus& b = census.block(r.homeBx, r.homeBz);
    for (int k = 0; k < 2 && b.homes > 2; ++k) {
        const ResidentId o = census.residentOn(r.homeBx, r.homeBz, int(mix(uint64_t(id) * 53u + uint64_t(k)) % b.homes));
        add(out, id, o, TieKind::Neighbour, 0.3f);
    }
    std::stable_sort(out.begin(), out.end(), [](const Tie& a, const Tie& b) { return a.strength > b.strength; });
    return out;
}

std::string relationWord(const life::Census& census, ResidentId speaker, ResidentId of, TieKind kind)
{
    const life::Resident s = census.resident(speaker), o = census.resident(of);
    if (o.id == life::kNobody)
        return "my friend";
    switch (kind) {
    case TieKind::Household:
        if (s.inHousehold <= 1 && o.inHousehold <= 1)
            return o.female ? "my wife" : "my husband";
        if (o.age + 15 < s.age)
            return o.female ? "my daughter" : "my son";
        if (s.age + 15 < o.age)
            return o.female ? "my mother" : "my father";
        return o.female ? "my sister" : "my brother";
    case TieKind::Kin:
        if (std::abs(o.age - s.age) > 22)
            return o.age > s.age ? (o.female ? "my aunt" : "my uncle") : (o.female ? "my niece" : "my nephew");
        return (mix(uint64_t(speaker) ^ of) & 1) ? (o.female ? "my sister" : "my brother") : (o.female ? "my cousin" : "my cousin");
    case TieKind::Friend: return "my friend " + o.first;
    case TieKind::Workmate: return o.first + " from work";
    case TieKind::Neighbour: return o.first + " from next door";
    default: return o.first;
    }
}

float nerveOf(const life::Census& census, ResidentId id)
{
    const life::Resident r = census.resident(id);
    if (r.id == life::kNobody)
        return 0.0f;
    // Some people would never; most would only for family; a few would for anyone. Younger
    // men are likelier to go after someone themselves (as the crime data has it), not only them.
    float n = unit(r.seed ^ 0x4E52564Eull);
    if (r.age < 35)
        n += 0.12f;
    if (r.age > 60)
        n -= 0.2f;
    if (!r.female)
        n += 0.08f;
    return std::clamp(n, 0.0f, 1.0f);
}

int spreadHarm(MemoryStore& store, const life::Census& census, ResidentId victim, bool died, double now, glm::vec2 where,
               uint32_t outfit, uint32_t incident)
{
    int heard = 0;
    for (const Tie& t : tiesOf(census, victim)) {
        const bool family = t.kind == TieKind::Household || t.kind == TieKind::Kin;
        Deed d;
        if (died)
            d = family ? Deed::KinKilled : Deed::FriendKilled;
        else if (family || t.kind == TieKind::Friend)
            d = Deed::KinHurt;
        else
            continue; // (a workmate hurt: it's talked about, no more: gossip covers it)
        PersonMemory& m = store.note(t.id, d, now, where, incident);
        if (m.meetings == 0 && outfit)
            m.outfit = outfit; // what they were told he wore
        if (!m.lost || died) {
            m.lost = victim;
            m.lostTie = uint8_t(t.kind);
        }
        // How hard it lands: the closer they were, the colder they turn (note() moved them the
        // whole way: a looser tie takes some of it back).
        m.attitude = std::clamp(m.attitude - deedAttitude(d) * (1.0f - t.strength) * 0.6f, -1.0f, 1.0f);
        // Who takes it personally: the closer they were and the more nerve they have.
        const float nerve = nerveOf(census, t.id);
        const float severity = died ? 1.0f : 0.5f;
        if (t.strength * severity * (0.4f + nerve) > 0.45f)
            m.grudge = true;
        ++heard;
    }
    return heard;
}

} // namespace sandbox::memory
