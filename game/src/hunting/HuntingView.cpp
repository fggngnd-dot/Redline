#include "HuntingView.h"

#include "Simulation.h"
#include "combat/Combat.h"
#include "wild/WildCountry.h"
#include "wildlife/Species.h"

#include <redline/Log.h>
#include <redline/Textures.h>
#include <redline/Window.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>

namespace sandbox::hunting {

using redline::Rgba;
using redline::TextAlign;

namespace {

constexpr float kPi = 3.14159265f;
const Rgba kAccent{0.86f, 0.13f, 0.16f, 1.0f};
const Rgba kHunter{0.95f, 0.78f, 0.35f, 1.0f}; // the hunter's eye gold

float bearing(glm::vec2 from, glm::vec2 to)
{
    const glm::vec2 d = to - from;
    return std::atan2(d.x, -d.y); // 0 = north (-Z), + = east
}

} // namespace

void HuntingView::loadHud()
{
    m_ready = m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
}

HuntingInput HuntingView::readInput(const redline::Window& window, const Hunting& hunting, bool onFoot)
{
    using redline::Key;
    HuntingInput in;
    if (!onFoot)
        return in;
    in.interact = window.wasKeyPressed(Key::E);
    in.interactHeld = window.isKeyDown(Key::E);
    in.sense = window.isKeyDown(Key::C);
    if (hunting.storeOpen()) {
        const Key numbers[] = {Key::Num1, Key::Num2, Key::Num3, Key::Num4, Key::Num5, Key::Num6, Key::Num7, Key::Num8, Key::Num9};
        for (int i = 0; i < 9; ++i)
            if (window.wasKeyPressed(numbers[i]))
                in.menuPick = i;
        in.menuClose = window.wasKeyPressed(Key::Backspace);
    }
    return in;
}

void HuntingView::drawHud(redline::Renderer& renderer, glm::ivec2 size, const Simulation& sim, float cameraYaw,
                          const glm::mat4& viewProj, bool scoped, bool flying)
{
    m_hud.append(renderer.overlay);
    if (flying || size.y <= 0)
        return;
    const Hunting& h = sim.hunting();
    const wildlife::WildlifeSystem& wl = sim.wildlife();
    const float s = float(size.y) / 1080.0f;
    const glm::vec2 screen(float(size.x), float(size.y));
    const glm::vec2 centre = screen * 0.5f;
    const glm::vec3 me = sim.player().feet();
    const glm::vec2 me2(me.x, me.z);
    const combat::WeaponId weapon = sim.combat().current();
    const bool huntingGun = weapon == combat::WeaponId::HuntingRifle || weapon == combat::WeaponId::Bow;

    // --- The scope: black all round a circle, a duplex reticle ---
    if (scoped) {
        const float r = screen.y * 0.47f;
        m_hud.arc(centre, r, glm::length(screen), 0.0f, 2.0f * kPi, Rgba::black(), 96);
        m_hud.arc(centre, r - 18.0f * s, r, 0.0f, 2.0f * kPi, Rgba::black(0.55f), 96);
        const Rgba ink = Rgba::black(0.92f);
        const float thin = std::max(1.0f, 1.4f * s), thick = 5.0f * s, inner = r * 0.22f;
        const glm::vec2 dirs[4] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (const glm::vec2& d : dirs) {
            m_hud.line(centre + d * inner, centre + d * r, thick, ink);
            m_hud.line(centre, centre + d * inner, thin, ink);
        }
        m_hud.disc(centre, 1.8f * s, kAccent); // an illuminated centre dot
    }

    // --- The date and the seasons, top right under the main HUD's cash (health and cash are hud/Hud.h's) ---
    {
        const float top = sim.services().wanted().active() ? 236.0f : 150.0f; // below what the police know
        // The date and the seasons under it.
        const GameDate d = h.date();
        char date[64];
        std::snprintf(date, sizeof date, "%s %d%s", d.monthName(), d.dayOfMonth(), h.licence() ? "  -  licensed" : "");
        if (showDate)
            m_hud.shadowedText(date, {screen.x - 42.0f * s, top * s}, 22.0f * s, Rgba::white(0.85f), TextAlign::Right);
        if (huntingGun || h.senseOn())
            m_hud.shadowedText(h.seasonsToday(), {screen.x - 42.0f * s, (top + 24.0f) * s}, 18.0f * s, Rgba::white(0.7f),
                               TextAlign::Right);
        if (!h.pelts().empty()) {
            char pelts[48];
            std::snprintf(pelts, sizeof pelts, "%d pelts ($%d)", int(h.pelts().size()), h.peltsValue());
            m_hud.shadowedText(pelts, {screen.x - 42.0f * s, (top + 48.0f) * s}, 20.0f * s, kHunter, TextAlign::Right);
        }
    }

    // --- Fishing (W8): the cast's power, then the fight: line tension against the break,
    // the drag's setting, the fish's fight left, and how much line is out ---
    {
        const Fishing& f = h.fishing();
        const glm::vec2 base(centre.x, screen.y - 210.0f * s);
        const float bw = 360.0f * s, bh = 10.0f * s;
        auto bar = [&](float y, const char* label, float value, Rgba col, float mark) {
            const glm::vec2 p(base.x - bw * 0.5f, base.y + y);
            m_hud.shadowedText(label, p - glm::vec2(0.0f, 6.0f * s), 15.0f * s, Rgba::white(0.8f));
            m_hud.rect(p, {bw, bh}, Rgba::black(0.5f));
            m_hud.rect(p, {bw * std::clamp(value, 0.0f, 1.0f), bh}, col);
            if (mark > 0.0f)
                m_hud.rect(p + glm::vec2(bw * std::min(mark, 1.0f) - 1.0f * s, -3.0f * s), {2.0f * s, bh + 6.0f * s}, Rgba::white(0.9f));
        };
        if (f.state() == RodState::Loading)
            bar(0.0f, "CAST", f.load(), Rgba{0.95f, 0.85f, 0.45f, 0.95f}, 0.0f);
        if (f.state() == RodState::Hooked) {
            const float t = f.tension() / std::max(f.strength(), 1.0f);
            const Rgba tc = t > 0.8f ? Rgba{0.95f, 0.25f, 0.2f, 0.95f} : t > 0.5f ? Rgba{0.95f, 0.75f, 0.3f, 0.95f} : Rgba{0.5f, 0.9f, 0.5f, 0.95f};
            bar(0.0f, f.dragSinging() ? "LINE  -  DRAG RUNNING" : "LINE", t, tc, f.dragSetting() / std::max(f.strength(), 1.0f));
            bar(34.0f * s, "FISH", f.fishStamina(), Rgba{0.55f, 0.75f, 0.95f, 0.95f}, 0.0f);
            char out[32];
            std::snprintf(out, sizeof out, "%.0f M OUT", double(f.lineOut()));
            m_hud.shadowedText(out, {base.x + bw * 0.5f, base.y - 6.0f * s}, 15.0f * s, Rgba::white(0.8f), TextAlign::Right);
        }
        if (!f.creel.empty()) {
            char creel[48];
            std::snprintf(creel, sizeof creel, "%d fish in the creel ($%d)", int(f.creel.size()), f.creelValue());
            m_hud.shadowedText(creel, {screen.x - 42.0f * s, (sim.services().wanted().active() ? 308.0f : 222.0f) * s}, 20.0f * s,
                               kHunter, TextAlign::Right);
        }
    }

    // --- Out in the wild: wind and how much you give yourself away ---
    bool wildNear = huntingGun || h.senseOn();
    for (const auto& a : wl.animals())
        wildNear = wildNear || glm::distance(a->position, me) < 160.0f;
    if (wildNear) {
        const glm::vec2 c(86.0f * s, screen.y - (besideMinimap ? 410.0f : 150.0f) * s); // above the minimap and its street name
        const float r = 34.0f * s;
        m_hud.disc(c, r, Rgba::black(0.35f));
        m_hud.ring(c, r, 2.0f * s, Rgba::white(0.5f));
        const glm::vec2 wind = wl.wind();
        const float speed = glm::length(wind);
        // Where the wind blows toward, turned to the camera (up on screen = the way you look).
        const float a = bearing({0, 0}, wind) - cameraYaw;
        const glm::vec2 dir(std::sin(a), -std::cos(a));
        const glm::vec2 tip = c + dir * (r * 0.8f), tail = c - dir * (r * 0.8f);
        const glm::vec2 side(-dir.y, dir.x);
        m_hud.line(tail, tip, 3.0f * s, Rgba::white(0.9f));
        m_hud.triangle(tip + dir * 4.0f * s, tip - dir * 10.0f * s + side * 7.0f * s, tip - dir * 10.0f * s - side * 7.0f * s,
                       Rgba::white(0.9f));
        char w[32];
        std::snprintf(w, sizeof w, "WIND %.0f KM/H", double(speed * 3.6f));
        m_hud.shadowedText(w, {c.x, c.y + r + 22.0f * s}, 17.0f * s, Rgba::white(0.8f), TextAlign::Center);
        // Seen and heard meters.
        const glm::vec2 m(c.x + r + 22.0f * s, c.y - 18.0f * s);
        const float mw = 110.0f * s, mh = 6.0f * s;
        const float vals[2] = {wl.playerVisibility(), wl.playerNoise()};
        const char* labels[2] = {"SEEN", "HEARD"};
        for (int i = 0; i < 2; ++i) {
            const glm::vec2 p = m + glm::vec2(0.0f, float(i) * 30.0f * s);
            m_hud.shadowedText(labels[i], p, 15.0f * s, Rgba::white(0.75f));
            const glm::vec2 b = p + glm::vec2(0.0f, 6.0f * s);
            m_hud.rect(b, {mw, mh}, Rgba::black(0.5f));
            const float v = std::clamp(vals[i], 0.0f, 1.0f);
            m_hud.rect(b, {mw * v, mh}, v > 0.66f ? kAccent : Rgba{0.95f, 0.85f, 0.5f, 0.9f});
        }
    }

    // --- The hunter's eye: animals named where they stand, and what the tracks say ---
    if (h.senseOn()) {
        m_hud.rect({0.0f, 0.0f}, screen, Rgba{0.25f, 0.18f, 0.05f, 0.12f}); // a warm wash over the view
        for (const auto& ap : wl.animals()) {
            const wildlife::Animal& a = *ap;
            const float d = glm::distance(a.position, me);
            if (d > 140.0f)
                continue;
            const glm::vec3 head = a.bones[wildlife::Head].position + glm::vec3(0, 0.25f, 0);
            const glm::vec4 clip = viewProj * glm::vec4(head, 1.0f);
            if (clip.w <= 0.1f)
                continue;
            const glm::vec2 ndc = glm::vec2(clip) / clip.w;
            if (std::abs(ndc.x) > 1.0f || std::abs(ndc.y) > 1.0f)
                continue;
            const glm::vec2 p(centre.x + ndc.x * centre.x, centre.y - ndc.y * centre.y);
            std::string name = a.legendary >= 0 ? wildlife::legendary(a.legendary).name : wildlife::species(a.species).name;
            if (a.state == wildlife::AnimalState::Dead)
                name += a.skinned ? " (skinned)" : " (dead)";
            std::string why;
            const bool legal = h.inSeason(a.species, &why);
            const Rgba col = legal ? kHunter : Rgba{1.0f, 0.45f, 0.4f, 1.0f};
            // Above the animal (not over it): a tick down to it, the name, then the law.
            m_hud.line(p - glm::vec2(0.0f, 4.0f * s), p - glm::vec2(0.0f, 16.0f * s), 1.5f * s, col.withAlpha(0.7f));
            char sub[128];
            // How fine an animal (W7: 1-3 stars, caps what its hide fetches).
            char grade[24] = "";
            if (a.legendary < 0 && a.state != wildlife::AnimalState::Dead)
                std::snprintf(grade, sizeof grade, "  -  %d STAR%s", a.grade, a.grade == 1 ? "" : "S");
            std::snprintf(sub, sizeof sub, "%.0f M  -  %s%s", double(d), legal ? "IN SEASON" : why.c_str(), grade);
            m_hud.shadowedText(sub, p - glm::vec2(0.0f, 20.0f * s), 13.0f * s, col.withAlpha(0.8f), TextAlign::Center);
            m_hud.shadowedText(name, p - glm::vec2(0.0f, 36.0f * s), 18.0f * s, col, TextAlign::Center);
        }
        if (!h.trackReading().empty())
            m_hud.shadowedText(h.trackReading(), {centre.x, screen.y - 210.0f * s}, 26.0f * s, kHunter, TextAlign::Center);
    }

    // --- What you can do here, and the skinning bar ---
    if (!h.prompt().empty()) {
        const glm::vec2 p(centre.x, screen.y - 160.0f * s);
        const float w = m_hud.textWidth(h.prompt(), 26.0f * s) + 40.0f * s;
        m_hud.rect({p.x - w * 0.5f, p.y - 30.0f * s}, {w, 40.0f * s}, Rgba::black(0.45f));
        m_hud.shadowedText(h.prompt(), p, 26.0f * s, Rgba::white(), TextAlign::Center);
        if (h.progress() > 0.0f) {
            const float bw = 260.0f * s, bh = 6.0f * s;
            const glm::vec2 b(p.x - bw * 0.5f, p.y + 16.0f * s);
            m_hud.rect(b, {bw, bh}, Rgba::black(0.5f));
            m_hud.rect(b, {bw * h.progress(), bh}, kHunter);
        }
    }

    // --- Messages, newest at the bottom ---
    {
        float y = screen.y * 0.62f;
        const auto& msgs = h.messages();
        for (auto it = msgs.rbegin(); it != msgs.rend(); ++it) {
            const float age = h.now() - it->time;
            const float a = std::clamp(9.0f - age, 0.0f, 1.0f);
            m_hud.shadowedText(it->text, {46.0f * s, y}, (it->important ? 25.0f : 21.0f) * s,
                               (it->important ? kHunter : Rgba::white(0.9f)).withAlpha(a));
            y -= 30.0f * s;
        }
    }

    // --- The warden ---
    if (h.wardenHeat() > 0.0f) {
        char t[96];
        std::snprintf(t, sizeof t, "GAME WARDEN SEARCHING  %d:%02d", int(h.wardenHeat()) / 60, int(h.wardenHeat()) % 60);
        m_hud.shadowedText(t, {centre.x, 96.0f * s}, 26.0f * s, kAccent, TextAlign::Center);
    }

    // --- The counter at Ironback Outdoor ---
    if (h.storeOpen()) {
        const auto& items = h.storeItems();
        const float w = 560.0f * s, rowH = 52.0f * s;
        const float top = centre.y - (float(items.size()) * rowH + 90.0f * s) * 0.5f;
        const float left = screen.x - w - 60.0f * s;
        m_hud.rect({left, top}, {w, float(items.size()) * rowH + 90.0f * s}, Rgba{0.07f, 0.06f, 0.04f, 0.82f});
        m_hud.rect({left, top}, {w, 4.0f * s}, Rgba{0.35f, 0.55f, 0.25f, 1.0f});
        m_hud.shadowedText("IRONBACK OUTDOOR WORLD", {left + 22.0f * s, top + 44.0f * s}, 32.0f * s,
                           Rgba{0.75f, 0.92f, 0.6f, 1.0f});
        const combat::Combat& c = sim.combat();
        for (size_t i = 0; i < items.size(); ++i) {
            const StoreItem& it = items[i];
            const float y = top + 90.0f * s + float(i) * rowH;
            int price = it.price;
            std::string name = it.name;
            std::string blurb = it.blurb;
            bool dim = false;
            switch (i) {
            case 0: {
                // Pelts you carry, and whole carcasses out front (W7).
                const Hunting::CarcassOffer& co = h.carcassOffer();
                const size_t fish = h.fishing().creel.size();
                price = h.peltsValue() + co.value + h.fishing().creelValue();
                name = co.count > 0 || fish > 0 ? "Sell your take" : name;
                std::string what;
                if (!h.pelts().empty())
                    what = std::to_string(h.pelts().size()) + (h.pelts().size() == 1 ? " pelt" : " pelts");
                if (co.count > 0)
                    what += (what.empty() ? "" : ", ") + std::to_string(co.count) + (co.count == 1 ? " whole carcass" : " whole carcasses");
                if (fish > 0)
                    what += (what.empty() ? "" : ", ") + std::to_string(fish) + " fish";
                blurb = what.empty() ? "Nothing to sell" : what + "; poached go half price";
                dim = h.pelts().empty() && co.count == 0 && fish == 0;
                break;
            }
            case 1: dim = h.licence(); break;
            case 2: dim = c.owned(combat::WeaponId::HuntingRifle); break;
            case 3: dim = !c.owned(combat::WeaponId::HuntingRifle); break;
            case 4: dim = c.owned(combat::WeaponId::Bow); break;
            case 5: dim = !c.owned(combat::WeaponId::Bow); break;
            case 7:
                price = h.fine();
                dim = h.fine() <= 0;
                break;
            case 8: dim = h.fishing().owned; break;
            default: break;
            }
            const float a = dim ? 0.45f : 1.0f;
            char key[16];
            std::snprintf(key, sizeof key, "%d", int(i) + 1);
            m_hud.rect({left + 20.0f * s, y - 2.0f * s}, {30.0f * s, 30.0f * s}, Rgba::white(0.12f * a));
            m_hud.text(key, {left + 35.0f * s, y + 22.0f * s}, 24.0f * s, Rgba::white(a), TextAlign::Center);
            m_hud.text(name, {left + 64.0f * s, y + 14.0f * s}, 24.0f * s, Rgba::white(a));
            m_hud.text(blurb, {left + 64.0f * s, y + 34.0f * s}, 15.0f * s, Rgba::white(0.6f * a));
            if (price > 0 || i == 0) {
                char p[24];
                std::snprintf(p, sizeof p, i == 0 ? "+$%d" : "$%d", price);
                m_hud.text(p, {left + w - 22.0f * s, y + 22.0f * s}, 26.0f * s,
                           (i == 0 ? Rgba{0.6f, 0.9f, 0.55f, 1.0f} : Rgba::white()).withAlpha(a), TextAlign::Right);
            } else if (i == 6) {
                m_hud.text("FREE", {left + w - 22.0f * s, y + 22.0f * s}, 22.0f * s, Rgba::white(0.7f * a), TextAlign::Right);
            }
        }
        // Earl's price board (W7): what a hide fetches by grade, and the meat on top when you
        // bring the animal in whole and fresh (more if it's been field dressed).
        std::vector<wildlife::SpeciesId> board;
        for (int k = 0; k < wildlife::kSpeciesCount; ++k) {
            const wildlife::SpeciesInfo& sp = wildlife::species(wildlife::SpeciesId(k));
            if (!sp.exotic && sp.gameClass >= 1 && sp.peltValue >= 20)
                board.push_back(wildlife::SpeciesId(k));
        }
        std::sort(board.begin(), board.end(), [](wildlife::SpeciesId x, wildlife::SpeciesId y) {
            return wildlife::species(x).peltValue > wildlife::species(y).peltValue;
        });
        if (board.size() > 16)
            board.resize(16);
        const float bw = 470.0f * s, bRow = 25.0f * s;
        const float bh = float(board.size()) * bRow + 104.0f * s;
        const float bl = left - bw - 18.0f * s, bt = centre.y - bh * 0.5f;
        m_hud.rect({bl, bt}, {bw, bh}, Rgba{0.10f, 0.08f, 0.05f, 0.82f});
        m_hud.rect({bl, bt}, {bw, 4.0f * s}, Rgba{0.55f, 0.42f, 0.22f, 1.0f});
        m_hud.shadowedText("EARL'S PRICES", {bl + 18.0f * s, bt + 36.0f * s}, 26.0f * s, Rgba{0.95f, 0.85f, 0.6f, 1.0f});
        const float c3 = bl + bw - 222.0f * s, c2 = bl + bw - 154.0f * s, c1 = bl + bw - 86.0f * s, cm = bl + bw - 18.0f * s;
        const float hy = bt + 64.0f * s;
        const Rgba head = Rgba::white(0.55f);
        m_hud.text("3 STAR HIDE", {c3, hy}, 14.0f * s, head, TextAlign::Right);
        m_hud.text("2 STAR", {c2, hy}, 14.0f * s, head, TextAlign::Right);
        m_hud.text("1 STAR", {c1, hy}, 14.0f * s, head, TextAlign::Right);
        m_hud.text("WHOLE: MEAT", {cm, hy}, 14.0f * s, head, TextAlign::Right);
        for (size_t k = 0; k < board.size(); ++k) {
            const wildlife::SpeciesInfo& sp = wildlife::species(board[k]);
            const float y = hy + 26.0f * s + float(k) * bRow;
            if (k % 2 == 0)
                m_hud.rect({bl + 10.0f * s, y - 18.0f * s}, {bw - 20.0f * s, bRow}, Rgba::white(0.04f));
            m_hud.text(sp.name, {bl + 18.0f * s, y}, 17.0f * s, Rgba::white(0.9f));
            char v[16];
            const float mult[3] = {1.0f, 0.6f, 0.25f};
            const float col[3] = {c3, c2, c1};
            for (int g = 0; g < 3; ++g) {
                std::snprintf(v, sizeof v, "$%d", int(std::lround(float(sp.peltValue) * mult[g])));
                m_hud.text(v, {col[g], y}, 17.0f * s, g == 0 ? Rgba{0.6f, 0.9f, 0.55f, 1.0f} : Rgba::white(0.8f), TextAlign::Right);
            }
            std::snprintf(v, sizeof v, "$%d", sp.meatValue);
            m_hud.text(v, {cm, y}, 17.0f * s, Rgba{0.95f, 0.75f, 0.55f, 1.0f}, TextAlign::Right);
        }
        m_hud.text("Whole and fresh, the meat comes too: dressed pays 15% more", {bl + 18.0f * s, bt + bh - 14.0f * s}, 13.0f * s,
                   Rgba::white(0.5f));
    }
    (void)m_ready;
}

void HuntingView::compassMarks(const Simulation& sim, std::vector<hud::CompassMark>& out) const
{
    const Hunting& h = sim.hunting();
    const wild::WildCountry& wc = wild::wildCountry(sim.world());
    if (const wild::Poi* store = wc.find(wild::PoiKind::OutdoorStore))
        out.push_back({store->position, Rgba{0.6f, 0.9f, 0.55f, 1.0f}, "IRONBACK OUTDOOR", 4000.0f});
    for (int i = 0; i < wildlife::kLegendaryCount; ++i)
        if (h.legendaryKnown(i) && !h.legendaryTaken(i)) {
            const glm::vec3 area = h.legendaryArea(i);
            out.push_back({{area.x, area.z}, kAccent, wildlife::legendary(i).name, 20000.0f});
        }
}

} // namespace sandbox::hunting
