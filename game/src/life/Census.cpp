#include "Census.h"
#include "Changes.h"

#include "../Pedestrians.h"
#include "../Random.h"
#include "../ShyTown.h"
#include "../World.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::life {

namespace {

constexpr uint32_t kNoWork = 0xFFFFFFFFu;
constexpr int kOccupations = int(Occupation::Count);

uint64_t blockSeed(int bx, int bz) { return hashOf(0x11FEC0DEULL, bx, bz); }

// Homes on a block, by its kind and how built up it is.
int homesFor(PopDistrict kind, float density, uint64_t seed, bool farm)
{
    Random rng(mixHash(seed, 0x40E5));
    switch (kind) {
    case PopDistrict::Downtown: return 420 + int(680.0f * density) + rng.range(0, 120);
    case PopDistrict::Midrise: return 170 + int(220.0f * density) + rng.range(0, 60);
    case PopDistrict::Neighbour: return 46 + int(40.0f * density) + rng.range(0, 18);
    case PopDistrict::Bungalow: return 18 + rng.range(0, 10);
    case PopDistrict::Industrial: return rng.chance(0.35f) ? rng.range(2, 14) : 0; // a few lofts
    case PopDistrict::Town: return 18 + int(36.0f * density) + rng.range(0, 10);
    case PopDistrict::Country: return farm ? rng.range(2, 5) : 0;
    default: return 0;
    }
}

// Job slots on a block and what kind they are.
using JobMix = std::array<float, kOccupations>;

JobMix mixFor(PopDistrict kind)
{
    JobMix m{};
    auto set = [&](Occupation o, float w) { m[size_t(o)] = w; };
    switch (kind) {
    case PopDistrict::Downtown:
        set(Occupation::Office, 0.62f); set(Occupation::Retail, 0.09f); set(Occupation::Food, 0.1f);
        set(Occupation::Bar, 0.03f); set(Occupation::Health, 0.04f); set(Occupation::Security, 0.04f);
        set(Occupation::Public, 0.05f); set(Occupation::Trades, 0.03f);
        break;
    case PopDistrict::Midrise:
        set(Occupation::Office, 0.25f); set(Occupation::Retail, 0.2f); set(Occupation::Food, 0.19f);
        set(Occupation::Bar, 0.08f); set(Occupation::Health, 0.08f); set(Occupation::Teacher, 0.05f);
        set(Occupation::Security, 0.04f); set(Occupation::Public, 0.05f); set(Occupation::Trades, 0.06f);
        break;
    case PopDistrict::Neighbour:
        set(Occupation::Retail, 0.3f); set(Occupation::Food, 0.25f); set(Occupation::Bar, 0.15f);
        set(Occupation::Teacher, 0.1f); set(Occupation::Health, 0.08f); set(Occupation::Trades, 0.07f);
        set(Occupation::Public, 0.05f);
        break;
    case PopDistrict::Bungalow:
        set(Occupation::Teacher, 0.4f); set(Occupation::Retail, 0.3f); set(Occupation::Trades, 0.3f);
        break;
    case PopDistrict::Industrial:
        set(Occupation::Warehouse, 0.7f); set(Occupation::Trades, 0.12f); set(Occupation::Driver, 0.1f);
        set(Occupation::Security, 0.05f); set(Occupation::Food, 0.03f);
        break;
    case PopDistrict::Town:
        set(Occupation::Retail, 0.25f); set(Occupation::Food, 0.2f); set(Occupation::Bar, 0.08f);
        set(Occupation::Teacher, 0.12f); set(Occupation::Health, 0.1f); set(Occupation::Trades, 0.1f);
        set(Occupation::Public, 0.08f); set(Occupation::Warehouse, 0.07f);
        break;
    case PopDistrict::Country: set(Occupation::Warehouse, 1.0f); break; // farm work
    case PopDistrict::Park: set(Occupation::Public, 1.0f); break;
    default: break;
    }
    return m;
}

int jobsFor(PopDistrict kind, float density, uint64_t seed, bool farm)
{
    Random rng(mixHash(seed, 0x10B5));
    switch (kind) {
    case PopDistrict::Downtown: return 1300 + int(2400.0f * density) + rng.range(0, 300);
    case PopDistrict::Midrise: return 160 + rng.range(0, 120);
    case PopDistrict::Neighbour: return 12 + rng.range(0, 22);
    case PopDistrict::Bungalow: return rng.range(0, 4);
    case PopDistrict::Industrial: return 110 + rng.range(0, 120);
    case PopDistrict::Town: return 14 + int(30.0f * density) + rng.range(0, 12);
    case PopDistrict::Country: return farm ? rng.range(1, 3) : 0;
    case PopDistrict::Park: return rng.range(1, 4);
    default: return 0;
    }
}

uint16_t amenitiesFor(PopDistrict kind, uint64_t seed)
{
    Random rng(mixHash(seed, 0xA4E1));
    uint16_t a = 0;
    auto maybe = [&](Amenity am, float p) {
        if (rng.chance(p))
            a = uint16_t(a | am);
    };
    switch (kind) {
    case PopDistrict::Downtown:
        maybe(AmDiner, 0.7f); maybe(AmBar, 0.35f); maybe(AmGym, 0.25f); maybe(AmClub, 0.08f);
        maybe(AmGrocery, 0.3f); maybe(AmChurch, 0.04f); maybe(AmLateBar, 0.06f); maybe(AmHospital, 0.01f);
        break;
    case PopDistrict::Midrise:
        maybe(AmDiner, 0.45f); maybe(AmBar, 0.4f); maybe(AmGym, 0.15f); maybe(AmClub, 0.06f);
        maybe(AmGrocery, 0.35f); maybe(AmChurch, 0.06f); maybe(AmLateBar, 0.08f); maybe(AmSchool, 0.04f);
        maybe(AmHospital, 0.01f);
        break;
    case PopDistrict::Neighbour:
        maybe(AmDiner, 0.25f); maybe(AmBar, 0.35f); maybe(AmGym, 0.05f); maybe(AmGrocery, 0.4f);
        maybe(AmChurch, 0.1f); maybe(AmSchool, 0.05f); maybe(AmLateBar, 0.03f);
        break;
    case PopDistrict::Bungalow:
        maybe(AmGrocery, 0.06f); maybe(AmChurch, 0.06f); maybe(AmSchool, 0.05f); maybe(AmBar, 0.05f);
        break;
    case PopDistrict::Industrial: maybe(AmDiner, 0.08f); maybe(AmBar, 0.06f); break;
    case PopDistrict::Town:
        maybe(AmDiner, 0.25f); maybe(AmBar, 0.25f); maybe(AmGrocery, 0.25f); maybe(AmChurch, 0.12f);
        maybe(AmSchool, 0.05f); maybe(AmGym, 0.05f);
        break;
    default: break;
    }
    if (a & AmLateBar)
        a = uint16_t(a | AmBar);
    return a;
}

int householdSizeFor(PopDistrict kind)
{
    switch (kind) {
    case PopDistrict::Downtown: return 2;
    case PopDistrict::Midrise: return 2;
    case PopDistrict::Neighbour: return 3;
    case PopDistrict::Bungalow: return 3;
    case PopDistrict::Industrial: return 1;
    case PopDistrict::Town: return 3;
    case PopDistrict::Country: return 4;
    default: return 2;
    }
}

// How far people will travel to each kind of job (metres; e^-d/L).
float commuteScale(Occupation o)
{
    switch (o) {
    case Occupation::Office: return 6500.0f;
    case Occupation::Retail: return 1600.0f;
    case Occupation::Food: return 1900.0f;
    case Occupation::Bar: return 2600.0f;
    case Occupation::Warehouse: return 5000.0f;
    case Occupation::Trades: return 6000.0f;
    case Occupation::Health: return 4500.0f;
    case Occupation::Teacher: return 3000.0f;
    case Occupation::Public: return 5000.0f;
    case Occupation::Driver: return 6000.0f;
    case Occupation::Security: return 4500.0f;
    case Occupation::Stadium: return 5000.0f;
    default: return 3000.0f;
    }
}

// Who someone is before they get a job: age, sex and whether they look for work.
struct Core {
    int age = 30;
    bool female = false;
    Occupation status = Occupation::Unemployed; // Child, Student, Retired, Unemployed, Homemaker, or Office = "works"
};

Core coreOf(const BlockCensus& b, int bx, int bz, int unit)
{
    const int hs = std::max<int>(1, b.householdSize);
    const int household = unit / hs, slot = unit % hs;
    const uint64_t family = hashOf(blockSeed(bx, bz), household, 0xFA);
    Random fam(family);
    // The household head: an adult; downtown skews young, bungalows older.
    float young = b.kind == PopDistrict::Downtown || b.kind == PopDistrict::Midrise ? 0.55f : 0.3f;
    const int headAge = fam.chance(young) ? fam.range(21, 38) : fam.chance(0.7f) ? fam.range(35, 64) : fam.range(65, 92);
    const bool headFemale = fam.chance(0.5f);
    Random me(hashOf(family, slot, 0xC0));
    Core c;
    if (slot == 0) {
        c.age = headAge;
        c.female = headFemale;
    } else if (slot == 1) {
        c.age = std::clamp(headAge + me.range(-5, 5), 18, 95);
        c.female = me.chance(0.85f) ? !headFemale : headFemale;
    } else if (headAge >= 26 && headAge <= 54) {
        // A grown son or daughter still at home, or a younger sibling or cousin: Redline has no children (vvslov's rule).
        c.age = std::max(18, headAge - me.range(18, 30));
        c.female = me.chance(0.5f);
    } else {
        c.age = headAge >= 65 ? me.range(30, 55) : me.range(66, 90); // a grown child, or a grandparent
        c.female = me.chance(0.55f);
    }
    if (c.age < 16)
        c.status = Occupation::Child;
    else if (c.age < 22)
        c.status = me.chance(0.68f) ? Occupation::Student : Occupation::Office;
    else if (c.age < 65) {
        const float r = me.unit();
        c.status = r < 0.86f ? Occupation::Office : r < 0.92f ? Occupation::Unemployed : r < 0.97f ? Occupation::Homemaker : Occupation::Student;
    } else
        c.status = me.chance(0.18f) && c.age < 75 ? Occupation::Office : Occupation::Retired;
    return c;
}

std::array<Heritage, 3> districtHeritage(int district, PopDistrict kind)
{
    if (district < 0) {
        // Downstate towns and farms.
        static const std::array<Heritage, 3> towns{Heritage::German, Heritage::Irish, Heritage::Swedish};
        return kind == PopDistrict::Country ? std::array<Heritage, 3>{Heritage::German, Heritage::Swedish, Heritage::Mexican} : towns;
    }
    Random r(hashOf(0xE7411C, district));
    std::array<Heritage, 3> h{};
    for (auto& x : h)
        x = Heritage(r.range(0, int(Heritage::Count) - 1));
    return h;
}

const char* kOccupationNames[] = {"child", "student", "retired", "unemployed", "homemaker", "office worker",
                                  "shop worker", "cook/server", "bartender", "warehouse worker", "tradesman",
                                  "nurse/medic", "teacher", "city worker", "driver", "security guard",
                                  "ballpark worker"};

} // namespace

