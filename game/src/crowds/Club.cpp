#include "crowds/Club.h"

#include "World.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::crowds {

namespace {

uint32_t mixBits(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}
float hashUnit(uint32_t x) { return float(mixBits(x) & 0xFFFFFFu) / 16777216.0f; }

float yawToward(const glm::vec3& from, const glm::vec3& to)
{
    const glm::vec3 d = to - from;
    return std::atan2(d.x, d.z);
}

// One track's shape, in bars: intro, build, drop, breakdown, build, drop, outro.
struct PartSpan {
    SetPart part;
    float bars;
};
constexpr PartSpan kTrack[] = {{SetPart::Intro, 16}, {SetPart::Build, 8},  {SetPart::Drop, 16}, {SetPart::Breakdown, 8},
                               {SetPart::Build, 8},  {SetPart::Drop, 16}, {SetPart::Outro, 8}};
constexpr float kTrackBars = 80.0f;

// The set's tempos: deep house round 120-122 early, up to 126-128 at peak time.
float tempoFor(int song, uint32_t seed)
{
    const float base = song < 3 ? 121.0f : song < 8 ? 124.0f : 126.0f;
    return base + float(mixBits(seed + uint32_t(song) * 31u) % 3u);
}

} // namespace

const char* setPartName(SetPart p)
{
    switch (p) {
    case SetPart::Intro: return "intro";
    case SetPart::Build: return "build";
    case SetPart::Drop: return "drop";
    case SetPart::Breakdown: return "breakdown";
    default: return "outro";
    }
}

void Clubs::build(const World& world, const Nightlife& night)
{
    m_floors.clear();
    const std::vector<NightVenue>& venues = night.venues();
    for (size_t i = 0; i < venues.size(); ++i) {
        const NightVenue& v = venues[i];
        if (v.place == PlaceId::None || v.kind != NightVenue::Kind::Club)
            continue;
        const PlaceSite& site = world.placeSite(v.place);
        ClubLayout layout = clubLayout(world, site);
        if (!layout.valid)
            continue;
        ClubFloor c;
        c.name = v.name;
        c.night = int(i);
        c.place = v.place;
        c.layout = std::move(layout);
        c.crowd.name = v.name;
        spots(world, c);
        m_floors.push_back(std::move(c));
    }
}

