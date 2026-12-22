// The room over the lender's shop: six mats, a paper window lit by his own neon,
// and oicho-kabu on a white cushion against one of his men.
#include "../Geo.h"
#include "../OichoKabu.h"
#include "../tokyo/City.h"
#include "Room.h"

#include <algorithm>

namespace deck::rooms {
using namespace finish;
using redline::Material;

namespace {
constexpr float kX = 2.75f, kZ = 2.30f, kHigh = 2.40f;
constexpr float kTop = 0.118f; // the playing cushion's cloth
constexpr glm::vec2 kPlay{0.40f, 0.31f}; // half of it
constexpr glm::vec3 kLamp{0.0f, kHigh, 0.05f};
constexpr float kSeat = 0.085f;
constexpr glm::vec3 kPack{0.31f, kTop, -0.15f};
constexpr float kCardThick = 0.0008f;
constexpr float kSlide = 0.28f; // seconds for a card to get there

class CardRoom final : public Room {
public:
    CardRoom(const Kit& kit, uint64_t seed) : Room(kit), m_rng(seed ^ 0x0893u), m_game(seed)
    {
        m_game.join("The plasterer");
        m_game.join("The widower");
        build();
    }

    Way in() const override { return {{0.95f, 0.02f, 1.75f}, 0.0f}; }
    const char* game() const override { return "Sit down to oicho-kabu"; }
    bool atMat(const glm::vec3& f) const override { return glm::length(glm::vec2(f.x, f.z - 1.0f)) < 0.85f; }
    bool mayLeave() const override
    {
        const auto p = m_game.phase();
        return p == OichoKabu::Phase::Done || p == OichoKabu::Phase::Bet || !mine();
    }
    Table::Seat seat() const override { return {{0.0f, 0.76f, 0.60f}, {0.0f, kTop + 0.03f, -0.07f}, 54.0f}; }

    void solid(redline::MeshBuilder& b) const override
    {
        auto box = [&](const glm::vec3& lo, const glm::vec3& hi) { b.box(lo, hi, glm::vec3(1.0f), Material::Plain, false); };
        box({-kX - 1, -1, -kZ - 1}, {kX + 1, 0, kZ + 1});
        box({-kX - 1, 0, kZ}, {kX + 1, 3, kZ + 1});
        box({-kX - 1, 0, -kZ - 1}, {kX + 1, 3, -kZ});
        box({kX, 0, -kZ - 1}, {kX + 1, 3, kZ + 1});
        box({-kX - 1, 0, -kZ - 1}, {-kX, 3, kZ + 1});
        box({-1.15f, 0, -1.15f}, {1.15f, 2, 0.55f});
        box({1.75f, 0, -kZ}, {kX, 2, -0.85f});  // his desk and safe
        box({-kX, 0, -kZ}, {-1.95f, 2, -1.75f}); // the chest
    }

    void step(float dt, Night& night, Purse& purse, bool playing) override
    {
        using P = OichoKabu::Phase;
        m_time += dt;
        m_for += dt;
        for (float& r : m_reach)
            r = std::max(0.0f, r - dt / 0.9f);
        m_house = std::max(0.0f, m_house - dt / 0.7f);
        m_game.setLimit(night.hour < 24.0f ? 150000 : 400000);
        switch (m_game.phase()) {
        case P::Done:
            if (m_for > (m_paid ? 5.5f : 1.0f)) {
                m_game.deal();
                m_dealt = {};
                m_paid = m_ready = false;
                m_spoke = 0;
                night.sound("cards/shuffle", kPack, 0.7f);
                m_for = 0.0f;
            }
            break;
        case P::Bet:
            // The other two bet in their own time.
            if (m_spoke < 2 && m_for > 1.6f + 1.4f * float(m_spoke)) {
                const size_t who = ++m_spoke;
                if (m_rng.unit() < 0.88f) {
                    const int field = fancy(), amount = who == 1 ? 500 * (1 + int(m_rng.below(6))) : 1000 * (1 + int(m_rng.below(3)));
                    if (m_game.put(who, field, amount)) {
                        m_reach[who] = 1.0f;
                        m_at[who] = stake(who, field);
                        night.sound("den/clack", m_at[who], 0.35f);
                    }
                }
            }
            if (m_spoke == 2 && ((playing ? m_ready || m_for > 40.0f : m_for > 7.0f))) {
                m_ready = false;
                if (m_game.dealSecond()) {
                    m_for = 0.0f;
                    m_house = 1.0f;
                    night.sound("cards/deal", kPack, 0.8f);
                } else if (m_for > 40.0f)
                    m_for = 3.5f; // nobody's in: he waits
            }
            break;
        case P::Draw: {
            const int f = m_game.active();
            const size_t who = m_game.chooser(f);
            const auto may = m_game.choice();
            const auto& hand = m_game.fields()[size_t(f)];
            if (who != 0 || !playing) {
                if (m_for > 1.1f)
                    decide(OichoKabu::advises(hand), night);
            } else if (may != OichoKabu::Choice::May && m_for > 1.9f)
                decide(may == OichoKabu::Choice::MustDraw, night); // the rule settles it
            break;
        }
        case P::Dealer:
            if (m_for > 1.4f) {
                m_for = 0.0f;
                m_house = 1.0f;
                night.sound(m_game.dealerShown() ? "cards/deal" : "cards/flip", kPack, 0.9f);
                m_ended = m_game.dealerStep();
            } else if (m_ended && m_for > 1.1f)
                pay(night, purse, playing);
            break;
        }
        // Whatever has just been dealt starts on its way from the pack.
        float wait = 0.0f;
        for (int h = 0; h <= OichoKabu::kFields; ++h)
            for (size_t c = 0; c < hand(h).cards.size() && c < 3; ++c)
                if (m_dealt[size_t(h)][c] == 0.0f) {
                    m_dealt[size_t(h)][c] = m_time + wait + 0.001f;
                    wait += 0.16f;
                }
    }

