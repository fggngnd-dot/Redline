// The testing arena on the screen: the camera, the picture, the picker, the map.
#include "Arena.h"

#include <redline/Log.h>
#include <redline/Profiler.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace bay {

using glm::quat;
using glm::vec2;
using glm::vec3;
using redline::Rgba;
using redline::TextAlign;

namespace {
constexpr float kPi = 3.14159265f;
const Rgba kDark{0.05f, 0.06f, 0.075f, 0.74f}, kInk{0.05f, 0.06f, 0.075f, 1}, kWhite{1, 1, 1, 1}, kSoft{1, 1, 1, 0.66f}, kGold{1.0f, 0.82f, 0.30f, 1}, kFire{1.0f, 0.48f, 0.16f, 1}, kSheet{0.07f, 0.08f, 0.10f, 0.95f},
    kPale{0.82f, 0.85f, 0.90f, 1};
float yawOf(const quat& q)
{
    const vec3 f = q * vec3(0, 0, 1);
    return std::atan2(f.x, f.z);
}
std::string clockOf(double s)
{
    char t[32];
    std::snprintf(t, sizeof t, "%d:%05.2f", int(s / 60), std::fmod(s, 60.0));
    return t;
}
} // namespace

void Arena::camera(float dt)
{
    vec3 at = m_eye, to = m_eye + vec3(0, 0, 1);
    float fov = 65;
    const Ask& c = m_ask;
    if (m_free) {
        m_yaw = std::remainder(m_yaw - c.look.x, 2 * kPi);
        m_pitch = std::clamp(m_pitch + c.look.y, -1.5f, 1.5f);
        m_freeSpeed = std::clamp(m_freeSpeed * (1 + 0.15f * c.zoom), 1.5f, 120.0f);
        const vec3 f{std::sin(m_yaw) * std::cos(m_pitch), std::sin(m_pitch), std::cos(m_yaw) * std::cos(m_pitch)}, r{-std::cos(m_yaw), 0, std::sin(m_yaw)};
        m_freeAt += (f * c.ahead + r * c.side + vec3(0, c.up, 0)) * (m_freeSpeed * (c.fast ? 4.0f : 1.0f) * dt);
        m_freeAt.y = std::clamp(m_freeAt.y, 0.25f, 400.0f);
        m_freeAt.x = std::clamp(m_freeAt.x, -640.0f, 640.0f);
        m_freeAt.z = std::clamp(m_freeAt.z, -520.0f, 520.0f);
        at = m_freeAt;
        to = at + f;
    } else if (m_me) {
        const Motion s = motion(*m_me);
        const Model& m = model(*m_me);
        float reach = m.half.z, tall = m.half.y;
        for (const Unit* t = m_me->pulls; t; t = t->pulls)
            reach += model(*t).half.z * 0.75f, tall = std::max(tall, model(*t).half.y);
        m_orbitIdle = glm::length(c.look) > 0.0005f ? 0.0f : m_orbitIdle + dt;
        m_orbit = std::remainder(m_orbit - c.look.x, 2 * kPi);
        m_orbitPitch = std::clamp(m_orbitPitch - c.look.y, -0.1f, 1.45f);
        m_zoom = std::clamp(m_zoom * (1 - 0.1f * c.zoom), 0.45f, 3.5f);
        if (m_orbitIdle > 1.6f && std::abs(s.ahead) > 2.0f)
            m_orbit -= m_orbit * std::min(1.0f, dt * 1.8f);
        // Behind the way it points, or the way it flies when it is upside down in a loop.
        const vec3 nose = s.turn * vec3(0, 0, 1);
        if (std::abs(nose.y) < 0.85f && (s.turn * vec3(0, 1, 0)).y > 0.1f)
            m_yaw += std::remainder(yawOf(s.turn) - m_yaw, 2 * kPi) * std::min(1.0f, dt * 6);
        const vec3 middle = s.at + s.turn * vec3(0, m.half.y * 0.6f, 0) + vec3(0, tall * 0.25f, 0);
        if (m_above) {
            to = middle;
            at = middle + vec3(0, (14 + reach * 2.4f) * m_zoom, 0) - vec3(std::sin(m_yaw), 0, std::cos(m_yaw)) * 0.05f;
        } else {
            const float a = m_yaw + m_orbit, far = (reach * 1.75f + 3.0f) * m_zoom * (1 + 0.1f * m_boost);
            const vec3 back{-std::sin(a) * std::cos(m_orbitPitch), std::sin(m_orbitPitch), -std::cos(a) * std::cos(m_orbitPitch)};
            to = middle + vec3(0, 0.2f, 0);
            at = to + back * far;
            if (const auto hit = m_world->castRay(to, at); hit.hit && hit.fraction * far > 2.0f) // (not through a ramp or a wall)
                at = to + back * std::max(2.0f, hit.fraction * far - 0.4f);
            const auto floor = m_world->castRay(at + vec3(0, 3, 0), at - vec3(0, 0.5f, 0));
            if (floor.hit && floor.point.y + 0.4f > at.y && floor.point.y < to.y)
                at.y = floor.point.y + 0.4f;
            fov = 62 + std::min(12.0f, std::abs(s.ahead) * 0.18f) + 12 * m_boost;
        }
    }
    m_fov += (fov - m_fov) * std::min(1.0f, dt * 6);
    m_eye = at;
    m_size = vec2(m_window.framebufferSize());
    m_camera.position = at;
    const vec3 head = m_above && !m_free ? vec3(std::sin(m_yaw), 0, std::cos(m_yaw)) : vec3(0, 1, 0);
    m_camera.view = glm::lookAt(at, to, head);
    m_camera.projection = glm::perspective(glm::radians(m_fov), m_size.x / std::max(1.0f, m_size.y), 0.1f, 2500.0f);
}

