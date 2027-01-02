#include "Odometer.h"

#include "../gear/GearProps.h"

#include <algorithm>
#include <cmath>

namespace sandbox::vehicles {

namespace {

// The kit's own measures (tools/blender/make_dash_kit.py), metres in its frame.
constexpr float kMM = 0.001f;
constexpr float kDrumW = 3.6f * kMM, kDrumGap = 0.45f * kMM;
constexpr int kDrums = 6;
constexpr float kDrumFront = 5.0f * kMM - 0.1f * kMM + 1.3f * kMM; // the bezel's face, in front of the window's middle
constexpr float kCell = 2.35f * kMM, kDisplayH = 3.6f * kMM;
constexpr int kFigures = 6;
constexpr float kDisplayFront = 0.6f * kMM;
constexpr float kSlant = 0.12217305f; // 7 degrees
constexpr float kKitDial = 0.045f;    // the dial radius the kit is made for
// In the handed-over packs a speedometer's face is ~0.9 mm in front of its needle's pivot and the needle sweeps
// 3.5-9.5 mm in front of it (tests/OdometerChecks.cpp measures each pack here). The kit's front goes between the
// two: the drums' bezel 2.2 mm proud of the face, so the drums show in front of it, a display's glass 1 mm proud.
constexpr float kDrumsAhead = 3.1f * kMM, kDisplayAhead = 1.9f * kMM;
// Drums are chunkier than a display's figures (about 4 mm figures against 3): each kind's size on the dial, and
// the drums' depth pressed to half so they fit in that gap (from the front they look the same).
constexpr float kDrumsSize = 1.45f, kDisplaySize = 1.2f, kDrumsDepth = 0.5f;
constexpr float kDrumGlow = 0.22f; // the lit white's colour as Material::Emissive (x4 by day, x12 at night)
constexpr float kDrumShow = 1.2f * kMM + 0.25f * kMM; // bezel face to the back of a figure's curve, in the kit

} // namespace

float odometerFrontAhead(OdometerKind kind)
{
    return kind == OdometerKind::Drums ? kDrumsAhead : kDisplayAhead;
}

float odometerReadoutAhead(OdometerKind kind, float scale)
{
    return kind == OdometerKind::Drums ? kDrumsAhead - kDrumShow * scale * kDrumsSize * kDrumsDepth : kDisplayAhead;
}

float odometerWidthScale(OdometerKind kind, float scale)
{
    return scale * (kind == OdometerKind::Drums ? kDrumsSize : kDisplaySize);
}

OdometerKind odometerKindFor(int modelYear)
{
    return modelYear > 0 && modelYear < 2004 ? OdometerKind::Drums : OdometerKind::Display;
}

OdometerPlace odometerPlace(const CarModelData& model)
{
    OdometerPlace p;
    const PiecePart* speed = nullptr;
    const PiecePart* tach = nullptr;
    for (const PiecePart& q : model.parts)
        if (q.driver == PieceDriver::Needle)
            (q.which == 1 ? tach : speed) = &q;
    if (!speed)
        return p;
    // The dial faces the driver, who sits behind it (toward -z, the car's tail).
    glm::vec3 out = glm::length(speed->axis) > 1e-4f ? glm::normalize(speed->axis) : glm::vec3(0, 0, -1);
    if (out.z > 0.0f)
        out = -out;
    glm::vec3 up = glm::vec3(0, 1, 0) - out * out.y;
    up = glm::length(up) > 1e-3f ? glm::normalize(up) : glm::vec3(0, 1, 0);
    const glm::vec3 right = glm::normalize(glm::cross(up, out));
    // Dial size: side-by-side dials' pivots are about two and a half radii apart (the packs' needles reach ~0.4 of the gap).
    float radius = kKitDial;
    if (tach && glm::length(tach->pivot - speed->pivot) > 0.03f)
        radius = std::clamp(0.40f * glm::length(tach->pivot - speed->pivot), 0.028f, 0.075f);
    p.found = true;
    p.right = right;
    p.up = up;
    p.out = out;
    p.scale = radius / kKitDial;
    // Under the pivot, as most dials carry it, and just behind the needle (which sweeps over it).
    p.centre = speed->pivot - up * (0.56f * radius);
    return p;
}

OdometerFigures odometerFigures(double miles, OdometerKind kind)
{
    OdometerFigures f;
    miles = std::max(miles, 0.0);
    if (kind == OdometerKind::Drums) {
        // 0000.0 .. 99999.9, then round again (a drum odometer's rollover).
        const double tenths = std::fmod(miles * 10.0, 1000000.0);
        const auto whole = static_cast<long long>(std::floor(tenths));
        const float turning = float(tenths - std::floor(tenths)); // the tenths drum rolls on all the time
        long long v = whole;
        for (int i = kDrums - 1; i >= 0; --i) {
            f.figure[size_t(i)] = int(v % 10);
            v /= 10;
        }
        // A drum rolls on with the one below it only while that one goes from 9 to 0 (the carry's pinion).
        float carry = turning;
        for (int i = kDrums - 1; i >= 0; --i) {
            f.roll[size_t(i)] = carry;
            if (f.figure[size_t(i)] != 9)
                carry = 0.0f;
        }
    } else {
        long long v = std::min(static_cast<long long>(std::floor(miles)), 999999ll);
        for (int i = kFigures - 1; i >= 0; --i) {
            f.figure[size_t(i)] = int(v % 10);
            v /= 10;
        }
    }
    return f;
}

uint8_t sevenSegments(int figure)
{
    //                                   0     1     2     3     4     5     6     7     8     9
    static constexpr uint8_t kLit[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
    return kLit[std::clamp(figure, 0, 9)];
}

bool OdometerView::build(const std::string& path)
{
    std::unordered_map<std::string, redline::MeshData> kit;
    if (!gear::GearProps::loadKit(path, kit))
        return false;
    for (auto& [name, md] : kit) {
        // The display's lit parts (the segments, "ODO" and "mi") light with the ignition, as a dash display does
        // (Material::Lamp kind 4), not all the time.
        for (redline::Vertex& v : md.vertices)
            if (v.material == float(redline::Material::Emissive)) {
                v.material = float(redline::Material::Lamp);
                v.uv = glm::vec2(4.0f, 0.0f);
            }
        // A drum's white (the whole miles' figures, the tenths drum itself) sits deep in its slot under the dial's
        // hood, where the kit's baked shade and the cabin's light leave it grey: the cluster's lamps light it, as
        // they light the dial, so it glows softly (Material::Emissive, a little by day, more at night).
        if (name == "odo_drum" || name == "odo_drum_tenths")
            for (redline::Vertex& v : md.vertices)
                if (v.color.r + v.color.g + v.color.b > 0.6f) {
                    v.material = float(redline::Material::Emissive);
                    v.color = glm::vec3(0.95f, 0.94f, 0.9f) * kDrumGlow;
                }
        m_meshes[name] = std::make_unique<redline::Mesh>(md);
    }
    m_loaded = mesh("odo_drum") && mesh("odo_seg_h") && mesh("odo_lcd_panel");
    return m_loaded;
}

const redline::Mesh* OdometerView::mesh(const char* node) const
{
    const auto it = m_meshes.find(node);
    return it == m_meshes.end() ? nullptr : it->second.get();
}

void OdometerView::draw(int model, const CarModelData& data, int modelYear, double miles, const glm::vec3& pos, const glm::mat3& rot,
                        const glm::vec4& params, std::vector<redline::MeshInstance>& out)
{
    if (!m_loaded)
        return;
    auto found = m_places.find(model);
    if (found == m_places.end())
        found = m_places.emplace(model, odometerPlace(data)).first;
    const OdometerPlace& p = found->second;
    if (!p.found)
        return;
    const OdometerKind kind = odometerKindFor(modelYear);
    const float front = kind == OdometerKind::Drums ? kDrumFront : kDisplayFront;
    // The kit's frame on the dial: its front odometerFrontAhead in front of the needle's pivot.
    const float size = odometerWidthScale(kind, p.scale);
    const float depth = size * (kind == OdometerKind::Drums ? kDrumsDepth : 1.0f);
    const glm::mat3 basis(p.right * size, p.up * size, p.out * depth);
    const glm::vec3 origin = p.centre + p.out * (odometerFrontAhead(kind) - front * depth);
    auto put = [&](const char* node, const glm::vec3& at, const glm::mat3& turn = glm::mat3(1.0f)) {
        if (const redline::Mesh* m = mesh(node)) {
            redline::MeshInstance mi;
            mi.mesh = m;
            mi.rotation = rot * basis * turn;
            mi.position = pos + rot * (origin + basis * at);
            mi.params = params;
            out.push_back(mi);
        }
    };
    const OdometerFigures f = odometerFigures(miles, kind);
    if (kind == OdometerKind::Drums) {
        for (const char* n : {"odo_drums_bezel", "odo_drums_lip", "odo_drums_back"})
            put(n, glm::vec3(0.0f));
        const float pitch = kDrumW + kDrumGap;
        for (int i = 0; i < kDrums; ++i) {
            // Turned by k x 36 degrees a drum shows k (about the kit's +X).
            const float a = glm::radians(36.0f * (float(f.figure[size_t(i)]) + f.roll[size_t(i)]));
            const float c = std::cos(a), s = std::sin(a);
            const glm::mat3 turn(glm::vec3(1, 0, 0), glm::vec3(0, c, s), glm::vec3(0, -s, c));
            put(i == kDrums - 1 ? "odo_drum_tenths" : "odo_drum", glm::vec3(-float(kDrums - 1) * pitch * 0.5f + float(i) * pitch, 0, 0), turn);
        }
        return;
    }
    put("odo_lcd_panel", glm::vec3(0.0f));
    put("odo_lcd_label", glm::vec3(0.0f));
    // Each bar where make_dash_kit.py's lineup puts it: a, g, d across; f, b, e, c up the sides.
    struct Bar { bool across; float sx, sy; };
    static constexpr Bar kBars[7] = {{true, 0, 1}, {false, 1, 0.5f}, {false, 1, -0.5f}, {true, 0, -1}, {false, -1, -0.5f}, {false, -1, 0.5f}, {true, 0, 0}};
    const float x0 = -float(kFigures - 1) * kCell * 0.5f + 0.4f * kMM;
    bool leading = true; // (no lit zeros before the first figure: "  1234", as displays show it)
    for (int i = 0; i < kFigures; ++i) {
        const int fig = f.figure[size_t(i)];
        leading = leading && fig == 0 && i < kFigures - 1;
        const uint8_t lit = leading ? 0 : sevenSegments(fig);
        for (int b = 0; b < 7; ++b) {
            const Bar& bar = kBars[b];
            const glm::vec3 at(x0 + float(i) * kCell + bar.sx * kCell * 0.33f + bar.sy * kDisplayH * 0.45f * std::tan(kSlant), bar.sy * kDisplayH * 0.45f, 0.0f);
            const bool on = (lit >> b) & 1;
            put(bar.across ? (on ? "odo_seg_h" : "odo_ghost_h") : (on ? "odo_seg_v" : "odo_ghost_v"), at);
        }
    }
}

} // namespace sandbox::vehicles
