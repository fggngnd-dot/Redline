// Playing pool on the promenade: where you stand, how you aim, the man you
// play, and everything on the table as it moves.
#include "Pool.h"

#include "../Night.h"
#include "../Ship.h"

#include <algorithm>
#include <chrono>

namespace deck {
using namespace pool;
using Phase = PoolMatch::Phase;

namespace {
constexpr float kR = SeaPool::kR;
glm::vec3 on(glm::vec2 p, float y = kBed + kR) { return {p.x, y, p.y}; }
glm::vec2 spun(glm::vec2 v, float a) { return {v.x * std::cos(a) - v.y * std::sin(a), v.x * std::sin(a) + v.y * std::cos(a)}; }
float ease(float dt, float rate) { return 1.0f - std::exp(-dt * rate); }
// How sharp he is for each size of stake: how far his aim strays, radians.
constexpr float kStray[layout::kDenoms] = {0.030f, 0.021f, 0.014f, 0.0095f, 0.0065f, 0.0045f};
const char* const kLost[] = {"\"The sea giveth.\" He counts it out.", "Mori bows, and pays you.", "\"You have sea legs after all.\""};
const char* const kWon[] = {"\"She leans for those who know her.\"", "Mori folds the notes away. \"Again?\"", "\"Watch the bubble, not the ball.\""};

class DeckPool : public Table {
public:
    DeckPool(const hall::Spot& s, const Kit& k, const Props& p, const People& people, uint64_t seed) : Table(s, k, p), m_people(people), m_rng(seed ^ 0x9001)
    {
        for (glm::quat& q : m_turned)
            q = glm::normalize(glm::quat(m_rng.range(-1, 1), m_rng.range(-1, 1), m_rng.range(-1, 1), m_rng.range(0.1f, 1)));
        m_mori.dress = Dress::Officer;
        m_mori.seed = 5150;
        m_mori.at = {-0.86f, 0.0f, -1.50f};
        m_mori.yaw = 0.5f;
    }
    const char* name() const override { return "pool with the second officer"; }
    bool mayLeave() const override { return !m_match.on(); }

    Seat seat() const override
    {
        // Standing at the head of the table; or down behind the cue ball, as far back as the deck allows.
        const glm::vec3 high{0.0f, 1.98f, 2.02f}, highLook{0.0f, kBed - 0.05f, -0.22f};
        const glm::vec3 c = on(m_eyeBall), d(m_eyeDir.x, 0, m_eyeDir.y);
        glm::vec3 low = c - d * 0.98f + glm::vec3(0, 0.40f, 0);
        const float x = std::clamp(low.x, -kRoomX, kRoomX);
        low.y += 0.55f * std::abs(low.x - x); // no room: up on his toes
        low.x = x;
        const float t = glm::smoothstep(0.0f, 1.0f, m_low);
        return {glm::mix(high, low, t), glm::mix(highLook, c + d * 0.45f, t), glm::mix(58.0f, 50.0f, t)};
    }

