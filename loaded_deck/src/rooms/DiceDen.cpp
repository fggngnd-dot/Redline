// The dice den in a railway arch: a brick vault, a raised floor of rush mats, one
// bare lamp, and cho-han under a cane cup while the trains go over.
#include "../Chohan.h"
#include "../CupDice.h"
#include "../Geo.h"
#include "../tokyo/City.h"
#include "Room.h"

#include <algorithm>

namespace deck::rooms {
using namespace finish;
using redline::Material;
using Side = Chohan::Side;

namespace {
constexpr float kX = 4.2f, kZ = 2.55f, kSpring = 1.75f, kCrown = 3.25f;
constexpr float kFloor = 0.30f, kEdge = 2.75f; // the raised floor runs from -kX to kEdge
constexpr glm::vec3 kMat{-0.55f, kFloor, 0.0f};
constexpr float kCloth = 0.058f, kSeat = 0.085f; // the mat's top; a cushion's
constexpr glm::vec3 kLamp{-0.55f, 3.22f, 0.12f};
constexpr float kFlex = 0.985f;
constexpr glm::vec3 kBrazier{-3.35f, kFloor, -1.65f};
constexpr float kMine = 0.70f; // how far along the mat you sit, beside the caller

// Who comes to the mat. x along it, z which side: + the caller's.
struct Regular { const char* name; Dress dress; float x, z, bold, cho; int purse; bool cross; };
constexpr Regular kRegulars[] = {
    {"The fishmonger", Dress::MatWork, -1.36f, 0.86f, 0.40f, 0.70f, 62000, true},
    {"The clerk", Dress::MatGrey, -0.70f, 0.86f, 0.22f, 0.50f, 48000, false},
    {"The guitarist", Dress::MatShirt, 1.38f, 0.86f, 0.35f, 0.45f, 36000, true},
    {"The landlord", Dress::MatOld, 0.72f, -0.86f, 0.30f, 0.35f, 140000, true},
    {"The old man", Dress::MatOld, -0.74f, -0.86f, 0.18f, 0.30f, 54000, false},
    {"The welder", Dress::MatWork, 1.38f, -0.86f, 0.45f, 0.55f, 40000, true},
};
constexpr size_t kGuests = std::size(kRegulars);

constexpr float kRise = kCrown - kSpring, kRound = (kZ * kZ + kRise * kRise) / (2.0f * kRise); // the vault's radius
float arch(float z) { return kCrown - kRound + std::sqrt(std::max(0.0f, kRound * kRound - z * z)); }

// Cloth hung from the top of `tall` metres: half a width at the top, and at the hem.
void hang(Geo& g, const glm::vec3& at, float tall, float top, float hem, float deep, float seed, const Skin& skin)
{
    constexpr int around = 48, up = 14;
    auto p = [&](int i, int j) {
        const float h = float(j) / up, a = kTau * float(i % around) / around, open = 1.0f - h;
        const float w = glm::mix(top, hem, std::pow(open, 0.45f)), d = glm::mix(0.018f, deep, std::pow(open, 0.4f));
        const float fold = 1.0f + 0.16f * open * std::sin(7.0f * a + seed + 0.8f * std::sin(h * 4.0f + seed));
        return at + glm::vec3(std::sin(a) * w * fold, h * tall, std::cos(a) * d * fold);
    };
    for (int j = 0; j < up; ++j)
        for (int i = 0; i < around; ++i) {
            uint32_t v[4];
            for (int c = 0; c < 4; ++c) {
                const int ii = i + (c == 1 || c == 2), jj = j + (c > 1);
                const glm::vec3 n = glm::normalize(glm::cross(p(ii + 1, jj) - p(ii + around - 1, jj), p(ii, std::min(jj + 1, up)) - p(ii, std::max(jj - 1, 0))));
                v[c] = g.put(p(ii, jj), n, skin, {float(ii) / around * 1.2f, float(jj) / up * tall});
            }
            g.addTriangle(v[0], v[1], v[2]);
            g.addTriangle(v[0], v[2], v[3]);
        }
}

class DiceDen final : public Room {
public:
    DiceDen(const Kit& kit, uint64_t seed) : Room(kit), m_rng(seed ^ 0xc40a4u), m_game(seed)
    {
        build();
        for (const Regular& r : kRegulars)
            m_game.join(r.name, r.purse, r.bold, r.cho);
        m_nextTrain = m_rng.range(24.0f, 54.0f);
    }

