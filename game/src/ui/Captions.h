#pragma once
// Subtitles, and captions for sounds that matter (gunfire, sirens, horns,
// crashes, explosions): written out ("[Gunfire, behind you]") and/or shown
// as marks round the middle of the screen pointing toward the sound.
//
// Anything in the game that speaks or makes a loud noise can report it here:
//   captions.subtitle("Dispatch", "All units, shots fired on Wacker-Upper Drive.", 4.0f, {0.5f, 0.7f, 1.0f});
//   captions.sound(Captions::Sound::Siren, carPosition);

#include "ui/Settings.h"

#include <redline/Overlay.h>

#include <deque>
#include <glm/vec3.hpp>
#include <string>

namespace sandbox::ui {

class Captions {
public:
    enum class Sound { Gunfire, Explosion, Siren, Horn, Crash, Animal, Other, Count };

    void subtitle(const std::string& speaker, const std::string& text, float seconds = 4.0f,
                  redline::Rgba speakerColor = {1.0f, 0.78f, 0.32f, 1.0f});
    // A loud sound at a place in the world (`label` overrides the default name, e.g. "Bear growling").
    void sound(Sound kind, const glm::vec3& position, const std::string& label = {});

    // Where the listener is and which way the camera faces (for "left / behind").
    void update(float dt, const glm::vec3& listener, const glm::vec3& forward);
    void draw(redline::OverlayCanvas& canvas, glm::ivec2 screen, const GameSettings& settings, float scale) const;
    void clear();

private:
    struct Line {
        std::string speaker, text;
        redline::Rgba color;
        float timeLeft = 0.0f;
        bool sound = false;
        Sound kind = Sound::Other;
    };
    struct Cue {
        Sound kind;
        glm::vec3 position;
        float timeLeft = 0.0f;
        float strength = 1.0f;
    };
    std::string direction(const glm::vec3& p) const;
    float angleTo(const glm::vec3& p) const; // radians, 0 = straight ahead, + = to the right

    std::deque<Line> m_lines;
    std::deque<Cue> m_cues;
    glm::vec3 m_listener{0.0f}, m_forward{0.0f, 0.0f, -1.0f};
};

} // namespace sandbox::ui
