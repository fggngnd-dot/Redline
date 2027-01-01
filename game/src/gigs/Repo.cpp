#include "gigs/Repo.h"

#include "CarModels.h"
#include "Simulation.h"
#include "gigs/Bounty.h"

#include <redline/Renderer.h>
#include <redline/Textures.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sandbox::gigs {

using redline::Rgba;
using redline::TextAlign;

namespace {

// Parody lenders (the kind that write loans for people the banks turn down).
const char* const kLenders[] = {"Lakeside Auto Finance", "Second Chance Last Chance Motors",
                                "Lakefront Title & Payday",          "Westward Ho Auto Credit",
                                "Buy Here Pay Here Auto Sales",      "Prairie State Subprime Lending"};

// What turns up inside (logged on the condition report and given back).
const char* const kItems[] = {"a baby seat",           "a gym bag",          "a bowling ball",   "forty scratch-off tickets",
                              "a set of golf clubs",   "a kid's science fair volcano", "two pounds of jerky",
                              "a wedding album",       "a box of bootleg DVDs", "a pet lizard in a carrier",
                              "a guitar",              "a stack of unpaid parking tickets", "a cooler of bait",
                              "a framed photo of the car itself"};

const char* const kNotes[] = {"Lender says they stopped answering in March. Ask nicely once.",
                              "Owner works nights. Car sleeps in the driveway till noon.",
                              "Third order on this one. Last agent got chased off with a rake.",
                              "Says they paid. They didn't. Lender has the bank statements.",
                              "Has a dog. Big one. Bring jerky.",
                              "Nice enough. Lost the job in the spring. Do it quiet and do it at night."};

std::string money(int d)
{
    std::string n = std::to_string(std::abs(d));
    for (int i = int(n.size()) - 3; i > 0; i -= 3)
        n.insert(size_t(i), ",");
    return (d < 0 ? "-$" : "$") + n;
}

std::string clip(redline::OverlayCanvas& c, std::string text, float width, float px)
{
    if (c.textWidth(text, px) <= width)
        return text;
    while (!text.empty() && c.textWidth(text + "...", px) > width)
        text.pop_back();
    return text + "...";
}

} // namespace

// What a finance company repossesses and a rollback carries: cars, SUVs, pickups and vans. Not an airport tug,
// a motorhome, a caravan or a work truck (an RV on the rollback's deck, or a baggage cart, makes no repo order).
static bool repoKind(VehicleClass c)
{
    switch (c) {
    case VehicleClass::Compact: case VehicleClass::Sedan: case VehicleClass::Sports: case VehicleClass::Muscle:
    case VehicleClass::Supercar: case VehicleClass::Classic: case VehicleClass::Luxury: case VehicleClass::OffRoad:
    case VehicleClass::Pickup: case VehicleClass::Van:
        return true;
    default:
        return false;
    }
}

