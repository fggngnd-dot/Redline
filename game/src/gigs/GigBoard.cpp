#include "gigs/GigBoard.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <istream>
#include <ostream>
#include <sstream>

namespace sandbox::gigs {

namespace {

constexpr size_t kKeep = 100;     // ratings / offers / runs remembered (the apps' "last 100")
constexpr float kOfferSeconds = 12.0f;
constexpr float kWarnBelow = 4.2f, kLockBelow = 4.0f;
constexpr int kRatingsBeforeLock = 20;
constexpr double kLockHours = 24.0;

int dayOf(double clock) { return int(std::floor(clock / 24.0)); }
float hourOf(double clock) { return float(std::fmod(clock, 24.0)); }

// Whether `h` is in [a, b) on a 24 h clock that may wrap past midnight.
bool between(float h, float a, float b) { return a <= b ? (h >= a && h < b) : (h >= a || h < b); }

std::string money(float d)
{
    char buf[32];
    std::snprintf(buf, sizeof buf, "$%.2f", double(d));
    return buf;
}

std::string digits(const std::deque<uint8_t>& d)
{
    if (d.empty())
        return "-";
    std::string s;
    for (uint8_t v : d)
        s += char('0' + std::min<int>(v, 9));
    return s;
}

std::deque<uint8_t> undigits(const std::string& s)
{
    std::deque<uint8_t> d;
    if (s == "-")
        return d;
    for (char c : s)
        if (c >= '0' && c <= '9')
            d.push_back(uint8_t(c - '0'));
    while (d.size() > kKeep)
        d.pop_front();
    return d;
}

float average(const std::deque<uint8_t>& d, float empty)
{
    if (d.empty())
        return empty;
    float sum = 0.0f;
    for (uint8_t v : d)
        sum += float(v);
    return sum / float(d.size());
}

} // namespace

const char* appName(App app)
{
    switch (app) {
    case App::DoorDosh: return "DoorDosh";
    case App::ParcelRun: return "ParcelRun";
    case App::RideLine: return "RideLine";
    default: return "?";
    }
}

const char* appKey(App app)
{
    switch (app) {
    case App::DoorDosh: return "doordosh";
    case App::ParcelRun: return "amazoom";
    case App::RideLine: return "lyfted";
    default: return "?";
    }
}

uint32_t appColor(App app)
{
    switch (app) {
    case App::DoorDosh: return 0xe8452c;
    case App::ParcelRun: return 0xf0a020;
    case App::RideLine: return 0xe0187a;
    default: return 0x808080;
    }
}

const char* appTagline(App app)
{
    switch (app) {
    case App::DoorDosh: return "Your city, delivered. Mostly hot.";
    case App::ParcelRun: return "Be your own boss. Your boss is a scanner.";
    case App::RideLine: return "Strangers in your back seat, five stars.";
    default: return "";
    }
}

bool appFromName(const std::string& name, App& out)
{
    std::string n;
    for (char c : name)
        if (std::isalpha(static_cast<unsigned char>(c)))
            n += char(std::tolower(static_cast<unsigned char>(c)));
    if (n.rfind("doordosh", 0) == 0) {
        out = App::DoorDosh;
        return true;
    }
    if (n.rfind("parcelrun", 0) == 0 || n.rfind("amazoom", 0) == 0) { // (its old name, in old saves)
        out = App::ParcelRun;
        return true;
    }
    if (n.rfind("rideline", 0) == 0 || n.rfind("lyfted", 0) == 0) {
        out = App::RideLine;
        return true;
    }
    return false;
}

float demand(App app, float hour)
{
    // Orders (or rides) per hour across the day, 0..1 at the busiest hour.
    static const float food[24] = {0.45f, 0.35f, 0.30f, 0.12f, 0.05f, 0.05f, 0.08f, 0.15f, 0.20f, 0.22f, 0.30f, 0.65f,
                                   0.95f, 0.80f, 0.40f, 0.30f, 0.35f, 0.70f, 1.00f, 0.95f, 0.70f, 0.50f, 0.50f, 0.50f};
    static const float parcels[24] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.15f, 0.55f, 0.85f, 0.95f, 1.0f, 1.0f,
                                      0.95f, 0.95f, 0.9f, 0.85f, 0.8f, 0.7f, 0.55f, 0.35f, 0.15f, 0.0f, 0.0f, 0.0f};
    static const float rides[24] = {0.75f, 0.85f, 0.90f, 0.40f, 0.12f, 0.15f, 0.40f, 0.85f, 0.90f, 0.55f, 0.40f, 0.45f,
                                    0.55f, 0.50f, 0.45f, 0.55f, 0.80f, 0.95f, 0.80f, 0.60f, 0.60f, 0.70f, 0.75f, 0.80f};
    const float h = std::fmod(std::fmod(hour, 24.0f) + 24.0f, 24.0f);
    const int a = int(h) % 24, b = (a + 1) % 24;
    const float t = h - std::floor(h);
    const float* curve = app == App::DoorDosh ? food : app == App::ParcelRun ? parcels : rides;
    return curve[a] + (curve[b] - curve[a]) * t;
}

