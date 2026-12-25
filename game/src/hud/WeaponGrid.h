#pragma once
// The weapon grid (HUD milestone H3): Redline's quick weapon select, timed
// and laid out from the reference footage, with our own look.
//
// Hold Tab (pad LB): the world slows to a tenth over 0.3 s and blurs behind a
// 3 x 3 grid. Eight slots sit round the middle, one per kind of weapon:
//
//        THROWABLES   HANDGUNS    SMGS
//        LONGARMS     (middle)    UNARMED
//        MELEE        HEAVY       EQUIPMENT
//
// Push the mouse (or a stick) toward a slot to point at it; the middle shows
// what's in it (name in gold for a weapon, teal for equipment, and what kind
// it is), and a stat card slides in on the right: DAMAGE, ACCURACY,
// HANDLING, RANGE, MODS. A slot holding more than one thing (three long guns)
// cycles with the mouse wheel or Q / E (pad LT / RT). Let go to take it out;
// a click takes it out without closing. RMB (pad RB) flips to the ITEMS tab:
// the same grid full of pocket items, click to use one. X drops the weapon
// pointed at (it lands on the ground as a pickup).
//
// Everything but draw() is pure: tests/HudChecks.cpp drives it.

#include "combat/Weapons.h"

#include <redline/Overlay.h>

#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace redline {
class Renderer;
}
namespace sandbox::combat {
class Combat;
}

namespace sandbox::hud {

// Clockwise from the top; the order the cells sit round the middle.
enum class GridSlot { Handgun, Smg, Unarmed, Equipment, Heavy, Melee, Longarm, Throwable, Count };
constexpr int kGridSlots = int(GridSlot::Count);

const char* slotName(GridSlot s);       // "LONGARMS"
const char* slotSingular(GridSlot s);   // "LONGARM" (for "EMPTY LONGARM")
GridSlot slotOf(combat::WeaponId id);
// What a weapon is, under its brand name: "PUMP SHOTGUN", "FRAG GRENADE".
const char* weaponKind(combat::WeaponId id);
// Grid column / row (0..2) of a slot; the middle (1,1) is the info cell.
glm::ivec2 slotCell(GridSlot s);
// Which slot a push in `dir` points at (y down, like the screen), or -1 inside the dead zone.
int slotToward(glm::vec2 dir, float deadZone);

// Which pocket item (0..7 on a page) sits in a slot's cell, in reading order.
int itemOrder(GridSlot s);
// A pocket item's name without the pack size: "Wallgreed Bandages (3)" -> "Wallgreed Bandages".
std::string itemLabel(const std::string& name);

// The five bars, 0..1 each.
struct GridStats {
    float damage = 0, accuracy = 0, handling = 0, range = 0, mods = 0;
};
GridStats weaponStats(combat::WeaponId id);

// Equipment for the bottom-right slot, filled by whoever owns the gear
// (gear::GearKit::wheelEntries()). `id` comes back in Result::equipGear.
struct GearEntry {
    std::string id, name, blurb, category;
    int icon = 0;   // gear::GearId: 0 binoculars, 1 flashlight ... 28 scuba set (WeaponGrid::gearIcon)
    bool owned = true;
    int count = -1; // -1: not counted (a flashlight); else uses or battery %
};
// What Teo carries, copied from combat::Combat each frame (tests fill it by hand).
struct GridHands {
    bool owned[combat::kWeaponCount] = {true};
    int magazine[combat::kWeaponCount] = {};
    int spare[combat::kWeaponCount] = {};
    int current = 0;
};
GridHands handsOf(const combat::Combat& combat);

// A pocket item for the ITEMS tab (body::ItemId as an int).
struct ItemEntry {
    int id = 0;
    std::string name;
    int count = 0;
};

class WeaponGrid {
public:
    static constexpr float kSlowTo = 0.1f;     // the world's speed while it's open
    static constexpr float kRampIn = 0.3f;     // seconds down to that
    static constexpr float kRampOut = 0.25f;   // and back up after
    static constexpr float kDeadZone = 22.0f;  // pixels of mouse before a slot is picked
    static constexpr float kReach = 120.0f;

