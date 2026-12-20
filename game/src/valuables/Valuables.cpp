#include "valuables/Valuables.h"

#include <redline/Log.h>
#include <redline/MeshBuilder.h>
#include <redline/Model.h>
#include <redline/Textures.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace sandbox::valuables {

const char* familyName(Family f)
{
    switch (f) {
    case Family::Gem: return "gem";
    case Family::Metal: return "bullion";
    case Family::Coin: return "coin";
    case Family::Jewelry: return "jewelry";
    case Family::Cash: return "cash";
    case Family::Paper: return "papers";
    case Family::Gadget: return "gadget";
    case Family::Bag: return "bag";
    }
    return "?";
}

namespace {

std::string trim(const std::string& s)
{
    const size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string::npos)
        return {};
    const size_t b = s.find_last_not_of(" \t\r");
    return s.substr(a, b - a + 1);
}

glm::vec3 vec3Of(const std::string& v)
{
    glm::vec3 r(0.0f);
    std::istringstream in(v);
    in >> r.x >> r.y >> r.z;
    return r;
}

Family familyOf(const std::string& v)
{
    if (v == "metal") return Family::Metal;
    if (v == "coin") return Family::Coin;
    if (v == "jewelry") return Family::Jewelry;
    if (v == "cash") return Family::Cash;
    if (v == "paper") return Family::Paper;
    if (v == "gadget") return Family::Gadget;
    if (v == "bag") return Family::Bag;
    return Family::Gem;
}

Shape shapeOf(const std::string& v)
{
    if (v == "cylinder") return Shape::Cylinder;
    if (v == "sphere") return Shape::Sphere;
    if (v == "hull") return Shape::Hull;
    if (v == "chain") return Shape::Chain;
    if (v == "sheet") return Shape::Sheet;
    return Shape::Box;
}

std::string readAll(const std::string& path)
{
    std::ifstream f(path, std::ios::binary);
    if (!f)
        return {};
    std::ostringstream s;
    s << f.rdbuf();
    return s.str();
}

// Colours a stand-in or a kit part by what it's made of (sRGB).
glm::vec3 metalColour(const Kind& k)
{
    if (k.id.find("silver") != std::string::npos)
        return {0.97f, 0.96f, 0.91f};
    if (k.id.find("platinum") != std::string::npos)
        return {0.84f, 0.82f, 0.78f};
    return {1.0f, 0.80f, 0.40f}; // gold
}

// A kit part's tag (valuables_kit.gltf node `<node>.<tag>`, see make_valuables_kit.py):
// bare metals keep their texture set (white, relief, worn polish) and take their colour
// here; diamonds and pearls become gems.
void shadeKitPart(redline::MeshData& part, const std::string& tag)
{
    struct Metal {
        const char* tag;
        glm::vec3 colour; // sRGB albedo of the polished metal
    };
    static const Metal metals[] = {
        {"gold24", {1.0f, 0.79f, 0.36f}},  {"gold", {0.96f, 0.78f, 0.45f}},  {"rose", {0.95f, 0.66f, 0.55f}},
        {"white", {0.93f, 0.92f, 0.9f}},   {"silver", {0.97f, 0.96f, 0.93f}}, {"platinum", {0.86f, 0.85f, 0.82f}},
        {"steel", {0.78f, 0.78f, 0.79f}},
    };
    for (const Metal& m : metals)
        if (tag == m.tag) {
            for (redline::Vertex& v : part.vertices)
                if (v.layer >= 0.0f) // the metal set; flat-coloured bits (a blued hand) keep theirs
                    v.color = m.colour;
            return;
        }
    if (tag == "gem" || tag == "pearl") {
        const bool pearl = tag == "pearl";
        for (redline::Vertex& v : part.vertices) {
            v.material = float(redline::Material::Gem);
            v.color = pearl ? glm::vec3(0.95f, 0.93f, 0.88f) : glm::vec3(1.0f);
            v.uv = pearl ? glm::vec2(6.0f, 1.53f) : glm::vec2(0.0f, 2.417f);
            v.layer = -1.0f;
        }
    }
}

} // namespace

