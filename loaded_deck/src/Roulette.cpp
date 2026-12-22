#include "Roulette.h"

#include <algorithm>

namespace deck {

const std::array<int, kPockets> kWheelOrder = {0,  28, 9,  26, 30, 11, 7,  20, 32, 17, 5,  22, 34, 15, 3,  24, 36, 13, 1,
                                               37, 27, 10, 25, 29, 12, 8,  19, 31, 18, 6,  21, 33, 16, 4,  23, 35, 14, 2};
bool isRed(int n)
{
    static constexpr std::array<int, 18> red = {1, 3, 5, 7, 9, 12, 14, 16, 18, 19, 21, 23, 25, 27, 30, 32, 34, 36};
    return std::find(red.begin(), red.end(), n) != red.end();
}
const char* numberName(int n)
{
    static const char* names[] = {"0",  "1",  "2",  "3",  "4",  "5",  "6",  "7",  "8",  "9",  "10", "11", "12",
                                  "13", "14", "15", "16", "17", "18", "19", "20", "21", "22", "23", "24", "25",
                                  "26", "27", "28", "29", "30", "31", "32", "33", "34", "35", "36", "00"};
    return n >= 0 && n < 38 ? names[n] : "-";
}
int pocketOf(int number)
{
    return int(std::find(kWheelOrder.begin(), kWheelOrder.end(), number) - kWheelOrder.begin());
}

namespace {
constexpr float kRotorSlope = 0.22f; // the number ring, down to the pockets
constexpr float kPocketDrop = 0.016f; // ring's inner edge above the pocket floor
constexpr float kConeSlope = 0.42f;  // the middle cone, up from the pockets
} // namespace

float RouletteWheel::surface(float r)
{
    const float ring = kPocketDrop, rotorTop = ring + (kRotorR - kPocketOut) * std::tan(kRotorSlope);
    float h;
    if (r >= kRotorR)
        h = rotorTop + (r - kRotorR) * std::tan(kSlope);
    else if (r >= kPocketOut)
        h = ring + (r - kPocketOut) * std::tan(kRotorSlope);
    else if (r >= kPocketIn)
        h = 0.0f;
    else
        h = (kPocketIn - r) * std::tan(kConeSlope);
    return h + kBallR;
}

void RouletteWheel::knock(Knock::On on, float speed)
{
    if (speed > 0.06f && m_knocks.size() < 32)
        m_knocks.push_back({on, speed});
}

void RouletteWheel::launch(Rng& rng)
{
    // The dealer spins the rotor one way and the ball the other, never quite the same.
    launch(rng.range(0.0f, kTau), rng.range(11.0f, 15.5f), m_rotorSpeed > 0.5f ? m_rotorSpeed + rng.range(-0.1f, 0.35f) : rng.range(1.7f, 2.6f));
}

void RouletteWheel::launch(float angle, float speed, float rotorSpeed)
{
    m_phase = Phase::Rim;
    m_ballSpin = speed;
    m_rotorSpeed = rotorSpeed;
    m_pos = {kRimR * std::cos(angle), surface(kRimR), kRimR * std::sin(angle)};
    m_vel = glm::vec3(0.0f);
    m_time = m_still = 0.0f;
    m_result = -1;
    m_knocks.clear();
}

void RouletteWheel::step(float dt, const glm::vec3& g)
{
    // The rotor turns the other way to the ball (which goes round with angle increasing).
    const float h = m_phase == Phase::Loose ? 1.0f / 4000.0f : 1.0f / 1000.0f;
    float left = dt;
    while (left > 1e-7f) {
        const float d = std::min(left, m_phase == Phase::Loose ? 1.0f / 4000.0f : h);
        left -= d;
        m_time += d;
        if (m_phase == Phase::Rim)
            stepRim(d, g);
        else if (m_phase == Phase::Loose)
            stepLoose(d, g);
        m_rotorSpeed = std::max(0.0f, m_rotorSpeed - (m_phase == Phase::Settled || m_phase == Phase::Idle ? 0.02f : 0.012f) * d);
        m_rotor = wrapTau(m_rotor - m_rotorSpeed * d);
        if (m_phase == Phase::Settled) { // riding round in its pocket
            const float a = -m_rotorSpeed * d, c = std::cos(a), s = std::sin(a);
            m_pos = {m_pos.x * c - m_pos.z * s, m_pos.y, m_pos.x * s + m_pos.z * c};
        }
    }
}

void RouletteWheel::stepRim(float dt, const glm::vec3& g)
{
    const float a = std::atan2(m_pos.z, m_pos.x), c = std::cos(a), s = std::sin(a);
    const float outward = g.x * c + g.z * s;  // gravity's pull toward the rim here
    const float along = -g.x * s + g.z * c;   // ... and round it
    m_ballSpin += (along / kRimR * (5.0f / 7.0f) - kRimDrag - kRimAir * m_ballSpin * m_ballSpin) * dt;
    const float a2 = a + m_ballSpin * dt;
    m_pos = {kRimR * std::cos(a2), surface(kRimR), kRimR * std::sin(a2)};
    // Held out by its speed until gravity down the slope wins: the paper's Eq. 5.
    const float holds = kRimR * m_ballSpin * m_ballSpin * std::cos(kSlope) + outward * std::cos(kSlope);
    if (holds < -g.y * std::sin(kSlope) || m_ballSpin < 0.3f) {
        m_phase = Phase::Loose;
        m_dropAngle = wrapTau(a2);
        m_vel = glm::vec3(-std::sin(a2), 0.0f, std::cos(a2)) * (kRimR * m_ballSpin);
    }
}

void RouletteWheel::stepLoose(float dt, const glm::vec3& g)
{
    m_vel += g * dt;
    m_pos += m_vel * dt;
    float r = std::max(1e-4f, std::hypot(m_pos.x, m_pos.z));
    glm::vec3 out{m_pos.x / r, 0.0f, m_pos.z / r};
    const glm::vec3 round{-out.z, 0.0f, out.x};
    const glm::vec3 rotorVel = r < kRotorR ? round * (-m_rotorSpeed * r) : glm::vec3(0.0f);

    // The rim's wall.
    if (r > kRimR) {
        m_pos.x = out.x * kRimR;
        m_pos.z = out.z * kRimR;
        r = kRimR;
        const float v = glm::dot(m_vel, out);
        if (v > 0.0f)
            m_vel -= out * (v * 1.35f);
    }
    // Deflectors: brass diamonds standing on the cone, long way up and long way round in turn.
    if (std::abs(r - kDeflectorR) < 0.035f) {
        for (int i = 0; i < kDeflectors; ++i) {
            const float da = deflectorAngle(i);
            const glm::vec3 o{std::cos(da), 0.0f, std::sin(da)}, t{-o.z, 0.0f, o.x};
            const glm::vec3 rel = m_pos - (o * kDeflectorR + glm::vec3(0.0f, surface(kDeflectorR) - kBallR, 0.0f));
            const glm::vec3 half = i % 2 ? glm::vec3(0.022f, 0.006f, 0.007f) : glm::vec3(0.007f, 0.006f, 0.022f); // out, up, round
            const glm::vec3 size = half + kBallR;
            const glm::vec3 q{glm::dot(rel, o) / size.x, rel.y / size.y, glm::dot(rel, t) / size.z};
            const float d = glm::length(q);
            if (d < 1.0f && d > 1e-4f) {
                const glm::vec3 k{q.x / size.x, q.y / size.y, q.z / size.z};
                const glm::vec3 n = glm::normalize(o * k.x + glm::vec3(0.0f, k.y, 0.0f) + t * k.z);
                const float v = glm::dot(m_vel, n);
                if (v < 0.0f) {
                    m_vel -= n * (v * 1.62f);
                    knock(Knock::On::Deflector, -v);
                }
                m_pos += n * ((1.0f - d) * std::min({size.x, size.y, size.z}) * 0.5f);
            }
        }
    }
    // Frets between the pockets: thin walls turning with the rotor.
    const bool overPockets = r > kPocketIn - 0.002f && r < kPocketOut + 0.002f;
    if (overPockets && m_pos.y - kBallR < kFretHeight) {
        const float pitch = kTau / kPockets;
        const float a = wrapTau(std::atan2(m_pos.z, m_pos.x) - m_rotor);
        const float nearest = std::round(a / pitch) * pitch; // frets sit on whole pitches
        const float gap = (a - nearest) * r;
        const float reach = m_pos.y < kFretHeight ? kBallR : std::sqrt(std::max(0.0f, kBallR * kBallR - (m_pos.y - kFretHeight) * (m_pos.y - kFretHeight)));
        if (std::abs(gap) < reach) {
            const float side = gap >= 0.0f ? 1.0f : -1.0f;
            glm::vec3 n = round * side;
            if (m_pos.y > kFretHeight) // riding over the top edge
                n = glm::normalize(round * gap + glm::vec3(0.0f, m_pos.y - kFretHeight, 0.0f));
            const float v = glm::dot(m_vel - rotorVel, n);
            if (v < 0.0f) {
                m_vel -= n * (v * 1.42f);
                knock(Knock::On::Fret, -v);
            }
            m_pos += n * (reach - std::abs(gap));
        }
    }
    // The pocket's outer and inner walls.
    if (m_pos.y - kBallR < kPocketDrop * 0.75f) {
        const float vr = glm::dot(m_vel, out);
        const float hi = kPocketOut - kBallR * 0.6f, lo = kPocketIn + kBallR * 0.6f;
        const bool inside = r < kPocketOut && r > kPocketIn - 0.01f;
        if (inside && r > hi) {
            if (vr > 0.0f) m_vel -= out * (vr * 1.4f);
            m_pos -= out * (r - hi);
        } else if (inside && r < lo) {
            if (vr < 0.0f) m_vel -= out * (vr * 1.4f);
            m_pos += out * (lo - r);
        }
    }
    // The bowl under it.
    r = std::max(1e-4f, std::hypot(m_pos.x, m_pos.z));
    out = {m_pos.x / r, 0.0f, m_pos.z / r};
    const float ground = surface(r);
    if (m_pos.y <= ground) {
        const float slope = r >= kRotorR ? kSlope : r >= kPocketOut ? kRotorSlope : r >= kPocketIn ? 0.0f : -kConeSlope;
        const glm::vec3 n = glm::normalize(glm::vec3(0.0f, 1.0f, 0.0f) - out * std::tan(slope));
        glm::vec3 rel = m_vel - rotorVel;
        const float v = glm::dot(rel, n);
        if (v < 0.0f) {
            const float bounce = v < -0.10f ? 0.45f : 0.0f;
            rel -= n * (v * (1.0f + bounce));
            // Rubbing: a hit scrubs off speed at once, rolling only slowly.
            const glm::vec3 t = rel - n * glm::dot(rel, n);
            const float speed = glm::length(t);
            if (speed > 1e-5f)
                rel -= t * (std::min(speed, bounce > 0.0f ? 0.12f * (1.0f + bounce) * -v : (slope == 0.0f ? 0.9f : 0.12f) * dt) / speed);
            m_vel = rel + rotorVel;
            if (bounce > 0.0f)
                knock(r < kRotorR ? Knock::On::Rotor : Knock::On::Bowl, -v);
        }
        m_pos.y = ground;
    }
    // Home: low in a pocket and moving with it.
    const bool home = r < kPocketOut && r > kPocketIn && m_pos.y - kBallR < 0.003f &&
                      glm::length(m_vel - round * (-m_rotorSpeed * r)) < 0.09f;
    m_still = home ? m_still + dt : 0.0f;
    if (m_still > 0.25f || m_time > 60.0f) {
        const int pocket = int(wrapTau(std::atan2(m_pos.z, m_pos.x) - m_rotor) / (kTau / kPockets)) % kPockets;
        m_result = kWheelOrder[size_t(pocket)];
        m_phase = Phase::Settled;
    }
}

bool wins(const RouletteBet& b, int n)
{
    using K = RouletteBet::Kind;
    const bool number = n >= 1 && n <= 36; // the zeros lose every outside bet
    switch (b.kind) {
    case K::Column: return number && (n - 1) % 3 == b.index;
    case K::Dozen: return number && (n - 1) / 12 == b.index;
    case K::Red: return number && isRed(n);
    case K::Black: return number && !isRed(n);
    case K::Odd: return number && n % 2 == 1;
    case K::Even: return number && n % 2 == 0;
    case K::Low: return number && n <= 18;
    case K::High: return number && n >= 19;
    default: return n >= 0 && std::find(b.numbers.begin(), b.numbers.end(), n) != b.numbers.end();
    }
}
int paysTo1(RouletteBet::Kind k)
{
    using K = RouletteBet::Kind;
    switch (k) {
    case K::Straight: return 35;
    case K::Split: return 17;
    case K::Street: return 11;
    case K::Corner: return 8;
    case K::TopLine: return 6;
    case K::SixLine: return 5;
    case K::Column:
    case K::Dozen: return 2;
    default: return 1;
    }
}
int payout(const RouletteBet& b, int n) { return wins(b, n) ? b.amount * (1 + paysTo1(b.kind)) : 0; }

void WheelClock::tapBall(float t)
{
    if (m_ballTaps > 0 && t - m_ballAt > 0.2f)
        m_ballSpeed = kTau / (t - m_ballAt); // the mean over that lap
    m_ballAt = t;
    ++m_ballTaps;
}
void WheelClock::tapZero(float t)
{
    if (m_zeroTaps > 0 && t - m_zeroAt > 0.5f)
        m_rotorSpeed = kTau / (t - m_zeroAt);
    m_zeroAt = t;
    ++m_zeroTaps;
}
int WheelClock::predict(const glm::vec3& g) const
{
    if (!ready())
        return -1;
    // The mark is at angle 0. Mean speed over the last lap -> speed at the tap.
    const float slow = RouletteWheel::kRimDrag + RouletteWheel::kRimAir * m_ballSpeed * m_ballSpeed;
    RouletteWheel w;
    w.launch(0.0f, std::max(0.5f, m_ballSpeed - slow * (kTau / m_ballSpeed) * 0.5f), m_rotorSpeed);
    for (int i = 0; i < 4000 && w.phase() == RouletteWheel::Phase::Rim; ++i)
        w.step(0.01f, g);
    // It crosses to the rotor about half a second later, half a turn on or so.
    const float fall = 0.55f;
    const float ballAngle = w.dropAngle() + w.ballSpeed() * fall * 1.1f;
    const float when = m_ballAt + w.time() + fall;
    const float zeroAngle = -m_rotorSpeed * (when - m_zeroAt); // pocket 0 starts here
    // ... and rattles on some way over the frets: about eight pockets, measured over 3000 spins.
    return (int(wrapTau(ballAngle - zeroAngle) / (kTau / kPockets)) + 8) % kPockets;
}

} // namespace deck
