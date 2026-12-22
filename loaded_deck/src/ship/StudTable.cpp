// The Captain's table: five-card stud for whoever's sitting, dealt by the man himself. What the
// rivals have shows in their faces and in what their hands do with their chips, if you look.
#include "Rivals.h"

#include "../Stud.h"

#include <algorithm>

namespace deck {
using namespace layout;
using redline::Rgba;
using redline::TextAlign;
using redline::anim::Grip;

namespace {
constexpr float kFelt = cabin::kFelt + 0.001f;
constexpr int kSeats = 1 + kRivals;
constexpr int kBuyIn = 1000, kAnte = 25, kMinBet = 50, kPrize = 2500;
constexpr float kSeatR = 1.17f, kChair = 0.48f;
constexpr float kBetween = 0.16f, kFlight = 0.34f; // from one card to the next; and how long each slides
// Round the table from you, to your left as the deal goes; the Captain sits between Miss Asagiri and Walt.
constexpr float kAngle[kSeats] = {0.0f, -74.0f, -116.4f, -158.8f, -243.6f, -286.0f};
constexpr float kCaptain = -201.2f;

int cardIndex(Card c) { return c.suit * 13 + c.rank - 1; }
std::string rankName(int rank)
{
    return rank == 1 ? "A" : rank == 11 ? "J" : rank == 12 ? "Q" : rank == 13 ? "K" : std::to_string(rank);
}

// A place at the table: at(r, x) is r out from the middle and x to the sitter's right.
struct Place {
    float a;
    glm::vec3 out, right;
    explicit Place(float degrees) : a(radians(degrees)), out(std::sin(a), 0, std::cos(a)), right(std::cos(a), 0, -std::sin(a)) {}
    glm::vec3 at(float r, float x, float y = kFelt) const { return out * r + right * x + glm::vec3(0, y, 0); }
};

// A little card on the screen, `w` wide. Suits as the printed ones: spades, hearts, diamonds, clubs.
void showCard(Hud& h, glm::vec2 at, float w, Card c, bool back = false)
{
    const float tall = w * 1.4f;
    h.rect(at - 1.0f, glm::vec2(w, tall) + 2.0f, {0, 0, 0, 0.6f});
    h.rect(at, {w, tall}, back ? Rgba{0.36f, 0.06f, 0.08f, 1.0f} : Rgba{0.94f, 0.91f, 0.83f, 1.0f});
    if (back)
        return;
    const Rgba ink = c.suit == 1 || c.suit == 2 ? Rgba{0.68f, 0.06f, 0.09f, 1.0f} : Rgba{0.06f, 0.06f, 0.08f, 1.0f};
    h.ink(rankName(c.rank), at + glm::vec2(w * 0.5f, tall * 0.47f), w * 0.72f, ink, TextAlign::Center);
    const glm::vec2 m = at + glm::vec2(w * 0.5f, tall * 0.74f);
    const float r = w * 0.115f;
    auto P = [&](float x, float y) { return m + glm::vec2(x, y) * r; };
    if (c.suit == 2) {
        h.triangle(P(-1.5f, 0), P(0, -2), P(1.5f, 0), ink);
        h.triangle(P(-1.5f, 0), P(1.5f, 0), P(0, 2), ink);
    } else if (c.suit == 1) {
        h.disc(P(-0.92f, -0.7f), r, ink);
        h.disc(P(0.92f, -0.7f), r, ink);
        h.triangle(P(-1.8f, -0.2f), P(1.8f, -0.2f), P(0, 2), ink);
    } else {
        if (c.suit == 0) {
            h.disc(P(-0.92f, 0.45f), r, ink);
            h.disc(P(0.92f, 0.45f), r, ink);
            h.triangle(P(-1.8f, 0), P(0, -2.1f), P(1.8f, 0), ink);
        } else {
            h.disc(P(-1, 0.35f), r, ink);
            h.disc(P(1, 0.35f), r, ink);
            h.disc(P(0, -1.05f), r, ink);
        }
        h.triangle(P(-0.8f, 2.1f), P(0, 0), P(0.8f, 2.1f), ink);
    }
}

class StudTable : public Table {
public:
    StudTable(const hall::Spot& s, const Kit& k, const Props& p, Rivals& rivals, uint64_t seed) : Table(s, k, p), m_rivals(rivals), m_stud(seed ^ 0x57dull, kAnte, kMinBet), m_rng(seed ^ 0xca9ull)
    {
        for (auto& d : m_dealt)
            d.fill(-1.0f);
        m_folded.fill(-1.0f);
        m_bet.fill(-9.0f);
        m_stud.sit("You", 0, {});
        const auto& all = captainsRegulars();
        for (size_t i = 0; i < kGamblers; ++i) {
            m_stud.sit(persona(Rival(i)).name, 0, all[i].style);
            m_who[i + 1].who = Who(i);
            seatThem(m_who[i + 1], Place(kAngle[i + 1]), 301u + uint32_t(i) * 13u);
        }
        m_who[0].who = Who::Captain;
        seatThem(m_who[0], Place(kCaptain), 977u);
    }

