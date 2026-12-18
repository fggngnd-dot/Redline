#pragma once
// Seeing a traffic stop: the patrol car's dash cam (Midnight Club LA cuts to
// it when you pull over: the officer walking up, you deciding whether to take
// the ticket or floor it), the PULL OVER prompt, what the officer says, the
// citation card, and the record beside the stars (a warrant, fines owed).
//
// The dash cam looks like real in-car video: a wide lens on the dash behind
// the windscreen, washed-out colour and a dark rim, and the overlay such
// systems burn in (agency and unit, date and time, the cruiser's speed,
// lights and siren, REC).

#include <glm/vec3.hpp>
#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <string>

namespace sandbox {

class Simulation;

class TrafficStopView {
public:
    // The game's setting: cut to the dash cam when pulled over (C switches back and forth).
    bool dashCamAuto = true;

    // Each frame: C pressed (toggle), and the stop's state.
    void update(const Simulation& sim, bool togglePressed);
    // The dash cam is on screen now.
    bool showing(const Simulation& sim) const;
    // Where the dash cam is and what it looks at (false: no stop to film).
    bool camera(const Simulation& sim, float blend, glm::vec3& position, glm::vec3& target) const;
    // The look of in-car video (washed out, dark corners), on top of whatever else the screen shows.
    void screenEffects(redline::ScreenEffects& fx, float realTime) const;
    // The HUD: the dash cam's overlay, the prompt, the officer's words, the citation, the record.
    // `hours`: the time of day (for the timestamp); `day`: the game day.
    void drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const Simulation& sim, float realTime, float hours, int day,
                 bool hidden);

private:
    bool m_userOff = false;    // switched back to the normal camera with C during this stop
    float m_lastStart = -1.0f; // which stop m_userOff belongs to
    bool m_showing = false;
};

} // namespace sandbox
