#include "gigs/GigApps.h"

#include <redline/Textures.h>
#include <redline/Renderer.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sandbox::gigs {

using redline::Rgba;
using redline::TextAlign;

namespace {

constexpr float kPi = 3.14159265f;

Rgba hex(uint32_t c, float a = 1.0f)
{
    return {float((c >> 16) & 0xff) / 255.0f, float((c >> 8) & 0xff) / 255.0f, float(c & 0xff) / 255.0f, a};
}

void roundRect(redline::OverlayCanvas& c, glm::vec2 at, glm::vec2 size, float r, Rgba color)
{
    r = std::min(r, std::min(size.x, size.y) * 0.5f);
    c.rect(at + glm::vec2(r, 0.0f), {size.x - 2.0f * r, size.y}, color);
    c.rect(at + glm::vec2(0.0f, r), {r, size.y - 2.0f * r}, color);
    c.rect(at + glm::vec2(size.x - r, r), {r, size.y - 2.0f * r}, color);
    c.arc(at + glm::vec2(r, r), 0.0f, r, kPi, 1.5f * kPi, color, 10);
    c.arc(at + glm::vec2(size.x - r, r), 0.0f, r, 1.5f * kPi, 2.0f * kPi, color, 10);
    c.arc(at + glm::vec2(size.x - r, size.y - r), 0.0f, r, 0.0f, 0.5f * kPi, color, 10);
    c.arc(at + glm::vec2(r, size.y - r), 0.0f, r, 0.5f * kPi, kPi, color, 10);
}

std::string clip(const redline::OverlayCanvas& c, std::string text, float width, float px)
{
    if (c.textWidth(text, px) <= width)
        return text;
    while (!text.empty() && c.textWidth(text + "...", px) > width)
        text.pop_back();
    return text + "...";
}

std::string money(float d)
{
    char buf[32];
    std::snprintf(buf, sizeof buf, "$%.2f", double(d));
    return buf;
}

std::string fixed(float v, int places)
{
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.*f", places, double(v));
    return buf;
}

std::string percent(float v) { return std::to_string(int(std::lround(v * 100.0f))) + "%"; }

std::string clockText(float hour)
{
    int h = int(std::floor(hour)) % 24, m = int((hour - std::floor(hour)) * 60.0f) % 60;
    const char* ap = h < 12 ? "AM" : "PM";
    h = h % 12 == 0 ? 12 : h % 12;
    char buf[16];
    if (m == 0)
        std::snprintf(buf, sizeof buf, "%d %s", h, ap);
    else
        std::snprintf(buf, sizeof buf, "%d:%02d %s", h, m, ap);
    return buf;
}

std::string mmss(float seconds)
{
    const int t = std::max(0, int(std::ceil(seconds)));
    char buf[16];
    std::snprintf(buf, sizeof buf, "%d:%02d", t / 60, t % 60);
    return buf;
}

// Five stars, filled to `value` (0..5), drawn as discs with a ring.
void stars(redline::OverlayCanvas& c, glm::vec2 at, float r, float value, Rgba on, Rgba off)
{
    for (int i = 0; i < 5; ++i) {
        const glm::vec2 p = at + glm::vec2(float(i) * r * 2.4f, 0.0f);
        // A five-pointed star from triangles.
        auto pt = [&](int k, float rad) {
            const float a = -kPi * 0.5f + float(k) * kPi / 5.0f;
            return p + glm::vec2(std::cos(a), std::sin(a)) * rad;
        };
        const float fill = std::clamp(value - float(i), 0.0f, 1.0f);
        const Rgba col = fill >= 0.75f ? on : fill >= 0.25f ? Rgba{on.r, on.g, on.b, on.a * 0.55f} : off;
        for (int k = 0; k < 10; ++k)
            c.triangle(p, pt(k, k % 2 ? r * 0.45f : r), pt(k + 1, (k + 1) % 2 ? r * 0.45f : r), col);
    }
}

// A countdown ring: the part left in `col`.
void countdown(redline::OverlayCanvas& c, glm::vec2 centre, float r, float w, float left, Rgba col, Rgba back)
{
    c.arc(centre, r - w, r, 0.0f, 2.0f * kPi, back, 48);
    const float f = std::clamp(left, 0.0f, 1.0f);
    if (f > 0.0f)
        c.arc(centre, r - w, r, -kPi * 0.5f, -kPi * 0.5f + 2.0f * kPi * f, col, 48);
}

} // namespace