std::vector<vec3> Arena::exhausts(const Model& m) const
{
    if (m.bike >= 0)
        return {{0.13f, 0.36f, -m.half.z * 0.75f}};
    std::vector<vec3> out;
    for (const vec3& p : m.data.exhausts)
        if (p.z < 0 && out.size() < 4)
            out.push_back(p);
    if (out.empty())
        for (float s : {-0.5f, 0.5f})
            out.push_back({s * m.half.x, 0.42f, -m.half.z + 0.05f});
    return out;
}

void Arena::drawUnit(const Unit& u, bool night)
{
    const Model& m = model(u);
    const bool mine = &u == m_me;
    const Motion s = motion(u);
    if (u.bike) {
        const auto& b = *u.bike;
        const quat back = glm::inverse(b.current.rotation);
        sandbox::bikes::BikePackPose p;
        p.steer = b.wheels[0].steer;
        p.wheelsKnown = true;
        p.standDown = !mine;
        for (size_t w = 0; w < 2; ++w) {
            p.axle[w] = back * (b.wheels[w].centre - b.current.position);
            p.wheel[w] = back * b.wheels[w].rotation;
        }
        p.frontBrake = b.controls.brake;
        p.rearBrake = std::max(b.controls.brake * 0.5f, b.controls.rearBrake);
        p.clutch = 1.0f - b.clutch;
        p.throttle = b.throttle;
        int lights = mine ? 1 | 4096 | (b.controls.brake > 0.05f ? 2 : 0) : 0;
        vec3 at = s.at;
        if (const Show* show = showing(u))
            show->bike(p, at, lights);
        m_fleet.drawBike(m_instances, m, at, s.turn, p, lights, m_eye);
    } else {
        const Unit* front = &u;
        while (front->pulledBy)
            front = front->pulledBy;
        int lights = 0;
        if (front == m_me) {
            const auto& v = m_me->vehicle->state();
            lights = (night ? 1 : 0) | (m_me->vehicle->brakeInput() > 0.05f ? 2 : 0) | (v.forwardSpeed < -0.3f ? 4 : 0);
        }
        if (Show* show = showing(u))
            show->draw(m_fleet, m_detail, m_instances, s.at, s.turn, lights & ~6, m_eye, u.vehicle->wheels(), u.pose);
        else
            m_fleet.draw(m_instances, m, s.at, s.turn, lights, m_eye, &u.vehicle->wheels(), mine || glm::distance(s.at, m_eye) < 60, &u.pose);
    }
    auto add = [&](const char* name, const vec3& at, const glm::mat3& turn) {
        const auto f = m_named.find(name);
        if (f == m_named.end())
            return;
        redline::MeshInstance i;
        i.mesh = m_things[size_t(f->second)].mesh.get();
        i.rotation = turn;
        i.position = at;
        m_instances.push_back(i);
    };
    // The ball mount, on whatever has (or could take) a trailer on a ball.
    vec3 p;
    const Unit* on = u.pulls;
    if (!on && mine && !u.bike)
        on = nearestTrailer(40, true);
    if (on && model(*on).takes == Hitch::Ball && Fleet::towPoint(m, model(*on), p))
        add("hitchball", s.at + s.turn * p, glm::mat3_cast(s.turn));
    if (mine && m_boost > 0.05f) {
        const glm::mat3 behind = glm::mat3_cast(s.turn * glm::angleAxis(-kPi / 2, vec3(1, 0, 0)));
        int k = 0;
        const auto pipes = exhausts(m);
        for (const vec3& e : pipes) {
            const float t = float(m_time) * 60 + float(k++) * 7, shake = 0.85f + 0.25f * std::sin(t * 1.7f) * std::sin(t * 0.61f + 2);
            const float wide = (m.bike >= 0 ? 0.7f : std::clamp(m.half.x, 0.8f, 1.6f)) * (0.9f + 0.15f * std::sin(t * 2.3f)), deep = wide * (0.5f + 1.1f * m_boost) * shake;
            add("flame", s.at + s.turn * e, behind * glm::mat3(wide, 0, 0, 0, deep, 0, 0, 0, wide));
        }
        redline::LocalLight l;
        l.position = s.at + s.turn * vec3(0, 0.6f, -m.half.z - 0.9f);
        l.radius = 14;
        l.color = vec3(1.0f, 0.5f, 0.16f) * (26.0f * m_boost);
        l.halo = 0.3f;
        m_renderer.localLights.push_back(l);
    }
    if (mine && night)
        for (float e : {-0.7f, 0.7f}) {
            if (u.bike && e < 0)
                continue;
            redline::LocalLight l;
            l.position = s.at + s.turn * vec3(u.bike ? 0.0f : e * m.half.x, u.bike ? 0.9f : 0.75f, m.half.z + 0.1f);
            l.direction = s.turn * glm::normalize(vec3(0, -0.07f, 1));
            l.radius = 60;
            l.color = vec3(1, 0.95f, 0.85f) * 70.0f;
            l.cosOuter = 0.85f;
            l.cosInner = 0.96f;
            l.halo = 0.2f;
            m_renderer.localLights.push_back(l);
        }
}

