#pragma once
// Who you meet on the street tonight (docs/STREET-LIFE.md): the guitarist, the
// flower seller, the fire watch, the noodle rider, two lost tourists, two
// office workers on the way home, the Ivy kids; cats, rats, and one calico.
// The timetable says when most of them are out; here is what they do there,
// what they make of you and of the rain, and what they say.
#include "../Timetable.h"
#include "Beasts.h"
#include "Cast.h"
#include "Network.h"

#include <functional>
#include <deque>
#include <map>

namespace deck {
struct Night;
}
namespace deck {
class Sound;
}

namespace deck::tokyo {

// Something to hear, for the sound to play (nothing here makes any).
struct StreetCue {
    enum class Kind : uint8_t { Clappers, Call, Bell, Trays, Meow, Rats, Voice } kind = Kind::Voice;
    glm::vec3 at{0.0f};
    std::string line; // Voice: the Japanese, or the English where that's what is spoken
};

class StreetLife {
public:
    StreetLife(const City& city, const Network& net, uint64_t seed);
    static void registerTextures(redline::TextureLibrary& lib); // before TextureLibrary::build
    bool load(); // bodies, animals and lines; a few seconds on all cores
    void upload();

    struct You {
        glm::vec3 feet{0.0f};
        glm::vec2 velocity{0.0f};
        bool onFoot = true;
    };
    // A moment ashore. `tonight` is kept up to the hour by whoever owns it.
    void update(float dt, const You& you, float hour, float seconds, float rain, const Tonight& tonight, Night& night);
    // What E would do here, "" if nothing; and doing it.
    const std::string& offer() const { return m_offer; }
    void act(Tonight& tonight, Night& night);
    void again(); // another night, from the top
    // Plays what happened, and the guitar. Between Sound's begin() and end(); it empties the cues.
    void sound(Sound& s);

    void draw(const glm::vec3& eye, const glm::vec3& ahead, float seconds, float nightLights, std::vector<redline::MeshInstance>& out,
              std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const;
    // Anyone in the road, for the traffic to brake for.
    const std::vector<glm::vec2>& inTheRoad() const { return m_inRoad; }

    // What the wind does to one of them, each moment, if anything is set (Gale::carry).
    std::function<void(Actor&, float dt)> wind;

    // Since the last update.
    std::vector<StreetCue> cues;
    // Where the guitarist is playing, or null.
    const glm::vec3* music() const { return m_playing ? &m_music : nullptr; }

    // The calico: fed, she's yours, and may turn up on the ship.
    bool calicoFollows() const { return m_fed; }
    void drawCalico(const Stage& s, const glm::vec3& at, float yaw, const glm::vec3& eye, float seconds) const; // sitting there

    // One line on who is out and where, for the log.
    std::string roll() const;

private:
    enum class Kind : uint8_t { Guitar, Flowers, Watch, Rider, Tourists, Drunks, Kids };
    struct Way {
        std::vector<glm::vec2> points;
        std::vector<float> along;
        float length() const { return along.empty() ? 0.0f : along.back(); }
        glm::vec2 at(float s, glm::vec2* dir = nullptr) const;
    };
    struct One {
        Actor a;
        glm::vec2 post{0.0f}; // the kids: where they stand
        float face = 0.0f, ground = kPave;
    };
    struct Party {
        Kind kind = Kind::Guitar;
        int entry = -1; // of the timetable
        std::vector<One> who;
        Way way;
        float s = 0.0f, dir = 1.0f;
        float stay = 0.0f, stop = 40.0f; // seconds left at this stop; metres to the next
        float quiet = 6.0f;              // seconds until they may speak again
        float beat = 0.0f;               // the clappers; whose turn it is to talk
        float fright = 0.0f, block = 0.0f, song = 0.0f;
        bool met = false, paid = false;
        bool over = false;    // been to the end once
        bool spilled = false; // the trays; or a kid the police kept hold of
        bool gone = false;    // the kids, for good
    };
    struct Officer {
        Actor who;
        float s = 0.0f, side = 0.0f; // along m_beat, and beside it
    };
    struct Stray {
        Beasts::Cat cat;
        int arc = -1;
        glm::vec2 run{0.0f};
        float fled = 0.0f;
    };
    struct Scurry {
        Beasts::Rat rat;
        glm::vec2 from{0.0f}, dir{0.0f};
        float s = 0.0f, far = 20.0f;
    };

    Way route(const std::vector<glm::vec2>& places, bool wheels) const;
    void begin(Kind kind, int entry, const std::vector<glm::vec2>& places, float late);
    void stroll(Party& p, float dt, float haste) const;
    void place(Party& p, float dt, bool snap);
    void walk(One& o, const glm::vec2& to, float face, float most, float dt, bool snap);
    void ride(Party& p, float dt, bool snap);
    void kids(Party& p, float dt, const You& you, float rain, float hour, const Tonight& tonight, Night& night);
    void delivery(Party& p, float dt, const You& you, float rain, const Tonight& tonight, Night& night);
    void strollers(Party& p, float dt, const You& you, float seconds, float rain, Night& night);
    void calico(float dt, const You& you);
    void strays(float dt, const You& you, float rain);
    void rats(float dt, const glm::vec2& here, bool many, bool few);
    void watchYou(Beasts::Cat& c, const glm::vec2& here, float reach) const;
    std::string gossip(const Tonight& tonight, const std::string& teller);
    // Says it, on screen and in the air; false if someone is still speaking.
    bool speak(Night& night, const std::string& key, const glm::vec3& at, bool answer = false, const std::string& news = "");
    float groundY(const glm::vec2& p) const;

    const City& m_city;
    const Network& m_net;
    Rng m_rng;
    Cast m_cast;
    Beasts m_beasts;
    struct Line {
        std::string spoken, shown;
    };
    std::map<std::string, std::vector<Line>> m_lines;
    std::map<std::string, size_t> m_said;
    std::vector<std::string> m_told; // news you've had
    std::vector<Party> m_parties;
    std::vector<int> m_begun; // timetable entries already on the street, or done
    std::vector<Officer> m_police;
    Way m_beat; // the way they come, from the kids' corner outward
    std::vector<std::pair<glm::vec3, float>> m_spills;
    std::vector<glm::vec2> m_inRoad;
    std::string m_offer;
    int m_with = -1; // the party the offer is about; -2 the calico
    float m_hush = 0.0f, m_look = 0.0f;
    glm::vec2 m_here{0.0f}; // you
    bool m_playing = false, m_flowers = false, m_sushi = false, m_tourists = false, m_drunks = false;
    glm::vec3 m_music{0.0f};
    // Animals.
    std::vector<Stray> m_strays;
    std::vector<Scurry> m_rats;
    float m_drain = 4.0f;
    Beasts::Cat m_calico;
    glm::vec2 m_home{0.0f};
    std::deque<glm::vec2> m_trail; // where you've walked
    glm::vec3 m_dish{0.0f};
    float m_eating = 0.0f, m_sat = 0.0f;
    bool m_fed = false;
};

} // namespace deck::tokyo
