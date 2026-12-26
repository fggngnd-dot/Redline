#include "fx/FireFlipbooks.h"

#include <array>
#include <string>

namespace sandbox::fx {
namespace {
std::array<int, size_t(FireSim::Count)> g_layers{-1, -1, -1, -1, -1};
bool g_loaded = false;
const char* const kNames[] = {"engine", "licks", "small", "wisps", "plume"};
// A frame's width in metres: the simulation's domain (SIMS in tools/fire/bake_fire.py)
// times the share of it each frame shows (CROP in tools/fire/render_flipbook.py).
const float kWidths[] = {1.8f * 0.9f, 1.5f * 0.8f, 0.9f * 0.8f, 1.3f * 0.8f, 4.0f * 0.92f};
} // namespace

float fireSimWidth(FireSim s) { return kWidths[size_t(s)]; }

void registerFireFlipbooks(redline::TextureLibrary& lib)
{
    for (size_t i = 0; i < size_t(FireSim::Count); ++i) {
        const std::string base = redline::assetPath(std::string("textures/fire/fire_") + kNames[i]);
        if (!redline::fileExists(base + "_color.png")) {
            g_layers[i] = -1;
            continue;
        }
        redline::TextureLayerDesc d;
        d.name = std::string("fire flipbook ") + kNames[i];
        d.albedo = base + "_color.png";
        d.normal = base + "_motion.png";
        d.arm = base + "_mask.png";
        d.flatColor = glm::vec3(0.0f);
        g_layers[i] = lib.add(d);
    }
}

int fireFlipbookLayer(FireSim s) { return g_loaded ? g_layers[size_t(s)] : -1; }

void setFireFlipbooksLoaded(bool loaded) { g_loaded = loaded; }

} // namespace sandbox::fx