bool RepoBoard::roll(story::MissionSystem& missions, Simulation& sim, RepoOrder& o)
{
    o = RepoOrder();
    if (!missions.preview(sim, "repo", o.run))
        return false;
    const story::Marker* home = o.run.marker("home");
    const story::Marker* work = o.run.marker("work");
    if (!home || !work)
        return false;
    auto pick = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(m_rng); };
    // The car: an everyday civilian car (no liveries, nothing heavy).
    std::vector<int> civilian;
    for (int i = 0; i < int(carCatalogue().size()) && i < int(sim.carModels().size()); ++i)
        if (everydayCar(carCatalogue()[size_t(i)]) && repoKind(carCatalogue()[size_t(i)].vehicleClass) && !carCatalogue()[size_t(i)].hidden &&
            !carCatalogue()[size_t(i)].oneOff && !carCatalogue()[size_t(i)].paints.empty())
            civilian.push_back(i);
    if (civilian.empty())
        return false;
    o.id = m_nextId++;
    o.owner = o.run.name("owner");
    o.lender = kLenders[pick(0, int(std::size(kLenders)) - 1)];
    o.model = civilian[size_t(pick(0, int(civilian.size()) - 1))];
    const CarDesign& d = carCatalogue()[size_t(o.model)];
    o.paint = uint32_t(pick(0, 9999));
    o.car = "a " + colourWord(d.paints[o.paint % d.paints.size()]) + " " + d.make + " " + d.model;
    o.monthsBehind = pick(2, 7);
    o.owed = o.monthsBehind * pick(28, 61) * 10;
    o.temper = pick(1, 3);
    o.where = pick(1, 2);
    // Pay: $150-$400 a car, more for a mean owner or a car at work (daylight, witnesses).
    o.pay = std::clamp((150 + pick(0, 150) + (o.temper - 1) * 60 + (o.where == 2 ? 40 : 0)) / 10 * 10, 150, 400);
    o.home = home->name;
    o.work = work->name;
    const int a = pick(0, int(std::size(kItems)) - 1), b = (a + pick(1, int(std::size(kItems)) - 1)) % int(std::size(kItems));
    o.items = std::string(kItems[a]) + " and " + kItems[b];
    o.note = kNotes[pick(0, int(std::size(kNotes)) - 1)];

    o.run.flags["repo.file"] = o.id;
    o.run.flags["repo.model"] = o.model;
    o.run.flags["repo.paint"] = int(o.paint);
    o.run.flags["repo.pay"] = o.pay;
    o.run.flags["roll.repo.where"] = o.where;
    o.run.flags["roll.repo.temper"] = o.temper;
    o.run.words["car"] = o.car;
    o.run.words["lender"] = o.lender;
    o.run.words["owed"] = money(o.owed);
    o.run.words["items"] = o.items;
    o.run.words["months"] = std::to_string(o.monthsBehind);
    return true;
}

void RepoBoard::refresh(story::MissionSystem& missions, Simulation& sim)
{
    for (int tries = 0; int(m_orders.size()) < kOrders && tries < kOrders * 3; ++tries) {
        RepoOrder o;
        if (roll(missions, sim, o))
            m_orders.push_back(std::move(o));
    }
}

bool RepoBoard::take(int index, RepoOrder& out)
{
    if (index < 0 || index >= int(m_orders.size()))
        return false;
    out = std::move(m_orders[size_t(index)]);
    m_orders.erase(m_orders.begin() + index);
    return true;
}

void RepoView::load()
{
    m_ready = m_canvas.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
    m_canvas.addFont(redline::assetPath("fonts/barlow/Barlow-SemiBold.ttf"), {24.0f, 44.0f});
}

