#include "empire/EmpireApps.h"

#include "empire/Empire.h"
#include "phone/Phone.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace sandbox::empire {

namespace {

using phone::AppRow;

std::string distanceText(float metres)
{
    char buf[32];
    if (metres < 1000.0f)
        std::snprintf(buf, sizeof buf, "%d m", int(std::round(metres / 10.0f)) * 10);
    else
        std::snprintf(buf, sizeof buf, "%.1f km", double(metres) / 1000.0);
    return buf;
}

// A page is built as rows plus what each row does; rows() and select() build
// the same page, so the cursor's row and its action always line up.
struct Page {
    std::vector<AppRow> rows;
    std::vector<std::function<void()>> act;  // select
    std::vector<std::function<void(int)>> turn; // left / right
    void header(const std::string& t) { add({t, "", "", 0, true}); }
    void add(AppRow r, std::function<void()> a = {}, std::function<void(int)> s = {})
    {
        rows.push_back(std::move(r));
        act.push_back(std::move(a));
        turn.push_back(std::move(s));
    }
};

uint32_t classColor(Class c)
{
    switch (c) {
    case Class::Home: return 0x3aa76d;
    case Class::Garage: return 0x6f7c8c;
    case Class::Front: return 0xe0a22a;
    case Class::Club: return 0xb04ad6;
    case Class::Racket: return 0xc8402f;
    }
    return 0x888888;
}

// ---------------------------------------------------------------------------
// Zellout

class Zellout final : public phone::PhoneApp {
public:
    explicit Zellout(Empire& e) : m_e(e) {}
    const char* name() const override { return "Zellout"; }
    uint32_t color() const override { return 0x1f6fe0; }
    const char* glyph() const override { return "Z"; }
    int badge() const override
    {
        // Safes worth emptying (a full racket safe can't take more).
        int n = 0;
        const Holdings& h = m_e.holdings();
        for (const Property& p : m_e.properties().all())
            if (h.owned(p.id) && dirtyIncome(p.kind) && h.holding(p.id).safe >= (long long)p.revenue * 5)
                ++n;
        return n;
    }
    std::string title() const override
    {
        switch (m_page) {
        case Mode::Menu: return "ZELLOUT";
        case Mode::List: return listTitle();
        case Mode::Detail: return m_e.properties().all()[size_t(m_sel)].name;
        }
        return "ZELLOUT";
    }
    std::string footer() const override
    {
        const Holdings& h = m_e.holdings();
        return "Bank " + moneyShort(h.bank()) + "   Cash " + moneyShort(m_e.wallet().cash ? m_e.wallet().cash() : 0) + "   Dirty " +
               moneyShort(h.dirty());
    }
    void opened() override { m_message.clear(); }
    void rows(std::vector<AppRow>& out) const override
    {
        Page p;
        build(p);
        out = p.rows;
    }
    void select(int row) override
    {
        Page p;
        build(p);
        if (row >= 0 && size_t(row) < p.act.size() && p.act[size_t(row)])
            p.act[size_t(row)]();
    }
    void side(int row, int dir) override
    {
        Page p;
        build(p);
        if (row >= 0 && size_t(row) < p.turn.size() && p.turn[size_t(row)])
            p.turn[size_t(row)](dir);
    }
    bool back() override
    {
        m_message.clear();
        m_confirmSell = false;
        if (m_page == Mode::Detail) {
            m_page = m_fromList ? Mode::List : Mode::Menu;
            return true;
        }
        if (m_page == Mode::List) {
            m_page = Mode::Menu;
            return true;
        }
        return false;
    }

private:
    enum class Mode { Menu, List, Detail };
    enum class Filter { Mine, Homes, Safehouses, Garages, Businesses, Clubs, OffMarket };
    enum class Sort { Nearest, Cheapest, Dearest };