    Way in() const override { return {{3.55f, 0.02f, 0.75f}, -kPi * 0.5f}; }
    const char* game() const override { return "Sit down to cho-han"; }
    bool mayLeave() const override { return !staked(); }
    bool atMat(const glm::vec3& f) const override { return glm::length(glm::vec2(f.x, f.z) - glm::vec2(kMat.x + kMine, 1.25f)) < 0.95f; }
    Table::Seat seat() const override // you lean in to see how they fell
    {
        const glm::vec3 eye{kMat.x + kMine + 0.03f, kFloor + 0.90f, 0.78f}, look{kMat.x + 0.10f, kFloor + 0.26f, -0.42f};
        return {glm::mix(eye, eye + glm::vec3(-0.10f, -0.04f, -0.10f), m_peer), glm::mix(look, den(m_cup.dice()[0].position), m_peer), glm::mix(62.0f, 15.0f, m_peer)};
    }
    glm::vec3 shake() const override { return m_shake * 0.00022f; }

    void solid(redline::MeshBuilder& b) const override
    {
        auto box = [&](const glm::vec3& lo, const glm::vec3& hi) { b.box(lo, hi, glm::vec3(1.0f), Material::Plain, false); };
        box({-kX - 1, -1, -kZ - 1}, {kX + 1, 0, kZ + 1});
        box({-kX, 0, -kZ}, {kEdge, kFloor, kZ});
        box({kEdge, 0, 0.3f}, {kEdge + 0.42f, 0.15f, 1.3f});
        box({-kX - 1, 0, kZ - 0.12f}, {kX + 1, 4, kZ + 1});
        box({-kX - 1, 0, -kZ - 1}, {kX + 1, 4, -kZ + 0.12f});
        box({kX, 0, -kZ - 1}, {kX + 1, 4, kZ + 1});
        box({-kX - 1, 0, -kZ - 1}, {-kX, 4, kZ + 1});
        box({kMat.x - 1.9f, kFloor, -1.2f}, {kMat.x + 1.9f, 2, 0.60f}); // nobody walks over the game
        box(kBrazier - glm::vec3(0.25f, 0, 0.25f), kBrazier + glm::vec3(0.25f, 1.5f, 0.25f));
        box({-kX, 0, 1.5f}, {-3.2f, 1.9f, kZ});
    }

    void step(float dt, Night& night, Purse& purse, bool playing) override
    {
        m_time += dt;
        m_for += dt;
        trains(dt, night);
        m_cup.step(dt, {0, -kG, 0}, m_shake);
        for (const CupDice::Knock& k : m_cup.takeKnocks())
            if (k.speed > 0.22f && m_time - m_knocked > 0.05f && k.on != CupDice::Knock::On::Needle) {
                m_knocked = m_time;
                night.sound("den/clack", den(k.position), std::min(0.5f, k.speed * 0.25f));
            }
        for (float& r : m_reach)
            r = std::max(0.0f, r - dt / 0.9f);
        const auto cup = m_cup.phase();
        const bool holds = cup == CupDice::Phase::Shake || cup == CupDice::Phase::Lifting || cup == CupDice::Phase::Open;
        m_hold += (float(holds) - m_hold) * std::min(1.0f, dt * 11.0f);
        const bool fell = m_phase == Phase::Open || (m_phase == Phase::Paid && m_for < 2.2f);
        m_peer += (float(fell) - m_peer) * std::min(1.0f, dt * 3.5f);
        m_calling = m_phase == Phase::Bets ? 0.5f + 0.5f * std::sin(m_time * 2.1f) : std::max(0.0f, m_calling - dt * 2.0f);

        auto& me = m_game.guests()[0];
        if (!staked())
            me.purse = purse.yen(night);
        switch (m_phase) {
        case Phase::Rest:
            if (m_for > 2.4f) {
                for (size_t i = 1; i <= kGuests; ++i) // the cleaned-out and the lucky go home, and someone like them sits down
                    if (auto& g = m_game.guests()[i]; g.purse < 4000 || g.purse > kRegulars[i - 1].purse * 5)
                        g.purse = int(float(kRegulars[i - 1].purse) * m_rng.range(0.6f, 1.4f)) / 100 * 100 * (night.hour > 24.0f ? 3 : 1);
                m_cup.shake(m_rng);
                night.sound("den/shake", den({0, 0.2f, 0}));
                m_down = false;
                go(Phase::Shake);
            }
            break;
        case Phase::Shake:
            if (!m_down && !m_cup.diceInHand()) {
                m_down = true;
                night.sound("den/down", den({}));
            }
            if (cup == CupDice::Phase::Covered) {
                m_next = 1.0f;
                m_quiet = m_ready = false;
                go(Phase::Bets);
            }
            break;
        case Phase::Bets:
            bets(dt, night, playing);
            break;
        case Phase::Matched:
            if (m_for > 1.7f) {
                for (size_t i = 0; i < m_bets.size(); ++i)
                    m_bets[i] = m_game.guests()[i].bet;
                m_cup.open();
                go(Phase::Open);
            }
            break;
        case Phase::Open:
            if (cup == CupDice::Phase::Open)
                pay(night, purse, playing);
            break;
        case Phase::Paid:
            if (m_for > 5.0f) {
                m_bets = {};
                go(Phase::Rest);
            }
            break;
        }
    }

