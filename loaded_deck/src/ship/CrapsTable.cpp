#include "Games.h"

#include <algorithm>

namespace deck {
using namespace layout;

namespace {
constexpr int kPoints[] = {4, 5, 6, 8, 9, 10};

class CrapsTable : public Table {
public:
    using Table::Table;
    const char* name() const override { return "Craps"; }
    Seat seat() const override { return {{-0.25f, 1.72f, 1.30f}, {0.10f, kCrapsBed, -0.10f}, 66.0f}; }
    bool mayLeave() const override { return !m_dice.rolling(); }

    Call called() const override { return {m_rolls, m_last[0], m_last[1], m_craps.point(), !m_dice.rolling()}; }
    bool shoot(Night& night) override
    {
        if (m_dice.rolling() || m_craps.riding() > 0)
            return false;
        m_dice.roll(night.rng, night.rng.range(0.45f, 0.9f), night.rng.range(-0.5f, 0.5f), m_g);
        m_call.clear();
        m_net = 0;
        return true;
    }

    void step(float dt, const glm::vec3& gravity, Night& night, bool playing) override
    {
        m_g = turnToTable(gravity);
        if (!m_dice.rolling()) {
            if (playing)
                m_quiet = 0.0f;
            return;
        }
        const bool moving = m_dice.step(dt, m_g);
        for (const auto& k : m_dice.takeKnocks())
            if (k.speed > 0.25f)
                night.sound("chips/single", toShip(k.position + glm::vec3(0, kCrapsBed, 0)), std::min(0.8f, k.speed * 0.2f));
        if (moving)
            return;
        if (!m_dice.counts()) {
            m_call = "No roll";
            return;
        }
        const int stake = m_craps.riding(), back = m_craps.roll(m_dice.faces()[0], m_dice.faces()[1]);
        const int left = m_craps.riding();
        m_last = m_dice.faces();
        ++m_rolls;
        m_call = m_craps.call().empty() ? std::to_string(m_dice.total()) : m_craps.call();
        m_net = back + left - stake;
        if (back > 0 || left < stake)
            night.collect(back, stake - left);
        if (m_net != 0)
            night.sound(m_net > 0 ? "chips/pile_push" : "chips/slide", toShip({0, kCrapsBed, 0}));
    }

    void play(const Hands& h, Night& night) override
    {
        chooseChip(h, night);
        m_over = CrapsBet::Count;
        glm::vec2 p;
        if (pointAt(h, kCrapsBed, p))
            for (int b = 0; b < int(CrapsBet::Count); ++b)
                if (crapsRect(CrapsBet(b)).has(p))
                    m_over = CrapsBet(b);
        if (m_dice.rolling())
            return;
        if (m_over != CrapsBet::Count) {
            const glm::vec2 c = crapsRect(m_over).mid();
            if (h.click) {
                const int room = m_craps.room(m_over, night.tableMax()), amount = std::min(kDenom[night.chip], room);
                if (room <= 0)
                    night.say(m_over == CrapsBet::Odds ? "Odds go behind a pass bet once there's a point." : "Not now: wait for the come-out, or the limit's reached.");
                else if (!night.pay(amount))
                    night.say("You don't have " + dollars(amount) + ".");
                else {
                    m_craps.put(m_over, amount, night.tableMax());
                    night.sound("chips/single", toShip({c.x, kCrapsBed, c.y}));
                }
            } else if (h.rightClick)
                if (const int back = m_craps.takeDown(m_over)) {
                    night.cash += back;
                    night.sound("chips/slide", toShip({c.x, kCrapsBed, c.y}));
                }
        }
        // Hold Space to draw your arm back, let go to throw; the mouse aims.
        m_aim = std::clamp(h.pointer.x * 1.2f, -1.0f, 1.0f);
        if (h.actHeld)
            m_power = std::min(1.0f, m_power + 0.012f);
        if (h.actUp) {
            if (m_craps.bet(CrapsBet::Pass) + m_craps.bet(CrapsBet::DontPass) == 0)
                night.say("The shooter needs a pass or don't pass bet down.");
            else {
                m_dice.roll(night.rng, std::max(0.25f, m_power), m_aim, m_g);
                m_call.clear();
                m_net = 0;
                night.sound("chips/stack", toShip({-1.2f, kCrapsBed + 0.3f, 0.3f}), 0.4f);
            }
            m_power = 0.0f;
        }
    }

