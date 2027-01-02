#include "gigs/Bounty.h"

#include "Pedestrians.h"
#include "Simulation.h"

#include <redline/Renderer.h>
#include <redline/Textures.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sandbox::gigs {

using redline::Rgba;
using redline::TextAlign;

const std::vector<Charge>& charges()
{
    // Bonds: the ranges Cook County set for these before 2023, rounded.
    static const std::vector<Charge> c = {
        {"Retail theft", 1500, 5000, 1, "Shoplifting. Steaks, mostly. Who steals steaks?"},
        {"Driving under the influence", 2500, 10000, 1, "Third DUI. Don't let 'em drive you anywhere."},
        {"Unpaid child support", 2000, 8000, 1, "Owes more to the kids than to me. Almost."},
        {"Possession with intent", 5000, 20000, 2, "Sells a little of everything. Friends in low places."},
        {"Motor vehicle theft", 5000, 25000, 2, "Steals cars for a living. Check every car on the block."},
        {"Check fraud", 10000, 30000, 1, "Paper hanger. Talks nice. Don't believe a word."},
        {"Residential burglary", 10000, 40000, 2, "Goes in windows. Knows how to go out them too."},
        {"Aggravated battery", 20000, 75000, 3, "Put a bouncer in the hospital. With a stool."},
        {"Arson", 25000, 100000, 2, "Burned down his own laundromat. For the insurance. Twice."},
        {"Armed robbery", 50000, 150000, 3, "Held up a currency exchange with a sawed-off. Carries."},
        {"Witness intimidation", 30000, 90000, 3, "Leaned on the wrong witness. Runs with a crew."},
    };
    return c;
}

namespace {

const char* const kMakes[] = {"Vantage sedan", "Bressa hatchback", "Kodiak pickup", "Mirelle coupe", "Stratos wagon",
                              "Halverson minivan", "Corvane SUV", "Duke Royale"};
const char* const kCarColours[] = {"grey", "black", "white", "maroon", "silver", "dark blue", "green", "gold"};

// A colour's everyday name (the look's colours are sRGB-ish 0..1).
std::string colourName(glm::vec3 c)
{
    const float mx = std::max({c.r, c.g, c.b}), mn = std::min({c.r, c.g, c.b});
    const float sat = mx > 0.0f ? (mx - mn) / mx : 0.0f;
    if (mx < 0.16f)
        return "black";
    if (sat < 0.18f)
        return mx > 0.78f ? "white" : mx > 0.45f ? "grey" : "charcoal";
    float h = 0.0f;
    if (mx == c.r)
        h = std::fmod((c.g - c.b) / (mx - mn), 6.0f);
    else if (mx == c.g)
        h = (c.b - c.r) / (mx - mn) + 2.0f;
    else
        h = (c.r - c.g) / (mx - mn) + 4.0f;
    h *= 60.0f;
    if (h < 0.0f)
        h += 360.0f;
    const bool dark = mx < 0.42f;
    if (h < 18.0f || h >= 340.0f)
        return dark ? "maroon" : "red";
    if (h < 42.0f)
        return dark ? "brown" : sat < 0.5f ? "tan" : "orange";
    if (h < 68.0f)
        return dark ? "olive" : "yellow";
    if (h < 160.0f)
        return dark ? "dark green" : "green";
    if (h < 200.0f)
        return "teal";
    if (h < 255.0f)
        return dark ? "navy" : "blue";
    if (h < 300.0f)
        return "purple";
    return "pink";
}

std::string money(int d)
{
    std::string n = std::to_string(std::abs(d));
    for (int i = int(n.size()) - 3; i > 0; i -= 3)
        n.insert(size_t(i), ",");
    return (d < 0 ? "-$" : "$") + n;
}

// Hair has its own words: black, brown, auburn, blond, grey...
std::string hairName(glm::vec3 c)
{
    const float mx = std::max({c.r, c.g, c.b}), mn = std::min({c.r, c.g, c.b});
    const float sat = mx > 0.0f ? (mx - mn) / mx : 0.0f;
    if (mx < 0.10f)
        return "black";
    if (sat < 0.15f)
        return mx > 0.6f ? "white" : mx > 0.3f ? "grey" : "black";
    if (mx < 0.22f)
        return "dark brown";
    if (c.r > c.g * 1.6f && mx > 0.3f)
        return mx > 0.5f ? "red" : "auburn";
    if (mx > 0.55f)
        return "blond";
    return mx > 0.36f ? "light brown" : "brown";
}

Rgba rgb(glm::vec3 c, float a = 1.0f) { return {c.r, c.g, c.b, a}; }

std::string clip(redline::OverlayCanvas& c, std::string text, float width, float px)
{
    if (c.textWidth(text, px) <= width)
        return text;
    while (!text.empty() && c.textWidth(text + "...", px) > width)
        text.pop_back();
    return text + "...";
}

// The words of a run's text: {home} etc. filled from the file.
std::string fillFile(const SkipFile& f, std::string s)
{
    auto rep = [&](const std::string& k, const std::string& v) {
        for (size_t at; (at = s.find(k)) != std::string::npos;)
            s.replace(at, k.size(), v);
    };
    rep("{home}", f.home);
    rep("{work}", f.work);
    rep("{hangout}", f.hangout);
    return s;
}

} // namespace

