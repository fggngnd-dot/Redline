#pragma once
// What you see of hand-to-hand fighting: the knives, bats and pistols in
// brawlers' hands, weapons lying where they were dropped, and the HUD: the
// style you fight in and your stamina, the key prompt (shove, grab, slam
// into the wall), a combo or finisher's name when it lands, the meter in a
// fight over a gun, a marker over whoever you're squared up to, and what
// people shout (as subtitles).

#include <glm/mat4x4.hpp>
#include <memory>
#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>
#include <array>
#include <string>
#include <vector>

namespace sandbox {
class Simulation;
}

namespace sandbox::ui {
class Captions;
}

namespace sandbox::fight {

class FightView {
public:
    FightView();
    ~FightView();
    void loadHud();
    void draw(const Simulation& sim, float blend, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out);
    // The game's one subtitle stack (ui/Captions.h): when set, shouts go there instead of being drawn here.
    ui::Captions* captions = nullptr;
    // Call once a frame (takes the sim's barks).
    void drawHud(Simulation& sim, redline::Renderer& renderer, glm::ivec2 size, const glm::mat4& viewProj, bool hidden);

    // Wasted: "watch the aftermath" prompt, and the fade to black and back at the hospital. Draw it last.
    void drawCurtain(const Simulation& sim, redline::Renderer& renderer, glm::ivec2 size, const std::string& wakeKey);
    // The whole screen black at `alpha` (a teleport loading in), with a word low in the middle if one is given.
    void drawBlack(redline::Renderer& renderer, glm::ivec2 size, float alpha, const std::string& word);

private:
    struct Shout {
        uint32_t who = 0;
        std::string line;
        float time = 0.0f;
    };
    std::array<std::unique_ptr<redline::Mesh>, 9> m_weapons; // by combat::WeaponId
    std::array<glm::vec3, 9> m_muzzles{};
    std::unique_ptr<redline::Mesh> m_flash;
    redline::OverlayCanvas m_hud;
    bool m_hudReady = false;
    std::vector<Shout> m_shouts;
};

} // namespace sandbox::fight
