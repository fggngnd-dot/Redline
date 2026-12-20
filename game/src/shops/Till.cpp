#include "shops/Till.h"

#include "places/PlaceSystem.h"

#include <cmath>
#include <cstdio>

namespace sandbox::shops {

float taxRate(TaxClass c)
{
    switch (c) {
    case TaxClass::General: return 0.1025f;
    case TaxClass::Grocery: return 0.01f;
    case TaxClass::Lottery:
    case TaxClass::TaxIncluded: return 0.0f;
    }
    return 0.0f;
}

std::string cents(int c)
{
    char b[32];
    std::snprintf(b, sizeof b, "%s$%d.%02d", c < 0 ? "-" : "", std::abs(c) / 100, std::abs(c) % 100);
    return b;
}

Receipt Till::ring(const std::vector<TillLine>& lines)
{
    Receipt r;
    r.lines = lines;
    int byClass[4] = {};
    for (const TillLine& l : lines) {
        r.subtotal += l.cents * l.qty;
        byClass[int(l.tax)] += l.cents * l.qty;
    }
    for (int k = 0; k < 4; ++k) {
        // In tenths of a cent, so 0.1025 x 199 = 20.3975 rounds to 20, x 200 = 20.5 rounds up to 21.
        const long long mills = std::llround(double(byClass[k]) * double(taxRate(TaxClass(k))) * 1000.0);
        r.tax += int((mills + 500) / 1000);
    }
    r.total = r.subtotal + r.tax;
    return r;
}

bool Till::canPay(const PlaceSystem& places, int total) const
{
    return long(places.cash()) * 100 + m_coins >= total;
}

bool Till::pay(PlaceSystem& places, Receipt& r)
{
    if (!canPay(places, r.total))
        return false;
    r.coinsUsed = std::min(m_coins, r.total);
    const int rest = r.total - r.coinsUsed;
    r.paidDollars = (rest + 99) / 100;
    if (r.paidDollars > 0 && !places.spend(r.paidDollars))
        return false;
    r.changeCents = r.paidDollars * 100 - rest;
    m_coins = m_coins - r.coinsUsed + r.changeCents;
    // Teo doesn't hoard pennies: past a dollar's worth they go back as a bill.
    if (m_coins >= 100) {
        places.addCash(m_coins / 100);
        m_coins %= 100;
    }
    return true;
}

void Till::refund(PlaceSystem& places, int c)
{
    if (c <= 0)
        return;
    m_coins += c;
    places.addCash(m_coins / 100);
    m_coins %= 100;
}

} // namespace sandbox::shops