std::string colourWord(glm::vec3 srgb) { return colourName(srgb); }

std::string describeLook(int look)
{
    const auto& looks = pedLooks();
    if (look < 0 || size_t(look) >= looks.size())
        return "";
    const CharacterLook& l = looks[size_t(look)].look;
    const PedLook& who = looks[size_t(look)];
    std::string hair = l.hairLength < 0.15f ? "short" : l.hairLength < 0.55f ? "medium-length" : "long";
    std::string out = hair + " " + hairName(l.hair) + " hair";
    if (looks[size_t(look)].older)
        out += ", older";
    if (!who.top.empty() || !who.legs.empty()) { // a sculpted person: their own garments by name
        auto noun = [](const std::string& g) -> std::string {
            if (g == "crew") return "T-shirt";
            if (g == "polo") return "polo shirt";
            if (g == "plaidg" || g == "plaidb" || g == "flannel") return "plaid shirt";
            if (g == "chinos") return "chinos";
            return g; // coat, cardigan, hoodie, sweater, shirt, blouse, jeans, shorts, skirt
        };
        const bool pair = who.legs == "jeans" || who.legs == "chinos" || who.legs == "shorts";
        if (!who.over.empty())
            out += ", a " + colourName(l.jacket) + " " + noun(who.over) + " over a " + colourName(l.shirt) + " " + noun(who.top);
        else if (!who.top.empty())
            out += ", a " + colourName(l.shirt) + " " + noun(who.top);
        if (!who.legs.empty())
            out += std::string(", ") + (pair ? "" : "a ") + colourName(l.pants) + " " + noun(who.legs);
        return out;
    }
    if (l.wearsJacket)
        out += ", a " + colourName(l.jacket) + " jacket over a " + colourName(l.shirt) + " top";
    else
        out += ", a " + colourName(l.shirt) + (l.shortSleeves ? " T-shirt" : " long-sleeved top");
    out += l.shorts ? ", shorts" : l.denim ? ", jeans" : ", " + colourName(l.pants) + " trousers";
    return out;
}

