#include "interiors/HandBuilt.h"

#include "Random.h"
#include "furniture/FurnitureStock.h"

#include <algorithm>
#include <initializer_list>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace sandbox::interiors {

namespace {

using F = FurnitureId;

// Where a rule holds.
enum Where : uint32_t {
    Home = 1u << 0,      // a flat's or house's living room, dining room, kitchen, bedroom
    Kids = 1u << 1,      // a child's bedroom
    Squat = 1u << 2,     // a derelict flat someone sleeps rough in
    Hotel = 1u << 3,     // a hotel room in a kept hotel
    Motel = 1u << 4,     // a hotel room in a run-down one: the motel sets
    Lobby = 1u << 5,     // an office, hotel or loft building's lobby
    Office = 1u << 6,    // open-plan desks
    Boss = 1u << 7,      // a private office
    Meeting = 1u << 8,
    Breakroom = 1u << 9,
    Loft = 1u << 10,     // a loft studio
    Workshop = 1u << 11, // a workshop, a warehouse floor
    Diner = 1u << 12,    // diners, pizzerias, carry-outs
    Tavern = 1u << 13,
    Lounge = 1u << 14,   // cocktail lounges and clubs
    Barber = 1u << 15,
    Tattoo = 1u << 16,
    Cafe = 1u << 17,     // bakeries
    Laundry = 1u << 18,
    Boutique = 1u << 19,
};

struct Rule {
    const char* piece;
    std::vector<F> instead; // the built-in kinds it stands in for
    uint32_t where;
    int lo, hi; // upkeep, 0 derelict .. 5 luxury
};

// What goes where. Wealth and wear go together: the derelict, the run-down and the worn get the
// mattress on the floor, the thrift couch and the flat-pack drawers; the smart and the luxurious
// the four-poster, the bombe chest and the velvet. Every hand-built seat and bed is here, and the
// storage that has a built-in twin; pieces with none (mirrors, the luggage rack, the cinema row,
// garden and park seats) are sold in the furniture shop and placed by hand.
const std::vector<Rule>& rules()
{
    static const std::vector<Rule> list = {
        // Beds.
        {"bed_floor_mattress", {F::Bed}, Squat | Home, 0, 1},
        {"bed_iron_single", {F::Bed}, Home | Kids, 0, 2},
        {"bed_single_plain", {F::Bed}, Home | Kids, 1, 3},
        {"bed_kid_rail", {F::Bed}, Kids, 2, 5},
        {"bed_bunk_pine", {F::Bed}, Kids, 1, 4},
        {"bed_race_car", {F::Bed}, Kids, 2, 5},
        {"bed_motel_spread", {F::Bed}, Motel, 0, 5},
        {"bed_hotel_white", {F::Bed}, Hotel, 0, 5},
        {"bed_brass_victorian", {F::Bed}, Home, 2, 4},
        {"bed_rattan_hoop", {F::Bed}, Home, 2, 4},
        {"bed_oak_low", {F::Bed}, Home | Loft, 3, 4},
        {"bed_walnut_channel", {F::Bed}, Home, 3, 5},
        {"bed_canopy_steel", {F::Bed}, Home | Loft, 3, 5},
        {"bed_leather_curve", {F::Bed}, Home, 4, 5},
        {"bed_velvet_wing", {F::Bed}, Home, 4, 5},
        {"bed_round_velvet", {F::Bed}, Home, 5, 5},
        {"bed_mahogany_fourposter", {F::Bed}, Home, 4, 5},
        // By the bed.
        {"nightstand_crate_stack", {F::Nightstand}, Squat | Home, 0, 1},
        {"nightstand_locker_steel", {F::Nightstand}, Home | Kids, 0, 2},
        {"nightstand_motel_laminate", {F::Nightstand}, Motel | Home, 0, 2},
        {"nightstand_farmhouse_cream", {F::Nightstand}, Home | Kids, 2, 4},
        {"nightstand_walnut_waterfall", {F::Nightstand}, Home | Hotel, 3, 5},
        {"nightstand_fluted_drum", {F::Nightstand}, Home | Hotel, 4, 5},
        // Drawers, chests and wardrobes.
        {"dresser_flatpack_worn", {F::Dresser}, Home | Kids, 0, 2},
        {"dresser_low_clay", {F::Dresser}, Home, 2, 4},
        {"dresser_tallboy_teak", {F::Dresser}, Home, 2, 4},
        {"dresser_walnut_six", {F::Dresser}, Home, 3, 5},
        {"chest_campaign_teak", {F::Dresser}, Home, 3, 5},
        {"dresser_lacquer_wave", {F::Dresser}, Home, 4, 5},
        {"dresser_bombe_french", {F::Dresser}, Home, 4, 5},
        {"vanity_bulb_glam", {F::Dresser}, Home, 4, 5},
        {"vanity_deco_moon", {F::Dresser}, Home, 4, 5},
        {"wardrobe_canvas_zip", {F::VintageCabinet}, Home | Kids, 0, 2},
        {"rail_clothes_pipe", {F::VintageCabinet}, Loft | Home, 1, 3},
        {"chest_blanket_painted", {F::VintageCabinet}, Home, 1, 3},
        {"toychest_shapes", {F::VintageCabinet}, Kids, 0, 5},
        {"wardrobe_mirror_white", {F::VintageCabinet}, Home, 2, 4},
        {"wardrobe_oak_sliding", {F::VintageCabinet}, Home, 3, 5},
        {"armoire_cherry_crown", {F::VintageCabinet}, Home, 3, 5},
        {"desk_hotel_minibar", {F::OfficeDesk}, Hotel | Motel, 0, 5},
        // Sofas.
        {"thrift_store_couch", {F::Sofa, F::SofaChesterfield}, Home | Squat | Tattoo, 0, 2},
        {"rec_room_plaid_couch", {F::Sofa}, Home, 1, 3},
        {"slatted_pine_futon", {F::Sofa}, Home | Loft, 1, 3},
        {"pull_out_sleeper_sofa", {F::Sofa}, Home, 1, 3},
        {"oak_rail_loveseat", {F::Sofa}, Home, 1, 4},
        {"oak_rail_fabric_sofa", {F::Sofa}, Home | Tattoo, 2, 4},
        {"camelback_scroll_sofa", {F::Sofa, F::SofaChesterfield}, Home, 3, 4},
        {"saddlebag_leather_sofa", {F::Sofa, F::SofaChesterfield}, Home | Lounge, 3, 5},
        {"chesterfield_sofa", {F::Sofa, F::SofaChesterfield}, Home | Lounge, 3, 5},
        {"chrome_cradle_leather_sofa", {F::Sofa, F::SofaChesterfield}, Home | Lobby | Loft, 4, 5},
        {"low_platform_sofa", {F::Sofa, F::SofaSectional}, Home | Loft, 4, 5},
        {"curved_velvet_tuxedo_sofa", {F::Sofa, F::SofaChesterfield}, Home | Lounge, 4, 5},
        {"scallop_velvet_loveseat", {F::Sofa, F::SofaChesterfield}, Home | Lounge, 4, 5},
        {"fainting_chaise_longue", {F::Sofa}, Home, 4, 5},
        {"crescent_boucle_sofa", {F::Sofa, F::SofaSectional}, Home | Lounge, 5, 5},
        {"feather_sectional", {F::SofaSectional}, Home, 3, 5},
        {"modular_corduroy_pit", {F::SofaSectional}, Home | Loft, 2, 4},
        // Armchairs.
        {"canvas_camp_chair", {F::ArmChair}, Squat, 0, 1},
        {"oil_drum_tub_chair", {F::ArmChair, F::LoungeChair}, Squat | Workshop, 0, 2},
        {"salvaged_coupe_seat", {F::ArmChair}, Squat | Workshop, 0, 2},
        {"slumped_bean_bag", {F::ArmChair}, Kids | Home, 1, 2},
        {"worn_leather_recliner", {F::ArmChair}, Home, 1, 3},
        {"porch_rocking_chair", {F::ArmChair}, Home, 1, 3},
        {"motel_clamshell_chair", {F::LoungeChair, F::ArmChair}, Motel, 0, 5},
        {"oak_rail_armchair", {F::ArmChair}, Home, 2, 4},
        {"loop_sling_armchair", {F::ArmChair, F::ModernArmChair, F::LoungeChair}, Home | Loft, 2, 4},
        {"fan_back_rattan_armchair", {F::ArmChair}, Home, 2, 4},
        {"hotel_lounge_armchair", {F::LoungeChair, F::ArmChair}, Hotel | Lobby, 0, 5},
        {"barrel_swivel_chair", {F::ArmChair, F::ModernArmChair, F::LoungeChair}, Home | Lounge | Hotel, 3, 5},
        {"paddle_arm_lounge_chair", {F::ModernArmChair, F::LoungeChair}, Home, 3, 5},
        {"nailhead_wingback_chair", {F::ArmChair}, Home, 3, 5},
        {"hooded_egg_chair", {F::ModernArmChair, F::LoungeChair}, Home | Lounge, 4, 5},
        {"carved_gilt_armchair", {F::ArmChair}, Home, 5, 5},
        {"enamel_barber_chair", {F::ModernArmChair}, Barber | Tattoo, 0, 5},
        // Chairs: at tables, at desks, in rows.
        {"steel_folding_chair", {F::WoodenChair, F::DiningChair}, Squat | Laundry | Workshop, 0, 2},
        {"ladderback_rush_chair", {F::DiningChair, F::WoodenChair}, Home, 1, 3},
        {"bentwood_bistro_chair", {F::WoodenChair, F::DiningChair}, Tavern | Diner | Cafe | Home, 1, 4},
        {"crescent_ply_cafe_chair", {F::WoodenChair, F::DiningChair}, Cafe | Diner | Home | Barber, 2, 4},
        {"stacking_banquet_chair", {F::WoodenChair}, Breakroom | Meeting | Laundry, 0, 5},
        {"classroom_ply_chair", {F::WoodenChair}, Breakroom | Kids | Barber, 0, 4},
        {"moulded_shell_chair", {F::DiningChair, F::WoodenChair}, Home | Breakroom, 3, 5},
        {"cantilever_leather_chair", {F::DiningChair, F::WoodenChair}, Home | Meeting, 4, 5},
        {"canvas_director_chair", {F::WoodenChair}, Loft | Workshop, 0, 5},
        {"mesh_task_chair", {F::WoodenChair}, Office | Hotel, 0, 5},
        {"boardroom_swivel_chair", {F::WoodenChair}, Boss | Meeting, 0, 5},
        {"bolstered_gaming_chair", {F::WoodenChair}, Kids, 2, 5},
        {"chair_kid_ash", {F::WoodenChair}, Kids, 0, 5},
        // Stools.
        {"diner_counter_stool", {F::BarStool, F::MetalStool}, Diner, 0, 5},
        {"pub_high_top_chair", {F::BarStool}, Tavern, 0, 5},
        {"crescent_ply_high_top_chair", {F::BarStool, F::MetalStool}, Tavern | Cafe | Home, 2, 5},
        {"channel_back_bar_stool", {F::BarStool}, Lounge | Home, 3, 5},
        {"tractor_seat_stool", {F::MetalStool, F::BarStool}, Workshop, 0, 5},
        {"tire_stack_stool", {F::MetalStool}, Workshop | Squat, 0, 3},
        // Footstools.
        {"buttoned_storage_ottoman", {F::Ottoman}, Home | Boutique, 3, 5},
        {"stool_velvet_drum", {F::Ottoman}, Home | Boutique, 3, 5},
    };
    return list;
}

uint32_t whereOf(const RoomContext& c)
{
    if (c.shop) {
        switch (c.trade) {
        case Business::Diner:
        case Business::Pizzeria:
        case Business::Takeout: return Diner;
        case Business::Tavern: return Tavern;
        case Business::Lounge: return Lounge;
        case Business::Barber: return Barber;
        case Business::Tattoo: return Tattoo;
        case Business::Bakery: return Cafe;
        case Business::Laundromat: return Laundry;
        case Business::Boutique: return Boutique;
        default: return 0;
        }
    }
    switch (c.room) {
    case RoomKind::HotelRoom: return c.upkeep <= Upkeep::Worn ? Motel : Hotel;
    case RoomKind::Lobby: return Lobby;
    case RoomKind::OpenOffice: return Office;
    case RoomKind::Office: return Boss;
    case RoomKind::Meeting: return Meeting;
    case RoomKind::Breakroom: return Breakroom;
    case RoomKind::Loft: return Loft;
    case RoomKind::Workshop:
    case RoomKind::Warehouse: return Workshop;
    case RoomKind::Bedroom:
        if (c.kids)
            return Kids;
        [[fallthrough]];
    case RoomKind::Living:
    case RoomKind::Dining:
    case RoomKind::Kitchen:
    case RoomKind::Hall:
    case RoomKind::Porch: return c.squat ? Squat | Home : Home;
    default: return 0;
    }
}

// Each rule's piece in the installed stock: its first colour and how many it comes in.
struct Installed {
    size_t first = 0, colours = 0;
};
struct Lookup {
    size_t stockSize = 0;
    FurnitureId stockFront = FurnitureId::Count;
    std::vector<Installed> byRule;
};

std::mutex g_lookupMutex;
Lookup g_lookup;

const Lookup& lookup()
{
    const auto& s = furniture::stock();
    std::lock_guard lock(g_lookupMutex);
    const FurnitureId front = s.empty() ? FurnitureId::Count : s.front().id;
    if (g_lookup.byRule.size() == rules().size() && g_lookup.stockSize == s.size() && g_lookup.stockFront == front)
        return g_lookup;
    Lookup l;
    l.stockSize = s.size();
    l.stockFront = front;
    l.byRule.resize(rules().size());
    std::map<std::string, Installed> byName;
    for (size_t i = 0; i < s.size(); ++i) {
        const std::string& file = furnitureInfo(s[i].id).file; // furniture/<group>/<piece>
        const std::string name = file.substr(file.find_last_of('/') + 1);
        Installed& in = byName[name];
        if (in.colours == 0)
            in.first = i;
        ++in.colours;
    }
    for (size_t r = 0; r < rules().size(); ++r)
        if (auto it = byName.find(rules()[r].piece); it != byName.end())
            l.byRule[r] = it->second;
    g_lookup = std::move(l);
    return g_lookup;
}

} // namespace

