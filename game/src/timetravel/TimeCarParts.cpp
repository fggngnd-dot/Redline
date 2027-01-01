#include "timetravel/TimeCarParts.h"

#include "MeshPack.h"
#include "OneOffCars.h"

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

// The dash panel. A car without the windows of each field gets them laid out over its three plain displays.
void readPanel(const JsonNumbers& j, TimeCarSpec& s)
{
    TimePanelSpec& p = s.panel;
    auto field = [&](const std::string& at, TimePanelSpec::Field& f) {
        if (!j.has(at + ".width"))
            return false;
        f = {j.vec(at + ".centre"), j.get(at + ".width"), j.get(at + ".height")};
        return true;
    };
    for (size_t i = 0; i < 3; ++i) {
        const TimeCarSpec::Display& d = s.displays[i];
        TimePanelSpec::Row& row = p.rows[i];
        row = TimePanelSpec::laidOut(d.centre, d.right, d.up, d.width, d.height);
        const std::string at = "displays." + std::to_string(i) + ".fields.";
        field(at + "month", row.month);
        field(at + "day", row.day);
        field(at + "year", row.year);
        field(at + "hour", row.hour);
        field(at + "min", row.minute);
        field(at + "am", row.am);
        field(at + "pm", row.pm);
        field(at + "colon_top", row.colon[0]);
        field(at + "colon_bottom", row.colon[1]);
    }
    p.keys.clear();
    for (const char* name : {"key_0", "key_1", "key_2", "key_3", "key_4", "key_5", "key_6", "key_7", "key_8", "key_9", "key_clear", "key_enter", "key_ampm", "key_up",
                             "key_down"}) {
        const std::string at = std::string("panel.keys.") + name;
        if (!j.has(at + ".width"))
            continue;
        p.keys.push_back({name, j.vec(at + ".centre"), glm::normalize(j.vec(at + ".right")), glm::normalize(j.vec(at + ".up")), glm::normalize(j.vec(at + ".normal")),
                          j.get(at + ".width"), j.get(at + ".height"), j.get(at + ".travel")});
    }
    if (j.has("displays.3.rows"))
        p.log = {j.vec("displays.3.centre"), glm::normalize(j.vec("displays.3.right")), glm::normalize(j.vec("displays.3.up")), j.get("displays.3.width"),
                 j.get("displays.3.height"), int(j.get("displays.3.rows"))};
    const char* const lamps[3] = {"panel.lamps.ready", "panel.lamps.fuel", "panel.lamps.error"};
    for (size_t i = 0; i < 3; ++i)
        field(lamps[i], p.lamps[i]);
    if (field("panel.lamps.lever_off", p.leverLamps[0]) && field("panel.lamps.lever_on", p.leverLamps[1])) {
        p.leverRight = glm::normalize(j.vec("panel.lamps.lever_off.right"));
        p.leverUp = glm::normalize(j.vec("panel.lamps.lever_off.up"));
    }
    if (j.has("panel.view.eye.0")) {
        p.eye = j.vec("panel.view.eye");
        p.target = j.vec("panel.view.target");
        if (j.has("panel.view.fov"))
            p.fov = j.get("panel.view.fov");
    } else { // over the wheel from the driver's seat, square to the middle row
        const TimeCarSpec::Display& d = s.displays[1];
        const glm::vec3 out = glm::normalize(glm::cross(glm::normalize(d.right), glm::normalize(d.up)));
        p.target = d.centre - glm::normalize(d.up) * 0.03f;
        p.eye = p.target + out * 0.34f + glm::normalize(d.up) * 0.05f;
    }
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
    if (j.has("hinges.hood.openDegrees"))
        s.hood = hinge("hinges.hood", "openDegrees");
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
    readPanel(j, s);
    if (j.has("hinges.lever_jump.openDegrees"))
        s.lever = hinge("hinges.lever_jump", "openDegrees");
    s.stacks.clear();
    for (int i = 0; j.has("trashStacks." + std::to_string(i) + ".0"); ++i)
        s.stacks.push_back(j.vec("trashStacks." + std::to_string(i)));
    return s.length > 1.0f && s.frontRadius > 0.1f && s.rearRadius > 0.1f;
}

const TimeCarSpec& timeCarSpec()
{
    static const TimeCarSpec spec = [] {
        TimeCarSpec s;
        if (!readTimeCarSpec(vehicleAssetPath("aeon/aeon.json"), s))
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
    for (auto& [name, data] : meshpack::readMeshPack(vehicleAssetPath("aeon/aeon.carpack"), "RLCARPK2")) {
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
    panel.lay(m_spec.panel);
    panel.load();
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
        // Suspension: how far the wheel is off its place in the model (each axle's own size of wheel).
        const glm::vec3 local = glm::transpose(car) * (ws.position - look.position);
        const float down = (1.0f - pose.swing);
        const redline::physics::VehicleSettings& vs = look.car->vehicle->settings();
        const float physicsRadius = !front && vs.rearWheelRadius > 0.0f ? vs.rearWheelRadius : vs.wheelRadius;
        const float bump = (local.y - physicsRadius) * down;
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
    put("hood", hinged(m_spec.hood, look.hood));
    put(fuelFor(look.circuits->present.year) == Fuel::Core ? "reactor_core" : "reactor_trash", {});
    // The wheel in his hands turns further than the road wheels.
    {
        TimeCarSpec::Hinge turn = m_spec.steering;
        const float lock = glm::radians(std::max(look.car->vehicle->settings().maxSteerDegrees, 1.0f));
        put("steering", hinged(turn, std::clamp(-look.wheels[0].steerAngle / lock, -1.0f, 1.0f)));
    }
    if (look.distance > 9.0f)
        return;
    // The panel: the keys under his finger, the handle that primes it, and all that is lit.
    for (const TimePanelSpec::Key& k : m_spec.panel.keys) {
        PartPose p;
        p.offset = -k.normal * (k.travel * panel.pressed(k.name));
        put(k.name.c_str(), p);
    }
    put("lever_jump", hinged(m_spec.lever, look.lever));
    panel.draw(*look.circuits, car, look.position, look.distance < 3.0f, out);
}

bool TimeCarParts::leverAt(const glm::vec3& from, const glm::vec3& along) const
{
    const auto it = m_parts.find("lever_jump");
    if (it == m_parts.end() || !it->second.left)
        return false;
    const redline::Bounds& b = it->second.left->bounds();
    const glm::vec3 to = (b.min + b.max) * 0.5f - from;
    const float t = glm::dot(to, along);
    return t > 0.0f && glm::length(to - along * t) < 0.5f * glm::length(b.max - b.min);
}

} // namespace sandbox::timetravel
