#include "timetravel/TimeCarParts.h"

#include "MeshPack.h"

#include <redline/Log.h>
#include <redline/MeshBuilder.h>
#include <redline/Textures.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <iterator>

namespace sandbox::timetravel {

namespace {

// Every number in a JSON file under its path: "hover.front.pivot.0" -> 0.66.
class JsonNumbers {
public:
    explicit JsonNumbers(std::string text) : m_text(std::move(text)) { m_ok = value(""); }
    bool ok() const { return m_ok; }
    float get(const std::string& path, float fallback = 0.0f) const
    {
        const auto it = m_numbers.find(path);
        return it == m_numbers.end() ? fallback : it->second;
    }
    glm::vec3 vec(const std::string& path) const { return {get(path + ".0"), get(path + ".1"), get(path + ".2")}; }
    bool has(const std::string& path) const { return m_numbers.count(path) != 0; }

private:
    void space()
    {
        while (m_at < m_text.size() && std::isspace(static_cast<unsigned char>(m_text[m_at])))
            ++m_at;
    }
    bool take(char c)
    {
        space();
        if (m_at >= m_text.size() || m_text[m_at] != c)
            return false;
        ++m_at;
        return true;
    }
    bool string(std::string& out)
    {
        if (!take('"'))
            return false;
        while (m_at < m_text.size() && m_text[m_at] != '"') {
            if (m_text[m_at] == '\\')
                ++m_at;
            if (m_at < m_text.size())
                out += m_text[m_at++];
        }
        return m_at++ < m_text.size();
    }
    bool value(const std::string& path)
    {
        if (++m_depth > 32)
            return false;
        const bool good = inner(path);
        --m_depth;
        return good;
    }
    bool inner(const std::string& path)
    {
        space();
        if (m_at >= m_text.size())
            return false;
        const std::string under = path.empty() ? "" : path + ".";
        const char c = m_text[m_at];
        if (c == '{') {
            ++m_at;
            if (take('}'))
                return true;
            do {
                std::string name;
                if (!string(name) || !take(':') || !value(under + name))
                    return false;
            } while (take(','));
            return take('}');
        }
        if (c == '[') {
            ++m_at;
            if (take(']'))
                return true;
            int i = 0;
            do {
                if (!value(under + std::to_string(i++)))
                    return false;
            } while (take(','));
            return take(']');
        }
        if (c == '"') {
            std::string unused;
            return string(unused);
        }
        for (const char* word : {"true", "false", "null"})
            if (m_text.compare(m_at, std::char_traits<char>::length(word), word) == 0) {
                m_at += std::char_traits<char>::length(word);
                return true;
            }
        char* end = nullptr;
        const float number = std::strtof(m_text.c_str() + m_at, &end);
        if (end == m_text.c_str() + m_at)
            return false;
        m_at = size_t(end - m_text.c_str());
        m_numbers[path] = number;
        return true;
    }
    std::string m_text;
    size_t m_at = 0;
    int m_depth = 0;
    bool m_ok = false;
    std::map<std::string, float> m_numbers;
};

redline::MeshData mirrored(const redline::MeshData& from)
{
    redline::MeshData m = from;
    m.bounds = {};
    for (redline::Vertex& v : m.vertices) {
        v.position.x = -v.position.x;
        v.normal.x = -v.normal.x;
        m.bounds.include(v.position);
    }
    for (size_t i = 0; i + 2 < m.indices.size(); i += 3)
        std::swap(m.indices[i + 1], m.indices[i + 2]);
    return m;
}

// One digit of a seven-segment display, 1 tall, in the XY plane facing +Z.
redline::MeshData digitMesh(int digit, const glm::vec3& color)
{
    static const int shapes[] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
    redline::MeshBuilder mb;
    constexpr float w = 0.54f, t = 0.1f, slant = 0.08f;
    auto p = [&](float x, float y) { return glm::vec3(x + slant * y, y, 0.0f); };
    auto bar = [&](float x0, float y0, float x1, float y1) {
        mb.quad(p(x0, y0), p(x1, y0), p(x1, y1), p(x0, y1), color, redline::Material::Emissive);
    };
    const int on = shapes[digit];
    constexpr float g = 0.02f, h = 0.5f;
    if (on & 1) bar(t * 0.5f + g, 1.0f - t, w - t * 0.5f - g, 1.0f);
    if (on & 2) bar(w - t, h + g, w, 1.0f - t * 0.5f);
    if (on & 4) bar(w - t, t * 0.5f, w, h - g);
    if (on & 8) bar(t * 0.5f + g, 0.0f, w - t * 0.5f - g, t);
    if (on & 16) bar(0.0f, t * 0.5f, t, h - g);
    if (on & 32) bar(0.0f, h + g, t, 1.0f - t * 0.5f);
    if (on & 64) bar(t + g, h - t * 0.5f, w - t - g, h + t * 0.5f);
    for (const redline::Vertex& v : mb.data().vertices)
        mb.data().bounds.include(v.position);
    return mb.data();
}

redline::MeshData colonMesh(const glm::vec3& color)
{
    redline::MeshBuilder mb;
    for (float y : {0.3f, 0.7f})
        mb.quad({0.0f, y - 0.05f, 0}, {0.1f, y - 0.05f, 0}, {0.1f, y + 0.05f, 0}, {0.0f, y + 0.05f, 0}, color, redline::Material::Emissive);
    for (const redline::Vertex& v : mb.data().vertices)
        mb.data().bounds.include(v.position);
    return mb.data();
}

} // namespace

bool readTimeCarSpec(const std::string& path, TimeCarSpec& s)
{
    std::ifstream f(path, std::ios::binary);
    if (!f)
        return false;
    const JsonNumbers j(std::string(std::istreambuf_iterator<char>(f), {}));
    if (!j.ok() || !j.has("length") || !j.has("hover.front.degrees")) {
        redline::log::warn("The time car's measurements are not readable: " + path);
        return false;
    }
    auto hinge = [&](const std::string& at, const char* degrees) {
        return TimeCarSpec::Hinge{j.vec(at + ".pivot"), glm::normalize(j.vec(at + ".axis") + glm::vec3(0, 0, 1e-9f)), j.get(at + "." + degrees)};
    };
    s.length = j.get("length");
    s.width = j.get("width");
    s.height = j.get("height");
    s.clearance = j.get("clearance");
    s.frontAxleZ = j.get("frontAxleZ");
    s.rearAxleZ = j.get("rearAxleZ");
    s.frontTrack = j.get("frontTrack");
    s.rearTrack = j.get("rearTrack");
    s.frontRadius = j.get("frontWheelRadius");
    s.rearRadius = j.get("rearWheelRadius");
    s.frontTyre = j.get("frontTyreWidth");
    s.rearTyre = j.get("rearTyreWidth");
    s.doorLeft = hinge("hinges.door_left", "openDegrees");
    s.doorRight = hinge("hinges.door_right", "openDegrees");
    s.hatch = hinge("hinges.fuel_hatch", "openDegrees");
    s.steering = hinge("hinges.steering", "openDegrees");
    s.foldFront = hinge("hover.front", "degrees");
    s.foldRear = hinge("hover.rear", "degrees");
    s.slideFront = j.get("hover.front.slideOut");
    s.slideRear = j.get("hover.rear.slideOut");
    s.plate = hinge("hover.plate", "degrees");
    s.boosterStowed = j.vec("hover.booster.stowed");
    s.nozzle = j.vec("hover.booster.nozzle");
    s.driverHips = j.vec("driverHips");
    s.passengerHips = j.vec("passengerHips");
    s.driverEye = j.vec("driverEye");
    s.fuelPort = j.vec("fuelPort");
    for (int i = 0; i < 3; ++i) {
        const std::string at = "displays." + std::to_string(i);
        s.displays[size_t(i)] = {j.vec(at + ".centre"), j.vec(at + ".right"), j.vec(at + ".up"), j.get(at + ".width"), j.get(at + ".height")};
    }
    s.stacks.clear();
    for (int i = 0; j.has("trashStacks." + std::to_string(i) + ".0"); ++i)
        s.stacks.push_back(j.vec("trashStacks." + std::to_string(i)));
    return s.length > 1.0f && s.frontRadius > 0.1f && s.rearRadius > 0.1f;
}

const TimeCarSpec& timeCarSpec()
{
    static const TimeCarSpec spec = [] {
        TimeCarSpec s;
        if (!readTimeCarSpec(redline::assetPath("cars/aeon/aeon.json"), s))
            s = {};
        return s;
    }();
    return spec;
}

PartPose hinged(const TimeCarSpec::Hinge& h, float open)
{
    PartPose p;
    p.rotation = glm::mat3_cast(glm::angleAxis(glm::radians(h.degrees) * open, h.axis));
    p.offset = h.pivot - p.rotation * h.pivot;
    return p;
}

PartPose foldedHub(const TimeCarSpec& spec, bool front, const FoldPose& pose)
{
    PartPose p = hinged(front ? spec.foldFront : spec.foldRear, pose.swing);
    p.offset.x += (front ? spec.slideFront : spec.slideRear) * pose.slide;
    return p;
}

bool TimeCarParts::load()
{
    m_spec = timeCarSpec();
    if (m_spec.length <= 0.0f)
        return false;
    static const char* const paired[] = {"wheel_front", "wheel_rear", "caliper", "caliper_rear", "hover_arm_front",
                                         "hover_arm_rear", "hover_slide_front", "hover_slide_rear"};
    size_t triangles = 0;
    for (auto& [name, data] : meshpack::readMeshPack(redline::assetPath("cars/aeon/aeon.carpack"), "RLCARPK2")) {
        if (name == "body" || name == "glass" || name == "mid" || name == "far")
            continue;
        triangles += data.indices.size() / 3;
        Part part;
        if (std::any_of(std::begin(paired), std::end(paired), [&](const char* n) { return name == n; }))
            part.right = std::make_unique<redline::Mesh>(mirrored(data));
        part.left = std::make_unique<redline::Mesh>(data);
        m_parts[name] = std::move(part);
    }
    if (m_parts.size() < 14) {
        redline::log::warn("The time car's pack has only " + std::to_string(m_parts.size()) + " moving parts: drawing the stand-in");
        m_parts.clear();
        return false;
    }
    const glm::vec3 colors[3] = {{1.0f, 0.55f, 0.12f}, {0.3f, 0.95f, 0.85f}, {0.8f, 0.85f, 1.0f}};
    for (size_t r = 0; r < 3; ++r) {
        for (int d = 0; d < 10; ++d)
            m_digits[r][size_t(d)] = std::make_unique<redline::Mesh>(digitMesh(d, colors[r]));
        m_colons[r] = std::make_unique<redline::Mesh>(colonMesh(colors[r]));
    }
    redline::log::info("Time car: " + std::to_string(m_parts.size()) + " moving parts, " + std::to_string(triangles / 1000) + "k triangles");
    m_ready = true;
    return true;
}

void TimeCarParts::draw(const Look& look, std::vector<redline::MeshInstance>& out) const
{
    if (!m_ready || !look.circuits)
        return;
    const glm::mat3 car = glm::mat3_cast(look.rotation);
    const FoldPose pose = foldPose(look.fold);
    const bool close = look.distance < 60.0f, inside = look.distance <= (look.car->crash ? 32.0f : 14.0f); // while its near body is drawn
    auto put = [&](const char* name, const PartPose& p, bool right = false, bool glass = false) {
        const auto it = m_parts.find(name);
        if (it == m_parts.end())
            return;
        redline::MeshInstance m;
        m.mesh = (right && it->second.right ? it->second.right : it->second.left).get();
        m.rotation = car * p.rotation;
        m.position = look.position + car * p.offset;
        // Its lamps are the body's: the switches in params.w. Glass has its own flag and no paint.
        m.params = glass ? glm::vec4(0.0f, 0.0f, 0.0f, 32.0f) : look.paint;
        out.push_back(m);
    };

    // The wheels: where the suspension has them while they're down, over onto the arms as they fold.
    for (size_t i = 0; i < 4; ++i) {
        const bool front = i < 2, right = i % 2 != 0;
        const redline::physics::WheelState& ws = look.wheels[i];
        const float radius = front ? m_spec.frontRadius : m_spec.rearRadius;
        const glm::vec3 rest{0.5f * (front ? m_spec.frontTrack : m_spec.rearTrack), radius, front ? m_spec.frontAxleZ : m_spec.rearAxleZ};
        const PartPose hub = foldedHub(m_spec, front, pose);
        const glm::mat3 flip = glm::mat3(glm::vec3(-1, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, 0, 1));
        // A pose for the right side is the left's seen in a mirror (the mesh is mirrored too).
        auto side = [&](PartPose p) {
            if (right) {
                p.rotation = flip * p.rotation * flip;
                p.offset.x = -p.offset.x;
            }
            return p;
        };
        // Suspension: how far the wheel is off its place in the model (the physics has one size of wheel, the car two).
        const glm::vec3 local = glm::transpose(car) * (ws.position - look.position);
        const float down = (1.0f - pose.swing);
        const float bump = (local.y - look.car->vehicle->settings().wheelRadius) * down;
        const glm::mat3 steer = glm::mat3_cast(glm::angleAxis((right ? -1.0f : 1.0f) * ws.steerAngle * down, glm::vec3(0, 1, 0)));
        const glm::mat3 spin = glm::mat3_cast(glm::angleAxis(ws.spinAngle, glm::vec3(1, 0, 0)));
        PartPose wheel;
        wheel.rotation = hub.rotation * steer * spin;
        wheel.offset = hub.rotation * rest + hub.offset + glm::vec3(0, bump, 0);
        if (!ws.detached)
            put(front ? "wheel_front" : "wheel_rear", side(wheel), right);
        if (close) {
            wheel.rotation = hub.rotation * steer;
            put(front ? "caliper" : "caliper_rear", side(wheel), right);
            put(front ? "hover_arm_front" : "hover_arm_rear", side(hub), right);
            PartPose slide;
            slide.offset.x = (front ? m_spec.slideFront : m_spec.slideRear) * pose.slide;
            put(front ? "hover_slide_front" : "hover_slide_rear", side(slide), right);
        }
    }
    if (!close)
        return;
    put("plate_panel", hinged(m_spec.plate, pose.plate));
    PartPose booster;
    booster.offset = m_spec.boosterStowed * (1.0f - pose.booster);
    if (pose.plate > 0.0f)
        put("booster", booster);
    if (!inside)
        return; // past this the mid and far bodies have their doors, glass and lid built in
    for (int d = 0; d < 2; ++d) {
        const PartPose door = hinged(d == 0 ? m_spec.doorLeft : m_spec.doorRight, look.doors[size_t(d)]);
        put(d == 0 ? "door_left" : "door_right", door);
        put(d == 0 ? "door_glass_left" : "door_glass_right", door, false, true);
    }
    put("fuel_hatch", hinged(m_spec.hatch, look.hatch));
    put(fuelFor(look.circuits->present.year) == Fuel::Core ? "reactor_core" : "reactor_trash", {});
    // The wheel in his hands turns further than the road wheels.
    {
        TimeCarSpec::Hinge turn = m_spec.steering;
        const float lock = glm::radians(std::max(look.car->vehicle->settings().maxSteerDegrees, 1.0f));
        put("steering", hinged(turn, std::clamp(-look.wheels[0].steerAngle / lock, -1.0f, 1.0f)));
    }
    if (look.distance > 9.0f)
        return;
    // The dates on the dash.
    const TimeCircuits& c = *look.circuits;
    const Date* rows[3] = {c.hasDestination ? &c.destination : nullptr, &c.present, c.hasDeparted ? &c.departed : nullptr};
    for (size_t r = 0; r < 3; ++r) {
        const TimeCarSpec::Display& d = m_spec.displays[r];
        if (!rows[r] || d.width <= 0.0f)
            continue;
        char text[40];
        std::snprintf(text, sizeof text, "%02d%02d%04d%02d%02d", rows[r]->month, rows[r]->day, rows[r]->year, rows[r]->hour, rows[r]->minute);
        const glm::vec3 right = glm::normalize(d.right), up = glm::normalize(d.up), out3 = glm::cross(right, up);
        const float cell = d.width * 0.94f / 14.2f, tall = std::min(d.height * 0.72f, cell * 1.45f);
        const glm::mat3 face(right * tall, up * tall, out3 * tall);
        float x = -d.width * 0.47f;
        auto glyph = [&](const redline::Mesh* mesh) {
            redline::MeshInstance m;
            m.mesh = mesh;
            m.rotation = car * face;
            m.position = look.position + car * (d.centre + right * x - up * (tall * 0.5f) + out3 * 0.0015f);
            out.push_back(m);
        };
        for (int i = 0; i < 12; ++i) {
            if (i == 2 || i == 4 || i == 8)
                x += cell * 0.5f;
            if (i == 10) {
                glyph(m_colons[r].get());
                x += cell * 0.45f;
            }
            glyph(m_digits[r][size_t(text[i] - '0')].get());
            x += cell;
        }
    }
}

} // namespace sandbox::timetravel
