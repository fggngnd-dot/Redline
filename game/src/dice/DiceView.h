#pragma once
// Drawing the dice games (dice/DiceSystem.h): the dice, the money on the
// ground and in people's hands, the stoops, the camera over the pit, and the
// HUD for Teo's place in a game.

#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace redline {
class TextureLibrary;
}

namespace sandbox {
class Simulation;
}

namespace sandbox::dice {

// The banknotes' artwork, lettered into a texture sheet (call before the library is built).
void registerDiceArt(redline::TextureLibrary& library);

// The die mesh (17 mm, faces as DicePhysics has them): for the bar games (activities/BarDiceView).
redline::MeshData barDieMesh();

class DiceView {
public:
    DiceView();
    ~DiceView();

    void draw(const Simulation& sim, float blend, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out);

    // The camera over the pit while Teo's in a game (eases in, follows the dice). False: the normal camera.
    bool camera(const Simulation& sim, float blend, float dt, glm::vec3& position, glm::vec3& lookAt, float& fovY);
    bool ownCamera = true; // C: the normal camera instead

    // Collects what the games had to say (money goes to whoever called takeEvents).
    void notice(const std::string& text, float time);
    void update(Simulation& sim, const glm::vec3& listener);
    // `pad`: the gamepad was used last (shows its buttons).
    void drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const Simulation& sim, int wallet, bool pad, bool hidden) const;

    float diceDistance = 45.0f, moneyDistance = 70.0f;

private:
    struct Line {
        std::string who, text;
        float time = 0.0f;
    };
    void notes(const glm::vec3& at, const glm::mat3& turn, int amount, uint32_t seed, float spread, std::vector<redline::MeshInstance>& out) const;

    std::unique_ptr<redline::Mesh> m_die, m_stoop, m_wad;
    std::array<std::array<std::unique_ptr<redline::Mesh>, 3>, 3> m_note; // by denomination, how it lies
    std::vector<Line> m_lines;
    std::string m_notice;
    float m_noticeTime = -100.0f;
    glm::vec3 m_camAt{0.0f}, m_camLook{0.0f}; // in pit space
    float m_camFov = 55.0f;
    uint32_t m_camGame = 0;
};

} // namespace sandbox::dice
