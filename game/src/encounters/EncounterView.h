#pragma once
// Drawing the street events (encounters/Encounters.h): the dropped handbag,
// wallet or phone; the subtitles for what people shout until real recordings
// replace them; and the prompt for E (tap to help, hold for the dark option,
// with the hold filling a bar). No floating icons over anyone.

#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <glm/vec3.hpp>
#include <memory>
#include <string>
#include <vector>

namespace sandbox {
class Simulation;
}

namespace sandbox::encounters {

struct Spoken;

class EncounterView {
public:
    EncounterView();
    ~EncounterView();

    void draw(const Simulation& sim, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out) const;

    // The lines said this step (main passes takeLines() here after the audio has seen them).
    void heard(const std::vector<Spoken>& lines, const glm::vec3& listener);
    void notice(const std::string& text, float time);
    // `pad`: the gamepad was used last (shows its button).
    void drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const Simulation& sim, bool pad, bool hidden) const;

    bool subtitles = true;       // what people say, at the bottom (until it's recorded, and after)
    float hearing = 38.0f;       // metres: a shout carries twice as far
    size_t shownLines() const { return m_lines.size(); } // (checks)

private:
    struct Line {
        std::string who, text;
        float time = 0.0f;
        bool shout = false;
    };
    std::unique_ptr<redline::Mesh> m_handbag, m_wallet, m_phone;
    std::vector<Line> m_lines;
    std::string m_notice;
    float m_noticeTime = -100.0f;
};

} // namespace sandbox::encounters