void Arena::draw(float dt)
{
    m_env = redline::Environment::preset(redline::Environment::TimeOfDay(m_clock));
    m_env.time = float(m_time);
    m_env.cloudCover = 0.30f;
    m_env.fogDensity *= 0.45f;
    m_env.cloudDrift = vec2(float(m_time) * 4.0f, float(m_time) * 1.5f);
    const bool night = m_env.nightLights > 0.3f;
    m_renderer.localLights.clear();
    if (night) {
        m_env.ambientIntensity *= 1.6f;
        m_env.exposure *= 1.25f;
        m_env.lampHaloStrength = 0.12f;
        for (const vec3& p : m_lamps) {
            redline::LocalLight l;
            l.position = p;
            l.radius = 110;
            l.color = vec3(1.0f, 0.93f, 0.8f) * 2600.0f;
            l.cosOuter = 0.05f;
            l.cosInner = 0.6f;
            l.halo = 0.04f;
            m_renderer.localLights.push_back(l);
        }
    }
    if (!m_shows.empty()) {
        m_shows.front().second->load(m_options.script ? 1000 : 3);
        m_detail.waitForLoads = m_options.script;
    }
    m_detail.beginFrame(m_time);
    m_meshes.clear();
    if (!(m_hide & 1))
        for (int k = m_from; k < std::min(m_to, int(m_static.size())); ++k)
            m_meshes.push_back(m_static[size_t(k)].get());
    m_instances.clear();
    auto add = [&](int thing, const vec3& at, const glm::mat3& turn, float scale) {
        const Thing& t = m_things[size_t(thing)];
        const float d = glm::distance(at, m_eye);
        if ((m_hide & 8) && t.reach > 9)
            return;
        if (t.reach * scale * 900 < d) // (a cone from across the arena is less than a pixel or two)
            return;
        redline::MeshInstance i;
        i.mesh = t.mesh.get();
        i.rotation = turn * scale;
        i.position = at;
        m_instances.push_back(i);
    };
    for (const Standing& s : m_standing)
        if (!(m_hide & 2))
        add(s.thing, s.at, glm::mat3_cast(s.turn), s.scale);
    for (const Prop& p : m_props)
        add(p.thing, p.at, glm::mat3_cast(p.turn), 1);
    for (const Mover& m : m_movers)
        if (!(m_hide & 4))
        add(m.thing, m.nowAt, glm::mat3_cast(m.now), 1);
    m_renderer.groundOccluders.clear();
    for (const auto& u : m_units) {
        if (!(m_hide & 32))
            drawUnit(*u, night);
        const Motion s = motion(*u);
        if (glm::distance(s.at, m_eye) < 90 && s.at.y < 0.3f && m_renderer.groundOccluders.size() < 24)
            m_renderer.groundOccluders.push_back({{s.at.x, 0, s.at.z}, yawOf(s.turn), {model(*u).half.x, model(*u).half.z}, 0.8f});
    }
    hud();
    redline::profile::Scope timed("renderer");
    m_renderer.render(m_meshes, m_instances, m_camera, m_env, m_window.framebufferSize());
    m_fleet.update(dt);
}