    void step(float dt, const glm::vec3& gravity, Night& night, bool playing) override
    {
        m_dt = dt;
        m_time += dt;
        m_playing = playing;
        m_g = turnToTable(gravity);
        // The lamp is a pendulum; the bubble floats uphill and is damped.
        const glm::vec2 hang{std::atan2(m_g.x, -m_g.y), std::atan2(m_g.z, -m_g.y)};
        for (int i = 0; i < 4; ++i) {
            m_swingRate += (kG / kLampDrop * (hang - m_swing) - 0.5f * m_swingRate) * dt * 0.25f;
            m_swing += m_swingRate * dt * 0.25f;
        }
        m_bubble += (-hang - m_bubble) * ease(dt, 3.0f);

        const bool was = m_match.on();
        if (was && !playing && !m_show) { // you were put off the ship, say
            m_match.concede(0);
        }
        if (m_match.phase() == Phase::Aim && m_match.turn() == 1)
            hisTurn(dt, night);
        const int before = m_match.turn();
        m_match.step(dt, m_g);
        if (m_match.turn() != before)
            newTurn();
        hear(night);
        if (const std::string call = m_match.takeCall(); !call.empty() && playing)
            night.say(call);
        if (was && m_match.phase() == Phase::Over)
            settle(night);
        // The balls turn as they roll.
        for (int i = 0; i < SeaPool::kBalls; ++i) {
            const SeaBall& b = m_match.table().balls()[size_t(i)];
            const float a = glm::length(b.spin);
            if (b.on && a > 1e-3f && !m_match.racked())
                m_turned[size_t(i)] = glm::normalize(glm::angleAxis(a * dt, b.spin / a) * m_turned[size_t(i)]);
        }
        walkMori(dt);
        // Your eye follows the ball, a little behind it.
        const SeaBall& c = m_match.table().balls()[0];
        const bool low = m_down && yours() && !m_match.inHand();
        m_low += ((low ? 1.0f : 0.0f) - m_low) * ease(dt, 6.0f);
        if (c.on && yours()) {
            m_eyeBall += (c.pos - m_eyeBall) * ease(dt, m_low < 0.1f ? 30.0f : 7.0f);
            const glm::vec2 d = m_eyeDir + (m_aim - m_eyeDir) * ease(dt, 9.0f);
            m_eyeDir = glm::length(d) > 0.05f ? glm::normalize(d) : m_aim;
        }
        m_sight = {};
        if (playing && yours() && !m_match.inHand())
            m_sight = m_match.table().sight(shot(m_power > 0.0f ? m_power : 0.45f), m_g);
    }

    void play(const Hands& h, Night& night) override
    {
        if (!m_match.on()) {
            chooseChip(h, night);
            if (h.act || h.again)
                begin(night);
            return;
        }
        if (h.again) {
            m_match.concede(0);
            settle(night);
            return;
        }
        if (!yours())
            return;
        glm::vec2 p;
        const bool cloth = pointAt(h, kBed + kR, p);
        if (m_match.inHand()) {
            if (cloth)
                m_hand = PoolMatch::behindString(p);
            if (h.click) {
                if (!m_match.place(m_hand))
                    night.say("There's a ball in the way.");
                m_down = false;
            }
            return;
        }
        const glm::vec2 cue = m_match.table().balls()[0].pos;
        if (std::exchange(m_held, false))
            m_from = h.pointer.x;
        if (m_down)
            m_aim = spun(m_base, (h.pointer.x - m_from) * 0.30f);
        else if (cloth && glm::distance(p, cue) > 0.03f)
            m_aim = glm::normalize(p - cue);
        if (h.click && !m_down) {
            m_down = true;
            m_base = m_aim;
            m_from = h.pointer.x;
        } else if (h.rightClick)
            m_down = false;
        if (h.scroll != 0.0f)
            m_height = std::clamp(m_height + (h.scroll > 0 ? 0.2f : -0.2f), -1.0f, 1.0f);
        if (h.tapBall)
            m_side = std::max(-1.0f, m_side - 0.25f);
        if (h.tapZero)
            m_side = std::min(1.0f, m_side + 0.25f);
        if (h.actHeld)
            m_power = std::min(1.0f, m_power + m_dt * 0.75f);
        if (h.actUp && m_power > 0.02f) {
            SeaShot s = shot(m_power);
            // Your arm: steady sober, less so after.
            s.dir = spun(s.dir, (m_rng.unit() + m_rng.unit() - 1.0f) * (0.0015f + 0.045f * night.drunk));
            stroke(s, night);
            m_power = m_side = m_height = 0.0f;
        }
    }

