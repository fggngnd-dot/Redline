#include "furniture/FurnitureRoom.h"

#include "Surfaces.h"

#include <redline/Log.h>
#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>

namespace sandbox::furniture {

using redline::Material;

FurnitureRoom::FurnitureRoom(FurnitureStream& stream, redline::Renderer& renderer, const std::string& what, int copies,
                             const glm::vec3& origin, bool variants)
    : m_origin(origin)
{
    std::vector<std::pair<int, int>> wanted; // piece, variant
    if (const int one = stream.find(what); one >= 0) {
        for (int v = -1; v < (variants ? int(stream.pieces()[size_t(one)].variants.size()) : 0); ++v)
            wanted.push_back({one, v});
    } else {
        for (size_t i = 0; i < stream.pieces().size(); ++i)
            if (what == "all" || stream.pieces()[i].group == what)
                wanted.push_back({int(i), -1});
    }
    if (wanted.empty() && what != "empty")
        redline::log::warn("Furniture room: nothing called '" + what + "' in the catalogue (" +
                           std::to_string(stream.pieces().size()) + " pieces)");

    // Rows about as wide as the whole is deep, the tall pieces at the back so nothing hides.
    struct Item {
        int piece, variant;
        redline::Bounds box;
    };
    std::vector<Item> items;
    float area = 0.0f;
    std::vector<redline::MeshInstance> unused;
    for (const auto& [piece, variant] : wanted) {
        // One at a time: a long catalogue needn't fit on the card all at once to be measured.
        stream.draw({piece, variant}, origin, unused);
        stream.update(renderer, true);
        redline::Bounds b;
        if (!stream.bounds(piece, variant, b))
            continue; // the log says why
        const Piece& p = stream.pieces()[size_t(piece)];
        const glm::vec3 size = b.max - b.min;
        char line[320];
        std::snprintf(line, sizeof line,
                      "Furniture %s/%s%s%s: %.2f x %.2f x %.2f m, %d detail levels, %zu / %zu / %zu triangles, %zu moving parts, %zu boxes, %zu seats",
                      p.group.c_str(), p.id.c_str(), variant >= 0 ? " " : "", variant >= 0 ? p.variants[size_t(variant)].name.c_str() : "",
                      double(size.x), double(size.y), double(size.z), stream.lods(piece, variant), stream.triangles(piece, variant, 0),
                      stream.triangles(piece, variant, 1), stream.triangles(piece, variant, 2), p.moving.size(), p.boxes.size(),
                      p.seats.size());
        redline::log::info(line);
        if (std::abs(b.min.y) > 0.02f || std::abs(b.min.x + b.max.x) > 0.1f || std::abs(b.min.z + b.max.z) > 0.1f)
            redline::log::warn("Furniture " + p.id + ": its origin isn't at the middle of its footprint on the floor");
        for (int c = 0; c < std::max(copies, 1); ++c)
            items.push_back({piece, variant, b});
        area += float(std::max(copies, 1)) * (size.x + 0.6f) * (size.z + 0.8f);
    }
    std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.box.max.y > b.box.max.y; });
    const float rowWidth = std::max(std::sqrt(area) * 1.4f, 0.5f);
    std::vector<std::vector<Item>> rows;
    float x = 1e9f;
    for (const Item& i : items) {
        const float w = i.box.max.x - i.box.min.x + 0.6f;
        if (x + w > rowWidth && (rows.empty() || !rows.back().empty())) {
            rows.emplace_back();
            x = 0.0f;
        }
        rows.back().push_back(i);
        x += w;
    }
    float z = 0.0f, tallest = 0.8f;
    for (const auto& row : rows) {
        float width = -0.6f, depth = 0.0f;
        for (const Item& i : row) {
            width += i.box.max.x - i.box.min.x + 0.6f;
            depth = std::max(depth, i.box.max.z - i.box.min.z);
        }
        float at = -width * 0.5f;
        for (const Item& i : row) {
            Placed p;
            p.piece = i.piece;
            p.variant = i.variant;
            const glm::vec3 local{at - i.box.min.x, 0.0f, z + (depth - i.box.max.z)}; // fronts in line
            p.position = origin + local;
            m_placed.push_back(p);
            m_filled.include(local + i.box.min);
            m_filled.include(local + i.box.max);
            tallest = std::max(tallest, i.box.max.y);
            at += i.box.max.x - i.box.min.x + 0.6f;
        }
        z += depth + 0.8f;
    }
    if (m_placed.empty()) {
        m_filled.include({-2.0f, 0.0f, 0.0f});
        m_filled.include({2.0f, 1.0f, 3.0f});
    }

    // The room: a wooden floor, plaster walls, a ceiling with light panels.
    const float reach = std::max({m_filled.max.x - m_filled.min.x, m_filled.max.z - m_filled.min.z, 2.5f});
    m_inside.include({m_filled.min.x - 1.0f - reach * 2.2f, 0.0f, m_filled.min.z - 0.5f});
    m_inside.include({m_filled.max.x + 1.0f + reach * 2.2f, std::max(tallest + 0.6f, 2.8f), m_filled.max.z + 1.5f + reach * 3.0f});
    const glm::vec3 a = m_inside.min, b = m_inside.max;
    redline::MeshBuilder mb;
    const glm::vec3 wall{0.62f, 0.61f, 0.59f};
    mb.texture = surfaces().wood;
    mb.box({a.x, a.y - 0.1f, a.z}, {b.x, a.y, b.z}, {0.55f, 0.62f, 0.66f}, Material::Interior, false); // browner than the scan's orange
    mb.texture = -1; // smooth paint: nothing on the walls to mistake for the piece
    mb.box({a.x - 0.1f, a.y, a.z - 0.1f}, {b.x + 0.1f, b.y, a.z}, wall, Material::Interior, false);
    mb.box({a.x - 0.1f, a.y, b.z}, {b.x + 0.1f, b.y, b.z + 0.1f}, wall, Material::Interior, false);
    mb.box({a.x - 0.1f, a.y, a.z}, {a.x, b.y, b.z}, wall, Material::Interior, false);
    mb.box({b.x, a.y, a.z}, {b.x + 0.1f, b.y, b.z}, wall, Material::Interior, false);
    mb.box({a.x, b.y, a.z}, {b.x, b.y + 0.1f, b.z}, {0.9f, 0.9f, 0.88f}, Material::Interior, false);
    mb.texture = -1;
    // Skirting along the back wall, to give the eye a scale (10 cm).
    mb.box({a.x, 0.0f, a.z}, {b.x, 0.1f, a.z + 0.015f}, {0.9f, 0.89f, 0.86f}, Material::Interior, false);
    for (float px = a.x + 1.5f; px < b.x - 1.0f; px += 3.0f)
        for (float pz = a.z + 1.5f; pz < b.z - 1.0f; pz += 3.0f)
            mb.box({px, b.y - 0.02f, pz}, {px + 0.6f, b.y - 0.001f, pz + 0.6f}, {1.0f, 0.95f, 0.86f}, Material::Emissive, false);
    m_room = std::make_unique<redline::Mesh>(mb.data());

    const StreamStats s = stream.stats();
    char line[240];
    std::snprintf(line, sizeof line,
                  "Furniture room '%s': %zu standing; %d models on the card (%.1f MB), %d of %d texture layers, %d sets shared%s",
                  what.c_str(), m_placed.size(), s.pieces, double(s.meshBytes) / (1024.0 * 1024.0), s.layersUsed, s.layers,
                  s.layersShared, s.waiting ? "; SHORT OF LAYERS" : "");
    redline::log::info(line);
}

