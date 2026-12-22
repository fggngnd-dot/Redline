// Headless: does the engine's own loader read tokyo_landmarks.gltf, whole and the right way out?
//   LandmarkChecks <loaded_deck/assets/models>
#include <redline/Model.h>

#include <glm/glm.hpp>

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

int main(int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : "loaded_deck/assets/models";
    redline::TextureLibrary textures;
    std::vector<std::string> names;
    std::vector<redline::MeshData> parts;
    std::string error;
    if (!redline::loadGltfParts(dir + "/tokyo_landmarks.gltf", textures, names, parts, {}, &error)) {
        std::printf(" FAIL %s\n", error.c_str());
        return 1;
    }
    int failures = 0;
    for (int i = 0; i < int(textures.size()); ++i) {
        const auto& t = textures.layer(i);
        for (const std::string& f : {t.albedo, t.normal, t.arm})
            if (f.empty() || !redline::fileExists(f)) {
                std::printf(" FAIL picture missing for %s: '%s'\n", t.name.c_str(), f.c_str());
                ++failures;
            }
    }
    size_t all = 0;
    for (size_t p = 0; p < parts.size(); ++p) {
        const auto& m = parts[p];
        size_t bad = 0, backwards = 0;
        for (const auto& v : m.vertices)
            bad += !std::isfinite(v.position.x + v.position.y + v.position.z + v.uv.x + v.uv.y) || std::abs(glm::length(v.normal) - 1.0f) > 0.05f;
        for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
            const auto &a = m.vertices[m.indices[i]], &b = m.vertices[m.indices[i + 1]], &c = m.vertices[m.indices[i + 2]];
            backwards += glm::dot(glm::cross(b.position - a.position, c.position - a.position), a.normal + b.normal + c.normal) < 0.0f;
        }
        const size_t n = m.indices.size() / 3;
        const bool ok = n && !bad && backwards * 200 <= n;
        const glm::vec3 lo = m.bounds.min, hi = m.bounds.max;
        std::printf("%s %-28s %6zu triangles  x %7.2f..%7.2f  y %6.2f..%6.2f  z %7.2f..%7.2f", ok ? "  ok  " : " FAIL ", names[p].c_str(), n, lo.x, hi.x, lo.y, hi.y, lo.z, hi.z);
        if (bad || backwards)
            std::printf("  (%zu bad corners, %zu triangles against their normals)", bad, backwards);
        std::puts("");
        failures += !ok;
        all += n;
    }
    std::printf("%zu parts, %zu triangles, %zu texture layers, %d failures\n", parts.size(), all, textures.size(), failures);
    return failures ? 1 : 0;
}