    void draw(const Stage& s) const override
    {
        const glm::vec4 paint{1, 1, 1, 0};
        auto lay = [&](const redline::Mesh* m, const glm::vec3& p, const glm::mat3& r = glm::mat3(1.0f), const glm::vec4& params = glm::vec4(0.0f)) { s.put(m, toShip(p), m_turn * r, params); };
        lay(m_things.table.get(), glm::vec3(0.0f));
        s.put(m_things.door.get(), glm::vec3(0.0f));
        s.lamp({11.72f, 2.24f, 0.0f}, glm::vec3(1.0f, 0.72f, 0.42f) * 2.4f, 4.0f);
        s.lamp({10.55f, 2.35f, 0.0f}, glm::vec3(1.0f, 0.74f, 0.46f) * 1.6f, 3.0f); // so the way out can be found
        const glm::mat3 swing(glm::rotate(glm::mat4(1.0f), m_swing.x, glm::vec3(0, 0, 1)) * glm::rotate(glm::mat4(1.0f), -m_swing.y, glm::vec3(1, 0, 0)));
        lay(m_things.lamp.get(), kLampFrom, swing);
        const glm::vec3 warm{1.0f, 0.80f, 0.55f};
        for (float z : {-0.60f, 0.60f}) {
            const glm::vec3 at = kLampFrom + swing * glm::vec3(0, -kLampDrop - 0.06f, z);
            s.spot(toShip(at), m_turn * (swing * glm::vec3(0, -1, 0)), warm * 6.5f, 3.4f, 0.90f, 0.45f);
        }
        lay(m_things.bubble.get(), kLevel + glm::vec3(std::clamp(m_bubble.x * 0.26f, -0.042f, 0.042f), 0.0042f, 0));

        const auto& balls = m_match.table().balls();
        for (int i = 0; i < SeaPool::kBalls; ++i)
            if (balls[size_t(i)].on)
                lay(m_things.balls[i].get(), on(balls[size_t(i)].pos), glm::mat3_cast(m_turned[size_t(i)]), paint);
        for (int p = 0; p < SeaPool::kPockets; ++p) // the last few down each pocket hang in its net
            for (size_t k = 0; k < std::min<size_t>(3, m_net[size_t(p)].size()); ++k) {
                const int b = m_net[size_t(p)][m_net[size_t(p)].size() - 1 - k];
                const glm::vec2 c = SeaPool::pocket(p), off = 0.016f * glm::vec2(std::cos(float(k) * 2.4f + float(p)), std::sin(float(k) * 2.4f + float(p)));
                lay(m_things.balls[b].get(), on(c + off, kBed - 0.198f + 0.046f * float(k)), glm::mat3_cast(m_turned[size_t(b)]), paint);
            }
        if (m_match.phase() == Phase::None || m_match.racked())
            lay(m_things.triangle.get(), {0, kBed, 0});
        // Beads slid across for every ball: yours to the left, his to the right, the sea's left in the middle.
        const int you = m_match.score(0), him = m_match.score(1), sea = m_match.score(2);
        for (int k = 0; k < 15; ++k) {
            const float yx = k < you ? -1.115f + 0.034f * float(k) : -0.30f + 0.034f * float(k - you);
            lay(m_things.bead[0].get(), {yx, 2.42f, -2.05f});
            const float hx = k < him ? 1.090f - 0.034f * float(k) : 0.30f - 0.034f * float(k - him);
            lay(m_things.bead[1].get(), {hx, 2.33f, -2.05f});
        }
        (void)sea;

        if (yours() && m_match.inHand())
            lay(m_things.balls[0].get(), on(m_hand), glm::mat3_cast(m_turned[0]), paint);
        if (m_playing && yours() && !m_match.inHand() && balls[0].on) {
            for (size_t k = 1; k + 1 < m_sight.path.size() && k < 40; k += 1)
                lay(m_things.dot.get(), on(m_sight.path[k], kBed + 0.0012f));
            lay(m_things.ring.get(), on(m_sight.end, kBed + 0.0012f));
            cueAt(lay, balls[0].pos, m_aim, 0.022f + 0.24f * m_power);
        }
        if (m_match.phase() == Phase::Aim && m_match.turn() == 1 && m_planned && balls[0].on && m_there)
            cueAt(lay, balls[0].pos, m_hisAim, 0.05f + 0.045f * std::sin(m_time * 4.2f));
        if (m_follow > 0.0f) // through the ball and held there a moment
            cueAt(lay, m_struckAt, m_struckDir, -0.05f);
        else if (m_match.phase() != Phase::Aim || m_match.turn() == 0 || !m_there) { // his, grounded beside him
            const glm::vec3 f{std::sin(m_mori.yaw), 0, std::cos(m_mori.yaw)}, r{-f.z, 0, f.x};
            const glm::vec3 foot = m_mori.at + r * 0.30f + f * 0.10f;
            lay(m_things.cue.get(), foot + glm::vec3(0, kCue, 0) - r * 0.04f, standing(glm::normalize(glm::vec3(0, -1, 0) + r * 0.028f)));
        }
        Person m = m_mori;
        const glm::vec3 at = toShip(m.at);
        m.at = at;
        m.yaw += m_spot.yaw;
        m_people.draw(s, m, s.world(at), m_time, m_turn * m_g); // always near: only his table knows him
    }

