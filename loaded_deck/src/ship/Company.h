#pragma once
// Who's aboard tonight: the house's people at their posts and the guests, and
// how they take to you. Win and they gather, copy your bets and cheer; lose
// and the rail empties. The pit boss, the relief dealer, the girl with the
// whisky and the barman's book on the waves are here too. docs/ROOM.md.
#include "../People.h"
#include "Floor.h"
#include "Handwork.h"
#include "Hall.h"
#include "Regard.h"
#include "WaveBook.h"

namespace redline {
class Window;
}

namespace deck {

struct Cue;
struct Night;
class Hud;
class Props;
class Ship;

class Company {
public:
    explicit Company(uint64_t seed);

    // Where you are this frame. at: the table you're sitting at, into hall::spots(), or -1.
    struct You {
        glm::vec3 feet{0.0f}, eye{0.0f}; // ship frame; eye: over the table when you're seated
        float yaw = 0.0f;                // as Aboard turns: 0 looks forward (-z)
        int at = -1;
        bool below = false;
    };
    void update(float dt, const You& you, const Ship& ship, const redline::Window* window, Night& night); // window: the keys; null in tests
    void listen(const std::vector<Cue>& cues); // what the tables did this frame
    void draw(const Stage& s, const People& people, const Kit& kit, const Props& props, const glm::vec3& eye, float seconds, const glm::vec3& down) const;
    void hud(Hud& hud, const Night& night) const;

    // Something the barman's customers may let slip, once a drink has loosened them.
    void rumour(const std::string& line) { m_rumours.push_back(line); }
    float buzz() const { return m_regard.buzz(); }
    int watching() const;
    bool offering() const { return m_offer > 0.0f; } // she's at your elbow with a glass
    void hearOf(float buzz, int streak) // for pictures: the night so far
    {
        m_regard.set(buzz, streak);
        m_since = 0.0f;
        m_drinkWait = 6.0f;
    }
    void openBook(bool on) { m_book = on; }
    void others(std::vector<Floor::Disc> d) { m_others = std::move(d); } // people who aren't ours: go round them

    enum class Job { Post, Regular, Guest, Boss, Waitress, Dealer, Relief };
    struct Body {
        Person who;
        Job job = Job::Guest;
        int table = -1;                // whose rail they are at, or whose dealer
        glm::vec2 home{0.0f};          // a regular's own place
        Stance manner = Stance::Move;  // and how they stand there
        float homeYaw = 0.0f;
        std::vector<glm::vec2> way;    // still to walk; empty = standing
        size_t leg = 0;
        glm::vec2 goal{0.0f};          // where they will stand: nobody else takes it
        float goalYaw = 0.0f;
        float rest = 0.0f;             // before a guest wanders on
        float held = 0.0f;             // seconds somebody has been in the way
        int tries = 0;                 // at going round them
        bool watching = false;         // you, at table
        int stake = 0;                 // riding on your bet
        float restake = 0.0f;
        float cue = -1.0f, acting = 0.0f; // until they react, and for how long
        void (*react)(redline::physics::HumanoidPose&, float, float) = nullptr;
        Handwork work;                 // a dealer's hands
        bool seated() const { return who.stance == Stance::Sit; }
        bool walking() const { return leg < way.size(); }
    };
    const std::vector<Body>& bodies() const { return m_bodies; } // for the tests
    const Floor& floor() const { return m_floor; }

private:
    bool send(Body& b, glm::vec2 to, float yaw);
    bool taken(glm::vec2 p, const Body* but, float apart = Floor::kApart) const;
    bool takeSlot(Body& b, int thing, float beyond, float within = 6.0f);
    bool wander(Body& b); // false if they can't get out
    bool carrying(const Body& b) const { return b.job == Job::Waitress && (b.watching || (m_owed && glm::distance(glm::vec2(b.who.at.x, b.who.at.z), b.home) > 0.3f)); }
    void makeWay(glm::vec2 round);
    void walk(Body& b, float dt);
    void crowd(float dt, Night& night);
    void house(float dt, Night& night, const redline::Window* window);
    void bar(float dt, const Ship& ship, const redline::Window* window, Night& night);
    void hear(int gain, Night& night);
    void act(Body& b, float dt);
    void swapDealer(Night& night);
    Body* find(Job job);
    glm::vec2 stage() const { return {m_you.eye.x, m_you.eye.z}; }

    std::vector<Body> m_bodies;
    std::vector<Floor::Disc> m_others;
    Floor m_floor;
    Regard m_regard;
    WaveBook m_waves;
    Rng m_rng;
    You m_you;
    int m_wasAt = -1, m_lastTable = -1, m_won = 0, m_lost = 0;
    float m_think = 0.0f, m_since = 1e3f, m_seated = 0.0f; // since the last bet settled; at this table
    int m_swapSide = 0; // where the relief last waited and was in the way
    float m_bossFor = 0.0f, m_swapWait = 90.0f, m_drinkWait = 45.0f, m_offer = -1.0f;
    bool m_owed = false; // a whisky's on its way: she keeps trying, betting or not
    int m_swap = 0; // the relief: 0 waiting, 1 walking over, 2 the old one leaves, 3 stepping in
    int m_swapping = -1;
    float m_showing = -1.0f; // the old dealer's empty hands, before they walk
    bool m_book = false, m_atBar = false;
    std::vector<std::string> m_rumours;
    size_t m_rumour = 0;
    float m_roll = 0.0f, m_away = 0.0f; // as the needle shows it; seconds since you got up
    int m_bell = -1;
    mutable std::unique_ptr<redline::Mesh> m_hands[2], m_bellMesh, m_bracket, m_tray, m_stick;
};

} // namespace deck
