#pragma once
// Who lives and works in the generated buildings (I10b).
//
// The living city (life/Census.h) knows everyone on a block: their
// household, their job and the block they work on. The interiors know the
// flats, the beds, the sofas, the desks and the shop counters. This is where
// the two meet:
//
//   * every flat and loft on a block gets a household from the census (the
//     biggest families take the flats with the most bedrooms; homes left over
//     stand empty, households left over live on the upper floors that keep
//     the window shader's rooms);
//   * every place to be in a unit (a side of a bed, a seat on the sofa, a
//     chair at the kitchen table, the stove, a desk chair, behind the shop
//     counter) is a Spot, worked out from the furnished plan;
//   * every job post (a desk, the counter, the warehouse floor) gets one of
//     the census's workers on that block.
//
// Occupants.h then puts the people who are home (asleep, or up and about)
// and the people on shift at their spots, as the clock goes round.

#include "FloorPlan.h"
#include "Furnish.h"
#include "../life/Census.h"

#include <cstdint>
#include <vector>

namespace sandbox::interiors {

// A place for a person in a unit (plan coordinates).
struct Spot {
    enum class Kind : uint8_t {
        Bed,     // lying in bed (one per sleeper: a double bed gives two)
        Seat,    // a sofa seat, an armchair, a chair at a table
        Stand,   // at the stove, at the sink, by the window
        Desk,    // in a desk chair (a work post)
        Counter, // behind a shop or reception counter (a work post)
        Floor,   // on the warehouse or workshop floor (a work post)
        Count
    };
    Kind kind = Kind::Stand;
    int unit = -1;          // the plan's unit it's in
    int room = -1;
    int floor = 0;
    glm::vec2 at{0.0f};     // where their feet are (plan u, v); lying: the pelvis
    glm::vec2 face{0.0f, 1.0f}; // the way they face (plan; lying: from the pelvis towards the feet)
    float seat = -1.0f;     // the seat's height above the floor (sitting), the mattress top (lying)
    bool customer = false;  // a seat for the public in a shop, bar or diner (not a home's, not a post)
    bool lounge = false;    // a sofa's or an armchair's: sat back in it, not up as at a table
    float footrest = -1.0f; // a stool's footring height (< 0: the floor, or a ring where stools have one)
    glm::vec2 piece{0.0f};  // the piece it's at: its footprint centre and size (a bed's, for the duvet)
    glm::vec2 pieceSize{0.0f};
    bool workPost() const { return kind == Kind::Desk || kind == Kind::Counter || kind == Kind::Floor; }
};
const char* spotKindName(Spot::Kind k);

// Every spot in a furnished plan.
std::vector<Spot> planSpots(const FloorPlan& plan, const std::vector<Piece>& pieces);

// A home or a work post on a block, as the tenancy sees it.
struct HomeSlot {
    int building = 0; // index into the block's buildings
    int unit = 0;
    int bedrooms = 0; // 0: a studio or a loft (sleeps two)
    int beds = 0;     // sleepers the beds hold
};

// Who lives where and who works at which post on one block.
struct Tenancy {
    std::vector<std::vector<life::ResidentId>> household; // per home slot: who lives there (empty: to let)
    std::vector<std::vector<life::ResidentId>> staff;     // per work post: who works there (a shift each, up to 3)
    int households = 0;      // on the block, by the census
    int housed = 0;          // households in a home slot
    int upstairs = 0;        // households on floors without real rooms
    int workers = 0;         // census workers on the block
    int posted = 0;          // workers at a post
};

// Matches the census's people on block (bx, bz) to the homes and posts.
// Same answer every run.
// `posts`: the kind of each work post on the block.
Tenancy lease(const life::Census& census, int bx, int bz, const std::vector<HomeSlot>& homes,
              const std::vector<Spot::Kind>& posts);

} // namespace sandbox::interiors