    const char* name() const override { return "at the Captain's table"; }
    Seat seat() const override
    {
        const glm::vec3 eye{0.0f, 1.36f, 1.50f}, look{0.0f, 0.86f, -0.30f};
        if (m_lean <= 0.0f)
            return {eye, look, 60.0f};
        const Place p(kAngle[m_study]);
        const glm::vec3 head = toTable(m_who[m_study].head), near = head - p.out * 0.95f + glm::vec3(0, 0.06f, 0);
        const float k = glm::smoothstep(0.0f, 1.0f, m_lean);
        return {glm::mix(eye, near, k * 0.80f), glm::mix(look, head - glm::vec3(0, 0.07f, 0) - p.out * 0.08f, k), glm::mix(60.0f, 34.0f, k)};
    }
    bool mayLeave() const override { return m_stud.phase() == Stud::Phase::Idle || !m_stud.seats()[0].in; }

    void step(float dt, const glm::vec3&, Night& night, bool playing) override
    {
        m_clock += dt;
        m_open = cabin::open(night.hour);
        if (!playing && m_stud.seats()[0].chips > 0 && mayLeave())
            cashOut(night);
        if (playing && m_stud.toAct() == 0 && !dealing())
            m_took += dt;
        m_studying &= playing;
        m_lean = std::clamp(m_lean + (m_studying ? dt : -dt) * 2.5f, 0.0f, 1.0f);
        run(dt, night, playing);
        animate(dt);
        if (!m_open && m_stud.phase() == Stud::Phase::Idle && m_hands > 0)
            prize(night);
    }

    void play(const Hands& h, Night& night) override
    {
        if (h.rightClick)
            study(h);
        if (m_stud.phase() == Stud::Phase::Idle || !m_stud.seats()[0].in) { // chips go down any time you're not in a hand
            if (h.key[1]) {
                if (!m_open)
                    night.say("\"That's all for tonight, ladies and gentlemen.\"");
                else if (night.pay(kBuyIn)) {
                    m_stud.seats()[0].chips += kBuyIn;
                    m_bought += kBuyIn;
                    night.sound("chips/pile_push", toShip(Place(0).at(0.62f, 0.2f)));
                } else
                    night.say("The Captain's chips come " + dollars(kBuyIn) + " at a time.");
            }
            return;
        }
        if (m_stud.toAct() != 0 || dealing())
            return;
        const int least = m_stud.raiseFrom(0), most = m_stud.raiseMost(0), unit = minBet();
        if (m_raise < least || m_raise > most)
            m_raise = least;
        if (h.scroll != 0.0f && least)
            m_raise = std::clamp(m_raise + (h.scroll > 0 ? unit : -unit), least, most);
        if (h.key[3] && least)
            m_raise = m_raise == most ? least : most; // all of it, or back
        const bool must = m_stud.mustOpen();
        Stud::Move move;
        if (h.key[2] && least)
            move = {Stud::Act::Raise, m_raise};
        else if (h.key[1])
            move = must ? Stud::Move{Stud::Act::Raise, least} : Stud::Move{Stud::Act::Call, 0};
        else if (h.key[0] && !must)
            move = {Stud::Act::Fold, 0};
        else
            return;
        // What they see in you: a drink shows, and so does a long think.
        const float shaken = std::clamp(0.20f + night.drunk * 0.6f + std::max(0.0f, m_took - 6.0f) * 0.05f, 0.0f, 1.0f);
        m_stud.showPlayer({shaken, shaken});
        did(0, move, night);
        m_took = 0.0f;
        m_raise = 0;
    }

    void draw(const Stage& s) const override
    {
        if (!m_rivals.youAreIn())
            return;
        const glm::vec3 eye = s.world(toShip(seat().eye));
        for (float a : {kAngle[1], kAngle[2], kAngle[3], kAngle[4], kAngle[5], kCaptain}) // your own is under you
            piece(s, "casino_chair", Place(a).at(kSeatR + 0.03f, 0, 0), yawed(radians(a) + kPi));
        const auto& seats = m_stud.seats();
        for (size_t i = 0; i < kSeats; ++i) {
            const Place p(kAngle[i]);
            if (i == 0 || present(i))
                chips(s, p, i);
            if (present(i))
                m_rivals.figures().draw(s, m_who[i], eye, m_clock);
            cards(s, p, i, seats[i]);
        }
        for (int k = 0; k < 14; ++k) // the deck in his hand
            put(s, m_props.card(kCardBack), deck() + glm::vec3(0, 0.0012f * float(k) - 0.012f, 0), yawed(radians(kCaptain) + 0.02f * std::sin(float(k) * 2.3f)));
        if (m_pot > 0) // and the pot, till it's pushed to somebody
            heap(s, glm::mix(glm::vec3(0.0f, kFelt, 0.0f), Place(kAngle[m_winner]).at(0.40f, 0.0f), glm::smoothstep(0.0f, 1.0f, std::min(1.0f, m_pushed))), m_pot);
        m_rivals.figures().draw(s, m_who[0], eye, m_clock);
    }