float AppState::rating() const { return average(ratings, 0.0f); }
float AppState::acceptance() const { return average(offers, 1.0f); }
float AppState::completion() const { return average(runs, 1.0f); }

GigBoard::GigBoard()
{
    // A new driver starts on five stars (the apps give new accounts a few).
    for (AppState& a : m_apps)
        for (int i = 0; i < 5; ++i)
            a.ratings.push_back(5);
}

bool GigBoard::anyOnline() const
{
    for (const AppState& a : m_apps)
        if (a.online)
            return true;
    return false;
}

void GigBoard::record(AppState& a, std::deque<uint8_t> AppState::*list, uint8_t v)
{
    auto& d = a.*list;
    d.push_back(v);
    while (d.size() > kKeep)
        d.pop_front();
}

void GigBoard::newDay(AppState& a, int day, App app)
{
    a.today = day;
    a.todayEarned = 0.0f;
    a.todayRuns = 0;
    Challenge c;
    c.day = day;
    std::uniform_int_distribution<int> n(app == App::ParcelRun ? 2 : 4, app == App::ParcelRun ? 3 : 8);
    c.target = n(m_rng);
    c.byHour = app == App::ParcelRun ? 20.0f : 23.0f;
    c.bonus = float(c.target) * (app == App::ParcelRun ? 9.0f : 3.0f);
    a.challenge = c;
}

void GigBoard::setOnline(App app, bool on, const GigContext& ctx)
{
    AppState& a = m_apps[size_t(app)];
    if (on && locked(app, ctx.clock)) {
        if (notify)
            notify(appName(app), "Your account is paused for low ratings. Try again tomorrow.");
        return;
    }
    if (on && signedUp && !signedUp(app)) {
        if (notify)
            notify(appName(app), "Your background check is still processing. We'll let you know.");
        return;
    }
    if (on && app == App::ParcelRun && demand(app, hourOf(ctx.clock)) <= 0.01f) {
        if (notify)
            notify(appName(app), "No blocks right now. The station opens at 6 AM.");
        return;
    }
    if (a.online == on)
        return;
    a.online = on;
    if (on) {
        a.streak = 0;
        if (a.today != dayOf(ctx.clock))
            newDay(a, dayOf(ctx.clock), app);
        // The first ping comes quickly when it's busy.
        m_nextOffer = std::min(m_nextOffer, 6.0f + 20.0f * (1.0f - demand(app, hourOf(ctx.clock))));
    } else if (m_offer.id && m_offer.app == app) {
        m_offer = Offer{};
    }
}

