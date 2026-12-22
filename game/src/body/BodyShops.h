#pragma once
// Where the body's needs get met: food and drink, smokes and medicine,
// workouts, haircuts and tattoos, meetings and therapy, cats, a back-alley
// doctor, a dealer on the corner, and the hospitals' emergency rooms.
//
// Some sell from the hand-built places (Portly's counter, the 7-Elevated
// register); the rest stand on the streets around the start of the game:
// a street-food cart, storefronts with their own sign, door and awning set
// into the front of a building, a doorway in a side street, a person on a
// corner. Walk up to the counter: the menu opens; N / M to choose, E to buy.
// Prices come out of the same wallet as the places (PlaceSystem::cash()).
//
// For now each storefront is a walk-up counter at the door; full interiors
// for them can come later from the places kit.

#include "body/Consumables.h"

#include <cstdint>
#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace sandbox {
class Simulation;
class PlaceSystem;
class World;
} // namespace sandbox

namespace sandbox::body {

enum class VendorId : int {
    Portlys, SevenElevated, ShadyDog, DryHeave, IronLung, InkClippers, SecondWind, CatCafe, AlleyDoc, Dealer, Hospital,
    SkinDeep, LuckyNeedle, // tattoo parlours (LB3)
    JewelersThrow,         // the jewelry counter (LB4)
    HairForceOne, FadeRunner, // barbershops (LB2)
    Count
};

enum class VendorLook : int {
    Counter,    // inside a hand-built place (nothing extra to draw)
    Cart,       // a street-food cart with an umbrella
    Storefront, // a shopfront set into a building: sign, door, window, awning
    Doorway,    // a steel door with a bare red bulb and a small sign
    Person,     // someone on a corner (nothing extra to draw)
    Hospital,   // the emergency-room doors of a hospital (nothing extra to draw)
};

// What E does on a menu row.
enum class MenuAction : int {
    Buy,       // pay and get it
    Page,      // open another page of the menu (option = the page); free
    InkSize,   // tattoo parlour: small / medium / large
    InkTilt,   // tattoo parlour: straight / tilted
    FlashSet,  // tattoo parlour: several designs in one sitting (option = index into flashSets())
    Metal,     // parlour piercings / jeweler: gold / silver / black steel
};

struct MenuEntry {
    ItemId item;
    int option = 0;    // haircut / beard style, tattoo order (body/Ink.h tattooOption)
    std::string label;
    int price = 0;     // dollars (charged when bought)
    MenuAction action = MenuAction::Buy;
};

struct Vendor {
    VendorId id = VendorId::ShadyDog;
    VendorLook look = VendorLook::Storefront;
    std::string name;       // shown on the menu
    const char* sign = "";  // the sign's text (Signs.cpp), "" for none
    glm::vec3 front{0.0f};  // the middle of the shopfront at the foot of the wall (or the cart's centre)
    glm::vec3 out{0.0f, 0.0f, 1.0f}; // facing the street
    float width = 5.0f;     // of the shopfront
    glm::vec3 counter{0.0f};// where the customer stands to buy
    glm::vec3 staffFeet{0.0f};
    float staffYaw = 0.0f;
    int staffLook = 0;
    bool placed = false;    // front / counter found on the ground (needs collision near it)
    int place = -1;         // the hand-built place it sells from (PlaceSystem index), or -1
    int station = -1;       // hospitals: which station
    uint32_t staffId = 0;
    bool staffHere = false;
};

struct ShopInput {
    bool interact = false; // E pressed
    int browse = 0;        // -1 up (N), +1 down (M)
};

class BodyShops {
public:
    explicit BodyShops(const World& world);

    void update(Simulation& sim, PlaceSystem& places, const ShopInput& in, float dt);
    // People were all cleared (dev menu reset): staff come back as you approach.
    void forgetStaff()
    {
        for (Vendor& v : m_vendors)
            v.staffHere = false;
    }
    void shutdown(Simulation& sim);

    const std::vector<Vendor>& vendors() const { return m_vendors; }
    // The vendor whose menu is open (-1: none), its menu and the highlighted row.
    int openVendor() const { return m_open; }
    const std::vector<MenuEntry>& menu() const { return m_menu; }
    int selected() const { return m_selected; }
    // E and N / M belong to the menu while it's open.
    bool keysTaken() const { return m_open >= 0; }
    const std::string& note() const { return m_note; }  // under the menu ("Closed after the robbery")
    const std::string& message() const { return m_message; }
    float messageAge() const { return m_messageAge; }

    // Screenshots and the dev menu: stand at a vendor's counter (index into vendors()).
    void teleport(Simulation& sim, int vendor);
    int find(VendorId id) const;
    int page() const { return m_page; }

    static constexpr int kPageSpots = 1, kPageSets = 2, kPageRemove = 3, kPagePierce = 4, kPageSpot = 100;
    // Barber pages (LB2): cuts (fades and crops), styled and long, curls/coils/braids/locs, beards, colour.
    static constexpr int kPageCuts = 5, kPageStyled = 6, kPageTextured = 7, kPageBeard = 8, kPageColour = 9;

private:
    void place(Simulation& sim, Vendor& v);
    void buildMenu(const Simulation& sim, const Vendor& v);
    void buy(Simulation& sim, PlaceSystem& places, const Vendor& v, const MenuEntry& e);
    void parlourMenu(const Simulation& sim);
    void barberMenu(const Simulation& sim, bool withInk); // the chair: pages of cuts, beards, colour
    void jewelryRows(const Simulation& sim, bool piercings); // the metal switch, what's for sale, what he can take off
    bool act(const MenuEntry& e); // free rows (pages, size, angle): true if handled
    void say(const std::string& s);

    std::vector<Vendor> m_vendors;
    int m_open = -1;
    std::vector<MenuEntry> m_menu;
    int m_selected = 0;
    // Tattoo parlour pages: 0 the counter, kPageSpots the spots, kPageSets flash sets,
    // kPageRemove laser removal, kPagePierce piercings, kPageSpot + spot that spot's designs.
    int m_page = 0;
    int m_inkSize = 1;  // InkSize
    int m_inkTilt = 0;  // degrees
    int m_metal = 0;    // JewelMetal
    std::string m_note, m_message;
    float m_messageAge = 100.0f;
};

} // namespace sandbox::body
