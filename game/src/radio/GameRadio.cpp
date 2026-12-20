#include "radio/GameRadio.h"

#include "Traffic.h"
#include "World.h"
#include "acoustics/SceneAcoustics.h"
#include "places/PlaceCatalog.h"

#include <redline/Audio.h>
#include <redline/AudioStream.h>
#include <redline/Renderer.h>
#include <redline/Textures.h>
#include <redline/Window.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::radio {

using redline::Rgba;
using redline::TextAlign;
using redline::audio::AudioStream;

namespace {
constexpr float kPi = 3.14159265f;
constexpr int kWorldVoices = 6;
constexpr float kHoldForWheel = 0.25f;

uint32_t mix32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}
} // namespace

GameRadio::GameRadio(redline::audio::AudioDevice& device, const RadioLibrary& library)
    : m_device(device), m_library(library)
{
    // Every station on the air from the start, each somewhere in its own hour.
    const auto& stations = m_library.stations();
    for (size_t i = 0; i < stations.size(); ++i) {
        const uint32_t seed = mix32(uint32_t(i) * 7919u + 17u);
        const double startAt = double(seed % 3000u); // up to 50 minutes in
        m_clocks.push_back(std::make_unique<StationClock>(stations[i], m_library.ads(), seed, startAt));
    }
    m_car.voice = std::make_shared<RadioVoice>(Speaker::CarCabin);
    m_device.add(m_car.voice);
    for (int i = 0; i < kWorldVoices; ++i) {
        Receiver r;
        r.voice = std::make_shared<RadioVoice>(Speaker::Shop);
        r.voice->spatial = true;
        m_device.add(r.voice);
        m_world.push_back(std::move(r));
    }
}

GameRadio::~GameRadio()
{
    m_device.remove(m_car.voice.get());
    for (Receiver& r : m_world)
        m_device.remove(r.voice.get());
}

int GameRadio::presetFor(uint32_t carId) const
{
    const int n = stationCount();
    if (n == 0)
        return -1;
    const uint32_t h = mix32(carId * 2654435761u + 99u);
    if (h % 100u < 12u)
        return -1; // some people drive with the radio off
    return int((h >> 8) % uint32_t(n));
}

void GameRadio::sync(Receiver& r, int station, bool force)
{
    if (station < 0 || station >= stationCount()) {
        if (r.station >= 0)
            r.voice->stop();
        r.station = -1;
        r.serial = 0;
        return;
    }
    const StationClock& c = *m_clocks[size_t(station)];
    const Segment& seg = c.segment();
    if (!force && r.station == station && r.serial == seg.serial)
        return;
    const float rate = m_device.sampleRate();
    const double pos = c.position();
    std::shared_ptr<AudioStream> main, over;
    if (!seg.file.empty())
        main = AudioStream::open(m_library.path(seg.file), rate, pos);
    double delay = 0.0;
    if (!seg.overlay.empty() && pos < double(seg.overlayAt + seg.overlayLength)) {
        const double into = pos - double(seg.overlayAt);
        over = AudioStream::open(m_library.path(seg.overlay), rate, std::max(0.0, into));
        delay = std::max(0.0, -into);
    }
    r.voice->play(std::move(main), std::move(over), delay, seg.serial,
                  c.info().band == Band::AM);
    r.station = station;
    r.serial = seg.serial;
}

void GameRadio::banner(int station, bool songOnly)
{
    if (station < 0 || station >= stationCount()) {
        m_bannerTitle = "Radio off";
        m_bannerLine.clear();
        m_bannerTime = 2.5f;
        return;
    }
    const StationClock& c = *m_clocks[size_t(station)];
    const Segment& seg = c.segment();
    m_bannerSerial = seg.serial;
    if (!songOnly || m_bannerTime <= 0.0f)
        m_bannerTitle = c.info().name + (c.info().dial.empty() ? "" : "  " + c.info().dial);
    m_bannerLine = seg.kind == SegmentKind::Song && !seg.title.empty()
                       ? seg.title + (seg.artist.empty() ? "" : "  -  " + seg.artist)
                       : std::string();
    m_bannerTime = songOnly ? 4.0f : 4.5f;
}