void Catalogue::parse(const std::string& text, bool gems)
{
    std::istringstream in(text);
    std::string line;
    Kind* k = nullptr;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#')
            continue;
        if (line.front() == '[' && line.back() == ']') {
            std::istringstream head(line.substr(1, line.size() - 2));
            std::string what, id;
            head >> what >> id;
            m_kinds.emplace_back();
            k = &m_kinds.back();
            k->id = id;
            k->family = gems ? Family::Gem : Family::Metal;
            k->shape = gems ? Shape::Hull : Shape::Box;
            continue;
        }
        const size_t eq = line.find('=');
        if (!k || eq == std::string::npos)
            continue;
        const std::string key = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
        if (key == "name") k->name = v;
        else if (key == "family") k->family = familyOf(v);
        else if (key == "shape") k->shape = shapeOf(v);
        else if (key == "node") k->node = v;
        else if (key == "blurb") k->blurb = v;
        else if (key == "mass") k->mass = std::stof(v);
        else if (key == "grams") k->mass = std::stof(v) * 0.001f;
        else if (key == "value") k->value = std::stoi(v);
        else if (key == "fence") k->fence = std::stof(v);
        else if (key == "pocket") k->pocket = v != "0";
        else if (key == "carry") {
            std::istringstream c(v);
            c >> k->carryLitres >> k->carryKg;
        } else if (key == "cut") k->cut = std::stoi(v);
        else if (key == "size") k->size = gems ? vec3Of(v) * 0.001f : vec3Of(v); // gems.txt is in mm
        else if (key == "colour") k->colour = vec3Of(v);
        else if (key == "optic") k->optic = std::stoi(v);
        else if (key == "ior") k->ior = std::stof(v);
        else if (key == "carats") k->carats = std::stof(v);
        else if (key == "mohs") k->mohs = v;
        else if (key == "origin") k->origin = v;
        else if (key == "fact") k->facts.push_back(v);
    }
    for (Kind& kind : m_kinds) {
        if (kind.family == Family::Gem) {
            kind.fence = 0.3f;  // stones lose the most: they have to be recut or certified again
            kind.pocket = true;
            if (kind.optic == 6) // pearls roll
                kind.shape = Shape::Sphere;
        }
        if (kind.name.empty())
            kind.name = kind.id;
    }
}

bool Catalogue::load(const std::string& folder)
{
    m_kinds.clear();
    m_folder = folder;
    const std::string gems = readAll(redline::assetPath(folder + "/gems.txt"));
    const std::string kit = readAll(redline::assetPath(folder + "/valuables.txt"));
    parse(gems, true);
    parse(kit, false);
    if (m_kinds.empty()) {
        redline::log::warn("Valuables: no catalogue in assets/" + folder);
        return false;
    }
    char line[96];
    std::snprintf(line, sizeof line, "Valuables: %d kinds (%zu gems)", count(), ofFamily(Family::Gem).size());
    redline::log::info(line);
    return true;
}

int Catalogue::find(const std::string& id) const
{
    for (size_t i = 0; i < m_kinds.size(); ++i)
        if (m_kinds[i].id == id)
            return int(i);
    return -1;
}

std::vector<int> Catalogue::ofFamily(Family f) const
{
    std::vector<int> out;
    for (size_t i = 0; i < m_kinds.size(); ++i)
        if (m_kinds[i].family == f)
            out.push_back(int(i));
    return out;
}

void Catalogue::registerTextures(redline::TextureLibrary& textures)
{
    m_textures = &textures;
    loadModels();
}

void Catalogue::loadModels()
{
    if (m_modelsLoaded)
        return;
    m_modelsLoaded = true;
    redline::TextureLibrary scratch;
    redline::TextureLibrary& lib = m_textures ? *m_textures : scratch;
    std::vector<std::string> names;
    std::vector<redline::MeshData> parts;
    std::string error;
    redline::ModelLoadOptions opt;
    opt.material = redline::Material::Gem;
    if (redline::loadGltfParts(redline::assetPath(m_folder + "/gems.gltf"), lib, names, parts, opt, &error)) {
        for (size_t i = 0; i < names.size(); ++i) {
            int n = -1;
            if (std::sscanf(names[i].c_str(), "cut_%d", &n) == 1 && n >= 0) {
                if (size_t(n) >= m_cuts.size())
                    m_cuts.resize(size_t(n) + 1);
                m_cuts[size_t(n)] = std::move(parts[i]);
            }
        }
    } else {
        redline::log::warn("Valuables: " + error);
    }
    redline::ModelLoadOptions kitOpt;
    kitOpt.material = redline::Material::Plain;
    const std::string kitPath = redline::assetPath(m_folder + "/valuables_kit.gltf");
    if (redline::fileExists(kitPath) && !redline::loadGltfParts(kitPath, lib, m_kitNames, m_kit, kitOpt, &error))
        redline::log::warn("Valuables: " + error);
}