    void hud(Hud& h, const Night& n) const override
    {
        const auto& seats = m_stud.seats();
        const float x = h.width() * 0.5f;
        const bool idle = m_stud.phase() == Stud::Phase::Idle;
        const int turn = dealing() ? -1 : m_stud.toAct();
        // Along the top, as they sit: left to right.
        const float w = 252.0f, x0 = x - (w * 5 + 12.0f * 4) * 0.5f;
        for (size_t i = 1; i < kSeats; ++i) {
            const Rival r = Rival(i - 1);
            const glm::vec2 at{x0 + (w + 12.0f) * float(i - 1), 24.0f};
            const Stud::Seat& s = seats[i];
            h.panel(at, {w, 118.0f});
            if (turn == int(i))
                h.rect(at + glm::vec2(0, 114.0f), {w, 4.0f}, Hud::kGold);
            const float a = !present(i) ? 0.35f : s.in || idle ? 1.0f : 0.5f;
            h.text(persona(r).name, at + glm::vec2(12, 28), 23.0f, Hud::kGold.withAlpha(a));
            h.text(present(i) ? dollars(s.chips) : m_rivals.habits().of(r).gone ? "Broke" : "Away", at + glm::vec2(w - 12, 28), 21.0f, Hud::kCream.withAlpha(a), TextAlign::Right);
            if (m_dealt[i][0] >= 0.0f && m_folded[i] < 0.0f)
                for (size_t k = 0; k <= s.up.size(); ++k)
                    if (m_dealt[i][k] >= 0.0f && m_clock > m_dealt[i][k] + kFlight)
                        showCard(h, at + glm::vec2(12.0f + 33.0f * float(k), 40.0f), 29.0f, k ? s.up[k - 1] : s.hole, !k && !m_stud.shown(i));
            h.text(m_did[i], at + glm::vec2(12, 106), 20.0f, Hud::kCream.withAlpha(a));
        }
        std::string top = m_call;
        if (turn == 0)
            top = m_stud.mustOpen() ? "High card. You open" : m_stud.toCall(0) ? dollars(m_stud.toCall(0)) + " to you" : "Check to you";
        else if (turn > 0)
            top = std::string(persona(Rival(turn - 1)).name) + " is thinking";
        else if (idle && m_call.empty())
            top = !m_open ? "The Captain has put the cards away" : seats[0].chips > ante() ? "Dealing" : "Buy in to be dealt a hand";
        h.text(top, {x, 192.0f}, 38.0f, Hud::kCream, TextAlign::Center, Hud::Face::Deco);
        if (m_stud.potTotal() > 0 && !idle)
            h.text("Pot " + dollars(m_stud.potTotal()), {x, 226.0f}, 25.0f, Hud::kGold, TextAlign::Center);

        const Stud::Seat& me = seats[0]; // yours, held close
        h.panel({48.0f, 800.0f}, {386.0f, 176.0f});
        h.text("Your chips " + dollars(me.chips), {66.0f, 832.0f}, 24.0f, Hud::kGold);
        h.text("Pocket " + dollars(n.cash), {416.0f, 832.0f}, 20.0f, Hud::kCream, TextAlign::Right);
        if (m_dealt[0][0] >= 0.0f && m_folded[0] < 0.0f) {
            for (size_t k = 0; k <= me.up.size(); ++k)
                if (m_dealt[0][k] >= 0.0f && m_clock > m_dealt[0][k] + kFlight)
                    showCard(h, {66.0f + 72.0f * float(k), 846.0f}, 62.0f, k ? me.up[k - 1] : me.hole);
            h.text(m_did[0].empty() ? "Only you can see the first one" : m_did[0], {66.0f, 960.0f}, 20.0f, Hud::kCream);
        } else
            h.text(!m_open ? "The table is closed. Your chips come with you" : me.chips > 0 ? "Waiting for the next hand" : "You have nothing in front of you", {66.0f, 900.0f}, 22.0f, Hud::kCream);

        if (m_lean > 0.5f) { // what there is to see, in words
            const Rival r = Rival(m_study - 1);
            const Stud::Look& l = m_look[m_study];
            const char* face = l.face > 0.72f ? "Strained about the eyes and mouth." : l.face < 0.28f ? "Quite at ease, by the look of it." : "Nothing much in the face.";
            const char* hands = l.hands > 0.66f ? "The chips won't keep still." : l.hands < 0.34f ? "The hands are quiet." : "Turning a chip over now and then.";
            h.text(persona(r).name, {x, 850.0f}, 30.0f, Hud::kGold, TextAlign::Center, Hud::Face::Deco);
            h.text(std::string(face) + " " + hands, {x, 884.0f}, 24.0f, Hud::kCream, TextAlign::Center);
            if (m_rivals.habits().knows(r))
                h.text(persona(r).hint, {x, 914.0f}, 22.0f, Hud::kGold, TextAlign::Center);
        }
        if (m_open)
            h.text(dollars(ante()) + " ante, " + dollars(minBet()) + " least bet. At four the chronometer goes to whoever is furthest ahead.", {x, 985.0f}, 21.0f, Hud::kCream.withAlpha(0.8f), TextAlign::Center);

        std::vector<std::pair<std::string, std::string>> k;
        if (turn == 0) {
            const int least = m_stud.raiseFrom(0), owed = m_stud.toCall(0);
            if (m_stud.mustOpen())
                k = {{"2", "Open for " + dollars(least)}};
            else
                k = {{"1", "Fold"}, {"2", owed ? "Call " + dollars(owed) : "Check"}};
            if (least) {
                const int to = std::clamp(m_raise, least, m_stud.raiseMost(0));
                k.push_back({"3", (owed ? "Raise to " : "Bet ") + dollars(to)});
                k.push_back({"Wheel", "Amount"});
                k.push_back({"4", to == m_stud.raiseMost(0) ? "Least" : "All in"});
            }
        } else if ((idle || !me.in) && m_open)
            k = {{"2", "Buy " + dollars(kBuyIn) + " in chips"}};
        k.push_back({"Right click", m_studying ? "Sit back" : "Study a face"});
        if (mayLeave())
            k.push_back({"E", "Leave"});
        h.keys(k);
    }

private:
    int ante() const { return m_late ? kAnte * 2 : kAnte; }
    int minBet() const { return m_late ? kMinBet * 2 : kMinBet; }
    bool present(size_t i) const { return i > 0 && m_rivals.atCaptains(Rival(i - 1)); }
    bool dealing() const { return m_clock < m_dealtBy; }
    glm::vec3 deck() const { return Place(kCaptain).at(0.70f, -0.14f, kFelt + 0.035f); }
    size_t order(size_t n) const { return (size_t(std::max(0, m_stud.dealer())) + 1 + n) % kSeats; }

