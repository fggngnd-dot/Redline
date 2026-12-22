#include "Kit.h"

#include "Geo.h"

#include <redline/Log.h>
#include <redline/Model.h>

namespace deck {
using namespace finish;
using redline::Material;

namespace {
Skin lacquer(glm::vec3 c) { return cloth(look().lacquer, c); }

// A plainer bottle for the 250 on the shelves; the modelled ones stand on the bar.
void bottle(Geo& g, int kind)
{
    const glm::vec3 glass[] = {{0.05f, 0.16f, 0.07f}, {0.35f, 0.15f, 0.04f}, {0.65f, 0.72f, 0.70f}};
    const float r = kind == 2 ? 0.042f : 0.037f, h = kind == 1 ? 0.17f : 0.20f;
    const Skin s = lacquer(glass[kind]);
    g.turned({0, 0, 0}, {{0.0f, 0.0f}, {r, 0.0f}, {r, h}, {r * 0.8f, h + 0.025f}, {0.014f, h + 0.05f}, {0.013f, h + 0.10f}, {0.016f, h + 0.105f}, {0.0f, h + 0.115f}}, s, 22);
    g.turned({0, h * 0.25f, 0}, {{r + 0.0006f, 0.0f}, {r + 0.0006f, h * 0.45f}}, lacquer(kind == 0 ? glm::vec3(0.9f, 0.85f, 0.7f) : kind == 1 ? glm::vec3(0.75f, 0.1f, 0.1f) : glm::vec3(0.1f, 0.2f, 0.5f)), 22);
    g.turned({0, h + 0.085f, 0}, {{0.0145f, 0.0f}, {0.0170f, 0.022f}, {0.0f, 0.032f}}, brass(), 16);
}

bool moves(const std::string& child) // drawn by whatever moves or switches it
{
    for (const char* part : {".shelf", ".needle", ".wheel", ".leaf", ".lever", ".glow_", ".far", ".green", ".amber", "traffic_signal.red"})
        if (child.find(part) != std::string::npos)
            return true;
    return false;
}
} // namespace

bool Kit::load(redline::TextureLibrary& lib, const std::string& file)
{
    std::vector<std::string> names;
    std::vector<redline::MeshData> parts;
    std::string error;
    if (!redline::loadGltfParts(redline::assetPath("deck/models/" + file), lib, names, parts, {}, &error)) {
        redline::log::error(file + ": " + error);
        return false;
    }
    for (size_t i = 0; i < names.size(); ++i) {
        // The file doesn't say what glows or what you see through: the names do.
        bool glow = false;
        for (const char* lit : {".glow", ".red", ".green", ".amber"})
            glow = glow || names[i].find(lit) != std::string::npos;
        const bool glass = names[i].find(".glass") != std::string::npos || names[i] == "whisky_glass";
        if (glow || glass)
            for (redline::Vertex& v : parts[i].vertices) {
                v.material = float(glow ? Material::Sign : Material::Glass);
                if (glow)
                    v.color *= 0.5f; // full strength burns out the colour printed on it
            }
        m_data[names[i]] = std::move(parts[i]);
    }
    return true;
}

void Kit::upload()
{
    for (int b = 0; b < 3 && m_data.count("whisky_glass"); ++b) {
        Geo g;
        bottle(g, b);
        m_data[std::string("shelf_bottle_") + char('a' + b)] = std::move(g.data());
    }
    for (const auto& [name, d] : m_data)
        m_mesh[name] = std::make_unique<redline::Mesh>(d);
    for (const auto& [name, mesh] : m_mesh) {
        const Piece piece{mesh.get(), name.find(".glass") != std::string::npos || name == "whisky_glass"};
        m_whole[name].insert(m_whole[name].begin(), piece);
        if (const size_t dot = name.find('.'); dot != std::string::npos && !moves(name))
            m_whole[name.substr(0, dot)].push_back(piece);
    }
}

const std::vector<Kit::Piece>& Kit::whole(const std::string& name) const
{
    static const std::vector<Piece> none;
    const auto it = m_whole.find(name);
    return it == m_whole.end() ? none : it->second;
}

const redline::MeshData& Kit::data(const std::string& name) const
{
    static const redline::MeshData none;
    const auto it = m_data.find(name);
    return it == m_data.end() ? none : it->second;
}

} // namespace deck
