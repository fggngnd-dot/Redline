// The building sites to look at and listen to. What happens there is in
// Works.cpp, and their shapes are in WorksShapes.cpp.
#include "Works.h"

#include "../Hud.h"
#include "../Sound.h"
#include "../ship/Games.h"
#include "../ship/Gestures.h"
#include "WorksPlan.h"

#include <algorithm>
#include <cstdio>

namespace deck::tokyo {
using namespace plan;
using redline::physics::HumanoidPose;

namespace {
const glm::vec3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
glm::quat about(float a, const glm::vec3& axis) { return glm::angleAxis(a, axis); }
void set(HumanoidPose& p, int bone, const glm::quat& to, float how) { p.local[size_t(bone)] = glm::slerp(p.local[size_t(bone)], to, how); }

// Tongs back past the hip, then up and away. how: 0 ready .. 1 let go.
void tosses(HumanoidPose& p, float, float how)
{
    using namespace redline::physics;
    const float swing = how < 0.7f ? glm::mix(-0.25f, 0.75f, glm::smoothstep(0.0f, 0.7f, how)) : glm::mix(0.75f, -1.25f, glm::smoothstep(0.7f, 1.0f, how));
    set(p, UpperArmR, about(swing, X), 1.0f);
    set(p, ForeArmR, about(-0.35f - 0.3f * std::max(0.0f, -swing), X), 1.0f);
    set(p, UpperArmL, about(-0.35f, X), 1.0f);
    set(p, ForeArmL, about(-0.6f, X), 1.0f);
}
// Both hands on the gun, leaning on it.
void leans(HumanoidPose& p, float t, float how)
{
    using namespace redline::physics;
    const float shake = 0.02f * std::sin(t * 90.0f) * how;
    set(p, UpperArmR, about(-0.85f + shake, X), 1.0f);
    set(p, ForeArmR, about(-0.75f, X), 1.0f);
    set(p, UpperArmL, about(-1.05f + shake, X), 1.0f);
    set(p, ForeArmL, about(0.35f, Y) * about(-0.45f, X), 1.0f);
}
void shovels(HumanoidPose& p, float t, float)
{
    using namespace redline::physics;
    const float s = std::sin(t * 2.4f);
    set(p, UpperArmR, about(-0.55f - 0.45f * s, X), 1.0f);
    set(p, ForeArmR, about(-0.55f, X), 1.0f);
    set(p, UpperArmL, about(-0.75f - 0.35f * s, X), 1.0f);
    set(p, ForeArmL, about(0.45f, Y) * about(-0.55f, X), 1.0f);
}
} // namespace

// --- Where you look from -----------------------------------------------------------------
Eye Works::eye(const redline::Window& w, float dt)
{
    Eye e;
    if (m_mode == Mode::Rivets) { // your eyes follow the bucket a little; the mouse is its, not yours
        const glm::vec3 at = kCatcher + glm::vec3(0, 1.60f, 0), to = glm::normalize(kHeater + glm::vec3(0, 1.0f, 0) - at);
        const float k = 1.0f - std::exp(-dt * 6.0f);
        m_orbit += (m_bucket.x * 0.22f - m_orbit) * k;
        m_tilt += ((m_bucket.y - 1.3f) * 0.18f - m_tilt) * k;
        e.at = shiba(at + glm::vec3(0, 0, m_orbit * 0.5f));
        e.forward = m_turn * glm::normalize(to + glm::vec3(0, m_tilt - 0.10f, m_orbit));
        e.fov = 66.0f;
        return e;
    }
    if (w.isCursorCaptured()) {
        m_orbit = std::clamp(m_orbit - w.mouseDelta().x * 0.0022f, -1.3f, 1.3f);
        m_tilt = std::clamp(m_tilt - w.mouseDelta().y * 0.0020f, -0.8f, 0.9f);
    }
    const glm::vec3 to = glm::normalize(glm::vec3(pileX() + 1.6f, 2.6f, kRowZ) - (local(m_from) + glm::vec3(0, 1.6f, 0)));
    const float yaw = std::atan2(to.x, to.z) + m_orbit, pitch = std::asin(to.y) + m_tilt;
    e.at = m_from + glm::vec3(0, 1.60f, 0);
    e.forward = m_turn * glm::vec3(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch));
    return e;
}