void GigApps::opened(App app)
{
    m_page[size_t(app)] = Dashboard;
    m_cursor[size_t(app)] = 0;
    m_confirmCancel = false;
}

int GigApps::rows(App app, const GigBoard& board) const
{
    if (m_page[size_t(app)] != Dashboard)
        return 0;
    if (board.active() && board.active()->app == app)
        return 1; // Cancel
    if (board.offer() && board.offer()->app == app)
        return 2; // Accept, Decline
    return 3;     // Online, Earnings, Ratings
}

bool GigApps::handle(App app, const AppKeys& keys, GigBoard& board, const GigContext& ctx, AppActions& out)
{
    int& page = m_page[size_t(app)];
    int& cur = m_cursor[size_t(app)];
    const int n = rows(app, board);
    if (n > 0) {
        if (keys.down)
            cur = std::min(n - 1, cur + 1);
        if (keys.up)
            cur = std::max(0, cur - 1);
        cur = std::clamp(cur, 0, n - 1);
    } else {
        cur = 0;
    }
    if (keys.back) {
        m_confirmCancel = false;
        if (page != Dashboard) {
            page = Dashboard;
            cur = page == Earnings ? 1 : 2;
            return false;
        }
        return true; // leave the app (an offer keeps counting down)
    }
    if (!keys.select)
        return false;
    if (page != Dashboard) {
        page = Dashboard;
        return false;
    }
    if (board.active() && board.active()->app == app) {
        if (!m_confirmCancel) {
            m_confirmCancel = true; // a second press cancels
        } else {
            m_confirmCancel = false;
            out.cancelRun = true;
        }
        return false;
    }
    m_confirmCancel = false;
    if (board.offer() && board.offer()->app == app) {
        if (cur == 0) {
            if (board.accept(ctx))
                out.startRun = true;
        } else {
            board.decline(ctx);
        }
        cur = 0;
        return false;
    }
    switch (cur) {
    case 0: board.setOnline(app, !board.online(app), ctx); break;
    case 1: page = Earnings; break;
    case 2: page = Ratings; break;
    default: break;
    }
    return false;
}