// --- On the screen -------------------------------------------------------------------

bool Arena::button(vec2 at, vec2 size, const std::string& text, Rgba color, float letters, bool left)
{
    const vec2 p = m_window.cursorPosition() - at;
    const bool over = !m_options.script && p.x >= 0 && p.y >= 0 && p.x < size.x && p.y < size.y;
    m_hud.rect(at, size, color.withAlpha(over ? 1.0f : color.a * 0.85f));
    if (over)
        m_hud.frame(at, size, 2 * m_ui, kWhite);
    m_hud.setFont(0);
    const float t = size.y * letters;
    const bool dark = color.r + color.g + color.b > 1.4f && color.a > 0.5f;
    m_hud.text(text, {left ? at.x + size.y * 0.35f : at.x + size.x * 0.5f, at.y + size.y * 0.5f + m_hud.capHeight(t) * 0.5f}, t, dark ? kInk : kWhite, left ? TextAlign::Left : TextAlign::Center);
    if (over && (m_click || m_rightClick)) {
        play("ui/move", 0.4f);
        return true;
    }
    return false;
}

void Arena::hud()
{
    auto& d = m_hud;
    d.begin(m_renderer.overlay);
    const float u = m_ui = std::max(0.6f, m_size.y / 900.0f), W = m_size.x, H = m_size.y;
    if (m_me && !(m_free && m_hints < 0) && m_panel == Panel::None) {
        const Motion s = motion(*m_me);
        const Model& m = model(*m_me);
        // Speed, and what you are in.
        d.rect({W - 300 * u, H - 128 * u}, {276 * u, 104 * u}, kDark);
        d.setFont(m_bold);
        d.text(std::to_string(int(std::abs(s.ahead) * 3.6f + 0.5f)), {W - 104 * u, H - 52 * u}, 60 * u, m_boost > 0.2f ? kFire : kWhite, TextAlign::Right);
        d.setFont(0);
        d.text("km/h", {W - 94 * u, H - 54 * u}, 24 * u, kSoft);
        d.text(std::to_string(int(std::abs(s.ahead) * 2.23694f + 0.5f)) + " mph", {W - 94 * u, H - 80 * u}, 19 * u, kSoft);
        d.text(m.name.size() > 30 ? m.name.substr(0, 29) + "." : m.name, {W - 40 * u, H - 34 * u}, 19 * u, kSoft, TextAlign::Right);
        float y = H - 150 * u;
        for (const Unit* t = m_me->pulls; t; t = t->pulls, y -= 26 * u)
            d.shadowedText("+ " + model(*t).name, {W - 28 * u, y}, 20 * u, kGold, TextAlign::Right);
        // A trailer within reach.
        if (!m_me->bike && !m_me->pulls && !m_free)
            if (const Unit* t = nearestTrailer(5, true))
                d.shadowedText("X  hitch " + model(*t).name, {W * 0.5f, H * 0.78f}, 27 * u, kGold, TextAlign::Center);
        // The lap.
        if (m_lap >= 0) {
            const auto b = m_best.find(m.slug);
            d.rect({W * 0.5f - 130 * u, 20 * u}, {260 * u, 74 * u}, kDark);
            d.setFont(m_bold);
            d.text(clockOf(m_lapTime), {W * 0.5f, 62 * u}, 36 * u, kWhite, TextAlign::Center);
            d.setFont(0);
            d.text(b == m_best.end() ? "no best lap yet" : "best " + clockOf(b->second), {W * 0.5f, 85 * u}, 18 * u, kSoft, TextAlign::Center);
            d.rect({W * 0.5f - 130 * u, 94 * u}, {260 * u * float(m_lap) / float(std::max<size_t>(1, m_course.size())), 4 * u}, kGold);
        }
        // What the levers do, in a machine.
        if (!m_free && (m.data.levers || !m.tools.empty())) {
            static const char* const keys[6] = {"I K", "J L", "T G", "U O", "Y H", "P ,"};
            std::vector<std::pair<std::string, std::string>> rows;
            for (size_t k = 0; k < 6; ++k)
                if (!m.data.leverNames[k].empty())
                    rows.push_back({keys[k], m.data.leverNames[k]});
            for (const auto& n : m.data.workNames)
                if (n == "hoist")
                    rows.push_back({"F", "bed up, bed down"});
            if (!m.tools.empty())
                rows.push_back({"B", m_me->grip ? "let go" : "grab the nearest thing"});
            const float h = float(rows.size()) * 27 * u + 20 * u;
            d.rect({24 * u, H * 0.5f - h * 0.5f}, {300 * u, h}, kDark);
            for (size_t k = 0; k < rows.size(); ++k) {
                const float row = H * 0.5f - h * 0.5f + (float(k) * 27 + 30) * u;
                d.text(rows[k].first, {40 * u, row}, 21 * u, kGold);
                d.text(rows[k].second, {92 * u, row}, 21 * u, kWhite);
            }
        }
    }
    if (!m_shows.empty() && m_panel == Panel::None) { // the demonstration: what it is showing, and how far it has got
        const Show& s = *m_shows.front().second;
        const float wide = 460 * u, x = W * 0.5f - wide * 0.5f, y = H - 128 * u;
        d.rect({x, y}, {wide, 70 * u}, kDark);
        d.setFont(m_bold);
        d.text(s.ready() && !s.lines().empty() ? s.lines()[size_t(s.line())].text : "One moment", {W * 0.5f, y + 34 * u}, 27 * u, kWhite, TextAlign::Center);
        d.setFont(0);
        d.text((m_shows.front().first != m_me ? model(*m_shows.front().first).name + "   " : std::string()) + "Enter stops it", {W * 0.5f, y + 57 * u}, 17 * u, kSoft, TextAlign::Center);
        d.rect({x, y + 70 * u}, {wide * std::clamp(s.time() / std::max(s.length(), 0.1f), 0.0f, 1.0f), 4 * u}, kGold);
    }
    const std::string strip = m_free ? "WASD fly   Q E down, up   Enter show its moves   Shift fast   wheel: speed   Space stop time   C back to driving"
                                     : "Shift boost   C free cam   Enter show its moves   Tab vehicles   M places   X hitch   R upright   F1 all keys";
    if (m_hints > 0 && m_panel == Panel::None) {
        d.setFont(0);
        d.shadowedText(strip, {W * 0.5f, H - 30 * u}, 21 * u, kWhite.withAlpha(std::min(1.0f, m_hints)), TextAlign::Center);
    }
    float y = 128 * u;
    for (const Note& n : m_notes) {
        d.setFont(0);
        d.shadowedText(n.text, {W * 0.5f, y}, 27 * u, n.color.withAlpha(std::clamp(4.0f - n.age, 0.0f, 1.0f)), TextAlign::Center);
        y += 34 * u;
    }
    if (m_panel == Panel::Pick)
        pickPanel();
    else if (m_panel == Panel::Map)
        mapPanel();
    else if (m_panel != Panel::None)
        menuPanel();
}

