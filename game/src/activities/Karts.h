#pragma once
// Go-karts (gigs J8): rental karts on an outdoor track, a real tyre model.
//
//   * The kart: 110 kg of chassis and 270 cc four-stroke (about 9 hp at the
//     wheel, governed to ~50 km/h) plus the driver; 1.05 m wheelbase, a solid
//     rear axle (no differential: it pushes in tight corners unless the
//     inside rear lifts), hard rental tyres (peak grip ~0.9 g at 7 degrees of
//     slip, then sliding at 0.75 g).
//   * A bicycle model with load transfer front to rear: weight moves forward
//     under braking (the front bites), back under power; lateral force per
//     axle from its slip angle through a simplified Pacejka curve, capped by
//     the friction circle against what the rear's doing on throttle/brake.
//   * The track: a closed centreline with a width; the edges are tyre walls
//     (soft: an impulse with a quarter given back and Coulomb friction along
//     them). Rental karts have no reverse: nosed into the tyres, a marshal
//     walks out and swings the kart back onto the line after a few seconds.
//   * Rivals follow the racing line (pure pursuit, braking for what's ahead by
//     its curvature, early enough to stop for it) with a skill that sets how late they brake and how much
//     they wobble; karts bump each other as 1 m discs.

#include <glm/vec2.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::activities {

struct KartSpec {
    float mass = 185.0f;          // kart + driver
    float wheelbase = 1.05f, cgFront = 0.6f; // cg is this far behind the front axle
    float cgHeight = 0.28f;
    float rearTrack = 1.2f;       // m between the rear tyres
    float power = 6700.0f;        // W at the wheels
    float topSpeed = 13.9f;       // governor, m/s (50 km/h)
    float brakeForce = 1500.0f;   // N (rear brake only, like rental karts)
    float mu = 0.9f, muSlide = 0.75f, peakSlip = 0.12f; // rad
    float maxSteer = 0.42f;       // rad at the front wheels
    float drag = 0.5f * 1.2f * 0.9f * 0.6f; // 1/2 rho Cd A
    float rolling = 0.02f;
    float radius = 0.55f;         // for kart-kart bumps
};

struct KartTrack {
    std::vector<glm::vec2> centre; // closed loop, metres, ~1 m apart
    float width = 6.0f;
    std::vector<float> curvature;  // per centre point (1/m, signed)
    std::vector<float> along;      // distance from the start line at each point
    float length = 0.0f;
    void finish(); // fills curvature/along/length after centre is set
    // The nearest centreline point index, the signed offset from the line and the distance along.
    int nearest(glm::vec2 p, int hint, float& offset, float& s) const;
    glm::vec2 at(float s) const;   // point on the line s metres from the start
    float curvatureAt(float s) const;
};

// The Lead Foot Raceway's layout: a ~225 m outdoor circuit, centreline within 4..49 x 4..50 m and walls
// within a 53.5 m square (local, origin at a corner): one whole city block.
const KartTrack& kartTrack();

struct KartControls {
    float throttle = 0.0f, brake = 0.0f, steer = 0.0f; // steer -1 left .. 1 right
};

struct Kart {
    glm::vec2 pos{0.0f};
    float heading = 0.0f;  // radians, 0 = +y, counter-clockwise
    float speed = 0.0f;    // forward, body frame
    float lateral = 0.0f;  // sideways velocity, body frame (+ left)
    float yawRate = 0.0f;
    float steerAngle = 0.0f;
    int hint = 0;          // nearest centreline point last time
    float lapStart = 0.0f, bestLap = 0.0f, lastLap = 0.0f;
    int laps = 0;
    float progress = 0.0f; // total distance along the track (laps * length + s)
    bool onWall = false;
    float stuck = 0.0f;    // seconds nosed into the tyres going nowhere (a marshal comes at 2.5 s)
    glm::vec2 forward() const;
    glm::vec2 velocity() const;
};

struct KartEvent {
    enum Kind { Wall, Bump, Lap, Skid, Marshal } kind; // Marshal: a marshal pulled a stuck kart back onto the line
    int kart = 0;
    glm::vec2 at{0.0f};
    float strength = 0.0f;
};

class KartRace {
public:
    explicit KartRace(int karts, KartSpec spec = {});
    const KartSpec& spec() const { return m_spec; }
    const KartTrack& track() const { return kartTrack(); }
    std::vector<Kart>& karts() { return m_karts; }
    const std::vector<Kart>& karts() const { return m_karts; }
    float time() const { return m_time; }
    // A rival's controls (skill 0..1).
    KartControls drive(int k, float skill, uint32_t seed) const;
    // Steps every kart (fixed 1/240 s inside) with these controls.
    std::vector<KartEvent> step(const std::vector<KartControls>& controls, float dt);
    // Places: by progress, leader first.
    std::vector<int> order() const;

private:
    void stepKart(Kart& k, const KartControls& c, float h, int index, std::vector<KartEvent>& ev);
    KartSpec m_spec;
    std::vector<Kart> m_karts;
    float m_time = 0.0f;
};

} // namespace sandbox::activities
