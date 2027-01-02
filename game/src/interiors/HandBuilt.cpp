#include "interiors/HandBuilt.h"

#include "Random.h"
#include "furniture/FurnitureStock.h"

#include <redline/Model.h>
#include <redline/Textures.h>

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
        {"rack_luggage_strap", {F::Ottoman}, Hotel | Motel, 1, 5},
        {"wardrobe_canvas_zip", {F::VintageCabinet}, Home | Kids, 0, 2},
        {"rail_clothes_pipe", {F::VintageCabinet}, Loft | Home, 1, 3},
        {"chest_blanket_painted", {F::VintageCabinet}, Home, 1, 3},
        {"toychest_shapes", {F::VintageCabinet}, Kids, 0, 5},
        {"wardrobe_mirror_white", {F::VintageCabinet}, Home | Hotel, 2, 4},
        {"wardrobe_oak_sliding", {F::VintageCabinet}, Home | Hotel, 3, 5},
        {"armoire_cherry_crown", {F::VintageCabinet}, Home | Hotel, 3, 5},
        {"desk_hotel_minibar", {F::OfficeDesk}, Hotel | Motel, 0, 5},
        // Sofas.
        {"thrift_store_couch", {F::Sofa, F::SofaChesterfield}, Home | Squat | Tattoo, 0, 2},
        {"rec_room_plaid_couch", {F::Sofa}, Home, 1, 3},
        {"slatted_pine_futon", {F::Sofa}, Home | Loft, 1, 3},
        {"pull_out_sleeper_sofa", {F::Sofa}, Home, 1, 3},
        {"oak_rail_loveseat", {F::Sofa}, Hotel | Home, 1, 4},
        {"oak_rail_fabric_sofa", {F::Sofa}, Home | Tattoo, 2, 4},
        {"camelback_scroll_sofa", {F::Sofa, F::SofaChesterfield}, Home, 3, 4},
        {"saddlebag_leather_sofa", {F::Sofa, F::SofaChesterfield}, Hotel | Home | Lounge, 3, 5},
        {"chesterfield_sofa", {F::Sofa, F::SofaChesterfield}, Hotel | Home | Lounge, 3, 5},
        {"chrome_cradle_leather_sofa", {F::Sofa, F::SofaChesterfield}, Hotel | Home | Lobby | Loft, 4, 5},
        {"low_platform_sofa", {F::Sofa, F::SofaSectional}, Hotel | Home | Loft, 4, 5},
        {"curved_velvet_tuxedo_sofa", {F::Sofa, F::SofaChesterfield}, Home | Lounge, 4, 5},
        {"scallop_velvet_loveseat", {F::Sofa, F::SofaChesterfield}, Hotel | Home | Lounge, 4, 5},
        {"fainting_chaise_longue", {F::Sofa}, Home, 4, 5},
        {"crescent_boucle_sofa", {F::Sofa, F::SofaSectional}, Hotel | Home | Lounge, 5, 5},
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
        {"crescent_ply_cafe_chair", {F::WoodenChair, F::DiningChair}, Cafe | Diner | Home | Barber | Motel, 2, 4},
        {"stacking_banquet_chair", {F::WoodenChair}, Breakroom | Meeting | Laundry, 0, 5},
        {"classroom_ply_chair", {F::WoodenChair}, Breakroom | Kids | Barber, 0, 4},
        {"moulded_shell_chair", {F::DiningChair, F::WoodenChair}, Home | Breakroom, 3, 5},
        {"cantilever_leather_chair", {F::DiningChair, F::WoodenChair}, Home | Meeting, 4, 5},
        {"canvas_director_chair", {F::WoodenChair}, Loft | Workshop, 0, 5},
        {"mesh_task_chair", {F::WoodenChair}, Office | Hotel | Motel, 0, 5},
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
        {"buttoned_storage_ottoman", {F::Ottoman}, Home | Boutique | Hotel, 3, 5},
        {"stool_velvet_drum", {F::Ottoman}, Home | Boutique, 3, 5},
        // Tables, storage and dining (batches 7 and 8): by the built-in kind each stands in for.
        {"bombe_commode", {F::Dresser}, Home, 4, 5},
        {"brass_glass_coffee_table", {F::CoffeeTable, F::ModernCoffeeTable, F::IndustrialTable}, Home | Hotel | Loft, 4, 5},
        {"cherry_china_cabinet", {F::VintageCabinet, F::Sideboard}, Home | Lounge, 3, 5},
        {"library_bookcase_green", {F::Bookshelf}, Home | Boss | Loft, 4, 5},
        {"marble_tray_side_table", {F::SideTable}, Home, 3, 5},
        {"pipe_plank_shelf", {F::Bookshelf}, Home | Boss | Loft, 2, 4},
        {"red_tool_chest", {F::ToolChest}, Workshop, 0, 5},
        {"tansu_step_chest", {F::VintageCabinet, F::Sideboard}, Home | Lounge, 3, 5},
        {"japandi_dining_table_oak", {F::DiningTable}, Home, 2, 5},
        {"modern_dining_table_four_smoked", {F::DiningTable}, Home, 2, 4},
        {"modern_dining_table_six_smoked", {F::DiningTable}, Home, 3, 5},
        {"modern_dining_chair_navy", {F::DiningChair, F::WoodenChair}, Home, 2, 5},
        {"modern_dining_chair_rust", {F::DiningChair, F::WoodenChair}, Home, 2, 5},
        {"modern_dining_chair_sand", {F::DiningChair, F::WoodenChair}, Home, 2, 5},
        {"diner_table_teal", {F::RoundTable}, Diner, 0, 5},
        {"wire_shelf_rack", {F::SteelShelves}, Workshop | Breakroom, 0, 5},
        {"partners_executive_desk", {F::OfficeDesk}, Boss, 3, 5},
        {"flatpack_desk_chipped", {F::OfficeDesk}, Office | Loft | Motel, 0, 3},
        {"modern_dining_table_four_oak", {F::DiningTable}, Home, 2, 4},
        {"modern_dining_table_six_oak", {F::DiningTable}, Home, 3, 5},
        {"modern_dining_chair_grey", {F::DiningChair, F::WoodenChair}, Home, 2, 5},
        {"fluted_stone_table_bianco", {F::RoundTable}, Home | Cafe, 4, 5},
        {"office_bench_desk", {F::OfficeDesk}, Office, 2, 5},
        {"campaign_secretary", {F::Dresser}, Home, 3, 5},
        {"spindle_dining_chair_walnut", {F::DiningChair, F::WoodenChair}, Home, 3, 5},
        {"chrome_diner_chair_red", {F::DiningChair, F::WoodenChair}, Diner, 0, 5},
        {"bistro_cafe_table", {F::RoundTable}, Cafe | Tavern | Diner | Home, 0, 5},
        {"diner_stool_red", {F::BarStool, F::MetalStool}, Diner, 0, 5},
        {"deco_dining_table_walnut", {F::DiningTable}, Home, 4, 5},
        {"trestle_dining_table_oak", {F::DiningTable}, Home, 2, 4},
        {"diner_table_red", {F::RoundTable}, Diner, 0, 5},
        {"balloon_back_chair_burgundy", {F::DiningChair, F::WoodenChair}, Home, 3, 5},
        {"deco_dining_chair_emerald", {F::DiningChair, F::WoodenChair}, Home, 4, 5},
        {"ladderback_rush_chair_blue", {F::DiningChair, F::WoodenChair}, Home, 1, 3},
        {"saddle_counter_stool_walnut", {F::BarStool}, Tavern | Lounge | Home, 3, 5},
        {"diner_stool_cream", {F::BarStool, F::MetalStool}, Diner, 0, 5},
        {"diner_stool_teal", {F::BarStool, F::MetalStool}, Diner, 0, 5},
        {"apothecary_chest", {F::Sideboard, F::VintageCabinet}, Home, 2, 5},
        {"barn_door_console", {F::Sideboard, F::VintageCabinet}, Home, 1, 4},
        {"barrister_bookcase", {F::Bookshelf}, Home | Boss | Loft, 3, 5},
        {"cane_record_cabinet", {F::Sideboard, F::VintageCabinet}, Home, 2, 5},
        {"deco_drinks_cabinet", {F::VintageCabinet, F::Sideboard}, Home | Lounge | Boss, 4, 5},
        {"diamond_wine_rack", {F::VintageCabinet}, Home | Lounge | Tavern, 4, 5},
        {"leaning_ladder_shelf", {F::Bookshelf}, Home | Boss | Loft, 2, 4},
        {"reeded_walnut_sideboard", {F::Sideboard, F::VintageCabinet}, Home, 3, 5},
        {"steamer_trunk_table", {F::CoffeeTable, F::ModernCoffeeTable, F::IndustrialTable}, Home | Hotel | Loft, 1, 3},
        {"chrome_glass_etagere", {F::Bookshelf}, Home | Boss | Loft, 4, 5},
        {"milk_crate_shelf", {F::Bookshelf}, Squat | Home, 0, 1},
        {"parts_bin_rack", {F::SteelShelves}, Workshop, 0, 5},
        {"rivet_garage_shelving", {F::SteelShelves}, Workshop | Breakroom, 0, 5},
        {"steel_filing_cabinet", {F::SteelShelves, F::Bookshelf}, Office | Boss, 0, 5},
        {"wire_rack_shelving", {F::SteelShelves}, Workshop | Breakroom, 0, 5},
        {"cable_spool_table", {F::CoffeeTable, F::IndustrialTable}, Squat | Home | Loft, 0, 2},
        {"deco_waterfall_console", {F::Sideboard, F::VintageCabinet}, Home, 4, 5},
        {"factory_cart_table", {F::CoffeeTable, F::ModernCoffeeTable, F::IndustrialTable}, Home | Loft, 2, 4},
        {"farmhouse_coffee_table", {F::CoffeeTable, F::ModernCoffeeTable, F::IndustrialTable}, Home | Hotel | Loft, 2, 4},
        {"hairpin_writing_desk", {F::OfficeDesk}, Office | Loft | Hotel, 2, 4},
        {"live_edge_slab_table", {F::DiningTable}, Home, 3, 5},
        {"pallet_coffee_table", {F::CoffeeTable, F::IndustrialTable}, Squat | Home | Loft, 0, 2},
        {"sawhorse_door_desk", {F::OfficeDesk}, Office | Loft | Workshop, 0, 2},
        {"standing_desk_electric", {F::OfficeDesk}, Office | Loft, 3, 5},
        {"teak_nesting_tables", {F::SideTable}, Home, 2, 5},
        {"eighties_smoked_table", {F::CoffeeTable, F::ModernCoffeeTable, F::IndustrialTable}, Home | Hotel | Loft, 3, 5},
        {"folding_banquet_table", {F::DiningTable}, Breakroom | Meeting | Home, 0, 1},
        {"travertine_plinth_table", {F::CoffeeTable, F::ModernCoffeeTable, F::IndustrialTable}, Home | Hotel | Loft, 4, 5},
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
    case RoomKind::Bedroom: // (no children in Redline: a child's bedroom is furnished as any other)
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


