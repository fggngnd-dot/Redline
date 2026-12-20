#pragma once
// The mini-mart in every gas station's kiosk (shops S2): walk up to the
// counter by the door. E opens the shelf list, N/M choose, E rings it up,
// Backspace walks away. Coffee, snacks, a hoagie from the warmer, energy
// drinks, beer, smokes, cold medicine and bandages (the body's own items, so
// they feed, wake or patch Teo); a filled gas can for a car that ran dry; and
// scratch-off tickets the clerk pays out on the spot (Illinois retailers pay
// prizes up to $600). The fuel side of the counter is here too: prepaying a
// pump ("See cashier") and settling a Gas & Go bill.
//
// Shelf prices are Shy Town street prices (2026); the till adds the tax.

#include "shops/Till.h"
#include "body/Consumables.h"

#include <cstdint>
#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace sandbox {
class Simulation;
class PlaceSystem;
} // namespace sandbox

namespace sandbox::fuel {
class Refuel;
}

namespace sandbox::shops {

class KioskClerks;

enum class RowKind : uint8_t { PayGas, Prepay, Body, GasCan, Scratch };

struct ShelfRow {
    RowKind kind = RowKind::Body;
    std::string label;
    int cents = 0;            // shelf price (prepay: the amount; 0 = fill, a $100 hold)
    TaxClass tax = TaxClass::General;
    body::ItemId item = body::ItemId::Coffee;
    int ticket = 0;           // scratch-offs: which game
    bool header = false;      // a section title ("COUNTER", "HOT & COLD"...), not for sale
};

struct ScratchGame {
    const char* name;
    int price;                // dollars
};
constexpr int kScratchGames = 3;
const ScratchGame& scratchGame(int i);
// What a ticket wins (dollars, 0 = nothing), from a 0..1 roll: real instant-game
// odds (about 1 in 5 wins something; about 55 % paid back on average).
int scratchPrize(int game, float roll);

struct MiniMartInput {
    bool interact = false;
    int browse = 0;
    bool back = false;
};

class MiniMart {
public:
    void update(Simulation& sim, PlaceSystem& places, fuel::Refuel& refuel, const MiniMartInput& in, float dt);

    bool keysTaken() const { return m_keys; }
    bool open() const { return m_open; }
    int site() const { return m_site; }
    const std::vector<ShelfRow>& rows() const { return m_rows; }
    int selected() const { return m_pick; }
    const std::string& prompt() const { return m_prompt; }
    const std::string& toast() const { return m_toast; }
    float toastAge() const { return m_toastAge; }
    const Receipt& lastReceipt() const { return m_last; }
    float receiptAge() const { return m_receiptAge; }
    Till& till() { return m_till; }
    const Till& till() const { return m_till; }

    // The shelves at a station (by its brand; the Gas & Go has less).
    static std::vector<ShelfRow> shelves(const std::string& siteName);

    // The kiosk clerks (optional): no sale while there's no one at the till or after a hold-up.
    const KioskClerks* clerks = nullptr;

    // Stats for the checks and progress: tickets bought, won back.
    int ticketsBought = 0, ticketWinnings = 0;

    void save(std::ostream& out) const;
    bool loadLine(const std::string& line);

private:
    void buildRows(const Simulation& sim, const fuel::Refuel& refuel);
    void buy(Simulation& sim, PlaceSystem& places, fuel::Refuel& refuel, const ShelfRow& row, const glm::vec3& at);
    void say(const std::string& s);

    Till m_till;
    bool m_keys = false, m_open = false;
    int m_site = -1, m_pick = 0;
    std::vector<ShelfRow> m_rows;
    std::string m_prompt, m_toast;
    float m_toastAge = 100.0f;
    Receipt m_last;
    float m_receiptAge = 100.0f;
    uint32_t m_rng = 0x5c7a7c4u;
};

} // namespace sandbox::shops