    void hud(Hud& h, const Night& n) const override
    {
        const float x = h.width() * 0.5f;
        constexpr auto kMid = redline::TextAlign::Center;
        using Face = Hud::Face;
        level(h, {150.0f, 330.0f});
        if (!m_match.on()) {
            if (m_match.phase() == Phase::Over) {
                const int w = m_match.winner();
                h.text(w == 0 ? "You win " + dollars(m_stake) : w == 1 ? "He wins " + dollars(m_stake) : "All square", {x, 92.0f}, 44.0f, w == 0 ? Hud::kGreen : w == 1 ? Hud::kRed : Hud::kCream, kMid, Face::Deco);
                tally(h, x);
            } else {
                h.text("Sea rules", {x, 92.0f}, 44.0f, Hud::kCream, kMid, Face::Deco);
                h.text("Any ball, any pocket. What falls after your stroke is yours. What falls by itself is the sea's.", {x, 132.0f}, 25.0f, Hud::kCream, kMid);
            }
            h.text(dollars(stake(n)) + " a game", {x, 985.0f}, 28.0f, Hud::kGold, kMid);
            h.chips(n.chip, n.cash);
            h.keys({{"Wheel", "Stake"}, {"Space", m_match.phase() == Phase::Over ? "Rack them again" : "Play Mr. Mori"}, {"E", "Leave"}});
            return;
        }
        const bool run = m_match.phase() == Phase::Run;
        h.text(run ? "Balls are live" : yours() ? m_match.racked() ? "Your break" : "Your shot" : m_match.racked() ? "His break" : "Mr. Mori to shoot", {x, 92.0f}, 44.0f, Hud::kCream, kMid, Face::Deco);
        tally(h, x);
        if (yours() && m_match.waited() > PoolMatch::kClock - 10.0f)
            h.text(std::to_string(int(PoolMatch::kClock - m_match.waited()) + 1), {x, 250.0f}, 54.0f, Hud::kRed, kMid, Face::Deco);
        if (!yours()) {
            h.keys({{"R", "Give him the game"}});
            return;
        }
        if (m_match.inHand()) {
            h.keys({{"Click", "Set the cue ball down"}, {"R", "Give him the game"}});
            return;
        }
        // Where the tip lands on the ball.
        const glm::vec2 c{h.width() - 150.0f, 900.0f};
        h.disc(c, 46.0f, {0.90f, 0.86f, 0.74f, 0.92f});
        h.ring(c, 46.0f, 2.0f, Hud::kGold);
        h.disc(c + glm::vec2(m_side, -m_height) * 23.0f, 8.0f, {0.16f, 0.36f, 0.62f, 1.0f});
        h.text(m_height > 0.05f ? "Follow" : m_height < -0.05f ? "Draw" : "Centre", {c.x, 972.0f}, 22.0f, Hud::kCream, kMid);
        if (m_power > 0.0f)
            h.meter({x - 160.0f, 930.0f}, 320.0f, m_power, Hud::kGold);
        if (m_down)
            h.keys({{"Mouse", "Aim fine"}, {"Hold Space", "Draw back"}, {"Wheel", "Draw, follow"}, {"F G", "Side"}, {"Right click", "Stand up"}, {"R", "Give up"}});
        else
            h.keys({{"Mouse", "Aim"}, {"Click", "Get down on it"}, {"Hold Space", "Draw back"}, {"Wheel", "Draw, follow"}, {"F G", "Side"}, {"R", "Give up"}});
    }