    void play(const Hands& h, Night& night, Purse& purse) override
    {
        using P = OichoKabu::Phase;
        const bool drawing = m_game.phase() == P::Draw && m_game.chooser(m_game.active()) == 0;
        chooseMarker(h, m_marker, !drawing);
        // Which card you're pointing at.
        m_over = -1;
        if (h.ray.y < -0.01f) {
            const glm::vec3 p = h.eye + h.ray * ((kTop - h.eye.y) / h.ray.y);
            for (int f = 0; f < OichoKabu::kFields; ++f)
                if (std::abs(p.x - field(f).x) < 0.075f && p.z > -0.07f && p.z < 0.30f)
                    m_over = f;
        }
        if (m_game.phase() == P::Bet) {
            if (h.click && m_over >= 0) {
                const int put = kMarker[m_marker];
                if (mine() + put > purse.yen(night))
                    night.say("You haven't got that much.");
                else if (!m_game.put(0, m_over, put))
                    night.say("\"That's the limit. I can't cover more.\"");
                else {
                    m_ready = false;
                    m_reach[0] = 1.0f;
                    night.sound("den/clack", stake(0, m_over), 0.5f);
                }
            }
            if (h.rightClick && m_over >= 0 && m_game.takeBack(0, m_over)) {
                m_ready = false;
                night.sound("chips/slide", stake(0, m_over), 0.5f);
            }
            if (h.act)
                m_ready = true;
        } else if (drawing && m_for > 0.35f && (h.key[0] || h.key[1])) {
            const bool draw = h.key[0];
            const auto may = m_game.choice();
            if (may == (draw ? OichoKabu::Choice::MustStand : OichoKabu::Choice::MustDraw))
                night.say(draw ? "\"Seven or better doesn't draw.\"" : "\"Three or less must draw.\"");
            else
                decide(draw, night);
        }
    }

    void show(float seconds, Night& night, Purse& purse) override
    {
        for (float t = 0; t < seconds; t += 1.0f / 60) {
            step(1.0f / 60, night, purse, true);
            if (m_game.phase() == OichoKabu::Phase::Bet && m_for > 5.0f && !mine()) {
                m_game.put(0, 1, 3000);
                m_ready = true;
            }
            if (m_game.phase() == OichoKabu::Phase::Draw && m_for > 2.5f && m_game.chooser(m_game.active()) == 0)
                decide(OichoKabu::advises(m_game.fields()[size_t(m_game.active())]), night);
        }
        night.cues.clear();
    }

    void draw(const Stage& s, const People& people, const glm::vec3& eye, float t) const override
    {
        furniture(s, t);
        cards(s);
        for (size_t who = 0; who < 3; ++who)
            for (int f = 0; f < OichoKabu::kFields; ++f)
                if (const int bet = m_game.seats()[who].bet[size_t(f)]) {
                    const int came = m_paid ? OichoKabu::outcome(m_game.fields()[size_t(f)], m_game.dealer(), m_game.rules()) : 0;
                    const float k = m_paid ? glm::smoothstep(0.8f, 1.7f, m_for) : 0.0f;
                    if (came < 0 && k > 0.98f)
                        continue;
                    const glm::vec3 at = stake(who, f);
                    markers(s, m_kit, came < 0 ? glm::mix(at, glm::vec3(-0.24f, kTop, -0.24f), k) : at, kPi * 0.5f, came > 0 && k > 0.5f ? bet * (1 + came) : bet);
                }
        company(s, people, eye, t);
    }