    bool matches(const Property& p) const
    {
        const Holdings& h = m_e.holdings();
        const Class c = classOf(p.kind);
        switch (m_filter) {
        case Filter::Mine: return h.owned(p.id);
        case Filter::Homes: return c == Class::Home && p.kind != Kind::Safehouse;
        case Filter::Safehouses: return p.kind == Kind::Safehouse;
        case Filter::Garages: return c == Class::Garage;
        case Filter::Businesses: return c == Class::Front;
        case Filter::Clubs: return c == Class::Club;
        case Filter::OffMarket: return c == Class::Racket;
        }
        return false;
    }
    std::string listTitle() const
    {
        static const char* names[] = {"MY PROPERTIES", "HOMES", "SAFEHOUSES", "GARAGES", "BUSINESSES", "NIGHTCLUBS", "OFF-MARKET"};
        return names[int(m_filter)];
    }
    int countFor(Filter f, bool listedOnly) const
    {
        const Filter keep = m_filter;
        const_cast<Zellout*>(this)->m_filter = f;
        int n = 0;
        for (const Property& p : m_e.properties().all())
            if (matches(p) && (!listedOnly || m_e.holdings().listed(p.id)))
                ++n;
        const_cast<Zellout*>(this)->m_filter = keep;
        return n;
    }

    void build(Page& page) const
    {
        if (!m_message.empty())
            page.header(m_message);
        switch (m_page) {
        case Mode::Menu: buildMenu(page); break;
        case Mode::List: buildList(page); break;
        case Mode::Detail: buildDetail(page); break;
        }
    }

    void buildMenu(Page& page) const
    {
        Zellout* self = const_cast<Zellout*>(this);
        auto open = [self](Filter f) {
            return [self, f] {
                self->m_filter = f;
                self->m_page = Mode::List;
                self->m_message.clear();
            };
        };
        const Holdings& h = m_e.holdings();
        page.header("YOURS");
        page.add({"My properties", h.ownedCount() ? "Safes, kept cars, what each earns" : "Nothing yet", std::to_string(h.ownedCount()),
                  0x1f6fe0},
                 open(Filter::Mine));
        page.header("FOR SALE IN SHY TOWN AND THE COUNTIES");
        page.add({"Homes", "Apartments, condos, lofts, houses, mansions", std::to_string(countFor(Filter::Homes, true)),
                  classColor(Class::Home)},
                 open(Filter::Homes));
        page.add({"Safehouses", "Cheap, run-down, out of the way", std::to_string(countFor(Filter::Safehouses, true)), 0x2d7f57},
                 open(Filter::Safehouses));
        page.add({"Garages for rent", "Lock-ups and car vaults, by the week", std::to_string(countFor(Filter::Garages, true)),
                  classColor(Class::Garage)},
                 open(Filter::Garages));
        page.add({"Businesses", "Bars, diners, car washes, motels...", std::to_string(countFor(Filter::Businesses, true)),
                  classColor(Class::Front)},
                 open(Filter::Businesses));
        page.add({"Nightclubs", "The biggest fronts in town", std::to_string(countFor(Filter::Clubs, true)), classColor(Class::Club)},
                 open(Filter::Clubs));
        page.add({"Off-market deals", "Chop shops, tow yards, pawn, a still", std::to_string(countFor(Filter::OffMarket, true)),
                  classColor(Class::Racket)},
                 open(Filter::OffMarket));
    }

