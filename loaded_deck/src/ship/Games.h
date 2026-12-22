#pragma once
// The Fathom Club's tables and machines as you play them: where you sit, what
// a click on the felt does, and everything that moves.
#include "../Hud.h"
#include "../Layout.h"
#include "../TableDice.h"
#include "Hall.h"

#include <future>
#include <memory>
#include <string>
#include <vector>

namespace deck {

// A recorded sound to play: "group/name", at a place in the ship's frame.
struct Cue {
    std::string sound;
    glm::vec3 at{0.0f};
    float gain = 1.0f;
};

// The player's night: money, trouble, and what's in the air.
struct Night {
    explicit Night(uint64_t seed) : rng(seed) {}
    int cash = 200, debt = 25000;
    float hour = 18.0f;
    float heat = 0.0f;  // 0..100: at 100 the house has had enough of you
    float drunk = 0.0f; // 0..1
    int chip = 1;       // which denomination a click puts down
    int won = 0, lost = 0;
    bool key = false;       // to the crew door
    float barredUntil = 0.0f; // the launch won't take you before this
    int thrownOut = 0;
    Rng rng;
    std::vector<Cue> cues;
    std::string note; // one line across the bottom
    float noteFor = 0.0f;

    int tableMax() const { return hour < 21.0f ? 200 : hour < 24.0f ? 1000 : hour < 27.0f ? 5000 : 10000; }
    void say(const std::string& text, float seconds = 4.0f) { note = text; noteFor = seconds; }
    void sound(const std::string& name, const glm::vec3& at, float gain = 1.0f) { cues.push_back({name, at, gain}); }
    bool pay(int amount) // out of your pocket
    {
        if (amount > cash)
            return false;
        cash -= amount;
        return true;
    }
    // Money back over the table; stake is what was risked for it.
    void collect(int amount, int stake);
};

// What the player is doing with the mouse and keys while seated.
struct Hands {
    glm::vec3 eye{0.0f}, ray{0, 0, -1}; // the pointer, ship frame
    bool click = false, rightClick = false, act = false, actHeld = false, actUp = false; // act: Space
    bool again = false, tapBall = false, tapZero = false;                               // R, F, G
    bool key[4] = {};                                                                    // 1 to 4
    float scroll = 0.0f;
    glm::vec2 pointer{0.0f}; // -1..1 across the screen
};

// Small things made here: chips, cards, dice, coins, the ball, felt prints.
class Props {
public:
    Props();
    const redline::Mesh* chip(int denomIndex) const { return m_chips[size_t(denomIndex)].get(); }
    const redline::Mesh* card(int index) const { return m_cards[size_t(index)].get(); }
    const redline::Mesh *die, *ball, *puck[2], *ring;
    const redline::Mesh* crapsFelt;
    // A pile of chips worth `amount` standing on p.
    void stack(const Stage& s, const glm::vec3& p, const glm::mat3& r, int amount) const;

private:
    const redline::Mesh* keep(redline::MeshData& d);
    std::vector<std::unique_ptr<redline::Mesh>> m_all, m_chips, m_cards;
};

class Table {
public:
    Table(const hall::Spot& spot, const Kit& kit, const Props& props) : m_spot(spot), m_turn(yawed(spot.yaw)), m_kit(kit), m_props(props) {}
    virtual ~Table() = default;
    struct Seat { glm::vec3 eye, look; float fov; };
    virtual const char* name() const = 0;
    virtual Seat seat() const = 0; // table frame
    // Runs whether or not anyone's there. gravity: ship frame.
    virtual void step(float dt, const glm::vec3& gravity, Night& night, bool playing) = 0;
    virtual void play(const Hands&, Night&) {}
    virtual void draw(const Stage& s) const = 0;
    virtual void hud(Hud&, const Night&) const {}
    virtual bool mayLeave() const { return true; }

    // What the table last called, for the others playing at it.
    struct Call {
        int serial = 0;      // counts the results
        int a = -1, b = 0;   // roulette: the number; craps: the two dice
        int point = 0;       // craps: the point it stands at now
        bool open = false;   // bets may go down
    };
    virtual Call called() const { return {}; }
    virtual bool shoot(Night&) { return false; } // craps: somebody else throws, if you've nothing riding

    const hall::Spot& spot() const { return m_spot; }
    glm::vec3 toShip(const glm::vec3& p) const { return m_turn * p + m_spot.at; }
    glm::vec3 toTable(const glm::vec3& p) const { return glm::transpose(m_turn) * (p - m_spot.at); }
    glm::vec3 turnToTable(const glm::vec3& v) const { return glm::transpose(m_turn) * v; }

protected:
    // Where the pointer meets the felt at height y (table frame x, z).
    bool pointAt(const Hands& h, float y, glm::vec2& out) const;
    void put(const Stage& s, const redline::Mesh* m, const glm::vec3& p, const glm::mat3& r = glm::mat3(1.0f)) const { s.put(m, toShip(p), m_turn * r); }
    void piece(const Stage& s, const std::string& name, const glm::vec3& p = glm::vec3(0.0f), const glm::mat3& r = glm::mat3(1.0f)) const { putKit(s, m_kit, name, toShip(p), m_turn * r); }
    void pile(const Stage& s, const glm::vec3& p, int amount) const { m_props.stack(s, toShip(p), m_turn, amount); }
    static void chooseChip(const Hands& h, Night& night);

    hall::Spot m_spot;
    glm::mat3 m_turn;
    const Kit& m_kit;
    const Props& m_props;
};

std::unique_ptr<Table> makeRoulette(const hall::Spot&, const Kit&, const Props&);
std::unique_ptr<Table> makeCraps(const hall::Spot&, const Kit&, const Props&);
std::unique_ptr<Table> makeBlackjack(const hall::Spot&, const Kit&, const Props&, uint64_t seed);
std::unique_ptr<Table> makeSlot(const hall::Spot&, const Kit&, const Props&, uint64_t seed);
std::unique_ptr<Table> makePusher(const hall::Spot&, const Kit&, const Props&);
class Rivals;
std::unique_ptr<Table> makeStud(const hall::Spot&, const Kit&, const Props&, Rivals&, uint64_t seed);

} // namespace deck