namespace {

// Each hand-built piece's style, by name (unlisted: Any).
const std::map<std::string, Style>& styleTable()
{
    static const std::map<std::string, Style> table = {
        {"bed_brass_victorian", Style::Classic},
        {"bed_mahogany_fourposter", Style::Classic},
        {"dresser_walnut_six", Style::Classic},
        {"dresser_bombe_french", Style::Classic},
        {"armoire_cherry_crown", Style::Classic},
        {"camelback_scroll_sofa", Style::Classic},
        {"chesterfield_sofa", Style::Classic},
        {"fainting_chaise_longue", Style::Classic},
        {"nailhead_wingback_chair", Style::Classic},
        {"carved_gilt_armchair", Style::Classic},
        {"bombe_commode", Style::Classic},
        {"cherry_china_cabinet", Style::Classic},
        {"library_bookcase_green", Style::Classic},
        {"campaign_secretary", Style::Classic},
        {"balloon_back_chair_burgundy", Style::Classic},
        {"barrister_bookcase", Style::Classic},
        {"apothecary_chest", Style::Classic},
        {"steamer_trunk_table", Style::Classic},
        {"partners_executive_desk", Style::Classic},
        {"bed_velvet_wing", Style::Glam},
        {"bed_round_velvet", Style::Glam},
        {"curved_velvet_tuxedo_sofa", Style::Glam},
        {"scallop_velvet_loveseat", Style::Glam},
        {"vanity_bulb_glam", Style::Glam},
        {"vanity_deco_moon", Style::Glam},
        {"dresser_lacquer_wave", Style::Glam},
        {"stool_velvet_drum", Style::Glam},
        {"brass_glass_coffee_table", Style::Glam},
        {"marble_tray_side_table", Style::Glam},
        {"deco_dining_table_walnut", Style::Glam},
        {"deco_dining_chair_emerald", Style::Glam},
        {"deco_drinks_cabinet", Style::Glam},
        {"deco_waterfall_console", Style::Glam},
        {"chrome_glass_etagere", Style::Glam},
        {"nightstand_fluted_drum", Style::Glam},
        {"hooded_egg_chair", Style::Glam},
        {"buttoned_storage_ottoman", Style::Glam},
        {"bed_walnut_channel", Style::MidCentury},
        {"nightstand_walnut_waterfall", Style::MidCentury},
        {"dresser_tallboy_teak", Style::MidCentury},
        {"chest_campaign_teak", Style::MidCentury},
        {"loop_sling_armchair", Style::MidCentury},
        {"paddle_arm_lounge_chair", Style::MidCentury},
        {"moulded_shell_chair", Style::MidCentury},
        {"cane_record_cabinet", Style::MidCentury},
        {"reeded_walnut_sideboard", Style::MidCentury},
        {"teak_nesting_tables", Style::MidCentury},
        {"hairpin_writing_desk", Style::MidCentury},
        {"eighties_smoked_table", Style::MidCentury},
        {"crescent_ply_cafe_chair", Style::MidCentury},
        {"crescent_ply_high_top_chair", Style::MidCentury},
        {"barrel_swivel_chair", Style::MidCentury},
        {"saddlebag_leather_sofa", Style::MidCentury},
        {"modular_corduroy_pit", Style::MidCentury},
        {"bed_hotel_white", Style::Modern},
        {"bed_oak_low", Style::Modern},
        {"bed_canopy_steel", Style::Modern},
        {"bed_leather_curve", Style::Modern},
        {"dresser_low_clay", Style::Modern},
        {"wardrobe_mirror_white", Style::Modern},
        {"wardrobe_oak_sliding", Style::Modern},
        {"desk_hotel_minibar", Style::Modern},
        {"low_platform_sofa", Style::Modern},
        {"crescent_boucle_sofa", Style::Modern},
        {"feather_sectional", Style::Modern},
        {"chrome_cradle_leather_sofa", Style::Modern},
        {"hotel_lounge_armchair", Style::Modern},
        {"cantilever_leather_chair", Style::Modern},
        {"japandi_dining_table_oak", Style::Modern},
        {"modern_dining_table_four_smoked", Style::Modern},
        {"modern_dining_table_six_smoked", Style::Modern},
        {"modern_dining_chair_navy", Style::Modern},
        {"modern_dining_chair_rust", Style::Modern},
        {"modern_dining_chair_sand", Style::Modern},
        {"modern_dining_table_four_oak", Style::Modern},
        {"modern_dining_table_six_oak", Style::Modern},
        {"modern_dining_chair_grey", Style::Modern},
        {"fluted_stone_table_bianco", Style::Modern},
        {"travertine_plinth_table", Style::Modern},
        {"standing_desk_electric", Style::Modern},
        {"office_bench_desk", Style::Modern},
        {"boardroom_swivel_chair", Style::Modern},
        {"channel_back_bar_stool", Style::Modern},
        {"tansu_step_chest", Style::Modern},
        {"bed_rattan_hoop", Style::Rustic},
        {"bed_bunk_pine", Style::Rustic},
        {"nightstand_farmhouse_cream", Style::Rustic},
        {"chest_blanket_painted", Style::Rustic},
        {"oak_rail_loveseat", Style::Rustic},
        {"oak_rail_fabric_sofa", Style::Rustic},
        {"oak_rail_armchair", Style::Rustic},
        {"porch_rocking_chair", Style::Rustic},
        {"fan_back_rattan_armchair", Style::Rustic},
        {"ladderback_rush_chair", Style::Rustic},
        {"ladderback_rush_chair_blue", Style::Rustic},
        {"bentwood_bistro_chair", Style::Rustic},
        {"bistro_cafe_table", Style::Rustic},
        {"trestle_dining_table_oak", Style::Rustic},
        {"farmhouse_coffee_table", Style::Rustic},
        {"live_edge_slab_table", Style::Rustic},
        {"barn_door_console", Style::Rustic},
        {"leaning_ladder_shelf", Style::Rustic},
        {"spindle_dining_chair_walnut", Style::Rustic},
        {"saddle_counter_stool_walnut", Style::Rustic},
        {"slatted_pine_futon", Style::Rustic},
        {"rec_room_plaid_couch", Style::Rustic},
        {"worn_leather_recliner", Style::Rustic},
        {"diamond_wine_rack", Style::Rustic},
        {"pub_high_top_chair", Style::Rustic},
        {"bed_iron_single", Style::Industrial},
        {"nightstand_crate_stack", Style::Industrial},
        {"nightstand_locker_steel", Style::Industrial},
        {"rail_clothes_pipe", Style::Industrial},
        {"pipe_plank_shelf", Style::Industrial},
        {"red_tool_chest", Style::Industrial},
        {"wire_shelf_rack", Style::Industrial},
        {"milk_crate_shelf", Style::Industrial},
        {"parts_bin_rack", Style::Industrial},
        {"rivet_garage_shelving", Style::Industrial},
        {"steel_filing_cabinet", Style::Industrial},
        {"wire_rack_shelving", Style::Industrial},
        {"cable_spool_table", Style::Industrial},
        {"factory_cart_table", Style::Industrial},
        {"pallet_coffee_table", Style::Industrial},
        {"sawhorse_door_desk", Style::Industrial},
        {"oil_drum_tub_chair", Style::Industrial},
        {"salvaged_coupe_seat", Style::Industrial},
        {"tractor_seat_stool", Style::Industrial},
        {"tire_stack_stool", Style::Industrial},
    };
    return table;
}

} // namespace

