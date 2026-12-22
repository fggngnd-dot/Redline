#include "Games.h"

#include <algorithm>

namespace deck {
using namespace layout;

namespace {
int cardIndex(Card c) { return c.suit * 13 + c.rank - 1; }

class BlackjackTable : public Table {
public:
    BlackjackTable(const hall::Spot& s, const Kit& k, const Props& p, uint64_t seed) : Table(s, k, p), m_game(seed) {}
    const char* name() const override { return "Blackjack"; }
    Seat seat() const override { return {{0.0f, 1.42f, 1.02f}, {0.0f, kBlackjackFelt, -0.04f}, 56.0f}; }
    bool mayLeave() const override { return m_game.phase() == Blackjack::Phase::Bet || m_game.phase() == Blackjack::Phase::Done; }

    void step(float dt, const glm::vec3&, Night& night, bool playing) override
    {
        using P = Blackjack::Phase;
        m_age += dt;
        if (!playing && mayLeave())
            m_shown = false; // nobody leaves cards lying about
        if (m_game.phase() != P::Dealer || (m_wait -= dt) > 0.0f)
            return;
        m_wait = 0.75f; // the dealer takes her time
        if (!m_game.dealerStep()) {
            night.sound("cards/deal", at(kDealerCards));
            m_age = 0.0f;
            return;
        }
        const int back = m_game.settle();
        m_net = back - m_stake;
        night.collect(back, m_stake);
        night.sound(m_net >= 0 ? "chips/pile_push" : "chips/slide", at(blackjackSpot(3)));
    }

    void play(const Hands& h, Night& night) override
    {
        using P = Blackjack::Phase;
        chooseChip(h, night);
        if (m_game.phase() == P::Bet || m_game.phase() == P::Done) {
            glm::vec2 p;
            m_over = pointAt(h, kBlackjackFelt, p) && glm::length(p - blackjackSpot(3)) < 0.10f;
            if (m_game.phase() == P::Done && m_shown && (h.click || h.act)) {
                m_shown = false; // clear the last hand away
                if (m_bet == 0 && m_lastBet > 0 && m_lastBet <= night.tableMax() && night.pay(m_lastBet))
                    m_bet = m_lastBet;
                night.sound("cards/slide", at(kDealerCards));
                return;
            }
            if (m_over && h.click) {
                const int amount = kDenom[night.chip];
                if (m_bet + amount > night.tableMax())
                    night.say("The limit is " + dollars(night.tableMax()) + ".");
                else if (night.pay(amount)) {
                    m_bet += amount;
                    night.sound("chips/single", at(blackjackSpot(3)));
                } else
                    night.say("You don't have " + dollars(amount) + ".");
            }
            if (h.rightClick && m_bet) {
                night.cash += std::exchange(m_bet, 0);
                night.sound("chips/slide", at(blackjackSpot(3)));
            }
            if (h.act && m_bet > 0) {
                m_stake = m_lastBet = std::exchange(m_bet, 0);
                m_game.deal(m_stake);
                m_shown = true;
                m_net = 0;
                m_wait = 0.9f;
                m_age = 0.0f;
                if (m_game.shuffled())
                    night.sound("cards/shuffle", at(kDealerCards));
                night.sound("cards/deal", at(blackjackSpot(3)));
            }
            return;
        }
        if (m_game.phase() != P::Player)
            return;
        auto more = [&](int stake) { return stake <= night.cash; };
        const int bet = m_game.hands()[m_game.active()].bet;
        if (h.key[0]) {
            m_game.hit();
            m_age = 0.0f;
            night.sound("cards/deal", at(blackjackSpot(3)));
        } else if (h.key[1])
            m_game.stand();
        else if (h.key[2] && m_game.canDouble()) {
            if (!more(bet))
                night.say("You can't cover a double.");
            else {
                const int owed = m_game.doubleDown();
                night.pay(owed);
                m_stake += owed;
                night.sound("chips/stack", at(blackjackSpot(3)));
            }
        } else if (h.key[3] && m_game.canSplit()) {
            if (!more(bet))
                night.say("You can't cover a split.");
            else {
                const int owed = m_game.split();
                night.pay(owed);
                m_stake += owed;
                night.sound("cards/slide", at(blackjackSpot(3)));
            }
        }
        if (m_game.phase() == P::Dealer) {
            m_wait = 0.8f;
            night.sound("cards/flip", at(kDealerCards));
        }
    }