    enum class Tab { Weapons, Items };

    struct Input {
        bool held = false;        // Tab / LB
        glm::vec2 mouse{0.0f};    // this frame's mouse movement (pixels)
        glm::vec2 stick{0.0f};    // a pad stick (-1..1, y down), overrides the mouse when pushed
        int cycle = 0;            // -1 / +1: scroll or Q / E
        bool switchTab = false;   // RMB / RB
        bool click = false;       // LMB / A
        bool drop = false;        // X
    };
    struct Result {
        int selectWeapon = -1;    // combat::WeaponId to take out
        std::string equipGear;    // a GearEntry id to take out
        int useItem = -1;         // an ItemEntry id to use
        int dropWeapon = -1;      // combat::WeaponId to throw down
    };

    // One frame, in real seconds (the grid runs at full speed while the world crawls).
    Result update(const Input& in, const GridHands& hands, const std::vector<GearEntry>& gear,
                  const std::vector<ItemEntry>& items, float realDt);
    // Shut straight away (getting in a car's driver seat, a cutscene, dying).
    void close();

    bool open() const { return m_open; }
    float shown() const { return m_shown; }       // 0..1, eased
    float timeScale() const;                      // multiply the world's step
    float backdrop() const { return m_shown; }    // ScreenEffects.backdrop
    Tab tab() const { return m_tab; }
    int hovered() const { return m_hover; }       // slot, -1 none
    // What's in a slot (owned first, in the order they cycle) and which one it's showing.
    struct Entry {
        int weapon = -1;      // combat::WeaponId, or -1
        int gear = -1;        // index into the gear list, or -1
        std::string name, kind;
        bool owned = false;
    };
    const std::vector<Entry>& entries(GridSlot s) const { return m_entries[size_t(s)]; }
    int chosen(GridSlot s) const { return m_chosen[size_t(s)]; }
    const Entry* hoveredEntry() const;
    int itemPage() const { return m_itemPage; }

    void loadFonts();
    // Appends to renderer.overlay.
    void draw(redline::Renderer& renderer, glm::ivec2 size, const GridHands& hands, const std::vector<GearEntry>& gear,
              const std::vector<ItemEntry>& items, bool reduceMotion);

    // Dev: every gear and weapon pictogram on one sheet (--icon-sheet).
    void drawIconSheet(redline::Renderer& renderer, glm::ivec2 size);

private:
    void rebuild(const GridHands& hands, const std::vector<GearEntry>& gear);
    void roundRect(glm::vec2 p, glm::vec2 size, float r, redline::Rgba col);
    void weaponIcon(combat::WeaponId id, glm::vec2 c, float u, redline::Rgba col);
    void gearIcon(int icon, glm::vec2 c, float u, redline::Rgba col);
    void slotIcon(GridSlot s, glm::vec2 c, float u, redline::Rgba col);
    void statCard(glm::vec2 at, float u, const Entry& e, const GridHands& hands, const std::vector<GearEntry>& gear,
                  float alpha);

    bool m_open = false;
    float m_shown = 0.0f;
    float m_slow = 0.0f;   // 0..1 toward kSlowTo
    float m_time = 0.0f;
    Tab m_tab = Tab::Weapons;
    glm::vec2 m_cursor{0.0f};
    int m_hover = -1;
    int m_itemPage = 0;
    float m_card = 0.0f;   // stat card slide 0..1
    float m_cardSince = 0.0f; // seconds the hovered entry has been showing
    int m_cardFor = -2;
    std::vector<Entry> m_entries[kGridSlots];
    int m_chosen[kGridSlots] = {};
    std::string m_itemFlash;   // the last used item, flashed in the middle
    float m_itemFlashAge = 9.0f;

    redline::OverlayCanvas m_canvas;
    bool m_ready = false;
};

} // namespace sandbox::hud