void Clubs::spots(const World& world, ClubFloor& c)
{
    (void)world;
    const ClubLayout& L = c.layout;
    Venue& v = c.crowd;
    const uint32_t seed = mixBits(uint32_t(std::hash<std::string>{}(c.name)));
    auto add = [&](const glm::vec3& feet, float yaw, ClubSpot kind, float seatHeight) {
        Seat s;
        s.feet = feet;
        s.yaw = yaw;
        s.seatHeight = seatHeight;
        v.seats.push_back(s);
        c.kinds.push_back(kind);
        c.home.push_back(feet);
        c.order[int(kind)].push_back(uint32_t(v.seats.size() - 1));
        ++c.spots[int(kind)];
    };
    // The dance floor: a jittered grid at the packed density, everyone facing the DJ give or take,
    // a few turned to their friends.
    const glm::vec3 au = L.floorB - L.floorA, av = L.floorC - L.floorA;
    const float lu = glm::length(au), lv = glm::length(av);
    const float step = 1.0f / std::sqrt(std::max(0.5f, danceDensity));
    const int nu = std::max(1, int(lu / step)), nv = std::max(1, int(lv / step));
    std::vector<std::pair<float, uint32_t>> floorRank;
    for (int j = 0; j < nv; ++j)
        for (int i = 0; i < nu; ++i) {
            const uint32_t h = seed ^ uint32_t(j * 977 + i * 131);
            const float fu = (float(i) + 0.5f + (hashUnit(h) - 0.5f) * 0.55f) / float(nu);
            const float fv = (float(j) + 0.5f + (hashUnit(h ^ 0x51u) - 0.5f) * 0.55f) / float(nv);
            const glm::vec3 feet = L.floorA + au * fu + av * fv;
            float yaw = yawToward(feet, L.dj) + (hashUnit(h ^ 0x77u) - 0.5f) * 0.9f;
            if (hashUnit(h ^ 0x1234u) < 0.16f)
                yaw += 3.14159f * (0.5f + hashUnit(h ^ 0x99u)); // with their friends
            add(feet, yaw, ClubSpot::Floor, 0.45f);
            // Who fills first: the front middle (by the DJ), then outward and back.
            const float toStage = glm::length(feet - L.stageFront);
            const float side = std::abs(fu - 0.5f) * lu;
            floorRank.push_back({toStage * 0.6f + side * 0.5f + hashUnit(h ^ 0xFEEDu) * 4.0f, uint32_t(v.seats.size() - 1)});
        }
    std::sort(floorRank.begin(), floorRank.end());
    c.order[int(ClubSpot::Floor)].clear();
    for (const auto& r : floorRank)
        c.order[int(ClubSpot::Floor)].push_back(r.second);
    // At the bar: one row at the counter between the stools, a second waiting behind.
    {
        const glm::vec3 d = L.barB - L.barA;
        const float len = glm::length(d);
        const int n = int(len / 0.72f);
        for (int row = 0; row < 2; ++row)
            for (int i = 0; i < n; ++i) {
                const uint32_t h = seed ^ uint32_t(0xBA4 + row * 4001 + i * 17);
                const glm::vec3 feet = L.barA + d * ((float(i) + 0.5f + (hashUnit(h) - 0.5f) * 0.3f) / float(n)) -
                                       L.barFacing * (0.15f + float(row) * 0.85f + hashUnit(h ^ 3u) * 0.25f);
                float yaw = std::atan2(L.barFacing.x, L.barFacing.z) + (hashUnit(h ^ 9u) - 0.5f) * 0.6f;
                if (row == 1 && hashUnit(h ^ 0x44u) < 0.45f)
                    yaw = yawToward(feet, L.dj) + (hashUnit(h ^ 5u) - 0.5f) * 0.8f; // watching the floor with a drink
                add(feet, yaw, ClubSpot::Bar, 0.45f);
            }
        // Fill the counter row first.
    }
    // The booths.
    for (const glm::vec4& s : L.seats)
        add(glm::vec3(s), s.w, ClubSpot::Booth, 0.45f);
    std::stable_sort(c.order[int(ClubSpot::Booth)].begin(), c.order[int(ClubSpot::Booth)].end(),
                     [&](uint32_t a, uint32_t b) { return hashUnit(seed ^ a) < hashUnit(seed ^ b); });
    // Along the VIP rail, looking down at the floor.
    {
        const glm::vec3 d = L.railB - L.railA;
        const int n = int(glm::length(d) / 0.8f);
        for (int i = 0; i < n; ++i) {
            const uint32_t h = seed ^ uint32_t(0x7A11 + i * 29);
            const glm::vec3 feet = L.railA + d * ((float(i) + 0.5f) / float(n)) - L.railFacing * (hashUnit(h) * 0.5f);
            add(feet, std::atan2(L.railFacing.x, L.railFacing.z) + (hashUnit(h ^ 1u) - 0.5f) * 0.7f, ClubSpot::Rail, 0.45f);
        }
        std::stable_sort(c.order[int(ClubSpot::Rail)].begin(), c.order[int(ClubSpot::Rail)].end(),
                         [&](uint32_t a, uint32_t b) { return hashUnit(seed ^ a ^ 0x5u) < hashUnit(seed ^ b ^ 0x5u); });
    }
    // Sections of about 4 m for culling.
    std::vector<std::pair<int64_t, uint32_t>> cells;
    for (uint32_t i = 0; i < uint32_t(v.seats.size()); ++i) {
        const glm::vec3& f = v.seats[i].feet;
        const int64_t key = (int64_t(std::floor(f.x / 4.0f)) * 100003 + int64_t(std::floor(f.z / 4.0f))) * 4 + int64_t(c.kinds[i]);
        cells.push_back({key, i});
    }
    std::sort(cells.begin(), cells.end());
    for (size_t i = 0; i < cells.size(); ++i) {
        if (i == 0 || cells[i].first != cells[i - 1].first) {
            Section sec;
            sec.first = uint32_t(i);
            sec.bounds = redline::Bounds();
            v.sections.push_back(sec);
        }
        Section& sec = v.sections.back();
        ++sec.count;
        Seat& s = v.seats[cells[i].second];
        s.section = uint16_t(v.sections.size() - 1);
        sec.bounds.include(s.feet - glm::vec3(1.0f, 0.1f, 1.0f));
        sec.bounds.include(s.feet + glm::vec3(1.0f, 2.3f, 1.0f));
    }
    v.min = glm::vec2(1e9f);
    v.max = glm::vec2(-1e9f);
    for (const Seat& s : v.seats) {
        v.min = glm::min(v.min, glm::vec2(s.feet.x, s.feet.z));
        v.max = glm::max(v.max, glm::vec2(s.feet.x, s.feet.z));
    }
    v.focus = L.dj;
    v.order.clear();
    for (int k = 0; k < 4; ++k)
        v.order.insert(v.order.end(), c.order[k].begin(), c.order[k].end());
    c.song = int(seed % 5u);
    c.lastSong = c.song;
    c.palette = int(seed % 6u);
    c.bpm = tempoFor(c.song, seed);
}