    // For pictures.
    void show(float seconds, float lean, float bow)
    {
        Night night(4);
        m_show = true;
        m_stake = 25;
        m_level = 3;
        m_match.start(8, 0);
        newTurn();
        for (float t = 0.0f; t < seconds || !(m_match.phase() == Phase::Aim && m_match.turn() == 0 && !m_match.inHand()); t += 1.0f / 60) {
            if (!m_match.on() || t > seconds + 90.0f)
                break;
            step(1.0f / 60, Ship::gravityFor(lean * std::sin(t * kTau / Ship::kPeriod), bow * std::sin(t * kTau / 8.0f)), night, false);
            if (yours() && m_match.clock() > 1.2f && t < seconds) {
                const SeaPlan p = planShot(m_match.table(), m_g, m_match.inHand(), m_rng.next());
                if (m_match.inHand() && !m_match.place(p.cueAt))
                    m_match.place({m_rng.range(-0.4f, 0.4f), 0.7f});
                m_aim = p.shot.dir;
                stroke(p.shot, night);
            } else if (yours() && m_match.inHand())
                m_match.place({0.0f, 0.62f});
        }
        const SeaPlan p = planShot(m_match.table(), m_g, false, 1);
        m_aim = m_base = m_eyeDir = p.shot.dir;
        m_eyeBall = m_match.table().balls()[0].pos;
        m_down = true;
        m_low = 1.0f;
        m_show = false;
        m_follow = 0.0f;
        m_held = true;
    }

private:
    bool yours() const { return m_match.phase() == Phase::Aim && m_match.turn() == 0; }
    int stake(const Night& n) const { return std::min({layout::kDenom[n.chip], n.tableMax()}); }
    SeaShot shot(float power) const { return {m_aim, 0.35f + 6.9f * std::pow(power, 1.6f), m_side, m_height}; }

    void begin(Night& night)
    {
        const int s = stake(night);
        if (!night.pay(s)) {
            night.say("You don't have " + dollars(s) + ".");
            return;
        }
        m_stake = s;
        m_level = 0;
        while (m_level + 1 < layout::kDenoms && layout::kDenom[m_level + 1] <= s)
            ++m_level;
        m_match.start(m_rng.next(), m_breaker);
        m_breaker = 1 - m_breaker;
        for (auto& n : m_net)
            n.clear();
        newTurn();
        night.sound("chips/stack", toShip({0.3f, kBed, 1.1f}));
    }

    void settle(Night& night) // between the two of you: the house has no part in it
    {
        if (m_show)
            return;
        const int w = m_match.winner();
        if (w == 0) {
            night.cash += m_stake * 2;
            night.won += m_stake;
        } else if (w == 1)
            night.lost += m_stake;
        else
            night.cash += m_stake;
        if (m_playing)
            night.say(w == 0 ? kLost[m_rng.below(3)] : w == 1 ? kWon[m_rng.below(3)] : "\"Then the sea wins,\" he says, and gives you your money.", 6.0f);
        night.sound(w == 1 ? "chips/slide" : "chips/pile_push", toShip({0.3f, kBed, 1.1f}));
        newTurn();
    }

    void newTurn()
    {
        m_down = m_planned = false;
        m_power = m_side = m_height = 0.0f;
        m_swingAt = 0.0f;
        m_hand = SeaPool::headSpot() + glm::vec2(0.0f, 0.12f);
        m_base = m_aim = {0.0f, -1.0f};
    }

    void stroke(const SeaShot& s, Night& night)
    {
        m_struckAt = m_match.table().balls()[0].pos;
        m_struckDir = s.dir;
        m_follow = 0.45f;
        m_first = m_match.racked();
        m_match.shoot(s);
        night.sound("pool/cue", toShip(on(m_struckAt)), std::clamp(0.25f + s.speed * 0.12f, 0.3f, 1.0f));
        m_planned = false;
    }