    void seatThem(Figure& f, const Place& p, uint32_t seed)
    {
        f.sitting = true;
        f.seat = kChair;
        f.at = toShip(p.at(kSeatR, 0, 0));
        f.yaw = m_spot.yaw + p.a + kPi;
        f.seed = seed;
        f.head = f.at + glm::vec3(0, 1.25f, 0);
    }
    void sound(Night& night, const std::string& name, const glm::vec3& at, float gain = 0.7f) const
    {
        if (m_rivals.youAreIn())
            night.sound(name, toShip(at), gain);
    }

    // Across the table at whoever's under the pointer, or back.
    void study(const Hands& h)
    {
        if (m_studying) {
            m_studying = false;
            return;
        }
        const glm::vec3 o = toTable(h.eye), d = turnToTable(h.ray);
        float off = 0.26f;
        for (size_t i = 1; i < kSeats; ++i)
            if (present(i)) {
                const glm::vec3 to = toTable(m_who[i].head) - glm::vec3(0, 0.12f, 0) - o;
                const float miss = glm::length(to - d * glm::dot(to, d));
                if (glm::dot(to, d) > 0 && miss < off) {
                    off = miss;
                    m_study = i;
                    m_studying = true;
                }
            }
    }

    void cashOut(Night& night)
    {
        const int back = std::exchange(m_stud.seats()[0].chips, 0), net = back - m_bought;
        night.cash += back;
        (net > 0 ? night.won : night.lost) += std::abs(net); // not the house's money, so not the house's business
        m_ahead += net;
        m_bought = 0;
        if (m_rivals.youAreIn())
            night.say(net > 0 ? "You're up " + dollars(net) + " on the Captain's friends." : net < 0 ? "You leave " + dollars(-net) + " on the Captain's table." : "You leave as you came.", 5.0f);
    }

    // At four: his chronometer, or what it's worth, to whoever's furthest ahead.
    void prize(Night& night)
    {
        size_t best = 0;
        int most = m_played[0] >= 8 ? m_ahead + m_stud.seats()[0].chips - m_bought : 0;
        for (size_t i = 1; i < kSeats; ++i)
            if (m_net[i] > most) {
                most = m_net[i];
                best = i;
            }
        m_hands = 0;
        if (most <= 0)
            return;
        if (best == 0) {
            night.cash += kPrize;
            night.won += kPrize;
            night.say("Eight bells. \"The chronometer's yours. She's never been a second out.\" The purser gives you " + dollars(kPrize) + " for it.", 10.0f);
        } else {
            m_rivals.habits().of(Rival(best - 1)).money += kPrize;
            night.say(std::string("Eight bells at the Captain's table. The chronometer goes to ") + persona(Rival(best - 1)).name + ".", 8.0f);
        }
    }