RepoView::Result RepoView::handle(const Input& in, const RepoBoard& board)
{
    if (!m_open)
        return Result::None;
    const int n = int(board.orders().size());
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

void RepoView::draw(redline::Renderer& renderer, glm::ivec2 size, float uiScale, const RepoBoard& board, int repos, float dt)
{
    if (!m_open || !m_ready || size.x <= 0)
        return;
    m_age += dt;
    m_canvas.append(renderer.overlay);
    redline::OverlayCanvas& c = m_canvas;
    const float s = float(size.y) / 1080.0f * uiScale;
    const float fade = std::min(1.0f, m_age * 8.0f);
    c.rect({0.0f, 0.0f}, glm::vec2(size), Rgba{0.02f, 0.02f, 0.03f, 0.72f * fade});
    // A clipboard: brown board, steel clip, white order sheets.
    const float W = 1100.0f * s, H = 880.0f * s;
    const glm::vec2 at{(float(size.x) - W) * 0.5f, (float(size.y) - H) * 0.5f};
    c.rect(at, {W, H}, Rgba{0.42f, 0.30f, 0.18f, fade});
    c.rect({at.x + W * 0.5f - 110.0f * s, at.y - 14.0f * s}, {220.0f * s, 46.0f * s}, Rgba{0.62f, 0.64f, 0.66f, fade});
    c.rect({at.x + W * 0.5f - 90.0f * s, at.y - 4.0f * s}, {180.0f * s, 16.0f * s}, Rgba{0.42f, 0.44f, 0.46f, fade});
    const glm::vec2 pAt = at + glm::vec2(30.0f * s, 50.0f * s);
    const glm::vec2 ps{W - 60.0f * s, H - 80.0f * s};
    c.rect(pAt, ps, Rgba{0.97f, 0.97f, 0.95f, fade});
    const Rgba ink{0.10f, 0.10f, 0.12f, fade}, soft{0.40f, 0.40f, 0.44f, fade}, brand{0.85f, 0.42f, 0.05f, fade};
    c.setFont(0);
    c.text("HOOK & CROOK RECOVERY", {pAt.x + 30.0f * s, pAt.y + 52.0f * s}, 44.0f * s, ink);
    c.text("REPO ORDERS  /  CARS BROUGHT IN: " + std::to_string(repos), {pAt.x + ps.x - 30.0f * s, pAt.y + 52.0f * s},
           20.0f * s, soft, TextAlign::Right);
    c.rect({pAt.x + 30.0f * s, pAt.y + 66.0f * s}, {ps.x - 60.0f * s, 3.0f * s}, brand);
    const auto& orders = board.orders();
    float y = pAt.y + 90.0f * s;
    if (orders.empty()) {
        c.setFont(1);
        c.text("No orders. Dot says the lenders are slow this week.", {pAt.x + 30.0f * s, y + 30.0f * s}, 22.0f * s, ink);
    }
    for (int i = 0; i < int(orders.size()); ++i) {
        const RepoOrder& o = orders[size_t(i)];
        const bool sel = i == m_pick;
        const float h = sel ? 250.0f * s : 74.0f * s;
        const glm::vec2 rAt{pAt.x + 24.0f * s, y};
        const glm::vec2 rs{ps.x - 48.0f * s, h};
        c.rect(rAt, rs, sel ? Rgba{1.0f, 0.95f, 0.82f, fade} : Rgba{0.93f, 0.93f, 0.91f, fade});
        if (sel)
            c.rect(rAt, {6.0f * s, h}, brand);
        c.setFont(0);
        c.text(clip(c, o.car, rs.x * 0.6f, 30.0f * s), {rAt.x + 22.0f * s, rAt.y + 38.0f * s}, 30.0f * s, ink);
        c.text(money(o.pay), {rAt.x + rs.x - 20.0f * s, rAt.y + 38.0f * s}, 30.0f * s, Rgba{0.10f, 0.45f, 0.18f, fade},
               TextAlign::Right);
        c.setFont(1);
        c.text(clip(c, o.owner + "  /  " + std::to_string(o.monthsBehind) + " months behind  /  " + o.lender, rs.x - 140.0f * s,
                    16.0f * s),
               {rAt.x + 22.0f * s, rAt.y + 62.0f * s}, 16.0f * s, soft);
        if (sel) {
            float ty = rAt.y + 98.0f * s;
            auto row = [&](const std::string& k, const std::string& v) {
                c.text(k, {rAt.x + 22.0f * s, ty}, 16.0f * s, soft);
                c.text(clip(c, v, rs.x - 210.0f * s, 18.0f * s), {rAt.x + 180.0f * s, ty}, 18.0f * s, ink);
                ty += 27.0f * s;
            };
            row("Past due", money(o.owed));
            row("Home", o.home);
            row("Work", o.work);
            row("Owner", o.temper >= 3 ? "Hostile. Has threatened agents." : o.temper == 2 ? "Argues. May call friends."
                                                                                    : "Usually lets it go.");
            row("Dispatch", o.note);
        }
        y += h + 12.0f * s;
    }
    c.setFont(1);
    c.text("If the owner objects, that's a breach of the peace: leave and come back, or don't. Your call, your record.",
           {pAt.x + ps.x * 0.5f, pAt.y + ps.y - 50.0f * s}, 16.0f * s, soft, TextAlign::Center);
    c.setFont(0);
    c.text("ARROWS PICK    ENTER TAKE THE ORDER    BACKSPACE WALK AWAY", {pAt.x + ps.x * 0.5f, pAt.y + ps.y - 18.0f * s},
           20.0f * s, ink, TextAlign::Center);
}

} // namespace sandbox::gigs
