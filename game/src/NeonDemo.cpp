#include "NeonDemo.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <glm/gtc/matrix_transform.hpp>

namespace sandbox {

namespace {
using namespace redline::neon;

// Words centred on (x, y) in wall space (x right, y up, metres), from tube `first` on.
struct Words {
    size_t first = 0, last = 0; // tubes [first, last)
    float width = 0.0f;
};
Words write(Sign& s, const std::string& text, Lettering style, float height, Gas gas, float x, float y, uint32_t group = 0)
{
    float w = 0.0f;
    auto lines = strokeText(text, style, height, &w);
    Words out;
    out.first = s.tubes.size();
    addTubes(s, lines, gas, group, glm::translate(glm::mat4(1.0f), glm::vec3(x - w * 0.5f, y - height * 0.5f, 0.0f)));
    out.last = s.tubes.size();
    out.width = w;
    return out;
}
void shape(Sign& s, const std::vector<std::vector<glm::vec3>>& lines, Gas gas, float x, float y, uint32_t group = 0)
{
    addTubes(s, lines, gas, group, glm::translate(glm::mat4(1.0f), glm::vec3(x, y, 0.0f)));
}
void setState(Sign& s, const Words& w, State st)
{
    for (size_t k = w.first; k < w.last; ++k)
        s.tubes[k].state = st;
}
} // namespace

void buildNeonDemo(SignSet& signs, const glm::vec3& feet, float yaw, float distance)
{
    signs.removeChunk(kNeonDemoKey);
    const glm::vec3 fwd(std::sin(yaw), 0.0f, std::cos(yaw));
    const glm::vec3 z = -fwd, up(0.0f, 1.0f, 0.0f), x = glm::cross(up, z);
    glm::mat4 wall(1.0f);
    wall[0] = glm::vec4(x, 0.0f);
    wall[1] = glm::vec4(up, 0.0f);
    wall[2] = glm::vec4(z, 0.0f);
    wall[3] = glm::vec4(feet + fwd * distance, 1.0f);
    auto at = [&](float wx, float wy, float wz = 0.0f) { return wall * glm::translate(glm::mat4(1.0f), glm::vec3(wx, wy, wz)); };
    auto always = [](Sign& s) { s.onHour = s.offHour = 0.0f; }; // the demo stays lit at any hour

    // The wall itself: dark painted brick, 22 x 9 m, signs 30 cm in front of it.
    {
        Sign s;
        s.transform = at(0.0f, 4.5f, -0.3f);
        s.backing = Backing::Wall;
        s.backingSize = {22.0f, 9.0f};
        s.backingColor = glm::vec3(0.035f, 0.03f, 0.03f);
        always(s);
        signs.add(s, kNeonDemoKey);
    }

    // Theatre marquee: "SHY TOWN" in gold serifs in a red box, a chasing border
    // of eight runs, each on its own blink group a step behind the last.
    {
        Sign s;
        s.transform = at(0.0f, 6.9f);
        s.backing = Backing::Box;
        s.backingColor = glm::vec3(0.09f, 0.01f, 0.012f);
        s.backingSize = {7.8f, 2.1f};
        write(s, "SHY TOWN", Lettering::Roman, 0.95f, Gas::Gold, 0.0f, 0.0f);
        // A pink tube frame round the letters, then two rows of frosted bulbs
        // chasing round the box, three-phase like an old movie palace.
        shape(s, border({6.6f, 1.3f}, 0.2f), Gas::Pink, 0.0f, 0.0f);
        BulbRow top, bottom;
        for (int k = 0; k < 30; ++k) {
            const float x = -3.6f + 7.2f * float(k) / 29.0f;
            top.points.push_back({x, 0.85f, 0.0f});
            bottom.points.push_back({-x, -0.85f, 0.0f}); // runs the other way: the chase goes round
        }
        for (BulbRow* row : {&top, &bottom}) {
            row->chase = 3;
            row->step = 0.18f;
            s.bulbs.push_back(*row);
        }
        always(s);
        signs.add(s, kNeonDemoKey);
    }

    // Cocktail bar: pink script, a green martini glass with a turquoise olive, a red
    // "OPEN" blinking on its own.
    {
        Sign s;
        s.transform = at(-6.6f, 4.3f);
        s.backing = Backing::None;
        write(s, "Cocktails", Lettering::Script, 0.75f, Gas::Pink, 0.0f, 0.0f);
        shape(s, martiniGlass(1.1f), Gas::Green, 0.0f, 1.25f);
        write(s, "OPEN", Lettering::Block, 0.4f, Gas::Neon, 0.0f, -0.9f, 1);
        s.blink.push_back({1, 1.6f, 0.75f, 0.0f});
        always(s);
        signs.add(s, kNeonDemoKey);
    }

    // Motel: red block capitals on a raceway, "VACANCY" in argon blue with a failing
    // red "NO", and three gold arrows chasing toward the door.
    {
        Sign s;
        s.transform = at(6.6f, 4.6f);
        s.backing = Backing::Raceway;
        s.backingColor = glm::vec3(0.25f, 0.25f, 0.24f);
        write(s, "MOTEL", Lettering::Block, 0.9f, Gas::Neon, 0.0f, 0.0f);
        Sign v;
        v.transform = at(6.9f, 3.3f);
        Words no = write(v, "NO", Lettering::Block, 0.38f, Gas::Neon, -1.45f, 0.0f, 5);
        setState(v, no, State::Failing);
        write(v, "VACANCY", Lettering::Block, 0.38f, Gas::Argon, 0.55f, 0.0f);
        for (uint32_t k = 0; k < 3; ++k) {
            shape(v, arrow(0.6f), Gas::Gold, -1.2f + float(k) * 0.85f, -0.75f, 2 + k);
            v.blink.push_back({2 + k, 0.9f, 0.34f, float(k) * 0.3f});
        }
        always(s);
        always(v);
        signs.add(s, kNeonDemoKey);
        signs.add(v, kNeonDemoKey);
    }

    // Liquors: argon blue capitals, the Q flickering on a loose electrode.
    {
        Sign s;
        s.transform = at(-6.4f, 1.6f);
        s.backing = Backing::Raceway;
        s.backingColor = glm::vec3(0.2f, 0.2f, 0.21f);
        float w = 0.0f;
        strokeText("LIQUORS", Lettering::Block, 0.55f, &w);
        float cx = -w * 0.5f;
        const std::string word = "LIQUORS";
        for (size_t k = 0; k < word.size(); ++k) {
            float cw = 0.0f;
            strokeText(word.substr(k, 1), Lettering::Block, 0.55f, &cw);
            Words letter = write(s, word.substr(k, 1), Lettering::Block, 0.55f, Gas::IceBlue, cx + cw * 0.5f, 0.0f);
            if (word[k] == 'Q')
                setState(s, letter, State::Flicker);
            cx += cw;
        }
        always(s);
        signs.add(s, kNeonDemoKey);
    }

    // Diner: turquoise script in a white box, a buzzing white "EAT" above.
    {
        Sign s;
        s.transform = at(6.4f, 1.5f);
        s.backing = Backing::Box;
        s.backingColor = glm::vec3(0.03f, 0.035f, 0.05f);
        s.backingSize = {3.2f, 1.3f};
        write(s, "Diner", Lettering::Script, 0.8f, Gas::Turquoise, 0.0f, 0.0f);
        always(s);
        signs.add(s, kNeonDemoKey);
        Sign e;
        e.transform = at(6.4f, 2.7f);
        Words eat = write(e, "EAT", Lettering::Block, 0.45f, Gas::White, 0.0f, 0.0f);
        setState(e, eat, State::Buzz);
        always(e);
        signs.add(e, kNeonDemoKey);
    }

    // Pawn: gold, the W long dead; a purple black-light "Bar" in the window next to it.
    {
        Sign s;
        s.transform = at(0.0f, 3.9f);
        s.backing = Backing::Wall;
        s.backingColor = glm::vec3(0.02f, 0.02f, 0.05f);
        const std::string word = "PAWN";
        float cx = -1.1f;
        for (char c : word) {
            float cw = 0.0f;
            strokeText(std::string(1, c), Lettering::Block, 0.7f, &cw);
            Words letter = write(s, std::string(1, c), Lettering::Block, 0.7f, Gas::Gold, cx + cw * 0.5f, 0.0f);
            if (c == 'W')
                setState(s, letter, State::Dead);
            cx += cw;
        }
        always(s);
        signs.add(s, kNeonDemoKey);
        Sign b;
        b.transform = at(0.0f, 1.9f);
        write(b, "Bar", Lettering::Script, 0.9f, Gas::Purple, -0.4f, 0.0f);
        shape(b, star(0.5f), Gas::Uv, 1.0f, 0.15f);
        always(b);
        signs.add(b, kNeonDemoKey);
    }
}

} // namespace sandbox
