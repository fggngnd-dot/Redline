#pragma once
// Valuables (GemProject G1): every kind of thing worth stealing, from vvslov's
// GemProject: 509 kinds of gemstone (assets/models/valuables/gems.txt, made by
// tools/gems/convert_gems.py from the GemProject's own models and real optics)
// and bullion, coins, jewelry, cash, papers and gadgets
// (assets/models/valuables/valuables.txt, models in valuables_kit.gltf).
//
// Every kind has its real size and mass (the loot physics uses them) and a
// street value in Kaskaw dollars; a fence pays a share of it.

#include <glm/vec3.hpp>
#include <redline/Mesh.h>

#include <string>
#include <vector>

namespace redline {
class TextureLibrary;
}

namespace sandbox::valuables {

enum class Family : uint8_t { Gem, Metal, Coin, Jewelry, Cash, Paper, Gadget, Bag };
const char* familyName(Family f);

// How a thing collides in the loot physics.
enum class Shape : uint8_t {
    Box,      // its size box
    Cylinder, // a disc or ring lying flat (round side up)
    Sphere,   // pearls
    Hull,     // its own outline (gems, bars, nuggets)
    Chain,    // a necklace or bracelet: a string of links that drapes (size.z = its length)
    Sheet,    // paper: a thin box that drifts as it falls
};

struct Kind {
    std::string id;   // "ruby", "gold_kilobar"
    std::string name; // "Ruby", "Gold kilobar"
    Family family = Family::Gem;
    Shape shape = Shape::Box;
    glm::vec3 size{0.01f}; // m: across (x), up (y), along (z), as it lies
    float mass = 0.001f;   // kg
    int value = 0;         // street value, $
    float fence = 0.5f;    // the share of it a fence pays
    bool pocket = true;    // fits a pocket (else a bag or your hands)
    float carryLitres = 0.0f, carryKg = 0.0f; // bags: what they hold
    std::string blurb;     // one line about it (kit items)

    // Gems only.
    int cut = -1;          // which cut mesh (gems.gltf cut_<n>)
    glm::vec3 colour{0.8f};
    int optic = 0;         // Material::Gem optics code (redline/Mesh.h)
    float ior = 1.55f, carats = 0.0f;
    std::string mohs, origin;
    std::vector<std::string> facts;

    std::string node;      // kit items: the model's node in valuables_kit.gltf

    float volumeLitres() const { return size.x * size.y * size.z * 1000.0f; }
};

// The catalogue. Load once at start (reads the two text files; meshes come
// later, by kind, from meshFor()).
class Catalogue {
public:
    // false if neither file could be read (the game then has no valuables).
    bool load(const std::string& folder = "models/valuables");
    // Reads a catalogue text (gems.txt / valuables.txt format) from memory.
    void parse(const std::string& text, bool gems);

    const std::vector<Kind>& kinds() const { return m_kinds; }
    const Kind& kind(int i) const { return m_kinds[size_t(i)]; }
    int find(const std::string& id) const; // -1 if unknown
    std::vector<int> ofFamily(Family f) const;
    int count() const { return int(m_kinds.size()); }

    // The kind's mesh, centred on its middle, at real size. Gems get the
    // Material::Gem optics in their vertices; kit items come from the Blender
    // kit, or a plain stand-in of the right size if it isn't there. Loads the
    // model files the first time (call registerTextures first, before the
    // texture library is built).
    redline::MeshData meshFor(int kind);
    // Adds the kit's texture sets (bars' stamps, paper money, documents).
    void registerTextures(redline::TextureLibrary& textures);

private:
    void loadModels();
    std::vector<Kind> m_kinds;
    std::string m_folder;
    bool m_modelsLoaded = false;
    std::vector<redline::MeshData> m_cuts;              // gems.gltf, by cut number
    std::vector<std::string> m_kitNames;
    std::vector<redline::MeshData> m_kit;               // valuables_kit.gltf, by node
    redline::TextureLibrary* m_textures = nullptr;
};

// The game's one catalogue (loaded on first use).
Catalogue& catalogue();

// A human line for what something's worth: "$14,000", "$1.6 million".
std::string money(long long dollars);

} // namespace sandbox::valuables
