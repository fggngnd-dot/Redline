#include "furniture/FurnitureStock.h"

#include "Random.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <utility>

namespace sandbox::furniture {

namespace {

std::vector<Stock> g_stock; // in the order of their ids
const std::vector<Piece>* g_pieces = nullptr;

FurnitureId builtIn(const std::string& name)
{
    static const std::pair<const char*, FurnitureId> kinds[] = {
        {"sofa", FurnitureId::Sofa},           {"armchair", FurnitureId::ArmChair},     {"coffee_table", FurnitureId::CoffeeTable},
        {"dining_table", FurnitureId::DiningTable}, {"round_table", FurnitureId::RoundTable}, {"dining_chair", FurnitureId::DiningChair},
        {"chair", FurnitureId::WoodenChair},   {"bed", FurnitureId::Bed},               {"nightstand", FurnitureId::Nightstand},
        {"dresser", FurnitureId::Dresser},     {"sideboard", FurnitureId::Sideboard},   {"cabinet", FurnitureId::VintageCabinet},
        {"bookshelf", FurnitureId::Bookshelf}, {"side_table", FurnitureId::SideTable},  {"bar_stool", FurnitureId::BarStool},
        {"desk", FurnitureId::OfficeDesk},     {"workbench", FurnitureId::IndustrialTable}, {"tool_chest", FurnitureId::ToolChest}, {"modern_armchair", FurnitureId::ModernArmChair},
        {"shelves", FurnitureId::SteelShelves},
        {"stool", FurnitureId::MetalStool},      {"ottoman", FurnitureId::Ottoman},
        {"decor", FurnitureId::CardboardBox},
    };
    for (const auto& k : kinds)
        if (name == k.first)
            return k.second;
    return FurnitureId::Count;
}

FurnitureCategory category(const std::string& name)
{
    for (int c = 0; c <= int(FurnitureCategory::Decor); ++c) {
        std::string n = furnitureCategoryName(FurnitureCategory(c));
        n[0] = char(n[0] - 'A' + 'a');
        if (n == name)
            return FurnitureCategory(c);
    }
    return FurnitureCategory::Decor;
}

std::string spaced(std::string s)
{
    std::replace(s.begin(), s.end(), '_', ' ');
    return s;
}

} // namespace

// stock PIECE like=bed use=bed category=beds looks=345 size=W,H,D middle=X,Z kilos=K made=wood sit=H top=H
int addStockText(const std::vector<Piece>& pieces, const std::string& text, std::vector<std::string>& problems, bool fillGaps)
{
    if (pieces.empty())
        return 0; // no hand-built furniture installed (a build without the packs): nothing to say about every line
    g_pieces = &pieces;
    std::istringstream lines(text);
    std::string line;
    int added = 0;
    while (std::getline(lines, line)) {
        line.resize(std::min(line.find('#'), line.size()));
        std::istringstream words(line);
        std::string word, id;
        if (!(words >> word))
            continue;
        if (word != "stock" || !(words >> id)) {
            problems.push_back("not a stock line: " + line);
            continue;
        }
        Stock s;
        FurnitureInfo info{};
        FurnitureId like = FurnitureId::Count;
        info.category = FurnitureCategory::Decor;
        bool bad = false;
        while (words >> word) {
            const size_t eq = word.find('=');
            const std::string key = word.substr(0, eq), value = eq == std::string::npos ? "" : word.substr(eq + 1);
            std::string v = value;
            std::replace(v.begin(), v.end(), ',', ' ');
            std::istringstream numbers(v);
            if (key == "like")
                like = builtIn(value);
            else if (key == "use")
                s.use = value;
            else if (key == "category")
                info.category = category(value);
            else if (key == "looks") {
                for (char c : value)
                    if (c >= '0' && c <= '5')
                        s.looks |= 1 << (c - '0');
            } else if (key == "size")
                bad = bad || !(numbers >> info.size.x >> info.size.y >> info.size.z);
            else if (key == "middle")
                bad = bad || !(numbers >> s.middleX >> s.middleZ);
            else if (key == "kilos")
                bad = bad || !(numbers >> s.kilos);
            else if (key == "sit")
                bad = bad || !(numbers >> s.sit);
            else if (key == "top")
                bad = bad || !(numbers >> s.top);
            else if (key == "made")
                s.made = value;
            else
                bad = true;
        }
        for (size_t i = 0; i < pieces.size() && s.piece < 0; ++i)
            if (pieces[i].id == id)
                s.piece = int(i);
        if (bad || s.piece < 0 || like == FurnitureId::Count || !(info.size.x > 0.0f && info.size.y > 0.0f && info.size.z > 0.0f)) {
            problems.push_back(s.piece < 0 ? "no such piece: " + id : "can't read the line for " + id);
            continue;
        }
        if (std::any_of(g_stock.begin(), g_stock.end(), [&](const Stock& o) { return o.piece == s.piece; })) {
            if (!fillGaps)
                problems.push_back("listed twice: " + id);
            continue;
        }
        const Piece& p = pieces[size_t(s.piece)];
        info.file = "furniture/" + p.group + "/" + p.id;
        info.price = p.price;
        for (int v = -1; v < int(p.variants.size()); ++v) {
            // The catalogue keeps plain pointers to names: these stay for good.
            static std::vector<std::unique_ptr<std::string>> names;
            names.push_back(std::make_unique<std::string>(v < 0 ? p.name : p.name + ", " + spaced(p.variants[size_t(v)].name)));
            info.name = names.back()->c_str();
            info.nodes = v < 0 ? std::vector<std::string>{} : std::vector<std::string>{p.variants[size_t(v)].name};
            s.variant = v;
            s.id = addFurniture(info, like);
            g_stock.push_back(s);
        }
        ++added;
    }
    return added;
}

int addStock(const std::vector<Piece>& pieces, const std::string& folder, std::vector<std::string>& problems, bool fillGaps)
{
    std::vector<std::filesystem::path> lists;
    std::error_code none;
    for (const auto& e : std::filesystem::directory_iterator(folder, none))
        if (const std::string name = e.path().filename().string(); name.rfind("stock-", 0) == 0 && e.path().extension() == ".txt")
            lists.push_back(e.path());
    std::sort(lists.begin(), lists.end()); // the same order on every computer
    int added = 0;
    for (const auto& path : lists) {
        std::ifstream f(path);
        std::stringstream s;
        s << f.rdbuf();
        added += addStockText(pieces, s.str(), problems, fillGaps);
    }
    return added;
}

void clearStock()
{
    g_stock.clear();
    g_pieces = nullptr;
    clearAddedFurniture();
}

const std::vector<Stock>& stock() { return g_stock; }
const std::vector<Piece>* stockPieces() { return g_pieces; }

const Stock* stockOf(FurnitureId id)
{
    if (!furnitureAdded(id) || g_stock.empty())
        return nullptr;
    const int k = int(id) - int(g_stock.front().id);
    return k >= 0 && size_t(k) < g_stock.size() ? &g_stock[size_t(k)] : nullptr;
}

FurnitureId chooseStock(const std::string& use, int look, uint64_t seed, FurnitureId otherwise)
{
    // Runs of the same piece are its colours.
    std::vector<std::pair<size_t, size_t>> fits;
    for (size_t i = 0; i < g_stock.size(); ++i) {
        const Stock& s = g_stock[i];
        if (s.use != use || !(s.looks >> std::clamp(look, 0, 5) & 1))
            continue;
        if (!fits.empty() && g_stock[fits.back().first].piece == s.piece)
            ++fits.back().second;
        else
            fits.push_back({i, 1});
    }
    if (fits.empty())
        return otherwise;
    const auto& f = fits[size_t(hashOf(seed, 0x57, 1) % fits.size())];
    return g_stock[f.first + size_t(hashOf(seed, 0x57, 2) % f.second)].id;
}

bool placeStock(const std::vector<Piece>& pieces, FurnitureId id, const glm::vec3& position, const glm::mat3& basis, Placed& out)
{
    const Stock* s = stockOf(id);
    if (!s || size_t(s->piece) >= pieces.size())
        return false;
    out = Placed{};
    out.piece = s->piece;
    out.variant = s->variant;
    out.position = position - basis * glm::vec3(s->middleX, 0.0f, s->middleZ);
    out.basis = &basis;
    out.yaw = std::atan2(basis[2].x, basis[2].z); // (its lamps and the shade under it)
    out.open = &pieces[size_t(s->piece)].rest;
    return true;
}

} // namespace sandbox::furniture