FurnitureId handBuiltFor(FurnitureId builtIn, const RoomContext& where, uint64_t seed)
{
    if (furniture::stock().empty() || furnitureAdded(builtIn))
        return FurnitureId::Count;
    const uint32_t here = whereOf(where);
    if (here == 0)
        return FurnitureId::Count;
    const Lookup& l = lookup();
    const auto& s = furniture::stock();
    const int upkeep = int(where.upkeep);
    const glm::vec3 own = furnitureSize(builtIn);
    std::vector<size_t> fit;
    for (size_t r = 0; r < rules().size(); ++r) {
        const Rule& rule = rules()[r];
        const Installed& in = l.byRule[r];
        if (in.colours == 0 || !(rule.where & here) || upkeep < rule.lo || upkeep > rule.hi ||
            std::find(rule.instead.begin(), rule.instead.end(), builtIn) == rule.instead.end())
            continue;
        // Not much bigger than what the room was laid out round (rooms that fit today still fit).
        const glm::vec3 size = furnitureInfo(s[in.first].id).size;
        if (size.x > std::max(own.x * 1.3f, own.x + 0.35f) || size.z > std::max(own.z * 1.3f, own.z + 0.35f))
            continue;
        fit.push_back(r);
    }
    if (fit.empty())
        return FurnitureId::Count;
    const Installed& in = l.byRule[fit[size_t(hashOf(seed, 0x4B17, 1) % fit.size())]];
    return s[in.first + size_t(hashOf(seed, 0x4B17, 2) % in.colours)].id;
}