    void hud(Hud& h, const Night& night, const Purse& purse) const override
    {
        using P = OichoKabu::Phase;
        using Face = Hud::Face;
        constexpr auto kMid = redline::TextAlign::Center;
        const float mid = h.width() * 0.5f;
        const P phase = m_game.phase();
        const int active = m_game.active();
        const bool yours = phase == P::Draw && m_game.chooser(active) == 0;
        std::string line, small;
        if (phase == P::Bet) {
            line = "Back a card";
            small = "Only the last figure of the total counts. Nine is best.";
        } else if (phase == P::Draw) {
            const auto& hand = m_game.fields()[size_t(active)];
            line = yours ? std::string("Yours makes ") + std::to_string(hand.total()) + ", " + OichoKabu::nameOf(hand.total()).reading : m_game.seats()[m_game.chooser(active)].name + " looks at his card";
            if (yours)
                small = hand.yaku(false) == OichoKabu::Yaku::Shippin ? "Four and one: shippin. It wins as it lies." : m_game.choice() == OichoKabu::Choice::MustDraw ? "Three or less must draw." : m_game.choice() == OichoKabu::Choice::MustStand ? "Seven or better stands." : "Another card, or stand?";
        } else if (phase == P::Dealer || m_paid) {
            const auto& d = m_game.dealer();
            const auto y = d.yaku(true);
            line = !m_game.dealerShown() ? "His turn" : y != OichoKabu::Yaku::None ? std::string("He has ") + OichoKabu::nameOf(y).reading : std::string("He has ") + std::to_string(d.total()) + ", " + OichoKabu::nameOf(d.total()).reading;
            if (y == OichoKabu::Yaku::Storm || y == OichoKabu::Yaku::GreatStorm)
                small = y == OichoKabu::Yaku::Storm ? "Three of a kind: he collects three times over." : "Three threes: he collects five times over.";
        }
        h.text(line, {mid, 92.0f}, 44.0f, Hud::kCream, kMid, Face::Deco);
        h.text(small, {mid, 128.0f}, 26.0f, Hud::kCream, kMid);
        if (const int net = m_game.seats()[0].net; m_paid && net)
            h.text(net > 0 ? "You win " + yenText(net) : "You lose " + yenText(-net), {mid, 178.0f}, 36.0f, net > 0 ? Hud::kGreen : Hud::kRed, kMid, Face::Deco);
        // Under each card: what it comes to, as far as you may know, and what's on it.
        for (int f = 0; f < OichoKabu::kFields; ++f) {
            const float x = mid + (float(f) - 1.5f) * 190.0f;
            const bool lit = (phase == P::Bet && m_over == f) || active == f;
            h.panel({x - 86.0f, 912.0f}, {172.0f, 84.0f});
            const auto& hand = m_game.fields()[size_t(f)];
            const bool shown = !hand.cards.empty() && (hand.cards.size() < 2 || m_game.sees(0, f));
            h.text(shown ? std::to_string(hand.total()) : "?", {x, 950.0f}, 34.0f, lit ? Hud::kGold : Hud::kCream, kMid, Face::Deco);
            const int bet = m_game.seats()[0].bet[size_t(f)];
            h.text(bet ? yenText(bet) : "", {x, 982.0f}, 21.0f, Hud::kGold, kMid);
        }
        h.text(yenText(purse.yen(night)), {60.0f, 200.0f}, 24.0f, Hud::kCream);
        markerHud(h, m_marker, purse.yen(night) - mine());
        if (phase == P::Bet)
            h.keys({{"Left click", "Bet on a card"}, {"Right click", "Take it back"}, {"Wheel", "Marker"}, {"Space", m_ready ? "Waiting for the others" : "Deal"}, {"E", "Get up"}});
        else if (yours && m_game.choice() == OichoKabu::Choice::May)
            h.keys({{"1", "Another card"}, {"2", "Stand"}});
        else if (mayLeave())
            h.keys({{"E", "Get up"}});
    }

private:
    static glm::vec3 field(int f) { return {(float(f) - 1.5f) * 0.155f, kTop, 0.0f}; }
    static glm::vec3 stake(size_t who, int f) { return field(f) + glm::vec3(0.0f, 0.0f, who == 0 ? 0.205f : who == 1 ? 0.125f : 0.165f); }
    const OichoKabu::Hand& hand(int h) const { return h < OichoKabu::kFields ? m_game.fields()[size_t(h)] : m_game.dealer(); }
    int mine() const
    {
        int sum = 0;
        for (int b : m_game.seats()[0].bet)
            sum += b;
        return sum;
    }
    int fancy() // a regular backs the best card showing, more often than not
    {
        static constexpr int worth[] = {0, 5, 2, 1, 4, 3, 2, 6, 8, 9, 1};
        int best = int(m_rng.below(4));
        if (m_rng.unit() < 0.7f)
            for (int f = 0; f < OichoKabu::kFields; ++f)
                if (worth[m_game.fields()[size_t(f)].cards[0].number] > worth[m_game.fields()[size_t(best)].cards[0].number])
                    best = f;
        return best;
    }
    void decide(bool draw, Night& night)
    {
        const int f = m_game.active();
        if (!m_game.choose(draw))
            return;
        m_for = 0.0f;
        m_ended = false;
        if (draw) {
            m_house = 1.0f;
            night.sound("cards/deal", field(f), 0.8f);
        }
    }
    void pay(Night& night, Purse& purse, bool playing)
    {
        m_game.settle();
        m_paid = true;
        m_ended = false;
        m_for = 0.0f;
        const int net = m_game.seats()[0].net, left = purse.yen(night) + net;
        if (left < 0) { // more than you had: he writes it down
            const int owed = (-left + Purse::kRate - 1) / Purse::kRate;
            purse.set(night, 0);
            night.debt += owed;
            night.say("You can't cover it. He adds " + dollars(owed) + " to what you owe.", 7.0f);
        } else {
            purse.set(night, left);
            if (playing && m_game.dealer().yakuza())
                night.say("Eight, nine, three: ya, ku, za. Worth nothing. Nobody in the room laughs.", 5.0f);
        }
        (net > 0 ? night.won : night.lost) += std::abs(net) / Purse::kRate;
        night.sound("den/bills", {-0.24f, kTop, -0.3f}, 0.8f);
    }