// --- Shiba ---------------------------------------------------------------------------------
void Works::drawShiba(const People& people, const Stage& s, const glm::vec3& eye, float seconds) const
{
    const float far = glm::distance(eye, s.world({15.0f, 5.0f, 0.0f}));
    s.put(m_steel.get(), {0, 0, 0});
    if (far < 200.0f)
        s.put(m_detail.get(), {0, 0, 0});
    // The rig, the pile, and the ones already home.
    const float x = pileX();
    const bool lifting = m_drive == Drive::Lift, home = m_drive == Drive::Home || m_drive == Drive::Shift || m_drive == Drive::Finished;
    s.put(m_rigMesh.get(), {x, 0, kRowZ});
    for (int k = 0; k < std::min(m_row + (home ? 1 : 0), kPiles); ++k)
        s.put(m_pileMesh.get(), {kRowX + kRowStep * float(k), 0.6f, kRowZ}, yawed(0.02f * float(k % 3)));
    const float head = Pile::kDrive + 0.6f - m_pile.depth();
    float foot = head, ram = 0.0f;
    if (lifting) { // it comes up off the ground on the winch, then the hammer is let down on it
        const float up = glm::smoothstep(0.0f, 0.62f, m_t / kLifting), down = glm::smoothstep(0.75f, 1.0f, m_t / kLifting);
        const glm::mat3 tip = glm::mat3_cast(about((1.0f - up) * 1.50f, X));
        s.put(m_pileMesh.get(), glm::vec3(x, 0.18f * (1.0f - up), kRowZ + 0.3f * (1.0f - up)) + tip * glm::vec3(0, up >= 1.0f ? head : kPileLong, 0) - glm::vec3(0, (kPileLong - head) * (up >= 1.0f ? 0.0f : glm::smoothstep(0.55f, 1.0f, up)), 0), tip);
        foot = glm::mix(9.8f, head, down);
    } else if (home) {
        foot = glm::mix(0.6f, 9.8f, m_drive == Drive::Home ? glm::smoothstep(1.5f, 5.0f, m_t) : 1.0f);
    } else {
        s.put(m_pileMesh.get(), {x, head, kRowZ});
        if (m_drive == Drive::Driving && m_on[0])
            ram = 4.0f * 2.2f * m_stroke * (1.0f - m_stroke);
    }
    s.put(m_hammer.get(), {x, foot, kRowZ});
    s.put(m_ram.get(), {x, foot + 1.45f + ram, kRowZ});
    s.put(m_forge.get(), kForge);
    if (far < 120.0f)
        s.put(m_board.get(), kBookAt + glm::vec3(1.15f, 0, -0.2f), yawed(-0.25f));
    for (const Hot& h : m_hot) { // rivets, wherever they are
        if (h.r.at.x < -50.0f)
            continue;
        const glm::mat3 roll = glm::mat3_cast(about(h.r.live ? h.r.at.x * 5.0f : 1.57f, glm::normalize(glm::vec3(0.4f, 0.2f, 1.0f))));
        s.put(m_rivetMesh[std::clamp(int(h.r.hot * 4.4f), 0, 3)].get(), h.r.at, roll);
        if (h.r.hot > 0.3f)
            s.lamp(h.r.at + glm::vec3(0, 0.05f, 0), glm::vec3(1.0f, 0.28f, 0.06f) * (1.4f * h.r.hot), 2.6f);
    }
    if (!m_on[0]) {
        if (m_empty && !m_tin)
            s.put(m_tinMesh.get(), kTinAt + glm::vec3(0.1f, 0, 0.25f), yawed(0.5f));
        return;
    }

    s.put(m_lamps.get(), {0, 0, 0});
    s.put(m_embers.get(), kForge);
    const float lick = 1.0f + 0.12f * std::sin(seconds * 9.0f) + 0.08f * std::sin(seconds * 15.7f);
    s.lamp(kForge + glm::vec3(0, 0.95f, 0), glm::vec3(1.0f, 0.38f, 0.10f) * (4.5f * lick), 5.5f);
    for (const glm::vec3& p : {kFloodA, kFloodB}) {
        const glm::vec3 at = p + glm::vec3(0, kFloodUp, 0), to = glm::normalize(kLitAt - at);
        s.spot(at + to * 0.3f, to, glm::vec3(1.0f, 0.90f, 0.72f) * 95.0f, 42.0f, 0.75f, 0.42f);
    }
    if (far < 160.0f) {
        for (int f = 1; f < kFloors; ++f)
            for (float lx : {16.6f, 22.8f})
                s.lamp({lx, float(f) * kStorey + 2.85f, f == 1 ? 6.0f : 1.9f}, glm::vec3(1.0f, 0.72f, 0.42f) * 5.0f, 8.0f);
        s.lamp({5.6f, 1.4f, 8.5f}, glm::vec3(1.0f, 0.66f, 0.32f) * 2.0f, 4.0f);
    }
    if (m_flash > 0.05f) // the charge firing under the ram
        s.lamp({x, foot + 1.8f, kRowZ + 0.6f}, glm::vec3(1.0f, 0.55f, 0.20f) * (14.0f * m_flash), 9.0f);
    if (m_arc > 0.0f && far < 200.0f) {
        const float jump = 0.45f + 0.55f * std::abs(std::sin(seconds * 61.0f) * std::sin(seconds * 37.0f));
        s.lamp(kWeldAt, glm::vec3(0.62f, 0.78f, 1.0f) * (38.0f * jump), 16.0f);
        // Sparks: each falls its own arc from the joint, over and over.
        for (int k = 0; k < 26; ++k) {
            const float born = float(k) * 0.618f, t = std::fmod(seconds * 1.35f + born, 1.0f) * 0.9f, a = std::fmod(born * 7.13f, 1.0f) * kTau, v = 0.5f + 1.5f * std::fmod(born * 3.77f, 1.0f);
            const glm::vec3 p = kWeldAt + glm::vec3(std::cos(a) * v * t, 1.2f * t - 4.9f * t * t, std::sin(a) * v * t - 0.5f * t);
            s.put(m_rivetMesh[3].get(), p, glm::mat3_cast(about(a, Z)) * glm::mat3(0.16f * (1.0f - t)));
        }
    }
    if (m_mode == Mode::Rivets) { // its mouth up and toward the forge, the middle of it where the sums say
        const glm::mat3 tip = yawed(kPi * 0.5f) * glm::mat3_cast(about(0.85f, X));
        s.put(m_bucketMesh.get(), kCatcher + glm::vec3(kReach, m_bucket.y, m_bucket.x) - tip * glm::vec3(0, 0.27f, 0), tip);
    }
    if (far > 130.0f)
        return;

    // The gangs.
    auto man = [&](const glm::vec3& at, float yaw, uint32_t seed, void (*act)(HumanoidPose&, float, float) = nullptr, float how = 0.0f, Dress dress = Dress::Labourer, Stance stance = Stance::Move) {
        Person p;
        p.dress = dress;
        p.at = at;
        p.yaw = yaw;
        p.seed = seed;
        p.act = act;
        p.how = how;
        p.stance = stance;
        people.draw(s, p, eye, seconds);
    };
    man(kHeater, -kPi * 0.5f, 501, tosses, m_mode == Mode::Rivets ? m_swing : 0.35f + 0.1f * std::sin(seconds));
    man(kGunAt + glm::vec3(-0.45f, -0.9f, 0.60f), 2.6f, 502, leans, m_gun < 0.0f && m_glowing > 0.8f ? 1.0f : 0.0f);
    man(kGunAt + glm::vec3(0.75f, -0.9f, 0.55f), -2.4f, 503, gesture::watch, 1.0f);
    if (m_mode != Mode::Rivets)
        man(kCatcher + glm::vec3(-0.6f, 0, -1.3f), 1.2f, 504);
    man({x - 1.5f, 0, kRowZ + 1.6f}, 2.4f, 505, gesture::watch, 1.0f);
    man({x + 1.7f, 0, kRowZ + 1.3f}, -2.3f, 506);
    Person driver;
    driver.dress = Dress::Labourer;
    driver.stance = Stance::Sit;
    driver.at = {x + 0.92f, 1.16f, kRowZ - 4.1f};
    driver.seat = 0.45f;
    driver.seed = 507;
    people.draw(s, driver, eye, seconds);
    man(kBookAt, 0.0f, 508, nullptr, 0.0f, Dress::OldMan, Stance::Talk);
    man({3.7f, 0, 8.1f}, kPi, 509, gesture::behind, 1.0f, Dress::SuitBrown); // the site agent
    man({10.4f, 0, 8.6f}, 0.3f, 510, gesture::watch, 1.0f);
}