    // Times for the cards just dealt: from the dealer's left, one round at a time.
    void deal(size_t from)
    {
        const auto& seats = m_stud.seats();
        size_t last = 0;
        for (const Stud::Seat& s : seats)
            last = std::max(last, s.in ? s.up.size() : 0);
        float t = m_clock + 0.4f;
        for (size_t k = from; k <= last; ++k)
            for (size_t n = 0; n < kSeats; ++n)
                if (const size_t i = order(n); seats[i].in && k <= seats[i].up.size()) {
                    m_dealt[i][k] = t;
                    t += kBetween;
                }
        m_dealtBy = t + kFlight;
    }

    void did(size_t i, const Stud::Move& move, Night& night)
    {
        const Stud::Seat& s = m_stud.seats()[i];
        const int before = s.pot, owed = m_stud.toCall(i), was = s.round;
        if (!m_stud.act(move))
            return;
        const int put = s.pot - before, to = was + put;
        const Place p(kAngle[i]);
        if (move.act == Stud::Act::Fold) {
            m_did[i] = "Folds";
            m_folded[i] = m_clock;
            sound(night, "cards/slide", p.at(0.5f, 0));
        } else if (put == 0) {
            m_did[i] = "Checks";
            sound(night, "chips/single", p.at(0.6f, 0), 0.25f);
        } else {
            const bool raise = move.act == Stud::Act::Raise;
            m_did[i] = (s.allIn() ? "All in, " : raise ? (owed ? "Raises to " : "Bets ") : "Calls ") + dollars(raise || s.allIn() ? to : put);
            sound(night, put > 300 ? "chips/stack" : "chips/single", p.at(0.36f, 0));
            m_bet[i] = m_clock;
        }
        m_wait = 0.7f;
        m_thinking = false;
    }

    void run(float dt, Night& night, bool playing)
    {
        using P = Stud::Phase;
        auto& seats = m_stud.seats();
        Habits& habits = m_rivals.habits();
        if ((m_wait -= dt) > 0.0f || dealing())
            return;
        switch (m_stud.phase()) {
        case P::Idle: {
            m_call.clear();
            m_pot = 0;
            m_pushed = 0.0f;
            if (!m_open)
                return;
            m_late = night.hour >= 25.0f;
            m_stud.setStakes(ante(), minBet());
            for (size_t i = 1; i < kSeats; ++i) {
                if (present(i) && habits.of(Rival(i - 1)).money <= ante() * 2)
                    bust(Rival(i - 1), night);
                seats[i].chips = present(i) ? habits.of(Rival(i - 1)).money : 0;
            }
            m_folded.fill(-1.0f);
            for (auto& d : m_dealt)
                d.fill(-1.0f);
            for (std::string& d : m_did)
                d.clear();
            if (!m_stud.deal()) {
                m_wait = 2.0f;
                return;
            }
            ++m_hands;
            for (size_t i = 0; i < kSeats; ++i)
                m_played[i] += seats[i].in;
            deal(0);
            m_took = 0.0f;
            m_thinking = false;
            sound(night, "cards/shuffle", Place(kCaptain).at(0.6f, 0));
            sound(night, "cards/deal", Place(kCaptain).at(0.4f, 0));
            break;
        }
        case P::Betting: {
            const int who = m_stud.toAct();
            if (who == 0) {
                if (!playing) // dragged off mid-hand
                    did(0, m_stud.mustOpen() ? Stud::Move{Stud::Act::Raise, m_stud.raiseFrom(0)} : Stud::Move{Stud::Act::Fold, 0}, night);
                break;
            }
            if (!m_thinking) {
                m_move = m_stud.think();
                m_thinking = true;
                // A big decision takes longer, and the sharp never hurries.
                const float weight = float(m_stud.toCall(size_t(who))) / float(std::max(1, seats[size_t(who)].chips));
                m_wait = m_rng.range(1.0f, 2.2f) + std::min(weight, 1.0f) * 2.5f + (Rival(who - 1) == Rival::Sharp ? 0.8f : 0.0f);
                if (!seats[0].in)
                    m_wait *= 0.6f;
                break;
            }
            did(size_t(who), m_move, night);
            break;
        }
        case P::Deal:
            m_pot = m_stud.potTotal();
            sound(night, "chips/pile_push", {0, kFelt, 0}, 0.5f);
            for (std::string& d : m_did)
                if (d != "Folds" && d.rfind("All in", 0) != 0)
                    d.clear();
            if (m_stud.dealStreet()) {
                deal(size_t(m_stud.street()) - 1);
                sound(night, "cards/deal", Place(kCaptain).at(0.4f, 0));
            }
            break;
        case P::Showdown: {
            m_pot = m_stud.potTotal();
            const bool turned = m_stud.contested();
            m_stud.settle();
            if (turned)
                sound(night, "cards/flip", {0, kFelt, 0});
            m_winner = kSeats;
            for (size_t i = 0; i < kSeats; ++i) {
                if (seats[i].in && (m_winner == kSeats || seats[i].won > seats[m_winner].won))
                    m_winner = i;
                m_net[i] += seats[i].won;
                if (present(i)) {
                    habits.of(Rival(i - 1)).money = seats[i].chips;
                    habits.of(Rival(i - 1)).last = seats[i].won;
                }
                if (seats[i].in && turned)
                    m_did[i] = pokerName(seats[i].value);
            }
            m_winner %= kSeats;
            m_call = (m_winner ? std::string(persona(Rival(m_winner - 1)).name) + " takes it" : std::string("You take it"));
            if (turned)
                m_call += " with " + pokerName(seats[m_winner].value);
            m_thinking = false;
            m_showing = turned ? 2.5f : 0.4f; // hole cards first, then the money moves
            m_wait = turned ? 7.0f : 4.0f;
            break;
        }
        }
    }