void GigApps::draw(redline::OverlayCanvas& c, glm::vec2 at, glm::vec2 size, float s, float a, App app, const GigBoard& board,
                   const GigContext& ctx, const LiveRun& live) const
{
    const AppState& st = board.state(app);
    const Rgba brand = hex(appColor(app), a);
    const Rgba ink{0.07f, 0.07f, 0.09f, a}, soft{0.38f, 0.39f, 0.44f, a}, card{1.0f, 1.0f, 1.0f, a};
    const Rgba good = hex(0x1f9d55, a), bad = hex(0xd8262c, a);
    const float left = at.x + 18.0f * s, width = size.x - 36.0f * s;
    const int page = m_page[size_t(app)];
    const int cur = m_cursor[size_t(app)];

    // The app's own colours under the status bar.
    c.rect({at.x, at.y + 40.0f * s}, {size.x, 86.0f * s}, brand);
    c.setFont(0);
    c.text(app == App::ParcelRun ? "PARCELRUN" : app == App::DoorDosh ? "DOORDOSH" : "RIDELINE", {left, at.y + 84.0f * s}, 34.0f * s,
           Rgba::white(a));
    const bool locked = board.locked(app, ctx.clock);
    {
        const std::string pill = locked ? "PAUSED" : st.online ? "ONLINE" : "OFFLINE";
        const float pw = c.textWidth(pill, 18.0f * s) + 22.0f * s;
        const glm::vec2 pAt(at.x + size.x - 18.0f * s - pw, at.y + 62.0f * s);
        roundRect(c, pAt, {pw, 28.0f * s}, 14.0f * s, st.online ? Rgba::white(a) : Rgba{0, 0, 0, 0.25f * a});
        c.text(pill, pAt + glm::vec2(pw * 0.5f, 21.0f * s), 18.0f * s, st.online ? brand : Rgba::white(a), TextAlign::Center);
    }
    c.setFont(1);
    c.text(clip(c, appTagline(app), width, 16.0f * s), {left, at.y + 112.0f * s}, 16.0f * s, Rgba::white(0.85f * a));
    c.setFont(0);
    float y = at.y + 140.0f * s;

    auto rowBox = [&](int i, float h) {
        if (i == cur)
            roundRect(c, {left - 6.0f * s, y - 4.0f * s}, {width + 12.0f * s, h + 8.0f * s}, 12.0f * s, Rgba{0.82f, 0.86f, 0.95f, a});
    };
    auto button = [&](int i, const std::string& label, Rgba col) {
        rowBox(i, 46.0f * s);
        roundRect(c, {left, y}, {width, 46.0f * s}, 12.0f * s, col);
        c.text(label, {left + width * 0.5f, y + 33.0f * s}, 26.0f * s, Rgba::white(a), TextAlign::Center);
        y += 58.0f * s;
    };
    auto statLine = [&](const std::string& k, const std::string& v, Rgba vc) {
        c.setFont(1);
        c.text(k, {left, y + 18.0f * s}, 18.0f * s, soft);
        c.text(v, {left + width, y + 18.0f * s}, 18.0f * s, vc, TextAlign::Right);
        c.setFont(0);
        y += 26.0f * s;
    };

    if (page == Earnings) {
        c.text("EARNINGS", {left, y + 26.0f * s}, 32.0f * s, ink);
        y += 40.0f * s;
        statLine("Today", money(st.todayEarned) + " (" + std::to_string(st.todayRuns) + ")", ink);
        statLine("All time", money(st.lifetimeEarned) + " (" + std::to_string(st.lifetimeRuns) + ")", ink);
        y += 8.0f * s;
        const auto& h = board.history();
        int shown = 0;
        for (auto it = h.rbegin(); it != h.rend() && y < at.y + size.y - 70.0f * s; ++it) {
            if (it->app != app)
                continue;
            roundRect(c, {left, y}, {width, 50.0f * s}, 10.0f * s, card);
            c.setFont(1);
            c.text(clip(c, it->summary, width - 90.0f * s, 16.0f * s), {left + 10.0f * s, y + 21.0f * s}, 16.0f * s, ink);
            const std::string detail = it->completed ? (it->stars ? std::string(size_t(it->stars), '*') : std::string()) +
                                                           "  tip " + money(it->tip) +
                                                           (it->bonus > 0.0f ? "  +" + money(it->bonus) : std::string())
                                                     : std::string("Cancelled");
            c.text(detail, {left + 10.0f * s, y + 41.0f * s}, 15.0f * s, it->completed ? soft : bad);
            c.setFont(0);
            c.text(it->completed ? money(it->pay + it->tip + it->bonus) : "$0", {left + width - 10.0f * s, y + 32.0f * s}, 24.0f * s,
                   it->completed ? good : soft, TextAlign::Right);
            y += 58.0f * s;
            ++shown;
        }
        if (!shown) {
            c.setFont(1);
            c.text("No runs yet. Go online to get offers.", {left, y + 20.0f * s}, 17.0f * s, soft);
            c.setFont(0);
        }
        return;
    }
    if (page == Ratings) {
        c.text("RATINGS", {left, y + 26.0f * s}, 32.0f * s, ink);
        y += 46.0f * s;
        const float r = st.rating();
        c.text(fixed(r, 2), {left, y + 44.0f * s}, 56.0f * s, ink);
        stars(c, {left + 112.0f * s, y + 24.0f * s}, 12.0f * s, r, hex(0xf5b301, a), Rgba{0.8f, 0.8f, 0.84f, a});
        y += 64.0f * s;
        statLine("Last " + std::to_string(st.ratings.size()) + " rated runs", "", ink);
        statLine("Acceptance", percent(st.acceptance()), st.acceptance() < 0.5f ? bad : ink);
        statLine("Completion", percent(st.completion()), st.completion() < 0.9f ? bad : ink);
        y += 10.0f * s;
        c.setFont(1);
        const char* lines[] = {"Late food, a rough ride, spilled drinks", "and a crash all cost stars.",
                               "Under 4.2 we warn you. Under 4.0 your", "account is paused for a day.",
                               "4.85+ with 70% acceptance unlocks", app == App::RideLine ? "RideLine Black rides." : "premium orders."};
        for (const char* l : lines) {
            c.text(l, {left, y + 16.0f * s}, 15.0f * s, soft);
            y += 20.0f * s;
        }
        c.setFont(0);
        return;
    }

    // ---- Dashboard ----
    if (const Offer* o = board.active(); o && o->app == app) {
        roundRect(c, {left, y}, {width, 196.0f * s}, 14.0f * s, card);
        c.text(app == App::RideLine ? "ON A RIDE" : app == App::ParcelRun ? "ON A BLOCK" : "ON A DELIVERY", {left + 14.0f * s, y + 32.0f * s},
               22.0f * s, brand);
        c.setFont(1);
        float yy = y + 56.0f * s;
        c.text(clip(c, live.objective.empty() ? o->pickup : live.objective, width - 28.0f * s, 17.0f * s), {left + 14.0f * s, yy},
               17.0f * s, ink);
        yy += 26.0f * s;
        c.text(clip(c, o->pickup + " > " + o->drop, width - 28.0f * s, 15.0f * s), {left + 14.0f * s, yy}, 15.0f * s, soft);
        yy += 26.0f * s;
        if (live.timer >= 0.0f) {
            const char* what = app == App::DoorDosh ? "Food" : app == App::ParcelRun ? "Block" : "Time";
            const float f = live.timer / std::max(1.0f, live.timerTotal);
            const char* state = app == App::DoorDosh ? (f > 0.5f ? "hot" : f > 0.2f ? "warm" : "going cold") : "";
            c.text(std::string(what) + ": " + mmss(live.timer) + (state[0] ? std::string("  ") + state : ""), {left + 14.0f * s, yy},
                   16.0f * s, f < 0.2f ? bad : ink);
            yy += 24.0f * s;
        }
        const char* feel = app == App::RideLine ? "Rider comfort" : app == App::DoorDosh ? "Order care" : "Packages";
        c.text(feel, {left + 14.0f * s, yy}, 16.0f * s, soft);
        const float barW = width - 160.0f * s;
        roundRect(c, {left + 130.0f * s, yy - 12.0f * s}, {barW, 12.0f * s}, 6.0f * s, Rgba{0.88f, 0.89f, 0.92f, a});
        roundRect(c, {left + 130.0f * s, yy - 12.0f * s}, {std::max(12.0f * s, barW * live.comfort), 12.0f * s}, 6.0f * s,
                  live.comfort > 0.7f ? good : live.comfort > 0.45f ? hex(0xf5b301, a) : bad);
        yy += 24.0f * s;
        if (live.spills > 0)
            c.text(std::to_string(live.spills) + (app == App::DoorDosh ? " drink(s) spilled" : app == App::RideLine ? " rough moment(s)"
                                                                                                                  : " package(s) thrown about"),
                   {left + 14.0f * s, yy}, 15.0f * s, bad);
        c.setFont(0);
        c.text("PAY " + money(o->guaranteed()), {left + width - 14.0f * s, y + 32.0f * s}, 22.0f * s, good, TextAlign::Right);
        y += 210.0f * s;
        button(0, m_confirmCancel ? "PRESS AGAIN TO CANCEL" : "CANCEL RUN", m_confirmCancel ? bad : Rgba{0.45f, 0.46f, 0.5f, a});
        return;
    }
    if (const Offer* o = board.offer(); o && o->app == app) {
        const float left_ = board.offerLeft(ctx.time);
        roundRect(c, {left, y}, {width, 250.0f * s}, 14.0f * s, card);
        c.text(o->premium ? "PREMIUM OFFER" : "NEW OFFER", {left + 14.0f * s, y + 30.0f * s}, 20.0f * s, brand);
        c.text(money(o->guaranteed()), {left + 14.0f * s, y + 82.0f * s}, 58.0f * s, ink);
        countdown(c, {left + width - 44.0f * s, y + 62.0f * s}, 30.0f * s, 7.0f * s, left_ / 12.0f, brand,
                  Rgba{0.88f, 0.89f, 0.92f, a});
        c.text(std::to_string(int(std::ceil(left_))), {left + width - 44.0f * s, y + 72.0f * s}, 28.0f * s, ink, TextAlign::Center);
        c.setFont(1);
        float yy = y + 110.0f * s;
        char buf[96];
        std::snprintf(buf, sizeof buf, "%.1f km  ~%d min%s", double(o->metres / 1000.0f), std::max(1, int(std::lround(o->minutes))),
                      o->stops > 1 ? ("  " + std::to_string(o->stops) + " stops").c_str() : "");
        c.text(buf, {left + 14.0f * s, yy}, 17.0f * s, soft);
        yy += 28.0f * s;
        c.disc({left + 20.0f * s, yy - 6.0f * s}, 5.0f * s, brand);
        c.text(clip(c, o->pickup, width - 44.0f * s, 17.0f * s), {left + 34.0f * s, yy}, 17.0f * s, ink);
        yy += 26.0f * s;
        c.rect({left + 18.0f * s, yy - 32.0f * s}, {4.0f * s, 14.0f * s}, Rgba{0.8f, 0.8f, 0.84f, a});
        c.rect({left + 16.0f * s, yy - 11.0f * s}, {9.0f * s, 9.0f * s}, ink);
        c.text(clip(c, o->drop, width - 44.0f * s, 17.0f * s), {left + 34.0f * s, yy}, 17.0f * s, ink);
        yy += 30.0f * s;
        std::string detail = "Base " + money(o->basePay);
        if (o->peakPay > 0.0f)
            detail += "  Peak " + money(o->peakPay);
        if (o->tip > 0.0f)
            detail += "  Tip " + money(o->tip);
        if (o->app == App::RideLine && o->surge > 1.0f)
            detail += "  Surge x" + fixed(o->surge, 1);
        c.text(clip(c, detail, width - 28.0f * s, 15.0f * s), {left + 14.0f * s, yy}, 15.0f * s, soft);
        c.setFont(0);
        y += 266.0f * s;
        button(0, "ACCEPT", brand);
        button(1, "DECLINE", Rgba{0.45f, 0.46f, 0.5f, a});
        return;
    }

    // Free: the dashboard.
    roundRect(c, {left, y}, {width, 148.0f * s}, 14.0f * s, card);
    c.text("TODAY", {left + 14.0f * s, y + 28.0f * s}, 18.0f * s, soft);
    c.text(money(st.todayEarned), {left + 14.0f * s, y + 72.0f * s}, 44.0f * s, ink);
    c.setFont(1);
    c.text(std::to_string(st.todayRuns) + (app == App::RideLine ? " rides" : app == App::ParcelRun ? " blocks" : " deliveries"),
           {left + width - 14.0f * s, y + 66.0f * s}, 16.0f * s, soft, TextAlign::Right);
    {
        float yy = y + 100.0f * s;
        c.text("Rating " + fixed(st.rating(), 2) + "   Accept " + percent(st.acceptance()) + "   Done " + percent(st.completion()),
               {left + 14.0f * s, yy}, 15.0f * s, st.rating() < 4.2f ? bad : soft);
        yy += 24.0f * s;
        std::string why;
        if (app == App::RideLine) {
            const float surge = board.surgeNow(ctx);
            c.text(surge > 1.05f ? "Surge x" + fixed(surge, 1) + " in your area" : "Normal demand", {left + 14.0f * s, yy}, 15.0f * s,
                   surge > 1.05f ? brand : soft);
        } else {
            const float peak = board.peakNow(app, ctx, &why);
            c.text(peak > 0.0f ? "Peak pay +" + money(peak) + "  " + why : "No peak pay right now", {left + 14.0f * s, yy}, 15.0f * s,
                   peak > 0.0f ? brand : soft);
        }
    }
    c.setFont(0);
    y += 160.0f * s;
    // The daily challenge and the streak.
    if (st.challenge.day >= 0 && st.challenge.target > 0) {
        c.setFont(1);
        const Challenge& ch = st.challenge;
        const std::string line = ch.paid ? "Challenge done: +" + money(ch.bonus)
                                         : "Challenge: " + std::to_string(ch.target) + " by " + clockText(ch.byHour) + " for " +
                                               money(ch.bonus) + "  (" + std::to_string(ch.done) + "/" + std::to_string(ch.target) + ")";
        c.text(clip(c, line, width, 15.0f * s), {left, y + 14.0f * s}, 15.0f * s, ch.paid ? good : ink);
        y += 22.0f * s;
        if (st.online && st.streak > 0) {
            c.text("Streak: " + std::to_string(st.streak) + " in a row", {left, y + 14.0f * s}, 15.0f * s, good);
            y += 22.0f * s;
        }
        c.setFont(0);
    }
    y += 8.0f * s;
    if (locked) {
        c.setFont(1);
        c.text("Paused for low ratings until tomorrow.", {left, y + 14.0f * s}, 15.0f * s, bad);
        c.setFont(0);
        y += 26.0f * s;
    }
    button(0, st.online ? "GO OFFLINE" : "GO ONLINE", st.online ? Rgba{0.45f, 0.46f, 0.5f, a} : brand);
    button(1, "EARNINGS", Rgba{0.22f, 0.23f, 0.27f, a});
    button(2, "RATINGS", Rgba{0.22f, 0.23f, 0.27f, a});
    if (st.online) {
        c.setFont(1);
        c.text(app == App::ParcelRun ? "Waiting for a block..." : "Looking for offers near you...", {left + width * 0.5f, y + 8.0f * s},
               15.0f * s, soft, TextAlign::Center);
        c.setFont(0);
    }
}

