#pragma once
// The five regulars loose in the Fathom Club. Until ten they play the hall's own tables with
// their own money: chips go down on the same felt as yours and the same ball decides. From ten
// to four they're at the Captain's (StudTable.cpp). Stand one a drink and they talk. docs/RIVALS.md.
#include "../Habits.h"
#include "Cabin.h"
#include "Company.h"
#include "Figures.h"
#include "Games.h"

namespace deck {

class Rivals {
public:
    Rivals(const Props& props, uint64_t seed);

    // Where you are this frame. at: as Company::You; inCabin: you're through the Captain's door.
    struct You { glm::vec3 feet{0.0f}, eye{0.0f}; float yaw = 0.0f; int at = -1; bool inCabin = false, below = false; };
    // act: T, a drink or a word. lend: Y, the heir's money, either way.
    void update(float dt, const You& you, const std::vector<std::unique_ptr<Table>>& tables, const Company& company, bool act, bool lend, Night& night);
    void draw(const Stage& s, const std::vector<std::unique_ptr<Table>>& tables, const glm::vec3& eye, float seconds, const glm::vec3& down) const; // the hall
    bool hud(Hud& h, const Night& night) const; // true if it used the row of keys

    // Room taken up on the hall's floor, for the crowd to go round.
    std::vector<Floor::Disc> discs() const;

    // For the Captain's table.
    Habits& habits() { return m_habits; }
    const Habits& habits() const { return m_habits; }
    const Figures& figures() const { return m_figures; }
    bool atCaptains(Rival r) const { return m_body[size_t(r)].state == State::Cabin && !m_habits.of(r).gone; }
    bool youAreIn() const { return m_you.inCabin; }
    void set(Rival r, float hour); // for pictures and tests

private:
    enum class State { Play, Walk, Rest, ToCabin, Leave, Cabin, Gone };
    struct Body {
        Figure f;
        State state = State::Rest, then = State::Rest;
        std::vector<glm::vec2> way;
        size_t leg = 0;
        glm::vec2 goal{0.0f};
        float goalYaw = 0.0f, wait = 0.0f, held = 0.0f; // to the next thing; blocked for
        float play = 0.0f;     // left at the table before a break
        int seen = -1;         // the last result they know of
        float glad = 0.0f;     // -1 .. 1, fading
        float talk = 0.0f;
        glm::vec2 bet{0.0f};   // where the hand is going, hall floor
        float reach = 0.0f;    // the hand on its way there: counts down from 1
    };
    void walk(Body& b, float dt);
    void settle(size_t i, Night& night);
    void play(size_t i, Table& t, Night& night);
    void cards(Body& b, float dt, Night& night);
    void speak(size_t i, bool act, bool lend, Night& night);
    bool send(size_t i, glm::vec2 to, float yaw);
    bool freeAt(glm::vec2 p, size_t but, float apart) const;
    bool findPlace(size_t i, int thing);
    void depart(size_t i);

    const Props& m_props;
    Habits m_habits;
    Figures m_figures;
    std::array<Body, kGamblers> m_body;
    std::vector<Floor::Disc> m_people; // everybody else on the floor
    const Floor* m_floor = nullptr;
    You m_you;
    Rng m_rng;
    float m_hour = -1.0f;
    int m_near = -1;          // who you could talk to
    float m_cardWait = 3.0f;  // the sharp's table
    bool m_cardsOut = false, m_up = false, m_ready = false;
};

} // namespace deck