    void bust(Rival r, Night& night)
    {
        const char* line = " closes the book, and puts the pencil back in her bag.";
        switch (r) {
        case Rival::Sharp:
            m_rivals.habits().rack();
            line = " is brought a rack of chips by the pit boss. Nobody remarks on it.";
            break;
        case Rival::Heir: line = " bows to the Captain, and to nobody else, and goes."; break;
        case Rival::Star: line = " laughs, unclasps the pearls, leaves them on the cloth, and goes."; break;
        case Rival::Cook: line = " looks at the empty cloth a while. \"Well,\" he says, and goes."; break;
        default: break;
        }
        m_rivals.habits().of(r).gone = r != Rival::Sharp;
        if (m_rivals.youAreIn())
            night.say(persona(r).name + std::string(line), 7.0f);
    }

    void animate(float dt)
    {
        const bool idle = m_stud.phase() == Stud::Phase::Idle, over = idle && !m_call.empty();
        if (over && (m_showing -= dt) <= 0.0f)
            m_pushed += dt / 0.8f;
        const int turn = m_stud.toAct();
        for (size_t i = 1; i < kSeats; ++i) {
            const Place p(kAngle[i]);
            const Rival r = Rival(i - 1);
            const Stud::Seat& s = m_stud.seats()[i];
            Figure& f = m_who[i];
            const Stud::Look want = s.in && !over ? m_stud.look(i) : Stud::Look{};
            Stud::Look& l = m_look[i];
            const float ease = std::min(1.0f, dt * 2.2f);
            l.face += (want.face - l.face) * ease;
            l.hands += (want.hands - l.hands) * ease;
            // The result shows on whoever lets it.
            const float won = over && s.won ? (s.won > 0 ? 1.0f : -0.7f) : 0.0f;
            constexpr float kShow[kGamblers] = {0.35f, 0.25f, 0.9f, 1.0f, 0.05f};
            m_felt[i] += (won * kShow[size_t(r)] - m_felt[i]) * ease;
            f.mood.strain = std::clamp((l.face - 0.52f) * 2.1f + std::max(0.0f, -m_felt[i]), 0.0f, 1.0f);
            f.mood.smile = std::clamp((0.40f - l.face) * 1.3f + std::max(0.0f, m_felt[i]), 0.0f, 1.0f);
            // Heads go to whoever's turn it is, or to their own cards on theirs.
            const int look = turn >= 0 ? turn : over ? int(m_winner) : -1;
            const bool own = look == int(i) || look < 0;
            const glm::vec3 to = own ? glm::vec3(0.0f) : look == 0 ? glm::vec3(0, 0, 1.5f) : Place(kAngle[look]).at(kSeatR, 0, 0);
            const glm::vec3 d = to - p.at(kSeatR, 0, 0);
            const float yaw = std::clamp(std::remainder(std::atan2(d.x, d.z) - (p.a + kPi), kTau), -1.0f, 1.0f);
            f.turn += (yaw * 0.8f - f.turn) * std::min(1.0f, dt * 2.6f);
            f.nod += ((own ? 0.26f : 0.02f) - f.nod) * std::min(1.0f, dt * 2.6f);
            f.lean += ((turn == int(i) ? 0.24f : s.in ? 0.16f : 0.02f) - f.lean) * std::min(1.0f, dt * 1.6f);
            // Left hand by the cards. Right on the chips: how hard it worries them is the other tell.
            Figure::Hand &left = f.hand[0], &right = f.hand[1];
            left = {toShip(p.at(0.72f, -0.13f, kFelt + 0.035f)), {0.1f, -1, 0}, {-0.35f, -0.25f, 1}, Grip::Relaxed, 1.0f};
            const float worry = std::clamp((l.hands - 0.30f) / 0.70f, 0.0f, 1.0f);
            m_riffle[i] += dt * (2.0f + 7.0f * worry);
            m_lift[i] = s.chips > 0 ? 0.055f * worry * std::max(0.0f, std::sin(m_riffle[i])) : 0.0f;
            glm::vec3 at = p.at(0.70f, 0.17f, kFelt + 0.045f + m_lift[i]);
            const float since = m_clock - m_bet[i]; // out to the middle and back when a bet goes in
            at = glm::mix(at, p.at(0.46f, 0.05f, kFelt + 0.07f), since < 0.9f ? std::sin(std::max(0.0f, since) / 0.9f * kPi) : 0.0f);
            right = {toShip(at), {-0.15f, -1, 0.1f}, {0.22f, -0.55f, 1}, Grip::Pinch, 1.0f};
        }
        // The Captain: the deck in his left hand, the right one dealing.
        Figure& c = m_who[0];
        const Place p(kCaptain);
        c.hand[0] = {toShip(p.at(0.70f, -0.14f, kFelt + 0.030f)), {-0.35f, 0.9f, 0}, {-0.55f, 0.1f, 1}, Grip::Cup, 1.0f};
        float flick = 0.0f;
        size_t who = 0;
        for (size_t i = 0; i < kSeats; ++i)
            for (const float t : m_dealt[i])
                if (t >= 0.0f && m_clock > t - 0.07f && m_clock < t + 0.09f) {
                    flick = std::sin((m_clock - t + 0.07f) / 0.16f * kPi);
                    who = i;
                }
        const glm::vec3 rest = dealing() ? p.at(0.66f, -0.09f, kFelt + 0.075f) : p.at(0.74f, 0.16f, kFelt + 0.035f);
        m_hand += (glm::mix(rest, Place(kAngle[who]).at(0.10f, 0, kFelt + 0.10f), 0.40f * flick) - m_hand) * std::min(1.0f, dt * 22.0f);
        c.hand[1] = {toShip(m_hand), {0.1f, -1, 0.1f}, {0.45f, -0.3f, 1}, dealing() ? Grip::Pinch : Grip::Relaxed, 1.0f};
        const glm::vec3 you = glm::vec3(0, 0, 1.5f) - p.at(kSeatR, 0, 0);
        const float yaw = turn == 0 ? std::remainder(std::atan2(you.x, you.z) - (p.a + kPi), kTau) : 0.35f * std::sin(m_clock * 0.31f);
        c.turn += (yaw - c.turn) * std::min(1.0f, dt * 2.0f);
        c.nod += ((dealing() ? 0.25f : 0.06f) - c.nod) * std::min(1.0f, dt * 2.0f);
        c.mood.smile = 0.12f;
        c.lean = 0.12f;
    }

