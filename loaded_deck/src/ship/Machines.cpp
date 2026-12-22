// The slot machines and the High Tide coin pusher.
#include "Games.h"

#include <redline/Textures.h>

#include <algorithm>

namespace deck {

namespace {
const glm::vec3 kTube{1.0f, 0.80f, 0.52f}; // the small warm lamps inside the machines
class SlotTable : public Table {
public:
    SlotTable(const hall::Spot& s, const Kit& k, const Props& p, uint64_t seed) : Table(s, k, p), m_rng(seed) { m_stops = Slot::spin(m_rng); for (int r = 0; r < 3; ++r) m_angle[r] = angleOf(m_stops[size_t(r)]); }
    const char* name() const override { return "Slot machine"; }
    Seat seat() const override { return {{0.0f, 1.42f, 1.05f}, {0.0f, 1.14f, 0.0f}, 50.0f}; }
    bool mayLeave() const override { return m_time < 0.0f; }

    void step(float dt, const glm::vec3&, Night& night, bool) override
    {
        m_lever = m_time >= 0.0f && m_time < 0.35f ? std::min(1.0f, m_lever + dt * 5.0f) : std::max(0.0f, m_lever - dt * 2.6f);
        if (m_time < 0.0f)
            return;
        const float before = m_time;
        m_time += dt;
        for (int r = 0; r < 3; ++r) {
            const float end = 1.3f + 0.55f * float(r);
            // Full speed until its brake bites, then on to its stop.
            const float target = angleOf(m_stops[size_t(r)]), speed = 15.0f - float(r);
            if (m_time < end)
                m_angle[r] += speed * dt * glm::smoothstep(0.25f, 0.45f, m_time);
            else {
                m_angle[r] = target + 0.05f * std::exp(-(m_time - end) * 14.0f) * std::cos((m_time - end) * 60.0f); // the kick as it lands
                if (before < end)
                    night.sound("slots/reel_stop", toShip(machine::kReel), 0.8f);
            }
        }
        if (m_time < 2.6f)
            return;
        m_time = -1.0f;
        m_won = Slot::pays(m_stops) * m_coin;
        night.collect(m_won, m_coin);
        if (m_won > 0) {
            night.sound(m_won >= 100 * m_coin ? "slots/jackpot" : "slots/bell", toShip(machine::kReel));
            night.sound(m_won >= 10 * m_coin ? "coins/cascade" : "slots/coin_payout", toShip({0, 0.6f, 0.2f}));
        }
    }

    void play(const Hands& h, Night& night) override
    {
        if (m_time >= 0.0f)
            return;
        if (h.scroll != 0.0f) {
            static constexpr int coins[] = {1, 5, 25, 100};
            int i = 0;
            while (i < 3 && coins[i] != m_coin)
                ++i;
            m_coin = coins[std::clamp(i + (h.scroll > 0 ? 1 : -1), 0, 3)];
        }
        if (!h.act && !h.click)
            return;
        if (!night.pay(m_coin)) {
            night.say("You don't have " + dollars(m_coin) + ".");
            return;
        }
        m_stops = Slot::spin(m_rng);
        m_time = 0.0f;
        m_won = -1;
        night.sound("slots/lever_pull", toShip(machine::kLever));
        night.sound("slots/reel_spin", toShip(machine::kReel), 0.7f);
    }

    void draw(const Stage& s) const override
    {
        piece(s, "slot_cabinet");
        piece(s, "slot_lever", machine::kLever, glm::mat3(glm::rotate(glm::mat4(1.0f), m_lever * machine::kLeverPull, glm::vec3(1, 0, 0))));
        static const std::string reel[] = {"slot_reel_1", "slot_reel_2", "slot_reel_3"};
        for (int r = 0; r < 3; ++r)
            piece(s, reel[r], machine::kReel + glm::vec3(machine::kReelPitch * float(r - 1), 0, 0), glm::mat3(glm::rotate(glm::mat4(1.0f), m_angle[r], glm::vec3(1, 0, 0))));
        s.lamp(toShip({0, 1.25f, 0.22f}), glm::vec3(1.0f, 0.72f, 0.42f) * 0.5f, 1.2f);
        // The coins lie in the dark without these two (fathom_kit.json: jar_lamp, window_lamp).
        s.spot(toShip({0, 0.997f, 0.126f}), toShip({0, 0.03f, 0.10f}) - toShip({0, 0.997f, 0.126f}), kTube * 0.9f, 0.8f, 1.2f, 0.7f);
        s.spot(toShip({0, 0.955f, 0.260f}), toShip({0, 0.955f, 0.0f}) - toShip({0, 0.955f, 0.260f}), kTube * 0.35f, 0.6f, 1.2f, 0.7f);
    }

