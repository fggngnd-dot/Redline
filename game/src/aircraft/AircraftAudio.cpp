#include "aircraft/AircraftAudio.h"

#include "Simulation.h"
#include "aircraft/Aircraft.h"
#include "aircraft/AircraftPacks.h"

#include <redline/Audio.h>

#include <glm/geometric.hpp>
#include <algorithm>
#include <cmath>
#include <vector>

namespace sandbox::aircraft {

using redline::audio::ClipPtr;
using redline::audio::LoopVoice;
using redline::audio::OneShotVoice;
using redline::audio::SoundBank;

namespace {

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// A jet is heard a long way off: full loudness to about `ref` metres, then falling off; the air takes the
// whine's top end first.
float distanceGain(float d, float ref) { return 1.0f / (1.0f + d / ref); }
float distanceCutoff(float d) { return std::clamp(20000.0f / (1.0f + d / 220.0f), 500.0f, 20000.0f); }

std::shared_ptr<LoopVoice> makeLoop(redline::audio::AudioDevice& device, const char* name, float offset)
{
    const ClipPtr clip = SoundBank::shared().get(name);
    if (!clip)
        return nullptr;
    auto v = std::make_shared<LoopVoice>(clip, redline::audio::Bus::Effects, offset);
    v->gain = 0.0f;
    device.add(v);
    return v;
}

constexpr float kOutsideCapClamp = 3.0f;

void set(const std::shared_ptr<LoopVoice>& v, float gain, float pitch = 1.0f, float pan = 0.0f,
         float cut = 20000.0f)
{
    if (!v)
        return;
    v->gain = std::clamp(gain, 0.0f, kOutsideCapClamp);
    v->pitch = pitch;
    v->pan = pan;
    v->cutoffHz = cut;
}

constexpr float kHear = 4000.0f; // m: an airliner at take-off thrust carries this far
constexpr int kMaxSlots = 4;
// Levels against the other effects (each loop was levelled alike, see the builder script): the take-off
// roar is the loudest thing in the game near a runway, the cabin far quieter than outside.
// Per engine (engineLoudness() adds the rest): a four-engined airliner at take-off thrust is the loudest thing
// in the game, a deep roar strongest behind it; a twin bizjet well under that.
constexpr float kIdleLevel = 0.5f, kRoarLevel = 2.4f, kRumbleLevel = 1.8f;
// The most the outside of one aircraft plays at once (the voices' gains, by power): kept under the mix's
// soft limiter so a take-off right beside it is loud without the roar squashing into distortion.
constexpr float kOutsideCap = 3.0f;
constexpr float kRotorLevel = 1.0f;
constexpr float kPropLevel = 0.9f, kGondolaLevel = 0.55f; // a blimp's engines outside, its gondola inside // a helicopter close by (the recording is already loud)
constexpr float kCabinTaxi = 0.6f, kCabinThrust = 1.6f, kCabinClimb = 1.15f, kCabinCruise = 0.62f;
constexpr float kCabinRumble = 1.25f;

} // namespace

bool AircraftAudio::enginesRunning(const Aircraft& a)
{
    // As the beacons: the engines turn once anyone has been at the controls or it's flying.
    return a.piloted || a.pilot.engaged() || !a.state.onGround || a.state.throttleLever > 0.0f || a.state.n1[0] > 0.01f ||
           a.state.rotorSpeed > 0.02f;
}

float AircraftAudio::meanN1(const Aircraft& a)
{
    const auto& d = aircraftCatalogue()[size_t(a.model)];
    const int n = std::clamp(d.flight ? d.flight->engines : 1, 1, 4);
    float sum = 0.0f;
    for (int e = 0; e < n; ++e)
        sum += a.state.n1[size_t(e)];
    return std::clamp(sum / float(n), 0.0f, 1.0f);
}

float AircraftAudio::engineLoudness(int engines) { return std::sqrt(float(std::clamp(engines, 1, 8))); }

float AircraftAudio::roarShare(float n1) { return smooth(0.3f, 0.85f, n1); }

float AircraftAudio::doppler(float closing)
{
    return std::clamp(343.0f / std::max(343.0f - closing, 60.0f), 0.7f, 1.45f);
}

AircraftAudio::CabinMix AircraftAudio::cabinMix(float n1, bool onGround, float sinceGround, float groundSpeed,
                                                float reverse)
{
    CabinMix m;
    const float hard = smooth(0.4f, 0.8f, n1); // the levers up for take-off (or the reversers roaring)
    if (onGround) {
        const float rolling = 0.65f + 0.35f * smooth(0.0f, 15.0f, groundSpeed);
        const float roar = std::max(hard, smooth(0.2f, 0.7f, reverse) * smooth(0.25f, 0.6f, n1));
        m.taxi = (1.0f - roar) * rolling;
        m.thrust = roar;
    } else {
        // Off the ground: the take-off roar gives way to the climb over the first half-minute, and with the
        // thrust back the cabin settles into cruise.
        const float climbing = smooth(2.0f, 30.0f, sinceGround);
        m.thrust = hard * (1.0f - climbing);
        m.climb = hard * climbing;
        m.cruise = 1.0f - hard;
    }
    return m;
}

AircraftAudio::AircraftAudio(redline::audio::AudioDevice& device) : m_device(device)
{
    m_taxi = makeLoop(device, "aircraft/cabin_taxi", 0.0f);
    m_thrust = makeLoop(device, "aircraft/cabin_thrust", 0.0f);
    m_climb = makeLoop(device, "aircraft/cabin_climb", 0.0f);
    m_cruise = makeLoop(device, "aircraft/cabin_cruise", 0.0f);
    m_gondolaLow = makeLoop(device, "aircraft/gondola_low", 0.0f);
    m_gondolaCruise = makeLoop(device, "aircraft/gondola_cruise", 0.0f);
    m_cabinRumble = makeLoop(device, "aircraft/jet_roar", 5.3f);
    m_touchdown = SoundBank::shared().get("aircraft/touchdown");
}

AircraftAudio::~AircraftAudio()
{
    for (auto& [id, s] : m_slots)
        dropSlot(s);
    for (auto* v : {&m_taxi, &m_thrust, &m_climb, &m_cruise, &m_gondolaLow, &m_gondolaCruise, &m_cabinRumble})
        if (*v)
            m_device.remove(v->get());
}

void AircraftAudio::dropSlot(Slot& s)
{
    if (s.idle)
        m_device.remove(s.idle.get());
    for (auto* v : {&s.roar, &s.roar2, &s.rumble})
        if (*v) {
            m_device.remove(v->get());
            v->reset();
        }
    s.idle.reset();
}

int AircraftAudio::outsidePlaying() const
{
    int n = 0;
    for (const auto& [id, s] : m_slots)
        if ((s.idle && s.idle->gain.load() > 0.01f) || (s.roar && s.roar->gain.load() > 0.01f) ||
            (s.rumble && s.rumble->gain.load() > 0.01f))
            ++n;
    return n;
}

void AircraftAudio::update(const Simulation& sim, const glm::vec3& listener, const glm::vec3& right, bool paused)
{
    uint32_t aboard = 0;
    if (const Aircraft* a = sim.cabinAircraft())
        aboard = a->id;
    else if (const Aircraft* s = sim.seatAircraft())
        aboard = s->id;
    update(sim.aircraft(), aboard, listener, right, paused);
}

void AircraftAudio::update(const AircraftSystem& fleet, uint32_t aboard, const glm::vec3& listener,
                           const glm::vec3& right, bool paused)
{
    for (auto& [id, s] : m_slots)
        s.seen = false;

    // Which aircraft are heard: engines turning, nearest first, a few at most.
    struct Heard {
        const Aircraft* a;
        float d;
    };
    std::vector<Heard> heard;
    const Aircraft* inside = nullptr;
    for (const auto& up : fleet.aircraft()) {
        const Aircraft& a = *up;
        // Inside: the camera within its cabin (looking from a seat or walking about), not a chase camera
        // outside with the player at the controls.
        if (a.id == aboard && fleet.insideHull(a, listener, 0.6f))
            inside = &a;
        if (!enginesRunning(a) || a.wrecked)
            continue;
        const float d = glm::length(a.position - listener);
        if (d < kHear)
            heard.push_back({&a, d});
    }
    std::sort(heard.begin(), heard.end(), [](const Heard& x, const Heard& y) { return x.d < y.d; });
    if (heard.size() > size_t(kMaxSlots))
        heard.resize(size_t(kMaxSlots));

    for (const Heard& h : heard) {
        const Aircraft& a = *h.a;
        Slot& s = m_slots[a.id];
        s.seen = true;
        const FlightSpec* spec = fleet.design(a).flight;
        if (spec && spec->rotor.present) {
            // A helicopter: its rotor's beat and the turbines (a real recorded helicopter, the one the city's
            // police and news helicopters use), from the hub, by the rotor's speed and how hard it pulls.
            if (!s.idle)
                s.idle = makeLoop(m_device, "cars/helicopter", float(a.id % 7u) * 1.3f);
            const glm::vec3 hub = a.toWorld(spec->rotor.hub);
            const glm::vec3 to = hub - listener;
            const float d = glm::length(to);
            const float pan = d > 0.5f ? std::clamp(glm::dot(to / d, right), -1.0f, 1.0f) * 0.85f : 0.0f;
            const float closing = h.d > 1.0f ? glm::dot(a.velocity, (listener - a.position) / h.d) : 0.0f;
            const float rs = a.state.rotorSpeed;
            const bool in = &a == inside;
            const float gain = kRotorLevel * rs * rs * (0.65f + 0.5f * a.state.collective) * distanceGain(d, 60.0f) * (in ? 0.45f : 1.0f);
            set(s.idle, paused ? 0.0f : gain, (0.5f + 0.5f * rs) * doppler(closing), in ? 0.0f : pan,
                std::min(distanceCutoff(d), in ? 1400.0f : 20000.0f));
            continue;
        }
        if (spec && (spec->envelope.present || spec->propPower > 0.0f)) {
            // A blimp or a light aircraft: piston engines on propellers, idling or pulling.
            if (!s.idle) {
                s.idle = makeLoop(m_device, "aircraft/prop_idle", float(a.id % 7u) * 2.3f);
                s.roar = makeLoop(m_device, "aircraft/prop_power", float(a.id % 5u) * 1.7f);
            }
            glm::vec3 props = a.toWorld(0.5f * (spec->envelope.props[0] + spec->envelope.props[1]));
            if (!spec->envelope.present) {
                const AirPackInfo* info = fleet.info(a);
                const glm::vec3* hub = info ? info->point("hub_propeller") : nullptr;
                props = a.toWorld(hub ? *hub : glm::vec3(0.0f, 0.0f, 2.0f));
            }
            const glm::vec3 to = props - listener;
            const float d = glm::length(to);
            const float pan = d > 0.5f ? std::clamp(glm::dot(to / d, right), -1.0f, 1.0f) * 0.85f : 0.0f;
            const float closing = h.d > 1.0f ? glm::dot(a.velocity, (listener - a.position) / h.d) : 0.0f;
            const float n1 = meanN1(a);
            const float power = std::max(smooth(0.15f, 0.8f, n1), smooth(0.3f, 0.9f, a.state.reverse) * n1);
            const bool in = &a == inside;
            const float hull = in ? 0.25f : 1.0f;
            const float dist = distanceGain(d, 35.0f) * hull;
            const float cut = std::min(distanceCutoff(d), in ? 900.0f : 20000.0f);
            set(s.idle, paused ? 0.0f : kPropLevel * (1.0f - 0.7f * power) * dist, (0.85f + 0.35f * n1) * doppler(closing),
                in ? 0.0f : pan, cut);
            set(s.roar, paused ? 0.0f : kPropLevel * power * dist, (0.85f + 0.2f * n1) * doppler(closing), in ? 0.0f : pan, cut);
            continue;
        }
        if (!s.idle && !s.roar) {
            // Start each aircraft (and each side) somewhere else in the loops so they don't beat together.
            const float offset = float(a.id % 7u) * 3.1f;
            s.idle = makeLoop(m_device, "aircraft/jet_idle", offset);
            s.roar = makeLoop(m_device, "aircraft/jet_roar", offset * 0.3f);
            s.roar2 = makeLoop(m_device, "aircraft/jet_roar", offset * 0.3f + 4.7f);
            s.rumble = makeLoop(m_device, "aircraft/jet_roar", offset * 0.3f + 9.1f);
        }
        // The whine from the nearest intake; the roar from behind each side's engines (one place for a
        // jet with its engines on the centreline or the tail).
        const int engines = spec ? std::clamp(spec->engines, 1, 4) : 2;
        glm::vec3 intake = a.position, tail = a.toWorld(glm::vec3(0.0f, 0.0f, -10.0f));
        glm::vec3 side[2] = {tail, tail};
        if (const AirPackInfo* info = fleet.info(a)) {
            float best = 1e9f;
            glm::vec3 sum[2] = {glm::vec3(0.0f), glm::vec3(0.0f)};
            int count[2] = {0, 0};
            for (const AirPiece& p : info->pieces)
                if (p.name.rfind("engine_fan_", 0) == 0) {
                    const glm::vec3 w = a.toWorld(p.pivot);
                    const float d = glm::length(w - listener);
                    if (d < best) {
                        best = d;
                        intake = w;
                    }
                    const int k = p.pivot.x >= 0.0f ? 0 : 1; // left (+x) or right
                    sum[k] += p.pivot + glm::vec3(0.0f, 0.0f, -6.0f);
                    ++count[k];
                }
            for (int k = 0; k < 2; ++k)
                if (count[k] > 0)
                    side[k] = a.toWorld(sum[k] / float(count[k]));
            if (count[0] == 0 && count[1] > 0)
                side[0] = side[1];
            if (count[1] == 0 && count[0] > 0)
                side[1] = side[0];
        }
        auto placeAt = [&](const glm::vec3& at, float& dist, float& pan) {
            const glm::vec3 to = at - listener;
            dist = glm::length(to);
            pan = dist > 0.5f ? std::clamp(glm::dot(to / dist, right), -1.0f, 1.0f) * 0.85f : 0.0f;
        };
        float dIn, panIn, dL, panL, dR, panR;
        placeAt(intake, dIn, panIn);
        placeAt(side[0], dL, panL);
        placeAt(side[1], dR, panR);
        // The roar is loudest behind and to the side of the engines, the whine ahead of them.
        const glm::vec3 nose = a.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
        const glm::vec3 from = h.d > 1.0f ? (listener - a.position) / h.d : nose;
        const float ahead = glm::dot(nose, from); // +1 in front, -1 behind
        const float roarDir = 0.45f + 0.55f * smooth(0.6f, -0.6f, ahead);
        const float whineDir = 0.75f + 0.25f * smooth(-0.4f, 0.8f, ahead);
        const float closing = h.d > 1.0f ? glm::dot(a.velocity, from) : 0.0f;
        const float shift = doppler(closing);

        const float n1 = meanN1(a);
        const float roar = std::min(roarShare(n1) + 0.6f * a.state.reverse * smooth(0.2f, 0.6f, n1), 1.0f);
        // Each side carries half the engines; the whine is the nearest one's, with the others under it.
        const float many = engineLoudness(engines);
        const float perSide = engineLoudness(engines) / std::sqrt(2.0f);
        // Heard through the hull from inside: low and muffled (the cabin recordings and the rumble through
        // the floor carry the engines).
        const bool in = &a == inside;
        const float hull = in ? 0.2f : 1.0f;
        const float hullCut = in ? 450.0f : 20000.0f;
        float idleGain = kIdleLevel * std::sqrt(many) * (1.0f - 0.55f * roarShare(n1)) * whineDir * distanceGain(dIn, 40.0f) * hull;
        float roarL = kRoarLevel * perSide * roar * roarDir * distanceGain(dL, 70.0f) * hull;
        float roarR = kRoarLevel * perSide * roar * roarDir * distanceGain(dR, 70.0f) * hull;
        // The rumble: there at idle, swelling with thrust, carrying a long way (the air keeps the lows).
        const float rumbleShare = 0.1f + 0.9f * smooth(0.3f, 0.95f, n1);
        float rumble = in ? 0.0f : kRumbleLevel * many * 0.5f * rumbleShare * roarDir * distanceGain(0.5f * (dL + dR), 160.0f);
        // Under the limiter: scale the lot down together if it would play hotter than the cap.
        const float power = std::sqrt(idleGain * idleGain + roarL * roarL + roarR * roarR + rumble * rumble);
        if (power > kOutsideCap) {
            const float k = kOutsideCap / power;
            idleGain *= k;
            roarL *= k;
            roarR *= k;
            rumble *= k;
        }
        // Spool-up: the whine climbs from a low hum at light-off to a scream at take-off thrust.
        set(s.idle, paused ? 0.0f : idleGain, (0.7f + 0.52f * n1) * shift, panIn, std::min(distanceCutoff(dIn), hullCut));
        set(s.roar, paused ? 0.0f : roarL, (0.86f + 0.18f * n1) * shift, panL, std::min(distanceCutoff(dL) * 1.4f, hullCut));
        set(s.roar2, paused ? 0.0f : roarR, (0.87f + 0.18f * n1) * shift, panR, std::min(distanceCutoff(dR) * 1.4f, hullCut));
        set(s.rumble, paused ? 0.0f : rumble, (0.55f + 0.1f * n1) * shift, 0.5f * (panL + panR), 240.0f);
    }
    for (auto it = m_slots.begin(); it != m_slots.end();) {
        if (!it->second.seen) {
            dropSlot(it->second);
            it = m_slots.erase(it);
        } else {
            ++it;
        }
    }

    // The cabin, for the one the player is inside.
    m_mix = {};
    m_cabinGain = 0.0f;
    const FlightSpec* insideSpec = inside ? fleet.design(*inside).flight : nullptr;
    const bool propCabin = insideSpec && (insideSpec->envelope.present || insideSpec->propPower > 0.0f);
    const bool jetCabin = inside && !(insideSpec && (insideSpec->rotor.present || propCabin));
    // A blimp's gondola or a light aircraft's cabin: the light aircraft's cabin recording, low or cruise power.
    if (inside && propCabin && enginesRunning(*inside) && !inside->wrecked && !paused) {
        const float n1 = meanN1(*inside);
        const float cruise = smooth(0.25f, 0.75f, n1);
        set(m_gondolaLow, kGondolaLevel * (1.0f - cruise) * (0.6f + 0.4f * n1), 0.9f + 0.2f * n1);
        set(m_gondolaCruise, kGondolaLevel * cruise, 0.92f + 0.1f * n1);
        m_cabinGain = 1.0f;
    } else {
        set(m_gondolaLow, 0.0f);
        set(m_gondolaCruise, 0.0f);
    }
    if (inside && jetCabin && enginesRunning(*inside) && !inside->wrecked) {
        const Aircraft& a = *inside;
        const float n1 = meanN1(a);
        m_mix = cabinMix(n1, a.state.onGround, a.sinceGround, a.speed(), a.state.reverse);
        m_cabinGain = paused ? 0.0f : 1.0f;
        // Each recording was made at its own thrust: retune a little around it.
        const float g = m_cabinGain;
        set(m_taxi, g * kCabinTaxi * m_mix.taxi, 0.94f + 0.16f * n1);
        set(m_thrust, g * kCabinThrust * m_mix.thrust, 0.9f + 0.1f * n1);
        set(m_climb, g * kCabinClimb * m_mix.climb, 0.92f + 0.08f * n1);
        const float air = std::clamp(a.state.airspeed / 240.0f, 0.0f, 1.2f);
        set(m_cruise, g * kCabinCruise * m_mix.cruise * (0.75f + 0.25f * air), 0.9f + 0.12f * n1 + 0.04f * air);
        // The engines' low rumble through the floor and the seats: felt more than heard at idle, deep
        // and big at take-off thrust, more of it the more engines (and behind the wing than up front).
        const int engines = insideSpec ? std::clamp(insideSpec->engines, 1, 4) : 2;
        const float aft = smooth(8.0f, -8.0f, a.toLocal(listener).z);
        const float deep = (0.2f + 0.8f * smooth(0.3f, 0.95f, n1)) * (0.75f + 0.25f * aft);
        set(m_cabinRumble, g * kCabinRumble * deep * engineLoudness(engines) / std::sqrt(2.0f), 0.5f + 0.08f * n1, 0.0f,
            180.0f);
    } else {
        for (auto* v : {&m_taxi, &m_thrust, &m_climb, &m_cruise, &m_cabinRumble})
            set(*v, 0.0f);
    }

    // Touchdown: the mains thumping down, the tyres and the reversers (heard inside; outside the roar does it).
    for (const auto& up : fleet.aircraft()) {
        const Aircraft& a = *up;
        auto [it, fresh] = m_airborne.try_emplace(a.id, a.state.onGround ? -1.0f : a.sinceGround);
        const float wasUp = it->second;
        it->second = a.state.onGround ? -1.0f : a.sinceGround;
        // Only after a real flight (a bounce on the gear doesn't count again).
        if (fresh || paused || wasUp < 3.0f || !a.state.onGround || &a != inside || !m_touchdown)
            continue;
        OneShotVoice::Params p;
        p.gain = std::clamp(0.55f + 0.25f * a.touchdownSink, 0.4f, 1.2f);
        m_device.add(std::make_shared<OneShotVoice>(m_touchdown, p));
        ++m_touchdowns;
    }
    for (auto it = m_airborne.begin(); it != m_airborne.end();)
        it = fleet.find(it->first) ? std::next(it) : m_airborne.erase(it);
}

} // namespace sandbox::aircraft