void FurnitureRoom::draw(FurnitureStream& stream, float open, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out, bool furnished)
{
    out.push_back({m_room.get(), glm::mat3(1.0f), m_origin});
    if (!furnished)
        return;
    m_open.assign(32, std::clamp(open, 0.0f, 1.0f));
    for (Placed& p : m_placed) {
        p.open = &m_open;
        stream.draw(p, viewPos, out);
    }
}

void FurnitureRoom::turn(float yaw)
{
    for (Placed& p : m_placed)
        p.yaw = yaw;
}

void FurnitureRoom::light(const FurnitureStream& stream, redline::Renderer& renderer) const
{
    redline::Bounds room;
    room.include(m_origin + m_inside.min - 0.05f);
    room.include(m_origin + m_inside.max + 0.05f);
    renderer.indoorVolumes.insert(renderer.indoorVolumes.begin(), {room, glm::vec3(1.0f, 0.97f, 0.92f)});
    for (const Placed& p : m_placed) {
        addContactShade(stream.pieces()[size_t(p.piece)], p, renderer.groundOccluders);
        if (p.open)
            addLamps(stream.pieces()[size_t(p.piece)], p, renderer.localLights);
    }
}

void FurnitureRoom::frame(float angle, float height, float zoom, glm::vec3& position, float& yaw, float& pitch,
                          float fovY) const
{
    const glm::vec3 middle = (m_filled.min + m_filled.max) * 0.5f;
    const float radius = glm::length(m_filled.max - m_filled.min) * 0.5f;
    const float a = glm::radians(angle);
    const float distance = std::max(radius * 0.95f / std::tan(glm::radians(fovY * 0.5f)) * zoom, 0.25f);
    glm::vec3 eye = middle + glm::vec3(std::sin(a), 0.0f, std::cos(a)) * distance;
    eye.y = height;
    eye = glm::clamp(eye, m_inside.min + 0.15f, m_inside.max - 0.15f);
    const glm::vec3 to = middle - eye;
    position = m_origin + eye;
    yaw = glm::degrees(std::atan2(to.x, -to.z)); // 0 looks along -Z, 90 along +X
    pitch = glm::degrees(std::atan2(to.y, std::sqrt(to.x * to.x + to.z * to.z)));
}