const char* occupationName(Occupation o) { return kOccupationNames[size_t(o)]; }

bool worksOutside(Occupation o) { return int(o) >= int(Occupation::Office); }

Census::Census(const World& world) : m_world(world)
{
    const auto t0 = std::chrono::steady_clock::now();
    m_side = std::min(world.blocksPerSide(), 511);
    buildBlocks();
    matchJobs();
    m_buildMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

const BlockCensus& Census::block(int bx, int bz) const
{
    static const BlockCensus none;
    if (!inside(bx, bz))
        return none;
    return m_blocks[size_t(bx) * size_t(m_side) + size_t(bz)];
}

void Census::buildBlocks()
{
    const World& w = m_world;
    m_blocks.assign(size_t(m_side) * size_t(m_side), BlockCensus{});
    const float half = w.settings().blockSize * 0.5f;
    uint32_t next = 0;
    std::vector<uint16_t> landmarkOf(m_blocks.size(), 0);
    for (const LandmarkPlacement& lm : w.landmarks())
        for (int x = lm.bx0; x <= lm.bx1; ++x)
            for (int z = lm.bz0; z <= lm.bz1; ++z)
                if (inside(x, z))
                    landmarkOf[size_t(x) * size_t(m_side) + size_t(z)] = uint16_t(int(lm.id));
    for (int bx = 0; bx < m_side; ++bx)
        for (int bz = 0; bz < m_side; ++bz) {
            BlockCensus& b = m_blocks[size_t(bx) * size_t(m_side) + size_t(bz)];
            const BlockKind bk = w.blockKind(bx, bz);
            const glm::vec2 c = w.blockMin(bx, bz) + glm::vec2(half);
            const uint64_t seed = blockSeed(bx, bz);
            b.firstResident = next;
            if (bk == BlockKind::Water || bk == BlockKind::River || bk == BlockKind::Corridor) {
                b.kind = PopDistrict::Country;
                continue;
            }
            b.kind = popDistrict(w, c);
            if (const District* d = w.districtAt(c)) {
                const auto& all = w.districts();
                for (size_t i = 0; i < all.size(); ++i)
                    if (&all[i] == d)
                        b.district = int8_t(i);
            }
            const float density = w.density(c);
            const bool farm = bk == BlockKind::Rural && Random(mixHash(seed, 0xFA4)).chance(0.22f) &&
                              w.groundHeight(c) > 0.5f && w.groundHeight(c) < 220.0f;
            const uint16_t lm = landmarkOf[size_t(bx) * size_t(m_side) + size_t(bz)];
            int homes = 0, jobs = 0;
            uint16_t am = 0;
            if (lm != 0 || bk == BlockKind::Landmark) {
                const auto id = LandmarkId(lm);
                if (id == LandmarkId::WrigglyField || id == LandmarkId::ShoulderField) {
                    am = AmStadium;
                    jobs = 260;
                    m_stadiums.emplace_back(bx, bz);
                } else
                    jobs = 90;
            } else if (bk == BlockKind::Shore) {
                am = uint16_t(AmBeach | AmPark);
                jobs = 6;
            } else if (bk == BlockKind::Park) {
                am = AmPark;
                jobs = jobsFor(PopDistrict::Park, density, seed, false);
            } else if (bk == BlockKind::Urban || (bk == BlockKind::Rural && farm)) {
                const PopDistrict kind = bk == BlockKind::Rural ? PopDistrict::Country : b.kind;
                homes = homesFor(kind, density, seed, farm);
                jobs = jobsFor(kind, density, seed, farm);
                am = amenitiesFor(kind, seed);
                if (am & AmHospital)
                    jobs += 380;
                if (am & AmSchool)
                    jobs += 45;
            }
            b.homes = uint16_t(std::min(homes, 12000));
            b.jobs = uint16_t(std::min(jobs, 60000));
            b.amenities = am;
            b.householdSize = uint8_t(householdSizeFor(b.kind));
            next += b.homes;
        }
    m_work.assign(next, kNoWork);
    m_job.assign(next, uint8_t(Occupation::Unemployed));
}

void Census::matchJobs()
{
    const World& w = m_world;
    const size_t nb = m_blocks.size();
    // Job slots by kind on every block.
    std::vector<std::array<uint16_t, kOccupations>> capacity(nb);
    std::array<std::vector<uint32_t>, kOccupations> blocksOf;          // blocks with this kind of job
    std::array<std::vector<double>, kOccupations> cumulative;          // running total of slots (weighted picks)
    std::array<double, kOccupations> totalOf{};
    const std::array<std::pair<int, int>, 0> none{};
    (void)none;
    for (size_t i = 0; i < nb; ++i) {
        const BlockCensus& b = m_blocks[i];
        if (b.jobs == 0)
            continue;
        JobMix mix{};
        if (b.amenities & AmStadium) {
            mix[size_t(Occupation::Stadium)] = 0.8f;
            mix[size_t(Occupation::Food)] = 0.2f;
        } else if (b.homes == 0 && b.kind != PopDistrict::Park && !(b.amenities & AmBeach) && b.kind != PopDistrict::Industrial) {
            mix[size_t(Occupation::Public)] = 0.5f; // a landmark: museum and tower staff
            mix[size_t(Occupation::Security)] = 0.2f;
            mix[size_t(Occupation::Retail)] = 0.3f;
        } else if (b.amenities & AmBeach) {
            mix[size_t(Occupation::Public)] = 0.5f;
            mix[size_t(Occupation::Food)] = 0.5f;
        } else
            mix = mixFor(b.kind);
        int jobs = b.jobs;
        if (b.amenities & AmHospital) {
            capacity[i][size_t(Occupation::Health)] = 380;
            jobs -= 380;
        }
        if (b.amenities & AmSchool) {
            capacity[i][size_t(Occupation::Teacher)] = uint16_t(capacity[i][size_t(Occupation::Teacher)] + 45);
            jobs -= 45;
        }
        float sum = 0.0f;
        for (float f : mix)
            sum += f;
        if (sum <= 0.0f)
            continue;
        for (int o = 0; o < kOccupations; ++o)
            capacity[i][size_t(o)] = uint16_t(capacity[i][size_t(o)] + int(std::round(float(jobs) * mix[size_t(o)] / sum)));
    }
    for (size_t i = 0; i < nb; ++i)
        for (int o = 0; o < kOccupations; ++o)
            if (capacity[i][size_t(o)] > 0) {
                blocksOf[size_t(o)].push_back(uint32_t(i));
                totalOf[size_t(o)] += capacity[i][size_t(o)];
                cumulative[size_t(o)].push_back(totalOf[size_t(o)]);
                m_totalJobs += capacity[i][size_t(o)];
            }
    std::vector<std::array<uint16_t, kOccupations>> used(nb);
    const float pitch = w.pitch();
    auto distance = [&](uint32_t a, int hx, int hz) {
        const int ax = int(a / uint32_t(m_side)), az = int(a % uint32_t(m_side));
        return std::hypot(float(ax - hx), float(az - hz)) * pitch;
    };
    // Which kind of job people go for: what the island offers, tilted by age.
    double totalJobs = 0.0;
    for (double t : totalOf)
        totalJobs += t;
    for (int bx = 0; bx < m_side; ++bx)
        for (int bz = 0; bz < m_side; ++bz) {
            const BlockCensus& b = m_blocks[size_t(bx) * size_t(m_side) + size_t(bz)];
            for (int unit = 0; unit < b.homes; ++unit) {
                const uint32_t index = b.firstResident + uint32_t(unit);
                const Core core = coreOf(b, bx, bz, unit);
                if (core.status != Occupation::Office) {
                    m_job[index] = uint8_t(core.status);
                    continue;
                }
                Random rng(hashOf(blockSeed(bx, bz), unit, 0x10B));
                // The kind of job: by the island's share of each, young people more in bars and kitchens.
                std::array<double, kOccupations> want{};
                double wsum = 0.0;
                for (int o = int(Occupation::Office); o < kOccupations; ++o) {
                    double f = totalOf[size_t(o)];
                    const auto oc = Occupation(o);
                    if (core.age < 30 && (oc == Occupation::Bar || oc == Occupation::Food || oc == Occupation::Retail || oc == Occupation::Driver))
                        f *= 1.6;
                    if (core.age >= 55 && (oc == Occupation::Bar || oc == Occupation::Driver))
                        f *= 0.5;
                    if (core.age < 22 && (oc == Occupation::Office || oc == Occupation::Health || oc == Occupation::Teacher))
                        f *= 0.25;
                    want[size_t(o)] = f;
                    wsum += f;
                }
                if (wsum <= 0.0)
                    continue;
                double r = double(rng.unit()) * wsum;
                int kind = int(Occupation::Office);
                for (int o = int(Occupation::Office); o < kOccupations; ++o) {
                    if (r < want[size_t(o)]) {
                        kind = o;
                        break;
                    }
                    r -= want[size_t(o)];
                }
                const auto& list = blocksOf[size_t(kind)];
                const auto& cum = cumulative[size_t(kind)];
                if (list.empty())
                    continue;
                const float scale = commuteScale(Occupation(kind));
                // Candidates: some anywhere on the island (by size), some close to home.
                uint32_t best = kNoWork;
                float bestScore = -1.0f;
                auto consider = [&](uint32_t cand) {
                    const float cap = float(capacity[cand][size_t(kind)]);
                    if (cap <= 0.0f)
                        return;
                    const float free = std::max(0.02f, 1.0f - float(used[cand][size_t(kind)]) / cap);
                    const float score = free * std::sqrt(cap) * std::exp(-distance(cand, bx, bz) / scale) * rng.range(0.7f, 1.3f);
                    if (score > bestScore) {
                        bestScore = score;
                        best = cand;
                    }
                };
                for (int k = 0; k < 6; ++k) {
                    const double t = double(rng.unit()) * cum.back();
                    const size_t at = size_t(std::lower_bound(cum.begin(), cum.end(), t) - cum.begin());
                    consider(list[std::min(at, list.size() - 1)]);
                }
                const int reach = std::max(2, int(scale * 0.5f / pitch));
                for (int k = 0; k < 14; ++k) {
                    const int x = bx + rng.range(-reach, reach), z = bz + rng.range(-reach, reach);
                    if (inside(x, z))
                        consider(uint32_t(size_t(x) * size_t(m_side) + size_t(z)));
                }
                if (best == kNoWork) {
                    m_job[index] = uint8_t(Occupation::Unemployed);
                    continue;
                }
                used[best][size_t(kind)] = uint16_t(std::min<int>(65535, used[best][size_t(kind)] + 1));
                m_work[index] = best;
                m_job[index] = uint8_t(kind);
                ++m_employed;
            }
        }
    // Who works where (CSR).
    m_workerStart.assign(nb + 1, 0);
    for (uint32_t wk : m_work)
        if (wk != kNoWork)
            ++m_workerStart[wk + 1];
    for (size_t i = 0; i < nb; ++i)
        m_workerStart[i + 1] += m_workerStart[i];
    m_workers.assign(m_workerStart.back(), kNobody);
    std::vector<uint32_t> fill(m_workerStart.begin(), m_workerStart.end() - 1);
    for (int bx = 0; bx < m_side; ++bx)
        for (int bz = 0; bz < m_side; ++bz) {
            const BlockCensus& b = m_blocks[size_t(bx) * size_t(m_side) + size_t(bz)];
            for (int unit = 0; unit < b.homes; ++unit) {
                const uint32_t wk = m_work[b.firstResident + uint32_t(unit)];
                if (wk != kNoWork)
                    m_workers[fill[wk]++] = residentOn(bx, bz, unit);
            }
        }
}

ResidentId Census::residentOn(int bx, int bz, int unit) const
{
    if (!inside(bx, bz) || unit < 0 || unit >= block(bx, bz).homes || unit > 0x3FFF)
        return kNobody;
    return (uint32_t(bx) << 23) | (uint32_t(bz) << 14) | uint32_t(unit) | (bx == 0 && bz == 0 && unit == 0 ? 0u : 0u);
}

std::pair<const ResidentId*, int> Census::workersOn(int bx, int bz) const
{
    if (!inside(bx, bz) || m_workerStart.empty())
        return {nullptr, 0};
    const size_t i = size_t(bx) * size_t(m_side) + size_t(bz);
    return {m_workers.data() + m_workerStart[i], int(m_workerStart[i + 1] - m_workerStart[i])};
}

bool Census::valid(ResidentId id) const
{
    const int bx = blockXOf(id), bz = blockZOf(id), unit = unitOf(id);
    return inside(bx, bz) && unit < block(bx, bz).homes && !(bx == 0 && bz == 0); // block (0,0) is open sea
}

uint32_t Census::indexOf(ResidentId id) const
{
    return block(blockXOf(id), blockZOf(id)).firstResident + uint32_t(unitOf(id));
}

glm::vec2 Census::doorOn(int bx, int bz, uint64_t seed) const
{
    // A point on the sidewalk side of the block's frontage, a step in from the kerb line.
    const World& w = m_world;
    const glm::vec2 lo = w.blockMin(bx, bz);
    const float size = w.settings().blockSize;
    Random r(mixHash(seed, 0xD004));
    const int side = r.range(0, 3);
    const float along = r.range(6.0f, size - 6.0f);
    const float in = w.settings().sidewalkWidth + 0.3f; // the building line, at the sidewalk's inner edge
    switch (side) {
    case 0: return lo + glm::vec2(along, in);
    case 1: return lo + glm::vec2(along, size - in);
    case 2: return lo + glm::vec2(in, along);
    default: return lo + glm::vec2(size - in, along);
    }
}

bool Census::nearest(int bx, int bz, uint16_t amenity, int radius, uint64_t seed, int& outBx, int& outBz) const
{
    // Ring by ring; among the first few found, pick one by seed.
    std::array<std::pair<int, int>, 4> found{};
    int n = 0;
    for (int r = 0; r <= radius && n < 4; ++r) {
        for (int dx = -r; dx <= r && n < 4; ++dx)
            for (int dz = -r; dz <= r && n < 4; ++dz) {
                if (std::max(std::abs(dx), std::abs(dz)) != r)
                    continue;
                const int x = bx + dx, z = bz + dz;
                if (inside(x, z) && (block(x, z).amenities & amenity))
                    found[size_t(n++)] = {x, z};
            }
        if (n >= 2)
            break;
    }
    if (n == 0)
        return false;
    const auto& f = found[size_t(mixHash(seed, amenity) % uint64_t(n))];
    outBx = f.first;
    outBz = f.second;
    return true;
}

Resident Census::resident(ResidentId id) const
{
    Resident r = baseResident(id);
    if (m_changes && r.id != kNobody)
        m_changes->apply(*this, r);
    return r;
}

Resident Census::baseResident(ResidentId id) const
{
    Resident r;
    if (!valid(id))
        return r;
    const int bx = blockXOf(id), bz = blockZOf(id), unit = unitOf(id);
    const BlockCensus& b = block(bx, bz);
    r.id = id;
    r.homeBx = bx;
    r.homeBz = bz;
    r.unit = unit;
    const int hs = std::max<int>(1, b.householdSize);
    r.household = unit / hs;
    r.inHousehold = unit % hs;
    r.family = hashOf(blockSeed(bx, bz), r.household, 0xFA);
    r.seed = hashOf(r.family, r.inHousehold, 0x5EED);
    r.home = doorOn(bx, bz, r.family);
    const Core core = coreOf(b, bx, bz, unit);
    r.age = core.age;
    r.female = core.female;
    // Heritage: the neighbourhood's mix, the same for everyone at home (a roommate may differ).
    {
        const auto mix = districtHeritage(b.district, b.kind);
        Random h(mixHash(r.family, 0x4E7));
        const float x = h.unit();
        r.heritage = x < 0.42f ? mix[0] : x < 0.64f ? mix[1] : x < 0.78f ? mix[2] : Heritage(h.range(0, int(Heritage::Count) - 1));
    }
    Random rng(r.seed);
    const bool roommate = r.inHousehold == 1 && rng.chance(0.22f);
    const uint64_t surnameSeed = roommate ? mixHash(r.seed, 0x400) : r.family;
    Heritage hHer = r.heritage;
    if (roommate)
        hHer = Heritage(rng.range(0, int(Heritage::Count) - 1));
    r.last = familyName(hHer, surnameSeed);
    r.first = firstName(hHer, r.female, kGameYear - r.age, r.seed);
    r.nick = nickname(r.seed, r.female);

    // What they do.
    const uint32_t index = indexOf(id);
    r.job = Occupation(m_job[index]);
    const uint32_t wk = m_work[index];
    if (wk != kNoWork) {
        r.workBx = int(wk / uint32_t(m_side));
        r.workBz = int(wk % uint32_t(m_side));
        r.work = doorOn(r.workBx, r.workBz, hashOf(uint64_t(wk), uint64_t(r.job), mixHash(r.seed, 7) % 6));
    } else if (r.job == Occupation::Student || r.job == Occupation::Child) {
        int sx = 0, sz = 0;
        if (nearest(bx, bz, AmSchool, 14, r.family, sx, sz)) {
            r.workBx = sx;
            r.workBz = sz;
            r.work = doorOn(sx, sz, hashOf(uint64_t(sx), uint64_t(sz), 0x5C));
        }
    }
    Random s(mixHash(r.seed, 0x5F1F7));
    switch (r.job) {
    case Occupation::Office:
        r.shiftStart = std::clamp(8.4f + (s.unit() + s.unit() + s.unit() - 1.5f) * 1.1f, 6.5f, 10.5f);
        r.shiftLength = s.range(8.0f, 9.25f);
        r.workDays = 0x1F;
        r.workFromHomeFridays = s.chance(0.3f);
        break;
    case Occupation::Retail:
        r.shiftStart = s.chance(0.6f) ? s.range(9.0f, 10.25f) : s.range(11.75f, 13.0f);
        r.shiftLength = 8.5f;
        r.workDays = uint8_t(0x7F & ~(1u << s.range(0, 6)) & ~(1u << s.range(0, 6)));
        break;
    case Occupation::Food:
        if (s.chance(0.55f)) {
            r.shiftStart = s.range(5.25f, 6.75f);
            r.shiftLength = 8.5f;
        } else {
            r.shiftStart = s.range(14.75f, 16.25f);
            r.shiftLength = 7.5f;
        }
        r.workDays = uint8_t(0x7F & ~(1u << s.range(0, 6)) & ~(1u << s.range(0, 6)));
        break;
    case Occupation::Bar: {
        const bool late = r.workBx >= 0 && (block(r.workBx, r.workBz).amenities & AmLateBar);
        r.shiftStart = s.range(17.0f, 19.5f);
        r.shiftLength = (late ? 28.5f : 26.5f) - r.shiftStart + s.range(-0.25f, 0.25f);
        r.workDays = 0x7C | (s.chance(0.5f) ? 0x02 : 0x00); // Wednesday to Sunday, some Tuesdays
        break;
    }
    case Occupation::Warehouse: {
        const int shift = s.range(0, 9);
        r.shiftStart = shift < 5 ? 6.0f : shift < 8 ? 14.0f : 22.0f;
        r.shiftLength = 8.5f;
        r.workDays = uint8_t(0x1F | (s.chance(0.3f) ? 0x20 : 0));
        break;
    }
    case Occupation::Trades:
        r.shiftStart = s.range(6.5f, 7.25f);
        r.shiftLength = 8.5f;
        r.workDays = 0x1F;
        break;
    case Occupation::Health:
        r.shiftStart = s.chance(0.68f) ? 7.0f : 19.0f;
        r.shiftLength = 12.25f;
        r.workDays = uint8_t((s.chance(0.5f) ? 0x15 : 0x2A) | (s.chance(0.3f) ? 0x40 : 0)); // three or four days
        break;
    case Occupation::Teacher:
        r.shiftStart = s.range(7.25f, 7.75f);
        r.shiftLength = 8.25f;
        r.workDays = 0x1F;
        break;
    case Occupation::Public:
        r.shiftStart = s.range(5.5f, 7.0f);
        r.shiftLength = 8.5f;
        r.workDays = uint8_t(s.chance(0.2f) ? 0x7C : 0x1F);
        break;
    case Occupation::Driver:
        r.shiftStart = s.range(10.0f, 17.0f);
        r.shiftLength = s.range(6.0f, 9.0f);
        r.workDays = uint8_t(0x7F & ~(1u << s.range(0, 6)) & ~(1u << s.range(0, 6)));
        break;
    case Occupation::Security:
        r.shiftStart = s.chance(0.5f) ? 15.0f : 23.0f;
        r.shiftLength = 8.0f;
        r.workDays = uint8_t(0x7F & ~(1u << s.range(0, 6)) & ~(1u << s.range(0, 6)));
        break;
    case Occupation::Stadium: // game days only (Routine.h)
        r.shiftStart = 11.0f;
        r.shiftLength = 7.0f;
        r.workDays = 0;
        break;
    case Occupation::Student:
    case Occupation::Child:
        r.shiftStart = r.job == Occupation::Child ? 8.0f : s.range(7.75f, 9.5f);
        r.shiftLength = r.job == Occupation::Child ? 7.0f : s.range(5.0f, 7.0f);
        r.workDays = 0x1F;
        break;
    default:
        r.workDays = 0;
        break;
    }

    // Their nature and their free time.
    r.chrono = std::clamp((s.unit() + s.unit() - 1.0f) * 1.2f + (r.age < 30 ? 0.3f : r.age > 60 ? -0.4f : 0.0f), -1.0f, 1.0f);
    uint16_t hb = 0;
    auto maybe = [&](Hobby hob, float p) {
        if (s.chance(std::clamp(p, 0.0f, 1.0f)))
            hb = uint16_t(hb | hob);
    };
    const bool young = r.age < 35, old = r.age >= 62;
    const bool city = b.kind == PopDistrict::Downtown || b.kind == PopDistrict::Midrise;
    maybe(Gym, young ? 0.34f : old ? 0.08f : 0.2f);
    maybe(BarRegular, r.age >= 21 ? (old ? 0.14f : 0.22f) : 0.0f);
    maybe(Churchgoer, (old ? 0.38f : 0.16f) + (r.heritage == Heritage::Mexican || r.heritage == Heritage::Polish ||
                                                       r.heritage == Heritage::BlackAmerican || r.heritage == Heritage::Filipino
                                                   ? 0.12f
                                                   : 0.0f));
    maybe(ParkGoer, 0.3f);
    maybe(BeachGoer, young ? 0.35f : 0.18f);
    maybe(BallFan, r.female ? 0.11f : 0.19f);
    maybe(Clubber, r.age >= 21 && r.age < 36 ? (city ? 0.28f : 0.14f) : 0.0f);
    maybe(DogOwner, b.kind == PopDistrict::Bungalow || b.kind == PopDistrict::Town ? 0.34f : 0.18f);
    maybe(Jogger, young ? 0.18f : old ? 0.04f : 0.1f);
    maybe(Shopper, 0.26f);
    maybe(EatsOut, city ? 0.45f : 0.25f);
    if (r.chrono > 0.55f)
        hb = uint16_t(hb | NightOwl);
    if (r.job == Occupation::Child)
        hb = 0;
    r.hobbies = hb;
    const float carChance = b.kind == PopDistrict::Downtown ? 0.25f : b.kind == PopDistrict::Midrise ? 0.38f
                          : b.kind == PopDistrict::Neighbour ? 0.58f : 0.88f;
    r.car = r.age >= 17 && s.chance(carChance);

    // Their look: a civilian of their sex and age, dressed for their work.
    {
        const auto& looks = pedLooks();
        const int civilians = std::min(kCivilianLooks, int(looks.size()));
        const bool older = r.age >= 60;
        LookStyle want = LookStyle::Casual;
        if (older)
            want = LookStyle::Older;
        else if (r.job == Occupation::Office || r.job == Occupation::Health || r.job == Occupation::Teacher)
            want = LookStyle::Office;
        else if (r.has(Jogger) || r.has(Gym) || r.job == Occupation::Student)
            want = LookStyle::Sporty;
        int best = -1;
        float bestScore = -1.0f;
        for (int i = 0; i < civilians; ++i) {
            const PedLook& l = looks[size_t(i)];
            float score = l.female == r.female ? 4.0f : 0.0f;
            score += l.older == older ? 2.0f : 0.0f;
            score += lookStyle(l) == want ? 1.0f : 0.0f;
            score += float(mixHash(r.seed, uint64_t(i)) % 1000) / 1000.0f * 0.9f; // variety among the ones that fit
            if (score > bestScore) {
                bestScore = score;
                best = i;
            }
        }
        r.look = std::max(0, best);
    }
    return r;
}

} // namespace sandbox::life