float GigBoard::peakNow(App app, const GigContext& ctx, std::string* why) const
{
    const float h = hourOf(ctx.clock);
    float peak = 0.0f;
    std::string reason;
    auto add = [&](float v, const char* r) {
        if (v > peak) {
            peak = v;
            reason = r;
        }
    };
    if (app == App::DoorDosh) {
        if (between(h, 17.5f, 20.5f))
            add(2.5f, "Dinner rush");
        else if (between(h, 11.5f, 13.5f))
            add(1.5f, "Lunch rush");
        else if (between(h, 23.0f, 2.5f))
            add(1.0f, "Late night");
    }
    float weather = 0.0f;
    const char* wr = "";
    if (ctx.snow > 0.3f) {
        weather = app == App::ParcelRun ? 5.0f : 3.0f;
        wr = "Snow";
    } else if (ctx.rain > 0.5f) {
        weather = app == App::ParcelRun ? 4.0f : 2.0f;
        wr = "Rain";
    }
    if (app == App::RideLine)
        return 0.0f; // rides surge instead (surgeNow)
    if (weather > 0.0f) {
        if (peak > 0.0f) {
            peak += weather;
            reason += std::string(" + ") + wr;
        } else {
            peak = weather;
            reason = wr;
        }
    }
    if (why)
        *why = reason;
    return peak;
}

float GigBoard::surgeNow(const GigContext& ctx) const
{
    const float h = hourOf(ctx.clock);
    float s = 1.0f;
    if (between(h, 1.5f, 3.2f))
        s = 2.0f; // bar close (2 AM, 3 on Sundays)
    else if (between(h, 7.0f, 9.5f) || between(h, 16.5f, 19.0f))
        s = 1.4f;
    else if (between(h, 22.0f, 1.5f))
        s = 1.25f;
    if (ctx.snow > 0.3f)
        s += 0.6f;
    else if (ctx.rain > 0.5f)
        s += 0.4f;
    // A little wobble from hour to hour, the same all hour.
    const uint32_t k = uint32_t(std::floor(ctx.clock)) * 2654435761u;
    s *= 0.94f + 0.12f * float((k >> 8) % 1000u) / 1000.0f;
    return std::round(std::max(1.0f, s) * 10.0f) / 10.0f;
}

void GigBoard::price(Offer& o, const GigContext& ctx) const
{
    const float km = o.metres / 1000.0f;
    const float driving = (o.toPickup + o.metres) / 9.0f / 60.0f; // ~9 m/s across town
    std::mt19937 dice(o.id * 7919u + uint32_t(o.metres));
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    const AppState& a = m_apps[size_t(o.app)];
    const bool premiumOk = a.rating() >= 4.85f && a.acceptance() >= 0.7f && a.lifetimeRuns >= 10;
    o.premium = premiumOk && u(dice) < 0.2f;
    const float h = hourOf(ctx.clock);
    const bool night = between(h, 22.0f, 5.0f);
    switch (o.app) {
    case App::DoorDosh: {
        o.minutes = driving + 1.5f; // the restaurant's last minute of prep
        // Desirability: far drops, late nights and runs others passed on pay more.
        float want = 0.0f;
        if (km > 2.5f)
            want += 1.5f;
        if (night)
            want += 1.0f;
        if (u(dice) < 0.25f)
            want += 0.5f + 1.5f * u(dice);
        o.basePay = std::clamp(2.0f + 0.85f * km + 0.30f * o.minutes + want, 2.0f, 14.0f);
        const float r = u(dice);
        o.tip = r < 0.15f ? 0.0f : r < 0.65f ? 2.0f + 2.0f * u(dice) : r < 0.95f ? 5.0f + 3.0f * u(dice) : 10.0f + 5.0f * u(dice);
        o.peakPay = peakNow(o.app, ctx);
        break;
    }
    case App::ParcelRun: {
        o.minutes = driving + 0.7f * float(std::max(1, o.stops));
        o.basePay = 16.0f + 4.5f * float(std::max(1, o.stops)) + 0.6f * km;
        o.tip = u(dice) < 0.1f ? 5.0f : 0.0f; // a few customers tip in the app
        o.peakPay = peakNow(o.app, ctx);
        break;
    }
    case App::RideLine: {
        o.minutes = driving + 0.5f;
        o.surge = surgeNow(ctx);
        const float fare = (2.4f + 1.25f * km + 0.32f * (o.metres / 9.0f / 60.0f)) * o.surge;
        o.basePay = fare * 0.72f; // the platform keeps the rest
        o.tip = 0.0f;             // riders tip after
        o.peakPay = 0.0f;
        break;
    }
    default: break;
    }
    if (o.premium) {
        o.basePay *= 1.6f;
        o.tip *= 1.5f;
    }
    o.basePay = std::round(o.basePay * 100.0f) / 100.0f;
    o.tip = std::round(o.tip * 4.0f) / 4.0f;
}

