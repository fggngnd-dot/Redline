#include "body/Consumables.h"

#include <array>
#include <cstddef>

namespace sandbox::body {

const char* substanceName(Substance s)
{
    switch (s) {
    case Substance::Nicotine: return "nicotine";
    case Substance::Alcohol: return "alcohol";
    case Substance::Rush: return "Rush";
    case Substance::Haze: return "Haze";
    case Substance::Painkillers: return "painkillers";
    default: return "?";
    }
}

const char* cravingLine(Substance s)
{
    switch (s) {
    case Substance::Nicotine: return "You'd kill for a cigarette.";
    case Substance::Alcohol: return "Your hands won't stop shaking. A drink would fix that.";
    case Substance::Rush: return "Everything is grey and slow. You need a bump of Rush.";
    case Substance::Haze: return "You can't settle. A little Haze would take the edge off.";
    case Substance::Painkillers: return "Your skin crawls. Just one more pill...";
    default: return "";
    }
}

namespace {

using K = ItemKind;
using S = Substance;
constexpr S kNone = S::Count;

// id, name, price, kind, kcal, health, stamina, focus, substance, dose, poison, stress, pocket, line
const std::array<ItemInfo, kItemCount> kItems{{
    {ItemId::ItalianBeef, "Italian beef, dipped, hot giardiniera", 9, K::Food, 780, 45, 25, 5, kNone, 0, 0.0f, -4, 0,
     "\"One beef, dipped, hot!\" Messy, perfect, gone in four bites."},
    {ItemId::BeefCombo, "Beef & sausage combo with fries", 14, K::Food, 1350, 70, 40, 0, kNone, 0, 0.0f, -6, 0,
     "A combo and a pile of fries. You'll need a nap."},
    {ItemId::PolishSausage, "Maxwell Street Polish", 7, K::Food, 640, 35, 20, 0, kNone, 0, 0.0f, -3, 0,
     "Grilled onions, mustard, a sport pepper. Classic."},
    {ItemId::CheeseFries, "Cheese fries", 5, K::Food, 520, 20, 15, 0, kNone, 0, 0.0f, -2, 0, "Salty, cheesy, gone."},
    {ItemId::ShadyDog, "Shady Dog (don't ask what's in it)", 4, K::Food, 420, 25, 15, 0, kNone, 0, 0.22f, -2, 0,
     "It was warm. Mostly."},
    {ItemId::ChiliCheeseFries, "Chili cheese fries", 5, K::Food, 690, 30, 15, 0, kNone, 0, 0.18f, -2, 0,
     "The chili has been on since Tuesday."},
    {ItemId::MysteryGyro, "Mystery-meat gyro", 6, K::Food, 720, 40, 20, 0, kNone, 0, 0.35f, -2, 0,
     "Tasty. Suspiciously tasty."},
    {ItemId::Hoagie, "Turkey hoagie (sealed, mostly fresh)", 7, K::Food, 560, 35, 20, 0, kNone, 0, 0.03f, 0, 0,
     "Cold, squashed, fine."},
    {ItemId::Donut, "Drunkin' Donuts glazed", 2, K::Food, 260, 8, 12, 4, kNone, 0, 0.0f, -2, 0, "Sugar rush."},
    {ItemId::CandyBar, "Snackers bar", 2, K::Food, 250, 6, 14, 2, kNone, 0, 0.0f, -1, 0, "Gone in two bites."},
    {ItemId::ChipsBag, "Lazy's chips", 2, K::Food, 300, 8, 8, 0, kNone, 0, 0.0f, -1, 0, "Crunchy and empty."},
    {ItemId::Banana, "Banana", 1, K::Food, 105, 6, 10, 2, kNone, 0, 0.0f, 0, 0, "Healthy choice."},
    {ItemId::Coffee, "Coffee, black", 2, K::Drink, 5, 0, 8, 22, kNone, 0, 0.0f, 2, 0, "Hot, bitter, awake."},
    {ItemId::EnergyDrink, "Red Bullet energy drink", 3, K::Drink, 160, 0, 30, 15, kNone, 0, 0.0f, 4, 0,
     "Your heart is doing something interesting."},
    {ItemId::ProteinShake, "Protein shake", 6, K::Drink, 300, 15, 25, 0, kNone, 0, 0.0f, 0, 0, "Chalky. Gains."},
    {ItemId::Salad, "Kale power bowl", 9, K::Food, 380, 30, 20, 6, kNone, 0, 0.0f, -2, 0, "You feel virtuous."},
    {ItemId::Beer, "Old Stylish lager", 5, K::Drink, 150, 0, 0, -2, S::Alcohol, 1.0f, 0.0f, -6, 0, "Cold one."},
    {ItemId::Whiskey, "Whiskey, neat", 8, K::Drink, 100, 0, 0, -4, S::Alcohol, 1.4f, 0.0f, -8, 0, "Warm all the way down."},
    {ItemId::Malice, "Shot of Malice (Shy Town's bitter liqueur)", 6, K::Drink, 90, 0, 0, -4, S::Alcohol, 1.3f, 0.0f, -6, 0,
     "Tastes like regret and grapefruit. Everybody's first face is the same."},
    {ItemId::Cigarettes, "Marlbozo Reds (20)", 11, K::Pocket, 0, 0, -1, 4, S::Nicotine, 1.0f, 0.0f, -8, 20,
     "You light up. Your shoulders drop an inch."},
    {ItemId::NicotinePatch, "QuitSmart patches (7)", 30, K::Pocket, 0, 0, 0, 0, S::Nicotine, 0.0f, 0.0f, -3, 7,
     "You slap on a patch. The edge comes off, slowly."},
    {ItemId::ColdMedicine, "NyQuell cold & flu (6)", 9, K::Pocket, 0, 0, 0, -4, kNone, 0, 0.0f, 0, 6,
     "Cherry-flavoured relief."},
    {ItemId::Painkillers, "Oxynil painkillers (10)", 25, K::Pocket, 0, 0, 0, -3, S::Painkillers, 1.0f, 0.0f, -10, 10,
     "The pain goes somewhere far away."},
    {ItemId::Bandage, "Wallgreed bandages (3)", 6, K::Pocket, 0, 0, 0, 0, kNone, 0, 0.0f, 0, 3,
     "You wrap it tight. The bleeding slows."},
    {ItemId::Rush, "Rush (a gram)", 60, K::Pocket, 0, 0, 30, 25, S::Rush, 1.0f, 0.0f, -10, 2,
     "Your teeth buzz. You could run through a wall."},
    {ItemId::Haze, "Haze (an eighth)", 25, K::Pocket, 0, 0, -5, -5, S::Haze, 1.0f, 0.0f, -30, 4,
     "Everything is... fine. Everything is really fine."},
    {ItemId::Vial9, "Vial No. 9 (experimental)", 800, K::Pocket, 0, 0, 0, 0, kNone, 0, 0.0f, 0, 1,
     "You push the plunger. Something blue goes in."},
    {ItemId::Workout, "Workout session (1 hour)", 15, K::Service, -450, 0, -25, 5, kNone, 0, 0.0f, -12, 0,
     "Iron Lung Gym: an hour of lifting and cardio. You're dripping."},
    {ItemId::Meeting, "Support group meeting (1 hour)", 0, K::Service, 0, 0, 0, 5, kNone, 0, 0.0f, -15, 0,
     "Folding chairs, bad coffee, good people. You share. It helps."},
    {ItemId::Therapy, "Therapy session (1 hour)", 150, K::Service, 0, 0, 0, 10, kNone, 0, 0.0f, -45, 0,
     "You talk. She listens. You leave lighter."},
    {ItemId::Rehab, "Rehab program (3 days)", 4500, K::Service, 0, 30, 30, 30, kNone, 0, 0.0f, -40, 0,
     "Three days of sweats, group sessions and oatmeal. You walk out clean."},
    {ItemId::CatCafe, "Time with the cats (30 min)", 12, K::Service, 0, 0, 0, 6, kNone, 0, 0.0f, -25, 0,
     "A fat orange cat named Gary falls asleep on you. Stress melts."},
    {ItemId::Jukebox, "Play three songs on the jukebox", 1, K::Service, 0, 0, 0, 2, kNone, 0, 0.0f, -18, 0,
     "Your songs come on. The whole bar sings the chorus."},
    {ItemId::Haircut, "Haircut", 25, K::Service, 0, 0, 0, 0, kNone, 0, 0.0f, -4, 0, "Fresh cut. Looking sharp."},
    {ItemId::BeardTrim, "Beard trim and shape", 15, K::Service, 0, 0, 0, 0, kNone, 0, 0.0f, -3, 0, "Neat."},
    {ItemId::Shave, "Hot towel shave", 15, K::Service, 0, 0, 0, 0, kNone, 0, 0.0f, -5, 0, "Smooth as a baby."},
    {ItemId::Tattoo, "Tattoo", 180, K::Service, 0, 0, 0, 0, kNone, 0, 0.0f, 3, 0, "It stings. It's forever."},
    {ItemId::HospitalCare, "Emergency room treatment", 250, K::Service, 0, 40, 0, 0, kNone, 0, 0.0f, -5, 0,
     "Stitched, set, scanned and billed."},
    {ItemId::AlleyPatchUp, "Patch-up, no questions asked", 200, K::Service, 0, 25, 0, 0, kNone, 0, 0.0f, 0, 0,
     "A kitchen table, a bottle of vodka, steady hands. Mostly steady."},
    {ItemId::TattooRemoval, "Tattoo removal", 40, K::Service, 0, 0, 0, 0, kNone, 0, 0.0f, 0, 0,
     "One pass of the laser and it's gone. Clean skin."},
    // Street vendors
    {ItemId::Paleta, "Paleta de mango con chile", 3, K::Food, 110, 3, 10, 2, kNone, 0, 0.0f, -3, 0,
     "Sweet, sour, a kick of chile. The bells were worth chasing."},
    {ItemId::Elote, "Elote: mayo, cotija, chile, lime", 5, K::Food, 290, 14, 14, 0, kNone, 0, 0.02f, -3, 0,
     "Corn in your teeth for the rest of the day. No regrets."},
    {ItemId::Esquites, "Esquites in a cup", 5, K::Food, 320, 15, 14, 0, kNone, 0, 0.02f, -3, 0,
     "A cup of corn, butter, mayo, cheese and chile. Spoon it fast."},
    {ItemId::Tamales, "Half a dozen tamales from the cooler", 8, K::Food, 780, 40, 25, 0, kNone, 0, 0.05f, -5, 0,
     "Still hot, wrapped in foil. The best thing that happened tonight."},
    {ItemId::ChampurradoCup, "Champurrado", 3, K::Drink, 220, 4, 10, 4, kNone, 0, 0.0f, -4, 0,
     "Thick, hot chocolate and masa. Warms you to the bones."},
    {ItemId::ChicagoDog, "Hot dog, dragged through the garden", 5, K::Food, 430, 22, 15, 0, kNone, 0, 0.04f, -3, 0,
     "Mustard, relish, onion, tomato, pickle, sport peppers, celery salt. No ketchup."},
    {ItemId::IceCreamBar, "Choco Tako from the truck", 4, K::Food, 300, 3, 12, 0, kNone, 0, 0.0f, -4, 0,
     "Half melted before you got it open. Still a Choco Tako."},
    {ItemId::SnoCone, "Rainbow sno-cone", 3, K::Food, 150, 0, 10, 2, kNone, 0, 0.0f, -2, 0,
     "Your tongue is three colours now."},
    {ItemId::StreetWiser, "StreetWiser (this week's issue)", 3, K::Service, 0, 0, 0, 2, kNone, 0, 0.0f, -6, 0,
     "\"God bless, have a good one.\" Half the price goes to the vendor."},
    {ItemId::Shower, "Hot shower", 0, K::Service, 0, 0, 3, 4, kNone, 0, 0.0f, -6, 0,
     "Hot water, cheap soap. You feel human again."},
    {ItemId::Surgery, "Orthopaedic surgery on an old break", 6500, K::Service, 0, 0, 0, 0, kNone, 0, 0.0f, 5, 0,
     "Plates, screws and a week of physio squeezed into a day. It finally feels right."},
    {ItemId::Piercing, "Piercing", 70, K::Service, 0, 0, 0, 0, kNone, 0, 0.0f, 3, 0,
     "A quick sting. Salt-water soaks twice a day, and keep it out of the lake."},
    {ItemId::Jewel, "Jewelry", 300, K::Service, 0, 0, 0, 0, kNone, 0, 0.0f, -2, 0,
     "Boxed, then straight on."},
    {ItemId::TakeOff, "Take it off", 0, K::Service, 0, 0, 0, 0, kNone, 0, 0.0f, 0, 0, ""},
    {ItemId::HairDye, "Hair colour", 60, K::Service, 0, 0, 0, 0, kNone, 0, 0.0f, -2, 0,
     "Foils, forty minutes under the dryer, a rinse. Take a look."},
}};

} // namespace

const ItemInfo& itemInfo(ItemId id)
{
    const int i = int(id);
    return kItems[size_t(i >= 0 && i < kItemCount ? i : 0)];
}

} // namespace sandbox::body