bool BountyBoard::roll(story::MissionSystem& missions, Simulation& sim, int day, SkipFile& f)
{
    f = SkipFile();
    if (!missions.preview(sim, "bail_skip", f.run))
        return false;
    const story::Marker* home = f.run.marker("home");
    const story::Marker* work = f.run.marker("work");
    const story::Marker* hang = f.run.marker("hangout");
    if (!home || !work || !hang)
        return false;
    auto pick = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(m_rng); };
    f.id = m_nextId++;
    f.name = f.run.name("skip");
    const int voice = f.run.voices.count("skip") ? f.run.voices.at("skip") : 0;
    f.female = voice == 2 || voice == 3 || voice == 6;
    f.age = voice == 5 ? pick(56, 71) : pick(19, 48);
    // The photo: an everyday look that fits the name and voice.
    std::vector<int> fits;
    const int civilians = std::min<int>(kCivilianLooks, int(pedLooks().size()));
    for (int i = 0; i < civilians; ++i)
        if (pedLooks()[size_t(i)].female == f.female && pedLooks()[size_t(i)].older == (voice == 5))
            fits.push_back(i);
    if (fits.empty())
        for (int i = 0; i < civilians; ++i)
            if (pedLooks()[size_t(i)].female == f.female)
                fits.push_back(i);
    f.look = fits.empty() ? 0 : fits[size_t(pick(0, int(fits.size()) - 1))];
    f.looks = describeLook(f.look);

    f.charge = pick(0, int(charges().size()) - 1);
    const Charge& ch = charges()[size_t(f.charge)];
    f.danger = ch.danger;
    f.bond = (pick(ch.bondLow, ch.bondHigh) + 250) / 500 * 500;
    const int percent = pick(10, 20);
    f.fee = f.bond * percent / 100 * (f.danger >= 3 ? 2 : 1);
    f.fee = std::clamp((f.fee + 25) / 50 * 50, 300, 15000); // (Brandt caps it: the rest is his)
    f.deadFee = std::max(100, f.fee / 5 / 50 * 50);
    // Nerve leans with the danger: dangerous skips run or fight.
    const int r = pick(1, 10);
    f.nerve = f.danger == 1 ? (r <= 5 ? 1 : r <= 9 ? 2 : 3) : f.danger == 2 ? (r <= 3 ? 1 : r <= 7 ? 2 : 3) : (r <= 1 ? 1 : r <= 4 ? 2 : 3);
    f.where = pick(1, 3);
    f.friends = f.danger >= 3 ? pick(1, 2) : 0;
    f.home = home->name;
    f.work = work->name;
    f.hangout = hang->name;
    f.car = std::string("a ") + kCarColours[pick(0, 7)] + " " + kMakes[pick(0, 7)] + ", plate KSW " + std::to_string(pick(1000, 9999));
    static const char* const kHabits[] = {
        "Works the late shift at {work}. Hasn't been in since court.",
        "Drinks at {hangout} most nights. Tips bad.",
        "Mother still lives at {home}. Calls her every Sunday.",
        "Owes the bartender at {hangout} money. He might talk.",
        "Picks up cash jobs at {work}. Paid under the table.",
        "An ex lives two doors down from {home}. Holds a grudge. Will talk.",
    };
    f.habit = fillFile(f, kHabits[pick(0, 5)]);
    f.postedDay = day;
    f.deadline = day + pick(2, 5);

    // What the mission reads.
    f.run.looks["skip"] = f.look;
    f.run.flags["roll.bail_skip.where"] = f.where; // the mission's own rolls, made ahead
    f.run.flags["roll.bail_skip.nerve"] = f.nerve;
    f.run.flags["skip.file"] = f.id;
    f.run.flags["skip.danger"] = f.danger;
    f.run.flags["skip.fee"] = f.fee;
    f.run.flags["skip.dead_fee"] = f.deadFee;
    f.run.flags["skip.friends"] = f.friends;
    f.run.words["charge"] = ch.name;
    f.run.words["bond"] = money(f.bond);
    f.run.words["fee"] = money(f.fee);
    f.run.words["car"] = f.car;
    f.run.words["note"] = ch.note;
    return true;
}

void BountyBoard::refresh(story::MissionSystem& missions, Simulation& sim, int day)
{
    m_files.erase(std::remove_if(m_files.begin(), m_files.end(), [&](const SkipFile& f) { return day > f.deadline; }),
                  m_files.end());
    for (int tries = 0; int(m_files.size()) < kFiles && tries < kFiles * 3; ++tries) {
        SkipFile f;
        if (roll(missions, sim, day, f))
            m_files.push_back(std::move(f));
    }
}

bool BountyBoard::take(int index, SkipFile& out)
{
    if (index < 0 || index >= int(m_files.size()))
        return false;
    out = std::move(m_files[size_t(index)]);
    m_files.erase(m_files.begin() + index);
    return true;
}

// ---------------------------------------------------------------- the board on screen

void BountyView::load()
{
    m_ready = m_canvas.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
    m_canvas.addFont(redline::assetPath("fonts/barlow/Barlow-SemiBold.ttf"), {24.0f, 44.0f});
}

BountyView::Result BountyView::handle(const Input& in, const BountyBoard& board)
{
    if (!m_open)
        return Result::None;
    const int n = int(board.files().size());
    if (in.back) {
        m_open = false;
        return Result::Close;
    }
    if (n == 0)
        return Result::None;
    if (in.up)
        m_pick = (m_pick + n - 1) % n;
    if (in.down)
        m_pick = (m_pick + 1) % n;
    m_pick = std::clamp(m_pick, 0, n - 1);
    if (in.take) {
        m_open = false;
        return Result::Take;
    }
    return Result::None;
}

