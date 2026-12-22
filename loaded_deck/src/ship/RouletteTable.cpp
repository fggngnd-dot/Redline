#include "Games.h"

#include <algorithm>

namespace deck {
using namespace layout;

namespace {
constexpr float kBowlY = 0.8712f; // the bottom of the pockets
constexpr float kLastBets = 5.5f; // rad/s round the rim: "no more bets"

class RouletteTable : public Table {
public:
    using Table::Table;
    const char* name() const override { return "Roulette"; }
    Seat seat() const override { return {{0.16f, 1.72f, 1.16f}, {0.13f, kRouletteFelt, 0.06f}, 60.0f}; }
    bool mayLeave() const override { return m_bets.empty() || m_wheel.phase() == RouletteWheel::Phase::Idle; }

    Call called() const override { return {int(m_history.size()), m_history.empty() ? -1 : m_history.back(), 0, 0, canBet()}; }

    void step(float dt, const glm::vec3& gravity, Night& night, bool playing) override
    {
        const glm::vec3 g = turnToTable(gravity);
        m_gravity = g;
        using P = RouletteWheel::Phase;
        if (!playing && m_wheel.phase() == P::Idle && m_bets.empty() && (m_quiet += dt) > 14.0f) { // the house keeps it moving
            spin(night);
            m_quiet = 0.0f;
        }
        const P before = m_wheel.phase();
        for (float left = dt; left > 1e-5f; left -= 1.0f / 480.0f)
            m_wheel.step(std::min(left, 1.0f / 480.0f), g);
        m_clock += dt;
        const glm::vec3 at = toShip({kWheelAt.x, kBowlY, kWheelAt.y});
        for (const auto& k : m_wheel.takeKnocks()) {
            using On = RouletteWheel::Knock::On;
            if (k.speed > 0.08f)
                night.sound(k.on == On::Deflector ? "roulette/ball_deflector" : k.on == On::Fret ? "roulette/ball_pocket" : "roulette/ball_drop", at, std::min(1.0f, 0.25f + k.speed * 0.5f));
        }
        if (before != P::Settled && m_wheel.phase() == P::Settled)
            settle(night);
        if (m_wheel.phase() == P::Settled && (m_show -= dt) <= 0.0f) {
            m_wheel.clear();
            m_result = -1;
        }
    }

    void play(const Hands& h, Night& night) override
    {
        chooseChip(h, night);
        const bool open = canBet();
        glm::vec2 p;
        m_over.reset();
        if (pointAt(h, kRouletteFelt, p))
            m_over = rouletteAt(p);
        if (m_over && open) {
            auto it = std::find_if(m_bets.begin(), m_bets.end(), [&](const RouletteBet& b) { return sameBet(b, *m_over); });
            if (h.click) {
                const int amount = kDenom[night.chip], on = it == m_bets.end() ? 0 : it->amount;
                if (on + amount > night.tableMax())
                    night.say("The limit is " + dollars(night.tableMax()) + " a spot.");
                else if (!night.pay(amount))
                    night.say("You don't have " + dollars(amount) + ".");
                else {
                    if (it == m_bets.end()) {
                        m_bets.push_back(*m_over);
                        m_bets.back().amount = amount;
                    } else
                        it->amount += amount;
                    const glm::vec2 c = chipSpot(*m_over);
                    night.sound("chips/single", toShip({c.x, kRouletteFelt, c.y}));
                }
            } else if (h.rightClick && it != m_bets.end()) {
                night.cash += it->amount;
                m_bets.erase(it);
                night.sound("chips/slide", toShip({0.5f, kRouletteFelt, 0}));
            }
        } else if (h.click && m_over)
            night.say("No more bets.");
        if (h.again && open && m_bets.empty()) {
            int total = 0;
            for (const RouletteBet& b : m_last)
                total += b.amount;
            if (total > 0 && night.pay(total)) {
                m_bets = m_last;
                night.sound("chips/stack", toShip({0.5f, kRouletteFelt, 0}));
            }
        }
        if (h.act && m_wheel.phase() == RouletteWheel::Phase::Idle)
            spin(night);
        // The click-timer in your shoe.
        if (m_wheel.phase() == RouletteWheel::Phase::Rim && (h.tapBall || h.tapZero)) {
            h.tapBall ? m_timer.tapBall(m_clock) : m_timer.tapZero(m_clock);
            night.heat = std::min(100.0f, night.heat + 0.4f); // a foot tapping under the table
            if (m_timer.ready() && m_call < 0)
                m_call = m_timer.predict(m_gravity);
        }
    }

    void draw(const Stage& s) const override
    {
        piece(s, "roulette_table");
        const glm::vec3 w{kWheelAt.x, kBowlY, kWheelAt.y};
        piece(s, "roulette_bowl", w);
        piece(s, "roulette_rotor", w, yawed(-m_wheel.rotorAngle()));
        put(s, m_props.ball, m_wheel.phase() == RouletteWheel::Phase::Idle ? w + glm::vec3(0.40f, 0.112f, 0.12f) : w + m_wheel.ball());
        for (const RouletteBet& b : m_bets) {
            const glm::vec2 c = chipSpot(b);
            pile(s, {c.x, kRouletteFelt + 0.002f, c.y}, b.amount);
        }
        if (m_result >= 0) {
            const glm::vec2 c = numberRect(m_result).mid();
            piece(s, "roulette_dolly", {c.x, kRouletteFelt + 0.002f, c.y});
        }
        if (m_over && canBet()) {
            const glm::vec2 c = chipSpot(*m_over);
            put(s, m_props.ring, {c.x, kRouletteFelt + 0.003f, c.y});
        }
    }