void Works::drawYard(const People& people, const Stage& s, const glm::vec3& eye, float seconds) const
{
    s.put(m_yardMesh.get(), {0, 0, 0});
    if (!m_on[1])
        return;
    s.put(m_yardLamps.get(), {0, 0, 0});
    s.lamp({5.7f, 4.05f, 6.5f}, glm::vec3(1.0f, 0.74f, 0.44f) * 14.0f, 13.0f);
    s.lamp({9.4f, 0.4f, -0.7f}, glm::vec3(1.0f, 0.40f, 0.10f) * (4.0f + 0.5f * std::sin(seconds * 11.0f)), 5.0f);
    for (float z : {2.6f, 6.6f})
        s.lamp({-0.25f, 1.12f, z}, glm::vec3(1.0f, 0.12f, 0.05f) * 2.2f, 4.5f);
    if (glm::distance(eye, m_yard) > 90.0f)
        return;
    auto man = [&](const glm::vec3& at, float yaw, uint32_t seed, void (*act)(HumanoidPose&, float, float), Dress dress = Dress::Labourer) {
        Person p;
        p.dress = dress;
        p.at = at;
        p.yaw = yaw;
        p.seed = seed;
        p.act = act;
        p.how = 1.0f;
        people.draw(s, p, eye, seconds);
    };
    man(kGanger, -kPi * 0.5f - 0.3f, 611, gesture::behind, Dress::OldMan);
    man(kHeap + glm::vec3(-3.1f, 0, 0.6f), 1.5f, 612, m_loading ? shovels : gesture::watch);
    man(kHeap + glm::vec3(-2.6f, 0, -1.9f), 0.9f, 613, m_loading ? shovels : nullptr);
    man({8.5f, 0, -0.2f}, 2.5f, 614, gesture::watch);
}

