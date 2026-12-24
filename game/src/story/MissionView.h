#pragma once
// Missions on screen:
//
//   * the objective along the bottom when it changes, and a hint under it
//     ("Stop to pick up Roz", "Lose the cops");
//   * subtitles for the cast's lines (names in their own colours; "PHONE"
//     for calls);
//   * a timed choice in the middle of the screen: 1 / 2 / 3, with the time
//     running out under it;
//   * the mission's title as it starts, MISSION PASSED / MISSION FAILED,
//     and the retry prompt;
//   * cutscene bars and title cards, fades to black;
//   * markers in the world: a ring on the ground where you're going (a
//     column of light over it), an arrow over the car or person you want,
//     the start markers of missions you can play (with the giver's letter).
//
// The map's blips and the compass marks come from MissionSystem::blips()
// (main.cpp passes them on to map/MapUi and hud/Hud).

#include "story/Missions.h"

#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <glm/mat4x4.hpp>

namespace sandbox::ui {
class Captions;
}

namespace sandbox::story {

class MissionView {
public:
    // The HUD title font, then the menu's text font, in the same order as the
    // front end bakes them (so they share its image).
    void loadFonts();

    void draw(const MissionSystem& missions, redline::Renderer& renderer, glm::ivec2 size, const glm::mat4& viewProj,
              const glm::vec3& viewPos, float realTime, bool hidden, bool subtitles = true);

    static redline::Rgba speakerColour(int voice);

    // The game's one subtitle stack (ui/Captions.h): when set, spoken lines go
    // there (and its bottom is kept above the objective and the cutscene bar)
    // instead of being drawn here.
    ui::Captions* captions = nullptr;

private:
    void drawMarkers(const MissionSystem& missions, float W, float H, float u, const glm::mat4& viewProj,
                     const glm::vec3& viewPos, float t);
    void drawChoice(const ChoiceView& c, float W, float H, float u, float t);

    redline::OverlayCanvas m_canvas;
    bool m_ready = false;
    int m_text = 0; // the text font's index (0 if it didn't load)
};

} // namespace sandbox::story
