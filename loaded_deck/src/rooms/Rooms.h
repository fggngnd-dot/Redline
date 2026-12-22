#pragma once
// The rooms ashore: the dice den in a pier of the railway, and the card room over
// the lender's shop. Their doors, walking about in them and sitting down to play.
// docs/ROOMS.md says how to put them in the game.
#include "../ship/Aboard.h"
#include "../tokyo/City.h"
#include "Room.h"

namespace deck::rooms {

class Rooms {
public:
    using Way = Room::Way;
    // Before TextureLibrary::build.
    static void registerTextures(redline::TextureLibrary& lib);
    enum Which { Den, Cards, Parlour };
    static constexpr int kRooms = 3;

    // kit: tokyo_kit.gltf. lenderDoor, lenderOut: his house's door and which way it faces.
    Rooms(const Kit& kit, const People& people, const tokyo::City& city, const glm::vec3& lenderDoor, const glm::vec3& lenderOut, const glm::vec3& parlourDoor, const glm::vec3& parlourOut, uint64_t seed);

    // Outside. The key and what it does at a door you're standing at, or {}.
    std::pair<std::string, std::string> hint(const glm::vec3& feet, float hour) const;
    bool use(const glm::vec3& feet, const redline::Window& w, Night& night); // true: in you go
    glm::vec3 door(Which w) const { return m_doors[w].at; }
    glm::vec3 out(Which w) const { return m_doors[w].out; }

    // Inside.
    bool inside() const { return m_in >= 0; }
    bool update(float dt, const redline::Window& w, const Stage& ship, Night& night); // false once you've left
    Way ashore() const { return m_back; } // then: where you come out
    bool wantsPointer() const { return m_in >= 0 && m_sitting; }
    float dark() const { return m_dark; }
    Which which() const { return Which(m_in); }
    float walked() const { return m_bob; } // metres, all told
    glm::vec3 feet() const; // in the room's frame
    glm::vec3 wayOut() const { return m_rooms[m_in]->in().feet; }
    Eye draw(std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones, float seconds) const;
    void hud(Hud& hud, const Night& night) const;
    // The den's own front, seen from the street.
    void drawDoors(const glm::vec3& eye, float hour, float seconds, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const;

    void restart(uint64_t seed); // another night: back in the street, new hands

    // For pictures.
    void enter(Which w);
    void stand(const glm::vec3& feet, float yaw, float pitch); // in the room's frame
    void show(float seconds, Night& night);                    // sat down, so far into the game

private:
    struct Door { glm::vec3 at{0.0f}, out{0, 0, 1}; };
    Stage stage() const;
    bool atWayOut() const;
    void buildFront();

    const Kit& m_kit;
    const People& m_people;
    Door m_doors[kRooms];
    std::unique_ptr<Room> m_rooms[kRooms];
    std::unique_ptr<redline::Mesh> m_front, m_frontLit;
    redline::physics::PhysicsWorld m_physics;
    std::unique_ptr<redline::physics::CharacterController> m_feet;
    Purse m_purse;
    Way m_back{};
    int m_in = -1;
    bool m_sitting = false, m_leaving = false;
    float m_yaw = 0.0f, m_pitch = 0.0f, m_fall = 0.0f, m_bob = 0.0f, m_lean = 0.0f, m_dark = 0.0f;
    glm::vec2 m_window{1920, 1080};
};

} // namespace deck::rooms
