#pragma once
// The vehicle customization menu, drawn over the neon room (showroom/NeonRoom.h):
// the vehicle parked among the neon frames, a list down the left, the camera
// moving in on whatever the page changes. Every row previews live as it's
// highlighted; Enter keeps it, Back puts the page back as it was.
//
// The pages are what a vehicle really has today: paint colour, metallic or
// solid, wear, grime, the lights. Redline Customs (the shops thread: parts,
// performance, wheels, wraps, prices) adds its pages to the same menu, and
// other vehicle classes (bikes, boats, aircraft) theirs, on the same room.
#include <glm/glm.hpp>

#include <string>
#include <vector>

namespace redline {
class OverlayCanvas;
}

namespace sandbox {
struct Car;
struct CarDesign;
struct CarModelData;
} // namespace sandbox

namespace sandbox::showroom {

class NeonRoom;

class CustomizeMenu {
public:
    struct Input {
        bool up = false, down = false, left = false, right = false;
        bool confirm = false, back = false;
        glm::vec2 orbit{0.0f}; // radians this frame (mouse drag, right stick, Q / E)
        float zoom = 0.0f;     // + in, - out (wheel, triggers)
        bool resetView = false;
    };
    enum class Result { None, Closed };

    // Opens on the top list for `car` (the player's): remembers how it looked to put it back on a Back.
    void open(const Car& car, NeonRoom& room);
    void close() { m_open = false; }
    bool isOpen() const { return m_open; }
    uint32_t carId() const { return m_carId; }

    Result handle(const Input& in, Car& car, const CarModelData& model, NeonRoom& room);
    void draw(redline::OverlayCanvas& canvas, glm::ivec2 screen, float scale, int titleFont, int textFont, const Car& car,
              const CarDesign& design) const;

    // Tests and shots: jump to a page and row (as if chosen by hand; rows preview).
    void go(int page, int row, Car& car, const CarModelData& model, NeonRoom& room);
    int page() const { return m_page; }
    int row() const { return m_row; }

    // The paint chart (names and linear colours), shared with the tests.
    struct Chip {
        const char* name;
        glm::vec3 linear;
    };
    static const std::vector<Chip>& paintChart();

private:
    struct Look { // what a Back restores
        glm::vec3 paint{1.0f};
        bool metallic = false;
        int age = 0;
        float dirt = 0.0f;
        bool headlights = false;
    };
    static Look lookOf(const Car& car);
    static void apply(const Look& l, Car& car);
    std::vector<std::string> rows(int page, const Car& car) const;
    int current(int page, const Look& look) const; // the row that matches a look
    void preview(int page, int row, Car& car);
    void aim(int page, const CarModelData& model, NeonRoom& room);

    bool m_open = false;
    uint32_t m_carId = 0;
    int m_page = -1; // -1 = the top list
    int m_row = 0, m_topRow = 0;
    Look m_pageStart;
    std::string m_note; // "Kept: Lakefront Teal"
    float m_noteTime = 0.0f;
};

} // namespace sandbox::showroom
