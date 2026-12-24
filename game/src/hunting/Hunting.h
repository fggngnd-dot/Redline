#pragma once

// Hunting: the calendar and its seasons, the licence, skinning what you
// shoot and what the pelt is worth (a clean shot with the right gun makes
// a perfect pelt; a car or a shotgun to a deer makes a poor one), selling
// at Ironback Outdoor World and buying rifles, bows and ammo there,
// poaching and the game warden, the hunter's eye for reading tracks, and
// the legendary animals.
//
// Pure simulation, stepped with the rest at 60 Hz. HuntingView draws its HUD.

#include "Fishing.h"
#include "wildlife/Wildlife.h"

#include <array>
#include <cstdint>
#include <deque>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace sandbox {
class World;
namespace combat {
class Combat;
}
} // namespace sandbox

namespace sandbox::hunting {

struct HuntingInput {
    bool interact = false;     // E pressed: skin, pick up, talk to the clerk
    bool interactHeld = false; // E held (skinning takes a few seconds)
    bool sense = false;        // C held: the hunter's eye
    int menuPick = -1;         // in the store: a number key
    bool menuClose = false;
    FishingInput fishing;      // the rod (W8)
};

// A pickup's (or flatbed's) bed, where a carcass can ride (W7). Filled in by the game each step.
struct TruckBed {
    uint32_t car = 0;
    glm::vec3 centre{0.0f};       // the middle of the bed, on top of its floor
    glm::vec3 tail{0.0f};         // where you stand at the tailgate
    glm::vec3 carPosition{0.0f};
    glm::quat carRotation{1.0f, 0.0f, 0.0f, 0.0f};
    float length = 1.6f, width = 1.4f; // inside
};

struct HuntingContext {
    const World* world = nullptr;
    wildlife::WildlifeSystem* wildlife = nullptr;
    combat::Combat* combat = nullptr;
    glm::vec3 player{0.0f};
    float playerYaw = 0.0f;
    bool onFoot = true;
    float time = 0.0f;
    float dayOfYear = -1.0f;        // the weather's calendar (W7: one calendar for the whole game); < 1: the old own one
    std::vector<TruckBed> beds;     // truck beds near the player
};

enum class PeltQuality { Poor = 1, Good = 2, Perfect = 3 };
const char* qualityName(PeltQuality q);

struct Pelt {
    wildlife::SpeciesId species = wildlife::SpeciesId::Whitetail;
    PeltQuality quality = PeltQuality::Good;
    int legendary = -1;
    bool poached = false;
    bool bird = false;
    wildlife::BirdKind birdKind = wildlife::BirdKind::Crow;
    bool snake = false;
    wildlife::SnakeKind snakeKind = wildlife::SnakeKind::RatSnake;
    int value = 0; // what the store pays, dollars
    std::string name() const;
};

struct StoreItem {
    const char* name;
    const char* blurb;
    int price;
};

// A month and day from the game's calendar. One game day is 24 real minutes.
struct GameDate {
    int dayOfYear = 290; // 1 = January 1st
    const char* monthName() const;
    int dayOfMonth() const;
};

class Hunting {
public:
    Hunting();

    void step(const HuntingInput& in, const HuntingContext& ctx, std::vector<wildlife::AnimalDeath> deaths, float dt);

    // The player's money (a wallet for now: the economy comes later).
    int cash() const { return m_cash; }
    void addCash(int dollars) { m_cash += dollars; }
    void setCash(int dollars) { m_cash = dollars; } // one wallet: the game keeps this in step with PlaceSystem's
    bool licence() const { return m_licence; }
    void giveLicence() { m_licence = true; }
    const std::vector<Pelt>& pelts() const { return m_pelts; }

    // Health (animals bite).
    float playerHealth() const { return m_health; }
    void playerHurt(float damage, wildlife::SpeciesId by, const char* what = nullptr);
    void mauled();

    // The calendar.
    GameDate date() const;
    // The calendar the rest of the game keeps (the season clock, which a
    // past year can fix to its own date): the HUD, the phone and the hunting
    // seasons follow it. 0..365 (0 = January 1st); -1 = the hunting clock's own.
    void setCalendarDay(float dayOfYear) { m_calendarDay = dayOfYear; }
    // Is it legal to hunt this right now (with a licence)? `why` gets a reason if not.
    bool inSeason(wildlife::SpeciesId species, std::string* why = nullptr) const;
    std::string seasonsToday() const; // "Deer, elk, bear open"

