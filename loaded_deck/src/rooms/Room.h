#pragma once
// A room ashore with a game on its floor. Each has its own frame: the floor by the
// door at y = 0, +x to the right and +z toward the player's side of the game.
#include "../Hud.h"
#include "../ship/Games.h"
#include "Kneel.h"

#include <redline/MeshBuilder.h>

namespace deck {
class Geo;
}

namespace deck::rooms {

// Yen for the game, dollars for the rest of the night: 360 to one until 1971.
struct Purse {
    static constexpr int kRate = 360;
    int loose = 0; // yen short of a dollar
    int yen(const Night& n) const { return n.cash * kRate + loose; }
    void set(Night& n, int yen)
    {
        n.cash = yen / kRate;
        loose = yen % kRate;
    }
};
std::string yenText(int amount); // "12,500 yen"

// The four wooden markers, by worth. Shared by both rooms.
inline constexpr int kMarker[] = {100, 500, 1000, 10000};
// Markers for `amount` in side-by-side piles, the first centred on p; yaw turns each where it lies.
void markers(const Stage& s, const Kit& kit, const glm::vec3& p, float yaw, int amount);
// Which marker is in your fingers: the wheel, or 1 to 4.
void chooseMarker(const Hands& h, int& marker, bool numbers = true);
void markerHud(Hud& h, int chosen, int most);

// Rush matting, painted in Rooms.cpp. Whole mats fill lo..hi (x, z), their cloth edges on.
void mats(Geo& g, glm::vec2 lo, glm::vec2 hi, float y);

// A lamp on its flex: swings when the room shakes.
struct Swing {
    glm::vec2 a{0.0f}, rate{0.0f};
    void step(float dt, const glm::vec3& shake, float length);
    glm::mat3 turn() const;
};

class Room {
public:
    explicit Room(const Kit& kit) : m_kit(kit) {}
    virtual ~Room() = default;
    struct Way { glm::vec3 feet; float yaw; }; // yaw as the walker's: 0 looks along -z
    virtual Way in() const = 0;                // where the door lets you in
    virtual void solid(redline::MeshBuilder& b) const = 0;
    virtual bool atMat(const glm::vec3& feet) const = 0;
    virtual const char* game() const = 0;
    virtual Table::Seat seat() const = 0;
    // Runs while you're in the room. playing: you're down at the game.
    virtual void step(float dt, Night& night, Purse& purse, bool playing) = 0;
    virtual void play(const Hands& h, Night& night, Purse& purse) = 0;
    virtual bool mayLeave() const = 0;
    virtual void leave(Night&, Purse&) {} // out of the door
    virtual void draw(const Stage& s, const People& people, const glm::vec3& eye, float seconds) const = 0;
    virtual void hud(Hud& h, const Night& night, const Purse& purse) const = 0;
    virtual glm::vec3 shake() const { return glm::vec3(0.0f); } // of your head now, metres
    // For pictures: the game played on by itself for so many seconds.
    virtual void show(float seconds, Night& night, Purse& purse) = 0;

protected:
    const redline::Mesh* mesh(const std::string& name) const
    {
        const auto& w = m_kit.whole(name);
        return w.empty() ? nullptr : w.front().mesh;
    }
    const Kit& m_kit;
};

std::unique_ptr<Room> makeDiceDen(const Kit& kit, uint64_t seed);
std::unique_ptr<Room> makeCardRoom(const Kit& kit, uint64_t seed);

} // namespace deck::rooms
