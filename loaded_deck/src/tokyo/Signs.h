#pragma once
// Tokyo's neon, September 1964: invented shops and companies, lettered in kana
// and kanji bent from single tubes, with pictures that move.
//
// The signs are data: assets/data/signs.txt (what each says and how it's laid
// out), sign_motifs.txt (the pictures) and kanjivg_strokes.txt (the lettering).
//
// Sign space: metres, +X the reading direction, +Y up, facing +Z.
//   Fascia, Window, Rooftop: the origin is the middle of the sign's back. A
//     rooftop sign's back is the back of its steel frame; its legs reach
//     kRooftopLegs below the sign's bottom edge, to stand on the roof.
//   Blade: the origin is the middle of the case. It reads from both sides and is
//     held on its -X side, with the wall at x = -size.x / 2 - kBladeGap.
#include <redline/MeshBuilder.h>
#include <redline/Neon.h>

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace deck::tokyo {

enum class SignShape : uint8_t { Fascia, Blade, Rooftop, Window };

struct SignEntry {
    std::string id;         // "conch_beer"; everyday signs (sake, open for business) start with "w_"
    std::string japanese, reading, english;
    SignShape shape = SignShape::Fascia;
    glm::vec2 size{1.0f};   // metres, width and height
    uint32_t districts = 0; // a bit for each: 0 Ginza, 1 Yurakucho and Marunouchi, 2 Shimbashi,
                            // 3 Tsukiji, 4 Shiba, 5 Harumi and the docks, 6 elsewhere
    float weight = 1.0f;    // how common; 0 = placed by hand (the ship's own signs)
};

constexpr float kRooftopLegs = 1.5f;
constexpr float kBladeGap = 0.25f;

// Every sign. Loads the data the first time it's asked for (from any thread).
const std::vector<SignEntry>& signCatalogue();
// The entry called `id`, or null.
const SignEntry* findSign(const std::string& id);
// Reads the data from another folder. Only before anything else here is used.
void setSignFolder(const std::string& folder);
// What's wrong with the data (a missing character, an unknown picture); empty when all is well.
const std::vector<std::string>& signProblems();

// The lit part: glass and bulbs, with its hours, its animation and its worn-out
// tubes. The seed picks the colours, the wear and where the animation starts.
// transform is left as the identity. For a blade this is the front face only.
redline::neon::Sign buildSign(const SignEntry& entry, uint32_t seed);
// The same, put in the world: one Sign, or two for a blade (one a side).
std::vector<redline::neon::Sign> placeSign(const SignEntry& entry, uint32_t seed, const glm::mat4& place);
// The part that isn't lit, to go in the building's mesh: sheet-metal case, painted
// letters behind the glass, brackets, and a rooftop sign's steel frame.
void addSignBody(redline::MeshBuilder& out, const SignEntry& entry, const glm::mat4& place, bool letters = true);
// From the back to the front of the case (the glass stands about 7 cm further out).
float signDepth(const SignEntry& entry);

// Polylines that write `utf8` with characters `height` metres tall, from the
// bottom left of the text at the origin, on z = 0. Vertical text reads downwards.
std::vector<std::vector<glm::vec3>> strokeJapanese(const std::string& utf8, float height, bool vertical,
                                                   glm::vec2* sizeOut = nullptr);

} // namespace deck::tokyo
