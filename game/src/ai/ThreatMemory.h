#pragma once
// What an agent believes about a threat, as opposed to where it really is.
//
// Halo 2 called these "props": per-target beliefs that can be wrong, which is
// exactly what lets the player trick the AI. The Last of Us shares a belief as
// a packet (position + time) with nearby allies, and once the player is more
// than a few metres from it the hunters converge on the old spot and search.
//
// Everything tactical (where to take cover, which way to face, where to
// shoot, where to search) works from a Belief, never from the player's true
// position. So slipping round a corner leaves officers covering the corner.

#include <algorithm>
#include <cstdint>
#include <glm/geometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace sandbox::ai {

struct Belief {
    enum class Source : uint8_t { None, Seen, Heard, Told };
    glm::vec3 position{0.0f};   // feet, where it was last placed
    glm::vec3 velocity{0.0f};   // how it was moving then
    float at = -1e9f;           // game time of that fix
    float confidence = 0.0f;    // 1 = seen this moment .. 0 = nothing to go on
    Source source = Source::None;

    bool known() const { return source != Source::None; }
    float age(float time) const { return time - at; }

    // A clear sighting: certain, and moving as seen.
    void see(const glm::vec3& p, const glm::vec3& v, float time)
    {
        position = p;
        velocity = v;
        at = time;
        confidence = 1.0f;
        source = Source::Seen;
    }
    // A sound from about there (a shot, a blast): rough, unless nothing better is fresher.
    void hear(const glm::vec3& p, float time, float quality = 0.5f)
    {
        if (source == Source::Seen && age(time) < 2.0f)
            return; // eyes on it a moment ago beat a sound
        position = p;
        velocity = glm::vec3(0.0f);
        at = time;
        confidence = std::max(quality, confidence * 0.5f);
        source = Source::Heard;
    }
    // Passed on by someone else (the radio, a partner shouting), a little late.
    void told(const Belief& b, float time, float delay = 1.0f)
    {
        if (!b.known() || (known() && at >= b.at))
            return;
        if (time - b.at < delay && source == Source::Seen)
            return; // the radio's slower than our own eyes
        position = b.position;
        velocity = b.velocity;
        at = b.at;
        confidence = b.confidence * 0.8f;
        source = Source::Told;
    }
    // Confidence now: it fades as the fix gets old (gone after `fade` seconds).
    float confidenceAt(float time, float fade = 45.0f) const { return confidence * std::clamp(1.0f - age(time) / fade, 0.0f, 1.0f); }

    // Where to expect it now: the fix moved on along its velocity for a
    // little while (people don't run in a straight line for long).
    glm::vec3 estimate(float time, float carryOn = 1.2f) const
    {
        const float t = std::clamp(age(time), 0.0f, carryOn);
        return position + glm::vec3(velocity.x, 0.0f, velocity.z) * t;
    }
    // How far it could be from the estimate by now (metres).
    float uncertainty(float time, float speed = 4.5f) const
    {
        const float a = std::max(0.0f, age(time));
        return (source == Source::Seen ? 0.5f : 4.0f) + std::min(a, 60.0f) * speed * 0.5f;
    }
};

inline glm::vec2 flat(const glm::vec3& v) { return {v.x, v.z}; }

} // namespace sandbox::ai
