#include "looks/Appearance.h"

#include "CharacterMeshes.h"
#include "body/Ink.h"

#include <algorithm>
#include <cmath>

namespace sandbox::looks {

namespace {
float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
bool has(const std::vector<std::string>& v, std::initializer_list<const char*> names)
{
    for (const std::string& s : v)
        for (const char* n : names)
            if (s.find(n) != std::string::npos)
                return true;
    return false;
}
const char* his(bool female) { return female ? "her" : "his"; }
} // namespace

Worn wornFrom(const CharacterLook& look)
{
    Worn w;
    if (!look.outfit.empty() && !look.pack.empty()) {
        // Real garments (characters C2): by name.
        const bool jacket = has(look.outfit, {"bomber", "jacket", "hoodie", "coat", "parka", "blazer"});
        const bool top = jacket || has(look.outfit, {"tee", "shirt", "sweater", "top", "polo", "vest"});
        w.shirt = top;
        w.longSleeves = jacket || has(look.outfit, {"longsleeve", "sweater", "shirt_long"});
        w.longPants = has(look.outfit, {"jeans", "pants", "trousers", "joggers", "slacks"});
    } else {
        w.shirt = true;
        w.longSleeves = look.wearsJacket || !look.shortSleeves || look.coatLength > 0.0f;
        w.longPants = !look.shorts;
    }
    w.gloves = look.gloves;
    w.scarf = look.scarf;
    w.hat = look.hat == 1;
    w.hood = look.hat == 2;
    if (look.coatLength > 0.0f) {
        w.shirt = true;
        w.longSleeves = true;
    }
    return w;
}

std::string ageWords(float age)
{
    const int decade = std::clamp(int(age) / 10, 1, 8);
    static const char* names[] = {"", "teens", "twenties", "thirties", "forties", "fifties", "sixties", "seventies", "eighties"};
    const int inDecade = int(age) % 10;
    const char* part = inDecade < 4 ? "early " : inDecade < 7 ? "mid " : "late ";
    if (decade == 1)
        return "late teens";
    return std::string(part) + names[decade];
}

std::string hairColourWords(const glm::vec3& c)
{
    const float lum = 0.3f * c.r + 0.55f * c.g + 0.15f * c.b;
    if (lum > 0.45f && c.r > c.b * 1.3f)
        return "blond";
    if (lum > 0.5f)
        return "grey";
    if (c.r > c.g * 1.6f && c.r > 0.25f)
        return "red";
    if (lum < 0.07f)
        return "black";
    if (lum < 0.16f)
        return "dark brown";
    return "light brown";
}

std::string Appearance::marksWords() const
{
    std::string out;
    for (size_t i = 0; i < marks.size() && i < 2; ++i) {
        if (marks[i].distinct < 0.25f && i > 0)
            break;
        out += (out.empty() ? "" : ", ") + marks[i].words;
    }
    return out;
}

Appearance appraise(const AppearanceInput& in)
{
    using namespace body;
    Appearance a;
    const Worn& w = in.worn;
    const char* hisHer = his(in.female);
    a.sex = in.female ? "female" : "male";
    a.faceHidden = w.mask ? 1.0f : clamp01((w.hood ? 0.35f : 0.0f) + (w.sunglasses ? 0.25f : 0.0f) + (w.scarf ? 0.15f : 0.0f) + (w.hat ? 0.1f : 0.0f));
    if (!in.body) {
        a.age = "early thirties";
        a.build = "medium build";
        return a;
    }
    const Body& b = *in.body;
    const Grooming& g = b.grooming();
    a.age = ageWords(b.profile.age);
    a.build = b.buildWords();

    // Hair: hidden under a hood or a mask.
    if (!w.mask && !w.hood) {
        const std::string words = hairWords(g.hair, g.hairStyle); // "short (a high fade)", "braids", "a shaved head"
        // A dye job shows until it has grown most of the way out; roots show from a centimetre in.
        std::string colour = hairColourWords(in.hairColour), roots;
        if (g.dye > 0 && g.dye < int(hairDyeTable().size()) && dyeLeft(g.topCm(), g.dyeGrownCm) > 0.3f) {
            colour = hairDyeTable()[size_t(g.dye)].word;
            if (g.dyeGrownCm > 1.0f)
                roots = " with " + hairColourWords(in.hairColour) + " roots";
        }
        const size_t paren = words.find(" (");
        const std::string length = words.substr(0, paren);
        const bool plainLength = length == "buzzed" || length == "short" || length == "medium-length" || length == "long" || length == "very long";
        if (!plainLength)
            a.hair = words; // "braids", "locs", "a shaved head"
        else if (paren != std::string::npos)
            a.hair = length + " " + colour + " hair" + roots + ", " + words.substr(paren + 2, words.size() - paren - 3);
        else
            a.hair = length + " " + colour + " hair" + roots;
    }
    if (!w.mask && !in.female) {
        const std::string beard = beardWords(g.beard, g.beardStyle);
        if (beard != "clean-shaven")
            a.facialHair = beard;
        else
            a.facialHair = "clean-shaven";
    }

    // --- Marks: what shows ---
    auto visible = [&](BodySpot s) {
        switch (s) {
        case BodySpot::Face: return !w.mask;
        case BodySpot::Neck: return !w.mask && !w.scarf;
        case BodySpot::Chest:
        case BodySpot::Back: return !w.shirt;
        case BodySpot::LeftArm:
        case BodySpot::RightArm: return !w.longSleeves;
        case BodySpot::LeftHand:
        case BodySpot::RightHand: return !w.gloves;
        case BodySpot::LeftLeg:
        case BodySpot::RightLeg:
        case BodySpot::LeftThigh:
        case BodySpot::RightThigh: return !w.longPants;
        case BodySpot::LeftForearm:
        case BodySpot::RightForearm: return !w.longSleeves;
        case BodySpot::Stomach:
        case BodySpot::Ribs: return !w.shirt;
        case BodySpot::Throat: return !w.mask && !w.scarf;
        case BodySpot::BehindEar: return !w.hood && !w.mask;
        case BodySpot::LeftKnuckles:
        case BodySpot::RightKnuckles: return !w.gloves;
        default: return true;
        }
    };
    const auto& inkTable = tattooTable();
    auto inkWord = [&](const Tattoo& t) -> std::string {
        return t.design >= 0 && t.design < int(inkTable.size()) ? inkTable[size_t(t.design)].word : "a tattoo";
    };
    auto inkDistinct = [&](const Tattoo& t) {
        return t.design >= 0 && t.design < int(inkTable.size()) ? inkTable[size_t(t.design)].distinct : 0.5f;
    };
    int armInk = 0, handInk = 0;
    bool leftArm = false, rightArm = false;
    std::string knuckles[2];
    for (const Tattoo& t : g.tattoos) {
        if (!visible(t.spot))
            continue;
        // Big, bold and fresh ink sticks better.
        const float sizeBoost = t.size >= 2 ? 0.1f : t.size == 0 ? -0.1f : 0.0f;
        switch (t.spot) {
        case BodySpot::Face:
            a.marks.push_back({inkWord(t) + " tattooed on " + hisHer + " face", std::max(0.95f, inkDistinct(t)), true});
            break;
        case BodySpot::Throat:
            a.marks.push_back({inkWord(t) + " tattooed on " + hisHer + " throat", 0.85f + sizeBoost, true});
            break;
        case BodySpot::BehindEar: a.marks.push_back({std::string("a little tattoo behind ") + hisHer + " ear", 0.4f, true}); break;
        case BodySpot::LeftKnuckles: knuckles[0] = inkWord(t); break;
        case BodySpot::RightKnuckles: knuckles[1] = inkWord(t); break;
        case BodySpot::LeftForearm:
        case BodySpot::RightForearm:
            a.marks.push_back({inkWord(t) + " on " + hisHer + " forearm", 0.45f + 0.3f * inkDistinct(t) + sizeBoost, false});
            break;
        case BodySpot::Stomach:
        case BodySpot::Ribs: a.marks.push_back({std::string("a tattoo on ") + hisHer + " stomach", 0.45f, false}); break;
        case BodySpot::LeftThigh:
        case BodySpot::RightThigh: a.marks.push_back({"a tattooed thigh", 0.35f, false}); break;
        case BodySpot::Neck: a.marks.push_back({std::string("a tattoo on ") + hisHer + " neck", 0.8f, true}); break;
        case BodySpot::Chest: a.marks.push_back({std::string("a tattoo across ") + hisHer + " chest", 0.6f, false}); break;
        case BodySpot::Back: a.marks.push_back({std::string("a tattoo on ") + hisHer + " back", 0.5f, false}); break;
        case BodySpot::LeftHand:
        case BodySpot::RightHand: ++handInk; break;
        case BodySpot::LeftArm: ++armInk, leftArm = true; break;
        case BodySpot::RightArm: ++armInk, rightArm = true; break;
        case BodySpot::LeftLeg:
        case BodySpot::RightLeg: a.marks.push_back({"a tattooed leg", 0.35f, false}); break;
        default: break;
        }
    }
    if (!knuckles[0].empty() || !knuckles[1].empty()) {
        const std::string words = knuckles[0].empty() ? knuckles[1] : knuckles[1].empty() ? knuckles[0] : knuckles[0] + " " + knuckles[1];
        a.marks.push_back({"\"" + words + "\" across " + hisHer + " knuckles", 0.92f, false});
    }
    if (handInk > 0)
        a.marks.push_back({"tattooed hands", 0.7f, false});
    if (leftArm && rightArm)
        a.marks.push_back({"tattoos on both arms", 0.6f, false});
    else if (armInk > 0)
        a.marks.push_back({std::string("a tattoo on ") + hisHer + (leftArm ? " left arm" : " right arm"), 0.45f, false});
    // Piercings and jewelry (LB4): face metal sticks in the mind; gold round the neck gets looked at.
    int facePieces = 0;
    bool goldChain = false;
    {
        for (const Jewel& j : g.jewels) {
            const JewelDef& d = jewelDef(j.piece);
            const bool ear = j.piece == JewelPiece::LobeStudL || j.piece == JewelPiece::LobeStudR || j.piece == JewelPiece::LobeHoopL ||
                             j.piece == JewelPiece::LobeHoopR || j.piece == JewelPiece::HelixHoopR;
            const bool neck = j.piece == JewelPiece::CubanChain || j.piece == JewelPiece::RopeChain || j.piece == JewelPiece::TagChain;
            const bool hand = j.piece == JewelPiece::PinkyRing || j.piece == JewelPiece::SignetRing;
            const bool wrist = j.piece == JewelPiece::Watch || j.piece == JewelPiece::ChainBracelet;
            if ((d.face && w.mask) || (ear && w.hood) || (neck && w.scarf) || (hand && w.gloves))
                continue;
            const std::string metal = j.metal == JewelMetal::Gold ? "gold" : j.metal == JewelMetal::Silver ? "silver" : "black";
            std::string words = d.word;
            if (j.piece == JewelPiece::CubanChain)
                words = "a heavy " + metal + " chain";
            else if (j.piece == JewelPiece::TagChain)
                words = metal + " dog tags";
            else if (words.rfind("a ", 0) == 0)
                words = "a " + metal + " " + words.substr(2); // "a gold nose ring"
            float distinct = d.distinct;
            if (wrist && w.longSleeves)
                distinct *= 0.5f; // mostly under the cuff
            if (neck && j.metal == JewelMetal::Gold)
                distinct += 0.15f, goldChain = true;
            a.marks.push_back({words, std::min(distinct, 0.95f), d.face});
            a.jewelry += (a.jewelry.empty() ? "" : ", ") + words;
            facePieces += d.face && !ear ? 1 : 0;
        }
    }
    // Fresh hurts on the face, and anything wrong with how he moves.
    for (const Injury& i : b.injuries()) {
        if (i.kind == InjuryKind::Bruising && i.spot == BodySpot::Face && !w.mask) {
            const BruiseStage st = bruiseStage(i);
            const float sev = i.severity * (st == BruiseStage::Yellow ? 0.4f : 1.0f);
            if (sev > 0.25f)
                a.marks.push_back({"a black eye", 0.55f + 0.3f * sev, true});
        } else if (i.kind == InjuryKind::BrokenArm && i.treated) {
            a.marks.push_back({std::string(hisHer) + (i.left ? " left" : " right") + " arm in a cast", 0.85f, false});
        } else if (i.kind == InjuryKind::BrokenLeg) {
            a.marks.push_back({"a bad limp", 0.6f, false});
        }
    }
    for (const Scar& s : g.scars)
        if (s.spot == BodySpot::Face && !w.mask)
            a.marks.push_back({std::string("a scar on ") + hisHer + " face", 0.6f, true});
    if (!w.mask)
        for (const std::string& m : in.bakedMarks)
            a.marks.push_back({m, 0.2f, true});
    std::stable_sort(a.marks.begin(), a.marks.end(), [](const Mark& x, const Mark& y) { return x.distinct > y.distinct; });
    a.marks.erase(std::unique(a.marks.begin(), a.marks.end(), [](const Mark& x, const Mark& y) { return x.words == y.words; }),
                  a.marks.end());

    // --- Numbers ---
    a.smell = b.smell();
    a.haggard = b.haggard();
    a.bloody = clamp01(std::max(in.clothesBlood * 1.6f, in.skinBlood * 1.3f));
    const float topMark = a.marks.empty() ? 0.0f : a.marks.front().distinct;
    const float fresh = 1.0f - grownOut(g.hair, hairStyleTable()[size_t(std::clamp(g.hairStyle, 0, int(hairStyleTable().size()) - 1))]);
    const float scruff = clamp01((g.beardMm() - 15.0f) / 40.0f) * (g.beardStyle == 0 || g.beardStyle == findBeardStyle("Stubble") ? 1.0f : 0.3f);
    a.recognisable = clamp01((0.35f + 0.5f * topMark + 0.1f * float(std::min<size_t>(a.marks.size(), 4)) / 4.0f) * (1.0f - 0.85f * a.faceHidden));
    float faceInk = 0.0f;
    for (const Mark& m : a.marks)
        if (m.face && m.distinct > 0.7f)
            faceInk = 1.0f;
    a.respectable = clamp01(0.55f + 0.1f * (w.longSleeves && w.shirt ? 1.0f : 0.0f) + 0.1f * fresh - 0.12f * scruff -
                            0.4f * in.clothesDirt - 0.8f * a.bloody - 0.45f * a.smell - 0.2f * a.haggard - 0.15f * faceInk -
                            0.25f * (w.mask ? 1.0f : 0.0f) - (w.shirt ? 0.0f : 0.2f));
    int ink = 0;
    for (const Tattoo& t : g.tattoos)
        ink += visible(t.spot) ? 1 : 0;
    a.intimidating = clamp01(0.15f + 0.35f * b.muscle() + 0.1f * clamp01((b.weightKg() - 90.0f) / 30.0f) + 0.06f * float(std::min(ink, 4)) +
                             0.15f * faceInk + 0.35f * a.bloody + 0.2f * (w.mask ? 1.0f : 0.0f) + 0.05f * (w.hood ? 1.0f : 0.0f));
    // Metal through the face reads rougher to a clerk; heavy gold round the neck gets looked at by anyone.
    a.respectable = clamp01(a.respectable - std::min(0.08f, 0.03f * float(facePieces)));
    a.intimidating = clamp01(a.intimidating + 0.02f * float(std::min(facePieces, 3)) + (goldChain ? 0.05f : 0.0f));
    const float fitLook = 1.0f - std::fabs(b.muscle() - 0.65f) * 1.2f;
    a.attractive = clamp01(0.35f + 0.2f * fitLook - 0.35f * b.bodyFat() + 0.12f * fresh - 0.08f * scruff - 0.5f * a.smell -
                           0.3f * a.haggard - 0.3f * in.clothesDirt - 0.6f * a.bloody);
    return a;
}

namespace {
uint32_t fnv(const std::string& s, uint32_t h = 2166136261u)
{
    for (unsigned char c : s)
        h = (h ^ c) * 16777619u;
    return h ? h : 1u;
}
} // namespace

LookHashes lookHashes(const Appearance& a, uint32_t faceId)
{
    LookHashes h;
    h.covered = a.faceHidden;
    h.face = a.faceHidden >= 0.9f ? 0u : faceId;
    h.hair = a.hair.empty() ? 0u : fnv(a.hair);
    h.facialHair = a.facialHair.empty() ? 0u : fnv(a.facialHair);
    std::string marks;
    for (const Mark& m : a.marks)
        marks += m.words + "|";
    h.marks = marks.empty() ? 0u : fnv(marks);
    h.piercings = a.jewelry.empty() ? 0u : fnv(a.jewelry);
    return h;
}

} // namespace sandbox::looks
