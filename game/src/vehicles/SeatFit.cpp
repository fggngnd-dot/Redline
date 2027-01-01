#include <cstdlib>
#include "vehicles/SeatFit.h"

#include <algorithm>
#include <cmath>
#include <future>
#include <memory>
#include <mutex>
#include <unordered_map>

#include <redline/Mesh.h>

#include "CarModels.h"
#include "OneOffCars.h"

namespace sandbox {

bool seatFitsWait = false;

float SeatFit::backAt(float dy) const { return backZ - dy * std::tan(glm::radians(backDegrees)); }

float SeatFit::liningAt(float dz) const
{
    const float u = std::clamp((dz + 0.3f) / 0.1f, 0.0f, 6.0f);
    const int i = std::min(int(u), 5);
    const float a = lining[size_t(i)], b = lining[size_t(i + 1)];
    if (a <= 0.0f || b <= 0.0f)
        return a <= 0.0f ? b : a; // (an edge of an open top: the side that has a roof)
    return a + (b - a) * (u - float(i));
}

float SeatFit::seatTopAt(float dz) const
{
    const float u = std::clamp(dz / 0.1f, 0.0f, 3.0f);
    const int i = std::min(int(u), 2);
    return seatTop[size_t(i)] + (seatTop[size_t(i + 1)] - seatTop[size_t(i)]) * (u - float(i));
}

namespace {

struct Tri { glm::vec3 a, e1, e2; };

// Möller-Trumbore: the nearest hit along `d` within `far`, or -1.
float cast(const std::vector<Tri>& tris, const glm::vec3& o, const glm::vec3& d, float far)
{
    float best = -1.0f;
    for (const Tri& t : tris) {
        const glm::vec3 h = glm::cross(d, t.e2);
        const float a = glm::dot(t.e1, h);
        if (std::abs(a) < 1e-12f)
            continue;
        const float f = 1.0f / a;
        const glm::vec3 s = o - t.a;
        const float u = f * glm::dot(s, h);
        if (u < 0.0f || u > 1.0f)
            continue;
        const glm::vec3 q = glm::cross(s, t.e1);
        const float v = f * glm::dot(d, q);
        if (v < 0.0f || u + v > 1.0f)
            continue;
        const float dist = f * glm::dot(t.e2, q);
        if (dist > 1e-4f && dist < far && (best < 0.0f || dist < best))
            best = dist;
    }
    return best;
}

float standInDegrees(const CarModelData& m)
{
    if (m.seatBackDegrees > 0.0f)
        return m.seatBackDegrees;
    if (m.tractor || m.heavy || m.driverSeat.y > 1.1f)
        return 8.0f; // a truck's or a bus's seat: upright, high over the pedals
    return m.driverSeat.y > 0.0f && m.driverSeat.y < 0.5f ? 20.0f : 15.0f; // a low car's laid back further
}

} // namespace

SeatFit measureSeat(const std::vector<const redline::MeshData*>& meshes, const glm::vec3& hips, float givenDegrees)
{
    SeatFit fit;
    // Only what lies around the seat: its back, the cushion, the floor, the roof over it.
    std::vector<Tri> tris;
    for (const redline::MeshData* m : meshes)
        for (size_t i = 0; i + 2 < m->indices.size(); i += 3) {
            const glm::vec3 a = m->vertices[m->indices[i]].position + m->origin, b = m->vertices[m->indices[i + 1]].position + m->origin,
                            c = m->vertices[m->indices[i + 2]].position + m->origin;
            const glm::vec3 mid = (a + b + c) / 3.0f - hips;
            if (std::abs(mid.x) < 0.42f && mid.z > -0.9f && mid.z < 0.6f && mid.y > -0.45f && mid.y < 2.1f)
                tris.push_back({a, b - a, c - a});
        }
    if (tris.empty())
        return fit;
    if (const float t = cast(tris, hips + glm::vec3(0.0f, 0.3f, 0.0f), {0, -1, 0}, 0.6f); t > 0.0f)
        fit.cushion = t - 0.3f;
    // The cushion never stands this far over the hip point; anything higher on the way down (the steering wheel's lower
    // rim 23-27 cm over the hips in the Seraph, C86 and S1, a dash edge) clears the thighs and isn't seat. The ray goes on
    // from under it. (REDLINE_OLD_SEAT_TOP=1: the first thing hit, as before.)
    static const bool oldTop = std::getenv("REDLINE_OLD_SEAT_TOP") != nullptr;
    const auto seatDown = [&](const glm::vec3& o, float kHighest) {
        float from = 0.0f;
        for (int tries = 0; tries < 6; ++tries) {
            const float t = cast(tris, o - glm::vec3(0.0f, from, 0.0f), {0, -1, 0}, 0.6f - from);
            if (t < 0.0f)
                return -1.0f;
            if (oldTop || 0.3f - (from + t) <= kHighest)
                return from + t;
            from += t + 0.005f;
        }
        return -1.0f;
    };
    for (int k = 0; k < 4; ++k) {
        // (no higher than 18 cm over the hips, nor 8 cm over the last 10 cm back: a cushion rises gently)
        const float t = seatDown(hips + glm::vec3(0.0f, 0.3f, 0.1f * float(k)), k > 0 ? std::min(0.18f, fit.seatTop[size_t(k - 1)] + 0.08f) : 0.18f);
        fit.seatTop[size_t(k)] = t > 0.0f ? 0.3f - t : (k > 0 ? fit.seatTop[size_t(k - 1)] : -0.08f);
    }
    // The back's face at five heights, from in front of the hips straight back; a line through them (one stray hit,
    // a gap between the back and the headrest or a buckle, is dropped).
    std::vector<glm::vec2> hits; // (height over the hips, z from the hips)
    for (float dy : {0.10f, 0.18f, 0.26f, 0.34f, 0.42f})
        if (const float t = cast(tris, hips + glm::vec3(0.0f, dy, 0.12f), {0, 0, -1}, 0.8f); t > 0.0f)
            hits.push_back({dy, 0.12f - t});
    auto line = [](const std::vector<glm::vec2>& p, float& a, float& b) {
        float sx = 0, sy = 0, sxx = 0, sxy = 0;
        for (const glm::vec2& q : p)
            sx += q.x, sy += q.y, sxx += q.x * q.x, sxy += q.x * q.y;
        const float n = float(p.size()), den = n * sxx - sx * sx;
        b = std::abs(den) > 1e-9f ? (n * sxy - sx * sy) / den : 0.0f;
        a = (sy - b * sx) / n;
    };
    bool back = false;
    if (hits.size() >= 3) {
        float a = 0.0f, b = 0.0f;
        line(hits, a, b);
        size_t worst = 0;
        float off = 0.0f;
        for (size_t i = 0; i < hits.size(); ++i)
            if (std::abs(hits[i].y - (a + b * hits[i].x)) > off)
                off = std::abs(hits[i].y - (a + b * hits[i].x)), worst = i;
        if (off > 0.03f && hits.size() >= 4) {
            hits.erase(hits.begin() + std::ptrdiff_t(worst));
            line(hits, a, b);
        }
        const float degrees = glm::degrees(std::atan(-b));
        if (degrees > -5.0f && degrees < 50.0f && a < 0.05f && a > -0.45f) {
            fit.backDegrees = std::max(degrees, 0.0f);
            fit.backZ = a;
            back = true;
        }
    }
    if (givenDegrees > 0.0f) // its maker's own number for the lean wins (the face's place still comes from the rays)
        fit.backDegrees = givenDegrees;
    // The lining: straight down from over the roof, the roof's skin and then its underside a few centimetres under it
    // (from below, a ray would stop at the underside of a headrest). Nothing, or a second surface well under the first
    // (a headrest's top, then its bottom): an open top there.
    for (int k = 0; k < 7; ++k) {
        const float dz = -0.3f + 0.1f * float(k);
        const float from = 2.1f; // (over a bus's or a van's roof too: from inside one the ray found a parcel shelf)
        const glm::vec3 o = hips + glm::vec3(0.0f, from, dz);
        const float t1 = cast(tris, o, {0, -1, 0}, from);
        float lining = 0.0f;
        if (t1 > 0.0f) {
            const float t2 = cast(tris, o - glm::vec3(0.0f, t1 + 0.004f, 0.0f), {0, -1, 0}, 0.14f);
            if (t2 > 0.0f)
                lining = from - (t1 + 0.004f + t2);
            else if (from - t1 > 0.4f && from - t1 < 1.3f)
                lining = from - t1; // (a single sheet: the glass of a sunroof, a canvas top)
        }
        fit.lining[size_t(k)] = lining > 0.4f ? lining : 0.0f; // (lower than any roof: a hood frame or a visor over him)
    }
    fit.measured = back;
    return fit;
}

glm::vec3 pedalPad(const redline::MeshData& pedal)
{
    float low = 1e9f;
    for (const redline::Vertex& v : pedal.vertices)
        low = std::min(low, v.position.y + pedal.origin.y);
    glm::vec3 sum(0.0f);
    float n = 0.0f;
    for (const redline::Vertex& v : pedal.vertices)
        if (v.position.y + pedal.origin.y < low + 0.06f)
            sum += v.position + pedal.origin, n += 1.0f;
    return n > 0.0f ? sum / n : glm::vec3(0.0f);
}

namespace {

struct ModelFits {
    std::vector<SeatFit> seats;
    std::future<std::vector<SeatFit>> reading;
};

std::mutex g_lock;
std::unordered_map<const CarModelData*, std::unique_ptr<ModelFits>> g_fits;

std::vector<SeatFit> standIns(const CarModelData& m)
{
    std::vector<SeatFit> out(std::max<size_t>(m.seats.size(), 1));
    for (SeatFit& f : out)
        f.backDegrees = standInDegrees(m);
    return out;
}

std::vector<SeatFit> measureAll(const std::vector<const redline::MeshData*>& meshes, const CarModelData& m,
                                const redline::MeshData* throttle = nullptr, const redline::MeshData* brake = nullptr)
{
    std::vector<SeatFit> out = standIns(m);
    for (size_t s = 0; s < m.seats.size(); ++s) {
        const SeatFit f = measureSeat(meshes, m.seats[s], m.seatBackDegrees);
        if (f.measured)
            out[s] = f;
    }
    if (throttle && brake && !throttle->vertices.empty() && !brake->vertices.empty()) {
        out[0].pedals = true;
        out[0].throttle = pedalPad(*throttle);
        out[0].brake = pedalPad(*brake);
    }
    return out;
}

std::vector<SeatFit> readAndMeasure(std::string path, const CarModelData* m)
{
    const auto pack = readOneOffPack(path);
    std::vector<const redline::MeshData*> meshes;
    const redline::MeshData *throttle = nullptr, *brake = nullptr;
    for (const auto& [name, mesh] : pack) {
        if (name.rfind("glass", 0) != 0 && name.rfind("wheel", 0) != 0 && name.rfind("brake_", 0) != 0) // (the roof's glass counts below)
            meshes.push_back(&mesh);
        if (name == "pedal_throttle")
            throttle = &mesh;
        else if (name == "pedal_brake")
            brake = &mesh;
    }
    for (const auto& [name, mesh] : pack)
        if (name.rfind("glass", 0) == 0)
            meshes.push_back(&mesh); // a glass roof is still a roof
    return measureAll(meshes, *m, throttle, brake);
}

} // namespace

const SeatFit& seatFitOf(const CarModelData& m, int seat)
{
    std::lock_guard<std::mutex> hold(g_lock);
    auto& slot = g_fits[&m];
    if (!slot) {
        slot = std::make_unique<ModelFits>();
        slot->seats = standIns(m);
        if (m.oneOff && !m.nearPack.empty()) {
            if (seatFitsWait)
                slot->seats = readAndMeasure(m.nearPack, &m);
            else
                slot->reading = std::async(std::launch::async, readAndMeasure, m.nearPack, &m);
        } else if (m.modelled && !m.body.vertices.empty()) {
            slot->seats = measureAll({&m.body}, m);
        }
    }
    if (slot->reading.valid() && slot->reading.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        slot->seats = slot->reading.get();
    return slot->seats[size_t(std::clamp(seat, 0, int(slot->seats.size()) - 1))];
}

} // namespace sandbox
