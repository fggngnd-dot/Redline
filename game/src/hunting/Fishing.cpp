#include "Fishing.h"

#include "Island.h"
#include "World.h"

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sandbox::hunting {

using wildlife::FishInfo;
using wildlife::FishKind;
using wildlife::FishState;

namespace {

constexpr float kRodLength = 2.1f;     // a 7-foot medium spinning rod
constexpr float kReelSpeed = 0.95f;    // m of line a second, cranking steadily (a 6.2:1 reel at ~2 turns/s)
constexpr float kGravity = 9.81f;

std::string fmt(const char* f, double a, double b = 0.0, double c = 0.0)
{
    char buf[160];
    std::snprintf(buf, sizeof buf, f, a, b, c);
    return buf;
}

std::string lower(std::string s)
{
    for (char& c : s)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string poundsOunces(float kg)
{
    const float lb = kg * 2.20462f;
    const int whole = int(lb);
    const int oz = int(std::lround((lb - float(whole)) * 16.0f));
    char buf[48];
    if (whole == 0)
        std::snprintf(buf, sizeof buf, "%d oz", std::max(oz, 1));
    else
        std::snprintf(buf, sizeof buf, "%d lb %d oz", oz == 16 ? whole + 1 : whole, oz == 16 ? 0 : oz);
    return buf;
}

} // namespace

std::string Fishing::takeMessage()
{
    std::string m;
    m.swap(m_message);
    return m;
}

void Fishing::reset()
{
    m_state = RodState::Away;
    m_hooked = m_biter = 0;
    m_holding = false;
    m_lure = {};
    m_tension = 0.0f;
    m_lineLength = 0.0f;
    m_load = 0.0f;
}

float Fishing::fishStamina() const { return m_holding ? m_heldFish.stamina : m_staminaShown; }

int Fishing::creelValue() const
{
    int v = 0;
    for (const Catch& c : creel)
        v += c.value;
    return v;
}

void Fishing::linePoints(std::vector<glm::vec3>& out) const
{
    out.clear();
    if (m_state < RodState::Flying || m_state == RodState::Holding)
        return;
    const glm::vec3 end = bobber() && m_state != RodState::Flying && m_state != RodState::Hooked ? m_bobberPos : m_lurePos;
    const float len = glm::distance(m_tip, end);
    // Slack line sags between the tip and the water; tight line runs straight.
    const float sag = len * 0.07f * (1.0f - std::min(1.0f, m_tension / 4.0f));
    for (int i = 0; i < 8; ++i) {
        const float t = float(i) / 7.0f;
        out.push_back(glm::mix(m_tip, end, t) - glm::vec3(0.0f, sag * 4.0f * t * (1.0f - t), 0.0f));
    }
}

float Fishing::lureDepth(float bottomDepth) const
{
    switch (m_lureKind) {
    case wildlife::LureWorm: return std::min(0.9f, bottomDepth - 0.1f); // the bobber set at three feet
    case wildlife::LureCutbait: return bottomDepth - 0.05f;
    default: return bottomDepth - 0.05f;
    }
}

void Fishing::rodGeometry(glm::vec3 feet, float yaw, float dt)
{
    (void)yaw;
    const glm::vec3 fwd(std::sin(m_facing), 0.0f, std::cos(m_facing));
    const glm::vec3 right(-fwd.z, 0.0f, fwd.x);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    // How high the rod is held: low and forward fishing, up with the right mouse, back
    // over the shoulder loading a cast, snapped forward letting it go.
    float lift = 0.32f;
    if (m_state == RodState::Ready || m_state == RodState::Holding)
        lift = 0.45f;
    else if (m_state == RodState::Loading)
        lift = 0.62f + 0.55f * m_load; // past vertical: loaded behind
    else if (m_state == RodState::Flying)
        lift = 0.25f;
    else if (m_state == RodState::Hooked)
        lift = 0.5f;
    if (m_upHeld && m_state != RodState::Loading)
        lift += 0.3f;
    m_rodLift = glm::mix(m_rodLift, lift, std::min(1.0f, dt * (m_state == RodState::Flying ? 18.0f : 7.0f)));
    const float angle = m_rodLift * glm::half_pi<float>(); // 0 level .. pi/2 up .. past it: behind
    const glm::vec3 dir = glm::normalize(fwd * std::cos(angle) + up * std::sin(angle) + right * 0.12f);
    m_reelHand = feet + up * 1.08f + fwd * 0.30f + right * 0.16f;
    m_butt = m_reelHand - dir * 0.32f;
    m_gripHand = m_reelHand + dir * 0.06f - right * 0.07f - up * 0.07f; // the left hand on the crank below
    glm::vec3 tip = m_reelHand + dir * (kRodLength - 0.32f);
    // The blank bends toward the line under load (and whips when casting).
    float bend = m_state == RodState::Loading ? 0.2f * m_load : std::min(0.85f, m_tension / std::max(m_strength, 1.0f) * 1.8f);
    m_bend = glm::mix(m_bend, bend, std::min(1.0f, dt * 10.0f));
    if (m_state >= RodState::Flying && m_state != RodState::Holding) {
        glm::vec3 toLure = m_lurePos - tip;
        const float l = glm::length(toLure);
        if (l > 0.01f)
            tip += (toLure / l) * (m_bend * 0.55f) - dir * (m_bend * 0.12f);
    }
    m_tip = tip;
}

void Fishing::hold(const wildlife::Fish& f)
{
    m_heldFish = f;
    m_heldFish.state = FishState::Landed;
    m_holding = true;
    m_state = RodState::Holding;
    m_hooked = 0;
    m_tension = 0.0f;
}

void Fishing::stage(int scene, const World& world, wildlife::FishSystem& fish, glm::vec3 feet, glm::vec2 out)
{
    owned = true;
    m_lockFacing = true;
    m_facing = std::atan2(out.x, out.y);
    const glm::vec3 o(out.x, 0.0f, out.y);
    m_lureKind = scene == 0 ? wildlife::LureWorm : wildlife::LureCrankbait;
    float surface = kWaterLevel;
    const glm::vec3 far = feet + o * 9.0f;
    wildlife::watersAt(world, glm::vec2(far.x, far.z), &surface);
    m_surface = surface;
    m_state = RodState::Ready;
    if (scene == 0) {
        // The rod out, a bobber 7 m out, and fish about: a school of bluegill and a bass.
        m_state = RodState::Fishing;
        m_lurePos = feet + o * 7.0f;
        m_lurePos.y = surface - 0.8f;
        m_bobberPos = glm::vec3(m_lurePos.x, surface + 0.02f, m_lurePos.z);
        m_lineLength = 8.0f;
        m_sinceSplash = 10.0f;
        const glm::vec3 side(o.z, 0.0f, -o.x);
        for (int i = 0; i < 7; ++i)
            fish.spawn(world, wildlife::FishKind::Bluegill, feet + o * (3.5f + 0.5f * float(i % 3)) + side * (float(i) * 0.4f - 1.2f), 19.0f + float(i));
        fish.spawn(world, wildlife::FishKind::LargemouthBass, feet + o * 5.0f - side * 1.5f, 46.0f);
    } else if (scene == 1) {
        // A bass on, 9 m out, pulling hard: the rod bowed over.
        const uint32_t id = fish.spawn(world, wildlife::FishKind::LargemouthBass, far, 50.0f);
        if (wildlife::Fish* f = fish.find(id)) {
            f->state = FishState::Hooked;
            f->stamina = 0.75f;
            f->run = glm::normalize(o + glm::vec3(o.z, 0.0f, -o.x) * 0.6f);
            f->beat = 1.0f;
            f->timer = 30.0f;
            f->position.y = surface - 0.3f;
            m_hooked = id;
            m_state = RodState::Hooked;
            m_lineLength = glm::distance(feet + glm::vec3(0.0f, 2.2f, 0.0f), f->position) - 0.3f;
            m_lurePos = f->position;
            m_tension = m_drag;
        }
    } else {
        // Landed: a fine largemouth held up.
        wildlife::Fish f;
        f.kind = wildlife::FishKind::LargemouthBass;
        f.cm = 52.0f;
        f.kg = wildlife::fishWeightKg(f.kind, f.cm);
        hold(f);
    }
    rodGeometry(feet, m_facing, 1.0f);
}

bool Fishing::step(const FishingInput& in, const World& world, wildlife::FishSystem& fish, glm::vec3 feet, float yaw, bool onFoot,
                   bool licensed, float dt)
{
    m_prompt.clear();
    m_lure.splash = 0.0f;
    m_upHeld = in.rodUpHeld;
    if (!onFoot || !owned) {
        if (m_hooked)
            if (wildlife::Fish* f = fish.find(m_hooked))
                f->state = FishState::Flee;
        if (m_state != RodState::Away)
            reset();
        return false;
    }
    const glm::vec2 aimFlat(in.aim.x, in.aim.z);
    if (m_state >= RodState::Ready && glm::length(aimFlat) > 0.05f && !m_lockFacing)
        m_facing = std::atan2(aimFlat.x, aimFlat.y);
    else if (m_state == RodState::Away)
        m_facing = yaw;
    const glm::vec3 fwd(std::sin(m_facing), 0.0f, std::cos(m_facing));

    // Water within a cast in front of you?
    bool nearWater = false;
    for (float d = 1.0f; d <= 14.0f && !nearWater; d += 1.0f)
        nearWater = wildlife::watersAt(world, glm::vec2(feet.x, feet.z) + glm::vec2(std::sin(yaw), std::cos(yaw)) * d) !=
                    wildlife::WaterNone;

    if (in.lureStep != 0 && (m_state == RodState::Ready || m_state == RodState::Away)) {
        m_lureKind = (m_lureKind + in.lureStep + wildlife::LureCount) % wildlife::LureCount;
        say(std::string("Tied on: ") + wildlife::lureName(m_lureKind));
    }

    // With the equipment wheel the rod follows his hands: picked on the wheel it's out (cast
    // where there's water); put away on the wheel (or X), it goes, whatever was on the line.
    if (in.gearRod == 1 && m_state == RodState::Away) {
        m_state = RodState::Ready;
        m_rodLift = 0.1f;
        if (!licensed)
            say("No fishing licence on you: the warden fines anyone keeping fish without one.");
    } else if (in.gearRod == 0 && m_state != RodState::Away) {
        if (m_state == RodState::Hooked)
            say("Rod away: the fish is gone.");
        m_state = RodState::Away;
        return false;
    }
    switch (m_state) {
    case RodState::Away:
        if (nearWater && in.gearRod < 0) {
            m_prompt = "Press E to get the rod out";
            if (in.toggle) {
                m_state = RodState::Ready;
                m_rodLift = 0.1f;
                if (!licensed)
                    say("No fishing licence on you: the warden fines anyone keeping fish without one.");
            }
        }
        if (m_state == RodState::Away)
            return false;
        break;
    case RodState::Ready:
        m_prompt = std::string("Hold left mouse to cast (") + wildlife::lureName(m_lureKind) + ", wheel to change)" +
                   (in.gearRod < 0 ? ", E to put the rod away" : "");
        if (in.toggle && in.gearRod < 0) {
            m_state = RodState::Away;
            return false;
        }
        if (in.castHeld) {
            m_state = RodState::Loading;
            m_load = 0.0f;
        }
        break;
    case RodState::Loading:
        m_load = std::min(1.0f, m_load + dt / 1.1f);
        m_prompt = "Let go to cast";
        if (!in.castHeld) {
            // Away it goes: the lure leaves the tip at up to ~22 m/s, a little above the aim.
            const float pitch = std::clamp(std::asin(std::clamp(in.aim.y, -1.0f, 1.0f)) + 0.45f, 0.15f, 1.0f);
            const float weight = m_lureKind == wildlife::LureSpoon || m_lureKind == wildlife::LureJig ? 1.1f
                                 : m_lureKind == wildlife::LureWorm                                    ? 0.75f
                                                                                                       : 0.95f;
            const float speed = (5.0f + 17.0f * m_load) * weight;
            m_lurePos = m_tip;
            m_lureVel = (fwd * std::cos(pitch) + glm::vec3(0.0f, std::sin(pitch), 0.0f)) * speed;
            m_state = RodState::Flying;
            m_onLand = false;
        }
        break;
    case RodState::Flying: {
        m_lureVel.y -= kGravity * dt;
        m_lureVel *= 1.0f - 0.22f * dt; // air drag on the lure and line
        m_lurePos += m_lureVel * dt;
        m_lineLength = glm::distance(m_tip, m_lurePos);
        const glm::vec2 xz(m_lurePos.x, m_lurePos.z);
        float surface = kWaterLevel;
        const bool wet = wildlife::watersAt(world, xz, &surface) != wildlife::WaterNone;
        const float ground = world.island().heightAt(xz);
        if (wet && m_lurePos.y <= surface) {
            m_lurePos.y = surface;
            m_surface = surface;
            m_lure.splash = m_lureKind == wildlife::LureWorm ? 0.25f : 0.15f;
            m_bobberPos = m_lurePos;
            m_lureVel = glm::vec3(0.0f);
            m_state = RodState::Fishing;
            m_sinceSplash = 0.0f;
            m_onBottom = false;
        } else if (!wet && m_lurePos.y <= ground) {
            m_lurePos.y = ground;
            m_lureVel = glm::vec3(0.0f);
            m_state = RodState::Fishing;
            m_onLand = true;
            say("On the bank. Reel it in and try again.");
        }
        break;
    }
    case RodState::Fishing: {
        m_sinceSplash += dt;
        const glm::vec2 xz(m_lurePos.x, m_lurePos.z);
        float surface = kWaterLevel;
        const bool wet = !m_onLand && wildlife::watersAt(world, xz, &surface) != wildlife::WaterNone;
        const float bottom = world.island().heightAt(xz);
        const float depth = wet ? std::max(0.15f, surface - bottom) : 0.0f;
        m_surface = surface;
        // Reeling draws the lure toward the rod tip; letting it sit, it settles to its depth.
        glm::vec3 vel(0.0f);
        const bool reeling = in.castHeld;
        const glm::vec2 toTip(m_tip.x - m_lurePos.x, m_tip.z - m_lurePos.z);
        const float flat = glm::length(toTip);
        if (reeling && flat > 0.01f) {
            const glm::vec2 h = toTip / flat * kReelSpeed;
            vel.x = h.x;
            vel.z = h.y;
            m_lineLength = std::max(0.0f, m_lineLength - kReelSpeed * dt);
        }
        if (wet) {
            const float y = surface - m_lurePos.y; // depth now
            float wantDepth = 0.0f, rate = 0.0f;
            switch (m_lureKind) {
            case wildlife::LureWorm: wantDepth = lureDepth(depth); rate = 0.5f; break;
            case wildlife::LureSpinner: wantDepth = reeling ? 0.5f : depth; rate = reeling ? 0.6f : 0.25f; break;
            case wildlife::LureCrankbait: wantDepth = reeling ? std::min(2.2f, depth - 0.1f) : 0.0f; rate = reeling ? 0.5f : 0.2f; break;
            case wildlife::LureSpoon: wantDepth = reeling ? 1.0f : depth; rate = reeling ? 0.4f : 0.5f; break;
            case wildlife::LureJig: wantDepth = depth; rate = 0.6f; break;
            case wildlife::LureCutbait: wantDepth = depth; rate = 0.8f; break;
            default: break;
            }
            wantDepth = std::clamp(wantDepth, 0.0f, std::max(0.0f, depth - 0.04f));
            vel.y = std::clamp((y - wantDepth) * 2.0f, -rate, rate); // + deeper is lower y
            if (in.rodUpPressed && m_lureKind == wildlife::LureJig)
                m_jigHop = 0.35f; // lift the rod: the jig hops off the bottom
            if (m_jigHop > 0.0f) {
                vel.y = 1.1f;
                m_jigHop -= dt;
            }
            m_onBottom = y >= depth - 0.08f;
            if (m_lureKind == wildlife::LureWorm) {
                // The bobber sits on the surface, the worm hanging beneath it.
                m_bobberPos = glm::vec3(m_lurePos.x, surface + 0.02f, m_lurePos.z);
                if (m_biteWindow > 0.0f)
                    m_bobberPos.y -= 0.12f; // under it goes
            }
        } else {
            vel.y = 0.0f;
            m_lurePos.y = bottom + 0.02f;
        }
        m_lureVel = vel;
        m_lurePos += vel * dt;
        if (wet)
            m_lurePos.y = std::clamp(m_lurePos.y, bottom + 0.02f, surface);
        m_lineLength = std::max(m_lineLength, 0.0f);
        // Back at your feet: out of the water, ready to cast again.
        if (flat < 1.9f) {
            m_state = RodState::Ready;
            m_biter = 0;
            break;
        }
        // A fish has it.
        if (const uint32_t s = fish.takeStrike(); s && wet && !m_biter) {
            m_biter = s;
            m_biteWindow = m_lureKind == wildlife::LureWorm ? 1.0f : 0.75f;
            m_tensionKick = 1.0f;
        }
        if (m_biter) {
            m_biteWindow -= dt;
            m_prompt = m_lureKind == wildlife::LureWorm ? "The bobber's down! Lift the rod (right mouse)" : "A hit! Lift the rod (right mouse)";
            wildlife::Fish* f = fish.find(m_biter);
            if (f && in.rodUpPressed) {
                // Set the hook. Trebles stick better than a single hook; a soft bite less.
                const float stick = m_lureKind == wildlife::LureCrankbait || m_lureKind == wildlife::LureSpinner ? 0.9f
                                    : m_lureKind == wildlife::LureWorm                                       ? 0.8f
                                                                                                             : 0.85f;
                if (fish.rand01Shared() < stick) {
                    f->state = FishState::Hooked;
                    f->stamina = 1.0f;
                    f->timer = 0.0f;
                    glm::vec3 away = f->position - feet;
                    away.y = 0.0f;
                    f->run = glm::length(away) > 0.01f ? glm::normalize(away) : fwd;
                    m_hooked = m_biter;
                    m_hookedTime = 0.0f;
                    m_state = RodState::Hooked;
                    m_lineLength = glm::distance(m_tip, f->position);
                    m_slack = 0.0f;
                    m_staminaShown = 1.0f;
                    say("Fish on!");
                } else {
                    f->state = FishState::Flee;
                    f->timer = 2.0f;
                    say("Missed it: pulled it right out of its mouth.");
                }
                m_biter = 0;
            } else if (!f || m_biteWindow <= 0.0f) {
                if (f) {
                    f->state = FishState::Flee;
                    f->timer = 1.5f;
                }
                say("Too slow: it let go.");
                m_biter = 0;
            }
        } else if (m_sinceSplash > 2.0f) {
            m_prompt = m_lureKind == wildlife::LureWorm || m_lureKind == wildlife::LureCutbait
                           ? "Let it sit... hold left mouse to reel in"
                           : m_lureKind == wildlife::LureJig ? "Hold left mouse to reel, right mouse to hop the jig" : "Hold left mouse to reel";
        }
        break;
    }
    case RodState::Hooked: {
        wildlife::Fish* f = fish.find(m_hooked);
        if (!f) {
            reset();
            m_state = RodState::Ready;
            break;
        }
        m_hookedTime += dt;
        const FishInfo& info = wildlife::fishInfo(f->kind);
        // Keep its runs away from the bank.
        glm::vec3 toMe = feet - f->position;
        toMe.y = 0.0f;
        const float meDist = glm::length(toMe);
        if (meDist > 0.01f) {
            toMe /= meDist;
            if (glm::dot(f->run, toMe) > 0.2f && f->stamina > 0.2f)
                f->run = glm::normalize(f->run - toMe * (glm::dot(f->run, toMe) * 1.6f));
        }
        // How hard it pulls: its weight, its strength, and how much fight it has left.
        const float pull = f->kg * kGravity * info.power * (0.2f + 0.95f * f->stamina * f->beat) + 1.0f;
        const float d = glm::distance(m_tip, f->position);
        float tension = 0.0f;
        const bool reeling = in.castHeld;
        if (pull > m_drag && f->stamina > 0.1f && d >= m_lineLength - 0.05f) {
            // Taking line: the drag slips and sings; reeling against it twists the line and loads it.
            m_lineLength = std::max(m_lineLength, d);
            tension = m_drag;
            m_reelStress = reeling ? m_reelStress + dt * 30.0f : std::max(0.0f, m_reelStress - dt * 60.0f);
            tension += m_reelStress;
            m_dragSinging = true;
        } else {
            m_dragSinging = false;
            m_reelStress = std::max(0.0f, m_reelStress - dt * 60.0f);
            if (reeling)
                m_lineLength = std::max(0.5f, m_lineLength - kReelSpeed * dt * (1.0f - 0.5f * pull / m_drag));
            if (d > m_lineLength) {
                tension = std::min(pull + (reeling ? 4.0f : 0.0f), m_drag);
                // The line holds it: back to the end of the line.
                const glm::vec3 dir = (f->position - m_tip) / std::max(d, 0.01f);
                f->position = m_tip + dir * m_lineLength;
                if (f->jump <= 0.0f)
                    f->position.y = std::min(f->position.y, m_surface - 0.05f);
                f->velocity -= dir * std::max(0.0f, glm::dot(f->velocity, dir));
            } else {
                tension = std::max(0.0f, (d - m_lineLength + 0.3f)) * 3.0f; // a little slack
            }
        }
        // A jump: lower the rod ("bow to the fish") or a head shake can throw the hook.
        if (f->jump > 0.0f && !m_inJump) {
            m_inJump = true;
            say(info.name + std::string(" jumps!"));
            const float throwChance = in.rodUpHeld ? 0.3f : 0.06f;
            if (fish.rand01Shared() < throwChance) {
                f->state = FishState::Flee;
                f->timer = 2.0f;
                f->jump = 0.0f;
                say("It threw the hook in the jump. Drop the rod tip when they jump.");
                ++lost;
                m_hooked = 0;
                m_state = RodState::Fishing;
                m_lurePos = f->position;
                break;
            }
        } else if (f->jump <= 0.0f) {
            m_inJump = false;
        }
        // The rod up cushions it and keeps the pressure on.
        if (in.rodUpHeld)
            tension *= 0.92f;
        m_tension = glm::mix(m_tension, tension, std::min(1.0f, dt * 12.0f));
        if (m_tension > m_strength) {
            say(fmt("Snap! The line parted at %.0f N. Don't reel while it's taking drag.", double(m_tension)));
            f->state = FishState::Flee;
            f->timer = 3.0f;
            ++lost;
            reset();
            m_state = RodState::Ready;
            break;
        }
        // Tiring it: the pressure on it, more with the rod up and more leaning against its run.
        glm::vec3 aimH(in.aim.x, 0.0f, in.aim.z);
        aimH = glm::length(aimH) > 0.01f ? glm::normalize(aimH) : fwd;
        float lean = 1.0f;
        if (glm::dot(glm::cross(aimH, f->run), glm::vec3(0, 1, 0)) * glm::dot(glm::cross(fwd, f->run), glm::vec3(0, 1, 0)) < 0.0f)
            lean = 1.4f; // the rod swung against the way it's running
        const float drain = m_tension / (f->kg * kGravity * info.power + 8.0f) * 0.07f * (in.rodUpHeld ? 1.3f : 1.0f) * lean;
        f->stamina = std::clamp(f->stamina - drain * dt + (m_tension < 2.0f ? 0.012f * dt : 0.0f), 0.0f, 1.0f);
        m_staminaShown = f->stamina;
        // Slack line too long: it shakes free.
        m_slack = m_tension < 1.0f ? m_slack + dt : 0.0f;
        if (m_slack > 3.0f && f->stamina > 0.2f) {
            say("Slack line: it shook the hook. Keep it tight.");
            f->state = FishState::Flee;
            f->timer = 2.0f;
            ++lost;
            m_hooked = 0;
            m_state = RodState::Fishing;
            m_lurePos = f->position;
            break;
        }
        m_lurePos = f->position;
        m_lure.position = f->position;
        // Close in and played out: land it.
        const float landAt = f->kg > 6.0f ? 0.18f : 0.35f;
        const float near = glm::length(glm::vec2(f->position.x - feet.x, f->position.z - feet.z));
        if (near < 2.8f && f->stamina < landAt) {
            m_prompt = "Press E to land it";
            if (in.toggle) {
                hold(*f);
                fish.remove(f->id);
                break;
            }
        } else {
            m_prompt = m_dragSinging ? "It's taking line! Let it run (don't reel)"
                                     : "Reel (left mouse) when it stops, rod up (right mouse), swing the rod against its runs";
        }
        break;
    }
    case RodState::Holding: {
        const FishInfo& info = wildlife::fishInfo(m_heldFish.kind);
        const bool protectedFish = info.pricePerKg <= 0.0f;
        const bool shortFish = m_heldFish.cm < info.minKeepCm;
        std::string head = std::string(m_heldFish.legend ? "A monster " : "") + info.name + ": " +
                           fmt("%.0f cm, ", double(m_heldFish.cm)) + poundsOunces(m_heldFish.kg) + ". ";
        if (protectedFish)
            m_prompt = head + "Catch and release only. R to let it go";
        else if (shortFish)
            m_prompt = head + fmt("Under the %.0f cm limit. R to let it go", double(info.minKeepCm));
        else
            m_prompt = head + "E to keep it, R to let it go";
        biggestKg = std::max(biggestKg, m_heldFish.kg);
        if (in.toggle && !protectedFish && !shortFish) {
            Catch c;
            c.kind = m_heldFish.kind;
            c.cm = m_heldFish.cm;
            c.kg = m_heldFish.kg;
            c.legend = m_heldFish.legend;
            c.value = std::max(1, int(std::lround(info.pricePerKg * c.kg * (c.legend ? 4.0f : 1.0f))));
            creel.push_back(c);
            ++caught;
            if (!licensed) {
                fine += 85; // Kaskaw's fine for fishing without a licence
                say("Kept it, but you've no licence: the warden will want $85.");
            } else {
                say("Into the creel: " + lower(info.name) + ", " + poundsOunces(c.kg) + " ($" + std::to_string(c.value) + " at Earl's)");
            }
            m_holding = false;
            m_state = RodState::Ready;
        } else if (in.release) {
            // Back into the water in front of you; it swims off.
            const glm::vec3 at = feet + fwd * 1.5f;
            float surface = kWaterLevel;
            if (wildlife::watersAt(world, glm::vec2(at.x, at.z), &surface) != wildlife::WaterNone) {
                const uint32_t id = fish.spawn(world, m_heldFish.kind, glm::vec3(at.x, surface, at.z), m_heldFish.cm);
                if (wildlife::Fish* f = fish.find(id)) {
                    f->state = FishState::Flee;
                    f->timer = 3.0f;
                    f->velocity = fwd * 1.2f;
                    f->legend = m_heldFish.legend;
                }
            }
            ++released;
            say(m_heldFish.legend ? "You let the monster go. Nobody will believe you." : "You let it go.");
            m_holding = false;
            m_state = RodState::Ready;
        }
        break;
    }
    }
    if (m_state == RodState::Fishing && m_onLand && glm::length(glm::vec2(m_lurePos.x - feet.x, m_lurePos.z - feet.z)) < 1.9f)
        m_state = RodState::Ready;
    if (m_state != RodState::Hooked)
        m_tension = glm::mix(m_tension, m_biter ? 3.0f : 0.4f, std::min(1.0f, dt * 6.0f));
    rodGeometry(feet, yaw, dt);
    m_lure.inWater = m_state == RodState::Fishing && !m_onLand;
    m_lure.position = m_lurePos;
    m_lure.velocity = m_lureVel;
    m_lure.lure = m_lureKind;
    m_lure.hooked = m_hooked;
    return m_state != RodState::Away;
}

} // namespace sandbox::hunting
