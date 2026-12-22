#pragma once
// The panel on the time car's dash: three rows of dates (where to, now, where
// it left last), the keypad that types them, the log of every time it has left
// before, the lamps and the priming lever. TimeCircuits (TimeCircuits.h) holds
// what it knows; this is where each thing sits and how it is shown and pressed.
//
// Months are letters on fourteen-segment displays, everything else numbers on
// seven, on a twelve-hour clock with its AM and PM lamps.

#include "timetravel/TimeCircuits.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace sandbox::timetravel {

// What one row of the dash reads, a space for every digit that is dark.
struct DashRow {
    std::string month = "   ", day = "  ", year = "    ", hour = "  ", minute = "  ";
    int half = -1; // 0 AM, 1 PM, -1 neither lamp
    bool colon = false;
};
DashRow dashRow(const Date& d);
DashRow dashRow(const std::string& typed, int half); // as far as it has been typed
DashRow destinationRow(const TimeCircuits& c);       // what is being typed, or picked from the log, or set
std::string dateText(const Date& d);                 // "NOV 05 1955 06:15 AM"

// Where it all is, car frame, metres (assets/cars/aeon/aeon.json).
struct TimePanelSpec {
    struct Field {
        glm::vec3 centre{0.0f};
        float width = 0.0f, height = 0.0f;
    };
    struct Row {
        glm::vec3 right{-1.0f, 0.0f, 0.0f}, up{0.0f, 1.0f, 0.0f};
        Field month, day, year, hour, minute, am, pm;
        std::array<Field, 2> colon;
    };
    struct Key {
        std::string name; // the mesh that moves
        glm::vec3 centre{0.0f}, right{-1.0f, 0.0f, 0.0f}, up{0.0f, 1.0f, 0.0f}, normal{0.0f, 0.0f, -1.0f};
        float width = 0.0f, height = 0.0f, travel = 0.0f;
    };
    struct Log {
        glm::vec3 centre{0.0f}, right{-1.0f, 0.0f, 0.0f}, up{0.0f, 1.0f, 0.0f};
        float width = 0.0f, height = 0.0f;
        int rows = 0;
    };
    std::array<Row, 3> rows;       // destination, present, departed
    std::vector<Key> keys;
    Log log;                       // rows 0: this car has none
    std::array<Field, 3> lamps;    // ready, fuel, error
    std::array<Field, 2> leverLamps; // beside the lever: at rest, primed
    glm::vec3 leverRight{-1.0f, 0.0f, 0.0f}, leverUp{0.0f, 0.0f, 1.0f};
    glm::vec3 eye{0.0f}, target{0.0f, 0.0f, 1.0f}; // leaning in to read it
    float fov = 58.0f;                             // up and down, degrees

    // One row's windows out of a plain rectangle: the dash as it was before it had any.
    static Row laidOut(const glm::vec3& centre, const glm::vec3& right, const glm::vec3& up, float width, float height);
};

class TimePanel {
public:
    void lay(const TimePanelSpec& spec); // where everything is
    void load();                         // its figures (needs the renderer)

    // A key goes down under a finger and comes back up.
    void press(const std::string& key);
    void update(float dt);
    float pressed(const std::string& key) const; // 0..1 of its travel
    void showError() { m_error = 1.6f; }

    // The key a line through the car meets (car frame), or null.
    const TimePanelSpec::Key* keyAt(const glm::vec3& from, const glm::vec3& along) const;

    // Everything lit on it. `place` the car, `near` whether to bother with the log.
    void draw(const TimeCircuits& c, const glm::mat3& car, const glm::vec3& place, bool near, std::vector<redline::MeshInstance>& out) const;

private:
    struct Glyphs { // one colour
        std::array<std::unique_ptr<redline::Mesh>, 10> digits;
        std::array<std::unique_ptr<redline::Mesh>, 36> letters; // A..Z, 0..9, on fourteen segments
        std::unique_ptr<redline::Mesh> digitDark, letterDark;   // every segment, unlit
        std::unique_ptr<redline::Mesh> dot, dotDark;            // a lamp 1 m square
    };
    std::array<Glyphs, 3> m_glyphs; // red, green, amber
    TimePanelSpec m_spec;
    std::vector<float> m_down; // seconds since each key was pressed
    float m_error = 0.0f, m_clock = 0.0f;
    bool m_ready = false;
};

} // namespace sandbox::timetravel
