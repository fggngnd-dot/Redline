#include "Furniture.h"

#include "Wall.h"

#include "../ship/Stage.h"

#include <algorithm>

namespace deck::tokyo {

namespace {
// Order matters only to this file: Set::kind indexes it.
struct Kind {
    const char* name;
    float seen;                    // metres it can be seen from
    glm::vec2 block{0.0f};         // half size of what you bump into, 0 = nothing
    float tall = 0.0f;
    glm::vec3 lamp{0.0f}, glow{0.0f}; // its light: where, and colour x strength
    float reach = 0.0f;
};
enum : uint8_t {
    TrafficSignal, PoliceBox, PhoneBox, RedPhone, Yatai, LanternRed, LanternWhite, LanternString, BeerStack, BeerCrate, BinPoly, BinStreet, Litter, WorksBarrier, WorksSign,
    WorksBoard, Island, IslandEnd, IslandRail, StopSign, AdvertColumn, PostBox, Bicycle, BicycleGreen, BicycleDelivery, TramPole
};
const Kind kKinds[] = {
    {"traffic_signal", 260.0f, {0.15f, 0.15f}, 4.0f},
    {"police_box", 260.0f, {1.8f, 1.6f}, 3.0f, {0, 2.3f, 0.4f}, {4.5f, 4.2f, 3.4f}, 8.0f},
    {"phone_box", 180.0f, {0.52f, 0.52f}, 2.4f, {0, 2.1f, 0}, {2.6f, 2.5f, 2.0f}, 5.0f},
    {"red_phone_stand", 70.0f, {0.25f, 0.18f}, 1.3f},
    {"yatai", 160.0f, {1.3f, 0.5f}, 2.1f, {0, 1.75f, 0.5f}, {5.0f, 2.9f, 1.2f}, 8.0f},
    {"lantern_red", 110.0f, {}, 0, {0, -0.3f, 0.35f}, {2.2f, 0.45f, 0.18f}, 4.5f},
    {"lantern_white", 110.0f, {}, 0, {0, -0.3f, 0.35f}, {2.2f, 1.6f, 0.9f}, 4.5f},
    {"lantern_string", 160.0f, {}, 0, {0, -0.6f, 0}, {3.4f, 1.4f, 0.6f}, 7.0f},
    {"beer_crate_stack", 70.0f, {0.5f, 0.2f}, 1.1f},
    {"beer_crate_empty", 50.0f},
    {"dustbin_poly", 60.0f},
    {"dustbin_street", 80.0f, {0.45f, 0.34f}, 0.9f},
    {"litter_basket", 70.0f},
    {"works_barrier", 120.0f, {0.9f, 0.2f}, 1.1f, {0, 1.2f, 0.25f}, {1.6f, 0.25f, 0.08f}, 3.5f},
    {"works_sign", 100.0f, {0.4f, 0.25f}, 1.4f, {0, 1.5f, 0.25f}, {1.6f, 0.25f, 0.08f}, 3.5f},
    {"works_board", 100.0f},
    {"tram_island", 150.0f, {2.0f, 0.75f}, 0.2f},
    {"tram_island_end", 180.0f, {1.05f, 0.75f}, 0.2f, {0.7f, 1.8f, 0}, {2.4f, 1.7f, 0.6f}, 5.0f},
    {"tram_island_rail", 100.0f},
    {"tram_stop_sign", 160.0f, {0.1f, 0.1f}, 3.0f, {0, 2.6f, 0.3f}, {2.4f, 2.2f, 1.8f}, 5.0f},
    {"advert_column", 200.0f, {0.6f, 0.6f}, 3.8f, {0, 3.2f, 0.9f}, {3.6f, 3.0f, 2.0f}, 6.0f},
    {"post_box", 90.0f, {0.22f, 0.22f}, 1.4f},
    {"bicycle", 80.0f},
    {"bicycle_green", 80.0f},
    {"bicycle_delivery", 80.0f},
    {"tram_pole", 220.0f, {0.15f, 0.15f}, 4.0f},
};

float facing(glm::vec2 d) { return std::atan2(d.x, d.y); }

struct Placer {
    City& city;
    void put(uint8_t kind, glm::vec2 at, float y, float yaw, int extra = -1)
    {
        City::Cell* c = city.cellFor(at);
        if (!c)
            return;
        c->sets.push_back({kind, extra, {at.x, y, at.y}, yaw});
        const Kind& k = kKinds[kind];
        if (k.tall > 0.0f)
            c->blocks.push_back({at, k.block, yaw, y, y + k.tall});
    }
    // A clear bit of pavement r metres round.
    bool room(glm::vec2 p, float r) const
    {
        for (glm::vec2 o : {glm::vec2(0, 0), glm::vec2(r, 0), glm::vec2(-r, 0), glm::vec2(0, r), glm::vec2(0, -r)})
            if (!city.pavement(p + o))
                return false;
        if (const City::Cell* c = city.cellFor(p)) {
            for (const City::Block& b : c->blocks)
                if (glm::distance(b.at, p) < r + std::max(b.half.x, b.half.y) + 0.3f)
                    return false;
            for (int i : c->posts)
                if (glm::distance(city.posts[size_t(i)].at, p) < r + 0.3f)
                    return false;
        }
        return true;
    }
};

// Outside the shops: lanterns, crates, bins, bicycles against the wall.
void shopfronts(Placer& p)
{
    for (const Lot& l : p.city.lots) {
        if (l.kind == 2 || l.district == District::Docks)
            continue;
        const bool lively = l.district == District::Shimbashi || l.district == District::Tsukiji || l.district == District::Ginza;
        for (size_t i = 0; i < l.points.size(); ++i) {
            const Frame f = wallOf(l, i);
            if (l.street[i] <= 0.0f || f.length < 3.0f)
                continue;
            Rng rng(l.seed * 31u + uint32_t(i) * 977u + 5u);
            auto spot = [&](float u, float d) { const glm::vec3 q = f.at(u, 0, d); return glm::vec2(q.x, q.z); };
            const float wall = facing({f.n.x, f.n.z}), along = facing({f.t.x, f.t.z});
            if (l.kind == 1 && rng.unit() < (lively ? 0.42f : l.district == District::Shiba ? 0.05f : 0.14f)) {
                const uint8_t which = rng.below(3) ? LanternRed : LanternWhite;
                const float u = f.length * rng.range(0.2f, 0.6f);
                p.put(which, spot(u, 0.55f), 3.02f, wall);
                if (rng.below(2))
                    p.put(which, spot(u + 1.1f, 0.55f), 3.02f, wall);
            }
            const bool paved = p.city.pavement(spot(f.length * 0.5f, 1.0f));
            if (!paved && l.street[i] < 4.0f)
                continue;
            const float y = paved ? kPave : 0.0f;
            const uint32_t what = rng.below(100);
            const float u = rng.below(2) ? f.length * 0.12f + 0.3f : f.length * 0.88f - 0.3f;
            if (what < 9)
                p.put(uint8_t(Bicycle + rng.below(3)), spot(std::clamp(u, 1.0f, f.length - 1.0f), 0.38f), y, along + (rng.below(2) ? 0.0f : kPi));
            else if (what < 14)
                p.put(BeerStack, spot(std::clamp(u, 0.6f, f.length - 0.6f), 0.30f), y, wall);
            else if (what < 17)
                p.put(BeerCrate, spot(u, 0.30f), y, wall);
            else if (what < 26)
                p.put(BinPoly, spot(u, 0.35f), y, wall);
            else if (what < 28)
                p.put(BinStreet, spot(std::clamp(u, 0.5f, f.length - 0.5f), 0.42f), y, wall);
            else if (what < 30 && paved)
                p.put(RedPhone, spot(u, 0.28f), y, wall);
            else if (what < 31 && l.street[i] >= 5.0f)
                p.put(WorksBoard, spot(f.length * 0.5f, 0.3f), y, wall);
        }
    }
}

// Along the kerbs of the bigger streets.
void kerbs(Placer& p)
{
    for (size_t ri = 0; ri < p.city.roads.size(); ++ri) {
        const Road& r = p.city.roads[ri];
        if (r.cls > 4)
            continue;
        Rng rng(ri * 131u + 7u);
        float want = rng.range(8.0f, 30.0f), total = 0.0f;
        for (size_t s = 0; s + 1 < r.points.size(); ++s) {
            const glm::vec2 a = r.points[s], d = r.points[s + 1] - a;
            const float len = glm::length(d);
            if (len < 0.01f)
                continue;
            const glm::vec2 t = d / len, right{-t.y, t.x};
            for (; want < total + len; want += rng.range(14.0f, 34.0f)) {
                const float side = rng.below(2) ? 1.0f : -1.0f;
                const glm::vec2 on = a + t * (want - total), in = right * -side;
                auto at = [&](float back) { return on - in * (r.width * 0.5f + back); };
                const District where = p.city.districtAt(on);
                const bool eats = where == District::Shimbashi || where == District::Tsukiji || where == District::Ginza;
                const uint32_t what = rng.below(100);
                if (what < 22) {
                    if (p.room(at(0.75f), 0.3f)) p.put(Litter, at(0.75f), kPave, facing(in));
                } else if (what < 32) {
                    if (p.room(at(0.8f), 0.35f)) p.put(PostBox, at(0.8f), kPave, facing(-in));
                } else if (what < 44) {
                    if (p.room(at(1.05f), 0.7f)) p.put(PhoneBox, at(1.05f), kPave, facing(-in));
                } else if (what < 49) {
                    if (r.cls <= 2 && p.room(at(1.3f), 0.9f)) p.put(AdvertColumn, at(1.3f), kPave, facing(in));
                } else if (what < 62) {
                    if (eats && p.room(at(1.5f), 1.4f)) p.put(Yatai, at(1.5f), kPave, facing(-in));
                } else if (what < 80) { // a row of bicycles, nose to the kerb
                    const int n = 2 + int(rng.below(5));
                    for (int k = 0; k < n; ++k)
                        if (const glm::vec2 q = at(1.15f) + t * (0.62f * float(k)); p.room(q, 0.25f))
                            p.put(uint8_t(Bicycle + (rng.below(5) ? rng.below(2) : 2)), q, kPave, facing(in) + rng.range(-0.08f, 0.08f));
                } else if (what < 85) {
                    if (p.room(at(0.9f), 0.9f)) {
                        p.put(WorksBarrier, at(0.9f), kPave, facing(in));
                        p.put(WorksSign, at(0.9f) + t * 1.7f, kPave, facing(in));
                    }
                }
            }
            total += len;
        }
    }
}

void crossings(Placer& p, const Network& net)
{
    for (size_t i = 0; i < net.arcs.size(); ++i) {
        const Arc& a = net.arcs[i];
        if (!net.signalled(a) || a.cls > 3)
            continue;
        glm::vec2 t;
        const float back = std::max(net.stopLine(a) - 1.5f, 1.0f);
        const glm::vec2 on = a.at(a.length - back, &t), left{t.y, -t.x};
        const glm::vec2 at = on + left * (a.width * 0.5f + 0.4f);
        if (p.city.pavement(at))
            p.put(TrafficSignal, at, kPave, facing(-t), int(i));
    }
    // A police box on the corner of some big crossings.
    std::vector<glm::vec2> boxes;
    for (const Crossing& c : net.crossings) {
        if (c.arms < 4 || std::any_of(boxes.begin(), boxes.end(), [&](glm::vec2 b) { return glm::distance(b, c.at) < 380.0f; }))
            continue;
        for (int k = 0; k < 48; ++k) {
            const float ang = kTau * float(k) / 16.0f, r = 14.0f + 5.0f * float(k / 16);
            const glm::vec2 q = c.at + glm::vec2(std::sin(ang), std::cos(ang)) * r;
            if (!p.room(q, 2.3f))
                continue;
            p.put(PoliceBox, q, kPave, facing(glm::normalize(c.at - q)));
            boxes.push_back(c.at);
            break;
        }
    }
}

// Poles, wires and stops for the trams.
void tramway(Placer& p, const Network& net)
{
    std::vector<glm::vec2> stops;
    for (const Arc& a : net.arcs) {
        if (!a.tram)
            continue;
        auto wire = [&](glm::vec3 q0, glm::vec3 q1, float r) {
            if (City::Cell* c = p.city.cellFor({q0.x, q0.z}))
                c->wires.push_back({q0, q1, r});
        };
        for (size_t k = 0; k + 1 < a.points.size(); ++k) { // the trolley wire
            const glm::vec2 d = glm::normalize(a.points[k + 1] - a.points[k]), side = glm::vec2(-d.y, d.x) * a.track();
            const glm::vec2 q0 = a.points[k] + side, q1 = a.points[k + 1] + side;
            wire({q0.x, 5.12f, q0.y}, {q1.x, 5.12f, q1.y}, 0.009f);
        }
        for (float s = 14.0f; s < a.length - 6.0f; s += 34.0f) {
            glm::vec2 t;
            const glm::vec2 on = a.at(s, &t), left{t.y, -t.x}, foot = on + left * (a.width * 0.5f + 0.55f);
            if (!p.city.pavement(foot))
                continue;
            p.put(TramPole, foot, kPave, facing(-left));
            // The span wire: out over the track it holds, to meet the one from the other side.
            const glm::vec2 from = foot - left * 0.68f, to = on - left * (a.oneWay ? a.width * 0.5f + 1.0f : 0.0f);
            wire({from.x, kPave + 6.36f, from.y}, {to.x, 5.32f, to.y}, 0.007f);
        }
        if (!net.signalled(a) || a.length < 70.0f || std::any_of(stops.begin(), stops.end(), [&](glm::vec2 b) { return glm::distance(b, a.points.back()) < 240.0f; }))
            continue;
        const float off = a.track() - 2.2f, lane = a.oneWay ? a.width * 0.5f + off - 0.75f : a.width * 0.5f + off - 0.75f;
        if (lane < 2.5f)
            continue; // no room for a refuge: you board from the road, as many did
        stops.push_back(a.points.back());
        const float end = a.length - net.stopLine(a) - 3.0f;
        for (int k = 0; k < 5; ++k) {
            glm::vec2 t;
            const glm::vec2 on = a.at(end - 4.0f * float(k) - 2.0f, &t), right{-t.y, t.x}, q = on + right * off;
            const float yaw = facing(-right); // its rail side to the traffic, x back along the street
            p.put(Island, q, 0.0f, yaw);
            if (k % 2 == 0)
                p.put(IslandRail, q, 0.0f, yaw);
            if (k == 1)
                p.put(StopSign, q, 0.2f, facing(-t));
        }
        glm::vec2 t;
        const glm::vec2 on = a.at(end - 21.05f, &t), right{-t.y, t.x};
        p.put(IslandEnd, on + right * off, 0.0f, facing(-right)); // its nose to the oncoming traffic
    }
}
} // namespace

std::vector<glm::vec2> policeBoxes(const City& city)
{
    std::vector<glm::vec2> all;
    for (int z = city.minCell.y; z <= city.maxCell.y; ++z)
        for (int x = city.minCell.x; x <= city.maxCell.x; ++x)
            if (const City::Cell* c = city.cell({x, z}))
                for (const City::Set& s : c->sets)
                    if (s.kind == PoliceBox)
                        all.push_back({s.at.x, s.at.z});
    return all;
}

void furnish(City& city, const Network& net)
{
    Placer p{city};
    crossings(p, net);
    tramway(p, net);
    kerbs(p);
    shopfronts(p);
}

const char* StreetThings::light(const City::Set& s)
{
    switch (s.kind) {
    case BeerCrate: case BinPoly: case Litter: case WorksBoard: case Bicycle: case BicycleGreen: case BicycleDelivery: return kKinds[s.kind].name;
    default: return nullptr;
    }
}

void StreetThings::draw(const glm::vec3& eye, float seconds, float nightLights, std::vector<redline::MeshInstance>& instances, std::vector<redline::LocalLight>& lights) const
{
    const Stage world{glm::mat3(1.0f), glm::vec3(0.0f), &instances, &lights, nullptr};
    static const std::string kFar = ".far";
    const int cx = int(std::floor(eye.x / kChunk)), cz = int(std::floor(eye.z / kChunk));
    for (int x = cx - 2; x <= cx + 2; ++x)
        for (int z = cz - 2; z <= cz + 2; ++z) {
            const City::Cell* c = m_city.cell({x, z});
            if (!c)
                continue;
            for (const City::Set& s : c->sets) {
                const Kind& k = kKinds[s.kind];
                const float d = glm::distance(s.at, eye);
                if (d > k.seen || (!loose.empty() && loose.count(&s)))
                    continue;
                const bool hangs = s.kind == LanternRed || s.kind == LanternWhite || s.kind == LanternString;
                const glm::mat3 r = hangs && swing && d < 60.0f ? swing(s) * yawed(s.yaw) : yawed(s.yaw);
                const std::string name = k.name;
                const std::vector<Kit::Piece>& whole = m_kit.whole(name);
                for (size_t i = 0; i < whole.size(); ++i) { // the body first, then what's lit and glazed
                    const bool far = i == 0 && d > 28.0f;
                    world.put(far ? m_kit.whole(name + kFar).front().mesh : whole[i].mesh, s.at, r, {0, 0, 0, whole[i].glass ? 32.0f : 0.0f});
                }
                if (s.kind == TrafficSignal) {
                    const Signal now = m_net.ahead(m_net.arcs[size_t(s.extra)], seconds);
                    const char* lens[] = {".green", ".amber", ".red"};
                    const glm::vec3 colour[] = {{0.3f, 3.0f, 1.6f}, {3.2f, 1.6f, 0.2f}, {3.4f, 0.3f, 0.15f}};
                    for (const Kit::Piece& piece : m_kit.whole(name + lens[size_t(now)]))
                        world.put(piece.mesh, s.at, r);
                    if (d < 90.0f)
                        world.lamp(s.at + r * glm::vec3(2.8f, 5.3f, 0.7f), colour[size_t(now)] * 0.7f, 7.0f);
                }
                if (k.reach > 0.0f && nightLights > 0.05f && d < 80.0f)
                    world.lamp(s.at + r * k.lamp, k.glow * nightLights, k.reach);
            }
        }
}

} // namespace deck::tokyo