    void hisTurn(float dt, Night& night)
    {
        const SeaPool& t = m_match.table();
        // He looks while he walks. The thinking is done on another thread: it takes a tenth of a second.
        if (!m_planned && !m_thought.valid()) {
            const uint32_t seed = m_rng.next();
            m_thought = std::async(std::launch::async, [table = t, g = m_g, hand = m_match.inHand(), seed] { return planShot(table, g, hand, seed); });
        }
        if (m_thought.valid() && (m_show || m_thought.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
            m_plan = m_thought.get();
            m_planned = true;
            m_swingAt = 0.0f;
            m_stray = (m_rng.unit() + m_rng.unit() + m_rng.unit() - 1.5f) * 1.6f * kStray[m_level];
        }
        if (!m_planned)
            return;
        if (m_match.inHand()) {
            glm::vec2 at = m_match.racked() ? glm::vec2(m_rng.range(-0.2f, 0.2f), 0.62f) : m_plan.cueAt;
            for (int k = 0; k < 20 && !m_match.place(at); ++k)
                at = {m_rng.range(-0.42f, 0.42f), m_rng.range(0.52f, 0.92f)};
            return;
        }
        // The balls may have moved since: he aims at them where they are now.
        if (m_match.racked())
            m_hisAim = glm::normalize(SeaPool::footSpot() - t.balls()[0].pos);
        else if (m_plan.ball > 0 && t.balls()[size_t(m_plan.ball)].on)
            m_hisAim = lineFor(t, m_plan.ball, m_plan.pocket, m_plan.lead);
        else if (m_plan.ball > 0) { // it's gone: look again
            m_planned = false;
            return;
        } else
            m_hisAim = m_plan.shot.dir;
        if (!m_there && m_match.clock() < 7.0f)
            return;
        m_swingAt += dt;
        if (m_swingAt < 1.5f + 0.8f * float(m_plan.ball % 3))
            return;
        SeaShot s = m_plan.shot;
        s.dir = spun(m_hisAim, m_stray);
        if (m_match.racked())
            s.speed = 6.6f;
        stroke(s, night);
    }

    // He keeps to the gangway round the table, clear of whoever's shooting.
    void walkMori(float dt)
    {
        m_follow -= dt;
        const glm::vec2 lo{-0.90f, -1.46f}, hi{0.90f, 1.46f};
        glm::vec2 want{-0.86f, -1.46f}, face(0.0f);
        const SeaBall& c = m_match.table().balls()[0];
        const bool his = m_match.turn() == 1 && (m_match.phase() == Phase::Aim || m_follow > 0.0f);
        if (his && c.on && m_planned) {
            want = c.pos - m_hisAim * 1.25f;
            m_spotAt = want;
        } else if (his && m_follow > 0.0f)
            want = m_spotAt;
        else if (m_match.on() && m_match.turn() == 0 && m_eyeDir.y > 0.2f && m_low > 0.5f)
            want = {-0.86f, 1.46f}; // you're shooting from his end
        want = glm::clamp(want, lo, hi);
        const glm::vec2 slack{std::min(want.x - lo.x, hi.x - want.x), std::min(want.y - lo.y, hi.y - want.y)};
        if (slack.x < slack.y)
            want.x = want.x > 0 ? hi.x : lo.x;
        else
            want.y = want.y > 0 ? hi.y : lo.y;
        // Along the rectangle, the short way.
        auto along = [&](glm::vec2 p) {
            const glm::vec2 s = hi - lo;
            if (std::abs(p.y - lo.y) < 0.02f) return p.x - lo.x;
            if (std::abs(p.x - hi.x) < 0.02f) return s.x + p.y - lo.y;
            if (std::abs(p.y - hi.y) < 0.02f) return s.x + s.y + hi.x - p.x;
            return 2 * s.x + s.y + hi.y - p.y;
        };
        const float round = 2 * (hi.x - lo.x + hi.y - lo.y);
        auto at = [&](float a) {
            const glm::vec2 s = hi - lo;
            a = std::fmod(a + round, round);
            if (a < s.x) return glm::vec2(lo.x + a, lo.y);
            if (a < s.x + s.y) return glm::vec2(hi.x, lo.y + a - s.x);
            if (a < 2 * s.x + s.y) return glm::vec2(hi.x - (a - s.x - s.y), hi.y);
            return glm::vec2(lo.x, hi.y - (a - 2 * s.x - s.y));
        };
        float go = along(want) - m_path;
        go -= round * std::round(go / round);
        m_there = std::abs(go) < 0.04f;
        const float pace = m_there ? 0.0f : std::min(1.35f, 0.35f + std::abs(go) * 2.0f);
        if (!m_there) {
            const float d = std::min(pace * dt, std::abs(go));
            m_path = std::fmod(m_path + std::copysign(d, go) + round, round);
            m_mori.walk(d, pace);
        } else
            m_mori.speed = std::max(0.0f, m_mori.speed - dt * 4.0f);
        const glm::vec2 now = at(m_path), was{m_mori.at.x, m_mori.at.z};
        const glm::vec2 to = glm::mix(was, now, ease(dt, 8.0f));
        m_mori.at = {to.x, 0, to.y};
        const bool bent = his && m_there && c.on;
        if (!m_there)
            face = at(m_path + std::copysign(0.25f, go)) - to;
        else if (his)
            face = m_struck() ? m_struckDir : m_hisAim;
        else
            face = (c.on ? c.pos : glm::vec2(0.0f)) - to;
        if (glm::length(face) > 1e-3f) {
            const float yaw = std::atan2(face.x, face.y);
            m_mori.yaw += std::remainder(yaw - m_mori.yaw, kTau) * ease(dt, 7.0f);
        }
        m_mori.stance = bent ? Stance::Deal : Stance::Move;
    }
    bool m_struck() const { return m_follow > 0.0f; }

    void hear(Night& night)
    {
        int said = 0;
        for (const SeaEvent& e : m_match.takeEvents()) {
            const glm::vec3 at = toShip(on(e.at));
            if (e.kind == SeaEvent::Kind::Pocket) {
                m_net[size_t(e.other)].push_back(e.ball);
                if (e.ball == 0)
                    m_net[size_t(e.other)].pop_back(); // handed straight back
                night.sound("pool/pocket", at, std::clamp(0.45f + e.speed * 0.3f, 0.5f, 1.0f));
            } else if (++said > 5)
                continue;
            else if (e.kind == SeaEvent::Kind::Cushion)
                night.sound("pool/cushion", at, std::clamp(e.speed * 0.28f, 0.03f, 0.9f));
            else if (std::exchange(m_first, false) && e.speed > 3.5f)
                night.sound("pool/break", at, std::clamp(e.speed * 0.16f, 0.5f, 1.0f));
            else
                night.sound("pool/click", at, std::clamp(e.speed * 0.30f, 0.03f, 1.0f));
        }
    }

    static glm::mat3 standing(const glm::vec3& tipward) // a cue whose tip points this way
    {
        const glm::vec3 z = -tipward, x = glm::normalize(glm::cross(std::abs(z.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0), z));
        return {x, glm::cross(z, x), z};
    }
    // Behind the ball, butt up enough to clear the rail; steeper where the deckhouse or the ship's rail is in the way.
    template <typename Lay> void cueAt(Lay&& lay, glm::vec2 ball, glm::vec2 dir, float back) const
    {
        const glm::vec2 b = -dir;
        const float room = (kRoomX + 0.06f - ball.x * (b.x > 0 ? 1.0f : -1.0f)) / std::max(std::abs(b.x), 1e-3f);
        const float up = std::max(radians(5.5f), std::acos(std::clamp(room / (kCue + 0.25f), 0.35f, 1.0f)));
        const glm::vec3 tipward = glm::normalize(glm::vec3(dir.x * std::cos(up), -std::sin(up), dir.y * std::cos(up)));
        lay(m_things.cue.get(), on(ball) - tipward * (kR + back) + glm::vec3(0, m_height * 0.010f, 0), standing(tipward));
    }

    // A bull's-eye level: the bubble floats uphill, the balls go the other way.
    void level(Hud& h, glm::vec2 c) const
    {
        const float lean = glm::length(m_bubble), hold = SeaPool::restingLean();
        const glm::vec2 b = m_bubble / radians(10.0f);
        const redline::Rgba green{0.42f, 0.66f, 0.18f, 0.55f};
        h.disc(c, 62.0f, green);
        h.ring(c, 62.0f, 4.0f, Hud::kGold);
        h.ring(c, 62.0f * hold / radians(10.0f) + 11.0f, 1.5f, Hud::kCream.withAlpha(0.8f));
        h.disc(c + b * std::min(1.0f, 1.0f / std::max(glm::length(b), 1e-3f)) * 50.0f, 11.0f, {0.93f, 0.98f, 0.75f, 0.95f});
        char text[32];
        std::snprintf(text, sizeof text, "%.1f deg", double(degrees(lean)));
        h.text(text, {c.x, c.y + 98.0f}, 28.0f, lean > hold ? Hud::kGold : Hud::kCream, redline::TextAlign::Center);
        h.text(lean > hold ? "They'll roll" : "They'll lie", {c.x, c.y + 126.0f}, 20.0f, Hud::kCream, redline::TextAlign::Center);
    }

    void tally(Hud& h, float x) const
    {
        static const glm::vec3 kInk[8] = {{0.95f, 0.76f, 0.10f}, {0.12f, 0.24f, 0.66f}, {0.80f, 0.12f, 0.12f}, {0.36f, 0.14f, 0.50f}, {0.94f, 0.46f, 0.10f}, {0.08f, 0.44f, 0.22f}, {0.50f, 0.10f, 0.14f}, {0.09f, 0.09f, 0.10f}};
        const char* who[] = {"You", "Mr. Mori", "The sea"};
        const float at[] = {x - 430.0f, x + 430.0f, x};
        for (int k = 0; k < 3; ++k) {
            const auto& d = m_match.down(k);
            h.text(std::string(who[k]) + "  " + std::to_string(d.size()), {at[k], 146.0f}, 26.0f, k == 2 ? Hud::kCream : Hud::kGold, redline::TextAlign::Center);
            for (size_t i = 0; i < d.size(); ++i) {
                const glm::vec2 c{at[k] + (float(i) - float(d.size() - 1) * 0.5f) * 30.0f, 176.0f};
                const glm::vec3 ink = kInk[(d[i] - 1) % 8];
                const redline::Rgba dye{ink.x, ink.y, ink.z, 1.0f}, bone{0.93f, 0.90f, 0.80f, 1.0f};
                h.disc(c, 13.0f, d[i] >= 9 ? bone : dye);
                if (d[i] >= 9)
                    h.rect(c - glm::vec2(12.0f, 6.0f), {24.0f, 12.0f}, dye);
                h.disc(c, 7.0f, bone);
                h.text(std::to_string(d[i]), c + glm::vec2(0.0f, 4.0f), 11.0f, {0.05f, 0.05f, 0.05f, 1.0f}, redline::TextAlign::Center);
            }
        }
    }

    const People& m_people;
    Things m_things;
    PoolMatch m_match;
    Rng m_rng;
    std::array<glm::quat, SeaPool::kBalls> m_turned;
    std::array<std::vector<int>, SeaPool::kPockets> m_net;
    glm::vec3 m_g{0, -kG, 0};
    glm::vec2 m_swing{0.0f}, m_swingRate{0.0f}, m_bubble{0.0f};
    float m_time = 0.0f, m_dt = 1.0f / 60;
    bool m_playing = false, m_show = false, m_held = false, m_first = false;
    // You.
    glm::vec2 m_aim{0, -1}, m_base{0, -1}, m_hand{0.0f, 0.6f}, m_eyeBall{0.0f, 0.6f}, m_eyeDir{0, -1};
    float m_from = 0.0f, m_power = 0.0f, m_side = 0.0f, m_height = 0.0f, m_low = 0.0f;
    bool m_down = false;
    SeaPool::Sight m_sight;
    int m_stake = 0, m_breaker = 0, m_level = 0;
    // Him.
    Person m_mori;
    std::future<SeaPlan> m_thought;
    SeaPlan m_plan;
    glm::vec2 m_hisAim{0, -1}, m_struckAt{0.0f}, m_struckDir{0, -1}, m_spotAt{-0.86f, -1.46f};
    float m_path = 0.04f, m_swingAt = 0.0f, m_stray = 0.0f, m_follow = 0.0f;
    bool m_planned = false, m_there = true;
};
} // namespace

std::unique_ptr<Table> makePool(const hall::Spot& s, const Kit& k, const Props& p, const People& people, uint64_t seed) { return std::make_unique<DeckPool>(s, k, p, people, seed); }

void showPool(Table& t, float seconds, float lean, float bow)
{
    if (auto* p = dynamic_cast<DeckPool*>(&t))
        p->show(seconds, lean, bow);
}

} // namespace deck
