#include "shops/Clerks.h"

#include "Pedestrians.h"
#include "Player.h"
#include "Random.h"
#include "Simulation.h"
#include "World.h"
#include "body/Body.h"
#include "body/Consumables.h"
#include "combat/Combat.h"
#include "combat/Weapons.h"
#include "fuel/Forecourt.h"
#include "fuel/FuelSystem.h"
#include "places/PlaceSystem.h"
#include "shops/Kiosk.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <ostream>
#include <sstream>

namespace sandbox::shops {

namespace {

float flat(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }

bool kioskDown(const Simulation& sim, int site)
{
    for (const fuel::Station& st : sim.fuel().stations())
        if (st.site == site && (st.kioskBurnt || st.kioskBurning))
            return true;
    const int r = sim.fuel().rebuildStage(site);
    return r >= 1 && r <= 4;
}

// What comes off a shelf: a cooler's drinks, the gondolas' snacks, a cup from the coffee bar.
body::ItemId liftFrom(const std::string& node, uint32_t roll)
{
    if (node == "cooler")
        return roll % 3 == 0 ? body::ItemId::Beer : body::ItemId::EnergyDrink;
    if (node == "coffee")
        return roll % 2 == 0 ? body::ItemId::Coffee : body::ItemId::Donut;
    switch (roll % 3) {
    case 0: return body::ItemId::ChipsBag;
    case 1: return body::ItemId::CandyBar;
    default: return body::ItemId::Donut;
    }
}

} // namespace

KioskClerks::KioskClerks(const World& world) : m_world(world) { m_sites.resize(world.fuelSites().size()); }

void KioskClerks::say(const std::string& s)
{
    m_toast = s;
    m_toastAge = 0.0f;
}

bool KioskClerks::hold(const std::string& label, float seconds, const ClerkInput& in, float dt)
{
    m_prompt = "Hold E: " + label;
    m_keys = true;
    if (m_holding != label) {
        m_holding = label;
        m_progress = 0.0f;
    }
    if (in.interactHeld)
        m_progress = std::min(1.0f, m_progress + dt / seconds);
    else
        m_progress = std::max(0.0f, m_progress - dt * 0.5f);
    if (m_progress >= 1.0f) {
        m_progress = -1.0f;
        m_holding.clear();
        return true;
    }
    return false;
}

bool KioskClerks::serving(const Simulation& sim, int site) const
{
    if (site < 0 || size_t(site) >= m_sites.size())
        return false;
    const ClerkState& c = m_sites[size_t(site)];
    if (c.stage != HoldUpStage::None)
        return false;
    if (c.closedUntil > double(sim.time()))
        return false;
    if (!sim.pedestriansEnabled)
        return true;
    if (!c.here)
        return true; // (not spawned yet this frame: the store's still open)
    const Pedestrian* p = sim.pedestrians().find(c.staffId);
    return p && p->state == Pedestrian::State::Idle;
}

void KioskClerks::forget(Simulation& sim)
{
    for (ClerkState& c : m_sites) {
        if (c.here)
            sim.pedestrians().removeStaff(c.staffId);
        c.here = false;
        c.staffId = 0;
    }
}

void KioskClerks::update(Simulation& sim, PlaceSystem& places, const Kiosks& kiosks, const ClerkInput& in, float dt)
{
    m_toastAge += dt;
    m_keys = false;
    m_prompt.clear();
    bool holdingSomething = false;
    const auto& sites = m_world.fuelSites();
    const glm::vec3 me = sim.player().feet();
    const bool onFoot = !sim.playerCar() && sim.player().state() == Player::State::OnFoot;
    PedestrianSystem& peds = sim.pedestrians();
    const combat::Combat& combat = sim.combat();
    const bool gunUp = onFoot && combat.raised() && combat::isFirearm(combat.current());
    const glm::vec3 view = glm::length(in.viewDir) > 1e-4f ? glm::normalize(in.viewDir) : glm::vec3(0, 0, 1);

    for (size_t si = 0; si < sites.size() && si < kiosks.size(); ++si) {
        ClerkState& c = m_sites[si];
        c.liftCooldown = std::max(0.0f, c.liftCooldown - dt);
        const FuelSite& site = sites[si];
        const float d = glm::length(glm::vec2(me.x, me.z) - site.centre);
        const bool down = kioskDown(sim, int(si));
        const KioskLayout& k = kiosks.layout(si);
        const glm::mat3 R = fuel::forecourtRotation(site);
        const glm::vec3 post = fuel::forecourtToWorld(m_world, site, k.clerk);
        const glm::vec3 facing = R * glm::vec3(-1.0f, 0.0f, 0.0f);

        // The clerk comes in while the player's about, and goes when the store does.
        if (!c.here && d < 90.0f && sim.pedestriansEnabled && !down) {
            c.staffId = peds.spawnStaff(post, std::atan2(facing.x, facing.z), int(hashOf(uint64_t(si), 0xC1E4) % 9));
            c.here = true;
        } else if (c.here && (d > 140.0f || !sim.pedestriansEnabled || down)) {
            peds.removeStaff(c.staffId);
            c.here = false;
        }
        Pedestrian* clerk = c.here ? peds.find(c.staffId) : nullptr;
        if (c.here && !clerk)
            c.here = false; // (people were cleared)
        if (d > 45.0f || !onFoot || down) {
            // Walked off in the middle of it: the safe's timer stops, what's on the counter stays.
            if (c.stage == HoldUpStage::Safe || c.stage == HoldUpStage::SafeOpen || c.stage == HoldUpStage::Cash) {
                c.stage = HoldUpStage::Over;
                c.closedUntil = double(sim.time()) + kClosedFor;
            }
            continue;
        }
        const glm::vec3 local = fuel::worldToForecourt(m_world, site, me);
        const bool inside = local.x > k.inMin.x && local.x < k.inMax.x && local.z > k.inMin.z && local.z < k.inMax.z + 0.3f;
        const glm::vec3 customer = fuel::forecourtToWorld(m_world, site, k.customer);

        // ---- the hold-up ----
        if (gunUp && clerk && c.stage == HoldUpStage::None && c.closedUntil <= double(sim.time())) {
            const glm::vec3 chest = clerk->position + glm::vec3(0, 1.3f, 0);
            const glm::vec3 to = chest - in.viewPos;
            const float len = glm::length(to);
            if (len < 14.0f && len > 0.3f && glm::dot(to / len, view) > std::cos(glm::radians(14.0f))) {
                Random rng(hashOf(m_rng++, si, 0x40));
                c.stage = HoldUpStage::HandsUp;
                c.timer = 0.0f;
                c.incident = sim.openIncident();
                // A c-store drawer: $50-200 (the rest's dropped in the safe through the slot all shift).
                c.till = rng.range(50, 200);
                c.safe = rng.range(250, 900);
                c.alarmPressed = rng.chance(0.5f);
                ++heldUp;
                say("Hold-up at " + site.name + "! The clerk's emptying the register.");
                if (c.alarmPressed)
                    sim.reportCrime(c.incident, clerk->position, "hold-up alarm: armed robbery at the " + site.name + " gas station");
            }
        }
        if (clerk && c.stage != HoldUpStage::None && c.stage != HoldUpStage::Over) {
            clerk->state = Pedestrian::State::HandsUp;
            clerk->stateTime = 0.0f;
            clerk->threat = me;
            clerk->fear = 1.0f;
            clerk->witnessed = c.incident;
            clerk->witnessedWhat = "an armed robbery at the " + site.name + " gas station";
            clerk->witnessedWhere = clerk->position;
            clerk->willCall = true;
            clerk->called = false;
        }
        c.timer += dt;
        switch (c.stage) {
        case HoldUpStage::HandsUp:
            if (c.timer > 2.5f) {
                c.stage = HoldUpStage::Emptying;
                c.timer = 0.0f;
                places.noteSound(PlaceSoundKind::TillOpen, fuel::forecourtToWorld(m_world, site, k.register_));
            }
            break;
        case HoldUpStage::Emptying:
            if (c.timer > 4.0f) {
                c.stage = HoldUpStage::Cash;
                c.timer = 0.0f;
                say("Cash on the counter.");
            }
            break;
        case HoldUpStage::Cash:
            if (flat(me, customer) < 1.8f) {
                holdingSomething = true;
                if (hold("Grab the cash ($" + std::to_string(c.till) + ")", 1.2f, in, dt)) {
                    places.addCash(c.till);
                    say("$" + std::to_string(c.till) + " from the drawer. The drop safe's under the counter: E to make him open it.");
                    c.till = 0;
                    c.stage = HoldUpStage::Safe;
                    c.timer = -1.0f; // (waiting for E)
                }
            }
            break;
        case HoldUpStage::Safe:
            if (c.timer < 0.0f) {
                c.timer = -1.0f;
                if (flat(me, customer) < 1.8f) {
                    m_keys = true;
                    m_prompt = "E  Make him open the safe (time-delay lock)  /  walk out with what you've got";
                    if (in.interact) {
                        c.timer = 0.0f;
                        say("The safe's on a time-delay lock. Hold the store.");
                    }
                }
            } else if (!inside) {
                c.stage = HoldUpStage::Over;
                c.closedUntil = double(sim.time()) + kClosedFor;
                say("You left: the safe stays shut.");
            } else {
                char buf[64];
                const int left = int(std::ceil(kSafeDelay - c.timer));
                std::snprintf(buf, sizeof buf, "Time-delay safe: %d:%02d", left / 60, left % 60);
                m_prompt = buf;
                if (c.timer >= kSafeDelay) {
                    c.stage = HoldUpStage::SafeOpen;
                    say("The safe's open.");
                }
            }
            break;
        case HoldUpStage::SafeOpen:
            if (flat(me, customer) < 1.8f) {
                holdingSomething = true;
                if (hold("Take the safe's cash ($" + std::to_string(c.safe) + ")", 2.0f, in, dt)) {
                    places.addCash(c.safe);
                    say("$" + std::to_string(c.safe) + " from the safe. Get out before the police do.");
                    c.safe = 0;
                    c.stage = HoldUpStage::Over;
                    c.closedUntil = double(sim.time()) + kClosedFor;
                }
            } else if (!inside) {
                c.stage = HoldUpStage::Over;
                c.closedUntil = double(sim.time()) + kClosedFor;
            }
            break;
        case HoldUpStage::Over:
            if (!inside && double(sim.time()) > c.closedUntil - kClosedFor + 5.0f && clerk) {
                // Once the gun's gone the clerk calms down and stays behind the counter for the police.
                clerk->state = Pedestrian::State::Idle;
            }
            if (double(sim.time()) >= c.closedUntil) {
                c.stage = HoldUpStage::None;
                c.incident = 0;
            }
            break;
        case HoldUpStage::None:
            break;
        }

        // ---- shoplifting ----
        if (!inside || c.stage != HoldUpStage::None || gunUp || !m_prompt.empty())
            continue;
        const KioskItem* shelf = nullptr;
        for (const KioskItem& it : k.items) {
            if (it.node != "cooler" && it.node != "coffee" && it.node.rfind("gondola", 0) != 0)
                continue;
            const glm::mat3 r = glm::mat3_cast(glm::angleAxis(it.yaw, glm::vec3(0, 1, 0)));
            const bool twoSided = it.node.rfind("gondola_", 0) == 0 && it.node != "gondola_end";
            for (int side = twoSided ? -1 : 1; side <= 1; side += 2) {
                const glm::vec3 front = it.local + r * glm::vec3(0.0f, 0.0f, float(side) * (it.node == "cooler" ? 0.95f : 0.8f));
                if (glm::length(glm::vec2(local.x - front.x, local.z - front.z)) < 0.75f)
                    shelf = &it;
            }
        }
        if (!shelf)
            continue;
        if (c.liftCooldown > 0.0f) {
            m_prompt = "The clerk's watching the aisles";
            continue;
        }
        m_keys = true;
        const bool cooler = shelf->node == "cooler";
        m_prompt = std::string("E  Pocket ") + (cooler ? "a drink" : shelf->node == "coffee" ? "something from the coffee bar" : "a snack");
        if (!in.interact)
            continue;
        Random rng(hashOf(m_rng++, si, 0x5117));
        const body::ItemId item = liftFrom(shelf->node, uint32_t(rng.range(0, 1000)));
        sim.body().stock(item, 1);
        ++lifted;
        c.liftCooldown = 20.0f;
        // Seen? In front of the clerk and near enough, or in the far corner the mirror covers.
        bool seen = false;
        if (clerk && clerk->state == Pedestrian::State::Idle) {
            const glm::vec3 to = me - clerk->position;
            const float len = glm::length(glm::vec2(to.x, to.z));
            const bool front = len < 12.0f && glm::dot(glm::normalize(glm::vec2(to.x, to.z)), glm::normalize(glm::vec2(facing.x, facing.z))) > 0.26f;
            const bool mirror = local.x < k.inMin.x + 3.0f && local.z < k.inMin.z + 3.0f;
            seen = (front || mirror) && rng.chance(0.85f);
        }
        if (seen) {
            ++caught;
            const uint32_t inc = sim.openIncident();
            sim.reportCrime(inc, me, "shoplifting at the " + site.name + " gas station");
            say(std::string("\"Hey! I saw that!\" The clerk's on the phone. (") + body::itemInfo(item).name + ")");
        } else {
            say(std::string("Pocketed: ") + body::itemInfo(item).name + ". Nobody saw.");
        }
    }
    if (!holdingSomething && m_holding.size()) {
        m_holding.clear();
        m_progress = -1.0f;
    }
}

void KioskClerks::save(std::ostream& f) const
{
    for (size_t s = 0; s < m_sites.size(); ++s)
        if (m_sites[s].closedUntil > 0.0)
            f << "kiosk_robbed " << s << ' ' << m_sites[s].closedUntil << '\n';
}

bool KioskClerks::loadLine(const std::string& line)
{
    if (line.rfind("kiosk_robbed ", 0) != 0)
        return false;
    std::istringstream in(line.substr(13));
    size_t s = 0;
    double until = 0.0;
    if (in >> s >> until && s < m_sites.size())
        m_sites[s].closedUntil = until;
    return true;
}

} // namespace sandbox::shops