void Arena::pickPanel()
{
    auto& d = m_hud;
    const float u = m_ui, W = m_size.x, H = m_size.y;
    d.rect({0, 0}, m_size, Rgba::black(0.45f));
    const vec2 at{40 * u, 40 * u}, size{W - 80 * u, H - 80 * u};
    d.rect(at, size, kSheet);
    d.setFont(m_bold);
    d.text("PICK A VEHICLE", at + vec2(28, 50) * u, 36 * u, kWhite);
    d.setFont(0);
    d.text("Click: drive it here.   Right click: bring it alongside and keep the one you have.   Trailers go on your hitch if they fit.   Tab closes", {at.x + size.x - 28 * u, at.y + 46 * u}, 19 * u, kSoft, TextAlign::Right);
    const auto& all = m_fleet.models();
    std::vector<int> count(groups().size(), 0);
    for (const Model& m : all)
        ++count[size_t(m.group)];
    float y = at.y + 74 * u;
    const float row = (size.y - 92 * u) / float(groups().size());
    for (size_t g = 0; g < groups().size(); ++g) {
        if (!count[g])
            continue;
        const vec3 c = groups()[g].color;
        if (button({at.x + 24 * u, y}, {270 * u, row - 3 * u}, std::string(groups()[g].name) + "  " + std::to_string(count[g]), int(g) == m_group ? Rgba{0.95f, 0.95f, 0.95f, 1} : Rgba{c.x * 0.6f, c.y * 0.6f, c.z * 0.6f, 1}, 0.68f, true)) {
            m_click = m_rightClick = false;
            m_group = int(g);
            m_scroll = 0;
        }
        y += row;
    }
    std::vector<int> show;
    for (size_t i = 0; i < all.size(); ++i)
        if (all[i].group == m_group)
            show.push_back(int(i));
    std::sort(show.begin(), show.end(), [&](int a, int b) { return all[size_t(a)].name < all[size_t(b)].name; });
    const float x0 = at.x + 314 * u, wide = size.x - 338 * u, tall = 46 * u;
    const int cols = std::max(1, int(wide / (380 * u))), rows = int((size.y - 92 * u) / tall), last = std::max(0, (int(show.size()) + cols - 1) / cols - rows);
    m_scroll = std::min(m_scroll, last);
    for (int k = m_scroll * cols; k < int(show.size()) && k < (m_scroll + rows) * cols; ++k) {
        const Model& m = all[size_t(show[size_t(k)])];
        const vec2 p{x0 + float(k % cols) * wide / float(cols), at.y + 74 * u + float(k / cols - m_scroll) * tall};
        vec3 hitch;
        std::string name = m.name.size() > 36 ? m.name.substr(0, 35) + "." : m.name;
        const bool fits = m.trailer && m_me && Fleet::towPoint(model(*m_me), m, hitch);
        if (button(p, {wide / float(cols) - 6 * u, tall - 6 * u}, name, m_me && m_me->model == show[size_t(k)] ? kGold : fits ? Rgba{0.36f, 0.75f, 0.45f, 1} : Rgba{0.20f, 0.23f, 0.28f, 1}, 0.52f, true)) {
            const bool beside = m_rightClick;
            m_click = m_rightClick = false;
            choose(show[size_t(k)], beside);
            return setPanel(Panel::None);
        }
    }
    if (last > 0)
        d.text("Mouse wheel: more", {at.x + size.x - 28 * u, at.y + size.y - 12 * u}, 18 * u, kSoft, TextAlign::Right);
}