int GigBoard::starsFor(const RunQuality& q, uint32_t dice) const
{
    int s = 5;
    if (q.timeLeft >= 0.0f && q.timeTotal > 0.0f) {
        const float f = q.timeLeft / q.timeTotal;
        if (f < 0.08f)
            s -= 2;
        else if (f < 0.2f)
            s -= 1;
    }
    if (q.comfort < 0.45f)
        s -= 2;
    else if (q.comfort < 0.7f)
        s -= 1;
    s -= std::min(q.spills, 2);
    if (q.crashes > 0)
        s -= 2;
    s += std::clamp(q.mood, -2, 2);
    const uint32_t r = dice % 100u;
    if (r < 7)
        s -= 1; // some people never give five
    return std::clamp(s, 1, 5);
}

float GigBoard::tipFor(const Offer& o, const RunQuality& q, int stars) const
{
    if (o.app == App::RideLine) {
        const float fare = o.basePay / 0.72f;
        const float pct = stars >= 5 ? 0.18f : stars == 4 ? 0.10f : 0.0f;
        return std::round(fare * pct * 4.0f) / 4.0f;
    }
    float t = o.tip;
    if (stars <= 2)
        t = 0.0f; // the customer took it back
    else if (stars == 3)
        t *= 0.7f;
    else if (stars == 5 && q.timeLeft >= 0.0f && q.timeLeft > 0.5f * q.timeTotal)
        t += 2.0f; // "Still hot! Here's a little extra"
    return std::round(t * 4.0f) / 4.0f;
}

void GigBoard::expire(const GigContext& ctx)
{
    if (!m_offer.id || ctx.time < m_offer.expiresAt)
        return;
    AppState& a = m_apps[size_t(m_offer.app)];
    record(a, &AppState::offers, 0);
    a.streak = 0;
    m_offer = Offer{};
    m_nextOffer = 10.0f;
}

void GigBoard::step(const GigContext& ctx, float dt)
{
    const int day = dayOf(ctx.clock);
    for (int i = 0; i < kAppCount; ++i) {
        AppState& a = m_apps[size_t(i)];
        if (a.online && a.today != day)
            newDay(a, day, App(i));
        if (a.online && locked(App(i), ctx.clock))
            a.online = false;
        // The ParcelRun station closes at night.
        if (a.online && App(i) == App::ParcelRun && demand(App::ParcelRun, hourOf(ctx.clock)) <= 0.01f && !m_active.id) {
            a.online = false;
            if (notify)
                notify(appName(App::ParcelRun), "The station is closed for the night. You're offline.");
        }
    }
    expire(ctx);
    if (m_offer.id || m_active.id || !ctx.free || !anyOnline() || !roll)
        return;
    m_nextOffer -= dt;
    if (m_nextOffer > 0.0f)
        return;
    // Whose turn: the online apps in turn, the busier one more often.
    App pick = App::Count;
    float best = -1.0f;
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    for (int k = 1; k <= kAppCount; ++k) {
        const int i = (m_lastApp + k) % kAppCount;
        if (!m_apps[size_t(i)].online)
            continue;
        const float w = demand(App(i), hourOf(ctx.clock)) + 0.15f + 0.3f * u(m_rng);
        if (w > best) {
            best = w;
            pick = App(i);
        }
    }
    if (pick == App::Count)
        return;
    m_lastApp = int(pick);
    Offer o;
    o.id = m_nextId++;
    o.app = pick;
    if (!roll(pick, o)) {
        m_nextOffer = 10.0f; // nowhere fits right now (out in the country): try again soon
        return;
    }
    o.app = pick;
    price(o, ctx);
    o.shownAt = ctx.time;
    o.expiresAt = ctx.time + kOfferSeconds;
    m_offer = o;
    // The next one after this: busy hours ping every ~20 s, quiet ones every ~80 s.
    float busy = demand(pick, hourOf(ctx.clock));
    if (ctx.rain > 0.5f || ctx.snow > 0.3f)
        busy = std::min(1.0f, busy * 1.35f + 0.1f);
    const float mean = 80.0f - 60.0f * busy;
    std::exponential_distribution<float> gap(1.0f / mean);
    m_nextOffer = 8.0f + gap(m_rng);
    if (notify) {
        char buf[160];
        std::snprintf(buf, sizeof buf, "%s  %.1f km  %s", money(o.guaranteed()).c_str(), double(o.metres / 1000.0f),
                      o.pickup.c_str());
        notify(std::string(appName(pick)) + (o.premium ? " PREMIUM" : "") + " offer", buf);
    }
}

