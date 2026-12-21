#pragma once
// What people leave lying about (Interiors I4): the small things that make a
// furnished room look lived in, placed from the plan and the furniture alone
// (the same every time, from any thread).
//
// Every flat has a household (Household): how tidy they are, how well off,
// and what they're into (kids, a cook, a reader, a gamer, a smoker, a pet,
// someone who plays guitar or lifts). Each room is then dressed the way that
// household would leave it: a coffee table with the remote, a mug and a
// stack of books (and the pizza box, if they're messy); a kitchen counter
// with the kettle, toaster and knife block, the dish rack by the sink and a
// pot on the stove if they cook; a table set for dinner at every chair if
// they're tidy; pictures over the sofa and the bed; shoes and coats by the
// door; towels on the rail; a phone, wallet and watch on the nightstand.
//
// Props go on the furniture's tops (Surface), on walls clear of windows,
// doors and tall pieces, or on the floor against a wall where the walk test
// (Furnish) still passes. The models are one Blender kit
// (tools/blender/make_clutter_kit.py -> assets/models/redline_interior/
// clutter_kit.gltf): one texture set for all of them.

#include "interiors/Furnish.h"
#include "interiors/FixtureKit.h"

#include <cstdint>
#include <glm/mat3x3.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace redline {
struct MeshData;
class TextureLibrary;
}

namespace sandbox::interiors {

enum class Prop : uint8_t {
    // books and paper
    BooksRow, BookStack, Magazines, PaperStack, BindersRow,
    // kitchen and dining
    Mug, PlateSetting, FruitBowl, Kettle, Toaster, CoffeeMaker, KnifeBlock, UtensilCrock, CuttingBoard, DishRack,
    Pot, FryingPan, Canisters, PaperTowel, WineBottle, HerbPots, BeerCans, PizzaBox, Ashtray,
    // living
    TableLamp, FloorLamp, Candles, VaseFlowers, Remote, GameConsole, PictureFrame, ThrowBlanket, Cushion, Guitar,
    Dumbbells, Toys, PetBed, TrashCan, LaundryBasket, ClothesHeap, Shoes, Sneakers, UmbrellaStand, CoatHooks,
    CardboardBoxes,
    // walls
    ArtBlocks, ArtLake, ArtPrairie, ArtGrid, ArtPoster, ArtWide, MirrorRound, WallClock, PhotoFrames, Calendar,
    TowelRail,
    // bath
    Towels, ToothbrushCup, Shampoo, ToiletPaper, BathMat,
    // office
    Monitor, Keyboard, Laptop, DeskPhone, PenCup, DeskPlant, InTray, DeskLamp,
    // pocketables
    Wallet, CashRoll, Phone, Watch, CarKeys, PillBottles, JewelryBox, AlarmClock, Glasses,
    Count
};
constexpr int kPropCount = int(Prop::Count);

enum class Mount : uint8_t { Surface, Floor, Wall };

// What picking a prop up gives you (I4c); None: it stays where it is.
enum class Loot : uint8_t { None, Cash, Wallet, Phone, Watch, Jewelry, Keys, Pills, Beer, Wine };

const char* propNodeName(Prop p);
const char* propName(Prop p); // as the game words it ("a wallet")
// Its size as modelled (x across its front, y up, z front to back); the
// loaded model's once loadClutterKit has run.
glm::vec3 propSize(Prop p);
Mount propMount(Prop p);
Loot propLoot(Prop p);
bool propSolid(Prop p); // stands in the way on the floor (a guitar, not a pair of shoes)

struct Household {
    float tidy = 0.6f;    // 0 a tip .. 1 spotless
    float wealth = 0.5f;  // 0 broke .. 1 well off
    bool kids = false, smoker = false, drinker = false, reader = false, cook = false, gamer = false;
    bool musician = false, fit = false, pet = false, homeOffice = false;
    int people = 1;
    bool vacant = false; // nobody lives here (between tenants, long empty, burnt out)
    bool squat = false;  // someone sleeping rough in a derelict building
};
// A unit's household (unit -1: the building's common parts, or an office,
// hotel or shop's staff).
Household householdFor(const FloorPlan& plan, int unit);
std::string describe(const Household& h);

// One prop placed in a plan: `at` its footprint centre (plan u, v), `y` its
// bottom above the floor, `yaw` the way its front faces in the plan (0 +v,
// pi/2 +u), `on` the piece it stands on (-1: the floor or a wall).
struct PropPart {
    Prop prop = Prop::Mug;
    int room = -1;
    int floor = 0;
    glm::vec2 at{0.0f};
    float y = 0.0f;
    float yaw = 0.0f;
    int on = -1;
    uint64_t seed = 0;
    glm::vec2 front() const;
    Rect rect() const; // its footprint (axis-aligned round its turn)
};

// Every prop in a building (real floors only), from its plan, furniture and kit.
std::vector<PropPart> dressPlan(const FloorPlan& plan, const std::vector<Piece>& pieces, const std::vector<KitPart>& kit);

// Every rule the props break, in words: inside their room, on something
// (resting on its top, inside its footprint) or against a wall, clear of
// each other, doors and windows, and the rooms still walkable.
std::vector<std::string> checkClutter(const FloorPlan& plan, const std::vector<Piece>& pieces, const std::vector<PropPart>& props);

glm::mat3 propMatrix(const PropPart& part, const glm::vec3& worldU, const glm::vec3& worldV);

// The kit's meshes, indexed by Prop (a missing file: small boxes stand in).
std::vector<redline::MeshData> loadClutterKit(redline::TextureLibrary& textures);

} // namespace sandbox::interiors