void Arena::mapPanel()
{
    auto& d = m_hud;
    const float u = m_ui;
    d.rect({0, 0}, m_size, {0.07f, 0.08f, 0.10f, 0.94f});
    const float k = std::min((m_size.x - 120 * u) / 780.0f, (m_size.y - 190 * u) / 540.0f);
    const vec2 mid{m_size.x * 0.5f, m_size.y * 0.5f + 30 * u};
    auto to = [&](const vec3& p) { return mid - vec2(p.x, p.z) * k; }; // (north up, as the first straight runs along the bottom)
    struct Area { float x0, z0, x1, z1; Rgba c; };
    for (const Area& a : {Area{58, -192, 274, 2, {0.50f, 0.16f, 0.14f, 1}}, Area{58, 28, 274, 192, {0.13f, 0.27f, 0.52f, 1}}, Area{-276, 28, -60, 192, {0.56f, 0.33f, 0.08f, 1}}, Area{-276, -192, -60, 0, {0.14f, 0.40f, 0.20f, 1}},
                          Area{-46, 22, 46, 192, {0.36f, 0.27f, 0.17f, 1}}, Area{-46, -98, 46, 6, {0.36f, 0.27f, 0.17f, 1}}, Area{-48, -196, 48, -112, {0.25f, 0.27f, 0.30f, 1}}}) {
        const vec2 p = to({a.x1, 0, a.z1}), q = to({a.x0, 0, a.z0});
        d.rect(p, q - p, a.c);
    }
    for (size_t i = 0; i < m_course.size(); ++i)
        d.line(to(m_course[i]), to(m_course[(i + 1) % m_course.size()]), 13 * k, Rgba{0.62f, 0.64f, 0.68f, 1});
    d.setFont(m_bold);
    d.text("TESTING ARENA", {40 * u, 56 * u}, 40 * u, kWhite);
    d.setFont(0);
    d.text("Click a place to go there, trailer and all.   M closes this", {m_size.x - 40 * u, 52 * u}, 21 * u, kSoft, TextAlign::Right);
    for (const Place& p : m_places) {
        d.setFont(0);
        const float w = d.textWidth(p.name, 17 * u) + 20 * u;
        if (button(to(p.at) - vec2(w * 0.5f, 13 * u), {w, 26 * u}, p.name, Rgba{0.95f, 0.95f, 0.95f, 1}, 0.63f) && m_me) {
            m_click = m_rightClick = false;
            put(*m_me, p.at + vec3(0, 0.08f, 0), p.yaw);
            m_yaw = p.yaw;
            m_orbit = 0;
            m_free = false;
            m_lap = -1;
            if (p.name == "The loop")
                note("Go in at 100 to 120 km/h, straight on, foot down", kGold);
            return setPanel(Panel::None);
        }
    }
    if (m_me) {
        const Motion s = motion(*m_me);
        const vec3 f3 = s.turn * vec3(0, 0, 1);
        const vec2 q = to(s.at), f = glm::normalize(vec2(-f3.x, -f3.z) + 1e-4f), n{-f.y, f.x};
        d.triangle(q + f * 17.0f * u, q - f * 9.0f * u + n * 10.0f * u, q - f * 9.0f * u - n * 10.0f * u, kGold);
    }
}

