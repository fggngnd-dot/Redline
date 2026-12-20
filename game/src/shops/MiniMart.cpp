#include "shops/MiniMart.h"
#include "shops/Clerks.h"

#include "Player.h"
#include "Simulation.h"
#include "World.h"
#include "body/Body.h"
#include "fuel/FuelSystem.h"
#include "fuel/Refuel.h"
#include "places/PlaceSystem.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <ostream>
#include <sstream>

namespace sandbox::shops {

namespace {

float flat(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }

float unit(uint32_t& s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return float(s >> 8) * (1.0f / 16777216.0f);
}

ShelfRow header(const char* t)
{
    ShelfRow r;
    r.header = true;
    r.label = t;
    return r;
}

ShelfRow item(body::ItemId id, const char* label, int c, TaxClass tax)
{
    ShelfRow r;
    r.kind = RowKind::Body;
    r.item = id;
    r.label = label;
    r.cents = c;
    r.tax = tax;
    return r;
}

constexpr int kCanCents = 1799;     // a 2-gallon red plastic can with its spout
constexpr float kCanGallons = 2.0f; // filled with regular by the clerk

} // namespace

const ScratchGame& scratchGame(int i)
{
    static const ScratchGame kGames[kScratchGames] = {
        {"Lucky Shy 7s", 1},
        {"Windy City Riches", 2},
        {"Lake Kaskaw Gold", 5},
    };
    return kGames[std::clamp(i, 0, kScratchGames - 1)];
}

int scratchPrize(int game, float roll)
{
    // Prizes as multiples of the ticket's price, with their odds (1 in n). Overall
    // about 1 in 5 wins something; about 54 % comes back, as real instant games pay.
    struct Tier {
        int times;
        float oneIn;
    };
    static const Tier kTiers[] = {{500, 60000.0f}, {100, 2500.0f}, {20, 250.0f}, {10, 100.0f}, {4, 50.0f}, {2, 15.0f}, {1, 10.0f}};
    const int price = scratchGame(game).price;
    float edge = 0.0f;
    for (const Tier& t : kTiers) {
        edge += 1.0f / t.oneIn;
        if (roll < edge)
            return t.times * price;
    }
    return 0;
}

std::vector<ShelfRow> MiniMart::shelves(const std::string& siteName)
{
    using body::ItemId;
    const bool cheap = fuel::brandInfo(siteName).cashOnly; // the Gas & Go: a cooler, a rack, cash only
    const float mark = cheap ? 1.08f : 1.0f;                 // (and a little dearer: nowhere else open)
    auto p = [&](int c) { return int(std::lround(float(c) * mark)); };
    std::vector<ShelfRow> rows;
    rows.push_back(header("HOT & COLD"));
    rows.push_back(item(ItemId::Coffee, "Coffee, 20 oz", p(229), TaxClass::General));
    if (!cheap)
        rows.push_back(item(ItemId::Hoagie, "Hoagie from the warmer", p(649), TaxClass::General));
    rows.push_back(item(ItemId::EnergyDrink, "Volt energy drink, 16 oz", p(349), TaxClass::General));
    rows.push_back(item(ItemId::Beer, "Tallboy beer, 24 oz", p(329), TaxClass::General));
    rows.push_back(header("SNACKS"));
    rows.push_back(item(ItemId::Donut, "Glazed donut", p(189), TaxClass::Grocery));
    rows.push_back(item(ItemId::CandyBar, "Candy bar", p(219), TaxClass::General));
    rows.push_back(item(ItemId::ChipsBag, "Bag of chips", p(249), TaxClass::Grocery));
    rows.push_back(item(ItemId::Banana, "Banana", p(79), TaxClass::Grocery));
    rows.push_back(header("BEHIND THE COUNTER"));
    rows.push_back(item(ItemId::Cigarettes, "Marlbozo Reds, pack of 20", p(1475), TaxClass::General));
    if (!cheap)
        rows.push_back(item(ItemId::NicotinePatch, "QuitSmart patches, 7", p(3699), TaxClass::General));
    rows.push_back(item(ItemId::ColdMedicine, "NyQuell cold & flu, 6", p(1099), TaxClass::General));
    rows.push_back(item(ItemId::Bandage, "Wallgreed bandages, 3", p(549), TaxClass::General));
    rows.push_back(header("AUTO"));
    {
        ShelfRow r;
        r.kind = RowKind::GasCan;
        r.label = "2-gal gas can, filled with regular";
        r.cents = p(kCanCents);
        rows.push_back(r);
    }
    rows.push_back(header("LOTTERY"));
    for (int g = 0; g < kScratchGames; ++g) {
        ShelfRow r;
        r.kind = RowKind::Scratch;
        r.ticket = g;
        r.label = std::string("$") + std::to_string(scratchGame(g).price) + " scratch-off: " + scratchGame(g).name;
        r.cents = scratchGame(g).price * 100;
        r.tax = TaxClass::Lottery;
        rows.push_back(r);
    }
    return rows;
}

void MiniMart::say(const std::string& s)
{
    m_toast = s;
    m_toastAge = 0.0f;
}

void MiniMart::buildRows(const Simulation& sim, const fuel::Refuel& refuel)
{
    const auto& sites = sim.world().fuelSites();
    m_rows.clear();
    if (m_site < 0 || m_site >= int(sites.size()))
        return;
    const float owed = refuel.owedAt(m_site);
    const int pump = refuel.prepayPump(m_site);
    if (owed > 0.0f || pump >= 0) {
        m_rows.push_back(header("FUEL"));
        if (owed > 0.0f) {
            ShelfRow r;
            r.kind = RowKind::PayGas;
            char b[64];
            std::snprintf(b, sizeof b, "Pay for the gas: $%.2f", double(owed));
            r.label = b;
            r.cents = int(std::lround(owed * 100.0f));
            r.tax = TaxClass::TaxIncluded;
            m_rows.push_back(r);
        }
        if (pump >= 0)
            for (int i = 0; i < fuel::Refuel::kPrepayChoices; ++i) {
                ShelfRow r;
                r.kind = RowKind::Prepay;
                const float a = fuel::Refuel::prepayAmount(i);
                r.cents = int(a * 100.0f);
                r.tax = TaxClass::TaxIncluded;
                r.label = a > 0.0f ? "Pump " + std::to_string(pump + 1) + ": $" + std::to_string(int(a)) + " prepay"
                                   : "Pump " + std::to_string(pump + 1) + ": fill it up ($100 hold)";
                m_rows.push_back(r);
            }
    }
    for (ShelfRow& r : shelves(sites[size_t(m_site)].name)) {
        if (r.kind == RowKind::GasCan) // + the fuel in it, at today's regular price
            r.cents += int(std::lround(fuel::pricePerGallon(sites[size_t(m_site)].name, fuel::Grade::Regular, refuel.day()) * kCanGallons * 100.0f));
        m_rows.push_back(r);
    }
}

void MiniMart::update(Simulation& sim, PlaceSystem& places, fuel::Refuel& refuel, const MiniMartInput& in, float dt)
{
    m_toastAge += dt;
    m_receiptAge += dt;
    m_keys = false;
    m_prompt.clear();
    const World& world = sim.world();
    const auto& sites = world.fuelSites();
    int at = -1;
    if (!sim.playerCar() && sim.player().state() == Player::State::OnFoot) {
        const glm::vec3 me = sim.player().feet();
        for (size_t i = 0; i < sites.size() && at < 0; ++i) {
            if (glm::length(glm::vec2(me.x, me.z) - sites[i].centre) > 45.0f)
                continue;
            if (flat(me, fuel::Refuel::counterPoint(world, sites[i])) < 1.7f)
                at = int(i);
        }
    }
    if (at < 0) {
        m_open = false;
        m_site = -1;
        return;
    }
    // Burnt out, or the clerk fled the fire: closed.
    for (const fuel::Station& st : sim.fuel().stations())
        if (st.site == at && (st.kioskBurnt || st.kioskBurning)) {
            m_open = false;
            m_prompt = st.kioskBurning ? "The store's on fire!" : "Closed: burnt out";
            return;
        }
    if (clerks && !clerks->serving(sim, at)) {
        m_open = false;
        m_site = at;
        const HoldUpStage stage = clerks->state(size_t(at)).stage;
        if (stage == HoldUpStage::None || stage == HoldUpStage::Over)
            m_prompt = "Closed: the police are taking statements";
        return; // (a hold-up under way: the clerk's own prompts)
    }
    m_keys = true;
    if (at != m_site)
        m_open = false;
    m_site = at;
    const glm::vec3 counter = fuel::Refuel::counterPoint(world, sites[size_t(at)]);
    if (!m_open) {
        const float owed = refuel.owedAt(at);
        m_prompt = owed > 0.0f ? "E  Pay for your gas" : refuel.prepayPump(at) >= 0 ? "E  Prepay at the counter" : "E  Shop";
        if (in.interact) {
            m_open = true;
            buildRows(sim, refuel);
            m_pick = 0;
            while (m_pick < int(m_rows.size()) && m_rows[size_t(m_pick)].header)
                ++m_pick;
        }
        return;
    }
    buildRows(sim, refuel);
    if (in.back || m_rows.empty()) {
        m_open = false;
        return;
    }
    // N / M through the rows, over the section titles.
    if (in.browse != 0) {
        const int n = int(m_rows.size());
        int p = m_pick;
        for (int k = 0; k < n; ++k) {
            p = (p + in.browse + n) % n;
            if (!m_rows[size_t(p)].header)
                break;
        }
        m_pick = p;
    }
    m_pick = std::clamp(m_pick, 0, int(m_rows.size()) - 1);
    m_prompt = "N / M choose    E buy    Backspace leave";
    if (in.interact && !m_rows[size_t(m_pick)].header)
        buy(sim, places, refuel, m_rows[size_t(m_pick)], counter);
}

void MiniMart::buy(Simulation& sim, PlaceSystem& places, fuel::Refuel& refuel, const ShelfRow& row, const glm::vec3& at)
{
    const glm::vec3 till = at + glm::vec3(0.0f, 1.0f, 0.0f);
    switch (row.kind) {
    case RowKind::PayGas:
        refuel.payOwed(places, till);
        return;
    case RowKind::Prepay:
        if (refuel.prepay(places, float(row.cents) / 100.0f, till))
            m_open = false; // off to the pump
        return;
    default: break;
    }
    std::vector<TillLine> lines;
    const auto& sites = sim.world().fuelSites();
    if (row.kind == RowKind::GasCan) {
        const int fuelCents = int(std::lround(fuel::pricePerGallon(sites[size_t(m_site)].name, fuel::Grade::Regular, refuel.day()) * kCanGallons * 100.0f));
        lines.push_back({"Gas can, 2 gal", row.cents - fuelCents, 1, TaxClass::General});
        lines.push_back({"Regular, 2.000 gal", fuelCents, 1, TaxClass::TaxIncluded});
    } else {
        lines.push_back({row.label, row.cents, 1, row.tax});
    }
    Receipt r = Till::ring(lines);
    if (!m_till.pay(places, r)) {
        say("Not enough cash: that's " + cents(r.total) + ".");
        return;
    }
    m_last = r;
    m_receiptAge = 0.0f;
    places.noteSound(PlaceSoundKind::Sale, till, row.kind != RowKind::Scratch);
    sim.noteCustomer(at);
    std::string line;
    switch (row.kind) {
    case RowKind::Body: {
        body::Body& b = sim.body();
        const body::ItemInfo& info = body::itemInfo(row.item);
        if (info.kind == body::ItemKind::Pocket) {
            b.stock(row.item, info.pocketCount);
            line = "Bought " + row.label + ". (I: your pocket, U: use)";
        } else {
            line = b.use(row.item);
        }
        break;
    }
    case RowKind::GasCan:
        refuel.addCan(kCanGallons);
        line = "A filled 2-gal gas can. Walk it to the car's filler and press E.";
        break;
    case RowKind::Scratch: {
        ++ticketsBought;
        const int won = scratchPrize(row.ticket, unit(m_rng));
        if (won > 0) {
            ticketWinnings += won;
            places.addCash(won);
            line = std::string(scratchGame(row.ticket).name) + ": winner! $" + std::to_string(won) +
                   (won > 600 ? ". Over $600: the lottery office downtown pays it." : ". The clerk pays out.");
        } else {
            line = std::string(scratchGame(row.ticket).name) + ": not a winner.";
        }
        break;
    }
    default: break;
    }
    say(line + "  " + cents(r.total));
}

void MiniMart::save(std::ostream& out) const
{
    out << "shop_wallet " << m_till.coins() << ' ' << ticketsBought << ' ' << ticketWinnings << '\n';
}

bool MiniMart::loadLine(const std::string& line)
{
    if (line.rfind("shop_wallet ", 0) != 0)
        return false;
    std::istringstream in(line.substr(12));
    int coins = 0;
    in >> coins >> ticketsBought >> ticketWinnings;
    m_till.setCoins(coins);
    return true;
}

} // namespace sandbox::shops