void GameRadio::setCarStation(int station)
{
    if (station >= stationCount())
        station = -1;
    if (station == m_carStation)
        return;
    m_carStation = station;
    if (m_carId != 0)
        m_carStations[m_carId] = station;
    if (m_inCar) {
        m_car.voice->tuneStatic(0.3f);
        sync(m_car, station, true);
        banner(station, false);
    }
}

void GameRadio::stepCarStation(int direction)
{
    const int n = stationCount();
    if (n == 0)
        return;
    // The dial runs through every station and "off" at the end.
    int s = m_carStation < 0 ? n : m_carStation;
    s = ((s + direction) % (n + 1) + (n + 1)) % (n + 1);
    setCarStation(s == n ? -1 : s);
}

int GameRadio::worldVoicesPlaying() const
{
    int k = 0;
    for (const Receiver& r : m_world)
        k += r.station >= 0 ? 1 : 0;
    return k;
}

void GameRadio::update(const RadioInput& in, const std::vector<RadioEmitter>& emitters, float dt)
{
    const float step = in.paused ? 0.0f : std::max(dt, 0.0f);
    m_paused = in.paused;
    for (auto& c : m_clocks)
        c->advance(step, in.context);

    // ---- The car radio ----
    if (in.inCar && in.carId != 0) {
        if (!m_inCar || in.carId != m_carId) {
            m_carId = in.carId;
            auto it = m_carStations.find(in.carId);
            m_carStation = it != m_carStations.end() ? it->second : presetFor(in.carId);
            m_carStations[in.carId] = m_carStation;
            m_inCar = true;
            if (m_parked.carId == in.carId)
                m_parked = {};
            sync(m_car, m_carStation, true);
            if (m_carStation >= 0)
                banner(m_carStation, false);
        }
        sync(m_car, m_carStation, false);
        m_car.voice->spatial = false;
        // The score can dip the car radio (story moments, high wanted levels):
        // a smooth ~0.4 s glide to whatever GameMusic asks for.
        m_duckNow += (m_duck - m_duckNow) * std::min(1.0f, step * 6.0f);
        m_car.voice->gain = m_duckNow;
        m_car.voice->cutoffHz = 20000.0f;
        // A new record on your station: its name comes up.
        if (m_carStation >= 0) {
            const Segment& seg = m_clocks[size_t(m_carStation)]->segment();
            if (seg.serial != m_bannerSerial && seg.kind == SegmentKind::Song)
                banner(m_carStation, true);
        }
    } else if (m_inCar) {
        // Out of the car: its radio plays on behind the closed doors for a while.
        if (m_carStation >= 0)
            m_parked = {m_carId, in.carPosition, m_carStation, 90.0f};
        m_car.voice->stop();
        m_car.station = -1;
        m_car.serial = 0;
        m_inCar = false;
        m_carId = 0;
        m_wheelOpen = false;
    }
    if (m_parked.carId != 0) {
        m_parked.left -= step;
        if (m_parked.left <= 0.0f || glm::length(m_parked.position - in.listener) > 60.0f)
            m_parked = {};
    }

    // ---- Radios in the world: the nearest few that can be heard ----
    std::vector<RadioEmitter> all = emitters;
    if (m_parked.carId != 0) {
        RadioEmitter e;
        e.key = 0xCA000000ull + m_parked.carId;
        e.position = m_parked.position + glm::vec3(0.0f, 0.9f, 0.0f);
        e.station = m_parked.station;
        e.speaker = Speaker::CarCabin;
        e.volume = 0.55f;
        e.range = 40.0f;
        e.muffle = 1800.0f;
        all.push_back(e);
    }
    std::vector<std::pair<float, const RadioEmitter*>> near;
    for (const RadioEmitter& e : all) {
        if (e.station < 0 || e.station >= stationCount())
            continue;
        const float d = glm::length(e.position - in.listener);
        if (d < e.range)
            near.emplace_back(d, &e);
    }
    std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    if (near.size() > m_world.size())
        near.resize(m_world.size());
    for (Receiver& r : m_world)
        r.used = false;
    // Keep each radio on the receiver it already had (no restart), then hand out the rest.
    std::vector<const RadioEmitter*> unplaced;
    for (const auto& [d, e] : near) {
        bool found = false;
        for (Receiver& r : m_world)
            if (!r.used && r.key == e->key && r.station == e->station) {
                r.used = found = true;
                break;
            }
        if (!found)
            unplaced.push_back(e);
    }
    for (const RadioEmitter* e : unplaced)
        for (Receiver& r : m_world)
            if (!r.used) {
                r.used = true;
                r.key = e->key;
                sync(r, e->station, true);
                break;
            }
    for (Receiver& r : m_world) {
        if (!r.used) {
            if (r.station >= 0)
                sync(r, -1, false);
            r.key = 0;
            continue;
        }
        const RadioEmitter* e = nullptr;
        for (const auto& [d, em] : near)
            if (em->key == r.key)
                e = em;
        if (!e)
            continue;
        sync(r, e->station, false);
        const float d = std::max(glm::length(e->position - in.listener), 0.3f);
        // Inverse distance from 2 m, fading out over the last quarter of its range.
        float g = e->volume * std::min(1.0f, 2.0f / d);
        g *= std::clamp((e->range - d) / (0.25f * e->range), 0.0f, 1.0f);
        r.voice->speaker = int(e->speaker);
        if (SceneAcoustics* a = SceneAcoustics::current()) {
            const redline::audio::Placement p = a->placeLasting(e->key ^ 0x5AD10ull, e->position);
            r.voice->gain = g * p.gainScale * (in.paused ? 0.0f : 1.0f);
            r.voice->cutoffHz = std::min(e->muffle, p.cutoffHz);
            r.voice->azimuth = p.azimuth;
            r.voice->elevation = p.elevation;
            r.voice->send = p.send;
        } else {
            const glm::vec3 to = (e->position - in.listener) / d;
            r.voice->gain = g;
            r.voice->cutoffHz = e->muffle;
            r.voice->azimuth = std::asin(std::clamp(glm::dot(to, in.right), -1.0f, 1.0f));
            r.voice->elevation = 0.0f;
            r.voice->send = 0.2f;
        }
    }

    m_car.voice->collect();
    for (Receiver& r : m_world)
        r.voice->collect();
    m_bannerTime = std::max(0.0f, m_bannerTime - dt);
}

