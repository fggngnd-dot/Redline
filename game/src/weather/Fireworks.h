#pragma once

// Seasons S12: fireworks. The city's shows off a barge in the lake by the
// river mouth (the Fourth of July, summer Wednesday and Saturday nights from
// Memorial Day to Labor Day, midnight on New Year's), and the neighbourhoods'
// own (bottle rockets, cakes, roman candles and firecracker strings, the
// nights round the Fourth and New Year's Eve).
//
// Real physics, roughly: a display shell leaves its mortar at ~60-100 m/s and
// bursts near the top of its climb (a 3-inch shell ~100 m up, a 6-inch ~200 m);
// its stars fly out ~30 m (3-inch) to ~60 m (6-inch) against air drag, fall
// slowly, and burn 1.5-3 s (willows 4-5 s, drooping gold). Consumer fireworks
// go 20-60 m up with bursts of a few metres. The bangs reach you at the speed
// of sound (the audio delays them by distance).

#include <glm/glm.hpp>
#include <cstdint>
#include <functional>
#include <vector>

namespace sandbox::weather {

class Fireworks {
public:
    enum class ShellKind : uint8_t { Peony, Willow, Ring, Crackle, Salute, Palm, Rocket, Cake, Candle, Firecrackers };
    enum class BangKind : uint8_t { Lift, Shell, Report, Crackle, Rocket, Firecracker };

    struct Star {
        glm::vec3 position{0.0f}, velocity{0.0f};
        float age = 0.0f, life = 2.0f;
        float drag = 1.2f;   // 1/s
        int colour = 0;      // 0 red, 1 green, 2 blue, 3 gold, 4 white, 5 violet, 6 orange
        bool glitter = false; // crackle stars twinkle
    };
    struct Shell {
        glm::vec3 position{0.0f}, velocity{0.0f};
        float fuse = 3.0f;   // s to the burst
        float size = 3.0f;   // inches (display), or a consumer kind's scale
        ShellKind kind = ShellKind::Peony;
        int colour = 0, colour2 = -1;
        int count = 1;       // roman candle / cake: shots left
        float every = 0.0f, next = 0.0f;
    };
    struct Bang {
        glm::vec3 position{0.0f};
        BangKind kind = BangKind::Shell;
        float loudness = 1.0f;
        uint32_t serial = 0;
    };
    // The smoke a burst leaves: a grey cloud that spreads and drifts off on
    // the wind, lit by the bursts after it.
    struct Puff {
        glm::vec3 position{0.0f};
        float size = 5.0f, age = 0.0f, life = 30.0f;
    };
    // A flash for the renderer's lights (a burst lights the water and the buildings).
    struct Flash {
        glm::vec3 position{0.0f};
        glm::vec3 colour{1.0f};
        float radius = 100.0f;
    };

    // Where things go off. `showSite`: the barge (water level). `neighbourhood`
    // picks a back yard or street near a point (false: none there); `ground`
    // gives the height there.
    glm::vec3 showSite{0.0f};
    // The wind (m/s, x east, y south): carries the smoke and the slow stars.
    glm::vec2 wind{0.0f};
    std::function<bool(glm::vec2 nearTo, uint32_t seed, glm::vec3& out)> neighbourhood;

    // Steps the shows and the neighbourhoods for the calendar day (0-based day
    // of the year), the hour, the year, near `player`.
    void step(float dt, float dayOfYear, float hour, int year, glm::vec3 player);

    // The schedule: is a lakefront show on now, how far through (0..1); how busy the
    // neighbourhoods are (0 none .. 1 the night of the Fourth at its height).
    static bool showOn(float dayOfYear, float hour, int year, float* progress = nullptr, float* minutes = nullptr);
    static float neighbourhoodBusy(float dayOfYear, float hour, int year);

    // Force a show now (dev menu, screenshots: --fireworks), `seconds` long.
    void startShow(float seconds = 600.0f);
    void clear();

    const std::vector<Star>& stars() const { return m_stars; }
    const std::vector<Shell>& shells() const { return m_shells; }
    const std::vector<Puff>& smoke() const { return m_smoke; }
    // The last bangs (the audio plays the ones it hasn't heard yet, by serial).
    const std::vector<Bang>& bangs() const { return m_bangs; }
    uint32_t bangSerial() const { return m_serial; }
    std::vector<Flash> flashes() const;
    int burstsSoFar() const { return m_bursts; }
    bool showRunning() const { return m_showLeft > 0.0f; }

    static constexpr size_t kMaxStars = 4000;

private:
    void launchDisplay(bool finale);
    void launchConsumer(glm::vec3 at, uint32_t seed);
    void burst(const Shell& s);
    void bang(glm::vec3 at, BangKind kind, float loud);

    std::vector<Star> m_stars;
    std::vector<Shell> m_shells;
    std::vector<Bang> m_bangs;
    std::vector<Puff> m_smoke;
    struct Lit {
        glm::vec3 position, colour;
        float age, radius;
    };
    std::vector<Lit> m_flashes;
    uint32_t m_serial = 0, m_rng = 0x9e3779b9u;
    int m_bursts = 0;
    float m_showLeft = 0.0f, m_showLength = 0.0f, m_nextShell = 0.0f, m_nextHome = 0.0f;
    bool m_forced = false;
    float rand01();
};

} // namespace sandbox::weather