    // The store.
    bool storeOpen() const { return m_storeOpen; }
    const std::vector<StoreItem>& storeItems() const { return m_items; }
    // The rod and the creel (W8).
    Fishing& fishing() { return m_fishing; }
    const Fishing& fishing() const { return m_fishing; }
    int peltsValue() const;
    // Whole carcasses Earl would buy right now (in your truck out front or dragged to the
    // counter), refreshed while the counter is open (W7).
    struct CarcassOffer {
        int count = 0;
        int value = 0;
    };
    const CarcassOffer& carcassOffer() const { return m_carcassOffer; }

    // HUD: a line of what you can do here ("Hold E to skin the elk"), how far
    // through skinning you are, and messages that come and go.
    const std::string& prompt() const { return m_prompt; }
    float progress() const { return m_progress; }
    struct Message {
        std::string text;
        float time;
        bool important;
    };
    const std::deque<Message>& messages() const { return m_messages; }
    float now() const { return m_time; }
    // The hunter's eye: what the tracks at your feet say.
    const std::string& trackReading() const { return m_trackReading; }
    // The game warden is after you for poaching: seconds of "heat" left, and the fine.
    float wardenHeat() const { return m_wardenHeat; }
    int fine() const { return m_fine; }
    // Legendary animals: hunted yet? Known where (Earl told you)?
    bool legendaryTaken(int i) const { return m_legendaryTaken[size_t(i)]; }
    bool legendaryKnown(int i) const { return m_legendaryKnown[size_t(i)]; }
    glm::vec3 legendaryArea(int i) const { return m_legendaryArea[size_t(i)]; }
    int kills(wildlife::SpeciesId s) const { return m_kills[size_t(s)]; }
    bool senseOn() const { return m_sense; }
    // Wildlife W7: hauling and grading.
    // The carcass being dragged (0 = none) and how hard going it is (0..1: slows you down).
    uint32_t dragging() const { return m_dragging; }
    float burden() const { return m_burden; }
    // Through the hunter's eye: the animal you're looking at and how fine it is ("3-star whitetail buck, 85 m").
    const std::string& study() const { return m_study; }
    // What a whole carcass fetches at the counter: the hide by its grade, the meat if it's fresh.
    int carcassValue(const wildlife::Animal& a) const;

    void say(const std::string& text, bool important = false);

private:
    float m_calendarDay = -1.0f; // setCalendarDay
    void skinning(const HuntingInput& in, const HuntingContext& ctx, float dt);
    void store(const HuntingInput& in, const HuntingContext& ctx);
    void buy(int index, const HuntingContext& ctx);
    void readTracks(const HuntingContext& ctx);
    void legendaries(const HuntingContext& ctx, float dt);
    PeltQuality judge(const wildlife::Animal& a, const wildlife::SpeciesInfo& s) const;
    // The carcass at your feet, the one you're dragging, truck beds (W7). True if it set the prompt.
    bool hauling(const HuntingInput& in, const HuntingContext& ctx, float dt);
    void studyAnimal(const HuntingContext& ctx);
    int sellCarcasses(const HuntingContext& ctx, bool sell = true);

    float m_time = 0.0f;
    float m_startDay = 290.0f;
    int m_cash = 600;
    bool m_licence = false;
    float m_health = 100.0f;
    float m_sinceHurt = 99.0f;
    std::vector<Pelt> m_pelts;
    std::vector<StoreItem> m_items;
    bool m_storeOpen = false;
    bool m_sense = false;
    std::string m_prompt, m_trackReading;
    float m_progress = 0.0f;
    uint32_t m_skinning = 0;   // the carcass being skinned
    std::deque<Message> m_messages;
    float m_wardenHeat = 0.0f;
    int m_fine = 0;
    std::array<bool, wildlife::kLegendaryCount> m_legendaryTaken{}, m_legendaryKnown{}, m_legendaryHinted{};
    std::array<glm::vec3, wildlife::kLegendaryCount> m_legendaryArea{};
    bool m_areasFound = false;
    std::array<int, wildlife::kSpeciesCount> m_kills{};
    float m_trackTimer = 0.0f;
    float m_skinTime = 0.0f;
    std::vector<uint32_t> m_poached; // animals killed illegally
    int m_taleIndex = 0;
    std::array<float, wildlife::kLegendaryCount> m_legendaryCooldown{};
    // W7.
    float m_day = -1.0f;
    uint32_t m_dragging = 0;
    float m_burden = 0.0f;
    float m_held = 0.0f;       // seconds E has been held this press
    bool m_wasHeld = false;
    bool m_tap = false;        // E pressed and let go quickly this step
    CarcassOffer m_carcassOffer;
    Fishing m_fishing;
    bool m_spent = false;      // this press already did a job (field dressing): wait for E to come up
    std::string m_study;
};

} // namespace sandbox::hunting