std::vector<RadioEmitter> GameRadio::trafficRadios(const TrafficSystem& traffic, const Car* own, const glm::vec3& listener,
                                                   int stations, float hour)
{
    std::vector<RadioEmitter> out;
    if (stations <= 0)
        return out;
    const bool night = hour >= 20.0f || hour < 4.0f;
    for (const auto& a : traffic.agents()) {
        if (a->mode == TrafficAgent::Mode::Abandoned || a->unit != 0 || (own && a->car == own))
            continue;
        const float d = glm::length(a->position - listener);
        if (d > 45.0f)
            continue;
        const uint32_t h = mix32(a->id * 0x9E3779B1u + 17u);
        if (h % 100u >= 34u)
            continue; // radio off
        const bool loud = (h >> 8) % 100u < (night ? 22u : 9u);
        RadioEmitter e;
        e.key = 0x7AFF1C0000000000ull + a->id;
        e.position = a->position + glm::vec3(0.0f, 0.9f, 0.0f);
        // Loud cars lean to the stations with a beat (hip-hop, house, rock), the rest anywhere on the dial.
        e.station = int((h >> 16) % uint32_t(stations));
        if (loud) {
            static const char* const kBeat[] = {"southside", "deepdish", "krust", "pachanga"};
            const auto& all = RadioLibrary::shared().stations();
            const std::string want = kBeat[(h >> 16) % 4u];
            for (int k = 0; k < int(all.size()) && k < stations; ++k)
                if (all[size_t(k)].id == want)
                    e.station = k;
        }
        e.speaker = loud ? Speaker::Boombox : Speaker::CarCabin;
        e.volume = loud ? 1.1f : 0.32f;
        e.range = loud ? 45.0f : 16.0f;
        e.muffle = loud ? 9000.0f : 1600.0f; // windows down, or through the glass
        out.push_back(e);
    }
    return out;
}