    void play(const Hands& h, Night& night, Purse& purse) override
    {
        chooseMarker(h, m_marker);
        m_over = h.pointer.x < 0.0f ? 0 : 1;
        if (m_phase != Phase::Bets)
            return;
        auto& me = m_game.guests()[0];
        if (h.click) {
            const Side side = m_over ? Side::Han : Side::Cho;
            if (me.bet[size_t(side) ^ 1])
                night.say("One side or the other, not both. Right click takes it back.");
            else if (staked() + kMarker[m_marker] > most(night))
                night.say("\"That's all the room can cover.\"");
            else if (!m_game.put(0, side, kMarker[m_marker]))
                night.say("You haven't got that much.");
            else {
                m_reach[0] = 1.0f;
                m_ready = false;
                night.sound("den/clack", mark(0), 0.5f);
            }
        }
        if (h.rightClick && staked()) {
            m_game.takeBack(0);
            m_ready = false;
            night.sound("chips/slide", mark(0), 0.5f);
        }
        if (h.act)
            m_ready = true;
        purse.set(night, me.purse);
    }

    void show(float seconds, Night& night, Purse& purse) override
    {
        for (float t = 0; t < seconds; t += 1.0f / 60) {
            step(1.0f / 60, night, purse, true);
            if (m_phase == Phase::Bets && m_for > 3.0f && !staked()) {
                m_game.put(0, Side::Cho, 3000);
                purse.set(night, m_game.guests()[0].purse);
                m_ready = true;
            }
        }
        night.cues.clear();
    }

    void draw(const Stage& s, const People& people, const glm::vec3& eye, float t) const override
    {
        furniture(s, t);
        // The dice are nobody's business until the cup is off.
        const Placed& cup = m_cup.cup();
        s.put(mesh("den_cup"), den(cup.position), glm::mat3_cast(turned(cup.rotation)));
        if (const auto p = m_cup.phase(); p == CupDice::Phase::Lifting || p == CupDice::Phase::Open || p == CupDice::Phase::Idle)
            for (const Placed& d : m_cup.dice())
                s.put(mesh("den_die"), den(d.position), glm::mat3_cast(turned(d.rotation)));
        for (const Grain& g : m_dust)
            if (g.fall >= 0.0f)
                s.put(m_grain.get(), {g.from.x, glm::mix(arch(g.from.z) - 0.05f, kFloor, g.fall * g.fall), g.from.z});
        money(s);
        company(s, people, eye, t);
    }

    void hud(Hud& h, const Night& night, const Purse&) const override
    {
        const float mid = h.width() * 0.5f;
        using Face = Hud::Face;
        constexpr auto kMid = redline::TextAlign::Center;
        const auto& me = m_game.guests()[0];
        const bool betting = m_phase == Phase::Bets, after = m_phase == Phase::Open || m_phase == Phase::Paid;
        if (m_phase == Phase::Rest || m_phase == Phase::Shake)
            h.text(m_phase == Phase::Rest ? "The dice go in the cup" : "The cup goes down", {mid, 92.0f}, 30.0f, Hud::kCream, kMid);
        else if (m_phase != Phase::Open) {
            h.text(m_game.call().reading, {mid, 92.0f}, 44.0f, Hud::kCream, kMid, Face::Deco);
            h.text(m_game.call().english, {mid, 128.0f}, 26.0f, Hud::kCream, kMid);
        }
        if (m_phase == Phase::Paid && me.won)
            h.text(me.won > 0 ? "You win " + yenText(me.won) : "You lose " + yenText(-me.won), {mid, 178.0f}, 36.0f, me.won > 0 ? Hud::kGreen : Hud::kRed, kMid, Face::Deco);
        for (int side = 0; side < 2; ++side) {
            const float x = mid + (side ? 400.0f : -400.0f);
            int down = 0;
            for (size_t i = 0; i <= kGuests; ++i)
                down += after ? m_bets[i][size_t(side)] : m_game.guests()[i].bet[size_t(side)];
            const bool lit = (betting && m_over == side) || (m_phase == Phase::Paid && down && int(m_won) == side);
            h.panel({x - 130.0f, 905.0f}, {260.0f, 104.0f});
            h.text(side ? "Han, odd" : "Cho, even", {x, 941.0f}, 30.0f, lit ? Hud::kGold : Hud::kCream, kMid, Face::Deco);
            h.text(yenText(down), {x, 969.0f}, 22.0f, Hud::kCream, kMid);
            if (const int mine = after ? m_bets[0][size_t(side)] : me.bet[size_t(side)])
                h.text("Yours: " + yenText(mine), {x, 995.0f}, 22.0f, Hud::kGold, kMid);
        }
        // The last throws, newest on the right: gold for odd.
        const auto& past = m_game.history();
        const size_t n = std::min<size_t>(past.size(), 10);
        for (size_t i = 0; i < n; ++i) {
            const auto& d = past[past.size() - n + i];
            h.text(std::to_string(d[0]) + " " + std::to_string(d[1]), {mid + (float(i) - float(n - 1) * 0.5f) * 44.0f, 960.0f}, 20.0f,
                   Chohan::winner(d[0], d[1]) == Side::Cho ? Hud::kCream : Hud::kGold, kMid);
        }
        h.text(yenText(me.purse), {60.0f, 200.0f}, 24.0f, Hud::kCream);
        markerHud(h, m_marker, std::min(me.purse, most(night)));
        if (betting)
            h.keys({{"Left click", "Bet on that side"}, {"Right click", "Take it back"}, {"Wheel", "Marker"}, {"Space", m_ready ? "Waiting for the room" : "Ready"}, {"E", "Get up"}});
        else if (mayLeave())
            h.keys({{"E", "Get up"}});
    }

private:
    enum class Phase { Rest, Shake, Bets, Matched, Open, Paid };
    struct Grain { glm::vec3 from{0.0f}; float fall = -1.0f; };