    void buildList(Page& page) const
    {
        Zellout* self = const_cast<Zellout*>(this);
        static const char* sorts[] = {"NEAREST", "CHEAPEST", "DEAREST"};
        page.header(std::string("SORTED ") + sorts[int(m_sort)] + "  (LEFT / RIGHT)");
        const Holdings& h = m_e.holdings();
        std::vector<const Property*> list;
        for (const Property& p : m_e.properties().all())
            if (matches(p) && (m_filter == Filter::Mine || h.owned(p.id) || h.listed(p.id)))
                list.push_back(&p);
        auto price = [](const Property* p) { return p->rentWeek > 0 ? p->rentWeek * 52 : p->price; };
        std::stable_sort(list.begin(), list.end(), [&](const Property* a, const Property* b) {
            switch (m_sort) {
            case Sort::Cheapest: return price(a) < price(b);
            case Sort::Dearest: return price(a) > price(b);
            default: return m_e.distanceTo(*a) < m_e.distanceTo(*b);
            }
        });
        if (list.empty())
            page.header(m_filter == Filter::Mine ? "YOU DON'T OWN ANYTHING YET" : "NOTHING LISTED THIS WEEK");
        auto turn = [self](int dir) { self->m_sort = Sort((int(self->m_sort) + dir + 3) % 3); };
        for (const Property* p : list) {
            const Holding& st = h.holding(p->id);
            std::string right, detail = std::string(kindInfo(p->kind).name) + " - " + p->area + " - " + distanceText(m_e.distanceTo(*p));
            if (st.owned) {
                right = earns(p->kind) ? "safe " + moneyShort(st.safe) : "Yours";
            } else {
                right = p->rentWeek > 0 ? moneyShort(p->rentWeek) + "/wk" : moneyShort(p->price);
            }
            const int id = p->id;
            page.add({p->name, detail, right, classColor(classOf(p->kind))},
                     [self, id] {
                         self->m_sel = id;
                         self->m_page = Mode::Detail;
                         self->m_fromList = true;
                         self->m_confirmSell = false;
                         self->m_message.clear();
                     },
                     turn);
        }
    }

    void buildDetail(Page& page) const
    {
        Zellout* self = const_cast<Zellout*>(this);
        Holdings& h = m_e.holdings();
        const Property& p = m_e.properties().all()[size_t(m_sel)];
        const Holding& st = h.holding(p.id);
        const KindInfo& k = kindInfo(p.kind);
        const int id = p.id;
        page.header(std::string(k.name) + " - " + p.area + " - " + distanceText(m_e.distanceTo(p)) + " away");
        if (!p.note.empty())
            page.add({p.note, "", "", 0});
        if (p.rentWeek > 0)
            page.add({"Rent", "Paid every week from your bank, or cash", money(p.rentWeek) + "/wk"});
        else
            page.add({st.owned ? "You paid" : "Asking price", st.owned ? "Selling brings " + money(h.saleValue(id)) + " after fees" : "",
                      money(st.owned ? st.paid : p.price)});
        if (p.carSlots > 0)
            page.add({"Parking", st.owned ? std::to_string(st.cars.size()) + " kept here now" : "Cars left at its kerb spots are kept",
                      std::to_string(p.carSlots) + (p.carSlots == 1 ? " car" : " cars")});
        if (p.revenue > 0)
            page.add({"Earns", dirtyIncome(p.kind) ? "Dirty money: it goes in the stash" : "A normal day's profit, into its safe",
                      "~" + money(p.revenue) + "/day"});
        if (k.launderFee > 0.0f) {
            char fee[16];
            std::snprintf(fee, sizeof fee, "%d%%", int(std::round(k.launderFee * 100.0f)));
            page.add({"Washes dirty money", "Up to " + money(h.launderCap(id)) + " a night, the books keep " + fee, fee});
        }
        if (p.price > 0)
            page.add({"Property tax", "Crook County, paid daily from the bank", money((long long)std::ceil(p.price * 0.021)) + "/yr"});

        page.header(st.owned ? "YOURS SINCE DAY " + std::to_string(st.since) : (h.listed(id) ? "FOR SALE" : "OFF THE MARKET THIS WEEK"));
        if (st.owned) {
            if (k.revenueMax > 0) {
                char pop[16];
                std::snprintf(pop, sizeof pop, "%d%%", int(std::round(st.popularity)));
                page.add({"Safe", "Collect it at the door. Last night: " + money(st.lastDayTake), money(st.safe)});
                page.add({"Business", "How busy it's been", pop});
            }
            if (k.launderFee > 0.0f)
                page.add({"Wash money here tonight", h.dirty() > 0 ? money(h.dirty()) + " dirty in the stash" : "The stash is empty",
                          st.launder ? "ON" : "OFF", st.launder ? 0x2fb35a : 0x9aa0a8},
                         [self, id] { self->m_e.holdings().setLaunder(id, !self->m_e.holdings().holding(id).launder); },
                         [self, id](int) { self->m_e.holdings().setLaunder(id, !self->m_e.holdings().holding(id).launder); });
            if (st.taxOwed > 0)
                page.add({"Back taxes owed", "Paid as soon as the bank can", money(st.taxOwed), 0xc8402f});
        }
        page.add({"Set GPS to it", "", "", 0},
                 [self, &p] {
                     if (self->m_e.onWaypoint)
                         self->m_e.onWaypoint({p.door.x, p.door.z});
                     self->m_message = "GPS SET";
                 });
        if (st.owned) {
            const std::string what = p.rentWeek > 0 ? "Give up the lease" : "Sell for " + money(h.saleValue(id));
            page.add({m_confirmSell ? "Press again to confirm" : what, m_confirmSell ? what : "Agent 6%, closing 2%", "", 0xc8402f},
                     [self, id] {
                         if (!self->m_confirmSell) {
                             self->m_confirmSell = true;
                             return;
                         }
                         std::string why;
                         const bool ok = self->m_e.holdings().sell(id, why);
                         self->m_confirmSell = false;
                         self->m_message = why;
                         if (ok && self->m_e.onPersist)
                             self->m_e.onPersist();
                     });
        } else if (h.listed(id)) {
            const bool wire = p.rentWeek == 0 && p.price > 10000;
            page.add({p.rentWeek > 0 ? "Rent it" : "Buy it", wire ? "Wired from your Chased account" : "Paid from the bank, or cash",
                      p.rentWeek > 0 ? money(p.rentWeek) + "/wk" : money(p.price), 0x2fb35a},
                     [self, id] {
                         std::string why;
                         const bool ok = self->m_e.holdings().buy(id, self->m_e.wallet(), why);
                         self->m_message = why;
                         if (ok && self->m_e.onPersist)
                             self->m_e.onPersist();
                     });
        }
    }

