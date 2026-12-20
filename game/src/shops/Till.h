#pragma once
// The till every shop rings up on (shops S2): the barbers, tattoo parlours and
// clothing stores of the body thread use it too.
//
// Prices are shelf prices in cents; the till adds Shy Town's sales tax by what
// the thing is, the way a Chicago register does (2026):
//   General merchandise, prepared food, candy, soft drinks, alcohol, tobacco:
//     10.25 % (Illinois 6.25 + Cook County 1.75 + city 1.25 + RTA 1.0).
//   Groceries (chips, fruit, bakery, milk): 1 % (the state's 1 % grocery tax
//     ended on 1 January 2026; the city kept its own 1 %).
//   Lottery tickets: no sales tax.
//   Fuel: priced with its taxes in (the pump's price).
// The wallet holds whole dollars (PlaceSystem::cash()); the coins from the
// change ride in Teo's pocket and go toward the next sale.

#include <string>
#include <vector>

namespace sandbox {
class PlaceSystem;
}

namespace sandbox::shops {

enum class TaxClass : unsigned char { General, Grocery, Lottery, TaxIncluded };
float taxRate(TaxClass c);

struct TillLine {
    std::string label;
    int cents = 0; // each
    int qty = 1;
    TaxClass tax = TaxClass::General;
};

struct Receipt {
    std::vector<TillLine> lines;
    int subtotal = 0, tax = 0, total = 0; // cents
    int paidDollars = 0;                  // bills out of the wallet
    int coinsUsed = 0, changeCents = 0;   // pocket change in, change back
};

// "$12.34"
std::string cents(int c);

class Till {
public:
    // What `lines` come to (tax rounded half up per class, like a register).
    static Receipt ring(const std::vector<TillLine>& lines);
    // Pays for it: pocket change first, then whole dollars from the wallet;
    // the change goes back in the pocket. False (nothing taken) if it's short.
    bool pay(PlaceSystem& places, Receipt& r);
    // Money back (a refund, a cancelled prepay): dollars to the wallet, cents to the pocket.
    void refund(PlaceSystem& places, int cents);
    // Can Teo cover `total` cents?
    bool canPay(const PlaceSystem& places, int total) const;

    int coins() const { return m_coins; } // cents in Teo's pocket (0..99 after a sale)
    void setCoins(int c) { m_coins = c < 0 ? 0 : c; }

private:
    int m_coins = 0;
};

} // namespace sandbox::shops