    // The cup's own frame has its thrower at +z; here he sits at -z.
    static glm::vec3 den(const glm::vec3& p) { return kMat + glm::vec3(-p.x, p.y + kCloth, -p.z); }
    static glm::quat turned(const glm::quat& q) { return glm::angleAxis(kPi, glm::vec3(0, 1, 0)) * q; }
    static glm::vec3 place(size_t i) { return i ? kMat + glm::vec3(kRegulars[i - 1].x, 0, kRegulars[i - 1].z) : kMat + glm::vec3(kMine, 0, 0.86f); }
    static glm::vec3 mark(size_t i) // where their bet goes
    {
        const glm::vec3 p = place(i);
        return {p.x, kFloor + kCloth, p.z > 0 ? 0.21f : -0.21f};
    }
    int staked() const { return m_game.guests()[0].bet[0] + m_game.guests()[0].bet[1]; }
    static int most(const Night& n) { return n.hour < 24.0f ? 100000 : 300000; } // one throw, one guest
    void go(Phase p)
    {
        m_phase = p;
        m_for = 0.0f;
    }

    void trains(float dt, Night& night)
    {
        m_train += dt;
        if (m_train > trainLasts() && (m_nextTrain -= dt) < 0.0f) {
            m_train = 0.0f;
            m_strength = m_rng.range(0.55f, 1.0f);
            m_nextTrain = m_rng.range(38.0f, 95.0f);
            night.sound("train/overhead", {0, 3.0f, 0}, 1.4f);
        }
        m_shake = m_train < trainLasts() ? trainShake(m_train, m_strength) : glm::vec3(0.0f);
        m_lamp.step(dt, m_shake * 0.09f, kFlex);
        for (Grain& g : m_dust) {
            if (g.fall >= 0.0f) {
                g.fall += dt * 1.3f;
                if (g.fall > 1.0f)
                    g.fall = -1.0f;
            } else if (glm::length(m_shake) > 9.0f && m_rng.unit() < dt * 2.5f) {
                g.from = {m_rng.range(-3.0f, 2.2f), 0, m_rng.range(-1.4f, 1.4f)};
                g.fall = 0.0f;
            }
        }
    }

    void bets(float dt, Night& night, bool playing)
    {
        m_next -= dt;
        if (!m_quiet && m_next < 0.0f) {
            std::array<int, kGuests + 1> was;
            for (size_t i = 0; i <= kGuests; ++i)
                was[i] = m_game.guests()[i].purse;
            m_quiet = !m_game.guestBets();
            for (size_t i = 1; i <= kGuests; ++i)
                if (m_game.guests()[i].purse != was[i]) {
                    m_reach[i] = 1.0f;
                    night.sound("den/clack", mark(i), 0.35f);
                }
            m_next = m_rng.range(0.55f, 1.3f);
            m_asked = m_game.shortBy();
        } else if (m_quiet && m_game.shortBy() > m_asked) { // you've put more down since: he calls again
            m_quiet = false;
            m_next = 0.6f;
        }
        if (m_quiet && (!playing || m_ready || m_for > 28.0f) && m_for > 5.0f) {
            m_game.close();
            go(Phase::Matched);
        }
    }

    void pay(Night& night, Purse& purse, bool playing)
    {
        auto& me = m_game.guests()[0];
        m_faces = m_cup.faces();
        if (m_cup.counts()) {
            m_game.settle(m_faces[0], m_faces[1]);
            m_won = Chohan::winner(m_faces[0], m_faces[1]);
            night.sound("chips/pile_push", den({0, 0, -0.1f}), 0.7f);
        } else {
            m_game.voidThrow();
            m_bets = {};
        }
        purse.set(night, me.purse);
        (me.won > 0 ? night.won : night.lost) += std::abs(me.won) / Purse::kRate;
        if (me.won > 0)
            night.sound("crowd/react", den({0, 0.6f, 0}), 0.5f);
        if (m_cup.shifts() && playing)
            night.say("The train turned a die over under the cup.", 5.0f);
        go(Phase::Paid);
    }

