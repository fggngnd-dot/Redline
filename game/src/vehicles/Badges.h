#pragma once
// Every make's badges: nose and tail badges by era, wheel centre caps and horn buttons, and model
// lettering. Drawn in code by tools/badges (one mark per make, restyled for each era it was on
// sale) and committed as one pack per make in assets/cars/badges/<make>.badges.
//
// Each mesh is in badge units: centred, 1 unit wide, x right, y up, z out of the surface it sits
// on (z = 0 its back). append() scales and turns it onto a car. Materials are the cars' own: Plain
// enamel and plastic, Metal chrome/gold/copper (roughness in uv.x), Emissive for lit EV badges,
// Paint where a badge takes the body colour.

#include <redline/Mesh.h>

#include <glm/vec3.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace sandbox::badges {

enum class Kind {
    Nose, // the make's badge for the car's era (same as Tail)
    Tail,
    Cap,  // round wheel centre cap
    Hub,  // steering-wheel horn button (the cap's disc)
    Word, // model lettering: give the text
};

// "classic" (before 1946), "chrome" (to 1969), "plastic" (to 1989), "jewel" (to 2014), "flat".
const char* eraOf(int year);

// The mesh in badge units, or nullptr if the make, an era near the year, or the lettering isn't
// there. Lettering matches the text (any case) at the year nearest the one asked for.
const redline::MeshData* mesh(std::string_view make, int year, Kind kind, std::string_view text = {});

// Adds a badge to dst: its back at centre, facing along normal, turned so `up` is up on it, and
// `width` metres across. Paint parts take `paint` (sRGB). False (nothing added) if there's none.
bool append(redline::MeshData& dst, std::string_view make, int year, Kind kind, const glm::vec3& centre,
            const glm::vec3& normal, const glm::vec3& up, float width, std::string_view text = {},
            const glm::vec3& paint = glm::vec3(1.0f));

// The makes with a pack on disk (slugs, sorted), and the mesh names in one make's pack.
std::vector<std::string> makes();
std::vector<std::string> names(std::string_view make);

} // namespace sandbox::badges
