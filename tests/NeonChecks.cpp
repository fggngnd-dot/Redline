// Neon signs (redline/Neon.h): lettering, tube geometry, line lights, flicker sums
// and the per-chunk sign set. CPU only (no renderer).
#include "redline/Mesh.h"
#include "redline/Neon.h"
#include "redline/Renderer.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <glm/gtc/matrix_transform.hpp>

using namespace redline;

namespace {
int failures = 0;
void check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok)
        ++failures;
}
} // namespace

int main()
{
    // Lettering: every printable character has strokes (but space), widths add up.
    float w = 0.0f;
    auto open = neon::strokeText("Open", neon::Lettering::Script, 0.5f, &w);
    check(!open.empty() && w > 0.6f && w < 1.6f, "script \"Open\" at 0.5 m is a sensible width");
    float wBlock = 0.0f;
    auto motel = neon::strokeText("MOTEL", neon::Lettering::Block, 1.0f, &wBlock);
    float top = -1e9f, bottom = 1e9f;
    for (const auto& line : motel)
        for (const glm::vec3& p : line) {
            top = std::max(top, p.y);
            bottom = std::min(bottom, p.y);
        }
    check(std::abs(top - 1.0f) < 0.06f && std::abs(bottom) < 0.06f, "block capitals stand on the baseline, 1 m tall");
    bool allGlyphs = true;
    for (char c = '!'; c <= '~'; ++c)
        for (neon::Lettering st : {neon::Lettering::Block, neon::Lettering::Script, neon::Lettering::Roman})
            if (neon::strokeText(std::string(1, c), st, 1.0f).empty())
                allGlyphs = false;
    check(allGlyphs, "every printable character has strokes in all three styles");

    // Tubes: addTubes joins the strokes of a word through painted jumps.
    neon::Sign sign;
    sign.backing = neon::Backing::Raceway;
    neon::addTubes(sign, motel, neon::Gas::Neon);
    check(!sign.tubes.empty() && sign.tubes.size() < motel.size(), "strokes joined into fewer tubes");
    bool paintedJumps = false;
    for (const neon::Tube& t : sign.tubes)
        for (size_t k = 0; k + 1 < t.points.size(); ++k)
            paintedJumps |= t.paintedAt(k);
    check(paintedJumps, "jumps between strokes are blockout-painted");
    bool sized = true;
    for (const neon::Tube& t : sign.tubes)
        sized &= t.blockout.size() + 1 == t.points.size();
    check(sized, "blockout flags: one per segment");

    // Geometry: valid indices, Material::Neon present, world placement applied.
    sign.transform = glm::translate(glm::mat4(1.0f), glm::vec3(100.0f, 5.0f, -40.0f));
    MeshData mesh;
    neon::buildMesh(sign, mesh);
    bool indices = !mesh.indices.empty() && mesh.indices.size() % 3 == 0;
    for (uint32_t i : mesh.indices)
        indices &= i < mesh.vertices.size();
    check(indices, "sign mesh indices are valid");
    int neonVerts = 0, litVerts = 0, paintedVerts = 0;
    bool radiusInLayer = true;
    for (const Vertex& v : mesh.vertices)
        if (uint32_t(v.material) == uint32_t(Material::Neon)) {
            ++neonVerts;
            (std::fmod(std::floor(v.uv.x / 8.0f), 2.0f) > 0.5f ? paintedVerts : litVerts)++;
            radiusInLayer &= v.layer < -1.0f && v.layer > -1.2f;
        }
    check(radiusInLayer, "tube vertices carry their radius in layer");
    check(neonVerts > 0 && litVerts > 0 && paintedVerts > 0, "lit glass and painted legs/jumps both present");
    check(mesh.bounds.valid() && mesh.bounds.min.x > 99.0f && mesh.bounds.max.x < 105.0f, "mesh sits where the sign is");
    check(mesh.indices.size() / 3 < 40000, "a 5-letter sign stays under 40k triangles");

    // Lights: one line light per colour, along the sign.
    auto lights = neon::tubeLights(sign);
    check(lights.size() == 1, "one colour, one line light");
    check(!lights.empty() && std::abs(lights[0].half.x) > 0.5f && lights[0].color.r > lights[0].color.b,
          "the light runs along the word and is neon red");

    // Flicker sums: steady on, dead off, failing mostly dark, blink obeys its duty.
    check(neon::level(neon::State::On, 0.3f, 0.0f, 12.0f) == 1.0f, "steady tube is fully lit");
    check(neon::level(neon::State::Dead, 0.3f, 0.0f, 12.0f) == 0.0f, "dead tube is dark");
    float failing = 0.0f, flicker = 0.0f, blink = 0.0f;
    neon::Sign blinker;
    blinker.blink.push_back({1, 2.0f, 0.5f, 0.0f});
    const float code = neon::blinkCode(blinker, 1);
    for (int i = 0; i < 4000; ++i) {
        const float t = float(i) * 0.05f;
        failing += neon::level(neon::State::Failing, 0.42f, 0.0f, t);
        flicker += neon::level(neon::State::Flicker, 0.42f, 0.0f, t);
        blink += neon::level(neon::State::On, 0.42f, code, t);
    }
    check(failing / 4000.0f < 0.45f && failing > 0.0f, "failing tube is dark most of the time but not always");
    check(flicker / 4000.0f > 0.75f && flicker / 4000.0f < 1.0f, "flickering tube is mostly on, with dips");
    check(std::abs(blink / 4000.0f - 0.5f) < 0.05f, "a 50% blink is on half the time");

    // Hours: on 18:00 to 02:00 by default.
    check(neon::switchedOn(sign, 23.0f) == 1.0f && neon::switchedOn(sign, 1.5f) == 1.0f && neon::switchedOn(sign, 12.0f) == 0.0f,
          "sign hours wrap past midnight");

    // The set: chunk removal.
    neon::SignSet set;
    const int64_t chunkA = (int64_t(3) << 32) | uint32_t(-7), chunkB = (int64_t(4) << 32) | 2u;
    const neon::SignHandle a = set.add(sign, chunkA);
    set.add(sign, chunkA);
    set.add(sign, chunkB);
    check(set.size() == 3 && set.find(a) != nullptr, "signs registered");
    set.removeChunk(chunkA);
    check(set.size() == 1 && set.find(a) == nullptr, "a chunk's signs go with it");
    set.clear();
    check(set.size() == 0, "cleared");

    // Light grid: a line light reaches clusters along its whole length.
    CameraView cam;
    cam.position = glm::vec3(0.0f, 2.0f, 10.0f);
    cam.view = glm::lookAt(cam.position, glm::vec3(0.0f, 2.0f, 0.0f), glm::vec3(0, 1, 0));
    cam.projection = glm::perspective(glm::radians(60.0f), 16.0f / 9.0f, 0.1f, 1000.0f);
    LocalLight line;
    line.position = glm::vec3(0.0f, 2.0f, 0.0f);
    line.lineHalf = glm::vec3(6.0f, 0.0f, 0.0f);
    line.radius = 1.0f;
    line.color = glm::vec3(5.0f);
    Renderer::LightGrid grid;
    Renderer::buildLightGrid({line}, cam, {1920, 1080}, glm::vec3(0.0f), grid);
    float marker = 0.0f;
    std::memcpy(&marker, &grid.rows[1].w, 4);
    check(grid.lights == 1 && marker < -2.5f, "line light packed with its marker");
    int columns = 0;
    for (int x = 0; x < Renderer::LightGrid::kTilesX; ++x) {
        bool any = false;
        for (int z = 0; z < Renderer::LightGrid::kSlices; ++z)
            for (int y = 0; y < Renderer::LightGrid::kTilesY; ++y) {
                const int c = (z * Renderer::LightGrid::kTilesY + y) * Renderer::LightGrid::kTilesX + x;
                const uint32_t h = grid.rows[grid.headerRow + uint32_t(c) / 4][c % 4];
                any |= (h & 4095u) != 0;
            }
        columns += any;
    }
    check(columns >= 12, "a 12 m tube 10 m away lights clusters across most of the screen");

    std::printf("%s\n", failures ? "NEON CHECKS FAILED" : "All neon checks passed");
    return failures ? 1 : 0;
}