    void furniture(const Stage& s, float t) const
    {
        s.put(m_shell.get(), glm::vec3(0.0f));
        s.put(m_lit.get(), glm::vec3(0.0f));
        putKit(s, m_kit, "den_mat", kMat);
        const glm::mat3 hang = m_lamp.turn();
        putKit(s, m_kit, "den_lamp", kLamp, hang);
        s.lamp(kLamp + hang * glm::vec3(0, -kFlex - 0.06f, 0), glm::vec3(1.0f, 0.76f, 0.50f) * 5.6f, 7.5f);
        const float ember = 0.8f + 0.2f * std::sin(t * 2.3f) * std::sin(t * 1.1f + 1.0f);
        putKit(s, m_kit, "den_brazier", kBrazier);
        s.lamp(kBrazier + glm::vec3(0, 0.55f, 0), glm::vec3(1.0f, 0.28f, 0.07f) * 1.5f * ember, 2.6f);
        s.lamp({3.75f, 2.0f, -1.7f}, glm::vec3(1.0f, 0.62f, 0.30f) * 0.9f, 3.6f); // by the door
        putKit(s, m_kit, "den_crate", {-3.72f, kFloor, 1.98f}, yawed(0.12f));
        putKit(s, m_kit, "den_crate", {-3.70f, kFloor + 0.31f, 2.0f}, yawed(-0.08f));
        putKit(s, m_kit, "den_crate", {-3.35f, kFloor, -0.75f}, yawed(1.45f));
        putKit(s, m_kit, "tb_ashtray", {-3.35f, kFloor + 0.32f, -0.62f});
        putKit(s, m_kit, "tb_matches", {-3.28f, kFloor + 0.32f, -0.86f}, yawed(0.6f));
        for (float z : {0.90f, -0.84f}) // the caller's and the thrower's
            putKit(s, m_kit, "den_cushion", kMat + glm::vec3(0, 0, z));
        for (size_t i = 0; i <= kGuests; ++i)
            putKit(s, m_kit, "den_cushion", place(i) + glm::vec3(0, 0, i ? 0.0f : 0.12f), yawed(0.06f * std::sin(float(i) * 3.1f)));
    }

    // What's left by each knee, and what's down at the edge of the cloth.
    void money(const Stage& s) const
    {
        const bool after = m_phase == Phase::Open || m_phase == Phase::Paid;
        const float k = m_phase == Phase::Paid ? glm::smoothstep(0.6f, 1.6f, m_for) : 0.0f;
        for (size_t i = 0; i <= kGuests; ++i) {
            const auto& g = m_game.guests()[i];
            const glm::vec3 at = place(i);
            if (i)
                markers(s, m_kit, {at.x + 0.36f, kFloor + 0.004f, at.z * 0.72f}, 0.0f, std::min(g.purse, 60000) / 500 * 500);
            const auto& bet = after ? m_bets[i] : g.bet;
            for (size_t side = 0; side < 2; ++side) {
                if (!bet[side])
                    continue;
                // Lengthwise for even, crosswise for odd, so the mat can be read at a glance.
                const bool won = size_t(m_won) == side;
                glm::vec3 p = mark(i);
                int worth = bet[side];
                if (!won)
                    p = glm::mix(p, den({0, 0, -0.26f}), k); // to the caller, who pays out
                else if (k > 0.5f)
                    worth += bet[side] - bet[side] * Chohan::cut(m_faces[0], m_faces[1]) / 100;
                if (k < 0.98f || won)
                    markers(s, m_kit, p, side ? kPi * 0.5f : 0.0f, worth);
            }
        }
    }

    Kneeler sitting(Dress d, float x, float z, uint32_t seed) const
    {
        Kneeler k;
        k.person.dress = d;
        k.person.at = kMat + glm::vec3(x, kSeat, z);
        k.person.yaw = z > 0 ? kPi : 0.0f;
        k.person.seed = seed;
        return k;
    }