redline::MeshData Catalogue::meshFor(int index)
{
    loadModels();
    const Kind& k = kind(index);
    redline::MeshData out;
    if (k.family == Family::Gem && k.cut >= 0 && size_t(k.cut) < m_cuts.size() && !m_cuts[size_t(k.cut)].empty()) {
        out = m_cuts[size_t(k.cut)];
        // The cut fits a 2 m box (-1..1): stretch it to the stone's size.
        const glm::vec3 s = k.size * 0.5f;
        const glm::vec3 inv(1.0f / std::max(s.x, 1e-6f), 1.0f / std::max(s.y, 1e-6f), 1.0f / std::max(s.z, 1e-6f));
        out.bounds = redline::Bounds{};
        for (redline::Vertex& v : out.vertices) {
            v.position *= s;
            v.normal = glm::normalize(v.normal * inv);
            v.color = k.colour;
            v.material = float(redline::Material::Gem);
            v.uv = {float(k.optic), k.ior};
            v.layer = -1.0f;
            out.bounds.include(v.position);
        }
        return out;
    }
    if (!k.node.empty()) {
        // A kit model (or a chain's link, drawn once per link by the loot view): its node
        // and every `<node>.<tag>` part, each shaded as its tag says.
        bool found = false;
        for (size_t i = 0; i < m_kitNames.size(); ++i) {
            const std::string& n = m_kitNames[i];
            if (m_kit[i].empty() || n.compare(0, k.node.size(), k.node) != 0 || (n.size() > k.node.size() && n[k.node.size()] != '.'))
                continue;
            const std::string tag = n.size() > k.node.size() ? n.substr(k.node.size() + 1) : std::string();
            redline::MeshData part = m_kit[i];
            shadeKitPart(part, tag);
            const auto base = uint32_t(out.vertices.size());
            out.vertices.insert(out.vertices.end(), part.vertices.begin(), part.vertices.end());
            for (uint32_t idx : part.indices)
                out.indices.push_back(base + idx);
            found = true;
        }
        if (found) {
            // Centred on its middle, as the physics and the layouts take it.
            redline::Bounds b;
            for (const redline::Vertex& v : out.vertices)
                b.include(v.position);
            const glm::vec3 mid = k.shape == Shape::Chain ? glm::vec3(0.0f) : (b.min + b.max) * 0.5f;
            out.bounds = redline::Bounds{};
            for (redline::Vertex& v : out.vertices) {
                v.position -= mid;
                out.bounds.include(v.position);
            }
            return out;
        }
    }
    // A plain stand-in at the right size, until the kit has it.
    redline::MeshBuilder mb;
    const glm::vec3 h = (k.shape == Shape::Chain ? glm::vec3(k.size.x, k.size.y, k.size.x) : k.size) * 0.5f;
    glm::vec3 colour(0.8f);
    redline::Material mat = redline::Material::Plain;
    switch (k.family) {
    case Family::Metal:
    case Family::Coin:
    case Family::Jewelry:
        colour = metalColour(k);
        mat = redline::Material::Metal;
        break;
    case Family::Cash: colour = {0.72f, 0.78f, 0.66f}; break;
    case Family::Paper: colour = {0.93f, 0.9f, 0.82f}; break;
    case Family::Gadget: colour = {0.15f, 0.15f, 0.17f}; break;
    case Family::Bag: colour = {0.08f, 0.08f, 0.09f}; break;
    default: break;
    }
    if (k.shape == Shape::Cylinder)
        mb.cylinder({0.0f, -h.y, 0.0f}, h.x, h.y * 2.0f, colour, mat, 32);
    else if (k.shape == Shape::Sphere)
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, h, colour, mat, 16, 10);
    else
        mb.box(-h, h, colour, mat, false);
    out = mb.data();
    if (mat == redline::Material::Metal)
        for (redline::Vertex& v : out.vertices)
            v.uv = {0.2f, 0.0f};
    return out;
}

Catalogue& catalogue()
{
    static Catalogue c;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        c.load();
    }
    return c;
}

std::string money(long long d)
{
    char b[48];
    if (d >= 10000000)
        std::snprintf(b, sizeof b, "$%.1f million", double(d) / 1e6);
    else if (d >= 1000000)
        std::snprintf(b, sizeof b, "$%.2f million", double(d) / 1e6);
    else if (d >= 1000)
        std::snprintf(b, sizeof b, "$%lld,%03lld", d / 1000, d % 1000);
    else
        std::snprintf(b, sizeof b, "$%lld", d);
    return b;
}

} // namespace sandbox::valuables