const ClubFloor* Clubs::inside(const glm::vec3& at) const
{
    for (const ClubFloor& c : m_floors) {
        const redline::Bounds& r = c.layout.room;
        if (at.x >= r.min.x && at.x <= r.max.x && at.z >= r.min.z && at.z <= r.max.z && at.y >= r.min.y - 1.0f && at.y <= r.max.y)
            return &c;
    }
    return nullptr;
}

void Clubs::cue(SetPart part)
{
    for (ClubFloor& c : m_floors) {
        float at = 0.0f;
        for (const PartSpan& p : kTrack) {
            if (p.part == part)
                break;
            at += p.bars;
        }
        // Just inside it: the part begins (and everything that happens as it does) on the next step.
        c.songStart = m_time - (at * 4.0f + 0.05f) * 60.0f / c.bpm;
        c.started = true;
        c.followedAt = -100.0f;
    }
}

void Clubs::follow(const std::string& venue, float bpm, float secondsIn, float songSeconds)
{
    for (ClubFloor& c : m_floors) {
        if (c.name != venue || bpm < 40.0f)
            continue;
        if (c.followedAt < m_time - 2.0f || std::abs(c.songStart - (m_time - secondsIn)) > 0.25f) {
            if (std::abs(c.songStart - (m_time - secondsIn)) > 1.0f)
                ++c.song; // a new song: new colours
            c.songStart = m_time - secondsIn;
        }
        c.bpm = bpm;
        c.trackBars = std::max(16.0f, songSeconds * bpm / 240.0f);
        c.followedAt = m_time;
        c.started = true;
    }
}

void Clubs::step(const Nightlife& night, float time, float dt, const glm::vec3& viewer)
{
    m_time = time;
    for (ClubFloor& c : m_floors) {
        const NightVenue& nv = night.venues()[size_t(c.night)];
        const glm::vec3 mid = (c.layout.room.min + c.layout.room.max) * 0.5f;
        c.live = glm::length(glm::vec2(viewer.x - mid.x, viewer.z - mid.z)) < liveDistance;
        const redline::Bounds& r = c.layout.room;
        c.inside = viewer.x >= r.min.x && viewer.x <= r.max.x && viewer.z >= r.min.z && viewer.z <= r.max.z && viewer.y < r.max.y;
        // How full: the night's crowd, the floor coming up to it as people arrive (and thinning as they leave).
        const float want = nv.open ? std::clamp(nv.crowd, 0.0f, 1.0f) : 0.0f;
        const float rate = c.live && c.primed ? 0.02f : 1.0f; // (filled at once when Teo isn't there to see it)
        c.fill += std::clamp(want - c.fill, -rate * dt * 3.0f, rate * dt);
        if (!c.primed)
            c.fill = want;
        if (!c.live && c.fill <= 0.0f) {
            c.crowd.fans.clear();
            continue;
        }
        stepSet(c, time, dt);
        if (!c.live) {
            c.crowd.fans.clear();
            continue;
        }
        stepPeople(c, time, dt);
        shove(c, viewer, dt);
    }
}