    Empire& m_e;
    Mode m_page = Mode::Menu;
    Filter m_filter = Filter::Homes;
    Sort m_sort = Sort::Nearest;
    int m_sel = 0;
    bool m_fromList = false;
    bool m_confirmSell = false;
    std::string m_message;
};

// ---------------------------------------------------------------------------
// Chased

class Chased final : public phone::PhoneApp {
public:
    explicit Chased(Empire& e) : m_e(e) {}
    const char* name() const override { return "Chased"; }
    uint32_t color() const override { return 0x0b4a8b; }
    const char* glyph() const override { return "C"; }
    std::string title() const override
    {
        switch (m_page) {
        case Mode::Deposit: return "DEPOSIT CASH";
        case Mode::Withdraw: return "WITHDRAW CASH";
        case Mode::Activity: return "ACTIVITY";
        default: return "CHASED";
        }
    }
    void opened() override
    {
        m_page = Mode::Accounts;
        m_message.clear();
    }
    void rows(std::vector<AppRow>& out) const override
    {
        Page p;
        build(p);
        out = p.rows;
    }
    void select(int row) override
    {
        Page p;
        build(p);
        if (row >= 0 && size_t(row) < p.act.size() && p.act[size_t(row)])
            p.act[size_t(row)]();
    }
    bool back() override
    {
        m_message.clear();
        if (m_page != Mode::Accounts) {
            m_page = Mode::Accounts;
            return true;
        }
        return false;
    }

private:
    enum class Mode { Accounts, Deposit, Withdraw, Activity };