float topOf(FurnitureId model, FurnitureId look)
{
    if (look == FurnitureId::Count)
        return furnitureSize(model).y;
    const furniture::Stock* st = furniture::stockOf(look);
    return st ? st->top : 0.0f;
}

std::vector<HandBuiltSeat> handBuiltSeats(FurnitureId look)
{
    std::vector<HandBuiltSeat> out;
    const furniture::Stock* st = furniture::stockOf(look);
    const auto* pieces = furniture::stockPieces();
    if (!st || !pieces || size_t(st->piece) >= pieces->size())
        return out;
    for (const furniture::Seat& seat : (*pieces)[size_t(st->piece)].seats) {
        HandBuiltSeat h;
        h.across = seat.position.x - st->middleX;
        h.forward = seat.position.z - st->middleZ;
        h.height = seat.position.y;
        h.yaw = seat.yaw;
        out.push_back(h);
    }
    return out;
}

float handBuiltLie(FurnitureId look)
{
    const furniture::Stock* st = furniture::stockOf(look);
    return st ? st->sit : 0.0f;
}

bool handBuiltOpens(FurnitureId look)
{
    const furniture::Stock* st = furniture::stockOf(look);
    const auto* pieces = furniture::stockPieces();
    if (!st || !pieces || size_t(st->piece) >= pieces->size())
        return false;
    for (const furniture::MovingPart& m : (*pieces)[size_t(st->piece)].moving)
        if (m.lumens <= 0.0f && m.seat < 0 && m.tips < 0 && m.parent < 0 &&
            (m.node.find("door") != std::string::npos || m.node.find("drawer") != std::string::npos))
            return true;
    return false;
}

bool handBuiltMattress(FurnitureId look, float& across, float& forward, glm::vec2& size)
{
    const furniture::Stock* st = furniture::stockOf(look);
    const auto* pieces = furniture::stockPieces();
    if (!st || !pieces || size_t(st->piece) >= pieces->size())
        return false;
    const furniture::SolidBox* best = nullptr;
    for (const furniture::SolidBox& b : (*pieces)[size_t(st->piece)].boxes)
        if (b.centre.y - b.half.y < 0.6f && (!best || b.half.x * b.half.z > best->half.x * best->half.z))
            best = &b;
    if (!best || best->half.x < 0.3f || best->half.z < 0.6f)
        return false;
    across = best->centre.x - st->middleX;
    forward = best->centre.z - st->middleZ;
    size = {best->half.x * 2.0f, best->half.z * 2.0f};
    return true;
}

int handBuiltRuleCount() { return int(rules().size()); }

int handBuiltRulesMissing()
{
    const Lookup& l = lookup();
    return int(std::count_if(l.byRule.begin(), l.byRule.end(), [](const Installed& in) { return in.colours == 0; }));
}

} // namespace sandbox::interiors