const char* styleName(Style s)
{
    switch (s) {
    case Style::Classic: return "classic";
    case Style::Glam: return "glam";
    case Style::MidCentury: return "mid-century";
    case Style::Modern: return "modern";
    case Style::Rustic: return "rustic";
    case Style::Industrial: return "industrial";
    default: return "any";
    }
}

bool compatible(Style room, Style piece, bool near)
{
    if (room == Style::Any || piece == Style::Any || room == piece)
        return true;
    if (!near)
        return false;
    auto pair = [&](Style a, Style b) { return (room == a && piece == b) || (room == b && piece == a); };
    return pair(Style::Classic, Style::Glam) || pair(Style::Classic, Style::Rustic) || pair(Style::Modern, Style::MidCentury) ||
           pair(Style::Modern, Style::Industrial) || pair(Style::Glam, Style::Modern) || pair(Style::MidCentury, Style::Rustic);
}

Style builtInStyle(FurnitureId id)
{
    switch (id) {
    case F::Sofa:
    case F::SofaChesterfield:
    case F::ArmChair:
    case F::CoffeeTable:
    case F::Bed:
    case F::Nightstand:
    case F::VintageCabinet:
    case F::Chandelier: return Style::Classic;
    case F::SofaSectional:
    case F::ModernArmChair:
    case F::ModernCoffeeTable:
    case F::Sideboard:
    case F::CeilingLamp: return Style::Modern;
    case F::LoungeChair: return Style::MidCentury;
    case F::IndustrialTable:
    case F::PendantLamp: return Style::Industrial;
    case F::RoundTable: return Style::Rustic;
    default: return Style::Any;
    }
}

