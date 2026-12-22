#include "Handwork.h"

#include "../Layout.h"

#include <algorithm>

namespace deck {
using namespace layout;

namespace {
using G = Handwork::Grip;
using Side = Handwork::Side;
using Beat = Handwork::Beat;
constexpr float kBj = kBlackjackFelt, kRo = kRouletteFelt;
constexpr glm::vec3 kMouth{0.475f, kBj + 0.050f, -0.215f}; // of the shoe, on the dealer's left
constexpr glm::vec3 kDiscards{-0.50f, kBj + 0.030f, -0.30f}, kRack{-0.08f, kBj + 0.035f, -0.40f};
constexpr float kTrack = 0.385f, kTrackY = 0.985f; // the ball's, round kWheelAt

// The hand comes and goes like a hand: slow, quick, slow (minimum jerk).
float ease(float u) { return u * u * u * (u * (6.0f * u - 15.0f) + 10.0f); }
glm::vec3 onTrack(float a) { return {kWheelAt.x + kTrack * std::cos(a), kTrackY, kWheelAt.y + kTrack * std::sin(a)}; }
Side mix(const Side& a, const Side& b, float k)
{
    return {glm::mix(a.at, b.at, k), glm::mix(a.palm, b.palm, k), glm::mix(a.in, b.in, k), b.grip, glm::mix(a.down, b.down, k)};
}

// Where a hand's fingertips are, closed as it is just now, and the part of it
// that does the work: fingertips, the pinch of finger and thumb, the hollow
// round a stick, or the flat of the palm.
Handwork::Reach reachOf(const redline::anim::GripState& grip)
{
    using namespace redline::anim;
    constexpr auto kLeft = redline::anim::Side::Left;
    const DetailRig& rig = defaultDetailRig();
    const HandPose hand = grip.pose(kLeft, rig);
    Handwork::Reach r;
    for (int f = 0; f < kFingers; ++f) {
        glm::vec3 p{0.0f}, last{0.0f};
        glm::quat turn{1, 0, 0, 0};
        for (int k = 0; k < kFingerJoints; ++k) {
            last = rig.offset[size_t(fingerBone(kLeft, f, k))];
            p += turn * last;
            turn = turn * hand.finger[size_t(f * kFingerJoints + k)];
        }
        r.tips[size_t(f)] = p + turn * (glm::normalize(last) * 0.024f);
    }
    auto pad = [&](G g) {
        if (g == G::Handle)
            return rig.offset[MiddleL1] * 0.85f + rig.spreadAxis * 0.026f;
        if (g == G::Open || g == G::Spread)
            return rig.offset[MiddleL1] + rig.spreadAxis * 0.018f;
        if (g == G::Pinch)
            return (r.tips[0] + r.tips[1]) * 0.5f;
        return (r.tips[1] + r.tips[2] + r.tips[3]) / 3.0f + rig.spreadAxis * 0.004f;
    };
    r.pad = glm::mix(pad(grip.from), pad(grip.to), glm::smoothstep(0.0f, 1.0f, grip.t));
    return r;
}
void ready(Beat& b)
{
    for (Side& s : b.side)
        if (s.down < 0.0f)
            s.down = s.grip == G::Handle ? 0.10f : s.grip == G::Open || s.grip == G::Spread ? 0.05f : 0.30f;
}
Side moved(Side s, const glm::vec3& by, G grip)
{
    s.at += by;
    s.grip = grip;
    return s;
}
} // namespace

Handwork::Handwork(Post post, glm::vec2 stand, uint32_t seed) : m_post(post), m_stand(stand), m_rng(seed)
{
    m_idle = m_rng.range(2.0f, 9.0f);
    m_now = rest(0);
    ready(m_now);
    m_from = m_now;
    m_grips.left.from = m_grips.left.to = m_now.side[0].grip;
    m_grips.right.from = m_grips.right.to = m_now.side[1].grip;
    m_reach[0] = reachOf(m_grips.left);
    m_reach[1] = reachOf(m_grips.right);
    m_look = (m_now.side[0].at + m_now.side[1].at) * 0.5f;
}

void Handwork::then(Beat b)
{
    ready(b);
    // Quick, but no quicker than an arm: 3 m/s at the most.
    const Beat& from = m_beats.empty() ? m_from : m_beats.back();
    for (int i = 0; i < 2 && m_post != Post::Stick; ++i)
        b.seconds = std::max(b.seconds, glm::distance(from.side[i].at, b.side[i].at) * 1.875f / 3.0f);
    m_beats.push_back(b);
}

void Handwork::both(float seconds, const Side& left, const Side& right, float lift)
{
    Beat b;
    b.seconds = seconds;
    b.side[0] = left;
    b.side[1] = right;
    b.lift = lift;
    then(b);
}

void Handwork::interrupt()
{
    m_beats.clear();
    m_from = m_now;
    m_t = 0.0f;
}

Beat Handwork::rest(int which) const
{
    Beat b;
    b.seconds = 0.9f;
    b.lift = 0.02f;
    const glm::vec3 me{m_stand.x, 0.0f, m_stand.y};
    auto folded = [&](float y, float z) { // the arms let down, one hand laid over the other
        b.side[0] = {me + glm::vec3(-0.045f, y, z + 0.030f), 0.75f, 1.00f, G::Relaxed, 0.95f};
        b.side[1] = {me + glm::vec3(0.030f, y - 0.005f, z), 0.75f, 1.00f, G::Relaxed, 0.95f};
    };
    switch (m_post) {
    case Post::Cards:
        if (which == 0) { // one hand over the shoe's mouth, the other by the rack
            b.side[0] = {kMouth + glm::vec3(0.02f, 0.02f, 0.0f), 0.1f, 0.0f, G::Relaxed};
            b.side[1] = {{-0.27f, kBj + 0.012f, -0.27f}, 0.15f, 0.35f, G::Relaxed};
        } else if (which == 1) { // fingertips on the table's edge
            b.side[0] = {{0.29f, kBj + 0.012f, -0.47f}, 0.1f, 0.2f, G::Relaxed};
            b.side[1] = {{-0.27f, kBj + 0.012f, -0.45f}, 0.1f, 0.2f, G::Relaxed};
        } else
            folded(0.88f, 0.25f);
        break;
    case Post::Wheel:
        b.side[0] = {{0.10f, kRo + 0.012f, -0.42f}, 0.1f, 0.3f, G::Relaxed};
        b.side[1] = {{-0.525f, 1.025f, -0.40f}, 0.1f, -0.2f, G::Relaxed}; // on the wheel's rim
        if (which == 1)
            b.side[1] = {{-0.27f, kRo + 0.012f, -0.43f}, 0.1f, 0.2f, G::Relaxed};
        else if (which == 2)
            folded(0.88f, 0.25f);
        break;
    case Post::Stick: // the butt in the right hand, the shaft lying through the left (step() puts it there)
        b.tip = which == 1 ? glm::vec3(0.30f, 1.09f, -0.12f) : glm::vec3(which ? -0.10f : 0.02f, kCrapsBed + 0.022f, -0.02f);
        b.side[1] = {{-0.09f, 1.12f, m_stand.y + 0.26f}, 0.35f, 0.95f, G::Handle};
        b.side[0] = b.side[1];
        break;
    default: // hands on the rail, or folded
        b.side[0] = {me + glm::vec3(0.20f, 1.050f, 0.31f), 0.1f, 0.35f, G::Relaxed};
        b.side[1] = {me + glm::vec3(-0.20f, 1.050f, 0.31f), 0.1f, 0.35f, G::Relaxed};
        if (which == 2)
            folded(0.88f, 0.25f);
        break;
    }
    return b;
}

float Handwork::felt() const { return m_post == Post::Cards ? kBj : m_post == Post::Wheel ? kRo : 0.0f; }

void Handwork::showEmpty()
{
    if (m_post == Post::None || m_post == Post::Stick)
        return;
    interrupt();
    Side l{{m_stand.x + 0.17f, 1.06f, m_stand.y + 0.40f}, 1.9f, 0.1f, G::Spread}, r = l;
    r.at.x = m_stand.x - 0.17f;
    both(0.45f, l, r, 0.02f);
    both(0.30f, l, r); // held
    l.palm = r.palm = 0.05f;
    both(0.38f, l, r);
    both(0.22f, l, r);
}

void Handwork::cards(const std::string& sound, const glm::vec3& at)
{
    const Beat home = rest(0);
    const Side shoe = home.side[0], by = home.side[1];
    const bool own = glm::distance(glm::vec2(at.x, at.z), kDealerCards) < 0.05f;
    const glm::vec3 mine{kDealerCards.x + 0.05f, kBj + 0.018f, kDealerCards.y + 0.01f}, yours{0.0f, kBj + 0.018f, 0.05f}; // it slides the rest
    // The left hand draws it, the right takes it over and lays it down.
    auto deal = [&](const glm::vec3& to) {
        const glm::vec3 pass{0.17f, kBj + 0.035f, -0.20f};
        both(0.15f, {kMouth, 0.1f, 0.35f, G::Pinch}, {pass + glm::vec3(-0.07f, 0.0f, 0.0f), 0.35f, 0.5f, G::Pinch}, 0.01f);
        both(0.17f, {pass + glm::vec3(0.03f, 0.0f, 0.0f), 0.2f, 0.6f, G::Pinch}, {pass + glm::vec3(-0.05f, 0.0f, 0.02f), 0.35f, 0.5f, G::Pinch}, 0.01f);
        both(0.26f, shoe, {to, 0.1f, 0.2f, G::Pinch}, 0.02f);
        both(0.08f, shoe, {to, 0.05f, 0.2f, G::Open});
    };
    if (sound == "cards/deal") {
        interrupt();
        if (own)
            deal(mine + glm::vec3(0.12f, 0.0f, 0.0f));
        else {
            deal(yours);
            if (!m_live) { // a new hand: one for the house, and the same again
                deal(mine);
                deal(yours);
                deal(mine);
            }
            m_live = true;
        }
    } else if (sound == "cards/flip") { // the hole card, over
        interrupt();
        const glm::vec3 hole = mine + glm::vec3(0.02f, 0.0f, 0.0f);
        both(0.22f, shoe, {hole, 0.0f, 0.3f, G::Pinch}, 0.03f);
        both(0.20f, shoe, {hole + glm::vec3(0.02f, 0.085f, 0.0f), 1.1f, 0.3f, G::Pinch});
        both(0.18f, shoe, {hole + glm::vec3(-0.01f, 0.0f, 0.0f), 0.2f, 0.3f, G::Open});
    } else if (sound == "cards/slide") { // the hand's over: everything into the holder on the right
        interrupt();
        both(0.34f, shoe, {{0.08f, kBj + 0.015f, 0.05f}, 0.45f, 0.5f, G::Cup}, 0.05f);
        both(0.30f, shoe, {{0.02f, kBj + 0.015f, -0.24f}, 0.45f, 0.3f, G::Cup});
        both(0.36f, shoe, {kDiscards, 0.35f, 0.0f, G::Pinch}, 0.02f);
        both(0.12f, shoe, {kDiscards, 0.2f, 0.0f, G::Open});
    } else if (m_live && sound == "chips/pile_push") { // cut from the rack, set beside the bet
        interrupt();
        const Side bet{{0.03f, kBj + 0.025f, 0.12f}, 0.2f, 0.2f, G::Pinch}, rack{kRack, 0.15f, 0.2f, G::Pinch};
        both(0.34f, shoe, rack, 0.03f);
        both(0.14f, shoe, moved(rack, {0.0f, 0.03f, 0.0f}, G::Pinch));
        both(0.46f, shoe, bet, 0.05f);
        both(0.16f, shoe, moved(bet, {0.0f, 0.02f, -0.01f}, G::Open));
        m_live = false;
    } else if (m_live && sound == "chips/slide") { // the hand goes out open and comes home round them
        interrupt();
        both(0.36f, shoe, {{0.02f, kBj + 0.022f, 0.12f}, 0.4f, 0.5f, G::Cup}, 0.05f);
        both(0.46f, shoe, {{0.0f, kBj + 0.022f, -0.24f}, 0.4f, 0.5f, G::Cup});
        both(0.24f, shoe, {kRack, 0.2f, 0.2f, G::Pinch}, 0.025f);
        both(0.12f, shoe, {kRack, 0.1f, 0.2f, G::Open});
        m_live = false;
    } else
        return;
    both(0.40f, shoe, by, 0.03f);
    m_idle = m_rng.range(5.0f, 10.0f);
}

void Handwork::wheel(const std::string& sound)
{
    const Side left = rest(0).side[0], away = rest(1).side[1];
    if (sound == "roulette/ball_launch") {
        // Pressed to the track, and flicked round it, the hand following through.
        interrupt();
        both(0.12f, left, {onTrack(-1.45f), 0.5f, 0.2f, G::Pinch}, 0.02f);
        both(0.09f, left, {onTrack(-1.10f), 0.5f, 0.3f, G::Pinch});
        both(0.09f, left, {onTrack(-0.65f), 0.4f, 0.4f, G::Point});
        both(0.34f, left, {{-0.40f, 1.10f, -0.34f}, 0.3f, 0.3f, G::Relaxed}, 0.03f);
        both(0.60f, left, away, 0.02f);
        m_idle = 26.0f; // till she fishes the ball out again
        m_wave = 7.4f;  // about when the betting closes (RouletteTable's kLastBets)
        m_out = -1.0f;
        return;
    }
    const bool paid = sound == "chips/pile_push";
    if ((!paid && sound != "chips/slide") || m_out < 0.0f) // before the ball's down, that's you moving a chip yourself
        return;
    interrupt();
    m_out = -1.0f;
    const Side drawn{{0.24f, kRo + 0.022f, -0.24f}, 0.45f, 0.6f, G::Cup};
    // The far end first, and in to the rack.
    both(0.46f, {{0.54f, kRo + 0.022f, 0.02f}, 0.45f, 0.3f, G::Cup}, away, 0.06f);
    both(0.55f, drawn, away);
    both(0.34f, {{0.22f, kRo + 0.022f, 0.08f}, 0.45f, 0.5f, G::Cup}, away, 0.05f);
    both(0.42f, drawn, away);
    if (paid) {
        const Side bet{{0.42f, kRo + 0.025f, 0.05f}, 0.2f, 0.3f, G::Pinch};
        both(0.34f, {{0.40f, kRo + 0.05f, -0.32f}, 0.15f, 0.3f, G::Pinch}, away, 0.03f);
        both(0.52f, bet, away, 0.05f);
        both(0.18f, moved(bet, {0.0f, 0.025f, -0.02f}, G::Open), away);
    }
    both(0.55f, left, away, 0.03f);
    m_idle = 4.0f;
}

void Handwork::craps(const std::string& sound, const glm::vec3& at)
{
    if (sound == "chips/stack" && at.x < -1.0f) { // the dice are out
        if (m_post == Post::Stick) { // clear of them
            interrupt();
            Beat up = rest(1);
            up.seconds = 0.35f;
            then(up);
            up.seconds = 3.2f;
            then(up);
        }
        m_live = true;
        m_idle = 8.0f;
        return;
    }
    if (!m_live || (sound != "chips/slide" && sound != "chips/pile_push"))
        return;
    m_live = false;
    interrupt();
    Beat b = rest(0);
    if (m_post == Post::Stick) { // down among the dice, drawing them back to the middle
        const glm::vec3 way[] = {{0.34f, 0.045f, 0.10f}, {0.30f, 0.022f, 0.12f}, {0.02f, 0.022f, 0.02f}};
        for (const glm::vec3& to : way) {
            b.tip = to + glm::vec3(0.0f, kCrapsBed, 0.0f);
            b.seconds = 0.45f;
            then(b);
        }
    } else { // over the rail for the chips, and back
        const Side left = b.side[0];
        const Side out{{m_stand.x - 0.16f, 0.93f, m_stand.y + 0.70f}, 0.3f, 0.2f, G::Cup};
        both(0.45f, left, out, 0.08f);
        both(0.22f, left, moved(out, {0.05f, -0.01f, -0.02f}, G::Pinch));
        both(0.45f, left, {{m_stand.x - 0.16f, 1.10f, m_stand.y + 0.36f}, 0.3f, 0.2f, G::Pinch}, 0.05f);
    }
    b = rest(0);
    b.seconds = 0.5f;
    then(b);
    m_idle = 6.0f;
}

void Handwork::listen(const std::string& sound, const glm::vec3& at)
{
    if (m_post == Post::None || std::abs(at.x) > 2.0f || std::abs(at.z) > 1.0f || at.y < 0.0f || at.y > 1.6f)
        return;
    if (m_post == Post::Cards)
        cards(sound, at);
    else if (m_post == Post::Wheel)
        wheel(sound);
    else
        craps(sound, at);
}

void Handwork::step(float dt, bool guest)
{
    if (m_post == Post::None)
        return;
    if (m_out >= 0.0f && (m_out += dt) > 45.0f)
        m_out = -1.0f;
    if (m_wave > 0.0f && (m_wave -= dt) <= 0.0f) { // "No more bets": a flat hand over the layout
        m_out = 0.0f;
        const Side away = rest(1).side[1], left = rest(1).side[0];
        interrupt();
        both(0.45f, {{0.12f, 1.00f, -0.28f}, 0.0f, 0.3f, G::Open}, away);
        both(0.70f, {{0.62f, 0.98f, -0.16f}, 0.0f, -0.2f, G::Open}, away, 0.03f);
        both(0.65f, left, away, 0.03f);
    }
    if (guest && !m_guest && !busy()) // someone to deal to
        m_idle = 0.0f;
    m_guest = guest;
    if (m_beats.empty() && (m_idle -= dt) <= 0.0f) {
        m_idle = m_rng.range(7.0f, 16.0f);
        // A hand stays by the shoe while there's a guest.
        const bool ready = guest && m_post == Post::Cards;
        Beat b = rest(ready || m_rng.unit() < 0.55f ? 0 : 1 + int(m_rng.below(2)));
        b.seconds = m_rng.range(0.8f, 1.2f);
        for (int i = 0; i < 2 && m_post != Post::Stick; ++i) // never twice in quite the same place
            b.side[i].at += glm::vec3(m_rng.range(-0.012f, 0.012f), 0.0f, m_rng.range(-0.012f, 0.012f));
        then(b);
    }
    for (float left = dt; left > 0.0f && !m_beats.empty();) {
        const Beat& to = m_beats.front();
        const float go = std::min(left, to.seconds - m_t);
        m_t += go;
        left -= go;
        const float u = std::clamp(m_t / to.seconds, 0.0f, 1.0f), k = ease(u);
        for (int i = 0; i < 2; ++i) {
            const float far = std::min(1.0f, glm::distance(m_from.side[i].at, to.side[i].at) / 0.10f);
            m_now.side[i] = mix(m_from.side[i], to.side[i], k);
            m_now.side[i].at.y += to.lift * far * std::sin(u * kPi);
        }
        m_now.tip = glm::mix(m_from.tip, to.tip, k);
        if (m_t >= to.seconds - 1e-5f) {
            m_from = m_now = to;
            m_beats.pop_front();
            m_t = 0.0f;
        }
    }
    const bool easing = m_grips.left.t < 1.0f || m_grips.right.t < 1.0f || m_grips.left.to != m_now.side[0].grip || m_grips.right.to != m_now.side[1].grip;
    if (easing) {
        m_grips.set(m_now.side[0].grip, m_now.side[1].grip);
        m_grips.step(dt);
        m_reach[0] = reachOf(m_grips.left);
        m_reach[1] = reachOf(m_grips.right);
    }
    if (m_post == Post::Stick) // it lies through the left hand
        m_now.side[0].at = m_now.side[1].at + glm::normalize(m_now.tip - m_now.side[1].at) * 0.24f;
    // The eyes go with whichever hand is working, or to you, or about the room.
    const glm::vec3 l = m_now.side[0].at, r = m_now.side[1].at;
    const glm::vec3 idle = m_guest ? glm::vec3(0.0f, 1.25f, 1.1f) : glm::vec3(m_stand.x + 0.1f, 1.0f, 0.5f);
    const glm::vec3 want = !busy() ? idle : m_post == Post::Stick ? m_now.tip : l.z > r.z ? l : r;
    m_look += (want - m_look) * std::min(1.0f, dt * 5.0f);
}

} // namespace deck
