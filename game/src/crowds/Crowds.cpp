#include "crowds/Crowds.h"
#include "crowds/Club.h"

#include "Landmarks.h"
#include "Pedestrians.h"
#include "World.h"
#include "life/Life.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>

namespace sandbox::crowds {

namespace {

constexpr float kPi = 3.14159265f;

uint32_t hash32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}
float hash01(uint32_t x) { return float(hash32(x) & 0xFFFFFFu) / float(0x1000000); }

// Bearing round the field seen from above, clockwise from north (world -Z).
float bearing(glm::vec2 d) { return std::atan2(d.x, -d.y); }

uint64_t splitmix(uint64_t& s)
{
    uint64_t z = (s += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

const char* kFootballVisitors[] = {"Mittengan", "Whiskeyconsin", "Minnesnowta", "Debtroit", "Gnashville", "Dollars",
                                   "Filthadelphia", "New Yawn", "Floriduh", "Taxes"};

} // namespace

// ---- Football ----------------------------------------------------------------

double FootballGame::unit() { return double(splitmix(m_rng) >> 11) * (1.0 / 9007199254740992.0); }

void FootballGame::begin(uint64_t seed, float startHour, float endHour)
{
    *this = FootballGame{};
    m_rng = seed * 0x9E3779B97F4A7C15ull + 77;
    m_start = startHour;
    m_end = std::max(endHour, startHour + 2.0f);
    m_visitors = kFootballVisitors[splitmix(m_rng) % (sizeof(kFootballVisitors) / sizeof(kFootballVisitors[0]))];
    m_homeBall = unit() < 0.5;
    m_started = true;
}

std::string FootballGame::scoreLine() const
{
    char buf[128];
    if (m_over)
        std::snprintf(buf, sizeof buf, "Final: Bores %d, %s %d", m_home, m_visitors.c_str(), m_away);
    else
        std::snprintf(buf, sizeof buf, "Bores %d, %s %d, Q%d", m_home, m_visitors.c_str(), m_away, m_quarter);
    return buf;
}

float FootballGame::tension() const
{
    if (m_over || !m_started)
        return 0.0f;
    const float late = std::clamp((float(m_quarter) - 2.5f) / 1.5f, 0.0f, 1.0f);
    const int diff = std::abs(m_home - m_away);
    return late * (diff <= 3 ? 1.0f : diff <= 8 ? 0.6f : 0.15f);
}

void FootballGame::drivePlay(bool report, std::vector<Play>& out)
{
    // A drive is a handful of plays ending in a score, a punt or a turnover
    // (NFL: ~22% of drives end in a touchdown, ~16% a field goal, ~12% a turnover).
    Play p;
    p.homeBall = m_homeBall;
    p.quarter = m_quarter;
    ++m_drive;
    const double r = unit();
    bool ends = false;
    if (m_drive >= 3 + int(unit() * 6.0)) {
        ends = true;
        const double e = unit();
        if (e < 0.24) {
            p.kind = Play::Kind::Touchdown;
            (m_homeBall ? m_home : m_away) += 7;
        } else if (e < 0.42) {
            if (unit() < 0.86) {
                p.kind = Play::Kind::FieldGoal;
                (m_homeBall ? m_home : m_away) += 3;
            } else
                p.kind = Play::Kind::Missed;
        } else if (e < 0.55)
            p.kind = Play::Kind::Turnover;
        else
            p.kind = Play::Kind::Punt;
    } else
        p.kind = r < 0.07 ? Play::Kind::Sack : r < 0.16 ? Play::Kind::BigPlay : r < 0.6 ? Play::Kind::Pass : Play::Kind::Run;
    p.homeScore = m_home;
    p.awayScore = m_away;
    if (report)
        out.push_back(p);
    if (ends) {
        m_drive = 0;
        m_homeBall = !m_homeBall;
        ++m_drives;
        // About 11 drives a side; four quarters.
        const int q = std::min(4, 1 + m_drives / 6);
        if (q != m_quarter) {
            m_quarter = q;
            if (report)
                out.push_back({Play::Kind::Quarter, m_homeBall, m_home, m_away, m_quarter});
        }
        if (m_drives >= 24 && m_home != m_away) {
            m_over = true;
            if (report)
                out.push_back({Play::Kind::Final, m_homeBall, m_home, m_away, m_quarter});
        }
    }
}

void FootballGame::step(float hour, float dt, bool live, std::vector<Play>& out)
{
    if (!m_started || m_over || hour < m_start)
        return;
    const float target = std::clamp((hour - m_start) / (m_end - m_start), 0.0f, 1.2f);
    auto progress = [&] { return float(m_drives) / 24.0f; };
    if (!live || progress() + 1.0f / 24.0f < target) {
        int guard = 0;
        while (!m_over && progress() + (live ? 0.5f / 24.0f : 0.0f) < target && guard++ < 600)
            drivePlay(false, out);
        while (!m_over && target >= 1.2f && guard++ < 900)
            drivePlay(false, out);
        if (!live)
            return;
    }
    m_wait -= dt;
    if (m_wait > 0.0f || progress() > target + 0.5f / 24.0f)
        return;
    drivePlay(true, out);
    m_wait = paceSeconds * float(0.6 + 0.8 * unit());
}

// ---- Venues ------------------------------------------------------------------

CrowdSystem::CrowdSystem(const World& world, life::LifeSystem* life) : m_world(world), m_life(life), m_night(world, life)
{
    for (const LandmarkPlacement& l : world.landmarks()) {
        if (l.id != LandmarkId::WrigglyField && l.id != LandmarkId::ShoulderField)
            continue;
        Venue v;
        buildVenue(l, v);
        if (!v.seats.empty())
            m_venues.push_back(std::move(v));
    }
    m_forcedStart.assign(m_venues.size(), -1.0f);
    m_clubs = std::make_unique<Clubs>();
    m_clubs->build(world, m_night);
}

CrowdSystem::~CrowdSystem() = default;

void CrowdSystem::buildVenue(const LandmarkPlacement& l, Venue& v)
{
    const float k = m_world.settings().kerbHeight;
    v.landmark = l.id;
    v.name = l.name;
    v.football = l.id == LandmarkId::ShoulderField;
    v.team = v.football ? "Bores" : "Grubs";
    v.min = l.min;
    v.max = l.max;
    v.focus = landmarkFieldFocus(l, k);
    const glm::vec2 focus{v.focus.x, v.focus.z};
    // The bowl's size for the wave: the seats' mean distance from the field.
    double sumR = 0.0;
    size_t nR = 0;
    const float seatPitch = 0.56f; // a seat's width, centre to centre
    for (const SeatingBank& b : landmarkSeating(l, k)) {
        if (b.rows <= 0)
            continue;
        const glm::vec2 t = glm::normalize(b.b - b.a);
        const float len = glm::length(b.b - b.a);
        const float stepD = b.depth / float(b.rows), stepH = (b.y1 - b.y0) / float(b.rows);
        const float yaw = std::atan2(-b.back.x, -b.back.y); // facing the field
        const int perRow = int((len - 0.6f) / seatPitch);
        for (int r = 0; r < b.rows; ++r) {
            const float stepTop = b.y0 + stepH * float(r + 1);
            const glm::vec2 rowFront = b.a + b.back * (stepD * float(r));
            // Feet on the step, in front of the seat (the seat sits at 0.65 of the step's depth).
            const glm::vec2 feetLine = rowFront + b.back * std::max(stepD * 0.65f - 0.42f, stepD * 0.2f);
            uint32_t sectionFirst = uint32_t(v.seats.size());
            Section sec;
            sec.first = sectionFirst;
            sec.deck = uint8_t(b.deck);
            for (int i = 0; i < perRow; ++i) {
                // An aisle every 14 seats.
                if (i % 15 == 14)
                    continue;
                const glm::vec2 at = feetLine + t * (0.3f + seatPitch * (float(i) + 0.5f));
                Seat s;
                s.feet = {at.x, stepTop, at.y};
                s.yaw = yaw;
                s.seatHeight = 0.45f;
                s.deck = uint8_t(b.deck);
                s.around = bearing(at - focus);
                s.section = uint16_t(v.sections.size());
                sumR += double(glm::length(at - focus));
                ++nR;
                v.seats.push_back(s);
                sec.bounds.include(s.feet - glm::vec3(0.4f, 0.0f, 0.4f));
                sec.bounds.include(s.feet + glm::vec3(0.4f, 1.9f, 0.4f));
                if (v.seats.size() - sectionFirst >= 22 || i + 1 >= perRow) {
                    sec.count = uint32_t(v.seats.size()) - sec.first;
                    if (sec.count > 0)
                        v.sections.push_back(sec);
                    sectionFirst = uint32_t(v.seats.size());
                    sec = Section{};
                    sec.first = sectionFirst;
                    sec.deck = uint8_t(b.deck);
                }
            }
        }
    }
    const float meanR = nR ? float(sumR / double(nR)) : 60.0f;
    v.ringLength = 2.0f * kPi * meanR;
    for (Seat& s : v.seats)
        s.around = (s.around < 0.0f ? s.around + 2.0f * kPi : s.around) * meanR;
}

float CrowdSystem::rand01()
{
    m_seed = hash32(m_seed + 0x9E3779B9u);
    return float(m_seed & 0xFFFFFFu) / float(0x1000000);
}

void CrowdSystem::planDay(Venue& v, int day)
{
    v.day = day;
    v.fans.clear();
    v.gameDay = false;
    v.waveOn = false;
    v.stretchUntil = 0.0f;
    const size_t vi = size_t(&v - m_venues.data());
    float start = -1.0f, end = -1.0f;
    if (vi < m_forcedStart.size() && m_forcedStart[vi] >= 0.0f && day == m_forcedDay) {
        start = m_forcedStart[vi];
        end = start + (v.football ? 3.25f : 3.05f);
    } else if (m_life) {
        const life::GameDay g = m_life->gameOn(day);
        if (g.on && g.football == v.football) {
            start = g.start;
            end = g.end;
        }
    }
    if (start < 0.0f)
        return;
    v.gameDay = true;
    v.gameStart = start;
    v.gameEnd = end;
    // Tickets sold: weekends and summer sell out, cold weeknights in April don't.
    const uint32_t ds = hash32(uint32_t(day) * 2654435761u ^ uint32_t(v.landmark));
    float a = 0.74f + 0.1f * hash01(ds);
    if (m_life) {
        const life::DayContext c = m_life->context(day);
        if (c.weekday >= 5)
            a += 0.16f;
        if (c.weekday == 4)
            a += 0.08f;
        if (c.tempC < 10.0f && !v.football)
            a -= 0.14f;
        else if (c.tempC > 22.0f)
            a += 0.06f;
        if (c.wet)
            a -= 0.12f;
    }
    if (v.football)
        a = 0.93f + 0.07f * hash01(ds ^ 0xF00Du); // the Bores sell out
    v.attendance = std::clamp(a, 0.4f, 1.0f);
    // Who sits where: seats sold in groups of 2-5 together, the order they fill in.
    v.order.clear();
    std::vector<uint32_t> groups;
    for (uint32_t i = 0; i < v.seats.size();) {
        groups.push_back(i);
        i += 2 + hash32(ds ^ i) % 4u;
    }
    for (size_t i = groups.size(); i > 1; --i)
        std::swap(groups[i - 1], groups[hash32(ds + uint32_t(i)) % uint32_t(i)]);
    for (size_t g = 0; g < groups.size(); ++g) {
        const uint32_t from = groups[g];
        uint32_t to = from + 2 + hash32(ds ^ from) % 4u;
        to = std::min<uint32_t>(to, uint32_t(v.seats.size()));
        for (uint32_t s = from; s < to; ++s)
            v.order.push_back(s);
    }
    if (v.football)
        v.footballGame.begin(uint64_t(day) * 31 + 7, start, end);
    else
        v.ballgame.begin(uint64_t(day) * 17 + 3, start, end);
    v.nextWaveCheck = m_time + 120.0f;
}

void CrowdSystem::fill(Venue& v, float hour)
{
    // Gates open 90 minutes before; most are in by the first pitch; a few
    // straggle in through the 2nd; after the last out they're gone in ~40 minutes.
    float share = 0.0f;
    const bool over = v.football ? v.footballGame.over() : v.ballgame.over();
    if (hour >= v.gameStart - 1.5f && hour < v.gameStart)
        share = 0.85f * std::pow((hour - (v.gameStart - 1.5f)) / 1.5f, 1.3f);
    else if (hour >= v.gameStart && !over)
        share = std::min(1.0f, 0.85f + 0.15f * (hour - v.gameStart) / 0.5f);
    if (over || hour > v.gameEnd + 0.2f) {
        if (v.overAt < 0.0f)
            v.overAt = hour;
        share = std::max(0.0f, 1.0f - (hour - v.overAt) / 0.65f);
    }
    // Early leavers in a blowout.
    if (!v.football && !over && v.ballgame.inning() >= 8 && std::abs(v.ballgame.homeScore() - v.ballgame.awayScore()) >= 6)
        share *= 0.8f;
    const size_t want = std::min(v.order.size(), size_t(float(v.order.size()) * v.attendance * share));
    // Fans come in (and go) in the order of their tickets, so the bowl fills naturally.
    while (v.fans.size() > want)
        v.fans.pop_back();
    while (v.fans.size() < want) {
        Fan f;
        f.seat = v.order[v.fans.size()];
        f.seed = hash32(f.seat * 7919u + uint32_t(v.day) * 104729u);
        f.look = uint8_t(f.seed % uint32_t(kCivilianLooks));
        f.variant = uint8_t((f.seed >> 8) % uint32_t(kPoseVariants));
        // Road fans: about one in eight, sitting together (by section).
        const uint16_t sec = v.seats[f.seat].section;
        f.visitor = hash01(uint32_t(sec) * 31u + uint32_t(v.day)) < 0.18f && hash01(f.seed ^ 0xA11u) < 0.7f;
        const float r = hash01(f.seed ^ 0x1D1Eu);
        f.idle = r < 0.62f ? Pose::Sit : r < 0.82f ? Pose::SitTalk : Pose::SitDrink;
        // In the bleachers a few stand the whole game.
        if (v.seats[f.seat].deck == 2 && r > 0.93f)
            f.idle = Pose::Stand;
        f.pose = f.idle;
        f.poseStart = m_time;
        f.until = 0.0f;
        f.phase = hash01(f.seed ^ 0xF4A5Eu) * 6.0f;
        v.fans.push_back(f);
    }
}

void CrowdSystem::react(Venue& v, float homeGood, float playStrength, bool boo, const std::string& text, int index)
{
    // Each fan answers in their own way and their own time: a beat late,
    // some on their feet, some clapping from their seats, the other side's
    // fans the other way round.
    for (Fan& f : v.fans) {
        float strength = playStrength;
        const float r = hash01(f.seed ^ uint32_t(m_time * 37.0f));
        const float delay = 0.08f + 0.5f * hash01(f.seed ^ uint32_t(m_time * 11.0f) ^ 0xDE1Au);
        float good = f.visitor ? -homeGood : homeGood;
        // Some fans live and die with every pitch; some are here for the hot dogs.
        const float keen = hash01(f.seed ^ 0x6EE7u);
        if (keen < 0.08f && !boo)
            continue;
        strength = std::min(1.0f, strength * (0.7f + 0.6f * keen));
        Pose p = f.idle;
        float hold = 2.0f + 4.0f * r;
        if (boo) {
            if (f.visitor)
                continue;
            if (r < 0.55f * strength + 0.2f)
                p = r < 0.12f ? Pose::StandBoo : r < 0.2f ? Pose::StandPoint : Pose::SitBoo;
            hold = 2.5f + 2.5f * r;
        } else if (good > 0.0f) {
            const float s = good * strength;
            if (r < s * 0.95f)
                p = Pose::StandCheer;
            else if (r < s * 1.2f + 0.15f)
                p = r < 0.5f * (s + 0.3f) ? Pose::StandClap : Pose::SitClap;
            else if (r < s + 0.3f)
                p = Pose::SitCheer;
            hold = 2.0f + 6.0f * s * (0.6f + 0.8f * r);
        } else if (good < 0.0f) {
            const float s = -good * strength;
            if (r < s * 0.65f)
                p = f.idle == Pose::Stand ? Pose::StandGroan : Pose::SitGroan;
            else if (r < s * 0.75f)
                p = Pose::SitBoo;
            hold = 1.5f + 2.5f * r;
        } else
            continue;
        if (p == f.idle)
            continue;
        f.pose = p;
        f.poseStart = m_time + delay;
        f.until = f.poseStart + hold;
    }
    const float strength = playStrength;
    v.excitement = std::clamp(v.excitement + strength * (homeGood > 0.0f ? 0.8f : 0.4f), 0.0f, 1.0f);
    CrowdMoment m;
    m.venue = index;
    m.strength = strength;
    m.text = text;
    if (boo)
        m.kind = CrowdMoment::Kind::Boo;
    else if (homeGood > 0.0f)
        m.kind = strength > 0.7f ? CrowdMoment::Kind::Roar : strength > 0.25f ? CrowdMoment::Kind::Cheer : CrowdMoment::Kind::Clap;
    else
        m.kind = CrowdMoment::Kind::Groan;
    m_moments.push_back(std::move(m));
}

void CrowdSystem::stepFans(Venue& v, float hour, bool live, float dt)
{
    (void)hour;
    (void)dt;
    const float tension = v.football ? v.footballGame.tension() : v.ballgame.tension();
    for (Fan& f : v.fans) {
        if (f.until > 0.0f && m_time >= f.until) {
            // Back to watching: tense moments keep the home crowd on its feet clapping.
            if (live && tension > 0.7f && !f.visitor && hash01(f.seed ^ uint32_t(m_time)) < tension - 0.45f) {
                f.pose = Pose::StandClap;
                f.until = m_time + 3.0f + 4.0f * hash01(f.seed);
            } else {
                f.pose = f.idle;
                f.until = 0.0f;
            }
            f.poseStart = m_time;
        }
    }
    v.excitement = std::max(0.0f, v.excitement - 0.08f * dt);
}

void CrowdSystem::stepWave(Venue& v, float dt, bool live, int index)
{
    if (!live) {
        v.waveOn = false;
        return;
    }
    const bool game = v.football ? !v.footballGame.over() : (v.ballgame.started() && !v.ballgame.over());
    if (!v.waveOn && game && m_time >= v.nextWaveCheck) {
        // A wave needs a full, relaxed crowd in the middle innings: a few dozen start it.
        v.nextWaveCheck = m_time + 60.0f;
        const float tension = v.football ? v.footballGame.tension() : v.ballgame.tension();
        const bool middle = v.football || (v.ballgame.inning() >= 3 && v.ballgame.inning() <= 8);
        const float full = v.order.empty() ? 0.0f : float(v.fans.size()) / float(v.order.size());
        if (middle && tension < 0.45f && full > 0.55f && rand01() < 0.12f)
            startWave(index);
    }
    if (!v.waveOn)
        return;
    const float before = v.waveFront;
    v.waveFront += waveSpeed * dt;
    if (std::floor(v.waveFront / v.ringLength) != std::floor(before / v.ringLength)) {
        ++v.waveLaps;
        v.waveJoin *= 0.78f; // fewer join each lap, until it fizzles out
        if (v.waveLaps >= 4 || v.waveJoin < 0.35f) {
            v.waveOn = false;
            return;
        }
    }
    const float front = std::fmod(v.waveFront, v.ringLength);
    const float rise = poseInfo(Pose::StandWave).seconds;
    // Stand as the front reaches the seat: a seat goes up when it's within reach ahead of the front.
    const float lead = waveSpeed * rise * 0.5f;
    for (Fan& f : v.fans) {
        if (f.visitor && hash01(f.seed ^ 0x3A7Eu) < 0.4f)
            continue;
        if (f.pose == Pose::StandWave && m_time < f.until)
            continue;
        float d = front - v.seats[f.seat].around;
        if (d < 0.0f)
            d += v.ringLength;
        if (d > lead || d < lead - waveSpeed * dt - 0.01f)
            continue;
        if (hash01(f.seed ^ uint32_t(v.waveLaps * 977 + 13)) > v.waveJoin)
            continue;
        f.pose = Pose::StandWave;
        f.poseStart = m_time;
        f.until = m_time + rise;
        f.phase = 0.0f;
    }
}

void CrowdSystem::startWave(int vi)
{
    if (vi < 0 || vi >= int(m_venues.size()))
        return;
    Venue& v = m_venues[size_t(vi)];
    if (v.fans.empty())
        return;
    v.waveOn = true;
    v.waveLaps = 0;
    v.waveJoin = 0.92f;
    // It starts in a full section, often the bleachers.
    const Fan& f = v.fans[size_t(rand01() * float(v.fans.size() - 1))];
    v.waveFront = v.seats[f.seat].around;
    v.waveStarted = m_time;
    m_moments.push_back({CrowdMoment::Kind::WaveStart, 0.5f, vi, "The wave goes round " + v.name});
}

void CrowdSystem::reactNow(int vi, float homeGood, float strength, bool boo, const std::string& text)
{
    if (vi >= 0 && vi < int(m_venues.size()))
        react(m_venues[size_t(vi)], homeGood, strength, boo, text, vi);
}

void CrowdSystem::stretchNow(int vi)
{
    if (vi < 0 || vi >= int(m_venues.size()))
        return;
    // Everyone up for the seventh-inning stretch: most sing, some clap along.
    Venue& v = m_venues[size_t(vi)];
    v.stretchUntil = m_time + 45.0f;
    for (Fan& f : v.fans) {
        if (hash01(f.seed ^ 0x57E7u) < 0.92f) {
            f.pose = hash01(f.seed ^ 0x5126u) < 0.8f ? Pose::StandSing : Pose::StandClap;
            f.poseStart = m_time + 0.5f + 2.0f * hash01(f.seed);
            f.until = m_time + 40.0f + 6.0f * hash01(f.seed ^ 9u);
        }
    }
    m_moments.push_back({CrowdMoment::Kind::Stretch, 1.0f, vi, "Seventh-inning stretch"});
}

void CrowdSystem::forceGame(int vi, float startHour)
{
    if (vi < 0 || vi >= int(m_venues.size()))
        return;
    m_forcedStart[size_t(vi)] = startHour;
    m_forcedDay = m_venues[size_t(vi)].day >= 0 ? m_venues[size_t(vi)].day : 0;
    if (m_life)
        m_forcedDay = m_life->day();
    m_venues[size_t(vi)].day = -1; // re-plan
}

size_t CrowdSystem::fanCount() const
{
    size_t n = 0;
    for (const Venue& v : m_venues)
        n += v.fans.size();
    return n;
}

std::vector<CrowdMoment> CrowdSystem::takeMoments()
{
    std::vector<CrowdMoment> out;
    out.swap(m_moments);
    return out;
}

void CrowdSystem::step(double clockHours, float dt, const glm::vec3& viewer)
{
    if (!enabled)
        return;
    m_time += dt;
    m_night.update(clockHours);
    m_clubs->step(m_night, m_time, dt, viewer);
    if (m_moments.size() > 64) // nobody's listening (no sound): keep the newest
        m_moments.erase(m_moments.begin(), m_moments.end() - 32);
    const int day = int(std::floor(clockHours / 24.0));
    const float hour = float(clockHours - double(day) * 24.0);
    std::vector<Play> plays;
    std::vector<FootballGame::Play> downs;
    for (size_t i = 0; i < m_venues.size(); ++i) {
        Venue& v = m_venues[i];
        if (v.day != day) {
            v.overAt = -1.0f;
            planDay(v, day);
        }
        if (!v.gameDay)
            continue;
        const glm::vec2 p{viewer.x, viewer.z};
        const glm::vec2 out = glm::max(glm::max(v.min - p, p - v.max), glm::vec2(0.0f));
        const bool live = glm::length(out) < liveDistance;
        plays.clear();
        downs.clear();
        const int vi = int(i);
        if (v.football) {
            v.footballGame.step(hour, dt, live, downs);
            for (const FootballGame::Play& d : downs) {
                using K = FootballGame::Play::Kind;
                const float side = d.homeBall ? 1.0f : -1.0f;
                const std::string line = v.footballGame.scoreLine();
                switch (d.kind) {
                case K::Touchdown: react(v, side, 1.0f, false, "Touchdown! " + line, vi); break;
                case K::FieldGoal: react(v, side, 0.45f, false, "Field goal. " + line, vi); break;
                case K::BigPlay: react(v, side, 0.55f, false, "", vi); break;
                case K::Sack: react(v, -side, 0.6f, false, "", vi); break; // the defence's play
                case K::Turnover: react(v, -side, 0.8f, false, "Turnover!", vi); break;
                case K::Missed: react(v, -side, 0.5f, false, "", vi); break;
                case K::Pass: if (rand01() < 0.3f) react(v, side, 0.2f, false, "", vi); break;
                case K::Final:
                    react(v, d.homeScore > d.awayScore ? 1.0f : -1.0f, 0.9f, false, line, vi);
                    m_moments.push_back({CrowdMoment::Kind::Final, 1.0f, vi, line});
                    break;
                default: break;
                }
            }
        } else {
            v.ballgame.step(hour, dt, live, plays);
            for (const Play& pl : plays) {
                const float side = pl.homeBatting ? 1.0f : -1.0f;
                const float late = pl.bigMoment ? 1.25f : 1.0f;
                char line[200];
                std::snprintf(line, sizeof line, "%s%s", pl.walkOff ? "Walk-off! " : "", v.ballgame.scoreLine().c_str());
                switch (pl.kind) {
                case PlayKind::HomeRun:
                    react(v, side, pl.walkOff ? 1.0f : std::min(1.0f, 0.85f + 0.05f * float(pl.runs)), false,
                          std::string("Home run! ") + line, vi);
                    break;
                case PlayKind::Triple:
                case PlayKind::Double: react(v, side, std::min(1.0f, (0.55f + 0.15f * float(pl.runs)) * late), false, line, vi); break;
                case PlayKind::Single:
                    react(v, side, std::min(1.0f, (pl.runs > 0 ? 0.55f : 0.3f) * late + (pl.walkOff ? 0.6f : 0.0f)), false, line, vi);
                    break;
                case PlayKind::Walk: react(v, side, 0.15f * late + (pl.walkOff ? 0.8f : 0.0f), false, line, vi); break;
                case PlayKind::HitByPitch:
                    if (pl.homeBatting)
                        react(v, 0.0f, 0.6f, true, "Hit by a pitch", vi); // the home crowd boos the pitcher
                    break;
                case PlayKind::Strikeout: react(v, -side, std::min(1.0f, 0.4f * late), false, line, vi); break;
                case PlayKind::DoublePlay: react(v, -side, std::min(1.0f, 0.55f * late), false, line, vi); break;
                case PlayKind::GroundOut:
                case PlayKind::FlyOut:
                    if (pl.runs > 0)
                        react(v, side, 0.3f, false, line, vi);
                    else
                        react(v, -side, 0.12f * late, false, "", vi);
                    break;
                case PlayKind::CloseCall: react(v, 0.0f, 0.5f, true, "", vi); break;
                case PlayKind::PitchingChange:
                    m_moments.push_back({CrowdMoment::Kind::Organ, 0.5f, vi, "Pitching change"});
                    break;
                case PlayKind::InningOver:
                    m_moments.push_back({CrowdMoment::Kind::Organ, 0.4f, vi, ""});
                    break;
                case PlayKind::Stretch: stretchNow(vi); break;
                case PlayKind::GameOver: {
                    const bool won = pl.homeScore > pl.awayScore;
                    react(v, won ? 1.0f : -1.0f, won ? 0.9f : 0.5f, false, "", vi);
                    m_moments.push_back({CrowdMoment::Kind::Final, won ? 1.0f : 0.4f, vi, v.ballgame.scoreLine()});
                    break;
                }
                default: break;
                }
            }
        }
        fill(v, hour);
        stepFans(v, hour, live, dt);
        stepWave(v, dt, live, vi);
    }
}

} // namespace sandbox::crowds
