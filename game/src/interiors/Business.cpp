#include "interiors/Business.h"

#include <cmath>

#include "Random.h"

#include <array>

namespace sandbox::interiors {

namespace {

struct Info {
    const char* kind;
    float weight; // how common on Shy Town's shopping streets
    std::array<const char*, 8> names;
};

const std::array<Info, kBusinessCount>& infos()
{
    static const std::array<Info, kBusinessCount> t = {{
        {"corner store", 3.0f, {"Quik-E Stop", "Sunrise Food & Liquor", "Lucky Ace Grocery", "Mike's Mini Mart", "24/Heaven", "Kwik Pik", "Lakeside Deli & Grocery", "Shy Town Food Mart"}},
        {"diner", 1.6f, {"Elmer's Grill", "The Greasy Lantern", "Lou's Lunch Counter", "Rise & Dine", "Sammy's Red Hots", "Blue Plate Diner", "The Early Bird", "Night Owl Grill"}},
        {"tavern", 2.0f, {"The Rusty Nail", "Kelly's Tap", "The Last Call", "Two Bit Tavern", "The Sloppy Joe", "Hank's Hideaway", "The Corner Pocket", "Lakefront Lounge"}},
        {"barber shop", 1.2f, {"Clean Cuts", "The Fade Factory", "Sharp & Co. Barbers", "Uncle Ray's Barber", "Blade Runners", "Straight Razor", "Top Notch Cuts", "Lineup Kings"}},
        {"laundromat", 1.0f, {"Suds City", "Spin Cycle", "Wash 'n' Wait", "Bubbles Coin Laundry", "Clean Getaway", "The Lint Trap", "Fluff & Fold", "Lakeside Laundry"}},
        {"boutique", 1.0f, {"Threadbare", "Second Skin", "The Velvet Hanger", "Wear House", "Frock & Roll", "Stitch Witch", "Sew What", "Loop Threads"}},
        {"pharmacy", 0.8f, {"WellGrains Pharmacy", "Pill Hill Drugs", "Neighborhood Rx", "Sickly's Drugs", "Mercy Pharmacy", "Doc's Drugs", "Healthy Ways Rx", "Corner Cure"}},
        {"pizzeria", 1.2f, {"Deep Dish Dan's", "Slice of Shy Town", "Deep Thoughts Pizza", "Tony's Tavern Cut", "Gina's Ovens", "Malnutrition Pizza Co.", "Crust Fund", "Za Za Pizza"}},
        {"bakery", 0.8f, {"Rise Up Bakery", "Paczki Palace", "Kolache King", "The Daily Loaf", "Sweet Crumb", "Butter & Flour", "Oven Lovin'", "Dough Re Mi"}},
        {"hardware store", 0.8f, {"Ace in the Hole Hardware", "Nuts & Bolts", "Handy Andy's", "Tool Time Supply", "The Fix", "Hammer Time", "Bolt & Nut Co.", "True Grit Hardware"}},
        {"pawn shop", 0.7f, {"Cash 4 Gold", "Lucky Strike Pawn", "Second Chance Pawn", "Pawn Stars & Stripes", "EZ Loan", "Hock Shop", "Gold Rush Pawn", "Fast Cash Pawn"}},
    }};
    return t;
}

uint64_t keyOf(const FloorPlan& plan, int unit) { return hashOf(plan.seed, 0xB5B5u, uint64_t(unit + 1)); }

} // namespace

const char* businessKind(Business b) { return infos()[size_t(b)].kind; }

Business businessFor(const FloorPlan& plan, int unit)
{
    Random r(keyOf(plan, unit));
    float total = 0.0f;
    for (const Info& i : infos())
        total += i.weight;
    float x = r.range(0.0f, total);
    for (int k = 0; k < kBusinessCount; ++k) {
        x -= infos()[size_t(k)].weight;
        if (x <= 0.0f)
            return Business(k);
    }
    return Business::CornerStore;
}

std::string businessName(const FloorPlan& plan, int unit)
{
    const Info& i = infos()[size_t(businessFor(plan, unit))];
    Random r(keyOf(plan, unit) ^ 0x4E414D45u);
    return i.names[size_t(r.range(0, int(i.names.size()) - 1))];
}

bool businessSeats(Business b)
{
    return b == Business::Diner || b == Business::Tavern || b == Business::Pizzeria || b == Business::Bakery;
}

void businessHours(Business b, float& open, float& close)
{
    switch (b) {
    case Business::CornerStore: open = 7.0f, close = 23.0f; break; // the liquor store keeps late hours
    case Business::Diner: open = 6.0f, close = 22.0f; break;
    case Business::Tavern: open = 11.0f, close = 2.0f; break;     // Chicago's 2 AM licence
    case Business::Barber: open = 9.0f, close = 19.0f; break;
    case Business::Laundromat: open = 6.0f, close = 23.0f; break;
    case Business::Boutique: open = 10.0f, close = 20.0f; break;
    case Business::Pharmacy: open = 8.0f, close = 22.0f; break;
    case Business::Pizzeria: open = 11.0f, close = 23.5f; break;
    case Business::Bakery: open = 6.0f, close = 17.0f; break;
    case Business::Hardware: open = 8.0f, close = 19.0f; break;
    case Business::Pawn: open = 10.0f, close = 19.0f; break;
    default: open = close = 0.0f; break;
    }
}

bool withinHours(float hour, float open, float close)
{
    if (open == close)
        return true;
    hour = std::fmod(std::fmod(hour, 24.0f) + 24.0f, 24.0f);
    return open < close ? hour >= open && hour < close : hour >= open || hour < close;
}

} // namespace sandbox::interiors