    void company(const Stage& s, const People& people, const glm::vec3& eye, float t) const
    {
        const Placed& cup = m_cup.cup();
        Kneeler thrower = sitting(Dress::MatBare, 0.0f, -0.84f, 11);
        thrower.reach[1] = m_hold;
        thrower.hand[1] = den(cup.position + cup.rotation * glm::vec3(0, 0.11f, 0));
        thrower.lean = 0.12f;
        thrower.nod = 0.30f;
        drawKneeling(people, s, thrower, eye, t);
        Kneeler caller = sitting(Dress::MatSuit, 0.0f, 0.90f, 23);
        caller.reach[0] = caller.reach[1] = m_calling * 0.8f;
        caller.hand[0] = kMat + glm::vec3(-0.42f, 0.32f, 0.36f);
        caller.hand[1] = kMat + glm::vec3(0.42f, 0.32f, 0.36f);
        caller.turn = m_phase == Phase::Bets ? 0.7f * std::sin(m_time * 0.9f) : 0.0f;
        caller.nod = 0.15f;
        drawKneeling(people, s, caller, eye, t);
        const float keen = m_phase == Phase::Open || m_phase == Phase::Matched ? 1.0f : 0.35f;
        for (size_t i = 1; i <= kGuests; ++i) {
            const Regular& r = kRegulars[i - 1];
            Kneeler g = sitting(r.dress, r.x, r.z, uint32_t(40 + i * 7));
            g.cross = r.cross;
            g.reach[1] = std::sin(m_reach[i] * kPi);
            g.hand[1] = mark(i) + glm::vec3(0, 0.05f, 0);
            g.lean = 0.16f + 0.16f * keen + 0.03f * std::sin(t * 0.6f + float(i));
            // Heads go to the cup when it matters, and round the mat when it doesn't.
            const float toCup = std::atan2(-r.x, std::abs(r.z)) * (r.z > 0 ? -1.0f : 1.0f);
            g.turn = std::clamp(toCup, -0.9f, 0.9f) * (0.5f + 0.5f * keen) + (1.0f - keen) * 0.35f * std::sin(t * 0.37f + float(i) * 2.0f);
            g.nod = m_phase == Phase::Paid && m_game.guests()[i].won < 0 ? 0.45f : 0.12f;
            drawKneeling(people, s, g, eye, t);
        }
        Person lookout; // just inside the door
        lookout.dress = Dress::SuitNavy;
        lookout.at = {3.62f, 0, -1.55f};
        lookout.yaw = -1.1f;
        lookout.seed = 77;
        people.draw(s, lookout, eye, t);
    }

