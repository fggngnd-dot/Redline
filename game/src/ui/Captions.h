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
#include <utility>
#include <vector>

namespace sandbox::ui {

class Captions {
public:
    enum class Sound { Gunfire, Explosion, Siren, Horn, Crash, Animal, Other, Count };

    // The one subtitle stack: everything spoken (missions, the police radio,
    // people shouting in a fight, remarks in the street) goes through here,
    // so lines never draw over each other. Up to three lines stack at the
    // bottom centre, newest at the bottom, each with its speaker's label in
    // their colour; a long line wraps onto a second row.
    //
    // A line already up with the same speaker and words just stays up longer,
    // so a caller can repeat it every frame while it's being said.
    // `seconds` <= 0: as long as it takes to read (about 15 letters a second).
    void subtitle(const std::string& speaker, const std::string& text, float seconds = 4.0f,
                  redline::Rgba speakerColor = {1.0f, 0.78f, 0.32f, 1.0f});
    // The same, but waits for the last line on `channel` (> 0) to finish
    // first: a dispatcher reading out several calls in a row.
    void queued(int channel, const std::string& speaker, const std::string& text, float seconds,
                redline::Rgba speakerColor);
    // A loud sound at a place in the world (`label` overrides the default name, e.g. "Bear growling").
    void sound(Sound kind, const glm::vec3& position, const std::string& label = {});

    // Where the listener is and which way the camera faces (for "left / behind").
    void update(float dt, const glm::vec3& listener, const glm::vec3& forward);
    void draw(redline::OverlayCanvas& canvas, glm::ivec2 screen, const GameSettings& settings, float scale) const;
    void clear();

    // Keeps the stack's bottom row above this line (pixels from the top), e.g.
    // a cutscene's bottom bar or a mission objective; 0 = the usual place.
    float bottomLimit = 0.0f;
    // Spoken lines show even when the setting is off (--subtitles).
    bool forceSubtitles = false;

    static constexpr size_t kMaxLines = 3;

    // For checks: the lines showing now (speaker, text), oldest first.
    std::vector<std::pair<std::string, std::string>> showing() const;
    // Splits `text` into rows no wider than `maxWidth` (by `measure`).
    template <typename Measure>
    static std::vector<std::string> wrap(const std::string& text, float maxWidth, Measure measure)
    {
        std::vector<std::string> rows;
        std::string row, word;
        const std::string all = text + " ";
        for (char ch : all) {
            if (ch != ' ') {
                word += ch;
                continue;
            }
            if (word.empty())
                continue;
            const std::string tryRow = row.empty() ? word : row + " " + word;
            if (!row.empty() && measure(tryRow) > maxWidth) {
                rows.push_back(row);
                row = word;
            } else {
                row = tryRow;
            }
            word.clear();
        }
        if (!row.empty())
            rows.push_back(row);
        return rows;
    }

private:
    struct Line {
        std::string speaker, text;
        redline::Rgba color;
        float timeLeft = 0.0f;
        bool sound = false;
        Sound kind = Sound::Other;
        float wait = 0.0f;   // seconds before it shows (queued)
        int channel = 0;
        float age = 0.0f;    // seconds shown (fades in)
    };
    struct Cue {
        Sound kind;
        glm::vec3 position;
        float timeLeft = 0.0f;
        float strength = 1.0f;
    };
    void push(Line l);
    std::string direction(const glm::vec3& p) const;
    float angleTo(const glm::vec3& p) const; // radians, 0 = straight ahead, + = to the right

    std::deque<Line> m_lines;    // showing, oldest first
    std::deque<Line> m_waiting;  // queued lines not yet up
    std::deque<Cue> m_cues;
    glm::vec3 m_listener{0.0f}, m_forward{0.0f, 0.0f, -1.0f};
};

} // namespace sandbox::ui
