// Checks of how finely meshes use their texture sets (redline::layerDensities, the input of TextureUseMeter and so of
// texture streaming): world surfaces laid in metres give 1 uv a metre, a model's own UVs their real density, the
// ground its three sets, and each set the box round its own triangles.
//
// Run RedlineTextureUseChecks; non-zero exit if any check failed.
#include <redline/Mesh.h>

#include <cmath>
#include <cstdio>
#include <string>

using namespace redline;

namespace {
int g_failed = 0, g_passed = 0;
void check(bool ok, const std::string& what)
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    (ok ? g_passed : g_failed)++;
}

// A square, `metres` across at `at`, its uv running `uvAcross` over it.
void square(MeshData& m, glm::vec3 at, float metres, float uvAcross, int layer, Material mat, glm::vec2 uv0 = {0, 0})
{
    const uint32_t base = uint32_t(m.vertices.size());
    for (int k = 0; k < 4; ++k) {
        const float x = float(k & 1), z = float(k >> 1);
        Vertex v{};
        v.position = at + glm::vec3(x * metres, 0.0f, z * metres);
        v.normal = {0, 1, 0};
        v.color = {1, 1, 1};
        v.material = float(int(mat));
        v.uv = uv0 + glm::vec2(x, z) * uvAcross;
        v.layer = float(layer);
        m.vertices.push_back(v);
    }
    for (uint32_t i : {0u, 2u, 1u, 1u, 2u, 3u})
        m.indices.push_back(base + i);
}

const LayerDensity* find(const std::vector<LayerDensity>& d, int layer)
{
    for (const LayerDensity& x : d)
        if (x.layer == layer)
            return &x;
    return nullptr;
}
} // namespace

int main()
{
    {
        MeshData m;
        square(m, {0, 0, 0}, 10.0f, 10.0f, 3, Material::Plain); // world uv: metres
        square(m, {100, 0, 0}, 2.0f, 1.0f, 7, Material::Plain); // a model's 0..1 over 2 m: 0.5 uv a metre
        const auto d = layerDensities(m);
        const LayerDensity* a = find(d, 3);
        const LayerDensity* b = find(d, 7);
        check(d.size() == 2, "two sets found");
        check(a && std::abs(a->uvPerMetre - 1.0f) < 1e-3f, "world surface: 1 uv a metre");
        check(b && std::abs(b->uvPerMetre - 0.5f) < 1e-3f, "model surface: 0.5 uv a metre");
        check(a && a->min.x == 0.0f && a->max.x == 10.0f && b && b->min.x == 100.0f && b->max.x == 102.0f,
              "each set's box is round its own triangles");
    }
    {
        MeshData m;
        square(m, {0, 0, 0}, 4.0f, 0.0f, 10, Material::Terrain, {float(20 + 256 * 30), 0.0f}); // rock 20, sand 30
        const auto d = layerDensities(m);
        check(find(d, 10) && find(d, 20) && find(d, 30) && d.size() == 3, "the ground counts its three sets");
    }
    {
        MeshData m;
        square(m, {0, 0, 0}, 1.0f, 1.0f, -1, Material::Plain);
        check(layerDensities(m).empty(), "untextured: nothing");
    }
    {
        MeshData m;
        square(m, {0, 0, 0}, 1.0f, 1.0f, 5, Material::Plain);
        m.origin = {50, 0, 0};
        const auto d = layerDensities(m);
        check(!d.empty() && d[0].min.x == 50.0f, "boxes are in vertex + origin space");
    }
    std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