void Works::draw(const People& people, const Wheel* wheel, const glm::vec3& eye, float seconds, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights,
                 std::vector<glm::vec4>& bones) const
{
    if (glm::distance(eye, m_at) < 900.0f)
        drawShiba(people, Stage{m_turn, m_at, &out, &lights, &bones}, eye, seconds);
    if (glm::distance(eye, m_yard) < 400.0f)
        drawYard(people, Stage{m_yardTurn, m_yard, &out, &lights, &bones}, eye, seconds);
    if (wheel && wheel->driving() && m_hauling && m_load.left > 0.01f && (wheel->model() == Model::Lorry || wheel->model() == Model::ThreeWheeler)) {
        const bool big = wheel->model() == Model::Lorry;
        const auto& st = wheel->state();
        const Stage bed{glm::mat3_cast(st.rotation), st.position, &out, &lights, &bones};
        glm::mat3 size(1.0f);
        size[0] *= big ? 1.00f : 0.86f;
        size[1] *= (big ? 0.85f : 0.65f) * (0.12f + 0.88f * m_load.left);
        size[2] *= (big ? 2.00f : 1.50f) * (0.55f + 0.45f * m_load.left);
        bed.put(m_heap.get(), big ? glm::vec3(0, 1.14f, -1.38f) : glm::vec3(0, 0.89f, -0.77f), size);
    }
    const Stage world{glm::mat3(1.0f), glm::vec3(0.0f), &out, &lights, &bones};
    for (const Clod& c : m_clods)
        if (glm::distance(eye, c.at) < 70.0f)
            world.put(m_clodMesh.get(), c.at, yawed(c.yaw) * glm::mat3(c.size));
}