    void hud(Hud& h, const Night& n) const override
    {
        using P = RouletteWheel::Phase;
        const float x = h.width() * 0.5f;
        std::string top = "Place your bets";
        if (m_result >= 0)
            top = std::string(numberName(m_result)) + (m_result == 0 || m_result == 37 ? "" : isRed(m_result) ? "  red" : "  black");
        else if (m_wheel.phase() != P::Idle)
            top = canBet() ? "Ball's away. Bets still open" : "No more bets";
        h.text(top, {x, 92.0f}, 44.0f, Hud::kCream, redline::TextAlign::Center, Hud::Face::Deco);
        if (m_result >= 0 && m_back + m_stake > 0)
            h.text(m_back > 0 ? "The house pays " + dollars(m_back) : "The house takes " + dollars(m_stake), {x, 132.0f}, 28.0f, m_back > 0 ? Hud::kGreen : Hud::kRed, redline::TextAlign::Center);
        if (m_over) {
            RouletteBet b = *m_over;
            int on = 0;
            for (const RouletteBet& o : m_bets)
                if (sameBet(o, b)) on = o.amount;
            h.text(betName(b) + ", pays " + std::to_string(paysTo1(b.kind)) + " to 1" + (on ? "   (" + dollars(on) + " on it)" : ""), {x, 985.0f}, 26.0f, Hud::kGold, redline::TextAlign::Center);
        }
        float at = 60.0f; // the last numbers up, newest first
        for (auto it = m_history.rbegin(); it != m_history.rend() && at < 460.0f; ++it, at += 40.0f) {
            const bool zero = *it == 0 || *it == 37;
            h.disc({at, 232.0f}, 17.0f, zero ? redline::Rgba{0.05f, 0.35f, 0.2f, 0.9f} : isRed(*it) ? redline::Rgba{0.6f, 0.08f, 0.1f, 0.9f} : redline::Rgba{0.06f, 0.06f, 0.07f, 0.9f});
            h.text(numberName(*it), {at, 239.0f}, 21.0f, Hud::kCream, redline::TextAlign::Center);
        }
        if (m_wheel.phase() == P::Rim) {
            std::string t = "Clock it: ball " + std::to_string(std::min(2, m_timer.ballTaps())) + "/2, zero " + std::to_string(std::min(2, m_timer.zeroTaps())) + "/2";
            if (m_call >= 0) {
                t = "The timer says";
                for (int k = -2; k <= 2; ++k)
                    t += std::string("  ") + numberName(kWheelOrder[size_t((m_call + k + kPockets) % kPockets)]);
            }
            h.text(t, {60.0f, 290.0f}, 25.0f, m_call >= 0 ? Hud::kGold : Hud::kCream);
        }
        h.chips(n.chip, n.cash);
        h.keys({{"Click", "Bet"}, {"Right click", "Take back"}, {"Wheel", "Chip"}, {"Space", "Spin"}, {"R", "Same again"}, {"F / G", "Time ball / zero"}, {"Q", "Look round"}, {"E", "Leave"}});
    }

private:
    bool canBet() const { return m_wheel.phase() == RouletteWheel::Phase::Idle || (m_wheel.phase() == RouletteWheel::Phase::Rim && std::abs(m_wheel.ballSpeed()) > kLastBets); }
    void spin(Night& night)
    {
        m_wheel.launch(night.rng);
        m_timer.reset();
        m_call = -1;
        m_back = m_stake = 0;
        night.sound("roulette/ball_launch", toShip({kWheelAt.x, kBowlY, kWheelAt.y}), 0.8f);
        night.sound("roulette/ball_roll", toShip({kWheelAt.x, kBowlY, kWheelAt.y}), 0.6f);
    }
    void settle(Night& night)
    {
        m_result = m_wheel.result();
        m_history.push_back(m_result);
        m_show = 5.0f;
        m_stake = m_back = 0;
        for (const RouletteBet& b : m_bets) {
            m_stake += b.amount;
            m_back += payout(b, m_result);
        }
        if (m_stake > 0) {
            night.collect(m_back, m_stake);
            m_last = m_bets;
            night.sound(m_back > 0 ? "chips/pile_push" : "chips/slide", toShip({0.5f, kRouletteFelt, 0.1f}));
        }
        m_bets.clear();
    }

    RouletteWheel m_wheel;
    WheelClock m_timer;
    std::vector<RouletteBet> m_bets, m_last;
    std::optional<RouletteBet> m_over;
    std::vector<int> m_history;
    glm::vec3 m_gravity{0, -kG, 0};
    float m_clock = 0.0f, m_show = 0.0f, m_quiet = 8.0f;
    int m_result = -1, m_call = -1, m_back = 0, m_stake = 0;
};
} // namespace

std::unique_ptr<Table> makeRoulette(const hall::Spot& s, const Kit& k, const Props& p) { return std::make_unique<RouletteTable>(s, k, p); }

} // namespace deck
