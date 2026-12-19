#include "empire/Holdings.h"

#include <algorithm>
#include <cmath>
#include <istream>
#include <ostream>
#include <sstream>

namespace sandbox::empire {

namespace {

constexpr long long kWireOver = 10000;      // property dearer than this is paid by wire (clean money)
constexpr long long kCtrLine = 10000;       // cash deposits over this in a day file a report
constexpr float kAuditAt = 70.0f;           // the Internal Revenue Circus comes knocking
constexpr float kTaxRate = 0.021f;          // Crook County property tax, a year, of the price
constexpr float kSellKeep = 0.92f;          // 6% agent + 2% closing costs
constexpr size_t kLedgerMax = 60;

uint32_t mix(uint32_t h)
{
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}

uint32_t nameHash(const std::string& s)
{
    uint32_t h = 2166136261u;
    for (unsigned char c : s) {
        h ^= c;
        h *= 16777619u;
    }
    return h;
}

// 0..1, the same for a place on a given day.
float dayRoll(const std::string& name, int day, uint32_t salt)
{
    return float(mix(nameHash(name) ^ (uint32_t(day) * 0x9e3779b9u) ^ salt) % 10000u) / 9999.0f;
}

} // namespace

Holdings::Holdings(const Properties& props) : m_props(props), m_hold(props.all().size()) {}

int Holdings::ownedCount() const
{
    return int(std::count_if(m_hold.begin(), m_hold.end(), [](const Holding& h) { return h.owned; }));
}

int Holdings::ownedCount(Class c) const
{
    int n = 0;
    for (size_t i = 0; i < m_hold.size(); ++i)
        if (m_hold[i].owned && classOf(m_props.all()[i].kind) == c)
            ++n;
    return n;
}

void Holdings::log(const std::string& text, long long amount, bool dirty)
{
    m_ledger.push_front({m_day, text, amount, dirty});
    while (m_ledger.size() > kLedgerMax)
        m_ledger.pop_back();
}

void Holdings::addDirty(long long dollars, const std::string& why)
{
    m_dirty = std::max(0LL, m_dirty + dollars);
    log(why, dollars, true);
}

void Holdings::addBank(long long dollars, const std::string& why)
{
    m_bank = std::max(0LL, m_bank + dollars);
    log(why, dollars);
}

bool Holdings::deposit(const Wallet& w, long long dollars, std::string& why)
{
    if (dollars <= 0) {
        why = "Nothing to deposit.";
        return false;
    }
    if (!w.spend || !w.spend(dollars)) {
        why = "You don't have " + money(dollars) + " on you.";
        return false;
    }
    const long long before = m_depositToday;
    m_depositToday += dollars;
    m_bank += dollars;
    log("Cash deposit", dollars);
    // Over the line: the teller files a currency transaction report.
    if (before <= kCtrLine && m_depositToday > kCtrLine) {
        m_audit += 6.0f + 4.0f * float(m_depositToday / kCtrLine);
        why = "Deposited " + money(dollars) + ". Over $10,000 today: the bank filed a report.";
    } else if (m_depositToday > kCtrLine) {
        m_audit += 4.0f * float(dollars) / float(kCtrLine);
        why = "Deposited " + money(dollars) + ". Another report on file.";
    } else {
        why = "Deposited " + money(dollars) + ".";
    }
    return true;
}

bool Holdings::withdraw(const Wallet& w, long long dollars, std::string& why)
{
    if (dollars <= 0 || dollars > m_bank) {
        why = "Not enough in the account.";
        return false;
    }
    m_bank -= dollars;
    if (w.add)
        w.add(dollars);
    log("Cash withdrawal", -dollars);
    why = "Withdrew " + money(dollars) + ".";
    return true;
}

long long Holdings::netWorth(const Wallet& w) const
{
    long long n = m_bank + m_dirty + (w.cash ? w.cash() : 0);
    for (const Holding& h : m_hold)
        if (h.owned)
            n += h.paid + h.safe - h.taxOwed;
    return n;
}

bool Holdings::listed(int id) const
{
    if (id < 0 || size_t(id) >= m_hold.size())
        return false;
    if (m_hold[size_t(id)].owned)
        return false;
    const Property& p = m_props.all()[size_t(id)];
    if (!p.open)
        return false; // its building has no interior yet
    if (p.rentWeek > 0)
        return true; // rental garages always have a unit free
    return mix(nameHash(p.name) ^ uint32_t(std::max(0, week()) * 0x632be5abu)) % 100u < 72u;
}

bool Holdings::payBill(const Wallet& w, long long dollars)
{
    if (dollars <= 0)
        return true;
    if (m_bank >= dollars) {
        m_bank -= dollars;
        return true;
    }
    if (w.spend && w.spend(dollars))
        return true;
    return false;
}

bool Holdings::buy(int id, const Wallet& w, std::string& why)
{
    if (id < 0 || size_t(id) >= m_hold.size()) {
        why = "No such listing.";
        return false;
    }
    const Property& p = m_props.all()[size_t(id)];
    Holding& h = m_hold[size_t(id)];
    if (h.owned) {
        why = "You already own it.";
        return false;
    }
    if (!listed(id)) {
        why = "Off the market this week. Check back next week.";
        return false;
    }
    if (p.rentWeek > 0) {
        if (!payBill(w, p.rentWeek)) {
            why = "The first week's rent is " + money(p.rentWeek) + ".";
            return false;
        }
        log("Rent: " + p.name, -p.rentWeek);
        why = "Rented " + p.name + " (" + money(p.rentWeek) + " a week).";
    } else if (p.price > kWireOver) {
        if (m_bank < p.price) {
            why = "Needs " + money(p.price) + " clean in the bank (you have " + money(m_bank) + "). Deposit cash at a Chased Bank branch.";
            return false;
        }
        m_bank -= p.price;
        log("Bought " + p.name, -p.price);
        why = "Bought " + p.name + " for " + money(p.price) + ".";
    } else {
        if (!payBill(w, p.price)) {
            why = "It's " + money(p.price) + ".";
            return false;
        }
        log("Bought " + p.name, -p.price);
        why = "Bought " + p.name + " for " + money(p.price) + ".";
    }
    h = Holding{};
    h.owned = true;
    h.paid = p.price;
    h.since = std::max(1, m_day);
    h.popularity = 45.0f + 30.0f * dayRoll(p.name, 0, 0x77u);
    return true;
}

long long Holdings::saleValue(int id) const
{
    const Property& p = m_props.all()[size_t(id)];
    return (long long)(std::floor(double(p.price) * kSellKeep / 100.0)) * 100;
}

bool Holdings::sell(int id, std::string& why)
{
    if (!owned(id)) {
        why = "You don't own it.";
        return false;
    }
    const Property& p = m_props.all()[size_t(id)];
    Holding& h = m_hold[size_t(id)];
    if (!h.cars.empty()) {
        why = "Drive your " + std::to_string(h.cars.size()) + (h.cars.size() == 1 ? " car" : " cars") + " out of " + p.name + " first.";
        return false;
    }
    if (h.safe > 0) {
        why = "Empty the safe first (" + money(h.safe) + ").";
        return false;
    }
    const long long back = p.rentWeek > 0 ? 0 : saleValue(id) - h.taxOwed;
    m_bank += back;
    log(p.rentWeek > 0 ? "Gave up " + p.name : "Sold " + p.name, back);
    why = p.rentWeek > 0 ? "Gave up the lease on " + p.name + "." : "Sold " + p.name + " for " + money(back) + " after fees.";
    h = Holding{};
    return true;
}

long long Holdings::collect(int id, const Wallet& w)
{
    if (!owned(id))
        return 0;
    Holding& h = m_hold[size_t(id)];
    const long long amount = h.safe;
    if (amount <= 0)
        return 0;
    const Property& p = m_props.all()[size_t(id)];
    h.safe = 0;
    if (dirtyIncome(p.kind)) {
        m_dirty += amount;
        log("Collected at " + p.name, amount, true);
    } else {
        if (w.add)
            w.add(amount);
        log("Collected at " + p.name, amount);
    }
    return amount;
}

void Holdings::setLaunder(int id, bool on)
{
    if (owned(id) && kindInfo(m_props.all()[size_t(id)].kind).launderFee > 0.0f)
        m_hold[size_t(id)].launder = on;
}

long long Holdings::launderCap(int id) const
{
    const Property& p = m_props.all()[size_t(id)];
    if (kindInfo(p.kind).launderFee <= 0.0f)
        return 0;
    return (long long)(float(p.revenue) * 0.6f / 10.0f) * 10; // a plausible night's extra takings
}

int Holdings::freeSlots(int id) const
{
    if (!owned(id))
        return 0;
    return std::max(0, m_props.all()[size_t(id)].carSlots - int(m_hold[size_t(id)].cars.size()));
}

void Holdings::advanceTo(double gameHours, const Wallet& w)
{
    const int today = int(std::floor(gameHours / 24.0)) + 1;
    if (m_day == 0) {
        m_day = today;
        return;
    }
    // A long sleep or a skipped week: at most two weeks run one by one.
    if (today - m_day > 14)
        m_day = today - 14;
    while (m_day < today)
        runDay(++m_day, w);
}

void Holdings::runDay(int day, const Wallet& w)
{
    // The bank's day: yesterday's deposits are settled; deposits just under the
    // line day after day are what a structuring report looks for.
    if (m_depositToday >= 8000 && m_depositToday <= kCtrLine) {
        if (++m_nearLimitDays >= 3) {
            m_audit += 10.0f;
            m_nearLimitDays = 0;
            note("Chased Bank", "Your account was flagged for structuring (deposits kept just under $10,000).");
        }
    } else {
        m_nearLimitDays = 0;
    }
    m_depositToday = 0;

    long long washed = 0, taxes = 0, earned = 0, dirtyEarned = 0;
    for (size_t i = 0; i < m_hold.size(); ++i) {
        Holding& h = m_hold[i];
        if (!h.owned)
            continue;
        const Property& p = m_props.all()[i];
        const KindInfo& k = kindInfo(p.kind);

        // Rented garages: the week's rent, or the lease ends (cars left there go to the impound).
        if (p.rentWeek > 0) {
            if ((day - h.since) % 7 == 0) {
                if (payBill(w, p.rentWeek)) {
                    log("Rent: " + p.name, -p.rentWeek);
                } else {
                    note("Rent unpaid", p.name + ": the lease ended. Anything parked there was towed.");
                    h = Holding{};
                }
            }
            continue;
        }

        // Crook County's property tax, a day's share.
        const long long tax = (long long)std::ceil(double(p.price) * double(kTaxRate) / 365.0);
        if (payBill(w, tax)) {
            taxes += tax;
        } else {
            h.taxOwed += tax;
            if (h.taxOwed > tax * 60)
                note("Crook County Treasurer", p.name + ": " + money(h.taxOwed) + " in back taxes. A lien is coming.");
        }
        if (h.taxOwed > 0 && m_bank >= h.taxOwed) {
            m_bank -= h.taxOwed;
            log("Back taxes: " + p.name, -h.taxOwed);
            h.taxOwed = 0;
        }

        if (k.revenueMax <= 0)
            continue;
        // Business drifts back toward its level (renovations and promotions move it: E2).
        h.popularity += (55.0f - h.popularity) * 0.06f + (dayRoll(p.name, day, 0x31u) - 0.5f) * 6.0f;
        h.popularity = std::clamp(h.popularity, 5.0f, 100.0f);
        const float busy = std::clamp(h.popularity / 60.0f, 0.4f, 1.35f);
        // Fridays and Saturdays are the big nights for bars and clubs.
        const int weekday = (day - 1) % 7; // day 1 is a Monday
        const bool nightTrade = classOf(p.kind) == Class::Club || p.kind == Kind::Bar || p.kind == Kind::Lounge;
        const float weekend = nightTrade && (weekday == 4 || weekday == 5) ? 1.45f : 1.0f;
        const float jitter = 0.85f + 0.3f * dayRoll(p.name, day, 0x5eu);
        const long long take = (long long)(float(p.revenue) * busy * weekend * jitter);
        h.lastDayTake = int(take);
        const long long cap = (long long)p.revenue * 5;
        const bool racket = dirtyIncome(p.kind);
        if (h.safe + take <= cap) {
            h.safe += take;
        } else {
            const long long fits = std::max(0LL, cap - h.safe);
            h.safe = cap;
            if (racket) {
                if (fits < take)
                    note(p.name, "The safe is full. Come and empty it: nothing more fits.");
            } else {
                // The manager makes a night deposit with what doesn't fit (the bank takes its fee).
                const long long over = (long long)(float(take - fits) * 0.95f);
                m_bank += over;
                log("Night deposit: " + p.name, over);
            }
        }
        (racket ? dirtyEarned : earned) += take;

        // Laundering: a front's books swallow dirty money as extra takings.
        if (h.launder && m_dirty > 0 && k.launderFee > 0.0f) {
            const long long amount = std::min(m_dirty, launderCap(int(i)));
            const long long clean = (long long)(float(amount) * (1.0f - k.launderFee));
            m_dirty -= amount;
            m_bank += clean;
            washed += clean;
            log("Washed through " + p.name, clean);
        }
    }
    if (taxes > 0)
        log("Property tax", -taxes);
    if (earned > 0 || dirtyEarned > 0 || washed > 0) {
        std::string t = "Day " + std::to_string(day) + ":";
        if (earned > 0)
            t += " " + money(earned) + " taken in";
        if (dirtyEarned > 0)
            t += std::string(earned > 0 ? "," : "") + " " + money(dirtyEarned) + " dirty";
        if (washed > 0)
            t += std::string(earned + dirtyEarned > 0 ? "," : "") + " " + money(washed) + " washed clean";
        note("Your businesses", t + ".");
    }

    // The Internal Revenue Circus.
    m_audit = std::max(0.0f, m_audit - 3.0f);
    if (m_audit >= kAuditAt) {
        const long long fine = std::max(5000LL, m_bank * 12 / 100);
        const long long paid = std::min(fine, m_bank);
        m_bank -= paid;
        log("IRC audit penalty", -paid);
        note("Internal Revenue Circus", "Audit closed. Penalty: " + money(paid) + ". They'll be watching.");
        m_audit = 20.0f;
    }
}

std::vector<EmpireNote> Holdings::takeNotes()
{
    std::vector<EmpireNote> out;
    out.swap(m_notes);
    return out;
}

void Holdings::giveForTest(int id)
{
    if (id < 0 || size_t(id) >= m_hold.size())
        return;
    Holding& h = m_hold[size_t(id)];
    h = Holding{};
    h.owned = true;
    h.paid = m_props.all()[size_t(id)].price;
    h.since = std::max(1, m_day);
}

void Holdings::reset()
{
    for (Holding& h : m_hold)
        h = Holding{};
    m_bank = m_dirty = 0;
    m_audit = 0.0f;
    m_depositToday = 0;
    m_nearLimitDays = 0;
    m_day = 0;
    m_ledger.clear();
    m_notes.clear();
}

// Lines:
//   empire money <bank> <dirty> <audit> <day> <depositedToday> <nearLimitDays>
//   empire own <paid> <since> <safe> <popularity> <launder> <taxOwed>\t<name>
//   empire car <model> <paint> <x> <y> <z> <yaw>\t<name>
// Places are saved by name, so a save survives the map's list changing.
void Holdings::save(std::ostream& out) const
{
    out << "empire money " << m_bank << ' ' << m_dirty << ' ' << m_audit << ' ' << m_day << ' ' << m_depositToday << ' '
        << m_nearLimitDays << '\n';
    for (size_t i = 0; i < m_hold.size(); ++i) {
        const Holding& h = m_hold[i];
        if (!h.owned)
            continue;
        const std::string& name = m_props.all()[i].name;
        out << "empire own " << h.paid << ' ' << h.since << ' ' << h.safe << ' ' << h.popularity << ' ' << (h.launder ? 1 : 0) << ' '
            << h.taxOwed << '\t' << name << '\n';
        for (const KeptCar& c : h.cars)
            out << "empire car " << c.model << ' ' << c.paint << ' ' << c.position.x << ' ' << c.position.y << ' ' << c.position.z << ' '
                << c.yaw << '\t' << name << '\n';
    }
}

bool Holdings::loadLine(const std::string& line)
{
    if (line.rfind("empire ", 0) != 0)
        return false;
    const size_t tab = line.find('\t');
    const std::string head = line.substr(0, tab);
    const std::string name = tab == std::string::npos ? std::string() : line.substr(tab + 1);
    std::istringstream in(head);
    std::string word, what;
    in >> word >> what;
    if (what == "money") {
        in >> m_bank >> m_dirty >> m_audit >> m_day >> m_depositToday >> m_nearLimitDays;
        return true;
    }
    const Property* p = m_props.find(name);
    if (!p)
        return true; // a place the map no longer has: dropped
    Holding& h = m_hold[size_t(p->id)];
    if (what == "own") {
        int launder = 0;
        h = Holding{};
        h.owned = true;
        in >> h.paid >> h.since >> h.safe >> h.popularity >> launder >> h.taxOwed;
        h.launder = launder != 0;
    } else if (what == "car" && h.owned) {
        KeptCar c;
        in >> c.model >> c.paint >> c.position.x >> c.position.y >> c.position.z >> c.yaw;
        if (in)
            h.cars.push_back(c);
    }
    return true;
}

} // namespace sandbox::empire