    // The one in the hole, then the ones everybody sees.
    void cards(const Stage& s, const Place& p, size_t i, const Stud::Seat& t) const
    {
        for (size_t k = 0; k <= t.up.size(); ++k) {
            const float age = m_clock - m_dealt[i][k];
            if (m_dealt[i][k] < 0.0f || age < 0.0f)
                continue;
            const float go = glm::smoothstep(0.0f, kFlight, age);
            glm::vec3 to = p.at(0.50f, -0.115f + 0.0675f * float(k) - (k ? 0.0f : 0.012f), kFelt + 0.0004f * float(k));
            float yaw = p.a + 0.03f * std::sin(float(i * 7 + k * 5)), over = 0.0f;
            if (m_folded[i] >= 0.0f) { // mucked, face down by the Captain
                over = glm::smoothstep(0.0f, 0.5f, m_clock - m_folded[i]);
                to = glm::mix(to, Place(kCaptain).at(0.46f, -0.17f, kFelt + 0.0006f * float(i * 5 + k)), over);
                yaw += over * (0.7f + 0.4f * float(i + k));
            }
            const bool face = (k > 0 || m_stud.shown(i)) && go > 0.6f && over < 0.5f;
            const glm::vec3 at = glm::mix(deck(), to, go) + glm::vec3(0, 0.05f * std::sin(go * kPi), 0);
            put(s, m_props.card(face ? cardIndex(k ? t.up[k - 1] : t.hole) : kCardBack), at, yawed(yaw + (1.0f - go) * 2.4f));
        }
    }