void Clubs::stepSet(ClubFloor& c, float time, float dt)
{
    const uint32_t seed = mixBits(uint32_t(std::hash<std::string>{}(c.name)));
    if (!c.started) {
        c.started = true;
        c.songStart = time - hashUnit(seed) * 60.0f; // walked in partway through a track
    }
    c.beats = (time - c.songStart) * c.bpm / 60.0f;
    const bool following = c.followedAt > time - 2.0f;
    if (!following)
        c.trackBars = kTrackBars;
    if (!following && c.beats >= kTrackBars * 4.0f) {
        // The next track, beat-matched in: it starts on the outgoing one's last downbeat.
        c.songStart += kTrackBars * 4.0f * 60.0f / c.bpm;
        ++c.song;
        c.bpm = tempoFor(c.song, seed);
        c.palette = (c.palette + 1 + int(mixBits(seed ^ uint32_t(c.song)) % 3u)) % 6;
        c.lastSong = c.song;
        c.beats = (time - c.songStart) * c.bpm / 60.0f;
    }
    // The parts, stretched over this song's length (a real song's own sections are near enough the template's).
    float at = 0.0f;
    const float k = c.trackBars / kTrackBars;
    const float bar = c.beats * 0.25f;
    c.lastPart = c.part;
    for (const PartSpan& p : kTrack) {
        const float len = std::round(p.bars * k / 4.0f) * 4.0f; // (whole phrases of four bars)
        if (bar < at + len || &p == &kTrack[6]) {
            c.part = p.part;
            c.partFrom = at;
            c.partTo = at + std::max(4.0f, len);
            break;
        }
        at += len;
    }
    if (c.song != c.lastSong) { // (a new song the radio started)
        c.palette = (c.palette + 1 + int(mixBits(seed ^ uint32_t(c.song)) % 3u)) % 6;
        c.lastSong = c.song;
    }
    if (c.part == SetPart::Drop && c.lastPart != SetPart::Drop)
        ++c.dropCount; // (the lights get bigger as the night goes)
    float target = 0.45f;
    switch (c.part) {
    case SetPart::Intro: target = 0.45f; break;
    case SetPart::Build: target = 0.5f + 0.45f * partProgress(c); break;
    case SetPart::Drop: target = 1.0f; break;
    case SetPart::Breakdown: target = 0.22f; break;
    case SetPart::Outro: target = 0.4f; break;
    }
    c.energy += (target - c.energy) * std::min(1.0f, dt * (c.part == SetPart::Drop ? 8.0f : 1.5f));
    // The dancers' loops run at the tempo: one 2-second loop = four beats at 120 BPM.
    c.crowd.excitement = c.energy;
}

void Clubs::stepPeople(ClubFloor& c, float time, float dt)
{
    Venue& v = c.crowd;
    const float beatLen = 60.0f / c.bpm;
    const float songT0 = c.songStart;
    // Fill each kind of spot to its share: the bar and booths fill early in the night, the floor
    // later and more, the VIP rail only on a busy night.
    const float f = c.fill;
    const float shares[4] = {std::pow(f, 1.15f), std::min(1.0f, f * 1.5f), std::min(1.0f, f * 1.25f), std::clamp(f * 1.4f - 0.3f, 0.0f, 1.0f)};
    std::vector<uint8_t> taken(v.seats.size(), 0);
    for (const Fan& fan : v.fans)
        taken[fan.seat] = 1;
    // The beat everyone's loop is timed against: a loop starts on a downbeat of the song.
    auto onBeat = [&](float t) { return songT0 + std::ceil((t - songT0) / beatLen) * beatLen; };
    int changes = 0;
    // People arriving and leaving, not popping in all at once (but already there the first time).
    const int maxChanges = c.primed ? std::max(1, int(dt * 30.0f + 0.999f)) : 1 << 20;
    c.primed = true;
    for (int k = 0; k < 4; ++k) {
        const std::vector<uint32_t>& order = c.order[k];
        const uint32_t want = uint32_t(std::round(shares[k] * float(order.size())));
        uint32_t have = 0;
        for (uint32_t s : order)
            have += taken[s];
        for (size_t i = 0; i < order.size() && have < want && changes < maxChanges * 4; ++i) {
            const uint32_t s = order[i];
            if (taken[s])
                continue;
            Fan fan;
            fan.seat = s;
            fan.seed = mixBits(s * 2654435761u ^ uint32_t(c.song * 7919) ^ uint32_t(time * 3.0f));
            fan.look = uint8_t(mixBits(fan.seed ^ 0x100Fu) & 0xFF);
            fan.variant = uint8_t(fan.seed % 3u);
            switch (ClubSpot(k)) {
            case ClubSpot::Floor: fan.idle = Pose::Dance; break;
            case ClubSpot::Bar: fan.idle = hashUnit(fan.seed ^ 2u) < 0.3f ? Pose::Dance : Pose::Stand; break;
            case ClubSpot::Booth: fan.idle = hashUnit(fan.seed ^ 3u) < 0.5f ? Pose::SitTalk : Pose::SitDrink; break;
            case ClubSpot::Rail: fan.idle = hashUnit(fan.seed ^ 4u) < 0.55f ? Pose::Dance : Pose::Stand; break;
            }
            fan.pose = fan.idle;
            fan.poseStart = onBeat(time);
            fan.phase = float(fan.seed % 4u) * 0.5f; // on a different beat of the bar (a beat = 0.5 s of the loop)
            v.fans.push_back(fan);
            taken[s] = 1;
            ++have;
            ++changes;
        }
        // Too many (the night thinning out): the ones furthest down the order go.
        if (have > want + 1) {
            uint32_t drop = std::min<uint32_t>(have - want, uint32_t(maxChanges));
            for (size_t i = order.size(); i-- > 0 && drop > 0;) {
                if (!taken[order[i]])
                    continue;
                const uint32_t s = order[i];
                auto it = std::find_if(v.fans.begin(), v.fans.end(), [&](const Fan& fn) { return fn.seat == s; });
                if (it != v.fans.end()) {
                    *it = v.fans.back();
                    v.fans.pop_back();
                }
                taken[s] = 0;
                --drop;
            }
        }
    }
    // The floor and the set.
    const bool dropNow = c.part == SetPart::Drop && c.lastPart != SetPart::Drop;
    const bool lateBuild = c.part == SetPart::Build && partProgress(c) > 0.5f;
    const bool breakdownNow = c.part == SetPart::Breakdown && c.lastPart != SetPart::Breakdown;
    for (Fan& fan : v.fans) {
        const ClubSpot kind = c.kinds[fan.seat];
        if (fan.until > 0.0f && time >= fan.until) {
            fan.pose = fan.idle;
            fan.until = 0.0f;
            fan.poseStart = onBeat(time);
        }
        if (kind != ClubSpot::Floor && kind != ClubSpot::Rail)
            continue;
        const float r = hashUnit(fan.seed ^ uint32_t(c.dropCount * 131 + int(c.part) * 7));
        if (dropNow && r < (kind == ClubSpot::Floor ? 0.7f : 0.45f)) {
            // Hands up: the drop lands and the floor goes with it, for two bars or so.
            fan.pose = Pose::StandCheer;
            fan.poseStart = time + r * 0.25f;
            fan.until = time + beatLen * (6.0f + 4.0f * r);
            fan.phase = 0.0f;
        } else if (lateBuild && fan.until <= 0.0f && fan.pose == fan.idle && r < 0.35f) {
            // Clapping along through the end of the build.
            fan.pose = Pose::StandClap;
            fan.poseStart = onBeat(time);
            fan.until = c.songStart + (c.partTo * 4.0f) * beatLen; // until the drop
            fan.phase = 0.0f;
        } else if (breakdownNow && r < 0.3f) {
            // The hush: swaying, phones out, singing the vocal back.
            fan.pose = r < 0.15f ? Pose::StandSing : Pose::Stand;
            fan.poseStart = time + r;
            fan.until = c.songStart + (c.partTo * 4.0f) * beatLen;
        }
    }
    // The dancers' loops (CrowdView): 2-second dance loops at the set's tempo, so a loop is a bar.
    v.danceRate = c.bpm / 120.0f;
}

