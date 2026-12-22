// The Silver Rain: a pachinko parlour of the early sixties. You stand at a machine of real
// nails, load one ball at a time and flick it; a girl on a box between the rows feeds the
// machines that pay; and what you win buys cigarettes, which a woman round the corner buys.
#include "Parlour.h"

#include "../Look.h"
#include "../tokyo/City.h"
#include "../tokyo/Signs.h"
#include "../tokyo/Wall.h"
#include "ParlourKit.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>

namespace deck::rooms {
using namespace finish;
using namespace parlour;
using tokyo::paint;
using tokyo::tex;

namespace {
constexpr float kX = 2.72f, kBack = -6.3f, kFront = 3.4f, kHigh = 2.95f;
constexpr float kPitch = 0.58f, kFirst = -3.95f, kIsland = 0.36f;
constexpr int kWallRow = 10, kIslandRow = 8, kMachines = 2 * (kWallRow + kIslandRow), kKinds = 8;
constexpr int kCounter = 1000;
constexpr int kPack = 25, kPackYen = 45; // balls to a pack of cigarettes, and what she gives for one

struct Place { glm::vec3 at; float yaw; };
Place place(int i)
{
    if (i < kWallRow)
        return {{-kX + 0.16f, 0, kFirst + kPitch * float(i)}, kPi * 0.5f};
    if ((i -= kWallRow) < kWallRow)
        return {{kX - 0.16f, 0, kFirst + kPitch * float(i)}, -kPi * 0.5f};
    if ((i -= kWallRow) < kIslandRow)
        return {{-kIsland, 0, kFirst + kPitch * float(i)}, -kPi * 0.5f};
    return {{kIsland, 0, kFirst + kPitch * float(i - kIslandRow)}, kPi * 0.5f};
}

// Right hand on the lever, left feeding the hole.
void flicking(redline::physics::HumanoidPose& p, float t, float how)
{
    using namespace redline::physics;
    auto x = [](float a) { return glm::angleAxis(a, glm::vec3(1, 0, 0)); };
    auto z = [](float a) { return glm::angleAxis(a, glm::vec3(0, 0, 1)); };
    auto to = [&](Bone b, const glm::quat& q) { p.local[b] = glm::slerp(p.local[b], q, how); };
    const float beat = std::fmod(t, 0.72f) / 0.72f, pull = beat < 0.7f ? beat / 0.7f : (1.0f - beat) / 0.3f;
    to(UpperArmR, x(-0.48f) * z(-0.06f));
    to(ForeArmR, x(-0.92f + 0.10f * pull));
    to(UpperArmL, x(-0.44f) * z(-0.05f));
    to(ForeArmL, x(-1.02f - 0.05f * pull) * z(-0.28f));
    p.local[Head] = x(0.10f) * p.local[Head];
}

struct Patron { int machine; Dress dress; float power; };
constexpr Patron kPatrons[] = {
    {1, Dress::Labourer, 0.62f}, {4, Dress::Salaryman, 0.50f}, {5, Dress::SalarymanCoat, 0.71f}, {8, Dress::Student, 0.66f},
    {12, Dress::OldMan, 0.55f}, {15, Dress::SuitBrown, 0.64f}, {18, Dress::Labourer, 0.80f},
    {21, Dress::OfficeLady, 0.52f}, {24, Dress::Salaryman, 0.68f}, {30, Dress::SuitGrey, 0.60f}, {33, Dress::Labourer, 0.70f},
};
const Patron* patronAt(int machine)
{
    for (const Patron& p : kPatrons)
        if (p.machine == machine)
            return &p;
    return nullptr;
}

class Parlour : public Room {
public:
    Parlour(const Kit& kit, uint64_t seed) : Room(kit), m_rng(seed)
    {
        // Eight settings, tight to generous, dealt out over the rows afresh each night.
        for (uint32_t& s : m_seed)
            s = m_rng.next();
        for (int i = 0; i < kMachines; ++i) {
            Machine m;
            const uint32_t r = m_rng.below(100); // most are tight: he has to eat
            m.kind = int(r < 38 ? m_rng.below(3) : r < 85 ? 3 + m_rng.below(3) : 6 + m_rng.below(2));
            m.game = std::make_unique<Pachinko>(m_seed[m.kind], looseness(m.kind));
            m.balls = patronAt(i) ? 20 + int(m_rng.below(90)) : 0;
            m_machine.push_back(std::move(m));
        }
        build();
    }