void Arena::menuPanel()
{
    auto& d = m_hud;
    const float u = m_ui;
    const bool help = m_panel == Panel::Help;
    const vec2 size{(help ? 980.0f : 460.0f) * u, (help ? 660.0f : 534.0f) * u}, at = (m_size - size) * 0.5f;
    d.rect({0, 0}, m_size, Rgba::black(0.35f));
    d.rect(at, size, kSheet);
    d.setFont(m_bold);
    d.text(help ? "KEYS" : "PAUSED", at + vec2(32, 60) * u, 42 * u, kWhite);
    d.setFont(0);
    if (help) {
        const char* rows[][2] = {{"W A S D", "Drive. In the air: tip and roll"}, {"Shift", "Boost"}, {"Space", "Handbrake"}, {"C", "Free camera (Space there stops time)"}, {"Enter", "Shows everything it can do"}, {"Tab", "Pick any vehicle"},
                                 {"1 2", "The one before, the next one"}, {"E", "Hop into the nearest other vehicle"}, {"X", "Hitch a trailer, let it go"}, {"R", "Back on its wheels"}, {"M", "Places"},
                                 {"Z", "View from above"}, {"N", "Time of day"}, {"V", "Horn"},
                                 {"I K", "Arm or boom up, down"}, {"J L", "Swing left, right"}, {"T G", "Reach"}, {"U O", "Bucket, blade or forks tilt"}, {"Y H   P ,", "A second arm"}, {"F", "Dump bed, mixer, other gear"}, {"B", "Grab with the arm, let go"},
                                 {"Pad", "RT LT drive, B boost, X hitch, Y vehicles"}, {"", "RS free cam, RB grab, down gear"}, {"", "hold LB: sticks are levers, Y shows all"}};
        for (int i = 0; i < 24; ++i) {
            const vec2 p = at + vec2(i < 14 ? 32 : 510, 108 + 34 * (i < 14 ? i : i - 14)) * u;
            d.text(rows[i][0], p, 21 * u, kGold);
            d.text(rows[i][1], p + vec2(112, 0) * u, 21 * u, kWhite);
        }
        if (button(at + vec2(32, 588) * u, vec2(916, 48) * u, "Drive", kGold))
            setPanel(Panel::None);
        return;
    }
    float y = 96;
    auto item = [&](const std::string& t, Rgba c) {
        const bool hit = button(at + vec2(32, y) * u, vec2(396, 52) * u, t, c);
        y += 61;
        return hit;
    };
    if (item("Resume", kGold))
        return setPanel(Panel::None);
    if (item("Keys", kPale))
        return setPanel(Panel::Help);
    if (item(std::string("Time of day: ") + redline::Environment::timeOfDayName(redline::Environment::TimeOfDay(m_clock)), kPale)) {
        m_clock = (m_clock + 1) % int(redline::Environment::TimeOfDay::Count);
        m_renderer.resetExposure = true;
    }
    if (item("Put everything back", kPale)) {
        tidyUp();
        return setPanel(Panel::None);
    }
    if (item("Clear the other vehicles", kPale)) {
        for (size_t k = m_units.size(); k-- > m_trailerSpots.size();)
            if (k < m_units.size() && m_units[k].get() != m_me && !m_units[k]->pulledBy)
                remove(m_units[k].get());
        return setPanel(Panel::None);
    }
    if (item("Main menu", kPale))
        m_toMenu = true;
    if (item("Quit", kPale))
        m_quit = true;
}

} // namespace bay