    // Where the c-th card of a hand lies: side by side, the third across below them.
    static glm::vec3 lies(int h, size_t c)
    {
        const glm::vec3 at = h < OichoKabu::kFields ? field(h) + glm::vec3(0, 0, 0.005f) : glm::vec3(0.0f, kTop, -0.19f);
        return at + (h < OichoKabu::kFields ? glm::vec3(c == 1 ? 0.018f : c == 0 ? -0.018f : 0.0f, 0, c == 2 ? 0.054f : 0.0f) : glm::vec3((float(c) - 0.5f) * 0.038f, 0, 0));
    }
    void cards(const Stage& s) const
    {
        size_t out = 0;
        for (int h = 0; h <= OichoKabu::kFields; ++h) {
            const auto& cards = hand(h).cards;
            for (size_t c = 0; c < cards.size() && c < 3; ++c) {
                ++out;
                const float k = std::clamp((m_time - m_dealt[size_t(h)][c]) / kSlide, 0.0f, 1.0f), e = 1.0f - (1.0f - k) * (1.0f - k);
                if (k <= 0.0f)
                    continue;
                glm::vec3 to = lies(h, c);
                if (cards.size() == 1 && h < OichoKabu::kFields)
                    to.x = field(h).x; // alone it lies in the middle
                const bool house = h == OichoKabu::kFields;
                const bool up = house ? m_game.dealerShown() : c == 0 || m_game.sees(0, h);
                glm::vec3 p = glm::mix(kPack + glm::vec3(0, 0.02f, 0), to, e);
                p.y += kCardThick * (0.6f + float(c)) + 0.03f * std::sin(k * kPi);
                const float across = !house && c == 2 ? kPi * 0.5f * e : 0.0f, crooked = 0.05f * std::sin(float(h * 5 + int(c) * 3) + 1.0f);
                glm::mat3 r = yawed(across + crooked);
                if (!up)
                    r = r * glm::mat3(glm::rotate(glm::mat4(1.0f), kPi, glm::vec3(0, 0, 1)));
                const Kabufuda& card = cards[c];
                std::string name = "kabu_" + std::to_string(int(card.number));
                if (card.copy == 0 && (card.number == 1 || card.number == 4))
                    name += card.number == 1 ? "_red" : "_gold";
                s.put(mesh(name), p, r);
            }
        }
        // The pack goes down as it's dealt: sink it into the cushion rather than model every height.
        s.put(mesh("kabu_deck"), kPack - glm::vec3(0, 0.0326f * float(out) / 40.0f, 0), yawed(0.07f));
    }

