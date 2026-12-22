// Headless checks: every sign reads its data, fits its size and isn't too heavy to draw.
//   LoadedDeckSignChecks [the folder with signs.txt]
#include "tokyo/Signs.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>

using namespace deck::tokyo;

static int failures = 0;
#define CHECK(cond, ...)                              \
    do {                                              \
        const bool ok_ = (cond);                      \
        std::printf("%s ", ok_ ? "  ok  " : " FAIL "); \
        std::printf(__VA_ARGS__);                     \
        std::printf("\n");                            \
        failures += ok_ ? 0 : 1;                      \
    } while (0)

int main(int argc, char** argv)
{
    if (argc > 1)
        setSignFolder(argv[1]);
    const auto& all = signCatalogue();
    CHECK(all.size() > 60, "%zu signs", all.size());
    CHECK(signProblems().empty(), "%zu problems in the data", signProblems().size());

    std::set<std::string> ids, names;
    std::map<SignShape, int> shapes;
    std::array<int, 7> district{};
    size_t worstLit = 0, worstBody = 0, sumLit = 0, sumBody = 0, outside = 0;
    std::string heavyLit, heavyBody;
    for (const SignEntry& e : all) {
        ids.insert(e.id);
        names.insert(e.japanese);
        ++shapes[e.shape];
        for (size_t k = 0; k < district.size(); ++k)
            district[k] += e.weight > 0.0f && ((e.districts >> k) & 1u) ? 1 : 0;
        const auto sign = buildSign(e, 1);
        redline::MeshData lit;
        redline::neon::buildMesh(sign, lit);
        redline::MeshBuilder body;
        addSignBody(body, e, glm::mat4(1.0f));
        if (lit.indices.size() / 3 > worstLit)
            worstLit = lit.indices.size() / 3, heavyLit = e.id;
        if (body.data().indices.size() / 3 > worstBody)
            worstBody = body.data().indices.size() / 3, heavyBody = e.id;
        if (std::getenv("SIGNS_VERBOSE")) {
            size_t pts = 0;
            for (const auto& t : sign.tubes)
                pts += t.points.size();
            std::printf("        %-24s %6zu glass, %5zu body, %4zu tubes, %5zu points\n", e.id.c_str(), lit.indices.size() / 3, body.data().indices.size() / 3, sign.tubes.size(), pts);
        }
        sumLit += lit.indices.size() / 3;
        sumBody += body.data().indices.size() / 3;

        glm::vec2 over(0.0f);
        float nearest = 1e9f;
        bool finite = !sign.tubes.empty();
        for (const auto& t : sign.tubes)
            for (const glm::vec3& p : t.points) {
                over = glm::max(over, glm::abs(glm::vec2(p)) - e.size * 0.5f);
                nearest = std::min(nearest, p.z);
                finite = finite && p.x == p.x && p.y == p.y;
            }
        for (const auto& v : body.data().vertices)
            finite = finite && v.position.x == v.position.x && glm::dot(v.normal, v.normal) > 0.9f;
        const float room = e.shape == SignShape::Rooftop ? 0.35f : 0.0f; // a star may stand past a roof sign's edge
        if (!finite || over.x > room || over.y > room || nearest < signDepth(e) * (e.shape == SignShape::Blade ? 0.5f : 1.0f)) {
            ++outside;
            std::printf("        %s: past its edge by %.2f x %.2f m, glass at %.2f, %s\n", e.id.c_str(), double(over.x), double(over.y), double(nearest), finite ? "" : "not a number");
        }
    }
    CHECK(ids.size() == all.size(), "every id is different");
    CHECK(outside == 0, "%zu signs don't fit their size", outside);
    CHECK(worstLit < 70000, "glass: %zu triangles on average, most %zu (%s)", sumLit / all.size(), worstLit, heavyLit.c_str());
    CHECK(worstBody < 20000, "body: %zu triangles on average, most %zu (%s)", sumBody / all.size(), worstBody, heavyBody.c_str());
    for (size_t k = 0; k < district.size(); ++k)
        CHECK(district[k] >= 15, "district %zu can use %d signs", k, district[k]);
    std::printf("        %d on roofs, %d upright, %d over shops, %d in windows\n", shapes[SignShape::Rooftop], shapes[SignShape::Blade], shapes[SignShape::Fascia], shapes[SignShape::Window]);

    // An animation shows one frame at a time, whatever the seed.
    int wrong = 0;
    const SignEntry* wheel = findSign("cabaret_daisuisha");
    CHECK(wheel != nullptr, "the waterwheel is there");
    for (uint32_t seed = 0; wheel && seed < 40; ++seed) {
        const auto sign = buildSign(*wheel, seed);
        for (int k = 0; k < 60; ++k) {
            int on = 0;
            for (uint32_t g = 1; g <= 3; ++g)
                on += redline::neon::level(redline::neon::State::On, 0.0f, redline::neon::blinkCode(sign, g), 0.013f + 0.037f * float(k)) > 0.5f ? 1 : 0;
            wrong += on == 1 ? 0 : 1;
        }
    }
    CHECK(wrong == 0, "frames follow each other: %d moments with none or two lit", wrong);

    // The same seed is the same sign; seeds differ in colour and wear.
    const SignEntry* bar = findSign("bar_yoigoshi");
    CHECK(bar != nullptr, "the bar is there");
    if (bar) {
        std::set<int> gases;
        int tired = 0;
        bool same = true;
        for (uint32_t seed = 0; seed < 200; ++seed) {
            const auto a = buildSign(*bar, seed), b = buildSign(*bar, seed);
            same = same && a.tubes.size() == b.tubes.size();
            for (size_t k = 0; same && k < a.tubes.size(); ++k)
                same = a.tubes[k].seed == b.tubes[k].seed && a.tubes[k].gas == b.tubes[k].gas && a.tubes[k].state == b.tubes[k].state;
            gases.insert(int(a.tubes[0].gas));
            tired += std::any_of(a.tubes.begin(), a.tubes.end(), [](const auto& t) { return t.state != redline::neon::State::On; }) ? 1 : 0;
        }
        CHECK(same, "a seed always makes the same sign");
        CHECK(gases.size() == 3, "%zu colourways", gases.size());
        CHECK(tired > 45 && tired < 95, "%d in 200 have a tired tube (35%% asked for)", tired);
        CHECK(placeSign(*bar, 1, glm::mat4(1.0f)).size() == 2, "a blade is lit on both sides");
    }

    glm::vec2 box;
    const auto across = strokeJapanese("\xE9\x85\x92\xE5\xA0\xB4", 0.5f, false, &box); // sakaba
    CHECK(across.size() == 22 && box == glm::vec2(1.0f, 0.5f), "lettering: %zu strokes in %.2f x %.2f m", across.size(), double(box.x), double(box.y));
    strokeJapanese("\xE9\x85\x92\xE5\xA0\xB4", 0.5f, true, &box);
    CHECK(box == glm::vec2(0.5f, 1.0f), "the same downwards");
    std::printf("%s\n", failures ? "SOME CHECKS FAILED" : "all checks passed");
    return failures ? 1 : 0;
}
