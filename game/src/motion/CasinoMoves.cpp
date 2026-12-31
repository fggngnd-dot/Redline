#include "motion/CasinoMoves.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>

#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>

namespace sandbox::motion {

using namespace redline::physics;
using redline::anim::Grip;

namespace {

const glm::vec3 kX(1, 0, 0), kY(0, 1, 0), kZ(0, 0, 1);
constexpr float kPi = 3.14159265f;

struct MoveInfo {
    const char* name;
    float seconds;
    bool loops, seated;
};
constexpr MoveInfo kMoves[] = {
    {"rail_lean", 6.0f, true, false},   {"hold_chips", 2.0f, true, false},  {"stack_chips", 2.0f, true, false},
    {"place_bet", 1.8f, false, false},  {"throw_dice", 2.4f, false, false}, {"watch", 8.0f, true, false},
    {"cheer", 1.8f, false, false},      {"groan", 1.8f, false, false},      {"seated_chips", 1.2f, true, true},
    {"hold_cards", 4.0f, true, true},   {"signal_hit", 1.0f, false, true},  {"signal_stand", 1.0f, false, true},
    {"dealer_idle", 6.0f, true, false}, {"deal", 0.9f, false, false},       {"pay_out", 1.4f, false, false},
    {"sweep", 1.2f, false, false},      {"spin_wheel", 1.8f, false, false}, {"clear_hands", 1.0f, false, false},
};
static_assert(sizeof(kMoves) / sizeof(kMoves[0]) == size_t(CasinoMove::Count), "a name for every move");

float clamp01(float x) { return std::clamp(x, 0.0f, 1.0f); }
float ease(float x)
{
    x = clamp01(x);
    return x * x * (3.0f - 2.0f * x);
}
// 0 before a, 1 after b, eased between.
float ramp(float t, float a, float b) { return ease((t - a) / std::max(b - a, 1e-4f)); }
// Up from a to b, held, down from c to d.
float window(float t, float a, float b, float c, float d) { return std::min(ramp(t, a, b), 1.0f - ramp(t, c, d)); }

struct Key {
    float t;
    glm::vec3 p;
};
// Through the keys, eased between each two (held before the first and after the last).
template <size_t N> glm::vec3 track(const std::array<Key, N>& k, float t)
{
    if (t <= k[0].t)
        return k[0].p;
    for (size_t i = 1; i < N; ++i)
        if (t < k[i].t)
            return glm::mix(k[i - 1].p, k[i].p, ease((t - k[i - 1].t) / std::max(k[i].t - k[i - 1].t, 1e-4f)));
    return k[N - 1].p;
}

float hash01(uint32_t s)
{
    s ^= s >> 16;
    s *= 0x7feb352dU;
    s ^= s >> 15;
    s *= 0x846ca68bU;
    s ^= s >> 16;
    return float(s & 0xffffff) / float(0xffffff);
}

// The moves are written with +x to the person's RIGHT (it reads better); the body faces +z, so their right is
// really -x. In and out of that space: x flipped.
glm::vec3 flip(glm::vec3 v) { return {-v.x, v.y, v.z}; }

struct Model {
    std::array<glm::vec3, BoneCount> pos{};
    std::array<glm::quat, BoneCount> rot{};
};

void solve(const HumanoidPose& pose, const HumanoidRig& rig, Model& out)
{
    for (int b = 0; b < BoneCount; ++b) {
        const int parent = humanoidBone(b).parent;
        if (parent < 0) {
            out.pos[size_t(b)] = rig.restJoint(b) + pose.pelvisOffset;
            out.rot[size_t(b)] = pose.local[size_t(b)];
        } else {
            out.pos[size_t(b)] = out.pos[size_t(parent)] + out.rot[size_t(parent)] * rig.restOffset(b);
            out.rot[size_t(b)] = out.rot[size_t(parent)] * pose.local[size_t(b)];
        }
    }
}

// Two-bone reach (as casino/TablePose and dice/DicePose do it): the end of `lower` (l2 along it) to `target`, or as
// near as the arm allows, the elbow toward `pole`.
void reach(HumanoidPose& pose, const Model& m, int upper, int lower, float l1, float l2, const glm::vec3& target, const glm::vec3& pole)
{
    const glm::vec3 root = m.pos[size_t(upper)];
    const glm::vec3 v = target - root;
    const glm::vec3 dir = glm::length(v) > 1e-4f ? glm::normalize(v) : glm::vec3(0, -1, 0);
    const float dist = std::clamp(glm::length(v), std::abs(l1 - l2) + 0.03f, (l1 + l2) * 0.995f);
    const float cosA = std::clamp((l1 * l1 + dist * dist - l2 * l2) / (2.0f * l1 * dist), -1.0f, 1.0f);
    const float sinA = std::sqrt(std::max(0.0f, 1.0f - cosA * cosA));
    glm::vec3 side = pole - dir * glm::dot(pole, dir);
    side = glm::length(side) > 1e-4f ? glm::normalize(side) : kZ;
    const glm::vec3 mid = root + (dir * cosA + side * sinA) * l1, end = root + dir * dist;
    const glm::vec3 u = glm::normalize(mid - root), f = glm::normalize(end - mid);
    glm::vec3 bend = f - u * glm::dot(f, u);
    bend = glm::length(bend) < 1e-3f ? -side : glm::normalize(bend);
    const glm::vec3 yU = -u, zU = glm::normalize(bend - yU * glm::dot(bend, yU)), xU = glm::cross(yU, zU);
    const glm::quat rU = glm::quat_cast(glm::mat3(xU, yU, zU));
    const glm::vec3 yF = -f, xF = glm::normalize(xU - yF * glm::dot(xU, yF)), zF = glm::cross(xF, yF);
    const glm::quat rF = glm::quat_cast(glm::mat3(xF, yF, zF));
    const int parent = humanoidBone(upper).parent;
    pose.local[size_t(upper)] = glm::normalize(glm::inverse(m.rot[size_t(parent)]) * rU);
    pose.local[size_t(lower)] = glm::normalize(glm::inverse(rU) * rF);
}

// The things a move works from, in right-is-+x space.
struct Ctx {
    CasinoSpot s;
    CasinoBody b;
    float rest;            // the rail's (or the felt edge's) top
    glm::vec3 restHand[2]; // where a hand lies on it
    float scale;
};

Ctx context(const CasinoSpot& spot, const CasinoBody& body)
{
    Ctx c;
    c.s = spot;
    c.s.chips = flip(spot.chips), c.s.bet = flip(spot.bet), c.s.cards = flip(spot.cards), c.s.target = flip(spot.target);
    c.b = body;
    for (int i = 0; i < 2; ++i)
        c.b.shoulder[i] = flip(body.shoulder[i]); // (0 is still the left: at -x here)
    c.b.chest = flip(body.chest), c.b.head = flip(body.head);
    c.scale = body.scale;
    c.rest = spot.railY > 0.0f ? spot.railY : spot.feltY;
    c.restHand[0] = {-0.15f, c.rest + 0.035f, spot.edgeZ + 0.07f};
    c.restHand[1] = {0.15f, c.rest + 0.035f, spot.edgeZ + 0.07f};
    return c;
}

// A hand resting on the rail or the felt's edge, palm down.
void restOn(CasinoFrame& f, const Ctx& c, int h, float drift = 0.0f)
{
    f.hand[h] = c.restHand[h] + glm::vec3(0.0f, 0.0f, drift);
    f.handOn[h] = 1.0f;
    f.palmDown[h] = 0.85f;
    f.grip[h] = Grip::Relaxed;
}

// As near to `want` as an arm from `shoulder` reaches (keeps a hand that can't get there on the line toward it).
glm::vec3 within(const glm::vec3& shoulder, const glm::vec3& want, float reach)
{
    const glm::vec3 d = want - shoulder;
    const float l = glm::length(d);
    return l > reach ? shoulder + d * (reach / l) : want;
}

// Where a shoulder goes when they lean `lean` radians forward from the waist.
glm::vec3 leanedShoulder(const Ctx& c, int h, float lean)
{
    const glm::vec3 waist(0.0f, 1.02f * c.scale, 0.0f);
    return waist + glm::angleAxis(lean, kX) * (c.b.shoulder[h] - waist);
}

// How far forward someone leans to get a hand to `p` (radians): nothing within easy reach, more past it.
float leanFor(const Ctx& c, const glm::vec3& p, int h)
{
    const float easy = 0.52f * c.scale;
    for (float lean = 0.0f; lean < 0.75f; lean += 0.025f)
        if (glm::length(p - leanedShoulder(c, h, lean)) <= easy)
            return lean;
    return 0.75f;
}

// `want`, or as near as the hand gets to it leaning as far as leanFor says.
glm::vec3 reachable(const Ctx& c, int h, const glm::vec3& want)
{
    return within(leanedShoulder(c, h, leanFor(c, want, h)), want, 0.58f * c.scale);
}

// Where a ballistic throw from `a` (at t0) lands at `b` (at t1), with a lob of `peak` metres.
glm::vec3 arc(const glm::vec3& a, const glm::vec3& b, float peak, float u)
{
    u = clamp01(u);
    glm::vec3 p = glm::mix(a, b, u);
    p.y += 4.0f * peak * u * (1.0f - u);
    return p;
}

} // namespace

const char* casinoMoveName(CasinoMove m) { return m < CasinoMove::Count ? kMoves[size_t(m)].name : "?"; }

CasinoMove casinoMoveNamed(const char* name)
{
    if (!name)
        return CasinoMove::Count;
    // "place_bet", "PlaceBet" and "placebet" all match.
    auto squash = [](const char* s) {
        std::string o;
        for (; *s; ++s)
            if (*s != '_' && *s != '-' && *s != ' ')
                o += char(std::tolower(static_cast<unsigned char>(*s)));
        return o;
    };
    const std::string want = squash(name);
    for (size_t i = 0; i < size_t(CasinoMove::Count); ++i)
        if (squash(kMoves[i].name) == want)
            return CasinoMove(i);
    return CasinoMove::Count;
}

float casinoMoveSeconds(CasinoMove m) { return m < CasinoMove::Count ? kMoves[size_t(m)].seconds : 1.0f; }
bool casinoMoveLoops(CasinoMove m) { return m < CasinoMove::Count && kMoves[size_t(m)].loops; }
bool casinoMoveSeated(CasinoMove m) { return m < CasinoMove::Count && kMoves[size_t(m)].seated; }

CasinoBody casinoBody(const HumanoidPose& pose, const HumanoidRig& rig)
{
    Model m;
    solve(pose, rig, m);
    CasinoBody b;
    // (the pose's root is the rig's rest pelvis: feet at the origin)
    b.shoulder[0] = m.pos[UpperArmL];
    b.shoulder[1] = m.pos[UpperArmR];
    b.chest = m.pos[Chest];
    b.head = m.pos[Head];
    b.scale = rig.scale();
    return b;
}

CasinoFrame casinoMove(CasinoMove m, const CasinoSpot& spot, const CasinoBody& body, float t, uint32_t seed)
{
    const Ctx c = context(spot, body);
    const float len = casinoMoveSeconds(m);
    const float jitter = hash01(seed * 2654435761u + 7u);
    float u = t;
    if (casinoMoveLoops(m))
        u = std::fmod(std::max(t + jitter * len, 0.0f), len);
    else
        u = std::clamp(t, 0.0f, len);
    const float clock = t + 13.0f * jitter; // (for little movements that don't loop with the move)
    const float felt = c.s.feltY;
    const float edge = c.s.edgeZ;

    CasinoFrame f;
    f.look = c.s.target;
    f.lookOn = 0.6f;
    f.lean = 0.12f + 0.015f * std::sin(clock * 0.7f);
    restOn(f, c, 0);
    restOn(f, c, 1);
    CasinoProps& pr = f.props;

    switch (m) {
    case CasinoMove::RailLean: {
        // Forearms on the rail, hands loosely together, the weight from foot to foot.
        f.lean = 0.62f + 0.03f * std::sin(clock * 0.45f);
        f.hand[0] = {-0.07f, c.rest + 0.05f, edge + 0.24f};
        f.hand[1] = {0.07f, c.rest + 0.055f, edge + 0.25f};
        f.palmDown[0] = f.palmDown[1] = 0.55f;
        f.sway = 0.035f * std::sin(u / len * 2.0f * kPi);
        f.look = c.s.target + glm::vec3(0.35f * std::sin(clock * 0.31f), 0.0f, 0.0f);
        f.lookOn = 0.7f;
        break;
    }
    case CasinoMove::HoldChips: {
        // A short stack in the right hand by the rail, the thumb riffling it; the left forearm on the rail.
        const float riffle = 0.006f * std::sin(u * 2.0f * kPi * 3.0f);
        f.hand[1] = {0.13f, c.rest + 0.11f + riffle, edge + 0.02f};
        f.palmDown[1] = -0.15f;
        f.grip[1] = Grip::Cup;
        f.lean = 0.22f;
        pr.chipsHeld[1] = 6;
        pr.chipsAt[1] = f.hand[1] + glm::vec3(-0.01f, -0.035f, 0.04f);
        f.look = c.s.target;
        f.lookOn = 0.65f;
        break;
    }
    case CasinoMove::StackChips: {
        // One chip at a time from the stack on the left of their spot to the one on the right.
        const glm::vec3 a = c.s.chips + glm::vec3(-0.05f, 0.0f, 0.0f), b = c.s.chips + glm::vec3(0.05f, 0.0f, 0.0f);
        const float hover = felt + 0.07f, down = felt + 0.035f;
        const std::array<Key, 7> k{{{0.0f, {a.x, hover, a.z}},
                                    {0.35f, {a.x, down, a.z}},
                                    {0.6f, {a.x, hover, a.z}},
                                    {1.0f, {b.x, hover, b.z}},
                                    {1.25f, {b.x, down, b.z}},
                                    {1.5f, {b.x, hover, b.z}},
                                    {2.0f, {a.x, hover, a.z}}}};
        f.hand[1] = reachable(c, 1, track(k, u));
        f.palmDown[1] = 0.8f;
        const bool carrying = u > 0.35f && u < 1.25f;
        f.grip[1] = carrying ? Grip::Pinch : Grip::Relaxed;
        if (carrying) {
            pr.chipsHeld[1] = 1;
            pr.chipsAt[1] = f.hand[1] + glm::vec3(0.0f, -0.03f, 0.03f);
        }
        f.lean = std::max(0.25f, leanFor(c, c.s.chips, 1));
        f.look = c.s.chips;
        f.lookOn = 0.8f;
        break;
    }
    case CasinoMove::PlaceBet: {
        // From holding a stack by the rail, out over the felt to the bet spot, set down, the hand back.
        const glm::vec3 held{0.13f, c.rest + 0.10f, edge + 0.0f};
        const glm::vec3 over{c.s.bet.x, felt + 0.07f, c.s.bet.z}, set{c.s.bet.x, felt + 0.03f, c.s.bet.z};
        const std::array<Key, 5> k{{{0.0f, held}, {0.75f, over}, {0.95f, set}, {1.15f, over}, {1.75f, c.restHand[1]}}};
        f.hand[1] = reachable(c, 1, track(k, u));
        const bool before = u < 1.0f;
        f.grip[1] = before ? Grip::Cup : (u < 1.3f ? Grip::Open : Grip::Relaxed);
        f.palmDown[1] = glm::mix(-0.15f, 0.8f, ramp(u, 0.2f, 0.8f));
        f.lean = 0.15f + (leanFor(c, c.s.bet, 1) + 0.12f) * window(u, 0.1f, 0.75f, 1.05f, 1.7f);
        if (before) {
            pr.chipsHeld[1] = 5;
            pr.chipsAt[1] = f.hand[1] + glm::vec3(-0.01f, -0.035f, 0.04f);
        } else {
            pr.chipsSet = 5;
            pr.chipsSetAt = {c.s.bet.x, felt, c.s.bet.z};
            pr.released = 1.0f;
        }
        f.look = c.s.bet;
        f.lookOn = 0.9f;
        break;
    }
    case CasinoMove::ThrowDice: {
        // Shaken in a loose fist by the chest, wound back, thrown down the table to bounce off the far wall.
        const float shakeA = 0.035f * window(u, 0.05f, 0.2f, 0.85f, 1.0f);
        const glm::vec3 shake{0.11f + shakeA * std::sin(u * 2.0f * kPi * 6.0f), c.b.chest.y - 0.18f + shakeA * std::cos(u * 2.0f * kPi * 6.0f),
                              edge + 0.04f};
        const glm::vec3 back{0.20f, c.b.chest.y - 0.08f, 0.10f};
        const glm::vec3 out = reachable(c, 1, {0.08f, c.rest + 0.20f, edge + 0.55f});
        const std::array<Key, 5> k{{{1.0f, shake}, {1.28f, back}, {1.45f, out}, {1.7f, out + glm::vec3(0.0f, -0.05f, -0.03f)}, {2.4f, c.restHand[1]}}};
        f.hand[1] = u < 1.0f ? shake : track(k, u);
        const float release = 1.42f;
        f.grip[1] = u < release ? Grip::Fist : (u < 1.9f ? Grip::Spread : Grip::Relaxed);
        f.palmDown[1] = u < release ? 0.2f : 0.9f;
        f.lean = 0.25f + 0.25f * window(u, 1.25f, 1.45f, 1.7f, 2.3f) - 0.08f * window(u, 1.0f, 1.25f, 1.3f, 1.45f);
        pr.dice = 2;
        const glm::vec3 land = glm::vec3(c.s.target.x, felt + 0.008f, c.s.target.z);
        const float flight = 0.55f;
        for (int d = 0; d < 2; ++d) {
            const glm::vec3 spread{d ? 0.035f : -0.03f, 0.0f, d ? -0.05f : 0.06f};
            if (u < release) {
                pr.diceAt[d] = f.hand[1] + glm::vec3(d ? 0.012f : -0.012f, -0.01f, 0.03f);
                pr.diceRot[d] = glm::angleAxis(u * 9.0f + float(d), glm::normalize(glm::vec3(1.0f, 0.6f, 0.3f)));
            } else {
                const float a = (u - release) / flight;
                const glm::vec3 from = out + glm::vec3(0.0f, -0.01f, 0.03f);
                // In the air, then bouncing back off the far wall and settling a little short of it.
                const glm::vec3 settle = land + spread + glm::vec3(0.0f, 0.0f, -0.25f);
                pr.diceAt[d] = a < 1.0f ? arc(from, land + spread, 0.30f, a)
                                        : arc(land + spread, settle, 0.05f * std::max(0.0f, 1.0f - (a - 1.0f)), std::min(1.0f, (a - 1.0f) * 1.6f));
                const float spin = std::min(a, 1.6f) * (14.0f + 3.0f * float(d));
                pr.diceRot[d] = glm::angleAxis(spin, glm::normalize(glm::vec3(0.8f, 0.2f * float(d), 0.5f)));
            }
        }
        if (u >= release)
            pr.released = release;
        f.look = u < 1.2f ? glm::vec3(0.1f, felt, edge + 0.6f) : c.s.target;
        f.lookOn = 0.9f;
        break;
    }
    case CasinoMove::Watch: {
        // Hands apart on the rail, the head following whatever's moving (the table moves `target`).
        f.hand[0] = c.restHand[0] + glm::vec3(-0.04f, 0.0f, 0.0f);
        f.hand[1] = c.restHand[1] + glm::vec3(0.04f, 0.0f, 0.0f);
        f.lean = 0.2f + 0.12f * window(std::fmod(u, len), 2.5f, 3.2f, 5.0f, 5.8f); // leaning in now and then
        f.sway = 0.02f * std::sin(clock * 0.5f);
        f.lookOn = 1.0f;
        break;
    }
    case CasinoMove::Cheer: {
        // Both fists up, three pumps, leaning back; then the hands back down.
        const float up = window(u, 0.0f, 0.3f, 1.3f, 1.75f);
        const float pump = 0.05f * std::sin(clamp01((u - 0.3f) / 0.9f) * 3.0f * 2.0f * kPi);
        for (int h = 0; h < 2; ++h) {
            const float sx = h ? 1.0f : -1.0f;
            const glm::vec3 high = c.b.shoulder[h] + glm::vec3(0.17f * sx, 0.50f * c.scale + pump, 0.16f);
            f.hand[h] = glm::mix(c.restHand[h], high, up);
            f.grip[h] = up > 0.3f ? Grip::Fist : Grip::Relaxed;
            f.palmDown[h] = glm::mix(0.85f, -0.3f, up);
        }
        f.lean = glm::mix(0.15f, -0.18f, up);
        f.look = c.b.head + glm::vec3(0.0f, 0.25f, 1.0f);
        f.lookOn = 0.6f * up;
        break;
    }
    case CasinoMove::Groan: {
        // The left hand to the forehead, sagging over the rail, the right hand stays on it.
        const float to = window(u, 0.0f, 0.4f, 1.3f, 1.8f);
        const glm::vec3 brow = c.b.head + glm::vec3(-0.03f, 0.07f, 0.13f) * c.scale;
        f.hand[0] = glm::mix(c.restHand[0], brow, to);
        f.palmDown[0] = glm::mix(0.85f, -0.6f, to);
        f.grip[0] = to > 0.5f ? Grip::Open : Grip::Relaxed;
        f.lean = 0.15f + 0.22f * to;
        f.look = {0.0f, felt, edge + 0.3f};
        f.lookOn = 0.7f * to;
        break;
    }
    case CasinoMove::SeatedChips: {
        // Forearms on the felt, the right hand riffling a stack at their spot.
        f.hand[0] = {-0.14f, felt + 0.035f, edge + 0.16f};
        f.palmDown[0] = 0.9f;
        const glm::vec3 at{c.s.chips.x, felt + 0.06f, c.s.chips.z};
        f.hand[1] = reachable(c, 1, at + glm::vec3(0.004f * std::sin(u * 2.0f * kPi * 2.0f), 0.008f * std::sin(u * 2.0f * kPi * 4.0f), 0.0f));
        f.palmDown[1] = 0.7f;
        f.grip[1] = Grip::Pinch;
        pr.chipsHeld[1] = 4;
        pr.chipsAt[1] = {at.x, felt, at.z + 0.03f};
        f.lean = 0.15f + leanFor(c, at, 1) * 0.5f;
        f.look = c.s.target;
        f.lookOn = 0.5f;
        break;
    }
    case CasinoMove::HoldCards: {
        // Two cards cupped low over the felt, the corners lifted for a peek now and then.
        const float peek = window(u, 1.4f, 1.8f, 2.4f, 2.8f);
        f.hand[0] = {c.s.cards.x - 0.06f, felt + 0.04f, c.s.cards.z - 0.04f};
        f.hand[1] = {c.s.cards.x + 0.06f, felt + 0.045f + 0.03f * peek, c.s.cards.z - 0.03f};
        f.palmDown[0] = 0.95f;
        f.palmDown[1] = 0.9f - 0.3f * peek;
        f.grip[0] = Grip::Flat;
        f.grip[1] = Grip::Pinch;
        pr.card = true;
        pr.cardAt = {c.s.cards.x, felt + 0.002f, c.s.cards.z};
        pr.cardRot = glm::angleAxis(-0.45f * peek, kX);
        f.lean = 0.2f + 0.12f * peek;
        f.look = peek > 0.2f ? pr.cardAt : c.s.target;
        f.lookOn = 0.55f + 0.4f * peek;
        break;
    }
    case CasinoMove::SignalHit: {
        // Two taps on the felt beside the cards with a finger.
        const glm::vec3 spot{c.s.cards.x + 0.10f, felt, c.s.cards.z + 0.02f};
        const float tap = std::max(window(u, 0.15f, 0.3f, 0.32f, 0.45f), window(u, 0.47f, 0.6f, 0.62f, 0.75f));
        const float near = window(u, 0.0f, 0.15f, 0.8f, 1.0f);
        f.hand[1] = glm::mix(c.restHand[1], spot + glm::vec3(0.0f, 0.07f - 0.05f * tap, -0.04f), near);
        f.grip[1] = near > 0.4f ? Grip::Point : Grip::Relaxed;
        f.palmDown[1] = 0.95f;
        f.look = c.s.cards;
        f.lookOn = 0.8f;
        f.lean = 0.25f;
        break;
    }
    case CasinoMove::SignalStand: {
        // A flat hand waved side to side over the cards.
        const float near = window(u, 0.0f, 0.15f, 0.8f, 1.0f);
        const float wave = 0.07f * std::sin(clamp01((u - 0.15f) / 0.6f) * 2.0f * 2.0f * kPi);
        f.hand[1] = glm::mix(c.restHand[1], glm::vec3(c.s.cards.x + wave, felt + 0.08f, c.s.cards.z - 0.04f), near);
        f.grip[1] = near > 0.4f ? Grip::Open : Grip::Relaxed;
        f.palmDown[1] = 1.0f;
        f.look = c.s.cards;
        f.lookOn = 0.8f;
        f.lean = 0.25f;
        break;
    }
    case CasinoMove::DealerIdle: {
        // Hands resting on the felt's edge, the eyes going round the players.
        f.hand[0] = {-0.17f, felt + 0.03f, edge + 0.08f};
        f.hand[1] = {0.17f, felt + 0.03f, edge + 0.08f};
        f.grip[0] = f.grip[1] = Grip::Flat;
        f.palmDown[0] = f.palmDown[1] = 1.0f;
        f.lean = 0.1f;
        f.look = {0.9f * std::sin(clock * 0.4f), felt, edge + 0.7f};
        f.lookOn = 0.8f;
        break;
    }
    case CasinoMove::Deal: {
        // The left hand on the shoe; the right pinches the top card out and slides it flat over the felt to the
        // player's spot. Out of reach, it's sent the last bit with a flick.
        const glm::vec3 shoe = c.s.cards;
        f.hand[0] = {shoe.x + 0.03f, felt + 0.10f, shoe.z - 0.02f};
        f.grip[0] = Grip::Flat;
        f.palmDown[0] = 0.6f;
        const glm::vec3 pick{shoe.x + 0.13f, felt + 0.04f, shoe.z};
        const glm::vec3 dest{c.s.target.x, felt + 0.03f, c.s.target.z};
        const glm::vec3 far = reachable(c, 1, dest);
        const std::array<Key, 5> k{{{0.0f, pick + glm::vec3(0.0f, 0.03f, -0.04f)}, {0.15f, pick}, {0.55f, far}, {0.62f, far + glm::vec3(0.0f, 0.02f, 0.0f)}, {0.9f, c.restHand[1]}}};
        f.hand[1] = track(k, u);
        f.grip[1] = u > 0.1f && u < 0.6f ? Grip::Pinch : Grip::Relaxed;
        f.palmDown[1] = 0.9f;
        f.lean = 0.12f + leanFor(c, far, 1) * window(u, 0.15f, 0.5f, 0.6f, 0.9f);
        const float release = 0.58f;
        pr.card = u > 0.1f;
        if (u < release)
            pr.cardAt = glm::vec3(f.hand[1].x, felt + 0.003f, f.hand[1].z + 0.04f);
        else {
            pr.released = release;
            const glm::vec3 from{far.x, felt + 0.003f, far.z + 0.04f};
            pr.cardAt = glm::mix(from, glm::vec3(dest.x, felt + 0.002f, dest.z), ease((u - release) / 0.15f));
        }
        const glm::vec2 way = glm::normalize(glm::vec2(dest.x - shoe.x, dest.z - shoe.z) + glm::vec2(1e-4f));
        pr.cardRot = glm::angleAxis(std::atan2(way.x, way.y), kY);
        f.look = u < 0.2f ? shoe : dest;
        f.lookOn = 0.8f;
        break;
    }
    case CasinoMove::PayOut: {
        // A stack from the rack, set down beside the winning bet, the hand back.
        const glm::vec3 rack{c.s.chips.x, felt + 0.06f, c.s.chips.z};
        const glm::vec3 beside = reachable(c, 1, glm::vec3(c.s.target.x + 0.07f, felt + 0.04f, c.s.target.z));
        const std::array<Key, 6> k{{{0.0f, c.restHand[1]}, {0.25f, rack}, {0.35f, rack + glm::vec3(0.0f, 0.04f, 0.0f)}, {0.8f, beside + glm::vec3(0.0f, 0.03f, 0.0f)},
                                    {0.92f, beside}, {1.4f, c.restHand[1]}}};
        f.hand[1] = track(k, u);
        const bool carrying = u > 0.25f && u < 0.92f;
        f.grip[1] = carrying ? Grip::Cup : Grip::Relaxed;
        f.palmDown[1] = carrying ? 0.2f : 0.85f;
        f.lean = 0.12f + leanFor(c, beside, 1) * window(u, 0.3f, 0.8f, 0.95f, 1.35f);
        if (carrying) {
            pr.chipsHeld[1] = 5;
            pr.chipsAt[1] = f.hand[1] + glm::vec3(-0.01f, -0.035f, 0.04f);
        } else if (u >= 0.92f) {
            pr.chipsSet = 5;
            pr.chipsSetAt = {beside.x, felt, beside.z + 0.03f};
            pr.released = 0.92f;
        }
        f.look = c.s.target;
        f.lookOn = 0.85f;
        break;
    }
    case CasinoMove::Sweep: {
        // A flat hand set behind the losing bet and drawn back across the felt to the rack, the chips before it.
        const glm::vec3 behind = reachable(c, 1, glm::vec3(c.s.target.x, felt + 0.03f, c.s.target.z + 0.06f));
        const glm::vec3 rack{c.s.chips.x + 0.05f, felt + 0.03f, c.s.chips.z + 0.06f};
        const std::array<Key, 5> k{{{0.0f, c.restHand[1]}, {0.3f, behind + glm::vec3(0.0f, 0.04f, 0.0f)}, {0.38f, behind}, {0.9f, rack},
                                    {1.2f, c.restHand[1]}}};
        f.hand[1] = track(k, u);
        f.grip[1] = u > 0.25f && u < 0.95f ? Grip::Flat : Grip::Relaxed;
        f.palmDown[1] = 0.6f; // (the edge of the hand to the felt)
        f.lean = 0.12f + leanFor(c, behind, 1) * window(u, 0.1f, 0.35f, 0.5f, 0.9f);
        if (u > 0.38f && u < 0.9f) {
            pr.chipsSet = 6;
            pr.chipsSetAt = {f.hand[1].x, felt, f.hand[1].z - 0.07f};
        } else if (u >= 0.9f) {
            pr.chipsSet = 6;
            pr.chipsSetAt = {rack.x, felt, rack.z - 0.07f};
            pr.released = 0.9f;
        }
        f.look = u < 0.5f ? c.s.target : rack;
        f.lookOn = 0.8f;
        break;
    }
    case CasinoMove::SpinWheel: {
        // The spindle on top of the wheel turned between finger and thumb; then the ball from the near rim,
        // flicked round against the wheel's turn.
        const glm::vec3 w = c.s.target;
        const float r = c.s.wheelRadius;
        const glm::vec3 spindle{w.x, w.y + 0.14f, w.z};
        const float twist = ramp(u, 0.3f, 0.6f);
        const glm::vec3 turning = spindle + glm::vec3(0.03f * std::cos(twist * kPi), 0.0f, -0.03f * std::sin(twist * kPi));
        const glm::vec3 rimNear{w.x - 0.08f, w.y + 0.06f, w.z - r * 0.95f};
        const glm::vec3 flick{w.x + 0.14f, w.y + 0.06f, w.z - r * 0.85f};
        const std::array<Key, 6> k{{{0.0f, c.restHand[1]}, {0.3f, spindle}, {0.6f, turning}, {0.95f, rimNear}, {1.15f, flick}, {1.8f, c.restHand[1]}}};
        f.hand[1] = reachable(c, 1, track(k, u));
        f.grip[1] = (u > 0.25f && u < 0.62f) || (u > 0.85f && u < 1.1f) ? Grip::Pinch : Grip::Relaxed;
        f.palmDown[1] = 0.7f;
        pr.wheelPush = 7.0f * window(u, 0.3f, 0.4f, 0.5f, 0.6f);
        const float release = 1.08f;
        if (u > 0.85f) {
            pr.ball = true;
            if (u < release)
                pr.ballAt = f.hand[1] + glm::vec3(0.0f, -0.02f, 0.02f);
            else {
                pr.released = release;
                const float a0 = std::atan2(f.hand[1].x - w.x, f.hand[1].z - w.z);
                const float a = a0 - 9.0f * (u - release); // round the rim, the other way to the wheel
                pr.ballAt = {w.x + r * 0.92f * std::sin(a), w.y + 0.05f, w.z + r * 0.92f * std::cos(a)};
            }
        }
        f.lean = 0.1f + leanFor(c, f.hand[1], 1) * window(u, 0.1f, 0.3f, 1.1f, 1.6f);
        f.look = w;
        f.lookOn = 0.9f;
        break;
    }
    case CasinoMove::ClearHands: {
        // A clap in front of the chest, both palms turned up and shown, then down.
        const glm::vec3 mid{0.0f, c.b.chest.y - 0.2f, 0.30f};
        for (int h = 0; h < 2; ++h) {
            const float sx = h ? 1.0f : -1.0f;
            const std::array<Key, 5> k{{{0.0f, c.restHand[h]}, {0.25f, mid + glm::vec3(0.06f * sx, 0.0f, 0.0f)}, {0.32f, mid + glm::vec3(0.015f * sx, 0.0f, 0.0f)},
                                        {0.6f, mid + glm::vec3(0.24f * sx, -0.02f, 0.0f)}, {1.0f, mid + glm::vec3(0.24f * sx, -0.04f, 0.0f)}}};
            f.hand[h] = track(k, u);
            f.grip[h] = Grip::Open;
            f.palmDown[h] = u < 0.35f ? 0.0f : (u < 0.75f ? -1.0f : glm::mix(-1.0f, 1.0f, ramp(u, 0.75f, 1.0f)));
        }
        f.look = {0.0f, c.b.head.y + 1.5f, 1.5f}; // (the eye in the sky)
        f.lookOn = 0.35f * window(u, 0.4f, 0.6f, 0.8f, 1.0f);
        f.lean = 0.05f;
        break;
    }
    case CasinoMove::Count:
        break;
    }

    // Back to the body's own space: their right is -x.
    for (int h = 0; h < 2; ++h) {
        f.hand[h] = flip(f.hand[h]);
        pr.chipsAt[h] = flip(pr.chipsAt[h]);
        pr.diceAt[h] = flip(pr.diceAt[h]);
        pr.diceRot[h] = glm::quat(pr.diceRot[h].w, pr.diceRot[h].x, -pr.diceRot[h].y, -pr.diceRot[h].z);
    }
    pr.chipsSetAt = flip(pr.chipsSetAt);
    pr.cardAt = flip(pr.cardAt);
    pr.cardRot = glm::quat(pr.cardRot.w, pr.cardRot.x, -pr.cardRot.y, -pr.cardRot.z);
    pr.ballAt = flip(pr.ballAt);
    f.look = flip(f.look);
    f.sway = -f.sway;
    return f;
}

void applyCasinoFrame(HumanoidPose& pose, const CasinoFrame& f, const HumanoidRig& rig, float blend)
{
    blend = ease(blend);
    if (blend <= 0.001f)
        return;
    const float s = rig.scale();
    HumanoidPose p = pose;
    // Leaning in over the table from the waist (sitting, more of it from the hips), breathing a little.
    const float lean = std::clamp(f.lean, -0.3f, 0.75f);
    p.local[Spine] = p.local[Spine] * glm::angleAxis(lean * 0.55f, kX);
    p.local[Chest] = p.local[Chest] * glm::angleAxis(lean * 0.45f, kX);
    p.pelvisOffset.x += f.sway;

    Model m;
    solve(p, rig, m);
    if (f.lookOn > 0.0f) { // the head to what they watch, whatever the back is doing
        const glm::vec3 d = f.look - m.pos[Head];
        const float horiz = std::sqrt(d.x * d.x + d.z * d.z);
        const float yaw = std::clamp(std::atan2(d.x, std::max(d.z, 0.05f)), -1.1f, 1.1f);
        const float pitch = std::clamp(std::atan2(-d.y, std::max(horiz, 0.05f)), -0.5f, 0.85f);
        const glm::quat want = glm::angleAxis(yaw, kY) * glm::angleAxis(pitch, kX);
        const glm::quat local = glm::normalize(glm::inverse(m.rot[Chest]) * want);
        p.local[Head] = glm::slerp(p.local[Head], local, std::clamp(f.lookOn, 0.0f, 1.0f));
        solve(p, rig, m);
    }

    // The arms: shoulder to elbow, elbow to the palm (as casino/TablePose measures them).
    const float a1 = 0.259f * s, a2 = 0.36f * s;
    HumanoidPose r = p;
    reach(r, m, UpperArmL, ForeArmL, a1, a2, f.hand[0], {0.75f, -0.55f, -0.30f});
    reach(r, m, UpperArmR, ForeArmR, a1, a2, f.hand[1], {-0.75f, -0.55f, -0.30f});
    // The forearm rolled about its own length: thumbs up at 0, palm to the felt at 1, palm up at -1.
    static const float kRoll = [] {
        const char* e = std::getenv("REDLINE_CASINO_ROLL");
        return e ? float(std::atof(e)) : 1.35f;
    }();
    r.local[ForeArmL] = r.local[ForeArmL] * glm::angleAxis(-kRoll * f.palmDown[0], kY);
    r.local[ForeArmR] = r.local[ForeArmR] * glm::angleAxis(kRoll * f.palmDown[1], kY);
    for (const int b : {UpperArmL, ForeArmL})
        p.local[size_t(b)] = glm::slerp(p.local[size_t(b)], r.local[size_t(b)], std::clamp(f.handOn[0], 0.0f, 1.0f));
    for (const int b : {UpperArmR, ForeArmR})
        p.local[size_t(b)] = glm::slerp(p.local[size_t(b)], r.local[size_t(b)], std::clamp(f.handOn[1], 0.0f, 1.0f));

    for (int b = 0; b < BoneCount; ++b)
        pose.local[size_t(b)] = glm::slerp(pose.local[size_t(b)], p.local[size_t(b)], blend);
    pose.pelvisOffset = glm::mix(pose.pelvisOffset, p.pelvisOffset, blend);
}

} // namespace sandbox::motion
