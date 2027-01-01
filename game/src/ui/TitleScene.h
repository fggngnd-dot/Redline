#pragma once
// The title screen's backdrop: the real, live game world (traffic moving,
// lights coming on) filmed as a montage that cuts all over Kaskaw: Shy
// Town's lakefront, the Loop, the ballpark, the far towns, the mountains,
// the whole skyline from out on the lake.
//
// Built the way Rockstar's opening montages are (research doc "How Rockstar
// cuts across the map instantly"): every shot is known ahead, so a streaming
// request list (redline/StreamRequests.h) loads the next place before the
// cut. Runs of two or three shots cut straight from one place to the next,
// kilometres apart; between runs a short black card is the load window, with
// the camera already waiting at the next shot behind it. If a place still
// isn't in when its card runs out, the card is held a moment (setHold).
//
// Built with `bench = true` it is the old slow five-shot tour of Shy Town
// that the fly-through benchmark follows (unchanged, so its numbers compare).

#include "redline/StreamRequests.h"

#include <glm/vec3.hpp>

#include <string>
#include <vector>

namespace sandbox {
class World;
}

namespace sandbox::ui {

class TitleScene {
public:
    explicit TitleScene(const World& world, bool bench = false);

    // still = true: each shot holds still (the "reduce motion" option).
    void update(float dt, bool still);
    void restart();
    // Jumps the montage clock to `seconds` (screenshots of one shot: --title-at).
    void seek(float seconds);

    glm::vec3 position() const { return m_position; }
    glm::vec3 target() const { return m_target; }
    // Ground height under the camera (the streamer's groundLevel: a shot
    // from a mountain top keeps the valley below detailed).
    float groundLevel() const { return m_ground; }
    float fovY() const { return m_fovY; }
    // How much the picture is faded to black (cards and fades), 0..1.
    float fade() const { return m_fade; }
    // True on the frame a new shot (or card) starts.
    bool cut() const { return m_cut; }
    // The place on screen, or the one coming after a card.
    const std::string& shotName() const;

    // The montage's clock: seconds since its start (wraps at length()).
    float clock() const { return m_clock; }
    float length() const { return m_length; }
    // True on the frame the clock wrapped round to the start.
    bool wrapped() const { return m_wrapped; }
    // Holds the clock (a card waiting for its next shot to load); set every frame.
    void setHold(bool hold) { m_hold = hold; }

    // Every shot and card with its camera sampled every 0.25 s, ready for
    // redline::srl::derive (the needs depend on the streamer).
    redline::srl::Sequence sequence() const;

private:
    struct Shot {
        std::string name;
        glm::vec3 from, to;             // camera, start and end
        glm::vec3 lookFrom, lookTo;     // what it looks at, start and end
        float seconds = 14.0f;
        bool card = false;              // black; the camera waits at the next shot's start
        float mm = 35.0f;               // lens (focal length on Super 35)
    };
    struct Pose {
        glm::vec3 position, target;
        float ground = 0.0f, fovY = 50.0f;
    };
    Pose poseAt(size_t shot, float time, bool still) const;
    void addCard(const std::string& name, float seconds = 2.0f);
    void finishList();

    const World* m_world = nullptr;
    std::vector<Shot> m_shots;
    std::vector<float> m_starts; // each shot's start on the clock
    bool m_bench = false;
    size_t m_shot = 0;
    float m_time = 0.0f, m_clock = 0.0f, m_length = 0.0f;
    float m_fade = 1.0f;
    bool m_cut = true, m_wrapped = false, m_hold = false;
    glm::vec3 m_position{0.0f}, m_target{0.0f, 0.0f, -1.0f};
    float m_ground = 0.0f, m_fovY = 50.0f;
    std::string m_none;
};

} // namespace sandbox::ui