std::vector<RadioEmitter> GameRadio::worldRadios(const World& world, const glm::vec3& listener, int stations)
{
    std::vector<RadioEmitter> out;
    if (stations <= 0)
        return out;
    auto stationFor = [&](uint32_t salt) { return int(mix32(salt) % uint32_t(stations)); };
    // The hand-built businesses: a radio behind the counter.
    for (const PlaceSite& s : world.placeSites()) {
        if (!s.valid() || placeInfo(s.id).kind != PlaceKind::Business || s.id == PlaceId::PoliceHQ ||
            s.id == PlaceId::ChasedBankHQ)
            continue;
        const glm::vec2 c(0.5f * (s.x0 + s.x1), 0.5f * (s.z0 + s.z1));
        const float y = world.groundHeight(c) + 2.2f;
        const glm::vec3 p(c.x, y, c.y);
        if (glm::length(p - listener) > 80.0f)
            continue;
        RadioEmitter e;
        e.key = 0x91ACE000ull + uint64_t(int(s.id) + 1);
        e.position = p;
        e.station = stationFor(uint32_t(int(s.id)) * 31u + 5u);
        e.speaker = Speaker::Shop;
        e.volume = 0.5f;
        e.range = 28.0f;
        out.push_back(e);
    }
    // Gas station kiosks.
    const auto& fuel = world.fuelSites();
    for (size_t i = 0; i < fuel.size(); ++i) {
        const auto& f = fuel[i];
        const glm::vec2 back(-std::sin(f.yaw), -std::cos(f.yaw));
        const glm::vec2 c = f.centre + back * (f.half.y * 0.8f);
        const glm::vec3 p(c.x, world.groundHeight(c) + 2.0f, c.y);
        if (glm::length(p - listener) > 80.0f)
            continue;
        RadioEmitter e;
        e.key = 0xF0E10000ull + i;
        e.position = p;
        e.station = stationFor(uint32_t(i) * 977u + 3u);
        e.speaker = Speaker::Shop;
        e.volume = 0.45f;
        e.range = 26.0f;
        out.push_back(e);
    }
    return out;
}

// ---- Input and HUD ----------------------------------------------------------------

void GameRadio::loadHud()
{
    m_hudReady = m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
}