const Offer* GigBoard::accept(const GigContext& ctx)
{
    if (!m_offer.id || ctx.time > m_offer.expiresAt)
        return nullptr;
    AppState& a = m_apps[size_t(m_offer.app)];
    record(a, &AppState::offers, 1);
    m_active = m_offer;
    m_offer = Offer{};
    return &m_active;
}

void GigBoard::decline(const GigContext& ctx)
{
    (void)ctx;
    if (!m_offer.id)
        return;
    AppState& a = m_apps[size_t(m_offer.app)];
    record(a, &AppState::offers, 0);
    a.streak = 0;
    m_offer = Offer{};
    m_nextOffer = 6.0f;
}

void GigBoard::startedDirectly(App app, const story::RolledRun& run, const GigContext& ctx)
{
    Offer o;
    o.id = m_nextId++;
    o.app = app;
    o.run = run;
    // The pickup and the drop-off: the first and last random markers.
    const story::Marker* first = nullptr;
    const story::Marker* last = nullptr;
    for (const story::Marker& k : run.markers)
        if (k.category >= 0) {
            if (!first)
                first = &k;
            last = &k;
        }
    if (first && last) {
        o.pickupAt = first->at;
        o.dropAt = last->at;
        o.pickup = first->name;
        o.drop = last->name;
        o.metres = std::abs(last->at.x - first->at.x) + std::abs(last->at.y - first->at.y);
        o.toPickup = std::abs(first->at.x - ctx.teo.x) + std::abs(first->at.y - ctx.teo.y);
    }
    price(o, ctx);
    AppState& a = m_apps[size_t(app)];
    if (a.today != dayOf(ctx.clock))
        newDay(a, dayOf(ctx.clock), app);
    record(a, &AppState::offers, 1);
    if (m_offer.id && m_offer.app == app)
        m_offer = Offer{};
    m_active = o;
}

