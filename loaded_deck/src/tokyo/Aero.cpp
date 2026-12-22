#include "Aero.h"

#include "Signs.h"

#include <algorithm>

namespace deck::tokyo::aero {

namespace {
float length2(const glm::vec3& v) { return glm::dot(v, v); }
glm::vec3 unit(const glm::vec3& v, const glm::vec3& other) { const float l = glm::length(v); return l > 1e-5f ? v / l : other; }
} // namespace

// Holmes, Letchford and Lin: steady force on a square plate by its angle to the wind, where that
// force acts, and the extra lift of one that spins. Theirs is a plate turning in one plane; here
// the plane is the one through the wind and the plate's own normal, whichever way that lies.
Push plate(const glm::vec3& air, const glm::mat3& turn, const glm::vec3& spin, glm::vec2 size)
{
    Push p;
    const float speed = glm::length(air);
    if (speed < 0.05f)
        return p;
    const glm::vec3 to = air / speed, n = turn[2] * (glm::dot(turn[2], to) < 0.0f ? -1.0f : 1.0f); // n points downwind
    const float area = size.x * size.y, q = 0.5f * kAir * speed * speed;
    const float sinA = glm::clamp(glm::dot(n, to), 0.0f, 1.0f), a = degrees(std::asin(sinA)); // 0 edge on .. 90 square on
    const glm::vec3 edge = unit(to - n * sinA, turn[0]);                                      // in the plate, downwind
    // The plate's length the way the wind crosses it.
    const float chord = std::abs(glm::dot(edge, turn[0])) * size.x + std::abs(glm::dot(edge, turn[1])) * size.y;
    const float cn = a < 40.0f ? 1.8f * a / 40.0f : 1.2f;
    const float c = a <= 38.0f ? 0.22f * std::cos(radians(1.8f * a)) : a <= 82.5f ? 0.08f * std::cos(radians(2.0f * (a - 38.0f))) : 0.0f;
    const glm::vec3 press = n * (q * area * cn);
    p.force = press + to * (q * area * 0.1f);
    p.torque = glm::cross(edge * (-c * chord), press);
    // Spinning about an axis across the wind it flies like a ball with spin on it, and the air drives
    // the spin toward a rate of its own (0.64 U / l), braking anything faster.
    const float rate = glm::length(spin);
    if (rate > 0.05f) {
        const glm::vec3 axis = spin / rate;
        const float w0 = 0.64f * speed / std::max(chord, 0.02f), r = rate / w0;
        const float flat = std::sqrt(std::max(0.0f, 1.0f - glm::dot(axis, n) * glm::dot(axis, n))); // spinning like a wheel does nothing
        const float lift = 0.42f * (r < 0.2f ? 2.5f * r : std::min(0.375f + 0.625f * r, 1.2f));
        p.force += glm::cross(to, axis) * (q * area * lift * flat);
        p.torque += axis * (q * area * chord * 0.12f * (std::min(r, 0.1f) * 10.0f - r) * flat);
        p.torque -= axis * (q * area * chord * 0.05f * r * (1.0f - flat));
    }
    return p;
}

void Flyer::step(float dt, const glm::vec3& wind)
{
    const glm::vec3 inertia = mass / 12.0f * glm::vec3(size.y * size.y + size.z * size.z, size.x * size.x + size.z * size.z, size.x * size.x + size.y * size.y);
    // A light sheet reaches the wind's speed in a few thousandths of a second.
    const float area = size.x * size.y, rush = glm::length(wind - speed) + 1.0f;
    const float settles = mass / (0.5f * kAir * area * rush * 2.0f);
    const int n = std::clamp(int(std::ceil(dt / std::min(0.4f * settles, 0.008f))), 1, 12);
    const float h = dt / float(n);
    for (int k = 0; k < n; ++k) {
        const glm::mat3 r = glm::mat3_cast(turn);
        const Push p = plate(wind - speed, r, spin, {size.x, size.y});
        // Implicit in the drag, so no step is ever too long for it.
        const float grip = h / settles;
        speed += (p.force / mass) * (h / (1.0f + grip)) + glm::vec3(0, -kG * h, 0);
        spin += r * ((glm::transpose(r) * p.torque) / inertia) * (h / (1.0f + grip));
        const float most = 1.6f * rush / std::max(std::min(size.x, size.y), 0.02f);
        if (const float w = glm::length(spin); w > most)
            spin *= most / w;
        at += speed * h;
        if (const float w = glm::length(spin); w > 1e-4f)
            turn = glm::normalize(glm::angleAxis(w * h, spin / w) * turn);
    }
}

glm::vec2 Footing::step(float dt, glm::vec2 wind, glm::vec2 go, float extraArea)
{
    const float area = kPersonArea + extraArea;
    const glm::vec2 push = wind * (0.5f * kAir * area * glm::length(wind));
    // Six tenths of a second to get your weight against it, and no more than wet soles will hold.
    brace += (push - brace) * std::min(1.0f, dt / 0.6f);
    constexpr float kHold = 0.38f * 75.0f * kG;
    if (const float b = glm::length(brace); b > kHold)
        brace *= kHold / b;
    slide += (push - brace) * (dt / 75.0f);
    slide -= slide * std::min(1.0f, dt / 0.45f); // a step or two and it's caught
    if (const float s = glm::length(slide); s > 3.0f)
        slide *= 3.0f / s;
    // Walking into it: what is left of your legs once the wind has had its share.
    const float want = glm::length(go), w = glm::length(wind);
    if (want > 0.01f && w > 0.1f) {
        const float along = glm::dot(push, go / want), most = 175.0f + 25.0f * std::min(want / 5.0f, 1.0f);
        const float into = std::max(0.0f, -along) / most;
        go *= along < 0.0f ? std::max(0.0f, 1.0f - into * std::sqrt(into)) : 1.0f + 0.22f * std::min(along / 150.0f, 1.0f);
        // From the side it only bends your way a little.
        const glm::vec2 side{-go.y, go.x};
        if (const float s = glm::length(side); s > 0.01f)
            go += side / s * glm::clamp(glm::dot(push, side / s) / 900.0f, -0.35f, 0.35f) * std::min(want, 2.0f);
    }
    return go + slide;
}

Push vehicle(const glm::vec3& wind, const glm::vec3& velocity, const glm::mat3& turn, const glm::vec3& size, float dragArea)
{
    const glm::vec3 air = wind - velocity;
    auto shove = [&](const glm::vec3& a) {
        const glm::vec3 l = glm::transpose(turn) * a;
        const float s = std::sqrt(l.x * l.x + l.z * l.z);
        // Along it, its own drag; across it, slab sides: near enough straight-line in the yaw
        // angle to forty degrees, most at sixty.
        const float yaw = degrees(std::atan2(std::abs(l.x), std::abs(l.z) + 1e-4f)), side = 1.15f * std::min(yaw / 45.0f, 1.0f);
        return glm::vec3(0.5f * kAir * size.y * 0.86f * size.z * side * s * s * (l.x < 0.0f ? -1.0f : 1.0f), 0.0f, 0.5f * kAir * dragArea * s * l.z);
    };
    Push p;
    const glm::vec3 still = 0.5f * kAir * dragArea * glm::length(velocity) * -velocity; // what the engine takes off
    const glm::vec3 f = shove(air);
    p.force = turn * f - glm::vec3(still.x, 0.0f, still.z);
    // It catches the nose more than the tail, and above the middle: it turns away and leans.
    const glm::vec3 l = glm::transpose(turn) * air;
    const float nose = -l.z / (glm::length(glm::vec2(l.x, l.z)) + 1e-3f);
    p.torque = turn * glm::vec3(0.0f, f.x * size.z * 0.10f * nose, -f.x * size.y * 0.10f);
    return p;
}

float Umbrella::area() const
{
    switch (shape) {
    case Shape::Whole: return 0.35f * (0.35f + 0.65f * strain);
    case Shape::InsideOut: return 0.30f;
    case Shape::Wrecked: return 0.10f;
    default: return 0.0f;
    }
}

Umbrella::Shape Umbrella::step(float dt, const glm::vec3& wind, uint32_t seed, bool paper)
{
    if (shape == Shape::Gone)
        return Shape::Whole;
    const float w = glm::length(wind);
    const glm::vec3 to = w > 0.1f ? wind / w : glm::vec3(0, 0, -1);
    // Tipped into it, lower the harder it blows; the arm follows a gust about a third of a second late,
    // and rocks a little on the way.
    const float tip = shape == Shape::Wrecked ? 0.25f : glm::clamp(w * w / 190.0f, 0.0f, 0.95f);
    const glm::vec3 want = glm::normalize(glm::vec3(0, 1, 0) * std::cos(tip) - to * std::sin(tip));
    shaftSpeed += ((want - shaft) * 60.0f - shaftSpeed * 9.0f) * dt;
    shaft = glm::normalize(shaft + shaftSpeed * dt);
    // The open side is underneath: air coming up into it, or from behind, is what turns it.
    const float into = glm::dot(to, shaft); // 1: blowing straight into the bowl
    const float turns = umbrellaTurnsAt(seed, paper);
    const float q = w * w / (turns * turns), bowl = glm::clamp(0.72f + 0.45f * into, 0.36f, 1.1f);
    strain = std::min(1.0f, q * bowl);
    if (shape == Shape::Whole && q * bowl > 1.0f) {
        shape = paper ? Shape::Wrecked : Shape::InsideOut; // oiled paper tears, cloth turns
        struggle = 0.0f;
        return shape;
    }
    if (shape == Shape::InsideOut) {
        struggle += dt;
        // Turned to face the wind it can pop back; otherwise the ribs go.
        if (struggle > 2.5f && q < 0.35f) {
            shape = Shape::Whole;
            strain = 0.0f;
        } else if (struggle > 4.0f + float(seed % 5u) && q > 0.75f)
            return shape = Shape::Wrecked;
    }
    // A hundred and twenty newtons is more than one wet hand will hold.
    const float pull = 0.5f * kAir * 1.4f * (shape == Shape::Wrecked ? 0.35f : 0.95f) * w * w * (shape == Shape::Whole ? bowl : 0.6f);
    if (shape != Shape::Whole && pull > 120.0f + float(seed % 40u))
        return shape = Shape::Gone;
    return Shape::Whole;
}

int Fixings::left() const { return int(std::count_if(all.begin(), all.end(), [](const One& o) { return !o.gone; })); }

float Fixings::load(float across) const
{
    const int n = left();
    if (!n)
        return 0.0f;
    // Pressure on the whole face shared out, and prised against the wall by how far it stands off:
    // the bracket's foot is a hand's breadth across.
    const float face = 0.5f * kAir * 1.2f * area * across * across;
    return face / float(n) * (1.0f + arm / 0.16f * 0.5f);
}
float Fixings::breaksAt() const
{
    float worst = 1e9f;
    const float one = load(1.0f);
    for (const One& o : all)
        if (!o.gone)
            worst = std::min(worst, std::sqrt(o.holds * (1.0f - tired) / std::max(one, 1e-6f)));
    return worst;
}
int Fixings::step(float dt, float across)
{
    const float l = load(across);
    int goes = -1;
    float worst = 1.0f;
    for (size_t i = 0; i < all.size(); ++i)
        if (!all[i].gone) {
            const float share = l / std::max(all[i].holds * (1.0f - tired), 1.0f);
            if (share > worst)
                worst = share, goes = int(i);
            // Every hard gust works it a little looser: a few minutes near its limit finishes it.
            else if (share > 0.7f)
                tired = std::min(0.9f, tired + (share - 0.7f) * 0.012f * dt);
        }
    if (goes >= 0)
        all[size_t(goes)].gone = true;
    return goes;
}

Fixings fixingsFor(int shape, glm::vec2 size, uint32_t seed)
{
    Fixings f;
    Rng rng(uint64_t(seed) * 2654435761u + 77u);
    f.area = size.x * size.y;
    const auto s = SignShape(shape);
    if (s == SignShape::Blade) { // arms to the wall, one over another (Signs.cpp draws as many)
        const int n = std::max(2, int(std::lround(size.y / 1.6f)));
        for (int i = 0; i < n; ++i)
            f.all.push_back({{-size.x * 0.5f - kBladeGap, size.y * (0.5f - (float(i) + 0.5f) / float(n))}});
        f.arm = size.x * 0.5f + kBladeGap;
    } else if (s == SignShape::Rooftop) { // front legs and back
        const int n = std::max(2, int(std::lround(size.x / 2.1f))) + 1;
        for (int i = 0; i < n; ++i)
            f.all.push_back({{size.x * (float(i) / float(n - 1) - 0.5f), -size.y * 0.5f - kRooftopLegs}});
        f.arm = size.y * 0.5f + kRooftopLegs;
    } else // a name board: bolts top and bottom
        for (float y : {0.4f, -0.4f})
            for (float x : {-0.42f, 0.42f})
                f.all.push_back({{size.x * x, size.y * y}});
    // Put up to stand well over any wind the street will see, square on. Then a few years of sea air: one
    // sign in seven has some rust in it, and one or two in a hundred hardly hang by anything.
    const float sound = f.load(rng.range(62.0f, 80.0f));
    const float u = rng.unit(), rust = u < 0.14f ? 0.35f + 0.61f * (1.0f - u / 0.14f) : 0.25f * rng.unit();
    for (Fixings::One& o : f.all)
        // Whatever was weaker than this came down in some earlier year's blow.
        o.holds = std::max(sound * (1.0f - rust * rng.range(0.8f, 1.05f)), f.load(17.0f));
    return f;
}

} // namespace deck::tokyo::aero