// --- Words and numbers -------------------------------------------------------------------
void Works::hud(Hud& h, const Night& night) const
{
    using redline::TextAlign;
    using Face = Hud::Face;
    const float mid = h.width() * 0.5f;
    if (m_mode == Mode::Rivets) {
        h.text(std::to_string(m_caught) + " caught", {mid, 150.0f}, 40.0f, Hud::kGold, TextAlign::Center, Face::Deco);
        h.text(std::to_string(kShift - m_thrown) + " to come, " + dollars(m_earned) + " earned" + (m_run >= 3 ? ", " + std::to_string(m_run) + " in a row" : ""), {mid, 182.0f}, 24.0f, Hud::kCream, TextAlign::Center);
        for (int k = 0; k < kDrops; ++k)
            h.disc({mid - 36.0f + 24.0f * float(k), 208.0f}, 7.0f, k < m_dropped ? Hud::kRed : Hud::kCream.withAlpha(0.3f));
        h.keys({{"Mouse", "Move the bucket"}, {"W S A D", "Or these"}, {"E", "Hand it back"}});
        return;
    }
    if (m_mode == Mode::Book) {
        const glm::vec2 at{mid + 150.0f, 250.0f}, size{660.0f, 500.0f};
        const float right = at.x + size.x - 30.0f;
        h.panel(at, size);
        h.text("How many blows?", at + glm::vec2(30.0f, 52.0f), 30.0f, Hud::kGold, TextAlign::Left, Face::Deco);
        for (int k = 0; k < PileBook::kLines; ++k) {
            const float y = at.y + 112.0f + 56.0f * float(k);
            if (k == m_pick)
                h.rect({at.x + 14.0f, y - 32.0f}, {size.x - 28.0f, 48.0f}, {0.86f, 0.66f, 0.32f, 0.16f});
            h.text(std::to_string(k + 1), {at.x + 30.0f, y}, 26.0f, Hud::kGold);
            h.text(m_book.name(k), {at.x + 62.0f, y}, 28.0f, m_bet > 0 && k == m_line ? Hud::kGreen : Hud::kCream);
            char pays[40];
            std::snprintf(pays, sizeof pays, "$1 brings $%.2f", double(m_book.odds[size_t(k)]));
            h.text(pays, {right, y}, 24.0f, Hud::kGold, TextAlign::Right);
        }
        std::string last = "Tonight's piles:";
        for (size_t k = m_counts.size() > 6 ? m_counts.size() - 6 : 0; k < m_counts.size(); ++k)
            last += "  " + std::to_string(m_counts[k]);
        h.text(last, at + glm::vec2(30.0f, 412.0f), 24.0f, Hud::kCream);
        h.text(m_bet > 0 ? dollars(m_bet) + " on " + m_book.name(m_line) : "Your bet: " + dollars(stake(m_step)), at + glm::vec2(30.0f, 462.0f), 28.0f,
               m_bet > 0 ? Hud::kGreen : night.cash >= stake(m_step) ? Hud::kCream : Hud::kRed);
        if (m_drive == Drive::Driving || m_drive == Drive::Home) {
            h.text(std::to_string(m_pile.blows()), {at.x - 110.0f, 330.0f}, 96.0f, Hud::kGold, TextAlign::Center, Face::Deco);
            h.text("blows", {at.x - 110.0f, 366.0f}, 26.0f, Hud::kCream, TextAlign::Center);
            h.meter({at.x - 190.0f, 384.0f}, 160.0f, std::min(1.0f, m_pile.depth() / Pile::kDrive), Hud::kGold);
        } else
            h.text(m_drive == Drive::Finished ? "That's the row done" : m_drive == Drive::Shift ? "Moving the rig" : m_drive == Drive::Lift ? "The next pile is going up" : "Place your bets",
                   {at.x + size.x * 0.5f, 226.0f}, 26.0f, Hud::kGold, TextAlign::Center);
        h.text(m_said, {mid, 850.0f}, 28.0f, Hud::kCream, TextAlign::Center);
        h.keys({{"1-5", "Pick"}, {"A D", "Stake"}, {"F", "Bet"}, {"E", "Step back"}});
        return;
    }
    if (m_hauling && (m_loading || m_load.left > 0.0f)) {
        h.text(m_loading ? "Loading" : "Your load", {h.width() - 60.0f, 158.0f}, 22.0f, Hud::kCream, TextAlign::Right);
        h.meter({h.width() - 240.0f, 170.0f}, 180.0f, m_load.left, m_load.left > 0.6f ? Hud::kGold : Hud::kRed);
    }
}

void Works::sound(Sound& s, const glm::vec3& ear)
{
    for (const Noise& n : m_noises)
        s.once(n.name, n.at, n.gain, n.near, n.pitch);
    m_noises.clear();
    const float d = glm::distance(ear, m_at);
    if (m_on[0] && d < 320.0f) {
        s.from("site/riveting_far", 7200, shiba({22.0f, 9.0f, 6.0f}), 0.30f, 14.0f);
        s.from("cars/truck_idle", 7201, shiba({pileX(), 2.0f, kRowZ - 6.0f}), 0.55f, 5.0f, 0.9f);
        s.from("cars/small_run", 7202, shiba({10.5f, 0.7f, -2.5f}), 0.35f, 4.0f, 0.8f); // the compressor
    } else if (!m_on[0] && d < 60.0f && m_wind > 9.0f)
        s.from("metal/groaning", 7203, shiba({19.0f, 9.0f, 6.0f}), std::min(0.7f, (m_wind - 9.0f) * 0.06f), 8.0f);
}

} // namespace deck::tokyo