void GameRadio::readInput(redline::Window& window, bool allowed, float dt)
{
    if (!allowed || !m_inCar) {
        m_wheelOpen = false;
        m_down = false;
        m_held = 0.0f;
        return;
    }
    const bool down = window.isKeyDown(redline::Key::U);
    if (down) {
        m_held += dt;
        if (!m_down) {
            m_down = true;
            m_held = 0.0f;
        }
        if (m_held >= kHoldForWheel && !m_wheelOpen) {
            m_wheelOpen = true;
            m_cursor = glm::vec2(0.0f);
            m_hover = -2;
        }
        if (m_wheelOpen) {
            m_cursor += window.mouseDelta();
            const float len = glm::length(m_cursor);
            if (len > 140.0f)
                m_cursor *= 140.0f / len;
            const int slots = stationCount() + 1; // "off" at the top, then the dial
            if (len > 22.0f && slots > 1) {
                float a = std::atan2(m_cursor.y, m_cursor.x) + kPi * 0.5f;
                a = std::fmod(a + 2.0f * kPi + kPi / float(slots), 2.0f * kPi);
                const int slot = std::clamp(int(a / (2.0f * kPi / float(slots))), 0, slots - 1);
                m_hover = slot == 0 ? -1 : slot - 1;
            }
            // The scroll wheel walks round it too.
            const float scroll = window.scrollDelta();
            if (scroll != 0.0f) {
                const int n = stationCount();
                int s = m_hover < -1 ? (m_carStation < 0 ? n : m_carStation) : (m_hover < 0 ? n : m_hover);
                s = ((s + (scroll < 0.0f ? 1 : -1)) % (n + 1) + (n + 1)) % (n + 1);
                m_hover = s == n ? -1 : s;
            }
        }
        return;
    }
    if (m_down) {
        m_down = false;
        if (m_wheelOpen) {
            m_wheelOpen = false;
            if (m_hover >= -1)
                setCarStation(m_hover);
        } else {
            stepCarStation(+1); // a tap: the next station
        }
    }
}

void GameRadio::drawHud(redline::Renderer& renderer, glm::ivec2 size)
{
    if (!m_hudReady || size.x <= 0)
        return;
    const float s = float(size.y) / 1080.0f;
    const glm::vec2 centre(float(size.x) * 0.5f, float(size.y) * 0.5f);
    const Rgba accent{0.86f, 0.13f, 0.16f, 1.0f};
    if (m_wheelOpen) {
        m_hud.append(renderer.overlay);
        const int slots = stationCount() + 1;
        const float r0 = 110.0f * s, r1 = 300.0f * s;
        m_hud.disc(centre, r1 + 16.0f * s, Rgba::black(0.35f));
        const float seg = 2.0f * kPi / float(slots);
        for (int i = 0; i < slots; ++i) {
            const int station = i - 1;
            const float mid = -kPi * 0.5f + float(i) * seg;
            const bool hover = station == m_hover || (m_hover < -1 && station == m_carStation);
            m_hud.arc(centre, r0, r1, mid - seg * 0.5f + 0.01f, mid + seg * 0.5f - 0.01f,
                      hover ? accent.withAlpha(0.85f) : Rgba::black(0.55f));
            const glm::vec2 at = centre + glm::vec2(std::cos(mid), std::sin(mid)) * ((r0 + r1) * 0.5f);
            if (station < 0) {
                m_hud.text("Off", at + glm::vec2(0.0f, 8.0f * s), 26.0f * s, Rgba::white(), TextAlign::Center);
                continue;
            }
            const StationInfo& info = m_clocks[size_t(station)]->info();
            // Two short lines: the name split where it fits, the dial under it.
            std::string a = info.name, b;
            const size_t sp = a.find(' ', a.size() / 2 > 3 ? a.size() / 2 - 3 : 0);
            if (sp != std::string::npos && m_hud.textWidth(a, 21.0f * s) > (r1 - r0) * 0.85f) {
                b = a.substr(sp + 1);
                a = a.substr(0, sp);
            }
            m_hud.text(a, at + glm::vec2(0.0f, b.empty() ? -2.0f * s : -10.0f * s), 21.0f * s, Rgba::white(), TextAlign::Center);
            if (!b.empty())
                m_hud.text(b, at + glm::vec2(0.0f, 10.0f * s), 21.0f * s, Rgba::white(), TextAlign::Center);
            m_hud.text(info.dial, at + glm::vec2(0.0f, b.empty() ? 18.0f * s : 30.0f * s), 17.0f * s, Rgba::white(0.7f),
                       TextAlign::Center);
        }
        m_hud.disc(centre, r0 - 6.0f * s, Rgba::black(0.65f));
        const int shown = m_hover >= -1 ? m_hover : m_carStation;
        if (shown >= 0 && shown < stationCount()) {
            const StationClock& c = *m_clocks[size_t(shown)];
            m_hud.text(c.info().name, centre + glm::vec2(0.0f, -14.0f * s), 24.0f * s, Rgba::white(), TextAlign::Center);
            m_hud.text(c.info().genre, centre + glm::vec2(0.0f, 10.0f * s), 17.0f * s, Rgba::white(0.75f), TextAlign::Center);
            const Segment& seg = c.segment();
            std::string now = seg.kind == SegmentKind::Song ? seg.title
                              : seg.kind == SegmentKind::Ad ? "Commercial break"
                                                            : c.info().dj;
            if (m_hud.textWidth(now, 16.0f * s) > r0 * 1.8f)
                now = now.substr(0, 22) + "...";
            m_hud.text(now, centre + glm::vec2(0.0f, 32.0f * s), 16.0f * s, Rgba::white(0.6f), TextAlign::Center);
        } else {
            m_hud.text("Radio off", centre + glm::vec2(0.0f, 9.0f * s), 26.0f * s, Rgba::white(), TextAlign::Center);
        }
        m_hud.shadowedText("Let go to tune in. Tap the key for the next station.", centre + glm::vec2(0.0f, r1 + 52.0f * s),
                           22.0f * s, Rgba::white(0.8f), TextAlign::Center);
        return;
    }
    if (m_bannerTime > 0.0f && m_inCar) {
        m_hud.append(renderer.overlay);
        const float a = std::min(1.0f, m_bannerTime / 0.6f);
        const glm::vec2 top(centre.x, 70.0f * s);
        m_hud.shadowedText(m_bannerTitle, top, 40.0f * s, Rgba::white(a), TextAlign::Center);
        if (!m_bannerLine.empty())
            m_hud.shadowedText(m_bannerLine, top + glm::vec2(0.0f, 34.0f * s), 24.0f * s, Rgba::white(0.85f * a),
                               TextAlign::Center);
    }
}

} // namespace sandbox::radio