Style pieceStyle(FurnitureId look)
{
    if (!furnitureAdded(look))
        return builtInStyle(look);
    // Its file is furniture/<group>/<piece>.
    const std::string& file = furnitureInfo(look).file;
    const std::string name = file.substr(file.find_last_of('/') + 1);
    const auto& t = styleTable();
    const auto it = t.find(name);
    return it == t.end() ? Style::Any : it->second;
}

Style styleFor(const FloorPlan& plan, int unit, Upkeep upkeep)
{
    using U = buildings::Use;
    const bool building = plan.use == U::Hotel || plan.use == U::Office || plan.use == U::OfficeTower || plan.use == U::Warehouse;
    const uint64_t h = hashOf(plan.seed, 0x57E1E, building || unit < 0 ? -1 : unit);
    // Weights: classic, glam, mid-century, modern, rustic, industrial.
    int w[6] = {18, 6, 22, 24, 20, 10};
    auto set = [&](std::initializer_list<int> x) { std::copy(x.begin(), x.end(), w); };
    const bool old = plan.use == U::TwoFlat || plan.use == U::Greystone || plan.use == U::Walkup || plan.use == U::MixedUse;
    switch (plan.use) {
    case U::Hotel: set({20, 12, 22, 40, 4, 2}); break;
    case U::Office:
    case U::OfficeTower: set({6, 0, 14, 60, 4, 16}); break;
    case U::Loft:
    case U::Warehouse: set({2, 4, 22, 24, 10, 38}); break;
    default:
        if (old)
            set({24, 6, 22, 16, 24, 8});
        break;
    }
    if (upkeep >= Upkeep::Luxury) {
        w[0] += 14; w[1] += 18; w[3] += 10; w[4] /= 2; w[5] /= 2;
    } else if (upkeep <= Upkeep::Rundown) {
        w[1] = 0; w[0] /= 2; w[4] += 10; w[5] += 8;
    }
    int total = 0;
    for (int x : w)
        total += x;
    int roll = int(h % uint64_t(std::max(1, total)));
    for (int i = 0; i < 6; ++i) {
        if (roll < w[i])
            return Style(i + 1);
        roll -= w[i];
    }
    return Style::Modern;
}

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
    // The size the layout plans for: the catalogue's, or the model's if bigger (a few built-in models
    // come out smaller than the piece they stand for, like the kitchen chair at a quarter metre across).
    const glm::vec3 own = glm::max(furnitureSize(builtIn), furnitureInfo(builtIn).size);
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
    // The place's style first, a neighbouring one next, anything that fits last. (A run-down flat
    // furnished from the thrift store mixes: there the style is only a leaning, half the time.)
    if (where.style != Style::Any && !(where.upkeep <= Upkeep::Rundown && hashOf(seed, 0x4B17, 3) % 2 == 0)) {
        for (bool near : {false, true}) {
            std::vector<size_t> keep;
            for (size_t r : fit)
                if (compatible(where.style, pieceStyle(s[l.byRule[r].first].id), near))
                    keep.push_back(r);
            if (!keep.empty()) {
                fit = std::move(keep);
                break;
            }
        }
    }
    const Installed& in = l.byRule[fit[size_t(hashOf(seed, 0x4B17, 1) % fit.size())]];
    return s[in.first + size_t(hashOf(seed, 0x4B17, 2) % in.colours)].id;
}

