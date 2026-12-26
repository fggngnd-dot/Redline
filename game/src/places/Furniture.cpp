#include "places/Furniture.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <redline/Log.h>
#include <redline/MeshBuilder.h>
#include <redline/Model.h>

namespace sandbox {

namespace {

using C = FurnitureCategory;
constexpr float kPi = 3.14159265f;

std::string gltf(const char* name)
{
    return std::string("models/") + name + "/" + name + "_1k.gltf";
}

const std::vector<FurnitureInfo>& table()
{
    static const std::vector<FurnitureInfo> t = [] {
        std::vector<FurnitureInfo> v;
        auto add = [&](FurnitureId id, const char* name, const char* model, std::vector<std::string> nodes, C cat,
                       int price, glm::vec3 size, float yaw = 0.0f, bool hangs = false) {
            v.push_back({id, name, gltf(model), std::move(nodes), cat, price, size, yaw, hangs});
        };
        // Seats measured off each model (the top of the seat, a cushion as it gives a couple of centimetres
        // under someone): FurnitureChecks holds these to the loaded files. Real seats for comparison: a
        // dining chair 0.43-0.48 m (a 0.74-0.76 m table over it), a sofa 0.38-0.46, a lounge chair 0.35-0.40,
        // a counter stool 0.61-0.69 (a 0.91 m counter), a bar stool 0.74-0.79 (a 1.05 m bar).
        auto seat = [&](float h) { v.back().seat = h; };
        using F = FurnitureId;
        add(F::Sofa, "Hadley three-seat sofa", "Sofa_01", {}, C::Seating, 1290, {1.6f, 0.8f, 0.7f}); seat(0.36f);
        add(F::SofaChesterfield, "Bramwell sofa", "sofa_02", {}, C::Seating, 1840, {1.8f, 0.7f, 0.8f}); seat(0.38f);
        add(F::SofaSectional, "Lakeshore sectional", "sofa_03", {}, C::Seating, 3450, {2.7f, 1.1f, 0.9f}); seat(0.52f); // deep, thick cushions
        add(F::ArmChair, "Wingback armchair", "ArmChair_01", {}, C::Seating, 640, {0.85f, 1.07f, 0.8f}); seat(0.47f);
        add(F::ModernArmChair, "Studio armchair", "modern_arm_chair_01", {}, C::Seating, 890, {0.8f, 1.0f, 1.0f}); seat(0.51f); // a loose cushion over the seat
        add(F::LoungeChair, "Mid-century lounge chair", "mid_century_lounge_chair", {}, C::Seating, 2150, {1.0f, 1.2f, 1.2f}); seat(0.39f); // a tilted shell, lower at the back
        add(F::Ottoman, "Tufted ottoman", "Ottoman_01", {}, C::Seating, 310, {0.9f, 0.6f, 0.6f}); seat(0.58f);
        add(F::CoffeeTable, "Oak coffee table", "CoffeeTable_01", {}, C::Tables, 420, {1.5f, 0.5f, 1.0f});
        add(F::ModernCoffeeTable, "Slab coffee table", "modern_coffee_table_01", {}, C::Tables, 560, {0.6f, 0.4f, 1.2f});
        add(F::IndustrialTable, "Iron side table", "industrial_coffee_table", {}, C::Tables, 260, {0.8f, 0.76f, 0.64f});
        add(F::DiningTable, "Farmhouse dining table", "dining_table", {"dining_table"}, C::Tables, 1180, {2.2f, 0.9f, 1.4f});
        add(F::DiningChair, "Dining chair", "dining_chair_02", {}, C::Seating, 180, {0.45f, 0.97f, 0.58f}); seat(0.44f);
        // (round_wooden_table_01 is a 1.0 m high pedestal table 1.4 m across, chest height to anyone on a
        // chair: drawn at a dining table's 0.76 m, which makes it 1.05 m across, a round table for four.)
        add(F::RoundTable, "Round pedestal table", "round_wooden_table_01", {}, C::Tables, 390, {1.05f, 0.76f, 1.05f});
        v.back().toHeight = true;
        // (WoodenChair_01 is a 2.3 m gothic hall chair: scaled down to a kitchen chair it came out a
        // quarter metre across. The plain wooden dining chair stands in for it.)
        add(F::WoodenChair, "Kitchen chair", "dining_chair_02", {}, C::Seating, 95, {0.45f, 0.97f, 0.58f}); seat(0.44f);
        add(F::Bed, "Carved queen bed", "GothicBed_01", {}, C::Beds, 2600, {1.5f, 1.5f, 2.05f});
        add(F::Nightstand, "Nightstand", "ClassicNightstand_01", {}, C::Beds, 240, {0.57f, 0.7f, 0.42f});
        add(F::Dresser, "Six-drawer dresser", "drawer_cabinet", {}, C::Storage, 720, {1.14f, 1.88f, 0.5f});
        add(F::Sideboard, "Walnut sideboard", "modern_wooden_cabinet", {}, C::Storage, 1350, {2.4f, 0.7f, 0.7f});
        add(F::VintageCabinet, "Vintage china cabinet", "vintage_cabinet_01", {}, C::Storage, 1980, {2.0f, 2.6f, 0.65f});
        add(F::Bookshelf, "Bookshelf", "wooden_bookshelf_worn", {}, C::Storage, 380, {1.37f, 2.06f, 0.58f});
        add(F::SideTable, "Side table", "side_table_01", {}, C::Tables, 150, {0.55f, 0.55f, 0.45f});
        add(F::WallShelf, "Tall shelf", "Shelf_01", {}, C::Storage, 120, {1.0f, 2.08f, 0.26f});
        add(F::BarStool, "Counter stool", "bar_chair_round_01", {}, C::Seating, 140, {0.5f, 0.75f, 0.5f}); seat(0.67f); v.back().footrest = 0.19f;
        add(F::MetalStool, "Shop stool", "metal_stool_01", {}, C::Garage, 70, {0.35f, 0.88f, 0.35f}); seat(0.85f); v.back().footrest = 0.20f; // a drafting stool, its lower ring
        add(F::SteelShelves, "Steel shelving", "steel_frame_shelves_01", {}, C::Garage, 210, {1.1f, 2.1f, 0.5f});
        add(F::ToolCart, "Rolling tool cart", "tool_cart", {}, C::Garage, 340, {1.27f, 0.96f, 0.75f});
        add(F::ToolChest, "Tool chest", "metal_tool_chest", {}, C::Garage, 160, {0.69f, 0.5f, 0.32f});
        add(F::OfficeDesk, "Steel office desk", "metal_office_desk", {}, C::Tables, 690, {2.0f, 0.79f, 0.95f});
        add(F::DeskLamp, "Desk lamp", "desk_lamp_arm_01", {}, C::Lighting, 85, {0.2f, 0.9f, 0.6f});
        add(F::CeilingLamp, "Pendant lamp", "modern_ceiling_lamp_01", {}, C::Lighting, 230, {0.43f, 0.95f, 0.43f}, 0.0f, true);
        add(F::Chandelier, "Brass chandelier", "Chandelier_01", {}, C::Lighting, 1450, {0.75f, 0.8f, 0.8f}, 0.0f, true);
        add(F::PendantLamp, "Industrial pendant", "hanging_industrial_lamp", {}, C::Lighting, 190, {0.55f, 1.36f, 0.55f}, 0.0f, true);
        add(F::FluorescentLight, "Shop light", "mounted_fluorescent_lights", {"mounted_fluorescent_lights_a"}, C::Lighting, 45,
            {0.91f, 0.05f, 0.05f}, 0.0f, true);
        add(F::PlantCalathea, "Calathea in a pot", "calathea_orbifolia_01", {"calathea_orbifolia_01_a"}, C::Plants, 65, {0.6f, 0.4f, 0.6f});
        add(F::PlantAnthurium, "Anthurium in a pot", "anthurium_botany_01", {"anthurium_botany_01_a"}, C::Plants, 75, {0.3f, 0.5f, 0.3f});
        add(F::PlantFern, "Boston fern", "fern_02", {"fern_02_a"}, C::Plants, 45, {0.5f, 0.43f, 0.5f});
        add(F::CardboardBox, "Moving box", "cardboard_box_01", {}, C::Decor, 5, {0.4f, 0.34f, 0.52f});
        add(F::DisplayShelves, "Display shelves", "wooden_display_shelves_01", {}, C::Storage, 460, {0.37f, 1.56f, 1.08f});
        add(F::Crate, "Milk crate", "plastic_crate_01", {}, C::Decor, 12, {0.3f, 0.26f, 0.41f});
        add(F::Toolbox, "Toolbox", "metal_toolbox", {}, C::Garage, 55, {0.4f, 0.17f, 0.32f});
        return v;
    }();
    return t;
}

std::array<glm::vec3, kFurnitureCount> g_size{};
std::array<bool, kFurnitureCount> g_loaded{};

struct Added {
    FurnitureInfo info;
    FurnitureId like;
};
std::vector<Added> g_added;

} // namespace

const FurnitureInfo& furnitureInfo(FurnitureId id)
{
    return furnitureAdded(id) ? g_added[size_t(int(id) - kFurnitureCount)].info : table()[size_t(int(id))];
}

FurnitureId addFurniture(FurnitureInfo info, FurnitureId like)
{
    info.id = FurnitureId(furnitureCount());
    g_added.push_back({std::move(info), like});
    return g_added.back().info.id;
}

int furnitureCount() { return kFurnitureCount + int(g_added.size()); }

FurnitureId furnitureLike(FurnitureId id) { return furnitureAdded(id) ? g_added[size_t(int(id) - kFurnitureCount)].like : id; }

void clearAddedFurniture() { g_added.clear(); }

const char* furnitureCategoryName(FurnitureCategory c)
{
    switch (c) {
    case C::Seating: return "Seating";
    case C::Tables: return "Tables";
    case C::Beds: return "Beds";
    case C::Storage: return "Storage";
    case C::Lighting: return "Lighting";
    case C::Plants: return "Plants";
    case C::Garage: return "Garage";
    default: return "Decor";
    }
}

// A plant from its file stood in a tapered planter (fibreglass/ceramic, as offices use), its
// roots sunk a little into the soil. Planter about 0.4-0.55 m tall, its rim a touch narrower
// than the leaves.
redline::MeshData potted(const redline::MeshData& plant, int k)
{
    const glm::vec3 raw = plant.bounds.max - plant.bounds.min;
    const float spread = std::max(raw.x, raw.z);
    const float r = std::clamp(spread * 0.3f, 0.16f, 0.27f);
    const float h = std::clamp(0.3f + spread * 0.2f, 0.4f, 0.55f);
    // Three finishes in turn: white gloss, charcoal, warm stone.
    static const glm::vec3 kFinish[3] = {{0.82f, 0.81f, 0.78f}, {0.11f, 0.11f, 0.12f}, {0.52f, 0.47f, 0.41f}};
    const glm::vec3 pot = kFinish[k % 3], soil(0.16f, 0.12f, 0.09f);
    redline::MeshBuilder mb;
    std::vector<redline::LoftRing> rings = {
        {{0.0f, 0.0f, 0.0f}, r * 0.74f, r * 0.74f, pot * 0.8f},
        {{0.0f, 0.03f, 0.0f}, r * 0.76f, r * 0.76f, pot},
        {{0.0f, h - 0.035f, 0.0f}, r, r, pot},
        {{0.0f, h, 0.0f}, r * 1.04f, r * 1.04f, pot},
        {{0.0f, h, 0.0f}, r * 0.93f, r * 0.93f, soil},
    };
    mb.loft(rings, {1, 0, 0}, {0, 0, 1}, 28, redline::Material::Interior, true, true);
    // Bring the model's own origin into the mesh, its roots 3 cm into the soil.
    const glm::vec3 ground(-(plant.bounds.min.x + plant.bounds.max.x) * 0.5f, h - 0.03f - plant.bounds.min.y,
                           -(plant.bounds.min.z + plant.bounds.max.z) * 0.5f);
    redline::MeshData centred = plant;
    centred.origin = glm::vec3(0.0f);
    for (redline::Vertex& v : centred.vertices)
        v.position += plant.origin;
    mb.append(centred, glm::mat3(1.0f), ground);
    redline::MeshData out = std::move(mb.data());
    out.origin = glm::vec3(0.0f);
    return out;
}

std::vector<redline::MeshData> loadFurnitureModels(redline::TextureLibrary& textures)
{
    std::vector<redline::MeshData> out(static_cast<size_t>(kFurnitureCount));
    int missing = 0;
    size_t triangles = 0;
    for (int k = 0; k < kFurnitureCount; ++k) {
        const FurnitureInfo& f = table()[size_t(k)];
        redline::ModelLoadOptions opt;
        opt.groundAtZero = true;
        opt.centerXZ = true;
        opt.nodes = f.nodes;
        opt.material = redline::Material::Interior; // lit by the room's lights
        std::string error;
        redline::MeshData data;
        if (redline::loadGltfModel(redline::assetPath(f.file), textures, data, opt, &error)) {
            // Some files are authored in odd units: if the model is far off its
            // catalogue height, scale it to that height.
            const glm::vec3 raw = data.bounds.max - data.bounds.min;
            float scale = 1.0f;
            if (f.toHeight && raw.y > 0.01f) {
                scale = f.size.y / raw.y;
            } else if (raw.y > 0.01f && (raw.y > f.size.y * 2.2f || raw.y < f.size.y / 2.2f)) {
                scale = f.size.y / raw.y;
                char note[160];
                std::snprintf(note, sizeof note, "Furniture %s: %.2f m tall in its file, scaled to %.2f m", f.name,
                              double(raw.y), double(f.size.y));
                redline::log::info(note);
            }
            if (f.yawOffset != 0.0f || scale != 1.0f) {
                const float c = std::cos(f.yawOffset), sn = std::sin(f.yawOffset);
                const glm::mat3 r{glm::vec3(c, 0, -sn), glm::vec3(0, 1, 0), glm::vec3(sn, 0, c)};
                redline::MeshData turned;
                turned.origin = glm::vec3(0.0f);
                for (redline::Vertex v : data.vertices) {
                    v.position = r * ((v.position + data.origin) * scale);
                    v.normal = r * v.normal;
                    turned.vertices.push_back(v);
                    turned.bounds.include(v.position);
                }
                turned.indices = data.indices;
                data = std::move(turned);
            }
            // The Poly Haven house plants are the plants alone, roots on the ground: stand each in a
            // floor planter, as they'd be in a lobby or an office, or they read as weeds on the floor.
            if (f.category == C::Plants)
                data = potted(data, k);
            g_size[size_t(k)] = data.bounds.max - data.bounds.min;
            g_loaded[size_t(k)] = true;
            triangles += data.indices.size() / 3;
            out[size_t(k)] = std::move(data);
        } else {
            ++missing;
            redline::log::warn("Furniture model missing (a plain box stands in): " + error);
            redline::MeshBuilder mb;
            const glm::vec3 s = f.size;
            mb.box({-s.x * 0.5f, 0.0f, -s.z * 0.5f}, {s.x * 0.5f, s.y, s.z * 0.5f}, {0.55f, 0.5f, 0.45f},
                   redline::Material::Interior);
            g_size[size_t(k)] = s;
            out[size_t(k)] = std::move(mb.data());
        }
    }
    char msg[160];
    std::snprintf(msg, sizeof msg, "Furniture: %d models (%d missing), %zuk triangles in all", kFurnitureCount, missing,
                  triangles / 1000);
    redline::log::info(msg);
    return out;
}

glm::vec3 furnitureSize(FurnitureId id)
{
    if (furnitureAdded(id))
        return furnitureInfo(id).size;
    const size_t k = size_t(int(id));
    return g_loaded[k] ? g_size[k] : table()[k].size;
}

float furnitureSeat(FurnitureId id) { return furnitureInfo(id).seat; }

float furnitureFootrest(FurnitureId id) { return furnitureInfo(id).footrest; }

float furnitureDrop(FurnitureId id) { return furnitureSize(id).y; }

} // namespace sandbox