void Clubs::shove(ClubFloor& c, const glm::vec3& viewer, float dt)
{
    Venue& v = c.crowd;
    if (!c.inside) {
        // Nobody to dodge: drift home.
        for (size_t i = 0; i < v.seats.size(); ++i)
            v.seats[i].feet = c.home[i];
        return;
    }
    const float r = shoveRadius;
    for (size_t i = 0; i < v.seats.size(); ++i) {
        Seat& s = v.seats[i];
        if (c.kinds[i] == ClubSpot::Booth)
            continue;
        const glm::vec3 home = c.home[i];
        glm::vec2 d(home.x - viewer.x, home.z - viewer.z);
        const float dh = std::abs(home.y - viewer.y);
        const float len = glm::length(d);
        glm::vec3 want = home;
        if (dh < 1.6f && len < r) {
            // Step to the edge of Teo's space, the way they were already leaning.
            const glm::vec2 n = len > 1e-3f ? d / len : glm::vec2(1.0f, 0.0f);
            const glm::vec2 p = glm::vec2(viewer.x, viewer.z) + n * r;
            want = {p.x, home.y, p.y};
        }
        const glm::vec3 delta = want - s.feet;
        const float l = glm::length(delta);
        const float speed = 2.2f * dt; // a quick shuffle, not a teleport
        s.feet = l <= speed ? want : s.feet + delta * (speed / l);
    }
}

Clubs::Stats Clubs::stats() const
{
    Stats s;
    for (const ClubFloor& c : m_floors)
        for (const Fan& f : c.crowd.fans) {
            ++s.people;
            if (f.pose == Pose::Dance)
                ++s.dancing;
            if (f.pose == Pose::StandCheer)
                ++s.armsUp;
        }
    return s;
}

} // namespace sandbox::crowds
