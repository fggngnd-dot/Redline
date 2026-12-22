#include "PoolSea.h"

#include <algorithm>

namespace deck {

namespace {
constexpr float kR = SeaPool::kR, kHw = SeaPool::kWidth * 0.5f, kHl = SeaPool::kLength * 0.5f;
constexpr float kStep = 0.001f; // a break moves a ball 7 mm in this, a quarter of its radius
constexpr float kSpinDecay = 10.0f, kBallGrip = 0.06f, kBounce = 0.95f, kRubberGrip = 0.14f;

glm::vec3 up3(glm::vec2 v) { return {v.x, 0.0f, v.y}; }
glm::vec2 flat(glm::vec3 v) { return {v.x, v.z}; }
glm::vec2 turned(glm::vec2 v, float a) { return {v.x * std::cos(a) - v.y * std::sin(a), v.x * std::sin(a) + v.y * std::cos(a)}; }

struct Rail { glm::vec2 a, b, in; }; // the rubber's nose, and the way it faces
const std::array<Rail, 6>& rails()
{
    static const std::array<Rail, 6> r = [] {
        const float c = SeaPool::kCornerMouth / std::sqrt(2.0f), s = SeaPool::kSideMouth * 0.5f;
        return std::array<Rail, 6>{Rail{{-kHw, -kHl + c}, {-kHw, -s}, {1, 0}}, Rail{{-kHw, s}, {-kHw, kHl - c}, {1, 0}},
                                   Rail{{kHw, -kHl + c}, {kHw, -s}, {-1, 0}},  Rail{{kHw, s}, {kHw, kHl - c}, {-1, 0}},
                                   Rail{{-kHw + c, -kHl}, {kHw - c, -kHl}, {0, 1}}, Rail{{-kHw + c, kHl}, {kHw - c, kHl}, {0, -1}}};
    }();
    return r;
}
} // namespace

SeaPool::SeaPool() { rack(1); }

glm::vec2 SeaPool::pocket(int i) // foot left, foot right, side left, side right, head left, head right
{
    const float x = i % 2 ? 1.0f : -1.0f;
    const int row = i / 2 - 1;
    return row == 0 ? glm::vec2(x * (kHw + 0.025f), 0.0f) : glm::vec2(x * (kHw + 0.015f), float(row) * (kHl + 0.015f));
}

float SeaPool::restingLean() { return std::atan(kRoll * 1.4f); }

void SeaPool::rack(uint32_t seed)
{
    std::array<int, 15> order{};
    for (int i = 0; i < 15; ++i)
        order[size_t(i)] = i + 1;
    Rng rng(seed);
    for (int i = 14; i > 0; --i)
        std::swap(order[size_t(i)], order[rng.below(uint32_t(i + 1))]);
    size_t next = 0;
    for (int row = 0; row < 5; ++row)
        for (int j = 0; j <= row; ++j) {
            SeaBall b;
            b.pos = footSpot() + glm::vec2((float(j) - float(row) * 0.5f) * 2.0f, -float(row) * std::sqrt(3.0f)) * (kR * 1.0004f);
            m_balls[size_t(order[next++])] = b;
        }
    m_balls[0] = SeaBall{};
    m_balls[0].pos = headSpot() + glm::vec2(0.0f, 0.12f);
    m_events.clear();
    m_owed = 0.0f;
}

void SeaPool::strike(const SeaShot& s)
{
    SeaBall& c = m_balls[0];
    if (!c.on)
        return;
    const float side = std::clamp(s.side, -1.0f, 1.0f), height = std::clamp(s.height, -1.0f, 1.0f), speed = std::clamp(s.speed, 0.05f, 9.0f);
    const glm::vec2 d = turned(glm::normalize(s.dir), -side * 0.015f); // squirt: english pushes the ball off line
    const glm::vec3 f = up3(d), right = glm::cross(f, glm::vec3(0, 1, 0));
    // The ball may be on the move already; the cue adds to that.
    c.vel += d * speed;
    c.spin += glm::cross(right * (side * 0.5f * kR) + glm::vec3(0, height * 0.5f * kR, 0), f * speed) / (0.4f * kR * kR);
}

void SeaPool::event(SeaEvent::Kind k, int a, int b, float speed, glm::vec2 at)
{
    if (!quiet && m_events.size() < 256)
        m_events.push_back({k, a, b, speed, at});
}

bool SeaPool::still() const
{
    for (const SeaBall& b : m_balls)
        if (b.on && glm::dot(b.vel, b.vel) > 0.006f * 0.006f)
            return false;
    return true;
}

int SeaPool::left() const
{
    return int(std::count_if(m_balls.begin() + 1, m_balls.end(), [](const SeaBall& b) { return b.on; }));
}

void SeaPool::step(float dt, const glm::vec3& g)
{
    m_owed = std::min(m_owed + dt, 0.1f);
    for (; m_owed >= kStep; m_owed -= kStep)
        substep(kStep, g);
}

void SeaPool::roll(SeaBall& b, float h, const glm::vec3& g) const
{
    const float press = std::max(0.0f, -g.y);
    b.vel += flat(g) * h;
    // The cloth takes out whatever slip it can in this instant. Slip falls 3.5
    // times as fast as the speed does, the spin coming up to meet it.
    const glm::vec2 slip = b.vel + glm::vec2(kR * b.spin.z, -kR * b.spin.x);
    const float s = glm::length(slip), grip = kSlide * press * h;
    if (s > 1e-7f) {
        const glm::vec2 j = slip * std::min(1.0f / 3.5f, grip / s);
        b.vel -= j;
        b.spin.x += 2.5f / kR * j.y;
        b.spin.z -= 2.5f / kR * j.x;
    }
    if (s <= grip * 3.5f) { // rolling: the nap drags on it, and holds it still if it can
        const float v = glm::length(b.vel), drag = kRoll * press * h;
        b.vel = v > drag ? b.vel * ((v - drag) / v) : glm::vec2(0.0f);
        b.spin.x = b.vel.y / kR;
        b.spin.z = -b.vel.x / kR;
    }
    const float dy = kSpinDecay * h;
    b.spin.y = std::abs(b.spin.y) > dy ? b.spin.y - std::copysign(dy, b.spin.y) : 0.0f;
    b.pos += b.vel * h;
}

bool SeaPool::drops(const SeaBall& b, int& which) const
{
    if (std::abs(b.pos.x) <= kHw - 0.5f * kR && std::abs(b.pos.y) <= kHl - 0.5f * kR)
        return false;
    int best = 0;
    for (int p = 1; p < kPockets; ++p)
        if (glm::distance(b.pos, pocket(p)) < glm::distance(b.pos, pocket(best)))
            best = p;
    which = best;
    const float mouth = best / 2 == 1 ? 0.058f : 0.070f;
    return glm::distance(b.pos, pocket(best)) < mouth || std::abs(b.pos.x) > kHw + 0.04f || std::abs(b.pos.y) > kHl + 0.04f;
}

void SeaPool::substep(float h, const glm::vec3& g)
{
    for (int i = 0; i < kBalls; ++i) {
        SeaBall& b = m_balls[size_t(i)];
        if (!b.on)
            continue;
        roll(b, h, g);
        cushions(b, i);
        int p = 0;
        if (drops(b, p)) {
            event(SeaEvent::Kind::Pocket, i, p, glm::length(b.vel), pocket(p));
            b = SeaBall{};
            b.pos = pocket(p);
            b.on = false;
        }
    }
    for (int i = 0; i < kBalls; ++i)
        for (int j = i + 1; j < kBalls; ++j)
            collide(i, j);
}

bool SeaPool::cushions(SeaBall& b, int index)
{
    if (std::abs(b.pos.x) < kHw - kR && std::abs(b.pos.y) < kHl - kR)
        return false;
    bool hit = false;
    for (const Rail& r : rails()) {
        const glm::vec2 ab = r.b - r.a;
        const float t = glm::dot(b.pos - r.a, ab) / glm::dot(ab, ab);
        const bool face = t > 0.0f && t < 1.0f; // or a jaw
        const glm::vec2 q = r.a + ab * std::clamp(t, 0.0f, 1.0f), d = b.pos - q;
        const float dist = face ? glm::dot(d, r.in) : glm::length(d);
        if (dist >= kR || (face && dist < -kR))
            continue;
        const glm::vec2 n = face || dist < 1e-6f ? r.in : d / dist;
        const float vn = glm::dot(b.vel, n);
        b.pos = q + n * kR;
        if (vn >= 0.0f)
            continue;
        hit = true;
        // Lively at a walk, dead when hit hard, and no bounce at all in a ball just leaning there.
        const float e = std::clamp(0.88f - 0.035f * -vn, 0.6f, 0.88f) * glm::smoothstep(0.004f, 0.04f, -vn);
        const glm::vec2 along = b.vel - n * vn;
        b.vel = along - n * (vn * e);
        const glm::vec3 arm = up3(-n * kR);
        glm::vec2 slip = flat(up3(along) + glm::cross(b.spin, arm));
        slip -= n * glm::dot(slip, n);
        const float s = glm::length(slip);
        if (s > 1e-5f) {
            const glm::vec2 j = slip * (-std::min(kRubberGrip * (1.0f + e) * -vn, s / 3.5f) / s);
            b.vel += j;
            b.spin += glm::cross(arm, up3(j)) * (2.5f / (kR * kR));
        }
        if (-vn > 0.06f)
            event(SeaEvent::Kind::Cushion, index, 0, -vn, q);
    }
    return hit;
}

void SeaPool::collide(int i, int j)
{
    SeaBall &a = m_balls[size_t(i)], &b = m_balls[size_t(j)];
    if (!a.on || !b.on)
        return;
    const glm::vec2 d = b.pos - a.pos;
    const float d2 = glm::dot(d, d);
    if (d2 >= 4.0f * kR * kR || d2 < 1e-12f)
        return;
    const float dist = std::sqrt(d2);
    const glm::vec2 n = d / dist, apart = n * ((2.0f * kR - dist) * 0.5f);
    a.pos -= apart;
    b.pos += apart;
    const float closing = glm::dot(a.vel - b.vel, n);
    if (closing <= 0.0f)
        return;
    const float jn = (1.0f + kBounce * glm::smoothstep(0.003f, 0.03f, closing)) * 0.5f * closing;
    a.vel -= n * jn;
    b.vel += n * jn;
    // Throw: their skins rub.
    const glm::vec3 ra = up3(n * kR), rb = -ra;
    glm::vec2 slip = flat(up3(a.vel - b.vel) + glm::cross(a.spin, ra) - glm::cross(b.spin, rb));
    slip -= n * glm::dot(slip, n);
    const float s = glm::length(slip);
    if (s > 1e-5f) {
        const glm::vec2 k = slip * (std::min(kBallGrip * jn, s / 7.0f) / s);
        a.vel -= k;
        b.vel += k;
        a.spin -= glm::cross(ra, up3(k)) * (2.5f / (kR * kR));
        b.spin += glm::cross(rb, up3(k)) * (2.5f / (kR * kR));
    }
    if (closing > 0.03f)
        event(SeaEvent::Kind::Click, i, j, closing, (a.pos + b.pos) * 0.5f);
}

bool SeaPool::clear(glm::vec2 p, int except) const
{
    if (std::abs(p.x) > kHw - kR + 1e-4f || std::abs(p.y) > kHl - kR + 1e-4f)
        return false;
    for (int i = 0; i < kBalls; ++i)
        if (i != except && m_balls[size_t(i)].on && glm::distance(m_balls[size_t(i)].pos, p) < 2.0f * kR + 0.001f)
            return false;
    return true;
}

SeaPool::Sight SeaPool::sight(const SeaShot& shot, const glm::vec3& g) const
{
    SeaPool t = *this;
    t.quiet = true;
    t.strike(shot);
    SeaBall& c = t.m_balls[0];
    Sight s;
    s.path.push_back(c.pos);
    float gone = 0.0f;
    for (int k = 0; k < 2500; ++k) {
        const glm::vec2 was = c.pos;
        t.roll(c, kStep, g);
        gone += glm::distance(was, c.pos);
        int p = 0;
        const bool rail = t.cushions(c, 0);
        if (gone > 0.045f) {
            s.path.push_back(c.pos);
            gone = 0.0f;
        }
        s.end = c.pos;
        if (rail || drops(c, p) || glm::length(c.vel) < 0.01f)
            return s;
        for (int i = 1; i < kBalls; ++i)
            if (m_balls[size_t(i)].on && glm::distance(m_balls[size_t(i)].pos, c.pos) < 2.0f * kR) {
                s.hits = i;
                return s;
            }
    }
    return s;
}

glm::vec2 lineFor(const SeaPool& t, int ball, int pocket, float lead)
{
    const glm::vec2 b = t.balls()[size_t(ball)].pos, ghost = b - glm::normalize(SeaPool::pocket(pocket) - b) * (2.0f * kR), d = ghost - t.balls()[0].pos;
    return glm::dot(d, d) < 1e-8f ? glm::vec2(0, -1) : turned(glm::normalize(d), lead);
}

SeaPlan planShot(const SeaPool& table, const glm::vec3& g, bool inHand, uint32_t seed)
{
    Rng rng(seed);
    SeaPool base = table;
    base.quiet = true;
    struct Idea {
        SeaPlan plan;
        float ease;
    };
    std::vector<Idea> ideas;
    std::vector<glm::vec2> places{base.balls()[0].pos};
    if (inHand) { // behind the string
        places.clear();
        for (int k = 0; k < 24 && places.size() < 5; ++k) {
            const glm::vec2 p{rng.range(-0.40f, 0.40f), rng.range(kHl * 0.5f, kHl - 0.08f)};
            if (base.clear(p))
                places.push_back(p);
        }
    }
    for (const glm::vec2& at : places) {
        base.balls()[0] = SeaBall{};
        base.balls()[0].pos = at;
        auto blocked = [&](glm::vec2 a, glm::vec2 z, int skip) {
            const glm::vec2 l = z - a;
            for (int k = 1; k < SeaPool::kBalls; ++k) {
                const SeaBall& o = base.balls()[size_t(k)];
                if (k == skip || !o.on)
                    continue;
                const float t = std::clamp(glm::dot(o.pos - a, l) / glm::dot(l, l), 0.0f, 1.0f);
                if (glm::distance(o.pos, a + l * t) < 1.9f * kR)
                    return true;
            }
            return false;
        };
        for (int b = 1; b < SeaPool::kBalls; ++b) {
            const SeaBall& ball = base.balls()[size_t(b)];
            if (!ball.on)
                continue;
            for (int p = 0; p < SeaPool::kPockets; ++p) {
                const glm::vec2 out = SeaPool::pocket(p) - ball.pos, way = glm::normalize(out), ghost = ball.pos - way * (2.0f * kR), go = ghost - at;
                const float reach = glm::length(go), cut = reach > 1e-4f ? glm::dot(go / reach, way) : 0.0f;
                // A side pocket won't take a ball that comes along the rail.
                if (cut < 0.25f || (p / 2 == 1 && std::abs(way.x) < 0.45f))
                    continue;
                SeaPlan s;
                s.ball = b;
                s.pocket = p;
                s.cueAt = at;
                const float ease = cut / (0.35f + reach + glm::length(out)) - (blocked(at, ghost, b) ? 0.8f : 0.0f) - (blocked(ball.pos, SeaPool::pocket(p), b) ? 0.5f : 0.0f);
                ideas.push_back({s, ease});
            }
        }
    }
    std::sort(ideas.begin(), ideas.end(), [](const Idea& a, const Idea& b) { return a.ease > b.ease; });
    if (ideas.size() > 10)
        ideas.resize(10);
    SeaPlan best;
    best.worth = -1e9f;
    best.cueAt = places.empty() ? SeaPool::headSpot() : places.front();
    if (ideas.empty()) { // nothing on: hit something firmly
        float near = 1e9f;
        for (int b = 1; b < SeaPool::kBalls; ++b) {
            const SeaBall& o = table.balls()[size_t(b)];
            const glm::vec2 d = o.pos - best.cueAt;
            if (o.on && glm::length(d) < near && glm::length(d) > 1e-4f) {
                near = glm::length(d);
                best.shot.dir = d / near;
            }
        }
        return best;
    }
    for (const Idea& idea : ideas)
        for (float speed : {1.5f, 2.6f})
            for (float lead : {0.0f, -0.012f, 0.012f, -0.030f, 0.030f}) {
                SeaPool t = base;
                t.balls()[0] = SeaBall{};
                t.balls()[0].pos = idea.plan.cueAt;
                SeaPlan s = idea.plan;
                s.lead = lead;
                s.shot = {lineFor(t, s.ball, s.pocket, lead), speed, 0.0f, 0.0f};
                const int before = t.left();
                t.strike(s.shot);
                for (int k = 0; k < 40 && !t.still(); ++k)
                    t.step(0.05f, g);
                s.worth = float(before - t.left()) + (t.balls()[size_t(s.ball)].on ? 0.0f : 0.5f) - (t.balls()[0].on ? 0.0f : 2.0f) + idea.ease * 0.4f - std::abs(lead) * 2.0f;
                if (s.worth > best.worth)
                    best = s;
            }
    return best;
}

} // namespace deck