namespace {

// A mugshot: the height chart, then the skip's head and shoulders drawn in
// their look's colours (the photo the file carries).
void mugshot(redline::OverlayCanvas& c, glm::vec2 at, glm::vec2 size, const SkipFile& f, float s)
{
    c.rect(at, size, Rgba{0.80f, 0.80f, 0.78f, 1.0f});
    for (int i = 0; i <= 8; ++i) { // the height lines behind them
        const float y = at.y + size.y * (0.08f + 0.105f * float(i));
        c.rect({at.x, y}, {size.x, 2.0f * s}, Rgba{0.25f, 0.25f, 0.27f, 0.55f});
        c.setFont(0);
        const int inches = 78 - 6 * i; // 6'6" at the top, down by half a foot
        c.text(std::to_string(inches / 12) + "'" + std::to_string(inches % 12) + "\"", {at.x + 6.0f * s, y - 3.0f * s}, 13.0f * s,
               Rgba{0.2f, 0.2f, 0.22f, 0.8f});
    }
    const auto& looks = pedLooks();
    CharacterLook l;
    if (f.look >= 0 && size_t(f.look) < looks.size())
        l = looks[size_t(f.look)].look;
    const glm::vec2 mid{at.x + size.x * 0.5f, at.y + size.y * 0.44f};
    const float head = size.x * 0.17f;
    // shoulders and chest
    const Rgba top = rgb(l.wearsJacket ? l.jacket : l.shirt);
    c.quad({mid.x - size.x * 0.40f, at.y + size.y}, {mid.x + size.x * 0.40f, at.y + size.y},
           {mid.x + size.x * 0.30f, mid.y + head * 1.55f}, {mid.x - size.x * 0.30f, mid.y + head * 1.55f}, top);
    if (l.wearsJacket) // the top under the open jacket
        c.quad({mid.x - size.x * 0.09f, at.y + size.y}, {mid.x + size.x * 0.09f, at.y + size.y},
               {mid.x + size.x * 0.07f, mid.y + head * 1.5f}, {mid.x - size.x * 0.07f, mid.y + head * 1.5f}, rgb(l.shirt));
    c.rect({mid.x - head * 0.38f, mid.y + head * 0.7f}, {head * 0.76f, head * 0.95f}, rgb(l.skin * 0.92f)); // neck
    // long hair falls behind the shoulders
    if (l.hairLength > 0.15f)
        c.rect({mid.x - head * 1.08f, mid.y - head * 0.2f}, {head * 2.16f, head * (0.9f + 1.4f * l.hairLength)}, rgb(l.hair));
    c.disc(mid, head, rgb(l.skin));
    c.arc(mid, 0.0f, head * 1.06f, 3.14159f, 6.28318f, rgb(l.hair), 24); // the hair on top
    c.rect({mid.x - head * 1.0f, mid.y - head * 0.15f}, {head * 2.0f, head * 0.18f}, rgb(l.skin)); // forehead line
    const Rgba eye{0.08f, 0.07f, 0.07f, 1.0f};
    c.disc({mid.x - head * 0.38f, mid.y + head * 0.12f}, head * 0.09f, eye);
    c.disc({mid.x + head * 0.38f, mid.y + head * 0.12f}, head * 0.09f, eye);
    c.rect({mid.x - head * 0.28f, mid.y + head * 0.55f}, {head * 0.56f, head * 0.07f}, Rgba{0.35f, 0.18f, 0.16f, 0.9f});
    // the booking placard
    const glm::vec2 pAt{mid.x - size.x * 0.27f, at.y + size.y * 0.80f};
    c.rect(pAt, {size.x * 0.54f, size.y * 0.15f}, Rgba{0.06f, 0.06f, 0.07f, 1.0f});
    c.setFont(0);
    c.text("CROOK COUNTY SHERIFF", {mid.x, pAt.y + 16.0f * s}, 13.0f * s, Rgba::white(0.9f), TextAlign::Center);
    char num[32];
    std::snprintf(num, sizeof num, "%04d-%05d", 2026, 41000 + f.id * 37);
    c.text(num, {mid.x, pAt.y + 34.0f * s}, 17.0f * s, Rgba::white(), TextAlign::Center);
}

} // namespace

