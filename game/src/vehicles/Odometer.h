#pragma once
// The odometer on a car's speedometer dial: the miles it has done (Car::miles), as the car's own kind of
// readout would show them. Cars built before 2004 show rolling number drums (five whole miles and a white tenths
// drum, rolling over at 100,000 as theirs did), newer ones a lit seven-segment display that lights with the
// ignition. Both are Blender models (assets/models/dash/dash_kit.gltf, tools/blender/make_dash_kit.py): this only
// places the kit on the dial, turns each drum to its figure and picks the segments each figure lights.
//
// Where: on a handed-over car's speedometer (its "needle:speed" piece, NewSetCars.h), under the needle's pivot,
// facing the driver, sized to the dial (the gap to the rev counter's pivot, else a 5 cm dial). A car without a
// speedometer needle shows none.

#include "../CarModels.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <array>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace sandbox::vehicles {

enum class OdometerKind : uint8_t { Drums, Display };
// What a car of this model year has: drums before 2004, a display from then on (a car without a year: a display).
OdometerKind odometerKindFor(int modelYear);
// How far the front of that kind's odometer stands in front of the speedometer needle's pivot (toward the driver):
// proud of the dial's face, behind the needle.
float odometerFrontAhead(OdometerKind kind);
// And how far in front of it what shows stands (a drum's figures at the back of their curve, a display's glass),
// on a dial of `scale` (OdometerPlace::scale); and how many times the kit's own width it is drawn there.
float odometerReadoutAhead(OdometerKind kind, float scale);
float odometerWidthScale(OdometerKind kind, float scale);

// Where the odometer sits on a model's dial, in the car's frame (none: `found` false).
struct OdometerPlace {
    bool found = false;
    glm::vec3 centre{0.0f};     // the middle of its window
    glm::vec3 right{1, 0, 0}, up{0, 1, 0}, out{0, 0, -1}; // its axes (out = toward the driver)
    float scale = 1.0f;         // the kit is made for a 45 mm dial's radius
};
OdometerPlace odometerPlace(const CarModelData& model);

// The figures an odometer shows for `miles`: drums 5 whole + tenths (rolling over at 100,000), a display 6 whole
// (999,999 at most). Each as a figure 0..9 plus how far the drum has rolled on toward the next (0..1: only the
// tenths drum, and each drum whose lower ones are all at 9 and rolling, as a real odometer's carry).
struct OdometerFigures {
    std::array<int, 6> figure{};
    std::array<float, 6> roll{};
};
OdometerFigures odometerFigures(double miles, OdometerKind kind);
// Which of a seven-segment figure's bars are lit: bit 0 a (top), 1 b (top right), 2 c, 3 d (bottom), 4 e, 5 f, 6 g (middle).
uint8_t sevenSegments(int figure);

class OdometerView {
public:
    // Reads the kit (needs the graphics device). False if it can't be read: no odometers are drawn then.
    bool build(const std::string& path);
    bool loaded() const { return m_loaded; }
    // Adds the odometer of a car (the model at pos / rot, showing `miles`) to `out`, with the car's instance values
    // (its ignition lights the display). Nothing if the model has no speedometer needle.
    void draw(int model, const CarModelData& data, int modelYear, double miles, const glm::vec3& pos, const glm::mat3& rot,
              const glm::vec4& params, std::vector<redline::MeshInstance>& out);

private:
    const redline::Mesh* mesh(const char* node) const;
    std::unordered_map<std::string, std::unique_ptr<redline::Mesh>> m_meshes;
    std::unordered_map<int, OdometerPlace> m_places; // per model, found once
    bool m_loaded = false;
};

} // namespace sandbox::vehicles