    void hud(Hud& h, const Night&) const override
    {
        const float x = h.width() * 0.5f;
        h.text(m_time >= 0.0f ? "..." : m_won > 0 ? "Pays " + dollars(m_won) : m_won == 0 ? "Nothing" : "High Tide Sevens", {x, 92.0f}, 44.0f, m_won > 0 ? Hud::kGold : Hud::kCream, redline::TextAlign::Center, Hud::Face::Deco);
        h.text(dollars(m_coin) + " a pull", {x, 985.0f}, 26.0f, Hud::kGold, redline::TextAlign::Center);
        h.keys({{"Space", "Pull"}, {"Wheel", "Coin"}, {"E", "Leave"}});
    }

private:
    static float angleOf(int stop) { return float(stop) * kTau / Slot::kStops; }
    Rng m_rng;
    std::array<int, 3> m_stops{};
    float m_angle[3] = {}, m_time = -1.0f, m_lever = 0.0f;
    int m_coin = 1, m_won = -1;
};

class PusherTable : public Table {
public:
    PusherTable(const hall::Spot& s, const Kit& k, const Props& p) : Table(s, k, p), m_game(1964, redline::assetPath("deck/data/pusher_start.txt")) { m_coins = m_game.coins(); }
    ~PusherTable() override
    {
        if (m_job.valid())
            m_job.wait();
    }
    const char* name() const override { return "Coin pusher"; }
    Seat seat() const override { return {{0.0f, 1.62f, 1.02f}, {0.0f, 0.98f, 0.22f}, 52.0f}; }

    void step(float dt, const glm::vec3& gravity, Night& night, bool playing) override
    {
        // 250 real coins cost a few milliseconds: they run beside the frame.
        if (m_job.valid()) {
            m_job.get();
            m_coins = m_game.coins();
            m_shelf = m_game.shelf();
            const int won = m_game.takeWon(), lost = m_game.takeLost(), clinks = m_game.takeClinks();
            if (won > 0 && m_put > 0) { // what fell before your first coin was someone else's
                night.collect(won * kCoin, 0);
                m_total += won * kCoin;
                night.sound("slots/coin_payout", toShip({0, 0.75f, 0.4f}), playing ? 1.0f : 0.5f);
            }
            (void)lost;
            if (clinks > 0)
                night.sound("coins/drop_metal", toShip(machine::kPusherBed), std::min(0.7f, 0.1f * float(clinks)));
        }
        if (!playing)
            return; // it only runs for whoever's at it
        if (m_drop) {
            if (m_game.drop(m_aim))
                night.sound("coins/drop_coins", toShip(machine::kPusherBed + glm::vec3(0, 0.3f, 0)), 0.6f);
            else
                night.cash += kCoin;
            m_drop = false;
        }
        const glm::vec3 g = turnToTable(gravity);
        m_job = std::async(std::launch::async, [this, dt, g] { m_game.step(dt, g); });
    }

    void play(const Hands& h, Night& night) override
    {
        m_aim = std::clamp(h.pointer.x * 1.8f, -1.0f, 1.0f);
        if (!h.click && !h.act)
            return;
        if (night.pay(kCoin)) {
            ++m_put;
            m_drop = true;
        } else
            night.say("You're out of silver dollars.");
    }

    void draw(const Stage& s) const override
    {
        piece(s, "pusher_cabinet");
        piece(s, "pusher_cabinet.shelf", machine::kPusherShelf + glm::vec3(0, 0, m_shelf));
        size_t n = 0;
        for (const Placed& c : m_coins) // one in three has been round a few pockets
            piece(s, n++ % 3 == 1 ? "pusher_coin_worn" : "pusher_coin", machine::kPusherBed + c.position, glm::mat3_cast(c.rotation));
        piece(s, "pusher_coin", machine::kPusherBed + glm::vec3(m_aim * CoinPusher::kHalfWidth * 0.8f, 0.34f, -0.13f), glm::mat3(glm::rotate(glm::mat4(1.0f), kPi * 0.5f, glm::vec3(1, 0, 0))));
        s.lamp(toShip(machine::kPusherBed + glm::vec3(0, 0.42f, 0.05f)), glm::vec3(1.0f, 0.86f, 0.62f) * 1.8f, 1.6f);
        s.spot(toShip({0, 0.64f, 0.225f}), toShip({0, 0.0f, 0.225f}) - toShip({0, 0.64f, 0.225f}), kTube * 0.5f, 0.7f, 1.2f, 0.7f); // tray_lamp
    }

    void hud(Hud& h, const Night&) const override
    {
        const float x = h.width() * 0.5f;
        h.text("High Tide", {x, 92.0f}, 44.0f, Hud::kCream, redline::TextAlign::Center, Hud::Face::Deco);
        h.text("In " + dollars(m_put * kCoin) + "   out " + dollars(m_total), {x, 132.0f}, 28.0f, m_total >= m_put * kCoin ? Hud::kGreen : Hud::kCream, redline::TextAlign::Center);
        h.keys({{"Mouse", "Aim"}, {"Click", "Drop a dollar"}, {"E", "Leave"}});
    }

private:
    static constexpr int kCoin = 1;
    CoinPusher m_game;
    std::vector<Placed> m_coins;
    std::future<void> m_job;
    float m_shelf = 0.0f, m_aim = 0.0f;
    int m_put = 0, m_total = 0;
    bool m_drop = false;
};
} // namespace

std::unique_ptr<Table> makeSlot(const hall::Spot& s, const Kit& k, const Props& p, uint64_t seed) { return std::make_unique<SlotTable>(s, k, p, seed); }
std::unique_ptr<Table> makePusher(const hall::Spot& s, const Kit& k, const Props& p) { return std::make_unique<PusherTable>(s, k, p); }

} // namespace deck