// ---- Listening demo ---------------------------------------------------------------

namespace sandbox::radio {

bool renderRadioDemo(const std::string& path)
{
    using namespace redline::audio;
    const RadioLibrary& lib = RadioLibrary::shared();
    if (lib.stations().empty())
        return false;
    AudioStream::setSynchronous(true); // decode on this thread: nothing races the mix
    AudioDevice mixer(false);
    const float rate = mixer.sampleRate();
    std::vector<float> all, block(size_t(512 * 2));
    GameRadio radio(mixer, lib);
    RadioInput in;
    in.context.hour = 21.0f;
    std::vector<RadioEmitter> none;
    auto run = [&](float seconds, const std::vector<RadioEmitter>& em) {
        const float dt = 512.0f / rate;
        for (int b = 0; b < int(seconds * rate / 512.0f); ++b) {
            radio.update(in, em, dt);
            std::fill(block.begin(), block.end(), 0.0f);
            mixer.mix(block.data(), 512);
            all.insert(all.end(), block.begin(), block.end());
        }
    };
    // In the car: 14 s on its station, then across the dial (static between).
    in.inCar = true;
    in.carId = 4242;
    run(14.0f, none);
    for (int k = 0; k < std::min(radio.stationCount(), 4); ++k) {
        radio.stepCarStation(+1);
        run(6.0f, none);
    }
    // Out of the car (it plays on behind its doors), walking past a shop radio.
    in.inCar = false;
    in.carPosition = glm::vec3(0.0f);
    RadioEmitter shop;
    shop.key = 77;
    shop.station = radio.stationCount() > 1 ? 1 : 0;
    shop.speaker = Speaker::Shop;
    shop.position = glm::vec3(0.0f, 2.0f, -30.0f);
    for (int k = 0; k < 40; ++k) {
        in.listener = glm::vec3(-3.0f, 1.7f, -float(k) * 1.2f);
        run(0.5f, {shop});
    }
    AudioStream::setSynchronous(false);
    return writeWav(path, all, int(rate));
}

} // namespace sandbox::radio