    void build()
    {
        const tokyo::Finishes& f = tokyo::finishes();
        const Look& l = look();
        const Skin brick = cloth(f.brick, {0.62f, 0.56f, 0.52f}), soot = cloth(f.brick, {0.40f, 0.36f, 0.34f}), ground = cloth(f.concrete, {0.40f, 0.38f, 0.35f}),
                   post = cloth(l.darkWood, {0.55f, 0.42f, 0.32f}), plank = cloth(f.boards, {1.5f, 1.25f, 1.0f}), tin = cloth(f.tin, {0.7f, 0.7f, 0.7f}),
                   black{{0.02f, 0.02f, 0.02f}, Material::Plain, -1};
        Geo g, lit;
        // The vault, laid in courses that follow the curve.
        constexpr int n = 40;
        float along = kSpring;
        auto inward = [](float z, float y) { return glm::normalize(glm::vec3(0, kCrown - kRound - y, -z)); };
        for (int i = 0; i < n; ++i) {
            const float za = kZ - 2.0f * kZ * float(i) / n, zb = kZ - 2.0f * kZ * float(i + 1) / n, ya = arch(za), yb = arch(zb);
            const float len = std::hypot(zb - za, yb - ya);
            const glm::vec3 na = inward(za, ya), nb = inward(zb, yb);
            const uint32_t v = g.put({-kX, ya, za}, na, soot, {0, along});
            g.put({kX, ya, za}, na, soot, {2 * kX, along});
            g.put({kX, yb, zb}, nb, soot, {2 * kX, along + len});
            g.put({-kX, yb, zb}, nb, soot, {0, along + len});
            const glm::vec3 up = glm::cross(glm::vec3(1, 0, 0), glm::vec3(0, yb - ya, zb - za));
            if (glm::dot(up, na) > 0.0f) {
                g.addTriangle(v, v + 1, v + 2);
                g.addTriangle(v, v + 2, v + 3);
            } else {
                g.addTriangle(v, v + 2, v + 1);
                g.addTriangle(v, v + 3, v + 2);
            }
            along += len;
            // The end walls, in strips up to the curve.
            g.face({-kX, 0, za}, {-kX, 0, zb}, {-kX, yb, zb}, {-kX, ya, za}, brick);
            g.face({kX, 0, zb}, {kX, 0, za}, {kX, ya, za}, {kX, yb, zb}, brick);
        }
        g.face({-kX, 0, -kZ}, {kX, 0, -kZ}, {kX, kSpring, -kZ}, {-kX, kSpring, -kZ}, brick);
        g.face({kX, 0, kZ}, {-kX, 0, kZ}, {-kX, kSpring, kZ}, {kX, kSpring, kZ}, brick);
        g.face({-kX, 0, kZ}, {kX, 0, kZ}, {kX, 0, -kZ}, {-kX, 0, -kZ}, ground);
        for (float s : {-1.0f, 1.0f}) { // a stone course at the springing
            const float a = s * kZ, b = s * (kZ - 0.07f);
            g.block({-kX, kSpring - 0.09f, std::min(a, b)}, {kX, kSpring + 0.05f, std::max(a, b)}, 0.01f, cloth(f.stone, {0.5f, 0.48f, 0.45f}));
        }
        // The raised floor: a plank edge, then mats.
        g.block({kEdge - 0.09f, 0.0f, -kZ}, {kEdge, kFloor, kZ}, 0.008f, post);
        g.face({-kX, kFloor - 0.02f, kZ}, {kEdge, kFloor - 0.02f, kZ}, {kEdge, kFloor - 0.02f, -kZ}, {-kX, kFloor - 0.02f, -kZ}, plank);
        mats(g, {-kX + 0.05f, -kZ + 0.02f}, {kEdge - 0.10f, kZ - 0.02f}, kFloor);
        g.block({kEdge + 0.02f, 0, 0.32f}, {kEdge + 0.42f, 0.15f, 1.28f}, 0.03f, cloth(f.granite, {0.7f, 0.68f, 0.65f})); // the step
        // Shoes, in a row for a quick way out.
        const Skin strap{{0.35f, 0.05f, 0.05f}, Material::Plain, -1};
        for (int i = 0; i < 8; ++i) {
            const size_t first = g.vertexCount();
            for (float o : {-0.055f, 0.055f}) {
                if (i % 3 == 1) { // geta
                    const Skin s = cloth(l.darkWood, {0.9f, 0.7f, 0.5f});
                    g.block({-0.115f, 0.035f, o - 0.045f}, {0.115f, 0.052f, o + 0.045f}, 0.006f, s);
                    for (float x : {-0.055f, 0.045f})
                        g.block({x, 0, o - 0.043f}, {x + 0.02f, 0.037f, o + 0.043f}, 0.002f, s);
                    for (float w : {-1.0f, 1.0f})
                        g.bar({{0.075f, 0.052f, o}, {0.03f, 0.075f, o + w * 0.02f}, {-0.04f, 0.052f, o + w * 0.036f}}, 0.005f, strap, 6);
                } else {
                    const Skin s{i % 2 ? glm::vec3(0.030f, 0.026f, 0.024f) : glm::vec3(0.10f, 0.055f, 0.03f), Material::Plain, -1};
                    g.cushion({0.03f, 0.036f, o}, {0.11f, 0.034f, 0.043f}, s, 3.0f);
                    g.cushion({-0.07f, 0.050f, o}, {0.055f, 0.048f, 0.038f}, s, 3.0f);
                }
            }
            g.transformFrom(first, yawed(0.10f * std::sin(float(i) * 2.7f)), {kEdge + 0.24f, 0, -2.1f + 0.29f * float(i)});
        }
        // The door: planks on two ledges, a bar across, a hole to look through.
        for (int i = 0; i < 6; ++i)
            g.block({kX - 0.07f, 0.02f, 0.30f + 0.15f * float(i)}, {kX - 0.02f, 1.94f, 0.445f + 0.15f * float(i)}, 0.004f, plank);
        for (float y : {0.35f, 1.60f})
            g.block({kX - 0.10f, y, 0.32f}, {kX - 0.07f, y + 0.12f, 1.18f}, 0.004f, post);
        for (float z : {0.18f, 1.20f})
            g.block({kX - 0.12f, 0, z}, {kX + 0.01f, 2.06f, z + 0.12f}, 0.006f, post);
        g.block({kX - 0.12f, 1.95f, 0.18f}, {kX + 0.01f, 2.09f, 1.32f}, 0.006f, post);
        g.block({kX - 0.15f, 1.02f, 0.10f}, {kX - 0.11f, 1.13f, 1.40f}, 0.005f, post);
        for (float z : {0.20f, 1.22f})
            g.block({kX - 0.18f, 0.98f, z}, {kX - 0.10f, 1.00f, z + 0.05f}, 0.003f, gunmetal());
        g.block({kX - 0.082f, 1.42f, 0.66f}, {kX - 0.068f, 1.50f, 0.84f}, 0.003f, gunmetal());
        // A water pipe, the lamp's cable and a meter, as in anyone's arch.
        g.bar({{-kX, 1.52f, -kZ + 0.06f}, {1.6f, 1.52f, -kZ + 0.06f}, {1.6f, 0.0f, -kZ + 0.06f}}, 0.028f, Skin{{0.13f, 0.085f, 0.06f}, Material::Plain, -1}, 14);
        for (float x = -3.6f; x < 1.5f; x += 1.3f)
            g.block({x, 1.48f, -kZ}, {x + 0.03f, 1.56f, -kZ + 0.10f}, 0.004f, gunmetal());
        g.bar({{kLamp.x, kLamp.y, kLamp.z}, {kLamp.x, arch(1.2f) - 0.01f, 1.2f}, {kLamp.x, arch(2.0f) - 0.01f, 2.0f}, {kLamp.x, kSpring + 0.08f, kZ - 0.02f}, {2.4f, kSpring + 0.08f, kZ - 0.02f},
               {2.4f, 1.50f, kZ - 0.08f}}, 0.006f, black, 6);
        g.block({2.24f, 1.18f, kZ - 0.11f}, {2.56f, 1.52f, kZ}, 0.01f, post);
        g.ellipsoid({2.40f, 1.38f, kZ - 0.11f}, {0.07f, 0.07f, 0.05f}, {0.30f, 0.31f, 0.30f}, Material::Plain, 24, 16);
        // A corner partitioned off with tin, where the money is counted.
        g.block({-kX, kFloor, 1.46f}, {-3.22f, 1.95f, 1.50f}, 0.004f, tin);
        g.block({-3.28f, kFloor, 1.44f}, {-3.20f, 2.0f, 1.52f}, 0.006f, post);
        for (float y : {1.05f, 1.45f}) {
            g.block({-kX, y, 2.18f}, {-3.30f, y + 0.025f, kZ - 0.02f}, 0.003f, post);
            for (int i = 0; i < 6; ++i)
                g.turned({-4.08f + 0.13f * float(i), y + 0.025f, 2.36f}, {{0.0f, 0}, {0.045f, 0}, {0.048f, 0.17f}, {0.030f, 0.23f}, {0.014f, 0.26f}, {0.014f, 0.30f}, {0.0f, 0.30f}},
                         cloth(l.lacquer, i % 3 ? glm::vec3(0.10f, 0.16f, 0.09f) : glm::vec3(0.22f, 0.12f, 0.05f)), 18);
        }
        for (int i = 0; i < 4; ++i) { // coats on nails
            const float x = -2.7f + 0.52f * float(i);
            const Skin wool = cloth(l.wool, i % 2 ? glm::vec3(0.30f, 0.26f, 0.20f) : glm::vec3(0.12f, 0.13f, 0.17f));
            g.bar({{x, 1.70f, kZ}, {x, 1.71f, kZ - 0.08f}}, 0.006f, gunmetal(), 6);
            // Hung by the loop, so it all falls from one point, in folds that open toward the hem.
            hang(g, {x, 0.86f, kZ - 0.085f}, 0.85f, 0.035f, 0.20f, 0.045f, float(i) * 1.7f, wool);
            for (float side : {-1.0f, 1.0f})
                hang(g, {x + side * 0.155f, 1.02f, kZ - 0.10f}, 0.60f, 0.035f, 0.058f, 0.040f, float(i) + side, wool);
        }
        // A lamp by the door, and a dark box round everything so no daylight gets in.
        lit.ellipsoid({3.75f, 2.08f, -1.7f}, {0.035f, 0.05f, 0.035f}, {2.6f, 1.7f, 0.8f}, Material::Emissive, 14, 10);
        g.bar({{3.75f, 2.13f, -1.7f}, {3.75f, arch(1.7f), -1.7f}}, 0.006f, black, 6);
        g.turned({3.75f, 2.12f, -1.7f}, {{0.13f, 0.0f}, {0.05f, 0.05f}, {0.02f, 0.07f}, {0.0f, 0.07f}}, cloth(l.lacquer, {0.10f, 0.16f, 0.12f}), 24);
        g.box({-kX - 0.4f, -0.4f, -kZ - 0.4f}, {kX + 0.4f, kCrown + 0.4f, kZ + 0.4f}, glm::vec3(0.02f), Material::Plain, false);
        m_shell = std::make_unique<redline::Mesh>(g.data());
        m_lit = std::make_unique<redline::Mesh>(lit.data());
        Geo grain;
        grain.ellipsoid(glm::vec3(0.0f), glm::vec3(0.0022f), {0.45f, 0.36f, 0.30f}, Material::Plain, 6, 4);
        m_grain = std::make_unique<redline::Mesh>(grain.data());
    }

    Rng m_rng;
    Chohan m_game;
    CupDice m_cup;
    Phase m_phase = Phase::Rest;
    float m_for = 0.0f, m_time = 0.0f, m_next = 0.0f, m_knocked = 0.0f, m_calling = 0.0f, m_hold = 0.0f, m_peer = 0.0f;
    bool m_quiet = false, m_ready = false, m_down = false;
    std::array<std::array<int, 2>, kGuests + 1> m_bets{};
    std::array<float, kGuests + 1> m_reach{};
    std::array<int, 2> m_faces{1, 1};
    Side m_won = Side::Cho;
    int m_marker = 2, m_over = 0, m_asked = 0;
    // The trains, and what they do to the room.
    float m_train = 1e6f, m_nextTrain = 30.0f, m_strength = 0.6f;
    glm::vec3 m_shake{0.0f};
    Swing m_lamp;
    std::array<Grain, 60> m_dust;
    std::unique_ptr<redline::Mesh> m_shell, m_lit, m_grain;
};
} // namespace

std::unique_ptr<Room> makeDiceDen(const Kit& kit, uint64_t seed) { return std::make_unique<DiceDen>(kit, seed); }

} // namespace deck::rooms