void GigHud::load()
{
    m_ready = m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
    m_hud.addFont(redline::assetPath("fonts/barlow/Barlow-SemiBold.ttf"), {24.0f, 44.0f});
}

void GigHud::draw(redline::Renderer& renderer, glm::ivec2 size, float uiScale, bool phoneUp, const GigBoard& board,
                  const GigContext& ctx, const LiveRun& live)
{
    if (!m_ready || phoneUp || size.x <= 0)
        return;
    const Offer* offer = board.offer();
    const Offer* run = board.active();
    if (!offer && !run)
        return;
    m_hud.append(renderer.overlay);
    redline::OverlayCanvas& c = m_hud;
    const float s = float(size.y) / 1080.0f * uiScale;
    const float w = 360.0f * s;
    const float x = float(size.x) - w - 40.0f * s;
    float y = float(size.y) * 0.30f;
    if (offer) {
        const Rgba brand = hex(appColor(offer->app));
        const float h = 150.0f * s;
        roundRect(c, {x, y}, {w, h}, 16.0f * s, Rgba{0.05f, 0.06f, 0.08f, 0.9f});
        c.rect({x, y + 14.0f * s}, {6.0f * s, h - 28.0f * s}, brand);
        c.setFont(0);
        c.text(std::string(appName(offer->app)) + (offer->premium ? "  PREMIUM" : ""), {x + 22.0f * s, y + 32.0f * s}, 20.0f * s, brand);
        c.text(money(offer->guaranteed()), {x + 22.0f * s, y + 76.0f * s}, 44.0f * s, Rgba::white());
        const float left = board.offerLeft(ctx.time);
        countdown(c, {x + w - 42.0f * s, y + 52.0f * s}, 26.0f * s, 6.0f * s, left / 12.0f, brand, Rgba::white(0.15f));
        c.text(std::to_string(int(std::ceil(left))), {x + w - 42.0f * s, y + 61.0f * s}, 24.0f * s, Rgba::white(), TextAlign::Center);
        c.setFont(1);
        char buf[64];
        std::snprintf(buf, sizeof buf, "%.1f km  ~%d min", double(offer->metres / 1000.0f), std::max(1, int(std::lround(offer->minutes))));
        c.text(buf, {x + 22.0f * s, y + 102.0f * s}, 17.0f * s, Rgba::white(0.75f));
        c.text(clip(c, offer->pickup + " > " + offer->drop, w - 44.0f * s, 17.0f * s), {x + 22.0f * s, y + 124.0f * s}, 17.0f * s,
               Rgba::white(0.9f));
        c.setFont(0);
        c.text("UP: OPEN THE PHONE TO ACCEPT", {x + w - 18.0f * s, y + h - 2.0f * s}, 16.0f * s, Rgba::white(0.55f), TextAlign::Right);
        y += h + 14.0f * s;
    }
    if (run) {
        const Rgba brand = hex(appColor(run->app));
        const float h = 64.0f * s;
        roundRect(c, {x, y}, {w, h}, 14.0f * s, Rgba{0.05f, 0.06f, 0.08f, 0.82f});
        c.rect({x, y + 10.0f * s}, {6.0f * s, h - 20.0f * s}, brand);
        c.setFont(0);
        c.text(appName(run->app), {x + 22.0f * s, y + 26.0f * s}, 18.0f * s, brand);
        c.text(money(run->guaranteed()), {x + w - 18.0f * s, y + 26.0f * s}, 20.0f * s, Rgba::white(), TextAlign::Right);
        c.setFont(1);
        const char* feel = run->app == App::RideLine ? "Comfort" : run->app == App::DoorDosh ? "Order" : "Parcels";
        c.text(feel, {x + 22.0f * s, y + 50.0f * s}, 15.0f * s, Rgba::white(0.7f));
        const float bx = x + 94.0f * s, bw = w - 116.0f * s;
        roundRect(c, {bx, y + 40.0f * s}, {bw, 10.0f * s}, 5.0f * s, Rgba::white(0.15f));
        roundRect(c, {bx, y + 40.0f * s}, {std::max(10.0f * s, bw * live.comfort), 10.0f * s}, 5.0f * s,
                  live.comfort > 0.7f ? hex(0x34c759) : live.comfort > 0.45f ? hex(0xf5b301) : hex(0xff3b30));
        c.setFont(0);
    }
}

} // namespace sandbox::gigs
