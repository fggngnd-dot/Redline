#include "Soundscape.h"

#include <algorithm>

namespace deck {
using redline::audio::Space;

namespace {
float between(float x, float a, float b) { return glm::smoothstep(a, b, x); }
glm::vec3 near(Rng& r, const glm::vec3& at, float from, float to)
{
    const float a = r.range(0.0f, kTau), d = r.range(from, to);
    return at + glm::vec3(std::cos(a) * d, 1.0f, std::sin(a) * d);
}
Rng g_where(4711);
} // namespace

void Soundscape::storm(Sound& s, const Scene& n, float outside, float muffle)
{
    const Weather& w = n.weather;
    const float blow = between(w.wind * w.gust, 7.0f, 30.0f), cut = glm::mix(20000.0f, 700.0f, muffle);
    s.bed("ship/storm_wind_3", outside * 0.42f * blow, cut, 0.92f + 0.12f * w.gust);
    s.bed("ship/storm_wind_1", outside * 0.55f * between(w.wind * w.gust, 18.0f, 38.0f), cut);
    // Thunder comes after the flash, by how far it struck.
    if (w.flash > 0.25f && m_flash <= 0.25f && m_thunder < 0.0f) {
        m_strike = g_where.range(500.0f, 4200.0f);
        m_thunder = m_strike / 343.0f;
    }
    m_flash = w.flash;
    if (m_thunder >= 0.0f && (m_thunder -= n.dt) < 0.0f)
        s.onceHere(m_strike < 1700.0f ? "ship/thunder" : "ship/thunder_far", (m_strike < 1700.0f ? 0.8f : 0.55f) * glm::mix(1.0f, 0.4f, muffle), 1.0f, cut);
}

void Soundscape::streets(Sound& s, const Scene& n)
{
    const Weather& w = n.weather;
    const bool inside = n.wheel.driving();
    const float shut = inside ? 0.55f : 0.0f, cut = inside ? 2600.0f : 20000.0f;
    storm(s, n, 0.85f - shut * 0.5f, shut);
    s.space(Space::Street, 0.7f, 0.22f);
    s.space(Space::Alley, 0.3f, 0.22f);
    const float light = between(w.rain, 0.2f, 4.0f), heavy = between(w.rain, 6.0f, 26.0f);
    s.bed("weather/rain_street_1", (0.30f * light * (1.0f - 0.6f * heavy)) * (1.0f - shut), cut);
    s.bed("weather/rain_street_3", 0.48f * heavy * (1.0f - shut), cut);
    if (inside)
        s.bed("weather/rain_roof_1", 0.34f * light);
    s.bed("weather/wind_wires_1", 0.22f * between(w.wind * w.gust, 11.0f, 26.0f) * (1.0f - shut), cut);
    if (s.chance(glm::mix(60.0f, 9.0f, w.severity)) && w.wind > 13.0f)
        s.once("weather/gust_metal", near(g_where, n.eye, 14.0f, 45.0f), 0.8f, 9.0f, g_where.range(0.92f, 1.06f), cut);

    // The city's own murmur, by who is about and where.
    const glm::vec2 at{n.eye.x, n.eye.z};
    const float people = std::min(1.0f, float(n.crowd.size()) / 90.0f), late = 1.0f - 0.85f * between(n.hour, 23.5f, 26.5f);
    const float ginza = 1.0f - between(glm::length(at), 260.0f, 620.0f);
    s.bed("street/crowd_ginza_1", 0.20f * people * (0.35f + 0.65f * ginza) * late * (1.0f - shut), cut);
    s.bed("street/footsteps_many_1", 0.14f * people * late * (1.0f - shut), cut);
    s.bed("street/traffic_jam_1", 0.09f * ginza * late * (1.0f - shut), 1800.0f);
    s.from("street/station_1", 0, {-737.0f, 5.0f, 570.0f}, 0.5f * late, 45.0f, 1.0f, {}, cut);
    s.from("pachinko/parlour_1", 1, parlour, 0.55f * (1.0f - between(n.hour, 22.6f, 23.1f)), 7.0f, 1.0f, {}, cut);
    s.from("music/record_japan_1", 2, {-760.0f, 3.0f, 700.0f}, 0.45f * (1.0f - between(n.hour, 25.6f, 26.0f)), 5.0f, 1.0f, {}, 3200.0f); // from a bar
    s.from("market/fish_market_1", 3, {520.0f, 3.0f, 900.0f}, 0.4f * between(n.hour, 25.5f, 26.5f), 60.0f, 1.0f, {}, 2400.0f);
    if (s.chance(45.0f) && w.wind < 16.0f)
        s.once(n.hour < 23.0f ? "street/bicycle_bell" : "street/noodle_flute", near(g_where, n.eye, 25.0f, 70.0f), 0.55f, 14.0f, 1.0f, cut);
    if (!n.watch && s.chance(80.0f) && n.hour > 23.0f && w.wind < 20.0f)
        s.once("street/fire_watch", near(g_where, n.eye, 50.0f, 110.0f), 0.6f, 20.0f, 1.0f, cut);

    // Trains over the arches.
    if ((m_look -= n.dt) < 0.0f) {
        m_look = 2.0f;
        m_rail = glm::vec3(1e6f);
        for (const tokyo::Raised& r : n.city.raised)
            if (r.kind == 1)
                for (const glm::vec2& p : r.points)
                    if (glm::distance(p, at) < glm::distance(glm::vec2(m_rail.x, m_rail.z), at))
                        m_rail = {p.x, 7.5f, p.y};
    }
    if (glm::distance(m_rail, n.eye) < 320.0f && s.chance(n.hour < 24.8f ? 55.0f : 400.0f))
        s.once("train/overhead", m_rail, 0.9f, 22.0f, 1.0f, cut);

    // What's going by.
    int voices = 0;
    for (const auto& p : n.traffic.passing(n.eye, 120.0f)) {
        if (++voices > 9)
            break;
        const glm::vec3 from = p.at + glm::vec3(0, 0.7f, 0);
        const float v = p.speed, work = 0.35f + 0.65f * p.throttle;
        const char* going = "cars/small_run_1";
        const char* standing = "cars/small_idle_2";
        float loud = 0.42f, reach = 5.0f, top = 13.0f;
        switch (p.model) {
        case Model::Lorry: going = "cars/truck_drive_1"; standing = "cars/truck_idle_1"; loud = 0.60f; reach = 7.0f; break;
        case Model::Bus: going = "cars/bus_1"; standing = "cars/truck_idle_2"; loud = 0.55f; reach = 7.0f; break;
        case Model::Scooter: going = standing = "cars/scooter_1"; loud = 0.40f; break;
        case Model::ThreeWheeler: going = standing = "cars/scooter_2"; loud = 0.48f; top = 10.0f; break;
        case Model::Tram: going = standing = "tram/motor_1"; loud = 0.60f; reach = 8.0f; break;
        default: break;
        }
        const float move = between(v, 0.4f, 3.0f);
        s.from(going, p.id * 4 + 2, from, loud * work * (going == standing ? 0.4f + 0.6f * move : move), reach, 0.72f + 0.50f * v / top, p.velocity, cut);
        if (going != standing)
            s.from(standing, p.id * 4 + 3, from, 0.22f * (1.0f - move), 4.0f, 1.0f, p.velocity, cut);
        if (w.wet > 0.2f && v > 3.0f)
            s.from("weather/rain_street_2", p.id * 4 + 4, from, 0.16f * w.wet * between(v, 3.0f, 14.0f), 5.0f, 1.25f, p.velocity, cut);
        const float far = glm::distance(p.at, n.eye);
        if (p.model == Model::Tram && far < 60.0f && s.chance(14.0f))
            s.once("tram/bell", from + glm::vec3(0, 1.5f, 0), 0.6f, 12.0f, 1.0f, cut);
        else if (p.model != Model::Tram && v < 1.0f && far < 80.0f && s.chance(90.0f))
            s.once(p.model == Model::Lorry || p.model == Model::Bus ? "cars/horn" : "cars/small_horn", from, 0.5f, 10.0f, 1.0f, cut);
    }

    if (inside) { // your own engine, by its revs
        const auto& st = n.wheel.state();
        const float turn = std::clamp(st.rpm / 3000.0f, 0.2f, 1.7f), pull = 0.45f + 0.55f * st.throttle;
        const bool lorry = n.wheel.model() == Model::Lorry;
        const float idle = 1.0f - between(st.rpm, 900.0f, 1700.0f);
        s.bed(lorry ? "cars/truck_idle_1" : "cars/small_idle_1", 0.34f * idle, 5200.0f);
        s.bed(lorry ? "cars/truck_drive_1" : "cars/small_run_1", 0.40f * (1.0f - idle) * pull, 5200.0f, 0.55f + 0.55f * turn);
        if (w.wet > 0.2f)
            s.bed("weather/rain_street_2", 0.22f * w.wet * between(std::abs(st.forwardSpeed), 3.0f, 16.0f), 6000.0f, 1.2f);
    }
}

void Soundscape::water(Sound& s, const Scene& n)
{
    const float shore = between(n.eye.z, 1500.0f, 2150.0f);
    const float sea = between(n.weather.sea, 0.5f, 5.0f);
    if (n.trip.under()) {
        storm(s, n, 0.95f, 0.0f);
        s.bed("harbour/launch_engine_1", 0.46f, 9000.0f);
        s.bed("ship/waves_hull_2", 0.30f + 0.25f * sea);
        s.bed("weather/rain_roof_2", 0.20f * between(n.weather.rain, 0.5f, 12.0f));
        if (s.chance(glm::mix(26.0f, 6.0f, sea)))
            s.onceHere("ship/wave_hit", 0.30f + 0.4f * sea, g_where.range(0.9f, 1.1f));
        s.from("ship/engine_room_1", 9, Aboard::kAnchorage, 0.7f, 45.0f, 1.0f, {}, 500.0f);
    } else {
        s.bed("harbour/pier_lap_1", 0.34f * shore);
        s.bed("harbour/rigging_1", 0.16f * shore * between(n.weather.wind, 9.0f, 20.0f));
    }
    if (shore > 0.0f) {
        s.from("harbour/bell_buoy_1", 5, {420.0f, 0.0f, 2850.0f}, 0.7f, 60.0f);
        if (s.chance(150.0f))
            s.once("harbour/fog_horn", {-300.0f, 5.0f, 3600.0f}, 0.9f * shore, 500.0f, 1.0f, 1600.0f);
    }
}

void Soundscape::club(Sound& s, const Scene& n)
{
    const Weather& w = n.weather;
    const bool below = n.ship.isBelow();
    const float sea = between(w.sea, 0.8f, 7.0f), lurch = std::min(1.0f, std::abs(n.ship.ship().rollRate()) * 14.0f);
    m_roll += (lurch - m_roll) * std::min(1.0f, n.dt * 2.0f);
    storm(s, n, below ? 0.14f : 0.42f, 0.85f);
    s.bed("weather/typhoon_indoors_1", (below ? 0.05f : 0.26f) * w.severity);
    s.bed("ship/hull_working_1", (below ? 0.30f : 0.10f) * (0.25f + 0.75f * sea) * (0.4f + 0.6f * m_roll), below ? 20000.0f : 4000.0f);
    s.bed("ship/waves_hull_1", (below ? 0.45f : 0.12f) * (0.4f + 0.6f * sea));
    s.bed("ship/engine_room_1", below ? 0.26f : 0.035f, below ? 6000.0f : 260.0f);
    if (s.chance(glm::mix(40.0f, 7.0f, sea)))
        s.once("ship/hull_creak", near(g_where, n.eye, 4.0f, 14.0f), 0.35f + 0.35f * m_roll, 8.0f, g_where.range(0.85f, 1.05f));
    const glm::vec3 band = n.ship.worldAt({5.5f, 1.4f, -17.0f});
    // Songs of the shellac years on the club's gramophone.
    s.music({"music/record_jazz_1", "music/piano_1", "music/record_tango_1", "music/record_hawaii_1", "music/record_jazz_2", "music/record_tango_2"}, band, below ? 0.22f : 0.85f, 9.0f,
            below ? 320.0f : 9000.0f);
    if (below) {
        s.space(Space::Garage, 0.7f, 0.30f);
        s.space(Space::Tunnel, 0.3f, 0.30f);
        const float pump = std::abs(n.ship.ship().pumping());
        for (int k = 0; k < 2; ++k)
            s.from("ship/pump_motor_1", uint32_t(20 + k), n.ship.worldAt(PumpRoom::kAt + glm::vec3(k ? 2.6f : -2.6f, 1.0f, -0.4f)), 0.75f * pump, 3.0f);
        return;
    }
    s.space(Space::Hall, 0.35f, 0.16f);
    s.space(Space::Room, 0.65f, 0.16f);
    const float busy = 1.0f - 0.45f * between(n.hour, 26.0f, 29.0f);
    s.bed("room/crowd_1", 0.46f * busy);
    s.bed("crowd/gambling_1", 0.20f * busy);
    if (s.chance(9.0f / busy)) // somebody else's machine
        s.once(g_where.below(3) ? "slots/reel_stop" : "slots/coin_payout", n.ship.worldAt({g_where.range(-4.0f, 4.0f), 1.0f, 12.6f}), 0.30f, 3.0f);
    if (s.chance(12.0f / busy))
        s.once("room/glass_clink", n.ship.worldAt({g_where.range(-4.0f, 4.0f), 1.1f, -16.9f}), 0.4f, 4.0f);
    if (s.chance(10.0f / busy))
        s.once("chips/stack", n.ship.worldAt({g_where.range(-4.6f, 5.0f), 0.9f, g_where.range(-1.2f, 5.8f)}), 0.35f, 3.0f);
    if (s.chance(70.0f / busy)) // the craps table comes good
        s.once(g_where.below(2) ? "crowd/cheer_small" : "crowd/react", n.ship.worldAt({-4.6f, 1.4f, 4.2f}), 0.45f, 5.0f);
}

void Soundscape::indoors(Sound& s, const Scene& n)
{
    if (n.room == 2) { // the parlour drowns the storm
        s.space(Space::Room, 0.8f, 0.16f);
        s.bed("pachinko/parlour_1", 0.62f);
        s.bed("weather/rain_street_1", 0.05f * between(n.weather.rain, 0.5f, 14.0f), 1400.0f);
        return;
    }
    const bool vault = n.room == 0; // four feet of brick; the card room has a paper window
    storm(s, n, vault ? 0.10f : 0.30f, vault ? 0.95f : 0.70f);
    s.space(vault ? Space::Tunnel : Space::Room, vault ? 0.45f : 0.8f, vault ? 0.22f : 0.12f);
    s.space(Space::Room, vault ? 0.55f : 0.8f, vault ? 0.22f : 0.12f);
    const float rain = between(n.weather.rain, 0.5f, 14.0f);
    s.bed(vault ? "weather/rain_street_1" : "weather/rain_roof_1", (vault ? 0.05f : 0.24f) * rain, vault ? 500.0f : 5000.0f);
    if (!vault)
        s.bed("street/crowd_ginza_1", 0.05f * (1.0f - between(n.hour, 23.5f, 26.0f)), 900.0f);
}

void Soundscape::hear(Sound& s, const Scene& n, std::vector<Cue>& cues)
{
    if (n.room >= 0)
        indoors(s, n);
    else if (n.trip.under())
        water(s, n);
    else if (n.aboard)
        club(s, n);
    else {
        streets(s, n);
        water(s, n);
    }
    // Your own feet.
    m_step += std::abs(n.walked);
    if (m_step > (n.running ? 1.15f : 0.76f)) {
        m_step = 0.0f;
        const char* on = n.room >= 0 ? "room/step_carpet" : n.aboard ? n.ship.isBelow() ? "room/step_steel" : "room/step_carpet" : n.running ? "steps/concrete_run" : "steps/concrete_walk";
        s.onceHere(on, n.room >= 0 ? 0.12f : n.aboard ? n.ship.isBelow() ? 0.30f : 0.16f : 0.26f, g_where.range(0.94f, 1.06f));
    }
    for (const Cue& c : cues)
        s.once(c.sound, n.ship.worldAt(c.at), 0.8f * c.gain, 1.6f, g_where.range(0.97f, 1.03f));
    cues.clear();
}

} // namespace deck
