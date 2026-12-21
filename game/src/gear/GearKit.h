#pragma once
// What Teo owns of his equipment and what state each piece is in: worn down,
// battery left, consumables left, which tool is in his hands and what he has
// on (a mask, headphones, the duffel). Pure data: no drawing, no sound, no
// world. GearSystem uses it each frame; the weapon wheel reads wheelEntries().

#include "gear/Gear.h"

#include <array>
#include <cstdint>
#include <unordered_set>
#include <string>
#include <vector>

namespace sandbox::gear {

struct GearState {
    bool owned = false;
    float condition = 1.0f; // 0..1: worn out at 0 (a tool breaks, a bag tears)
    float charge = 1.0f;    // Battery / Air / Fuel: 0..1 of a full charge (Fuel: of the can)
    int count = 0;          // Consumable: how many are left (wheels, ties, bait, charges)
};

// One entry for a wheel (the HUD thread's ITEMS tab and the stand-in gear wheel).
struct WheelEntry {
    GearId id = GearId::Count;
    std::string name;      // "Snap gun"
    std::string brand;     // "Klikmaster SG-7"
    std::string category;  // "Entry"
    std::string blurb;
    std::string status;    // "73%", "4 wheels", "On", "Worn", "" ...
    int icon = 0;          // stable: == int(id)
    bool owned = false;
    bool active = false;   // in his hands, worn, or switched on
    float level = -1.0f;   // 0..1 battery / count bar (-1: no bar)
};

class GearKit {
public:
    GearKit();

    // Owning things.
    bool owns(GearId id) const { return state(id).owned; }
    void give(GearId id);   // a new one: full charge, the standard count, good as new
    void take(GearId id);   // lost, sold, confiscated
    void giveAll();         // every item and every mask (dev menu, --gear-all)
    bool ownsMask(MaskKind k) const { return (m_masks >> int(k)) & 1u; }
    void giveMask(MaskKind k);

    const GearState& state(GearId id) const { return m_state[size_t(index(id))]; }
    GearState& state(GearId id) { return m_state[size_t(index(id))]; }

    // In his hands (Carry::Hand): Count = nothing (then a weapon or bare fists).
    GearId held() const { return m_held; }
    // Picks a wheel entry: a hand tool goes into his hands (the gun goes away);
    // worn things go on or come off; switches toggle. Returns false if he hasn't got it.
    bool select(GearId id);
    // The HUD thread's weapon grid calls this name: the same as select().
    bool equip(GearId id) { return select(id); }
    void holster() { m_held = GearId::Count; }

    // Worn / switched.
    bool worn(GearId id) const;
    void setWorn(GearId id, bool on);
    MaskKind mask() const { return m_mask; }
    void setMask(MaskKind k) { m_mask = k; }
    bool masked() const { return worn(GearId::Mask); }

    // Use-up: true if there was enough (else nothing happens).
    bool useCount(GearId id, int n = 1);
    void drain(GearId id, float seconds); // battery / air / fuel by time at full draw
    void wear(GearId id, float amount);   // condition
    bool usable(GearId id) const;         // owned, not broken, has charge / count if it needs it
    // Refills (a charger at home, a spare pack, a refill box at a shop).
    void recharge(GearId id) { state(id).charge = 1.0f; }
    void refill(GearId id, int n);

    // The metal detector's finds already dug up (by BuriedFind::uid), so they stay gone.
    const std::unordered_set<uint64_t>& dug() const { return m_dug; }
    void markDug(uint64_t uid) { m_dug.insert(uid); }

    std::vector<WheelEntry> wheelEntries() const;
    std::string statusText(GearId id) const;

    // What he carries (kg) and how much of the duffel's room the stowed tools take (litres).
    float carriedKg() const;
    float duffelLitresUsed() const;
    static constexpr float kDuffelLitres = 90.0f;

    // Save lines ("gear ..."); load() takes one line and says whether it was ours.
    std::vector<std::string> save() const;
    bool load(const std::string& line);

private:
    static int index(GearId id) { return int(id) < kGearCount ? int(id) : 0; }
    std::array<GearState, kGearCount> m_state{};
    std::array<bool, kGearCount> m_worn{};
    GearId m_held = GearId::Count;
    MaskKind m_mask = MaskKind::Balaclava;
    uint32_t m_masks = 0;
    std::unordered_set<uint64_t> m_dug;
};

} // namespace sandbox::gear