    void draw(const Stage& s) const override
    {
        piece(s, "blackjack_table");
        for (int i = 0; i < 7; i += i == 2 ? 2 : 1)
            piece(s, "bar_stool", {blackjackSpot(i).x * 1.45f, 0, blackjackSpot(i).y * 1.0f + 0.62f}, yawed(kPi + 0.3f * float(3 - i)));
        constexpr float y = kBlackjackFelt + 0.002f;
        const glm::vec2 spot = blackjackSpot(3);
        if (m_bet)
            pile(s, {spot.x, y, spot.y}, m_bet);
        else if (m_over)
            put(s, m_props.ring, {spot.x, y, spot.y});
        // The shoe's back card and the discards.
        put(s, m_props.card(kCardBack), {-0.62f, y, -0.38f}, yawed(0.4f));
        if (!m_shown)
            return;
        const auto& hands = m_game.hands();
        for (size_t h = 0; h < hands.size(); ++h) {
            const float x = spot.x + (float(h) - float(hands.size() - 1) * 0.5f) * 0.24f;
            for (size_t k = 0; k < hands[h].cards.size(); ++k) {
                const bool newest = h == m_game.active() && k + 1 == hands[h].cards.size();
                const float t = newest ? glm::smoothstep(0.0f, 0.28f, m_age) : 1.0f; // sliding in from the shoe
                const glm::vec3 to{x + 0.019f * float(k), y + 0.0006f * float(k + 1), spot.y - 0.13f - 0.024f * float(k)};
                put(s, m_props.card(cardIndex(hands[h].cards[k])), glm::mix(glm::vec3(0.62f, y + 0.03f, -0.36f), to, t), yawed((1.0f - t) * 1.2f + 0.02f * float(int(k * 5 % 3) - 1)));
            }
            pile(s, {x, y, spot.y + 0.02f}, hands[h].bet);
        }
        const auto& d = m_game.dealer();
        for (size_t k = 0; k < d.size(); ++k) {
            const bool hidden = k == 1 && !m_game.holeShown();
            put(s, m_props.card(hidden ? kCardBack : cardIndex(d[k])), {kDealerCards.x + 0.070f * float(k), y + 0.0006f * float(k), kDealerCards.y});
        }
    }

    void hud(Hud& h, const Night& n) const override
    {
        using P = Blackjack::Phase;
        const float x = h.width() * 0.5f;
        auto total = [](const std::vector<Card>& c) {
            const HandTotal t = handTotal(c);
            return (t.soft && t.total < 21 ? "soft " : "") + std::to_string(t.total);
        };
        const bool playing = m_shown && m_game.phase() == P::Player;
        std::string top = "Put a chip on the spot";
        if (playing)
            top = "You have " + total(m_game.hands()[m_game.active()].cards);
        else if (m_shown && m_game.phase() == P::Dealer)
            top = "The dealer has " + total(m_game.dealer());
        else if (m_shown && !m_game.hands().empty())
            top = m_game.hands()[0].result;
        else if (m_bet)
            top = dollars(m_bet) + " down";
        h.text(top, {x, 92.0f}, 44.0f, Hud::kCream, redline::TextAlign::Center, Hud::Face::Deco);
        if (m_shown && m_game.phase() == P::Done && m_net)
            h.text(m_net > 0 ? "You win " + dollars(m_net) : "You lose " + dollars(-m_net), {x, 132.0f}, 28.0f, m_net > 0 ? Hud::kGreen : Hud::kRed, redline::TextAlign::Center);
        h.chips(n.chip, n.cash);
        if (playing) {
            std::vector<std::pair<std::string, std::string>> k{{"1", "Hit"}, {"2", "Stand"}};
            if (m_game.canDouble()) k.push_back({"3", "Double"});
            if (m_game.canSplit()) k.push_back({"4", "Split"});
            h.keys(k);
        } else
            h.keys({{"Click", "Bet"}, {"Right click", "Take back"}, {"Wheel", "Chip"}, {"Space", m_shown ? "Next hand" : "Deal"}, {"Q", "Look round"}, {"E", "Leave"}});
    }

private:
    glm::vec3 at(glm::vec2 p) const { return toShip({p.x, kBlackjackFelt, p.y}); }
    Blackjack m_game;
    int m_bet = 0, m_lastBet = 0, m_stake = 0, m_net = 0;
    float m_wait = 0.0f, m_age = 9.0f;
    bool m_shown = false, m_over = false;
};
} // namespace

std::unique_ptr<Table> makeBlackjack(const hall::Spot& s, const Kit& k, const Props& p, uint64_t seed) { return std::make_unique<BlackjackTable>(s, k, p, seed); }

} // namespace deck