void BountyView::draw(redline::Renderer& renderer, glm::ivec2 size, float uiScale, const BountyBoard& board, int cash,
                      int standing, float dt)
{
    if (!m_open || !m_ready || size.x <= 0)
        return;
    m_age += dt;
    m_canvas.append(renderer.overlay);
    redline::OverlayCanvas& c = m_canvas;
    const float s = float(size.y) / 1080.0f * uiScale;
    const float fade = std::min(1.0f, m_age * 8.0f);
    c.rect({0.0f, 0.0f}, glm::vec2(size), Rgba{0.02f, 0.02f, 0.03f, 0.72f * fade});

    const float W = std::min(1500.0f * s, float(size.x) - 80.0f * s), H = 800.0f * s;
    const glm::vec2 at{(float(size.x) - W) * 0.5f, (float(size.y) - H) * 0.5f};
    // the cork
    c.rect(at, {W, H}, Rgba{0.55f, 0.40f, 0.26f, fade});
    c.frame(at, {W, H}, 10.0f * s, Rgba{0.28f, 0.18f, 0.10f, fade});
    c.setFont(0);
    c.text("BRANDT BAIL BONDS", {at.x + 34.0f * s, at.y + 62.0f * s}, 50.0f * s, Rgba{0.12f, 0.07f, 0.04f, fade});
    c.setFont(1);
    c.text("Open 24 hours. We get you out. We get you back.", {at.x + 36.0f * s, at.y + 92.0f * s}, 18.0f * s,
           Rgba{0.15f, 0.10f, 0.06f, 0.9f * fade});
    c.setFont(0);
    c.text("CASH " + money(cash) + "    BRANDT TRUSTS YOU: " + std::to_string(standing), {at.x + W - 34.0f * s, at.y + 62.0f * s},
           24.0f * s, Rgba{0.12f, 0.07f, 0.04f, fade}, TextAlign::Right);

    const auto& files = board.files();
    const float listW = 470.0f * s;
    float y = at.y + 124.0f * s;
    if (files.empty()) {
        c.setFont(1);
        c.text("No skips today. Augie says come back tomorrow.", {at.x + 40.0f * s, y + 40.0f * s}, 22.0f * s,
               Rgba{0.1f, 0.06f, 0.03f, fade});
    }
    for (int i = 0; i < int(files.size()); ++i) {
        const SkipFile& f = files[size_t(i)];
        const bool sel = i == m_pick;
        const glm::vec2 cAt{at.x + 34.0f * s + (sel ? 14.0f * s : 0.0f), y};
        const glm::vec2 cs{listW, 128.0f * s};
        c.rect(cAt + glm::vec2(5.0f * s, 6.0f * s), cs, Rgba{0.0f, 0.0f, 0.0f, 0.35f * fade}); // shadow
        c.rect(cAt, cs, sel ? Rgba{0.98f, 0.96f, 0.88f, fade} : Rgba{0.90f, 0.88f, 0.80f, fade});
        c.disc(cAt + glm::vec2(cs.x * 0.5f, 10.0f * s), 7.0f * s, Rgba{0.80f, 0.12f, 0.10f, fade}); // the pin
        const Rgba ink{0.10f, 0.08f, 0.07f, fade};
        c.setFont(0);
        c.text(clip(c, f.name, cs.x - 150.0f * s, 34.0f * s), {cAt.x + 18.0f * s, cAt.y + 48.0f * s}, 34.0f * s, ink);
        c.text(money(f.fee), {cAt.x + cs.x - 18.0f * s, cAt.y + 48.0f * s}, 34.0f * s, Rgba{0.10f, 0.42f, 0.16f, fade},
               TextAlign::Right);
        c.setFont(1);
        c.text(clip(c, charges()[size_t(f.charge)].name, cs.x - 36.0f * s, 18.0f * s), {cAt.x + 18.0f * s, cAt.y + 78.0f * s},
               18.0f * s, Rgba{0.25f, 0.2f, 0.18f, fade});
        std::string danger = f.danger >= 3 ? "ARMED AND DANGEROUS" : f.danger == 2 ? "MAY RUN" : "LOW RISK";
        c.text(danger, {cAt.x + 18.0f * s, cAt.y + 106.0f * s}, 17.0f * s,
               f.danger >= 3 ? Rgba{0.75f, 0.10f, 0.08f, fade} : f.danger == 2 ? Rgba{0.70f, 0.42f, 0.05f, fade} : Rgba{0.25f, 0.45f, 0.25f, fade});
        c.text("Bond " + money(f.bond), {cAt.x + cs.x - 18.0f * s, cAt.y + 106.0f * s}, 17.0f * s, Rgba{0.25f, 0.2f, 0.18f, fade},
               TextAlign::Right);
        y += 146.0f * s;
    }

    // The open file.
    if (!files.empty()) {
        const SkipFile& f = files[size_t(std::clamp(m_pick, 0, int(files.size()) - 1))];
        const glm::vec2 fAt{at.x + listW + 90.0f * s, at.y + 124.0f * s};
        const glm::vec2 fs{W - listW - 124.0f * s, H - 160.0f * s};
        c.rect(fAt + glm::vec2(6.0f * s, 8.0f * s), fs, Rgba{0.0f, 0.0f, 0.0f, 0.35f * fade});
        c.rect(fAt, fs, Rgba{0.93f, 0.86f, 0.68f, fade}); // a manila folder
        c.rect(fAt + glm::vec2(fs.x * 0.06f, -22.0f * s), {fs.x * 0.24f, 24.0f * s}, Rgba{0.93f, 0.86f, 0.68f, fade}); // the tab
        const Rgba ink{0.10f, 0.08f, 0.07f, fade}, soft{0.32f, 0.27f, 0.22f, fade};
        const glm::vec2 mAt = fAt + glm::vec2(28.0f * s, 28.0f * s);
        const glm::vec2 ms{250.0f * s, 300.0f * s};
        mugshot(c, mAt, ms, f, s);
        float tx = mAt.x + ms.x + 30.0f * s, ty = mAt.y + 34.0f * s;
        const float tw = fs.x - (tx - fAt.x) - 26.0f * s;
        c.setFont(0);
        c.text("FAILURE TO APPEAR", {tx, ty}, 22.0f * s, Rgba{0.75f, 0.10f, 0.08f, fade});
        ty += 46.0f * s;
        c.text(clip(c, f.name, tw, 46.0f * s), {tx, ty}, 46.0f * s, ink);
        c.setFont(1);
        ty += 32.0f * s;
        auto row = [&](const std::string& k, const std::string& v) {
            c.text(k, {tx, ty}, 17.0f * s, soft);
            c.text(clip(c, v, tw - 120.0f * s, 18.0f * s), {tx + 120.0f * s, ty}, 18.0f * s, ink);
            ty += 28.0f * s;
        };
        row("Age", std::to_string(f.age));
        row("Charge", charges()[size_t(f.charge)].name);
        row("Bond", money(f.bond));
        row("Your fee", money(f.fee) + " alive, " + money(f.deadFee) + " dead");
        row("Deadline", f.deadline - f.postedDay <= 2 ? "2 days" : std::to_string(f.deadline - f.postedDay) + " days");
        row("Looks", f.looks);
        float by = mAt.y + ms.y + 40.0f * s;
        auto line = [&](const std::string& k, const std::string& v) {
            c.text(k, {mAt.x, by}, 17.0f * s, soft);
            c.text(clip(c, v, fs.x - 210.0f * s, 19.0f * s), {mAt.x + 170.0f * s, by}, 19.0f * s, ink);
            by += 30.0f * s;
        };
        line("Lives at", f.home);
        line("Works at", f.work);
        line("Hangs out at", f.hangout);
        line("Drives", f.car);
        line("Word is", f.habit);
        c.setFont(0);
        by += 10.0f * s;
        c.text("AUGIE:", {mAt.x, by}, 20.0f * s, Rgba{0.55f, 0.12f, 0.08f, fade});
        c.setFont(1);
        c.text(clip(c, std::string("\"") + charges()[size_t(f.charge)].note + "\"", fs.x - 140.0f * s, 19.0f * s),
               {mAt.x + 80.0f * s, by}, 19.0f * s, ink);
        if (f.danger >= 3) {
            by += 30.0f * s;
            c.text("Dangerous skip: the fee is doubled. Don't go in alone if you can help it.", {mAt.x, by}, 17.0f * s,
                   Rgba{0.75f, 0.10f, 0.08f, fade});
        }
    }
    c.setFont(0);
    c.text("ARROWS PICK    ENTER TAKE THE SKIP    BACKSPACE WALK AWAY", {at.x + W * 0.5f, at.y + H - 20.0f * s}, 20.0f * s,
           Rgba{0.12f, 0.07f, 0.04f, fade}, TextAlign::Center);
}

} // namespace sandbox::gigs