    void draw(const Stage& s) const override
    {
        piece(s, "craps_table");
        put(s, m_props.crapsFelt, glm::vec3(0.0f));
        for (int b = 0; b < int(CrapsBet::Count); ++b)
            if (const int on = m_craps.bet(CrapsBet(b))) {
                const glm::vec2 c = crapsRect(CrapsBet(b)).mid();
                pile(s, {c.x, kCrapsBed + 0.002f, c.y}, on);
            }
        for (const Placed& d : m_dice.dice())
            put(s, m_props.die, d.position + glm::vec3(0, kCrapsBed + 0.002f, 0), glm::mat3_cast(d.rotation));
        glm::vec2 at{-1.62f, -0.40f}; // the puck waits in the corner until there's a point
        const int point = m_craps.point();
        for (int k = 0; k < 6; ++k)
            if (point == kPoints[k])
                at = crapsRect(CrapsBet(int(CrapsBet::Place4) + k)).mid() + glm::vec2(0.17f, -0.07f);
        put(s, m_props.puck[point ? 1 : 0], {at.x, kCrapsBed + 0.002f, at.y});
        if (m_over != CrapsBet::Count && !m_dice.rolling()) {
            const glm::vec2 c = crapsRect(m_over).mid();
            put(s, m_props.ring, {c.x, kCrapsBed + 0.003f, c.y});
        }
    }

    void hud(Hud& h, const Night& n) const override
    {
        const float x = h.width() * 0.5f;
        h.text(m_dice.rolling() ? "Dice are out!" : m_call.empty() ? m_craps.call() : m_call, {x, 92.0f}, 44.0f, Hud::kCream, redline::TextAlign::Center, Hud::Face::Deco);
        if (m_net && !m_dice.rolling())
            h.text(m_net > 0 ? "You win " + dollars(m_net) : "You lose " + dollars(-m_net), {x, 132.0f}, 28.0f, m_net > 0 ? Hud::kGreen : Hud::kRed, redline::TextAlign::Center);
        h.text(m_craps.point() ? "The point is " + std::to_string(m_craps.point()) : "Coming out", {60.0f, 240.0f}, 28.0f, Hud::kGold);
        if (m_over != CrapsBet::Count)
            h.text(std::string(crapsName(m_over)) + (m_craps.bet(m_over) ? "   (" + dollars(m_craps.bet(m_over)) + " on it)" : ""), {x, 985.0f}, 26.0f, Hud::kGold, redline::TextAlign::Center);
        if (m_power > 0.0f) {
            h.meter({x - 160.0f, 930.0f}, 320.0f, m_power, Hud::kGold);
            h.disc({x + m_aim * 160.0f, 915.0f}, 6.0f, Hud::kCream);
        }
        h.chips(n.chip, n.cash);
        h.keys({{"Click", "Bet"}, {"Right click", "Take down"}, {"Wheel", "Chip"}, {"Hold Space", "Throw"}, {"Mouse", "Aim"}, {"Q", "Look round"}, {"E", "Leave"}});
    }

private:
    Craps m_craps;
    TableDice m_dice;
    CrapsBet m_over = CrapsBet::Count;
    glm::vec3 m_g{0, -kG, 0};
    float m_power = 0.0f, m_aim = 0.0f, m_quiet = 0.0f;
    int m_net = 0, m_rolls = 0;
    std::array<int, 2> m_last{1, 1};
    std::string m_call;
};
} // namespace

std::unique_ptr<Table> makeCraps(const hall::Spot& s, const Kit& k, const Props& p) { return std::make_unique<CrapsTable>(s, k, p); }

} // namespace deck