    void furniture(const Stage& s, float t) const
    {
        s.put(m_shell.get(), glm::vec3(0.0f));
        s.put(m_lit.get(), glm::vec3(0.0f));
        // His sign on the wall outside, red through the paper, with a bad transformer.
        const float buzz = std::fmod(t, 7.3f) < 0.24f ? 0.45f + 0.55f * float(int(t * 31.0f) % 2) : 1.0f;
        s.strip({-kX + 0.35f, 1.2f, -0.8f}, {-kX + 0.35f, 1.2f, 1.0f}, glm::vec3(1.0f, 0.16f, 0.07f) * 0.75f * buzz, 3.2f);
        putKit(s, m_kit, "den_lamp", kLamp, glm::mat3(1.0f));
        s.lamp(kLamp - glm::vec3(0, 1.03f, 0), glm::vec3(1.0f, 0.80f, 0.56f) * 4.2f, 5.5f);
        for (const glm::vec3& c : {glm::vec3(0, 0, -0.78f), glm::vec3(-0.86f, 0, -0.02f), glm::vec3(0.86f, 0, -0.02f), glm::vec3(0, 0, 0.95f), glm::vec3(1.60f, 0, -1.55f)})
            putKit(s, m_kit, "den_cushion", c, yawed(std::abs(c.x) > 0.5f ? kPi * 0.5f : 0.03f));
        putKit(s, m_kit, "kabu_box", {0.62f, 0.0f, -0.62f}, yawed(0.5f));
        putKit(s, m_kit, "tb_ashtray", {-0.56f, 0.0f, 0.44f});
        putKit(s, m_kit, "tb_matches", {-0.45f, 0.0f, 0.50f}, yawed(0.9f));
        putKit(s, m_kit, "tb_phone", {2.40f, 0.36f, -1.15f}, yawed(-kPi * 0.5f));
        putKit(s, m_kit, "tb_ashtray", {2.18f, 0.36f, -1.75f});
        putKit(s, m_kit, "den_brazier", {-1.75f, 0.0f, -1.30f});
        s.lamp({-1.75f, 0.55f, -1.30f}, glm::vec3(1.0f, 0.28f, 0.07f) * (0.8f + 0.15f * std::sin(t * 2.1f)), 2.0f);
    }

    void company(const Stage& s, const People& people, const glm::vec3& eye, float t) const
    {
        auto down = [](Dress d, const glm::vec3& at, float yaw, uint32_t seed, bool cross) {
            Kneeler k;
            k.person.dress = d;
            k.person.at = at + glm::vec3(0, kSeat, 0);
            k.person.yaw = yaw;
            k.person.seed = seed;
            k.cross = cross;
            return k;
        };
        Kneeler man = down(Dress::MatSuit, {0, 0, -0.80f}, 0.0f, 31, false);
        man.lean = 0.20f;
        man.nod = 0.25f;
        man.reach[0] = 0.85f; // one hand stays by the pack
        man.hand[0] = kPack + glm::vec3(0.02f, 0.06f, -0.03f);
        man.reach[1] = std::sin(m_house * kPi);
        man.hand[1] = {0.05f, kTop + 0.05f, -0.10f};
        drawKneeling(people, s, man, eye, t);
        const Dress who[] = {Dress::MatWork, Dress::MatOld};
        for (int i = 0; i < 2; ++i) {
            const float side = i ? 1.0f : -1.0f;
            Kneeler g = down(who[i], {side * 0.90f, 0, -0.02f}, -side * kPi * 0.5f, uint32_t(61 + i * 12), i == 0);
            g.lean = 0.20f + 0.03f * std::sin(t * 0.5f + float(i));
            const int hand = i ? 0 : 1;
            g.reach[hand] = std::sin(m_reach[size_t(i) + 1] * kPi);
            g.hand[hand] = m_at[size_t(i) + 1] + glm::vec3(0, 0.05f, 0);
            g.nod = 0.28f;
            g.turn = 0.12f * std::sin(t * 0.4f + float(i) * 2.0f);
            drawKneeling(people, s, g, eye, t);
        }
        // The lender at his books, who looks up when there's money on the cushion.
        Kneeler boss = down(Dress::MatOld, {1.62f, 0, -1.55f}, kPi * 0.5f, 90, false);
        boss.lean = 0.15f;
        boss.reach[1] = boss.reach[0] = 0.9f;
        boss.hand[0] = {2.02f, 0.40f, -1.68f};
        boss.hand[1] = {2.05f, 0.40f, -1.44f + 0.03f * std::sin(t * 3.0f)};
        const bool looks = m_paid && std::abs(m_game.seats()[0].net) > 3000;
        boss.turn = looks ? -0.95f : 0.0f;
        boss.nod = looks ? 0.0f : 0.35f;
        drawKneeling(people, s, boss, eye, t);
        Person door;
        door.dress = Dress::MatGrey;
        door.at = {2.15f, 0, 1.75f};
        door.yaw = kPi * 1.25f;
        door.seed = 14;
        people.draw(s, door, eye, t);
    }

