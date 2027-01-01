#pragma once
// Drawing crime scenes (living city L6, investigation/Cases.h CrimeScene): the yellow
// "POLICE LINE DO NOT CROSS" tape strung round the scene at waist height between posts
// (sagging between them and fluttering in the wind), and numbered yellow evidence tents
// on the ground where the casings fell and where someone lay.
#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <memory>
#include <vector>

namespace sandbox {
class Simulation;
}

namespace sandbox::investigation {

class SceneView {
public:
    SceneView();
    ~SceneView();
    void draw(const Simulation& sim, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out);
    // Memorials where people died (memory/Revenge.h, living city L7): prayer candles in tall
    // glass jars (lit, flickering, with a warm glow at night), bunches of flowers in cellophane,
    // a framed photo propped against the wall, cards, a teddy bear and a couple of foil balloons
    // on strings. `lights` (may be null) gets one small candle glow per memorial nearby.
    void drawMemorials(const Simulation& sim, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out,
                       std::vector<redline::LocalLight>* lights);
    float drawDistance = 160.0f;

private:
    void buildMemorialPieces();
    std::unique_ptr<redline::Mesh> m_tape;      // a unit length of tape along +Z
    std::unique_ptr<redline::Mesh> m_post;      // a stake the tape's tied to
    std::unique_ptr<redline::Mesh> m_tents[9];  // evidence tents numbered 1..9
    // Memorial pieces.
    std::unique_ptr<redline::Mesh> m_candle[4]; // prayer candles: clear, red, amber, blue-glass jars
    std::unique_ptr<redline::Mesh> m_flame;     // one flame (scaled to flicker)
    std::unique_ptr<redline::Mesh> m_bouquet[4];
    std::unique_ptr<redline::Mesh> m_photo;     // framed photo on a little easel back
    std::unique_ptr<redline::Mesh> m_card;      // a folded card
    std::unique_ptr<redline::Mesh> m_teddy;
    std::unique_ptr<redline::Mesh> m_balloon[3];// foil hearts and a star-ish round one
    std::unique_ptr<redline::Mesh> m_string;    // unit-length ribbon along +Y
};

} // namespace sandbox::investigation