FurnitureId handBuiltNamed(const char* prefix, uint64_t seed)
{
    const auto& s = furniture::stock();
    std::vector<FurnitureId> found;
    const std::string want(prefix);
    for (const furniture::Stock& st : s) {
        const std::string& file = furnitureInfo(st.id).file;
        if (file.compare(file.find_last_of('/') + 1, want.size(), want) == 0)
            found.push_back(st.id);
    }
    return found.empty() ? FurnitureId::Count : found[size_t(hashOf(seed, 0x9A7A, 1) % found.size())];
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

namespace {

// The shelves of one piece, from its finest detail level's fixed parts.
std::vector<HandBuiltShelf> findShelves(const furniture::Piece& piece, float middleX, float middleZ)
{
    std::vector<HandBuiltShelf> out;
    redline::TextureLibrary sets; // only collected, never built
    std::vector<std::string> names;
    std::vector<redline::MeshData> meshes;
    if (!redline::loadGltfParts(piece.gltf, sets, names, meshes))
        return out;
    auto moving = [&](const std::string& n) {
        for (const furniture::MovingPart& m : piece.moving)
            if (n == m.node || n.starts_with(m.node + "_"))
                return true;
        return false;
    };
    // Flat upward faces, by height (1 cm steps): how much area, and over what footprint.
    struct Level { float area = 0.0f; glm::vec2 lo{1e9f}, hi{-1e9f}; };
    std::map<int, Level> levels;
    redline::Bounds all;
    struct Cover { float y0, y1, x0, x1; bool glass; };
    std::vector<Cover> doors; // what hangs in front: solid doors hide the shelves behind them
    for (size_t i = 0; i < meshes.size(); ++i) {
        const std::string& n = names[i];
        if (n.find("_LOD1") != std::string::npos || n.find("_LOD2") != std::string::npos || n.starts_with("glow_") ||
            n.starts_with("cloth_"))
            continue;
        const redline::MeshData& m = meshes[i];
        if (moving(n)) {
            if (!m.vertices.empty() && n.find("door") != std::string::npos)
                doors.push_back({m.bounds.min.y, m.bounds.max.y, m.bounds.min.x, m.bounds.max.x, n.find("glass") != std::string::npos});
            continue;
        }
        for (const redline::Vertex& v : m.vertices)
            all.include(v.position);
        for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
            const glm::vec3 a = m.vertices[m.indices[t]].position, b = m.vertices[m.indices[t + 1]].position,
                            c = m.vertices[m.indices[t + 2]].position;
            const glm::vec3 n3 = glm::cross(b - a, c - a);
            const float len = glm::length(n3);
            if (len < 1e-8f || n3.y / len < 0.97f)
                continue;
            Level& l = levels[int(std::floor((a.y + b.y + c.y) / 3.0f * 100.0f))];
            l.area += len * 0.5f;
            for (const glm::vec3& q : {a, b, c}) {
                l.lo = glm::min(l.lo, glm::vec2(q.x, q.z));
                l.hi = glm::max(l.hi, glm::vec2(q.x, q.z));
            }
        }
    }
    if (all.max.y - all.min.y < 0.5f)
        return out; // too low for shelves under the top
    const float footprint = (all.max.x - all.min.x) * (all.max.z - all.min.z);
    // Merge neighbouring centimetres into one board each (its top).
    struct Board { float y; Level l; };
    std::vector<Board> boards;
    for (const auto& [cm, l] : levels) {
        if (!boards.empty() && float(cm) * 0.01f - boards.back().y < 0.025f) {
            Board& b = boards.back();
            b.y = float(cm) * 0.01f + 0.005f;
            b.l.area += l.area;
            b.l.lo = glm::min(b.l.lo, l.lo);
            b.l.hi = glm::max(b.l.hi, l.hi);
            continue;
        }
        boards.push_back({float(cm) * 0.01f + 0.005f, l});
    }
    std::vector<Board> shelves;
    for (const Board& b : boards)
        if (b.l.area > 0.22f * footprint && b.l.hi.x - b.l.lo.x > 0.25f && b.l.hi.y - b.l.lo.y > 0.15f)
            shelves.push_back(b);
    for (size_t k = 0; k + 1 < shelves.size(); ++k) { // the top board has nothing over it but the room
        const Board& b = shelves[k];
        const float headroom = shelves[k + 1].y - b.y - 0.02f;
        if (b.y < all.min.y + 0.12f || headroom < 0.17f)
            continue;
        bool hidden = false;
        for (const Cover& d : doors)
            hidden = hidden || (!d.glass && d.y0 < b.y + 0.1f && d.y1 > b.y + 0.1f && d.x1 - d.x0 > 0.3f * (b.l.hi.x - b.l.lo.x));
        if (hidden)
            continue;
        HandBuiltShelf s;
        s.height = b.y - all.min.y;
        s.across = (b.l.lo.x + b.l.hi.x) * 0.5f - middleX;
        s.forward = (b.l.lo.y + b.l.hi.y) * 0.5f - middleZ;
        s.width = b.l.hi.x - b.l.lo.x;
        s.depth = b.l.hi.y - b.l.lo.y;
        s.headroom = headroom;
        out.push_back(s);
    }
    return out;
}

std::mutex g_shelfMutex;
std::map<std::string, std::vector<HandBuiltShelf>> g_shelves;

} // namespace

std::vector<HandBuiltShelf> handBuiltShelves(FurnitureId look)
{
    const furniture::Stock* st = furniture::stockOf(look);
    const auto* pieces = furniture::stockPieces();
    if (!st || !pieces || size_t(st->piece) >= pieces->size())
        return {};
    const furniture::Piece& piece = (*pieces)[size_t(st->piece)];
    {
        std::lock_guard lock(g_shelfMutex);
        if (auto it = g_shelves.find(piece.id); it != g_shelves.end())
            return it->second;
    }
    std::vector<HandBuiltShelf> found = findShelves(piece, st->middleX, st->middleZ);
    std::lock_guard lock(g_shelfMutex);
    return g_shelves.emplace(piece.id, std::move(found)).first->second;
}

int handBuiltRuleCount() { return int(rules().size()); }

int handBuiltRulesMissing()
{
    const Lookup& l = lookup();
    return int(std::count_if(l.byRule.begin(), l.byRule.end(), [](const Installed& in) { return in.colours == 0; }));
}

} // namespace sandbox::interiors