    void build()
    {
        const tokyo::Finishes& f = tokyo::finishes();
        const Look& l = look();
        const Skin wall = cloth(f.mortar, {0.60f, 0.57f, 0.47f}), post = cloth(f.boards, {0.50f, 0.42f, 0.36f}), pale = cloth(f.boards, {1.7f, 1.6f, 1.4f}), chest = cloth(f.boards, {0.85f, 0.62f, 0.45f}),
                   ceiling = cloth(f.boards, {1.25f, 1.12f, 0.95f}), black = cloth(l.lacquer, {0.015f, 0.014f, 0.014f}), indigo = cloth(l.wool, {0.10f, 0.13f, 0.26f}),
                   cotton = cloth(l.wool, {1.6f, 1.55f, 1.42f}), iron{{0.035f, 0.055f, 0.045f}, Material::Plain, -1}, paper{{0.72f, 0.68f, 0.58f}, Material::Plain, -1};
        Geo g, lit;
        g.face({-kX, -0.02f, kZ}, {kX, -0.02f, kZ}, {kX, -0.02f, -kZ}, {-kX, -0.02f, -kZ}, post);
        mats(g, {-kX, -kZ}, {kX, kZ}, 0.0f);
        g.face({-kX, 0, -kZ}, {kX, 0, -kZ}, {kX, kHigh, -kZ}, {-kX, kHigh, -kZ}, wall);
        g.face({kX, 0, kZ}, {-kX, 0, kZ}, {-kX, kHigh, kZ}, {kX, kHigh, kZ}, wall);
        g.face({-kX, 0, kZ}, {-kX, 0, -kZ}, {-kX, kHigh, -kZ}, {-kX, kHigh, kZ}, wall);
        g.face({kX, 0, -kZ}, {kX, 0, kZ}, {kX, kHigh, kZ}, {kX, kHigh, -kZ}, wall);
        // Boards laid over thin battens.
        g.face({-kX, kHigh, -kZ}, {kX, kHigh, -kZ}, {kX, kHigh, kZ}, {-kX, kHigh, kZ}, ceiling);
        for (float z = -kZ + 0.46f; z < kZ; z += 0.46f)
            g.block({-kX, kHigh - 0.028f, z - 0.014f}, {kX, kHigh + 0.01f, z + 0.014f}, 0.003f, post);
        // Posts, and the rail that runs round over the doors.
        for (float x : {-kX, 0.0f, kX - 0.09f})
            for (float z : {-kZ, kZ - 0.09f})
                g.block({x, 0, z}, {x + 0.09f, kHigh, z + 0.09f}, 0.005f, post);
        for (float z : {-kZ, kZ - 0.05f}) {
            g.block({-kX, 1.80f, z}, {kX, 1.90f, z + 0.05f}, 0.004f, post);
            g.block({-kX, 0.0f, z}, {kX, 0.05f, z + 0.03f}, 0.003f, post);
        }
        for (float x : {-kX, kX - 0.05f})
            g.block({x, 1.80f, -kZ}, {x + 0.05f, 1.90f, kZ}, 0.004f, post);
        // The way in: a pair of papered doors, each with its dark finger-pull.
        for (int i = 0; i < 2; ++i) {
            const float x = 0.12f + 0.86f * float(i), z = kZ - 0.035f - 0.030f * float(i);
            g.block({x, 0.02f, z - 0.026f}, {x + 0.88f, 1.80f, z}, 0.002f, paper);
            for (float e : {x, x + 0.855f})
                g.block({e, 0.02f, z - 0.031f}, {e + 0.025f, 1.80f, z + 0.002f}, 0.002f, black);
            for (float y : {0.02f, 1.775f})
                g.block({x, y, z - 0.031f}, {x + 0.88f, y + 0.025f, z + 0.002f}, 0.002f, black);
            const size_t first = g.vertexCount();
            g.turned(glm::vec3(0.0f), {{0.0f, 0.001f}, {0.024f, 0.001f}, {0.030f, 0.005f}, {0.033f, 0.004f}, {0.034f, 0.0f}}, oldBrass(), 28);
            g.transformFrom(first, glm::mat3(glm::rotate(glm::mat4(1.0f), -kPi * 0.5f, glm::vec3(1, 0, 0))), {x + (i ? 0.09f : 0.79f), 0.92f, z - 0.027f});
        }
        // The window: white paper on a lattice, his red sign close behind it.
        const float wx = -kX + 0.03f;
        lit.face({wx, 0.55f, 1.20f}, {wx, 0.55f, -1.00f}, {wx, 1.80f, -1.00f}, {wx, 1.80f, 1.20f}, glow({0.24f, 0.045f, 0.022f}));
        for (int i = 0; i <= 12; ++i) {
            const float z = -1.00f + 2.20f * float(i) / 12.0f, w = i % 6 ? 0.007f : 0.020f;
            g.block({wx, 0.52f, z - w}, {wx + 0.022f, 1.82f, z + w}, 0.002f, pale);
        }
        for (int i = 0; i <= 5; ++i) {
            const float y = 0.55f + 0.25f * float(i), w = i % 5 ? 0.007f : 0.020f;
            g.block({wx, y - w, -1.0f}, {wx + 0.021f, y + w, 1.2f}, 0.002f, pale);
        }
        g.block({-kX, 0.44f, -1.05f}, {-kX + 0.12f, 0.53f, 1.25f}, 0.005f, post);
        // The playing cushion: wadded indigo with a white cloth pinned over.
        g.cushion({0, 0.055f, 0}, {kPlay.x + 0.03f, 0.055f, kPlay.y + 0.03f}, indigo, 6.0f);
        g.block({-kPlay.x, 0.06f, -kPlay.y}, {kPlay.x, kTop, kPlay.y}, 0.014f, cotton);
        for (float x : {-1.0f, 1.0f})
            for (float z : {-1.0f, 1.0f})
                g.ellipsoid({x * (kPlay.x - 0.02f), kTop, z * (kPlay.y - 0.02f)}, {0.006f, 0.003f, 0.006f}, {0.86f, 0.70f, 0.40f}, Material::Metal, 12, 8);
        // His desk: low, on two boards, with the ledger open and a brush by it.
        g.block({1.95f, 0.32f, -2.12f}, {2.60f, 0.36f, -0.98f}, 0.006f, post);
        for (float z : {-2.06f, -1.08f})
            g.block({1.99f, 0, z}, {2.56f, 0.32f, z + 0.035f}, 0.004f, post);
        for (float s : {-1.0f, 1.0f})
            g.block({2.02f, 0.36f, std::min(-1.55f, -1.55f + s * 0.16f)}, {2.24f, 0.374f, std::max(-1.55f, -1.55f + s * 0.16f)}, 0.003f, paper);
        for (int i = 0; i < 9; ++i)
            g.block({2.04f, 0.3742f, -1.40f - 0.034f * float(i) - 0.0015f}, {2.04f + 0.10f + 0.07f * std::abs(std::sin(float(i) * 2.3f)), 0.3746f, -1.40f - 0.034f * float(i) + 0.0015f}, 0.0001f, Skin{{0.05f, 0.05f, 0.07f}, Material::Plain, -1});
        // An abacus: thirteen rods, five beads to a rod.
        g.block({2.30f, 0.36f, -1.76f}, {2.42f, 0.375f, -1.40f}, 0.002f, black);
        for (int r = 0; r < 13; ++r)
            for (int b = 0; b < 5; ++b)
                g.ellipsoid({2.312f + 0.017f * float(b) + (b ? 0.022f : 0.004f * float(r % 3)), 0.381f, -1.745f + 0.0275f * float(r)}, {0.0075f, 0.0085f, 0.0115f}, {0.30f, 0.15f, 0.07f}, Material::Plain, 10, 6);
        // The safe behind him.
        g.block({2.02f, 0.0f, -kZ + 0.02f - 0.0f}, {2.62f, 0.02f, -kZ + 0.16f}, 0.002f, post);
        const size_t safe = g.vertexCount();
        g.block({-0.30f, 0.05f, -0.26f}, {0.30f, 0.80f, 0.26f}, 0.018f, iron);
        g.block({-0.25f, 0.10f, 0.255f}, {0.25f, 0.75f, 0.285f}, 0.008f, iron);
        g.bar({{-0.13f, 0.44f, 0.31f}, {0.03f, 0.44f, 0.31f}}, 0.012f, brass(), 12);
        for (int k = 0; k < 2; ++k)
            g.ellipsoid({-0.13f + 0.16f * float(k), 0.44f, 0.31f}, glm::vec3(0.018f), {0.88f, 0.68f, 0.36f}, Material::Metal, 14, 10);
        g.ellipsoid({0.14f, 0.50f, 0.292f}, {0.042f, 0.042f, 0.016f}, {0.80f, 0.80f, 0.78f}, Material::Metal, 24, 12);
        for (float x : {-0.23f, 0.23f})
            for (float z : {-0.18f, 0.18f})
                g.ellipsoid({x, 0.025f, z}, glm::vec3(0.026f), {0.2f, 0.2f, 0.2f}, Material::Metal, 12, 8);
        g.transformFrom(safe, yawed(-kPi * 0.5f), {kX - 0.30f, 0.0f, -0.55f});
        // A chest of drawers with iron pulls, and the household shelf over it.
        g.block({-kX + 0.02f, 0, -kZ + 0.02f}, {-1.95f, 0.92f, -1.86f}, 0.006f, chest);
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 2; ++c) {
                const float x = -kX + 0.05f + 0.375f * float(c), y = 0.05f + 0.215f * float(r);
                g.block({x, y, -1.862f}, {x + 0.36f, y + 0.20f, -1.848f}, 0.004f, chest);
                g.bar({{x + 0.13f, y + 0.125f, -1.848f}, {x + 0.135f, y + 0.085f, -1.825f}, {x + 0.225f, y + 0.085f, -1.825f}, {x + 0.23f, y + 0.125f, -1.848f}}, 0.004f, gunmetal(), 8);
            }
        g.block({-0.75f, 1.98f, -kZ}, {0.75f, 2.00f, -kZ + 0.24f}, 0.003f, pale);
        g.block({-0.20f, 2.00f, -kZ + 0.03f}, {0.20f, 2.26f, -kZ + 0.18f}, 0.003f, pale);
        g.block({-0.26f, 2.26f, -kZ + 0.01f}, {0.26f, 2.28f, -kZ + 0.22f}, 0.003f, pale);
        for (float x : {-0.42f, 0.42f}) {
            g.turned({x, 2.00f, -kZ + 0.12f}, {{0.0f, 0}, {0.024f, 0}, {0.030f, 0.05f}, {0.014f, 0.09f}, {0.016f, 0.10f}, {0.0f, 0.10f}}, cloth(l.lacquer, {0.85f, 0.85f, 0.82f}), 18);
            for (int k = 0; k < 7; ++k)
                g.ellipsoid({x + 0.03f * std::sin(float(k) * 2.4f), 2.14f + 0.016f * float(k), -kZ + 0.12f + 0.03f * std::cos(float(k) * 2.4f)}, {0.022f, 0.012f, 0.015f}, {0.05f, 0.16f, 0.05f}, Material::Plain, 8, 6);
        }
        g.box({-kX - 0.3f, -0.3f, -kZ - 0.3f}, {kX + 0.3f, kHigh + 0.3f, kZ + 0.3f}, glm::vec3(0.02f), Material::Plain, false); // keeps the daylight out
        m_shell = std::make_unique<redline::Mesh>(g.data());
        m_lit = std::make_unique<redline::Mesh>(lit.data());
    }

    Rng m_rng;
    OichoKabu m_game;
    float m_for = 0.0f, m_time = 0.0f, m_house = 0.0f;
    bool m_ready = false, m_paid = false, m_ended = false;
    size_t m_spoke = 0;
    int m_marker = 2, m_over = -1;
    std::array<float, 3> m_reach{};
    std::array<glm::vec3, 3> m_at{};
    std::array<std::array<float, 3>, OichoKabu::kFields + 1> m_dealt{}; // when each card left the pack; 0: not yet
    std::unique_ptr<redline::Mesh> m_shell, m_lit;
};
} // namespace

std::unique_ptr<Room> makeCardRoom(const Kit& kit, uint64_t seed) { return std::make_unique<CardRoom>(kit, seed); }

} // namespace deck::rooms