bool FurnitureBench::shown(long frame, float gpuMs, size_t triangles)
{
    const bool on = (frame / kFrames) % 2 != 0;
    if (frame % kFrames >= 12) { // the GPU's clock reads a few frames late
        m_ms[on].push_back(gpuMs);
        m_triangles[on] = triangles;
    }
    return on;
}

void FurnitureBench::report(const FurnitureRoom& room, const FurnitureStream& stream) const
{
    auto at = [](std::vector<float> v, float q) {
        if (v.empty())
            return 0.0f;
        const auto n = std::ptrdiff_t(float(v.size() - 1) * q);
        std::nth_element(v.begin(), v.begin() + n, v.end());
        return v[size_t(n)];
    };
    const StreamStats s = stream.stats();
    char line[300];
    std::snprintf(line, sizeof line,
                  "Furniture bench: %zu standing (%zu / %zu / %zu by detail level): GPU median %.2f ms with, %.2f ms without = %.2f ms; "
                  "best tenth %.2f / %.2f; %zuk triangles more; %.1f MB of models, %d layers",
                  room.count(), s.drawn[0], s.drawn[1], s.drawn[2], double(at(m_ms[1], 0.5f)), double(at(m_ms[0], 0.5f)),
                  double(at(m_ms[1], 0.5f) - at(m_ms[0], 0.5f)), double(at(m_ms[1], 0.1f)), double(at(m_ms[0], 0.1f)),
                  (m_triangles[1] - std::min(m_triangles[0], m_triangles[1])) / 1000, double(s.meshBytes) / (1024.0 * 1024.0), s.layersUsed);
    redline::log::info(line);
}

FurnitureShoot::FurnitureShoot(const FurnitureStream& stream, const std::string& what, std::string folder)
    : m_folder(std::move(folder))
{
    static constexpr View kViews[] = {
        {"front", 28.0f, 1.35f, 1.0f, 0.0f, false}, {"side", -52.0f, 1.0f, 0.85f, 0.0f, false},
        {"back", -28.0f, 1.3f, 1.0f, 0.0f, false, 180.0f},  {"close", 20.0f, 1.05f, 0.45f, 0.0f, false},
        {"ajar", 28.0f, 1.35f, 1.0f, 0.45f, false}, {"open", 28.0f, 1.35f, 1.0f, 1.0f, false},
        {"variants", 15.0f, 1.6f, 1.0f, 0.0f, true},
    };
    for (size_t i = 0; i < stream.pieces().size(); ++i) {
        const Piece& p = stream.pieces()[i];
        if (what != "all" && p.group != what && p.id != what)
            continue;
        for (const View& v : kViews)
            if ((v.open <= 0.0f || p.opens()) && (!v.variants || !p.variants.empty()))
                m_shots.push_back({int(i), v});
    }
}

bool FurnitureShoot::step(long frame, float gpuMs, FurnitureStream& stream, redline::Renderer& renderer, const glm::vec3& origin,
                          std::unique_ptr<FurnitureRoom>& room, glm::vec3& position, float& yaw, float& pitch, float& fovY, float& open,
                          std::string& picture)
{
    const size_t at = size_t(frame / kFrames);
    const long into = frame % kFrames;
    if (at >= m_shots.size())
        return false;
    const Shot& s = m_shots[at];
    const Piece& p = stream.pieces()[size_t(s.piece)];
    if (into == 0 && (s.piece != m_piece || s.view.variants != m_variants)) {
        if (room)
            m_old.push_back(std::move(room));
        if (m_old.size() > 4)
            m_old.erase(m_old.begin());
        room = std::make_unique<FurnitureRoom>(stream, renderer, p.id, 1, origin, s.view.variants);
        m_piece = s.piece;
        m_variants = s.view.variants;
    }
    if (into == 0) {
        m_ms = 0.0;
        m_timed = 0;
    }
    // A 50 mm lens or so: shapes keep their proportions, as in a catalogue.
    fovY = 34.0f;
    stream.lens = std::tan(glm::radians(fovY * 0.5f)) / std::tan(glm::radians(35.0f));
    room->turn(glm::radians(s.view.turn));
    room->frame(s.view.angle, s.view.height, s.view.zoom, position, yaw, pitch, fovY);
    open = s.view.open;
    renderer.resetExposure = true; // the settled exposure at once: a photo taken while it eases in from the last view shows false colours
    if (into >= 10) { // the timer runs a few frames late
        m_ms += double(gpuMs);
        ++m_timed;
    }
    if (into == kFrames - 1) {
        picture = m_folder + "/" + p.id + "_" + s.view.name + ".bmp";
        char line[200];
        std::snprintf(line, sizeof line, "Furniture shoot: %s %s, GPU %.2f ms", p.id.c_str(), s.view.name, m_ms / double(std::max(m_timed, 1)));
        redline::log::info(line);
    }
    return true;
}

} // namespace sandbox::furniture