    void build(Page& page) const
    {
        Chased* self = const_cast<Chased*>(this);
        Holdings& h = m_e.holdings();
        const Wallet& w = m_e.wallet();
        const long long cash = w.cash ? w.cash() : 0;
        if (!m_message.empty())
            page.header(m_message);
        float branchDist = 0.0f;
        const Branch* branch = m_e.nearestBranch(&branchDist);
        const bool there = m_e.atBranch();
        switch (m_page) {
        case Mode::Accounts: {
            page.header("ACCOUNTS");
            page.add({"Checking", "Clean money: buys property by wire", money(h.bank()), 0x0b4a8b});
            page.add({"Cash on you", "Lose some if you're wasted or busted", money(cash), 0x2fb35a});
            page.add({"The stash", "Dirty money: wash it through a front", money(h.dirty()), 0xc8402f});
            page.add({"Net worth", "Everything you own, at what you paid", moneyShort(h.netWorth(w))});
            page.header("BANKING");
            const std::string where = there ? "At " + branch->name : branch ? "Cash needs a branch: " + branch->name + ", " +
                                                                                   distanceText(branchDist)
                                                                         : "No branch";
            page.add({"Deposit cash", where, ""}, [self] {
                self->m_page = Mode::Deposit;
                self->m_message.clear();
            });
            page.add({"Withdraw cash", where, ""}, [self] {
                self->m_page = Mode::Withdraw;
                self->m_message.clear();
            });
            page.add({"Recent activity", "", std::to_string(h.ledger().size())}, [self] {
                self->m_page = Mode::Activity;
                self->m_message.clear();
            });
            if (branch)
                page.add({"GPS to the nearest branch", branch->name, distanceText(branchDist)}, [self, branch] {
                    if (self->m_e.onWaypoint)
                        self->m_e.onWaypoint(branch->position);
                    self->m_message = "GPS SET";
                });
            page.header("COMPLIANCE");
            const float heat = h.auditHeat();
            page.add({"Internal Revenue Circus", "Cash deposits over $10,000 a day file a report",
                      heat < 25.0f ? "Quiet" : heat < 50.0f ? "Curious" : "Circling", heat < 25.0f ? 0x2fb35a : heat < 50.0f ? 0xe0a22a : 0xc8402f});
            break;
        }
        case Mode::Deposit:
        case Mode::Withdraw: {
            const bool in = m_page == Mode::Deposit;
            if (!there) {
                page.header("ONLY AT A CHASED BRANCH");
                if (branch)
                    page.add({"GPS to " + branch->name, distanceText(branchDist) + " away", ""}, [self, branch] {
                        if (self->m_e.onWaypoint)
                            self->m_e.onWaypoint(branch->position);
                        self->m_message = "GPS SET";
                    });
                break;
            }
            page.header(in ? "TODAY: " + money(h.depositedToday()) + " DEPOSITED" : "IN CHECKING: " + money(h.bank()));
            const long long amounts[] = {1000, 5000, 9000, 10000, 25000};
            for (long long a : amounts) {
                page.add({money(a), in && h.depositedToday() + a > 10000 ? "Over $10,000 today: the bank files a report" : "", ""},
                         [self, a, in] { self->move(a, in); });
            }
            const long long all = in ? cash : h.bank();
            if (all > 0)
                page.add({"Everything", money(all), ""}, [self, all, in] { self->move(all, in); });
            break;
        }
        case Mode::Activity: {
            if (h.ledger().empty())
                page.header("NOTHING YET");
            for (const LedgerLine& l : h.ledger())
                page.add({l.text, "Day " + std::to_string(l.day) + (l.dirty ? " - dirty" : ""), (l.amount >= 0 ? "+" : "") + moneyShort(l.amount),
                          l.amount >= 0 ? 0x2fb35a : 0xc8402f});
            break;
        }
        }
    }

    void move(long long amount, bool in)
    {
        std::string why;
        const bool ok = in ? m_e.holdings().deposit(m_e.wallet(), amount, why) : m_e.holdings().withdraw(m_e.wallet(), amount, why);
        m_message = why;
        if (ok && m_e.onPersist)
            m_e.onPersist();
    }

    Empire& m_e;
    Mode m_page = Mode::Accounts;
    std::string m_message;
};

} // namespace

std::unique_ptr<phone::PhoneApp> makeZellout(Empire& empire) { return std::make_unique<Zellout>(empire); }
std::unique_ptr<phone::PhoneApp> makeChased(Empire& empire) { return std::make_unique<Chased>(empire); }

} // namespace sandbox::empire