    Way in() const override { return {{-1.35f, 0.02f, 2.55f}, 0.0f}; }
    void solid(redline::MeshBuilder& b) const override
    {
        auto box = [&](const glm::vec3& lo, const glm::vec3& hi) { b.box(lo, hi, glm::vec3(1.0f), redline::Material::Plain, false); };
        box({-kX - 0.3f, -0.3f, kBack - 0.3f}, {kX + 0.3f, 0.0f, kFront + 0.3f});
        box({-kX - 0.3f, 0, kBack}, {-kX + 0.18f, 3, kFront});
        box({kX - 0.18f, 0, kBack}, {kX + 0.3f, 3, kFront});
        box({-kX, 0, kFront - 0.1f}, {kX, 3, kFront + 0.3f});
        box({-kX, 0, kBack - 0.3f}, {kX, 3, kBack + 1.15f});
        box({-kIsland - 0.02f, 0, kFirst - 0.32f}, {kIsland + 0.02f, 3, kFirst + kPitch * (kIslandRow - 1) + 0.32f});
        for (const Patron& p : kPatrons) {
            const glm::vec3 a = stand(p.machine);
            box(a - glm::vec3(0.2f, 0, 0.2f), a + glm::vec3(0.2f, 1.7f, 0.2f));
        }
    }
    bool atMat(const glm::vec3& feet) const override
    {
        m_at = feet.z < kBack + 2.2f && std::abs(feet.x) < 1.6f ? kCounter : -1;
        float best = 0.55f;
        for (int i = 0; i < kMachines; ++i) {
            const glm::vec3 a = stand(i);
            if (const float d = glm::distance(glm::vec2(feet.x, feet.z), glm::vec2(a.x, a.z)); d < best && !patronAt(i)) {
                best = d;
                m_at = i;
            }
        }
        return m_at >= 0;
    }
    const char* game() const override { return m_at == kCounter ? "The prize counter" : "Play this machine"; }
    Table::Seat seat() const override
    {
        if (m_at == kCounter)
            return {{0.0f, 1.55f, kBack + 1.95f}, {0.0f, 1.28f, kBack}, 58.0f};
        const Place p = place(std::max(m_at, 0));
        const glm::mat3 r = yawed(p.yaw);
        return {p.at + r * glm::vec3(0.0f, kMid + 0.07f, 0.68f), p.at + r * glm::vec3(0.0f, kMid - 0.120f, 0.0f), 50.0f};
    }
    bool mayLeave() const override { return true; }
    void step(float dt, Night& night, Purse& purse, bool playing) override;
    void play(const Hands& h, Night& night, Purse& purse) override;
    void leave(Night& night, Purse& purse) override
    {
        if (m_mine >= kPack)
            exchange(night, purse);
    }
    void show(float seconds, Night& night, Purse& purse) override
    {
        m_at = m_at < 0 ? 7 : m_at;
        m_mine = std::max(m_mine, 60);
        m_pull = 0.62f;
        Hands h;
        h.actHeld = m_at != kCounter;
        for (float t = 0.0f; t < seconds; t += 1.0f / 60.0f) {
            play(h, night, purse);
            step(1.0f / 60.0f, night, purse, true);
        }
        night.cues.clear();
    }
    void draw(const Stage& s, const People& people, const glm::vec3& eye, float seconds) const override;
    void hud(Hud& h, const Night& night, const Purse& purse) const override;

private:
    struct Machine {
        int kind = 0, balls = 0;
        float lamp = 0.0f, wait = 0.0f;
        std::unique_ptr<Pachinko> game;
    };
    static float looseness(int kind) { return -1.0f + 2.0f * float(kind) / float(kKinds - 1); }
    static glm::vec3 stand(int i)
    {
        const Place p = place(i);
        return p.at + yawed(p.yaw) * glm::vec3(-0.02f, 0, 0.53f);
    }
    void exchange(Night& night, Purse& purse);
    void build();
    void drawMachine(const Stage& s, int i, float far, int& lamps) const;

