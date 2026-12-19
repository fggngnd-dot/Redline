#pragma once
// What Teo owns and what his money is doing: the property empire's rules,
// with nothing drawn and nothing in the world (EmpireWorld puts it there).
//
// Three kinds of money (plan: "Money: cash, dirty and clean"):
//   * Cash on hand: the wallet the rest of the game already uses (the places'
//     PlaceSystem keeps it). Spend it anywhere; lose some when wasted or busted.
//   * Dirty money: heist takes and racket income. It sits in the stash and
//     can't buy property: a seller's lawyer won't take duffel bags.
//   * Clean money: the bank (Chased Bank). Anything over $10,000 is paid by
//     wire from here. Fronts wash dirty money into it each night, for a fee,
//     up to 60% of what the front could plausibly earn itself.
//
// The bank also does what a real one has to: a cash deposit over $10,000 in
// a day files a currency transaction report, and days of deposits just under
// it look like structuring. Both raise the Internal Revenue Circus's interest
// (audit heat); past 70 they audit you and take a fine.
//
// Every game day (body clock, 2 real minutes an hour) each business that
// earns puts the day's profit in its safe, Crook County takes its property
// tax, rented garages charge their week, and the market's listings turn over
// every week.

#include "empire/Properties.h"

#include <cstdint>
#include <deque>
#include <functional>
#include <iosfwd>
#include <string>
#include <vector>

namespace sandbox::empire {

// A car kept at a property (stands at its kerb, or inside, when Teo is near).
struct KeptCar {
    int model = 0;
    uint32_t paint = 0;
    glm::vec3 position{0.0f};
    float yaw = 0.0f;
    uint32_t carId = 0; // the car standing there now (0: not spawned)
};

struct Holding {
    bool owned = false;
    int paid = 0;            // what Teo paid (what selling is measured against)
    int since = 0;           // game day bought
    long long safe = 0;      // money waiting in the safe (dirty for rackets)
    float popularity = 60.0f; // 0..100: how busy it is
    bool launder = false;    // a front: wash dirty money here every night
    long long taxOwed = 0;   // property tax Teo couldn't pay
    int lastDayTake = 0;     // the latest day's profit (for the app)
    std::vector<KeptCar> cars;
};

struct LedgerLine {
    int day = 0;
    std::string text;
    long long amount = 0; // + in, - out
    bool dirty = false;
};

// Something worth a phone banner ("Bialy Orzel Tavern: the safe is full").
struct EmpireNote {
    std::string title, text;
};

// The wallet (cash on hand), kept by the places system: Holdings only asks.
struct Wallet {
    std::function<long long()> cash;
    std::function<bool(long long)> spend; // false (nothing taken) if there isn't enough
    std::function<void(long long)> add;
};

class Holdings {
public:
    explicit Holdings(const Properties& props);

    const Properties& properties() const { return m_props; }
    const Holding& holding(int id) const { return m_hold[size_t(id)]; }
    bool owned(int id) const { return id >= 0 && size_t(id) < m_hold.size() && m_hold[size_t(id)].owned; }
    int ownedCount() const;
    int ownedCount(Class c) const;

    // ---- Money ----
    long long bank() const { return m_bank; }
    long long dirty() const { return m_dirty; }
    float auditHeat() const { return m_audit; }
    void addDirty(long long dollars, const std::string& why);
    void addBank(long long dollars, const std::string& why);
    // Cash on hand into the bank, at a branch. Over $10,000 in a day files a CTR.
    bool deposit(const Wallet& w, long long dollars, std::string& why);
    bool withdraw(const Wallet& w, long long dollars, std::string& why);
    long long depositedToday() const { return m_depositToday; }
    // Everything Teo owns at what he paid, plus his money.
    long long netWorth(const Wallet& w) const;

    // ---- The market ----
    // On the market this week? (About seven in ten listings are; the rest come back later.)
    bool listed(int id) const;
    // Buys it: clean money for anything over $10,000 (cash for less), or a
    // garage's first week's rent. False and `why` if not.
    bool buy(int id, const Wallet& w, std::string& why);
    // Sells it back to the market: the price less a 6% agent and 2% closing
    // costs, into the bank. Kept cars must be driven away first.
    bool sell(int id, std::string& why);
    // What selling would bring.
    long long saleValue(int id) const;
    // Takes what's in its safe: clean money into the wallet, dirty into the stash.
    long long collect(int id, const Wallet& w);
    void setLaunder(int id, bool on);
    // Most a front can wash in a night, and its fee.
    long long launderCap(int id) const;

    // ---- Kept cars ----
    std::vector<KeptCar>& cars(int id) { return m_hold[size_t(id)].cars; }
    int freeSlots(int id) const;

    // ---- Time ----
    // Runs every game day that has passed by `gameHours` (the body clock).
    // The first call only starts the count.
    void advanceTo(double gameHours, const Wallet& w);
    int day() const { return m_day; }
    int week() const { return (m_day - 1) / 7; }

    // Banners for the phone since the last call.
    std::vector<EmpireNote> takeNotes();
    const std::deque<LedgerLine>& ledger() const { return m_ledger; }

    // ---- Saving: "empire ..." lines in the save file ----
    void save(std::ostream& out) const;
    bool loadLine(const std::string& line);
    void reset();

    // For screenshots and checks.
    void giveForTest(int id);

private:
    void runDay(int day, const Wallet& w);
    void log(const std::string& text, long long amount, bool dirty = false);
    void note(const std::string& title, const std::string& text) { m_notes.push_back({title, text}); }
    bool payBill(const Wallet& w, long long dollars);

    const Properties& m_props;
    std::vector<Holding> m_hold;
    long long m_bank = 0, m_dirty = 0;
    float m_audit = 0.0f;
    long long m_depositToday = 0;
    int m_nearLimitDays = 0;   // days in a row of deposits just under the CTR line
    int m_day = 0;             // 0: not started
    std::deque<LedgerLine> m_ledger;
    std::vector<EmpireNote> m_notes;
};

} // namespace sandbox::empire