void GigBoard::finish(bool passed, const RunQuality& q, const GigContext& ctx)
{
    if (!m_active.id)
        return;
    const Offer o = m_active;
    m_active = Offer{};
    AppState& a = m_apps[size_t(o.app)];
    if (a.today != dayOf(ctx.clock))
        newDay(a, dayOf(ctx.clock), o.app);
    RunRecord r;
    r.app = o.app;
    r.summary = o.pickup + (o.drop.empty() ? std::string() : " to " + o.drop);
    r.gameHour = ctx.clock;
    r.completed = passed;
    m_nextOffer = std::max(m_nextOffer, 6.0f);
    if (!passed) {
        record(a, &AppState::runs, 0);
        a.streak = 0;
        m_history.push_back(r);
        if (m_history.size() > 60)
            m_history.erase(m_history.begin());
        if (notify)
            notify(appName(o.app), o.app == App::RideLine ? "Ride cancelled. That one goes on your record."
                                                         : "Order unassigned. That one goes on your record.");
        return;
    }
    record(a, &AppState::runs, 1);
    const int stars = starsFor(q, m_rng());
    record(a, &AppState::ratings, uint8_t(stars));
    r.stars = stars;
    r.tip = tipFor(o, q, stars);
    r.tip += std::max(0.0f, q.extraTip);
    r.bonus += std::max(0.0f, q.fee); // a cleaning fee, charged to the rider
    r.pay = o.basePay + o.peakPay;
    // Streaks: $3 at three back to back, $5 at five and every five after.
    ++a.streak;
    if (a.streak == 3)
        r.bonus += 3.0f;
    else if (a.streak >= 5 && a.streak % 5 == 0)
        r.bonus += 5.0f;
    ++a.todayRuns;
    Challenge& c = a.challenge;
    if (c.day == dayOf(ctx.clock) && !c.paid && hourOf(ctx.clock) <= c.byHour) {
        ++c.done;
        if (c.done >= c.target) {
            c.paid = true;
            r.bonus += c.bonus;
        }
    }
    const float total = r.pay + r.tip + r.bonus;
    a.todayEarned += total;
    a.lifetimeEarned += total;
    ++a.lifetimeRuns;
    m_history.push_back(r);
    if (m_history.size() > 60)
        m_history.erase(m_history.begin());
    if (pay)
        pay(int(std::lround(total)));
    if (notify) {
        std::string stars5(size_t(stars), '*');
        char buf[160];
        std::snprintf(buf, sizeof buf, "+%s (tip %s%s)  %s", money(total).c_str(), money(r.tip).c_str(),
                      r.bonus > 0.0f ? (", bonus " + money(r.bonus)).c_str() : "", stars5.c_str());
        notify(o.app == App::RideLine ? "Ride complete" : "Delivery complete", buf);
    }
    // Ratings that slip: a warning, then the account paused for a day.
    const float rating = a.rating();
    if (a.ratings.size() >= size_t(kRatingsBeforeLock) && rating < kLockBelow) {
        a.lockedUntil = ctx.clock + kLockHours;
        a.online = false;
        a.warned = false;
        if (notify)
            notify(appName(o.app), "Your rating fell under 4.0. Your account is paused for a day.");
    } else if (rating < kWarnBelow && !a.warned) {
        a.warned = true;
        if (notify)
            notify(appName(o.app), "Heads up: your rating is under 4.2. Below 4.0 we pause accounts.");
    } else if (rating >= kWarnBelow + 0.1f) {
        a.warned = false;
    }
}

void GigBoard::save(std::ostream& out) const
{
    for (int i = 0; i < kAppCount; ++i) {
        const AppState& a = m_apps[size_t(i)];
        out << "gig app " << appKey(App(i)) << ' ' << a.lifetimeRuns << ' ' << a.lifetimeEarned << ' ' << a.lockedUntil << ' '
            << a.today << ' ' << a.todayEarned << ' ' << a.todayRuns << ' ' << a.challenge.day << ' ' << a.challenge.target << ' '
            << a.challenge.done << ' ' << a.challenge.bonus << ' ' << int(a.challenge.paid) << ' ' << digits(a.ratings) << ' '
            << digits(a.offers) << ' ' << digits(a.runs) << '\n';
    }
}

bool GigBoard::loadLine(const std::string& line)
{
    if (line.rfind("gig app ", 0) != 0)
        return false;
    std::istringstream in(line.substr(8));
    std::string key, ratings, offers, runs;
    AppState a;
    int paid = 0;
    in >> key >> a.lifetimeRuns >> a.lifetimeEarned >> a.lockedUntil >> a.today >> a.todayEarned >> a.todayRuns >> a.challenge.day >>
        a.challenge.target >> a.challenge.done >> a.challenge.bonus >> paid >> ratings >> offers >> runs;
    if (!in)
        return true; // ours, but damaged: keep what we have
    a.challenge.paid = paid != 0;
    a.ratings = undigits(ratings);
    a.offers = undigits(offers);
    a.runs = undigits(runs);
    for (int i = 0; i < kAppCount; ++i)
        if (key == appKey(App(i)))
            m_apps[size_t(i)] = a;
    return true;
}

} // namespace sandbox::gigs