    Rng m_rng;
    uint32_t m_seed[kKinds] = {};
    std::vector<Machine> m_machine;
    std::vector<Pachinko::Event> m_events;
    mutable int m_at = -1; // the machine in front of you
    int m_mine = 0, m_shot = 0, m_paid = 0;
    float m_pull = 0.5f, m_flick = 0.0f, m_time = 0.0f, m_clicked = 0.0f, m_call = -2.0f, m_girl = -2.0f, m_walk = 0.0f;
    Parts m_parts;
    std::unique_ptr<redline::Mesh> m_nails[kKinds], m_room, m_lit;
};

void Parlour::step(float dt, Night& night, Purse&, bool playing)
{
    using What = Pachinko::What;
    m_time += dt;
    m_flick = std::max(0.0f, m_flick - dt * 9.0f);
    for (int i = 0; i < kMachines; ++i) {
        Machine& m = m_machine[size_t(i)];
        const bool mine = playing && i == m_at;
        m.lamp = std::max(0.0f, m.lamp - dt);
        if (const Patron* who = patronAt(i)) {
            m.wait -= dt;
            if (m.balls == 0)
                m.balls = 50; // another hundred yen
            if (m.wait <= 0.0f && m.game->shoot(who->power)) {
                --m.balls;
                m.wait = m_rng.range(0.66f, 0.95f) + (m_rng.below(24) == 0 ? 2.5f : 0.0f);
            }
        } else if (m.game->balls().empty() && !mine)
            continue;
        m.game->step(dt);
        m_events.clear();
        m.game->drain(m_events);
        const Place p = place(i);
        const glm::mat3 r = yawed(p.yaw);
        int& have = patronAt(i) ? m.balls : m_mine;
        for (const Pachinko::Event& e : m_events) {
            const glm::vec3 at = p.at + r * glm::vec3(e.at.x, e.at.y + kMid, kBallZ);
            if (e.what == What::Back) {
                ++have;
                m_shot -= !patronAt(i);
            } else if (e.what == What::Pocket) {
                m.lamp = 1.6f;
                m_call = p.at.z;
                have += Pachinko::kPays; // yours even if you've turned your back on it
                night.sound("pachinko/payout", at, mine ? 0.95f : 0.16f);
                if (patronAt(i))
                    have = std::min(have, 400);
                else
                    m_paid += Pachinko::kPays;
            } else if (mine && e.what != What::Lost && m_time > m_clicked) {
                night.sound("pachinko/ball", at, std::clamp(e.speed * 0.32f, 0.05f, 0.55f));
                m_clicked = m_time + 0.035f;
            }
        }
    }
    // The girl goes to whoever was paid last.
    const float to = std::clamp(m_call, kFirst + 0.1f, kFirst + kPitch * (kIslandRow - 1) - 0.1f);
    const float go = std::clamp(to - m_girl, -0.8f * dt, 0.8f * dt);
    m_girl += go;
    m_walk = go > 0.0f ? 1.0f : go < 0.0f ? -1.0f : 0.0f;
}

void Parlour::play(const Hands& h, Night& night, Purse& purse)
{
    for (int k = 0; k < 2; ++k)
        if (const int yen = k ? 500 : 100; h.key[k]) {
            if (purse.yen(night) < yen)
                night.say("You haven't got " + yenText(yen) + ".");
            else {
                purse.set(night, purse.yen(night) - yen);
                m_mine += yen / Pachinko::kYenABall;
                night.sound("pachinko/payout", seat().look, 0.7f);
            }
        }
    if (m_at == kCounter) {
        if (h.act || h.click)
            exchange(night, purse);
        return;
    }
    m_pull = std::clamp(m_pull + h.scroll * 0.01f, 0.0f, 1.0f);
    if (!h.act && !h.actHeld && !h.click)
        return;
    if (m_mine <= 0) {
        if (h.act || h.click)
            night.say("No balls. A hundred yen buys fifty.");
        return;
    }
    if (m_machine[size_t(m_at)].game->shoot(m_pull)) {
        --m_mine;
        ++m_shot;
        m_flick = 1.0f;
        night.sound("pachinko/ball", seat().look + glm::vec3(0, -0.2f, 0), 0.5f);
    }
}

void Parlour::exchange(Night& night, Purse& purse)
{
    const int packs = m_mine / kPack;
    if (!packs) {
        night.say(m_mine ? "Twenty-five balls to a pack of cigarettes. You're short." : "\"Bring me some balls, dear, and I'll bring you a prize.\"");
        return;
    }
    m_mine -= packs * kPack;
    purse.set(night, purse.yen(night) + packs * kPackYen);
    night.sound("pachinko/payout", {0.0f, 1.1f, kBack + 1.1f}, 0.8f);
    night.say(std::to_string(packs) + (packs == 1 ? " pack" : " packs") + " of cigarettes. A woman at a hatch round the corner gives you " + yenText(packs * kPackYen) + " for " + (packs == 1 ? "it" : "them") + ", no questions.", 7.0f);
}

void Parlour::build()
{
    m_parts.build();
    for (int k = 0; k < kKinds; ++k)
        m_nails[k] = nailMesh(Pachinko(m_seed[k], looseness(k)));

    const Look& l = look();
    const auto& f = tokyo::finishes();
    Geo g, lit;
    const Skin wall = cloth(l.plaster, {0.80f, 0.76f, 0.63f}), dado = tex(f.tile[0], {0.55f, 0.72f, 0.70f}), floor = cloth(l.marble, {0.46f, 0.42f, 0.36f}), wood = cloth(l.darkWood, {0.50f, 0.34f, 0.23f});
    g.block({-kX - 0.2f, -0.2f, kBack - 0.2f}, {kX + 0.2f, 0.0f, kFront + 0.2f}, 0.0f, floor);
    g.block({-kX - 0.2f, kHigh, kBack - 0.2f}, {kX + 0.2f, kHigh + 0.2f, kFront + 0.2f}, 0.0f, cloth(l.plaster, {0.84f, 0.82f, 0.74f}));
    for (float side : {-1.0f, 1.0f}) {
        const float a = side > 0 ? kX : -kX - 0.2f;
        g.block({a, 0, kBack - 0.2f}, {a + 0.2f, kHigh, kFront + 0.2f}, 0.0f, wall);
        const float in = side > 0 ? kX - 0.16f : -kX, end = kFirst + kPitch * (kWallRow - 1) + 0.29f;
        g.block({in, 0, kFirst - 0.29f}, {in + 0.16f, 0.86f, end}, 0.003f, dado); // under the machines
        g.block({in, 1.84f, kFirst - 0.29f}, {in + 0.12f, 2.10f, end}, 0.006f, wood);
        g.block({side > 0 ? kX - 0.03f : -kX, 0, end}, {side > 0 ? kX : -kX + 0.03f, 1.0f, kFront}, 0.002f, dado);
    }
    g.block({-kX, 0, kBack - 0.2f}, {kX, kHigh, kBack}, 0.0f, wall);
    // The front: glass doors with the street's dark behind them.
    g.block({-kX, 2.30f, kFront - 0.05f}, {kX, kHigh, kFront + 0.2f}, 0.0f, wall);
    g.face({kX, 0, kFront + 0.02f}, {-kX, 0, kFront + 0.02f}, {-kX, 2.30f, kFront + 0.02f}, {kX, 2.30f, kFront + 0.02f}, metal({0.10f, 0.11f, 0.14f}, 0.08f));
    for (int k = 0; k <= 6; ++k) {
        const float x = -kX + 2.0f * kX * float(k) / 6.0f;
        g.block({x - 0.03f, 0, kFront - 0.05f}, {x + 0.03f, 2.30f, kFront + 0.03f}, 0.004f, aluminium());
        if (k > 0)
            g.bar({{x - 0.10f, 0.95f, kFront - 0.05f}, {x - 0.10f, 0.95f, kFront - 0.09f}, {x - 0.10f, 1.25f, kFront - 0.09f}, {x - 0.10f, 1.25f, kFront - 0.05f}}, 0.010f, chrome(), 8);
    }
    // The island, with a gap down its middle for the girl who feeds it.
    const float z0 = kFirst - 0.31f, z1 = kFirst + kPitch * (kIslandRow - 1) + 0.31f;
    for (float side : {-1.0f, 1.0f}) {
        const float in = side > 0 ? kIsland - 0.15f : -kIsland;
        g.block({in, 0, z0}, {in + 0.15f, 0.86f, z1}, 0.003f, dado);
    }
    for (float z : {z0 - 0.03f, z1})
        g.block({-kIsland - 0.01f, 0, z}, {kIsland + 0.01f, 1.88f, z + 0.03f}, 0.006f, wood);
    g.block({-0.19f, 0, z0}, {0.19f, 0.34f, z1}, 0.003f, cloth(f.boards, {0.6f, 0.5f, 0.4f})); // the box she walks on
    // Fluorescent tubes in tin troughs.
    for (float x : {-1.5f, 1.5f})
        for (float z : {-3.6f, -1.0f, 1.6f}) {
            g.block({x - 0.09f, kHigh - 0.07f, z - 0.66f}, {x + 0.09f, kHigh, z + 0.66f}, 0.01f, paint({0.80f, 0.80f, 0.78f}));
            for (float o : {-0.04f, 0.04f})
                lit.bar({{x + o, kHigh - 0.10f, z - 0.60f}, {x + o, kHigh - 0.10f, z + 0.60f}}, 0.016f, glow({3.2f, 3.4f, 3.3f}), 10);
        }
    flags(g, kX, kHigh);
    prizes(g, lit, kBack, dado, wood);
    m_room = std::make_unique<redline::Mesh>(g.data());
    m_lit = std::make_unique<redline::Mesh>(lit.data());
}

void Parlour::drawMachine(const Stage& s, int i, float far, int& lamps) const
{
    const Machine& m = m_machine[size_t(i)];
    const Place p = place(i);
    const glm::mat3 r = yawed(p.yaw);
    const auto at = [&](const glm::vec3& q) { return p.at + r * q; };
    const auto about = [](float a) { return glm::mat3(glm::rotate(glm::mat4(1.0f), a, glm::vec3(0, 0, 1))); };
    s.put(m_parts.box[i % 2].get(), p.at, r);
    s.put(m_parts.glass.get(), p.at, r, {0, 0, 0, 32});
    const bool on = m.lamp > 0.0f && std::fmod(m.lamp, 0.2f) < 0.12f;
    s.put(m_parts.lamp[on].get(), at({0.0f, 1.872f, -0.05f}), r);
    if (on && far < 6.0f && lamps++ < 3)
        s.lamp(at({0.0f, 1.90f, 0.10f}), glm::vec3(1.0f, 0.25f, 0.08f) * 0.8f, 1.6f);
    const float pull = i == m_at ? m_pull * (1.0f - m_flick) : 0.2f;
    s.put(m_parts.lever.get(), at(kLever), r * about(-0.1f - 0.75f * pull));
    if (far > 4.5f)
        return;
    s.put(m_nails[m.kind].get(), p.at, r);
    for (const Pachinko::Pocket& k : m.game->pockets())
        for (int side = 0; side < 2 && k.tulip; ++side)
            s.put(m_parts.petal[side].get(), at({k.at.x + (side ? 0.0087f : -0.0087f), k.at.y + kMid - 0.002f, 0.0f}), r * about((side ? -1.0f : 1.0f) * (k.open ? 0.42f : 0.0f)));
    for (const Pachinko::Windmill& w : m.game->mills())
        s.put(m_parts.mill.get(), at({w.at.x, w.at.y + kMid, 0.0f}), r * about(w.angle));
    for (const Pachinko::Ball& b : m.game->balls())
        s.put(m_parts.ball.get(), at({b.at.x, b.at.y + kMid, kBallZ}), r);
    // What's in the tray: rolled down to the feeding side, a layer at a time.
    const int have = std::min(i == m_at ? m_mine : m.balls, far < 1.5f ? 420 : 90);
    constexpr float d = Pachinko::kBall * 2.0f;
    for (int k = 0, layer = 0; k < have; ++layer)
        for (int c = 0; c < 28 - layer * 2 && k < have; ++c)
            for (int row = 0; row < 7 - (c + layer) % 2 && k < have; ++row, ++k)
                s.put(m_parts.ball.get(), at({0.139f - d * 0.5f * float(layer) - d * 0.93f * float(c) - 0.0006f * float((k * 7) % 3), 1.0238f + d * 0.80f * float(layer), 0.0215f + d * float(row) + d * 0.5f * float((c + layer) % 2)}), r);
}

void Parlour::draw(const Stage& s, const People& people, const glm::vec3& eye, float seconds) const
{
    s.put(m_room.get(), glm::vec3(0.0f));
    s.put(m_lit.get(), glm::vec3(0.0f));
    for (float x : {-1.5f, 1.5f})
        for (float z : {-3.6f, -1.0f, 1.6f})
            s.strip({x, kHigh - 0.12f, z - 0.6f}, {x, kHigh - 0.12f, z + 0.6f}, glm::vec3(0.92f, 1.0f, 0.94f) * 2.3f, 6.0f);
    s.lamp({0.0f, 2.3f, kBack + 1.0f}, glm::vec3(1.0f, 0.86f, 0.62f) * 1.6f, 4.0f);
    int lamps = 0;
    for (int i = 0; i < kMachines; ++i)
        drawMachine(s, i, glm::distance(eye, s.world(place(i).at + glm::vec3(0, kMid, 0))), lamps);
    for (size_t i = 0; i < std::size(kPatrons); ++i) {
        Person p;
        p.dress = kPatrons[i].dress;
        p.at = stand(kPatrons[i].machine);
        p.yaw = place(kPatrons[i].machine).yaw + kPi;
        p.seed = uint32_t(7100 + i * 37);
        p.act = flicking;
        p.how = 1.0f;
        p.nod = 0.10f;
        people.draw(s, p, eye, seconds + float(i) * 0.31f);
    }
    Person girl;
    girl.dress = Dress::OfficeLady;
    girl.at = {0.0f, 0.34f, m_girl};
    girl.yaw = m_walk > 0.0f ? 0.0f : m_walk < 0.0f ? kPi : kPi * 0.5f;
    girl.seed = 8101;
    girl.nod = 0.25f;
    people.draw(s, girl, eye, seconds);
    Person lady;
    lady.dress = Dress::OfficeLady;
    lady.at = {-0.25f, 0.0f, kBack + 0.46f};
    lady.seed = 8110;
    people.draw(s, lady, eye, seconds);
}

void Parlour::hud(Hud& h, const Night& night, const Purse& purse) const
{
    const float x = h.width() - 330.0f;
    h.panel({x, 150.0f}, {290.0f, 150.0f});
    h.text(std::to_string(m_mine) + (m_mine == 1 ? " ball" : " balls"), {x + 22.0f, 202.0f}, 42.0f, Hud::kGold, redline::TextAlign::Left, Hud::Face::Deco);
    h.text("Won " + std::to_string(m_paid) + ", shot " + std::to_string(m_shot), {x + 22.0f, 240.0f}, 24.0f, Hud::kCream);
    h.text(yenText(purse.yen(night)), {x + 22.0f, 276.0f}, 24.0f, Hud::kCream);
    if (m_at == kCounter) {
        h.keys({{"Space", "Hand in your balls, 25 to a pack"}, {"1", "50 balls, 100 yen"}, {"2", "250 balls, 500 yen"}, {"E", "Step away"}});
        return;
    }
    h.text("Lever", {x + 22.0f, 338.0f}, 22.0f, Hud::kCream);
    h.meter({x + 90.0f, 322.0f}, 200.0f, m_pull, Hud::kGold);
    h.keys({{"Space", "Hold to flick"}, {"Wheel", "How hard"}, {"1", "50 balls, 100 yen"}, {"2", "250 balls, 500 yen"}, {"E", "Step away"}});
}
} // namespace

std::unique_ptr<Room> makeParlour(const Kit& kit, uint64_t seed) { return std::make_unique<Parlour>(kit, seed); }

} // namespace deck::rooms