    void chips(const Stage& s, const Place& p, size_t i) const
    {
        const Stud::Seat& t = m_stud.seats()[i];
        const glm::vec3 stack = p.at(0.70f, 0.17f);
        if (t.chips > 0) {
            racks(s, p.at(0.66f, 0.225f), p.a, t.chips);
            for (int k = 0; k < 6; ++k) // a few under the fingers
                put(s, m_props.chip(2), stack + glm::vec3(0, float(k) * kChipThick + (k > 2 ? m_lift[i] : 0.0f), 0), yawed(p.a + 0.9f * float(k)));
        }
        if (t.round > 0 && m_stud.phase() != Stud::Phase::Idle)
            racks(s, glm::mix(stack, p.at(0.33f, 0.04f), glm::smoothstep(0.0f, 0.55f, m_clock - m_bet[i])), p.a, t.round);
    }

    // An amount the way people hold it: plenty of small ones before the big.
    static std::array<int, kDenoms> split(int amount)
    {
        std::array<int, kDenoms> n{};
        constexpr int most[kDenoms] = {4, 4, 12, 14, 6, 1000};
        for (int i = 0; i < kDenoms; ++i) { // from the smallest up: what the next can't carry, then a few more
            const int next = i + 1 < kDenoms ? kDenom[i + 1] : 0, must = next ? amount % next / kDenom[i] : amount / kDenom[i];
            n[size_t(i)] = must;
            if (next && must > 0)
                n[size_t(i)] += std::min(amount / next, (most[i] - must) / (next / kDenom[i])) * (next / kDenom[i]);
            else if (next && i >= 2)
                n[size_t(i)] += std::min(amount / next, most[i] / (next / kDenom[i])) * (next / kDenom[i]);
            n[size_t(i)] = std::max(n[size_t(i)], must);
            amount -= n[size_t(i)] * kDenom[i];
        }
        return n;
    }
    void racks(const Stage& s, const glm::vec3& at, float a, int amount) const
    {
        const auto n = split(amount);
        int column = 0;
        for (int i = kDenoms - 1; i >= 0; --i)
            for (int left = n[size_t(i)]; left > 0; left -= 15, ++column)
                for (int k = 0; k < std::min(left, 15); ++k) {
                    const float wob = float((k * 7919 + i * 31) % 100) / 100.0f - 0.5f;
                    put(s, m_props.chip(i), at + yawed(a) * glm::vec3(float(column % 3) * 0.042f + wob * 0.0015f, float(k) * kChipThick, float(column / 3) * -0.042f), yawed(wob * kTau));
                }
    }
    // The pot: tossed in, lying anyhow.
    void heap(const Stage& s, const glm::vec3& at, int amount) const
    {
        const auto n = split(amount);
        int c = 0;
        for (int i = 0; i < kDenoms; ++i)
            for (int k = 0; k < std::min(n[size_t(i)], 24); ++k, ++c) {
                const float a = float(c) * 2.399963f, r = 0.021f * std::sqrt(float(c % 19)) * 1.25f; // sunflower rings, a layer at a time
                const float up = float(c / 19) * kChipThick * 1.05f + kChipThick * 0.35f * float(c % 3 == 1);
                put(s, m_props.chip(i), at + glm::vec3(std::cos(a) * r, up, std::sin(a) * r), yawed(a) * glm::mat3(glm::rotate(glm::mat4(1.0f), c % 3 == 1 ? 0.10f : 0.0f, glm::vec3(1, 0, 0))));
            }
    }

    Rivals& m_rivals;
    Stud m_stud;
    Rng m_rng;
    std::array<Figure, kSeats> m_who; // 0 the Captain, then the rivals in their seats
    std::array<Stud::Look, kSeats> m_look{};
    std::array<std::array<float, 5>, kSeats> m_dealt{}; // when each card left his hand
    std::array<float, kSeats> m_folded{}, m_bet{}, m_riffle{}, m_lift{}, m_felt{};
    std::array<int, kSeats> m_net{}, m_played{};
    std::array<std::string, kSeats> m_did;
    int m_pot = 0; // what's been swept to the middle
    std::string m_call;
    Stud::Move m_move;
    glm::vec3 m_hand{0.0f, 0.8f, -0.7f};
    float m_clock = 0.0f, m_wait = 1.0f, m_dealtBy = 0.0f, m_pushed = 0.0f, m_showing = 0.0f, m_took = 0.0f, m_lean = 0.0f;
    size_t m_study = 1, m_winner = 0;
    int m_raise = 0, m_bought = 0, m_ahead = 0, m_hands = 0;
    bool m_thinking = false, m_open = false, m_late = false, m_studying = false;
};
} // namespace

std::unique_ptr<Table> makeStud(const hall::Spot& s, const Kit& k, const Props& p, Rivals& rivals, uint64_t seed) { return std::make_unique<StudTable>(s, k, p, rivals, seed); }

} // namespace deck
