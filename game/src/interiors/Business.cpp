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
        {"liquor store", 1.1f, {"Sunset Liquors", "Bottoms Up Liquor", "Last Stop Package", "The Thirsty Owl", "Booze Brothers", "Lucky Ace Liquors", "Proof Positive", "Corner Cork"}},
        {"tattoo parlour", 0.6f, {"Ink Slingers", "Needle & Thread Tattoo", "Second Skin Ink", "Lakeside Tattoo Co.", "Black Anchor Tattoo", "Ink Inc.", "Thick Skin Studio", "Ten Needles"}},
        {"carry-out", 1.2f, {"Golden Wok", "Wing Kingdom", "Hot Box Chicken", "Gyro Hero", "Taco Fiesta", "Big Mama's Rib Tips", "Lucky Dragon Carry-Out", "Polish Pete's"}},
        {"cocktail lounge", 0.7f, {"The Velvet Rope", "Neon Moon", "Blue Hour", "The Copper Still", "Midnight Velvet", "Club Static", "The Smoke Ring", "Dusk Till Dawn"}},
    }};
    return t;
}

uint64_t keyOf(uint64_t seed, int unit) { return hashOf(seed, 0xB5B5u, uint64_t(unit + 1)); }
uint64_t keyOf(const FloorPlan& plan, int unit) { return keyOf(plan.seed, unit); }

} // namespace

const char* businessKind(Business b) { return infos()[size_t(b)].kind; }

Business businessFor(const FloorPlan& plan, int unit) { return businessAt(plan.seed, unit); }

std::string businessName(const FloorPlan& plan, int unit) { return businessNameAt(plan.seed, unit); }

Business businessAt(uint64_t planSeed, int unit)
{
    Random r(keyOf(planSeed, unit));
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

std::string businessNameAt(uint64_t planSeed, int unit)
{
    const Info& i = infos()[size_t(businessAt(planSeed, unit))];
    Random r(keyOf(planSeed, unit) ^ 0x4E414D45u);
    return i.names[size_t(r.range(0, int(i.names.size()) - 1))];
}

bool businessSeats(Business b)
{
    return b == Business::Diner || b == Business::Tavern || b == Business::Pizzeria || b == Business::Bakery || b == Business::Lounge ||
           b == Business::Takeout;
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
    case Business::Liquor: open = 8.0f, close = 2.0f; break;     // packaged goods to the 2 AM licence
    case Business::Tattoo: open = 12.0f, close = 23.0f; break;
    case Business::Takeout: open = 11.0f, close = 3.0f; break;   // the late-night wing window
    case Business::Lounge: open = 17.0f, close = 4.0f; break;    // a 4 AM licence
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
