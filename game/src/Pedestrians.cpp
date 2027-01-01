#include "Pedestrians.h"
#include "HumanDetail.h"
#include <redline/Textures.h>
#include <redline/Log.h>

#include "timetravel/PeriodClothes.h"
#include "PeriodTraffic.h"
#include "life/Life.h"
#include "motion/Hands.h"
#include "AmbientScene.h"
#include "springfield/Springfield.h"
#include "timetravel/Era.h"
#include "Random.h"
#include "damage/WoundPoses.h"
#include "gore/GoreSettings.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using namespace redline::physics;

// Testing (REDLINE_STREET_ONLY=1): a street of nobody but the sculpted people; responders keep their uniforms.
int streetOnly(int look, uint64_t seed)
{
    static const bool only = std::getenv("REDLINE_STREET_ONLY") != nullptr;
    const auto& who = streetPeople();
    return only && !who.empty() && look < kCivilianLooks ? who[size_t(seed % who.size())].look : look;
}

namespace {
constexpr float kPi = 3.14159265f;
constexpr int kMaxRagdolls = 10;

// Skeleton sizes for the people of Kaskaw (metres, kg).
constexpr float kRigHeights[] = {1.60f, 1.67f, 1.74f, 1.80f, 1.87f};
constexpr float kRigMasses[] = {58.0f, 64.0f, 72.0f, 78.0f, 86.0f};

float yawToward(glm::vec2 d) { return std::atan2(d.x, d.y); }

float turnToward(float from, float to, float maxStep)
{
    float d = to - from;
    while (d > kPi) d -= 2.0f * kPi;
    while (d < -kPi) d += 2.0f * kPi;
    return from + std::clamp(d, -maxStep, maxStep);
}

glm::vec3 srgb(float r, float g, float b) { return {r, g, b}; }

bool onFoot(Pedestrian::State s)
{
    using S = Pedestrian::State;
    return s != S::Ragdoll && s != S::Down && s != S::GettingUp && s != S::Carried;
}

// The uniforms of the emergency services (after the everyday looks).
void addResponderLooks(std::vector<PedLook>& out)
{
    struct Uniform {
        const char* target;
        bool female;
        glm::vec3 skin, hair;
        float hairLength;
        int rig;
        glm::vec3 shirt, jacket, pants, shoes;
        bool jacketOn, shortSleeves;
    };
    const glm::vec3 navy = srgb(0.06f, 0.08f, 0.16f), black = srgb(0.04f, 0.04f, 0.045f);
    const glm::vec3 ppBlue = srgb(0.38f, 0.52f, 0.72f), turnout = srgb(0.50f, 0.42f, 0.25f), fireShirt = srgb(0.10f, 0.11f, 0.14f);
    const glm::vec3 lime = srgb(0.66f, 0.84f, 0.10f), orange = srgb(0.96f, 0.40f, 0.05f), yellow = srgb(0.90f, 0.80f, 0.08f);
    const glm::vec3 workGrey = srgb(0.34f, 0.35f, 0.37f), workNavy = srgb(0.10f, 0.12f, 0.20f);
    const glm::vec3 khaki = srgb(0.55f, 0.48f, 0.33f), pestGreen = srgb(0.14f, 0.25f, 0.16f);
    const glm::vec3 jeans = srgb(0.16f, 0.22f, 0.36f), boots = srgb(0.42f, 0.29f, 0.15f);
    const Uniform u[int(ResponderLook::Count)] = {
        // Shy Town Police: navy shirt and trousers, black shoes.
        {"caucasian-male-young", false, srgb(0.82f, 0.63f, 0.50f), srgb(0.12f, 0.08f, 0.05f), 0.0f, 3, navy, navy, navy, black, false, false},
        {"african-female-young", true, srgb(0.45f, 0.30f, 0.21f), srgb(0.05f, 0.04f, 0.03f), 0.35f, 1, navy, navy, navy, black, false, false},
        {"african-male-young", false, srgb(0.38f, 0.25f, 0.17f), srgb(0.05f, 0.04f, 0.03f), 0.0f, 3, navy, navy, navy, black, false, true},
        // Paramedics: light blue short-sleeved shirt, navy cargo trousers.
        {"asian-male-young", false, srgb(0.84f, 0.66f, 0.50f), srgb(0.06f, 0.05f, 0.04f), 0.0f, 2, ppBlue, navy, navy, black, false, true},
        {"caucasian-female-young", true, srgb(0.84f, 0.65f, 0.53f), srgb(0.40f, 0.26f, 0.12f), 0.45f, 1, ppBlue, navy, navy, black, false, true},
        // Firefighters: tan turnout coat and trousers over a dark shirt, black boots.
        {"caucasian-male-young", false, srgb(0.86f, 0.68f, 0.56f), srgb(0.30f, 0.20f, 0.12f), 0.0f, 4, fireShirt, turnout, turnout, black, true, false},
        {"african-male-young", false, srgb(0.52f, 0.36f, 0.25f), srgb(0.05f, 0.04f, 0.03f), 0.0f, 3, fireShirt, turnout, turnout, black, true, false},
        // Streets & Sanitation: lime hi-vis jackets over grey tees, navy work pants, black boots.
        {"african-male-young", false, srgb(0.42f, 0.28f, 0.19f), srgb(0.05f, 0.04f, 0.03f), 0.0f, 3, workGrey, lime, workNavy, black, true, false},
        {"african-female-young", true, srgb(0.50f, 0.34f, 0.24f), srgb(0.05f, 0.04f, 0.03f), 0.4f, 1, workGrey, lime, workNavy, black, true, false},
        {"caucasian-male-old", false, srgb(0.82f, 0.64f, 0.53f), srgb(0.55f, 0.53f, 0.50f), 0.0f, 3, workGrey, lime, workNavy, black, true, false},
        // Tow driver: dark work shirt under hi-vis, jeans colour work pants.
        {"caucasian-male-young", false, srgb(0.80f, 0.60f, 0.47f), srgb(0.14f, 0.09f, 0.06f), 0.0f, 4, fireShirt, lime, workNavy, black, true, false},
        // Parking enforcement aide: light blue shirt, navy trousers, hi-vis.
        {"asian-female-young", true, srgb(0.86f, 0.69f, 0.54f), srgb(0.06f, 0.05f, 0.04f), 0.45f, 1, ppBlue, lime, navy, black, true, false},
        // Road crews: orange hi-vis over dark tees.
        {"caucasian-male-young", false, srgb(0.86f, 0.68f, 0.56f), srgb(0.30f, 0.20f, 0.12f), 0.0f, 4, fireShirt, orange, workNavy, black, true, false},
        {"caucasian-female-young", true, srgb(0.84f, 0.65f, 0.53f), srgb(0.40f, 0.26f, 0.12f), 0.4f, 1, fireShirt, orange, workNavy, black, true, false},
        // Line worker: yellow hi-vis, denim.
        {"african-male-young", false, srgb(0.56f, 0.38f, 0.27f), srgb(0.05f, 0.04f, 0.03f), 0.0f, 4, workGrey, yellow, workNavy, black, true, false},
        // Animal control: khaki uniform shirt, dark trousers.
        {"caucasian-female-young", true, srgb(0.80f, 0.60f, 0.47f), srgb(0.62f, 0.48f, 0.28f), 0.5f, 1, khaki, khaki, navy, black, false, true},
        // Pest control: dark green work shirt.
        {"asian-male-young", false, srgb(0.84f, 0.66f, 0.50f), srgb(0.06f, 0.05f, 0.04f), 0.0f, 2, pestGreen, pestGreen, workNavy, black, false, true},
        // Building trades: lime or orange hi-vis vests over a work shirt, jeans, tan work boots.
        {"caucasian-male-old", false, srgb(0.84f, 0.64f, 0.52f), srgb(0.45f, 0.42f, 0.38f), 0.0f, 4, srgb(0.42f, 0.14f, 0.10f), lime, jeans, boots, true, false},
        {"caucasian-male-young", false, srgb(0.66f, 0.47f, 0.33f), srgb(0.05f, 0.04f, 0.03f), 0.0f, 3, workGrey, orange, jeans, boots, true, true},
        {"caucasian-female-young", true, srgb(0.84f, 0.65f, 0.53f), srgb(0.45f, 0.30f, 0.14f), 0.4f, 1, srgb(0.16f, 0.24f, 0.36f), lime, jeans, boots, true, false},
        // The medical examiner's removal crew: a navy windbreaker over a white shirt, khaki trousers.
        {"african-male-young", false, srgb(0.40f, 0.27f, 0.19f), srgb(0.30f, 0.29f, 0.28f), 0.0f, 3, srgb(0.90f, 0.90f, 0.88f), navy, khaki, black, true, false},
        {"caucasian-female-young", true, srgb(0.83f, 0.64f, 0.52f), srgb(0.10f, 0.07f, 0.05f), 0.45f, 1, srgb(0.90f, 0.90f, 0.88f), navy, khaki, black, true, false},
        // Mail carriers: the pale blue-grey uniform shirt, navy-grey trousers, black shoes.
        {"caucasian-male-young", false, srgb(0.68f, 0.50f, 0.36f), srgb(0.05f, 0.04f, 0.03f), 0.0f, 3, srgb(0.60f, 0.68f, 0.78f), navy, srgb(0.14f, 0.17f, 0.26f), black, false, true},
        {"african-female-young", true, srgb(0.47f, 0.32f, 0.22f), srgb(0.05f, 0.04f, 0.03f), 0.4f, 1, srgb(0.60f, 0.68f, 0.78f), navy, srgb(0.14f, 0.17f, 0.26f), black, false, true},
        // A lawn crew: lime hi-vis tees, khaki work trousers or jeans, boots.
        {"caucasian-male-young", false, srgb(0.70f, 0.52f, 0.38f), srgb(0.06f, 0.05f, 0.04f), 0.0f, 2, lime, lime, khaki, boots, false, true},
        {"caucasian-male-old", false, srgb(0.62f, 0.45f, 0.32f), srgb(0.20f, 0.18f, 0.16f), 0.0f, 3, lime, lime, jeans, boots, false, true},
        // The National Guard: a dark olive tee under a camouflage-tan blouse and trousers (one
        // mottled colour from a distance), tan combat boots.
        {"caucasian-male-young", false, srgb(0.80f, 0.61f, 0.48f), srgb(0.20f, 0.14f, 0.09f), 0.0f, 4, srgb(0.22f, 0.24f, 0.16f), srgb(0.42f, 0.40f, 0.30f), srgb(0.40f, 0.38f, 0.28f), srgb(0.55f, 0.45f, 0.30f), true, false},
        {"african-male-young", false, srgb(0.40f, 0.27f, 0.18f), srgb(0.05f, 0.04f, 0.03f), 0.0f, 4, srgb(0.22f, 0.24f, 0.16f), srgb(0.42f, 0.40f, 0.30f), srgb(0.40f, 0.38f, 0.28f), srgb(0.55f, 0.45f, 0.30f), true, false},
        {"caucasian-female-young", true, srgb(0.83f, 0.64f, 0.52f), srgb(0.30f, 0.20f, 0.11f), 0.3f, 1, srgb(0.22f, 0.24f, 0.16f), srgb(0.42f, 0.40f, 0.30f), srgb(0.40f, 0.38f, 0.28f), srgb(0.55f, 0.45f, 0.30f), true, false},
        // Street vendors. The paleteros: an older man in a white guayabera-style shirt and work
        // trousers, a younger one in a sun-faded red polo and jeans.
        {"caucasian-male-old", false, srgb(0.66f, 0.47f, 0.33f), srgb(0.32f, 0.30f, 0.28f), 0.0f, 3, srgb(0.92f, 0.91f, 0.86f), srgb(0.92f, 0.91f, 0.86f), srgb(0.30f, 0.27f, 0.22f), srgb(0.20f, 0.14f, 0.09f), false, true},
        {"caucasian-male-young", false, srgb(0.62f, 0.43f, 0.29f), srgb(0.05f, 0.04f, 0.03f), 0.0f, 2, srgb(0.62f, 0.16f, 0.14f), srgb(0.62f, 0.16f, 0.14f), jeans, srgb(0.12f, 0.12f, 0.13f), false, true},
        // An elotera: a teal blouse under a white apron (the jacket colour), dark trousers.
        {"caucasian-female-old", true, srgb(0.64f, 0.45f, 0.31f), srgb(0.10f, 0.08f, 0.07f), 0.55f, 1, srgb(0.10f, 0.45f, 0.46f), srgb(0.90f, 0.89f, 0.85f), srgb(0.12f, 0.12f, 0.15f), black, true, false},
        // The tamale man: a grey hooded sweatshirt under a dark quilted jacket, jeans (nights are cold).
        {"caucasian-male-young", false, srgb(0.58f, 0.40f, 0.27f), srgb(0.05f, 0.04f, 0.03f), 0.0f, 3, srgb(0.40f, 0.40f, 0.42f), srgb(0.10f, 0.11f, 0.13f), jeans, black, true, false},
        // The hot dog man: white tee, a red apron over it, black trousers.
        {"african-male-young", false, srgb(0.44f, 0.29f, 0.20f), srgb(0.05f, 0.04f, 0.03f), 0.0f, 4, srgb(0.93f, 0.93f, 0.92f), srgb(0.62f, 0.10f, 0.10f), black, black, true, false},
        // StreetWiser vendors: an olive fleece with the badge on a lanyard, a navy windbreaker.
        {"african-male-young", false, srgb(0.36f, 0.24f, 0.17f), srgb(0.25f, 0.24f, 0.23f), 0.0f, 3, srgb(0.30f, 0.32f, 0.22f), srgb(0.30f, 0.32f, 0.22f), srgb(0.20f, 0.20f, 0.22f), black, true, false},
        {"african-female-young", true, srgb(0.42f, 0.28f, 0.19f), srgb(0.05f, 0.04f, 0.03f), 0.35f, 1, srgb(0.50f, 0.20f, 0.30f), srgb(0.10f, 0.14f, 0.28f), jeans, black, true, false},
        // Mister Melty's driver: a pink Mister Melty polo, khaki shorts-length trousers.
        {"asian-male-young", false, srgb(0.80f, 0.62f, 0.47f), srgb(0.06f, 0.05f, 0.04f), 0.0f, 2, srgb(0.95f, 0.55f, 0.68f), srgb(0.95f, 0.55f, 0.68f), khaki, srgb(0.90f, 0.90f, 0.90f), false, true},
        // TV news. Reporters: a navy suit jacket over a pale blue shirt, charcoal trousers; a
        // red blazer over a black top, black trousers.
        {"caucasian-male-young", false, srgb(0.84f, 0.65f, 0.52f), srgb(0.22f, 0.15f, 0.09f), 0.0f, 3, srgb(0.66f, 0.76f, 0.88f), srgb(0.07f, 0.09f, 0.18f), srgb(0.17f, 0.17f, 0.19f), black, true, false},
        {"african-female-young", true, srgb(0.48f, 0.32f, 0.22f), srgb(0.05f, 0.04f, 0.03f), 0.5f, 1, srgb(0.06f, 0.06f, 0.07f), srgb(0.66f, 0.08f, 0.10f), black, black, true, false},
        // Photographers ("photogs"): a black station polo, grey cargo trousers, work boots; a dark
        // fleece over a tee, jeans, trainers.
        {"caucasian-male-old", false, srgb(0.80f, 0.61f, 0.49f), srgb(0.40f, 0.37f, 0.33f), 0.0f, 4, srgb(0.06f, 0.06f, 0.07f), srgb(0.06f, 0.06f, 0.07f), srgb(0.32f, 0.33f, 0.31f), boots, false, true},
        {"asian-female-young", true, srgb(0.85f, 0.68f, 0.53f), srgb(0.06f, 0.05f, 0.04f), 0.35f, 1, srgb(0.55f, 0.55f, 0.57f), srgb(0.12f, 0.13f, 0.16f), jeans, srgb(0.85f, 0.85f, 0.85f), true, false},
        // Funeral clothes: an older man's black suit over a white shirt; an older woman's black
        // coat and dress; a young man's black suit; a young woman's charcoal jacket over a black
        // blouse; a navy-black suit; a dark plum top under a black coat; an all-black suit with
        // a black shirt; a black dress and cardigan. Black dress shoes for all.
        {"caucasian-male-old", false, srgb(0.82f, 0.63f, 0.52f), srgb(0.62f, 0.60f, 0.58f), 0.0f, 3, srgb(0.92f, 0.92f, 0.90f), srgb(0.035f, 0.035f, 0.04f), srgb(0.07f, 0.07f, 0.08f), black, true, false},
        {"caucasian-female-old", true, srgb(0.40f, 0.27f, 0.19f), srgb(0.30f, 0.29f, 0.28f), 0.3f, 1, srgb(0.04f, 0.04f, 0.045f), srgb(0.03f, 0.03f, 0.035f), black, black, true, false},
        {"african-male-young", false, srgb(0.36f, 0.24f, 0.17f), srgb(0.05f, 0.04f, 0.03f), 0.0f, 3, srgb(0.93f, 0.93f, 0.92f), srgb(0.035f, 0.035f, 0.04f), srgb(0.04f, 0.04f, 0.045f), black, true, false},
        {"caucasian-female-young", true, srgb(0.85f, 0.66f, 0.54f), srgb(0.30f, 0.19f, 0.10f), 0.5f, 1, srgb(0.04f, 0.04f, 0.045f), srgb(0.13f, 0.13f, 0.14f), black, black, true, false},
        {"asian-male-young", false, srgb(0.83f, 0.66f, 0.50f), srgb(0.05f, 0.04f, 0.03f), 0.0f, 2, srgb(0.92f, 0.92f, 0.90f), srgb(0.05f, 0.06f, 0.10f), srgb(0.05f, 0.06f, 0.10f), black, true, false},
        {"caucasian-female-old", true, srgb(0.64f, 0.45f, 0.31f), srgb(0.22f, 0.20f, 0.19f), 0.45f, 1, srgb(0.20f, 0.08f, 0.16f), srgb(0.04f, 0.04f, 0.045f), black, black, true, false},
        {"caucasian-male-young", false, srgb(0.62f, 0.43f, 0.29f), srgb(0.05f, 0.04f, 0.03f), 0.0f, 4, srgb(0.04f, 0.04f, 0.045f), srgb(0.04f, 0.04f, 0.045f), srgb(0.04f, 0.04f, 0.045f), black, true, false},
        {"african-female-young", true, srgb(0.47f, 0.31f, 0.21f), srgb(0.05f, 0.04f, 0.03f), 0.45f, 1, srgb(0.035f, 0.035f, 0.04f), srgb(0.06f, 0.06f, 0.07f), black, black, true, false},
    };
    for (const Uniform& x : u) {
        PedLook l;
        l.female = x.female;
        l.rig = x.rig;
        l.walkSpeed = 1.45f;
        CharacterLook& c = l.look;
        c.body = {{x.target, 1.0f}};
        c.skin = x.skin;
        c.hair = x.hair;
        c.hairLength = x.hairLength;
        c.shirt = x.shirt;
        c.jacket = x.jacket;
        c.wearsJacket = x.jacketOn;
        c.shortSleeves = x.shortSleeves;
        c.shorts = false;
        c.female = x.female;
        c.stubble = !x.female;
        c.denim = false;
        c.pants = x.pants;
        c.shoes = x.shoes;
        c.soles = black;
        out.push_back(l);
    }
}


// How someone walks: their age and build, being hurt, scared or on duty.
motion::Gait pedGait(const Pedestrian& p)
{
    using G = motion::Gait;
    const PedLook& look = pedLooks()[size_t(p.look)];
    const uint64_t r = p.seed >> 7;
    if (p.injury > 0.2f)
        return r % 3 == 0 ? G::HurtBelly : (r & 1) ? G::HurtLeg : G::HurtLegLeft;
    if (p.role != Pedestrian::Role::Civilian)
        return r % 3 == 0 ? G::Brisk : G::Normal;
    if (p.state == Pedestrian::State::Fleeing && p.fear > 0.6f && glm::length(p.velocity) < 2.0f)
        return G::Scared;
    if (p.state == Pedestrian::State::Fleeing && (p.style == G::Talk || p.style == G::Carry || p.style == G::Suitcase))
        return G::Normal;
    if (p.style != G::Normal)
        return p.style; // their own walk (Ambient.cpp)
    if (look.older)
        return G::Old;
    if (look.female && r % 3 == 0)
        return G::Lady;
    if (r % 9 == 0)
        return G::Heavy;
    if (r % 7 == 0)
        return G::Brisk;
    return G::Normal;
}
} // namespace

// Trousers that aren't blue jeans: the jeans cut over-dyed toward their colour.
// Dye over indigo only darkens, so a tan cotton would come out the colour of
// skin; keep it a deep grey-black wash with a trace of the hue instead.
glm::vec3 darkWash(const glm::vec3& pants)
{
    const float lum = glm::dot(pants, glm::vec3(0.3f, 0.59f, 0.11f));
    return glm::mix(glm::vec3(0.18f + 0.35f * lum), pants * 0.9f, 0.3f);
}

// Real garments from the wardrobe pack (CharacterLook::wardrobe), chosen from
// the look's painted-clothes fields, which also set its lifestyle (Population's
// LookStyle): office people in a woven shirt and chinos, sporty ones in shorts
// or a sweatshirt, the rest in a tee, long sleeves or a sweatshirt over jeans or
// chinos, a bomber over the tee when they wear a jacket. The street wardrobe
// (assets/characters/street) has them all; an older wardrobe without one keeps
// to Teo's tee/jeans/bomber/trainers. Winter dress (coats, hats, scarves,
// gloves) has no garments yet: those looks keep the painted clothes, which real
// garments would otherwise hide.
void dressInWardrobe(CharacterLook& c)
{
    c.outfit.clear();
    c.outfitTint.clear();
    if (c.wardrobe.empty() || c.coatLength > 0.0f || c.hat != 0 || c.scarf || c.gloves)
        return;
    const CharacterPack* pack = characterPack(c.wardrobe);
    auto has = [&](const char* name) {
        if (!pack)
            return false;
        for (const Garment& g : pack->garments)
            if (g.name == name)
                return true;
        return false;
    };
    if (c.shorts && !has("shorts"))
        return; // painted shorts: no garment for them in this wardrobe
    // The same person always picks the same things (their colours make the seed).
    const uint32_t h = uint32_t(c.shirt.r * 977.0f) * 31u + uint32_t(c.pants.g * 1543.0f) * 17u + uint32_t(c.shoes.b * 619.0f);
    const glm::vec3 shirtTint = glm::min(c.shirt * 1.12f, glm::vec3(1.0f));
    const bool office = c.wearsJacket && !c.denim; // LookStyle::Office
    const bool sporty = c.shorts || (!c.wearsJacket && c.shortSleeves && !c.denim);
    // Top.
    const char* top = "tee";
    if (office && has("shirt")) {
        top = "shirt";
    } else if (!c.shortSleeves && !c.wearsJacket) {
        if (h % 3 == 0 && has("sweatshirt"))
            top = "sweatshirt";
        else if (has("longsleeve"))
            top = "longsleeve";
    } else if (sporty && h % 4 == 0 && has("sweatshirt")) {
        top = "sweatshirt";
    }
    // Legs: jeans (or the jeans over-dyed), chinos for the office and smart casual, shorts.
    const char* legs = "jeans";
    glm::vec3 legTint = c.denim ? c.denimTint : darkWash(c.pants);
    if (c.shorts) {
        legs = "shorts";
        legTint = c.pants * 1.15f;
    } else if (!c.denim && has("chinos")) {
        legs = "chinos";
        legTint = c.pants * 1.15f;
    }
    c.outfit = {top, legs, "trainers"};
    c.outfitTint = {shirtTint, glm::min(legTint, glm::vec3(1.2f)), c.shoes};
    if (c.wearsJacket && !office) {
        c.outfit[0] = "tee"; // the bomber is cut over a tee
        c.outfit.push_back("bomber");
        c.outfitTint.push_back(glm::min(c.jacket * 3.0f + glm::vec3(0.12f), glm::vec3(1.4f)));
    }
}

const std::vector<PedLook>& pedLooks()
{
    static const std::vector<PedLook> looks = [] {
        struct Body {
            const char* target;
            const char* blend; // a second target mixed in (or nullptr)
            bool female, older;
            glm::vec3 skin;
            int rigLo, rigHi;
        };
        const Body bodies[] = {
            {"caucasian-male-young", nullptr, false, false, srgb(0.80f, 0.60f, 0.47f), 2, 4},
            {"caucasian-male-young", nullptr, false, false, srgb(0.86f, 0.68f, 0.56f), 2, 4},
            {"african-male-young", nullptr, false, false, srgb(0.40f, 0.26f, 0.18f), 2, 4},
            {"african-male-young", "caucasian-male-young", false, false, srgb(0.56f, 0.38f, 0.27f), 2, 4},
            {"asian-male-young", nullptr, false, false, srgb(0.84f, 0.66f, 0.50f), 2, 3},
            {"caucasian-male-old", nullptr, false, true, srgb(0.82f, 0.64f, 0.53f), 2, 3},
            {"caucasian-female-young", nullptr, true, false, srgb(0.84f, 0.65f, 0.53f), 0, 2},
            {"caucasian-female-young", nullptr, true, false, srgb(0.78f, 0.58f, 0.44f), 0, 2},
            {"african-female-young", nullptr, true, false, srgb(0.42f, 0.27f, 0.19f), 0, 2},
            {"african-female-young", "caucasian-female-young", true, false, srgb(0.60f, 0.42f, 0.30f), 0, 2},
            {"asian-female-young", nullptr, true, false, srgb(0.86f, 0.69f, 0.54f), 0, 1},
            {"caucasian-female-old", nullptr, true, true, srgb(0.84f, 0.67f, 0.56f), 0, 1},
        };
        const glm::vec3 hair[] = {srgb(0.06f, 0.05f, 0.04f), srgb(0.14f, 0.09f, 0.06f), srgb(0.30f, 0.20f, 0.12f),
                                  srgb(0.62f, 0.48f, 0.28f), srgb(0.40f, 0.16f, 0.08f)};
        const glm::vec3 tops[] = {
            srgb(0.88f, 0.88f, 0.86f), srgb(0.12f, 0.12f, 0.13f), srgb(0.55f, 0.08f, 0.09f), srgb(0.14f, 0.24f, 0.45f),
            srgb(0.30f, 0.42f, 0.30f), srgb(0.62f, 0.60f, 0.55f), srgb(0.80f, 0.62f, 0.20f), srgb(0.55f, 0.30f, 0.50f),
            srgb(0.20f, 0.45f, 0.60f), srgb(0.90f, 0.55f, 0.55f),
        };
        const glm::vec3 jackets[] = {srgb(0.10f, 0.10f, 0.11f), srgb(0.35f, 0.22f, 0.12f), srgb(0.18f, 0.22f, 0.28f),
                                     srgb(0.42f, 0.40f, 0.34f), srgb(0.45f, 0.10f, 0.10f), srgb(0.22f, 0.30f, 0.22f)};
        const glm::vec3 trousers[] = {srgb(0.15f, 0.15f, 0.16f), srgb(0.45f, 0.40f, 0.30f), srgb(0.30f, 0.30f, 0.32f),
                                      srgb(0.20f, 0.24f, 0.32f), srgb(0.55f, 0.50f, 0.42f)};
        const glm::vec3 shoes[] = {srgb(0.92f, 0.92f, 0.90f), srgb(0.10f, 0.08f, 0.07f), srgb(0.35f, 0.22f, 0.12f),
                                   srgb(0.20f, 0.20f, 0.22f), srgb(0.70f, 0.15f, 0.12f)};
        // Shy Town's people (tools/characters/build_people.py): each its own body and
        // face (ancestry, age, build, a dozen face shapes), height and colouring.
        struct Person {
            std::string id;
            bool female = false, older = false;
            glm::vec3 skin{0.8f}, hair{0.1f};
            int rig = 2, build = 1;
        };
        std::vector<Person> folk;
        {
            std::ifstream f(redline::assetPath("characters/people/people.txt"));
            std::string line;
            while (std::getline(f, line)) {
                if (line.empty() || line[0] == '#')
                    continue;
                std::istringstream ls(line);
                Person q;
                int fe = 0, ol = 0;
                if (ls >> q.id >> fe >> ol >> q.skin.r >> q.skin.g >> q.skin.b >> q.rig >> q.hair.r >> q.hair.g >> q.hair.b >>
                    q.build) {
                    q.female = fe != 0;
                    q.older = ol != 0;
                    q.rig = std::clamp(q.rig, 0, 4);
                    folk.push_back(q);
                }
            }
        }
        std::vector<PedLook> out;
        for (int i = 0; i < kCivilianLooks; ++i) {
            Body b = bodies[size_t(i) % (sizeof(bodies) / sizeof(bodies[0]))];
            const Person* person = size_t(i) < folk.size() ? &folk[size_t(i)] : nullptr;
            if (person) {
                b.female = person->female;
                b.older = person->older;
            }
            Random rng(hashOf(808, i));
            PedLook l;
            l.female = b.female;
            l.older = b.older;
            l.rig = rng.range(b.rigLo, b.rigHi);
            l.walkSpeed = (b.older ? 1.05f : 1.3f) + rng.range(-0.08f, 0.18f) + (b.female ? -0.04f : 0.0f);
            CharacterLook& c = l.look;
            c.body.clear();
            if (b.blend) {
                c.body.push_back({b.target, 0.5f});
                c.body.push_back({b.blend, 0.5f});
            } else {
                c.body.push_back({b.target, 1.0f});
            }
            c.skin = b.skin * rng.range(0.94f, 1.05f);
            c.female = b.female;
            c.stubble = !b.female && rng.chance(0.55f);
            c.hair = b.older ? srgb(0.62f, 0.60f, 0.58f) * rng.range(0.8f, 1.1f) : hair[rng.range(0, 4)];
            c.hairLength = b.female ? (rng.chance(0.3f) ? rng.range(0.25f, 0.5f) : rng.range(0.6f, 1.0f))
                                   : (rng.chance(0.15f) ? 0.4f : 0.0f);
            c.shirt = tops[rng.range(0, 9)];
            c.wearsJacket = rng.chance(b.older ? 0.75f : 0.45f);
            c.jacket = jackets[rng.range(0, 5)];
            c.shortSleeves = !c.wearsJacket && rng.chance(0.6f);
            c.shorts = !c.wearsJacket && !b.older && rng.chance(0.25f);
            c.denim = rng.chance(0.55f);
            c.denimTint = glm::vec3(rng.range(0.55f, 1.15f)) * glm::vec3(1.0f, 1.0f, rng.range(0.95f, 1.1f));
            c.pants = trousers[rng.range(0, 4)];
            c.shoes = shoes[rng.range(0, 4)];
            c.soles = shoes[0] * 0.25f;
            if (person) {
                c.body = {{"characters/people/" + person->id, 1.0f}};
                c.skin = person->skin;
                c.hair = person->hair;
                l.rig = person->rig;
                // Heavier people walk a little slower, built ones a little quicker.
                l.walkSpeed += person->build == 2 ? -0.08f : person->build == 3 ? 0.05f : 0.0f;
                // Real garments: the street wardrobe, refitted to their own body and dyed.
                c.wardrobe = characterPack("street") ? "street" : "teo";
                dressInWardrobe(c);
            }
            out.push_back(l);
        }
        addResponderLooks(out);
        // Those with a sculpt of their own (crowd.txt) come as they were made: face, build, hair and clothes.
        int rig = int(sizeof(kRigHeights) / sizeof(kRigHeights[0]));
        for (const StreetPerson& s : streetPeople()) {
            const int own = rig++; // PedestrianSystem builds one skeleton for each, in this order
            const CharacterPack* pack = characterPack(s.pack);
            if (s.look < 0 || s.look >= int(out.size()) || !pack || pack->bodyFile.empty())
                continue;
            PedLook& l = out[size_t(s.look)];
            l.before = l.look;
            l.beforeRig = l.rig;
            l.female = s.female;
            l.older = s.older;
            l.rig = own;
            l.look = CharacterLook{};
            l.look.pack = s.pack;
            l.look.female = s.female;
            l.look.groom = true;
            l.look.wearsJacket = s.style == 'o'; // (nothing here is drawn: lookStyle() reads it)
            l.look.shorts = s.style == 's';
            l.style = s.style;
            if (s.described) { // what they wear in words (a skip's photo, a witness): from their own model
                l.look.hair = s.hair;
                l.look.hairLength = s.hairLength;
                l.look.shirt = s.topColour;
                l.look.wearsJacket = !s.over.empty();
                l.look.jacket = s.overColour;
                l.look.pants = s.legsColour;
                l.look.denim = s.legs == "jeans";
                l.look.shorts = s.legs == "shorts";
                l.look.shortSleeves = s.top == "crew" || s.top == "polo";
                l.top = s.top, l.over = s.over, l.legs = s.legs;
            }
        }
        return out;
    }();
    return looks;
}

// ---- Winter dress (S6) -----------------------------------------------------------

float windChill(float tempC, float windMs)
{
    const float v = std::max(windMs, 0.0f) * 3.6f; // km/h
    if (tempC > 10.0f || v < 4.8f)
        return tempC;
    const float p = std::pow(v, 0.16f);
    return 13.12f + 0.6215f * tempC - 11.37f * p + 0.3965f * tempC * p;
}

DressTier dressTierFor(float feelsLikeC)
{
    if (feelsLikeC >= 29.0f) return DressTier::Hot;
    if (feelsLikeC >= 18.0f) return DressTier::Warm;
    if (feelsLikeC >= 10.0f) return DressTier::Mild;
    if (feelsLikeC >= 2.0f) return DressTier::Cool;
    if (feelsLikeC >= -7.0f) return DressTier::Cold;
    return DressTier::Bitter;
}

static void dressForWeatherFields(PedLook& l, DressTier tier, uint64_t seed, bool uniform)
{
    CharacterLook& c = l.look;
    Random rng(hashOf(0x5eed, int(seed & 0x7fffffff), int(seed >> 31)));
    // Coats, hats and scarves in what Kaskaw actually wears in winter: black,
    // navy, charcoal, camel and olive parkas, with the odd bright one; knits
    // in every colour.
    const glm::vec3 coats[] = {srgb(0.05f, 0.05f, 0.06f), srgb(0.07f, 0.09f, 0.16f), srgb(0.16f, 0.16f, 0.17f),
                               srgb(0.24f, 0.17f, 0.11f), srgb(0.20f, 0.23f, 0.15f), srgb(0.40f, 0.07f, 0.07f),
                               srgb(0.34f, 0.33f, 0.32f), srgb(0.10f, 0.22f, 0.30f)};
    const glm::vec3 knits[] = {srgb(0.08f, 0.08f, 0.09f), srgb(0.55f, 0.09f, 0.10f), srgb(0.62f, 0.60f, 0.56f),
                               srgb(0.10f, 0.14f, 0.30f), srgb(0.78f, 0.55f, 0.16f), srgb(0.30f, 0.32f, 0.20f),
                               srgb(0.70f, 0.40f, 0.45f), srgb(0.22f, 0.40f, 0.42f)};
    const glm::vec3 gloveCols[] = {srgb(0.04f, 0.04f, 0.04f), srgb(0.20f, 0.12f, 0.07f), srgb(0.30f, 0.30f, 0.32f)};
    const int t = int(tier);
    if (t <= int(DressTier::Mild)) {
        if (t == int(DressTier::Mild))
            c.shorts = false;
        if (t == int(DressTier::Hot) && !uniform) {
            // Summer S10: a muggy Shy Town afternoon. Jackets come off and get
            // carried or left at home, tees and shorts everywhere (a few stay in
            // jeans: office workers, the cautious, the vain), long hair goes up.
            if (c.wearsJacket && rng.chance(0.85f))
                c.wearsJacket = false;
            if (!c.wearsJacket)
                c.shortSleeves = c.shortSleeves || rng.chance(0.8f);
            c.shorts = c.shorts || rng.chance(0.55f);
            c.boots = false;
            if (c.hairLength > 0.6f && rng.chance(0.5f))
                c.hairLength = 0.45f;
        }
        return;
    }
    c.shorts = false;
    c.shortSleeves = false;
    // How many layers by tier: chance of a proper coat, hat, scarf, gloves, boots.
    const float pCoat[] = {0, 0, 0, 0.35f, 0.9f, 1.0f}; // by tier: hot, warm, mild, cool, cold, bitter
    const float pHat[] = {0, 0, 0, 0.12f, 0.55f, 0.88f};
    const float pScarf[] = {0, 0, 0, 0.15f, 0.45f, 0.8f};
    const float pGloves[] = {0, 0, 0, 0.05f, 0.55f, 0.95f};
    const float pBoots[] = {0, 0, 0, 0.1f, 0.55f, 0.85f};
    const float older = l.older ? 0.15f : 0.0f; // older people wrap up more
    if (uniform) {
        // Winter issue: a closed duty coat in the uniform's own colour, gloves,
        // a knit cap when it's bitter. Hi-vis stays on top (jacket colour).
        if (t >= int(DressTier::Cold)) {
            c.coatLength = 0.3f;
            c.coatClosed = true;
            c.coat = c.wearsJacket ? c.jacket : c.shirt;
            c.gloves = true;
            c.gloveColor = gloveCols[0];
            c.boots = true;
            if (t == int(DressTier::Bitter) || rng.chance(0.4f)) {
                c.hat = 1;
                c.hatColor = c.pants * 0.8f;
            }
        } else {
            c.wearsJacket = true;
        }
        return;
    }
    if (rng.chance(pCoat[t] + older)) {
        // Parkas to the hip for most; wool coats to the knee for some (more
        // often women and older people), puffers in between.
        const float r = rng.range(0.0f, 1.0f);
        const float longOdds = 0.25f + (l.female ? 0.15f : 0.0f) + older;
        c.coatLength = r < longOdds ? rng.range(0.85f, 1.0f) : r < longOdds + 0.25f ? rng.range(0.5f, 0.65f) : rng.range(0.28f, 0.38f);
        c.coat = coats[rng.range(0, 7)] * rng.range(0.9f, 1.1f);
        c.coatClosed = rng.chance(t == int(DressTier::Bitter) ? 0.92f : t == int(DressTier::Cold) ? 0.7f : 0.35f);
    } else {
        c.wearsJacket = true; // at least a jacket
    }
    if (rng.chance(pHat[t] + older)) {
        c.hat = c.coatLength > 0.0f && c.coatLength < 0.7f && rng.chance(t == int(DressTier::Bitter) ? 0.35f : 0.15f) ? 2 : 1;
        c.hatColor = knits[rng.range(0, 7)];
    }
    if (rng.chance(pScarf[t] + older)) {
        c.scarf = true;
        c.scarfColor = rng.chance(0.3f) && c.hat == 1 ? c.hatColor : knits[rng.range(0, 7)]; // a matching set, sometimes
    }
    if (rng.chance(pGloves[t] + older)) {
        c.gloves = true;
        c.gloveColor = rng.chance(0.75f) ? gloveCols[rng.range(0, 2)] : (c.hat == 1 ? c.hatColor : knits[rng.range(0, 7)]);
    }
    if (rng.chance(pBoots[t] + older)) {
        c.boots = true;
        const glm::vec3 bootCols[] = {srgb(0.05f, 0.045f, 0.04f), srgb(0.36f, 0.22f, 0.11f), srgb(0.55f, 0.42f, 0.24f)};
        c.shoes = bootCols[rng.range(0, 2)];
        c.soles = c.shoes * 0.35f;
    }
}

void dressForWeather(PedLook& l, DressTier tier, uint64_t seed, bool uniform)
{
    if (!l.look.pack.empty())
        return; // sculpted in their own clothes
    dressForWeatherFields(l, tier, seed, uniform);
    dressInWardrobe(l.look); // the real garments follow what they now wear
}

std::vector<PedLook> dressedLooks(DressTier tier)
{
    std::vector<PedLook> out = pedLooks();
    if (periodClothes(dressYear())) { // the time travel game, in the past
        // A hoodie in 1871 won't do: a sculpted person wears an older body of their own sex, in the period's clothes
        // (on their own skeleton), until the sculpts have period outfits of their own.
        std::vector<CharacterLook> men, women;
        for (const PedLook& l : out)
            if (l.beforeRig >= 0)
                (l.before.female ? women : men).push_back(l.before);
        for (size_t i = 0; i < out.size(); ++i) {
            PedLook& l = out[i];
            const std::vector<CharacterLook>& same = l.female ? women : men;
            if (!l.look.pack.empty() && l.beforeRig >= 0 && !same.empty()) {
                const LookStyle style = lookStyle(l);
                l.look = same[i % same.size()];
                l.style = style == LookStyle::Office ? 'o' : style == LookStyle::Sporty ? 's' : 'c';
                l.top.clear(), l.over.clear(), l.legs.clear();
            }
            dressForPeriod(l, int(i), tier);
        }
        return out;
    }
    for (size_t i = 0; i < out.size(); ++i)
        dressForWeather(out[i], tier, hashOf(4242, int(i)), int(i) >= kCivilianLooks);
    return out;
}

// ---- The system ---------------------------------------------------------------

PedestrianSystem::PedestrianSystem(PhysicsWorld& physics) : m_physics(physics)
{
    for (size_t i = 0; i < sizeof(kRigHeights) / sizeof(kRigHeights[0]); ++i)
        m_rigs.push_back(std::make_unique<HumanoidRig>(kRigHeights[i], kRigMasses[i]));
    for (const StreetPerson& s : streetPeople()) {
        const CharacterBuild b = characterBuild(s.pack);
        m_rigs.push_back(std::make_unique<HumanoidRig>(b.height, b.mass, b.shoulders));
    }
}

PedestrianSystem::~PedestrianSystem() { clear(); }

void PedestrianSystem::clear()
{
    m_people.clear();
    m_scenes.clear();
    m_dropped.clear();
    m_newDisturbances.clear();
    m_calls.clear();
    m_reportedIncidents.clear();
    m_started = false;
}

std::vector<Disturbance> PedestrianSystem::takeNewDisturbances()
{
    std::vector<Disturbance> out;
    out.swap(m_newDisturbances);
    return out;
}

std::vector<PoliceCall> PedestrianSystem::takeCalls()
{
    std::vector<PoliceCall> out;
    out.swap(m_calls);
    return out;
}

PedestrianStats PedestrianSystem::stats() const
{
    using S = Pedestrian::State;
    PedestrianStats s;
    for (const auto& p : m_people) {
        if (p->seatedIn) { // in the traffic, counted apart
            ++s.seated;
            continue;
        }
        ++s.total;
        switch (p->state) {
        case S::Walking: case S::Idle: ++s.walking; break;
        case S::Crossing: ++s.crossing; break;
        case S::WaitingToCross: ++s.waiting; break;
        case S::Fleeing: ++s.fleeing; break;
        case S::Cowering: case S::HandsUp: ++s.cowering; break;
        case S::CallingPolice: ++s.calling; break;
        case S::Down: ++s.down; break;
        default: break;
        }
        if (p->ragdoll && p->ragdoll->active())
            ++s.ragdolls;
    }
    return s;
}

void PedestrianSystem::obstacles(std::vector<TrafficObstacle>& out) const
{
    for (const auto& p : m_people) {
        if (p->hidden || p->riding || p->seatedIn || p->state == Pedestrian::State::Carried)
            continue; // (people sitting in cars move with them: the car is the obstacle)
        TrafficObstacle o;
        o.position = {p->position.x, p->position.z};
        if (p->state == Pedestrian::State::Down || p->state == Pedestrian::State::Ragdoll) {
            const glm::vec3 pelvis = p->bones[Pelvis].position;
            o.position = {pelvis.x, pelvis.z};
            o.halfLength = o.halfWidth = 0.9f; // lying in the road
        }
        o.velocity = p->velocity;
        o.forward = {std::sin(p->yaw), std::cos(p->yaw)};
        o.person = true;
        out.push_back(o);
    }
}

float PedestrianSystem::groundY(const World& w, glm::vec2 p) const
{
    const float pitch = w.pitch(), rw = w.roadWidth();
    const glm::vec2 rel = p - w.origin();
    const int bx = int(std::floor(rel.x / pitch)), bz = int(std::floor(rel.y / pitch));
    const float fx = rel.x - float(bx) * pitch, fz = rel.y - float(bz) * pitch;
    if (fx >= rw && fz >= rw && streets::hasSidewalk(w, bx, bz))
        return w.settings().kerbHeight;
    return streets::roadHeight(w, p);
}

glm::vec2 PedestrianSystem::target(const World& w, const Pedestrian& p) const
{
    return streets::sidewalkCorner(w, p.bx, p.bz, p.corner, p.inset);
}

void PedestrianSystem::chooseNext(const World& w, Pedestrian& p, const glm::vec3* awayFrom)
{
    struct Option {
        int bx, bz, corner;
        bool cross;
        int jx, jz;
        bool roadAlongX;
        float weight;
    };
    Option options[4];
    int n = 0;
    const int c = p.corner;
    // Along this block's sidewalk, either way round.
    options[n++] = {p.bx, p.bz, (c + 1) % 4, false, 0, 0, false, 1.0f};
    options[n++] = {p.bx, p.bz, (c + 3) % 4, false, 0, 0, false, 1.0f};
    // Across the street to the next block (at the crosswalk by this corner).
    const int jx = p.bx + ((c == 1 || c == 2) ? 1 : 0), jz = p.bz + ((c == 2 || c == 3) ? 1 : 0);
    {
        const int dx = (c == 1 || c == 2) ? 1 : -1;
        const int nc = c == 0 ? 1 : c == 1 ? 0 : c == 2 ? 3 : 2;
        const int lineX = p.bx + (dx > 0 ? 1 : 0);
        if (w.roadZ(lineX, p.bz) == RoadKind::Street && streets::hasSidewalk(w, p.bx + dx, p.bz))
            options[n++] = {p.bx + dx, p.bz, nc, true, jx, jz, false, 0.75f};
    }
    {
        const int dz = (c == 2 || c == 3) ? 1 : -1;
        const int nc = c == 0 ? 3 : c == 3 ? 0 : c == 1 ? 2 : 1;
        const int lineZ = p.bz + (dz > 0 ? 1 : 0);
        if (w.roadX(p.bx, lineZ) == RoadKind::Street && streets::hasSidewalk(w, p.bx, p.bz + dz))
            options[n++] = {p.bx, p.bz + dz, nc, true, jx, jz, true, 0.75f};
    }
    // Not straight back the way they came (unless there's nothing else).
    Random rng(hashOf(p.seed, legacyBlock(p.bx), legacyBlock(p.bz), p.corner, uint64_t(m_time * 3.0f)));
    float total = 0.0f;
    for (int i = 0; i < n; ++i) {
        Option& o = options[i];
        if (o.bx == p.fromBx && o.bz == p.fromBz && o.corner == p.fromCorner)
            o.weight *= 0.02f;
        if (!awayFrom && p.hasDest) {
            // Heading somewhere (life/): the leg that brings them closest to it, strongly.
            const glm::vec2 here{p.position.x, p.position.z};
            const glm::vec2 there = streets::sidewalkCorner(w, o.bx, o.bz, o.corner, p.inset);
            const float gain = glm::length(here - p.dest) - glm::length(there - p.dest);
            o.weight *= std::exp(std::clamp(gain, -60.0f, 60.0f) / 12.0f);
            if (o.bx == p.fromBx && o.bz == p.fromBz && o.corner == p.fromCorner)
                o.weight *= 0.02f;
        }
        if (awayFrom) {
            // Running away: whichever leg takes them furthest from the danger.
            const glm::vec2 here{p.position.x, p.position.z};
            const glm::vec2 there = streets::sidewalkCorner(w, o.bx, o.bz, o.corner, p.inset);
            const glm::vec2 t{awayFrom->x, awayFrom->z};
            const float gain = glm::length(there - t) - glm::length(here - t);
            o.weight = gain > 0.0f ? (1.0f + gain) * (o.weight > 0.05f ? 1.0f : 0.1f) : 0.02f;
        }
        total += o.weight;
    }
    float r = rng.range(0.0f, total);
    int pick = 0;
    for (int i = 0; i < n; ++i) {
        if (r < options[i].weight) {
            pick = i;
            break;
        }
        r -= options[i].weight;
        pick = i;
    }
    const Option& o = options[pick];
    p.fromBx = p.bx;
    p.fromBz = p.bz;
    p.fromCorner = p.corner;
    p.bx = o.bx;
    p.bz = o.bz;
    p.corner = o.corner;
    p.crossingNext = o.cross;
    p.crossLx = o.jx;
    p.crossLz = o.jz;
    p.crossRoadAlongX = o.roadAlongX;
}

void PedestrianSystem::spawnAround(const World& w, const glm::vec3& centre, bool initial)
{
    const glm::vec2 c{centre.x, centre.z};
    // How full the sidewalks are here at this hour (the population table, Population.h).
    float people = populationAt(w, c).people;
    if (life)
        people = glm::mix(people, life->crowdAt(c) * 1.15f, lifeBlend);
    // The square was where Springfield shopped until the malls came (the first in 1970): full sidewalks by day.
    if (w.springfield() && w.settings().year != 0 && w.settings().year < 1970 && hour > 8.0f && hour < 21.0f) {
        const glm::vec2 blocks = glm::abs(glm::vec2(float(w.blockX(c.x)), float(w.blockZ(c.y))) - (float(springfield::kSquareLine) - 0.5f));
        if (std::max(blocks.x, blocks.y) < 3.0f)
            people = std::max(people * 1.6f, 0.9f);
    }
    std::vector<uint32_t> activeResidents;
    if (life)
        for (const auto& o : m_people)
            if (o->resident)
                activeResidents.push_back(o->resident);
    const float busy = std::clamp((w.density(c) * 1.25f * people + (w.settlementAt(c) ? 0.1f : 0.0f)) * crowdBoost, 0.04f, 1.0f);
    const int target = std::max(2, int(float(maxPeople) * busy));
    // (People sitting in the traffic don't count: they come with their cars.)
    int seated = 0;
    for (const auto& p : m_people)
        seated += p->seatedIn ? 1 : 0;
    auto onStreet = [&] { return int(m_people.size()) - seated; };
    if (onStreet() >= target)
        return;
    const int reach = std::max(1, int(range / w.pitch())); // (at least the blocks round the one Teo is on)
    const int cbx = w.blockX(c.x), cbz = w.blockZ(c.y);
    const auto& looks = pedLooks();
    for (int attempt = 0; attempt < (initial ? (packed ? 3000 : 600) : packed ? 24 : 6) && onStreet() < target; ++attempt) {
        Random rng(hashOf(++m_rng, 4242));
        const int bx = cbx + rng.range(-reach, reach), bz = cbz + rng.range(-reach, reach);
        if (!streets::hasSidewalk(w, bx, bz))
            continue;
        auto person = std::make_unique<Pedestrian>();
        Pedestrian& p = *person;
        p.seed = rng.next() | (uint64_t(rng.next()) << 32);
        p.inset = rng.range(2.3f, 3.3f);
        p.bx = p.fromBx = bx;
        p.bz = p.fromBz = bz;
        p.fromCorner = rng.range(0, 3);
        p.corner = rng.chance(0.5f) ? (p.fromCorner + 1) % 4 : (p.fromCorner + 3) % 4;
        const glm::vec2 a = streets::sidewalkCorner(w, bx, bz, p.fromCorner, p.inset);
        const glm::vec2 b = streets::sidewalkCorner(w, bx, bz, p.corner, p.inset);
        float along = rng.range(0.05f, 0.95f);
        if (packed && rng.chance(0.45f)) { // thickest near the corners, where the streets cross
            const float k = 0.05f + 0.3f * rng.unit() * rng.unit();
            along = rng.chance(0.5f) ? k : 1.0f - k;
        }
        const glm::vec2 at = glm::mix(a, b, along);
        const float dist = glm::length(at - c);
        if (dist > range - 8.0f || dist < (initial ? 6.0f : 40.0f))
            continue;
        if (packed && !rng.chance(std::clamp(1.35f - dist / range, 0.3f, 1.0f))) // and thicker the nearer Teo
            continue;
        bool clear = true;
        for (const auto& o : m_people)
            if (glm::length(glm::vec2(o->position.x, o->position.z) - at) < 1.2f) {
                clear = false;
                break;
            }
        if (!clear)
            continue;
        // Who's about here at this hour. The living city: a resident whose own day puts them out on
        // this street now (life/Life.h), going where their day takes them; else by the population table.
        life::Walker walker;
        const bool resident = life && life->pickWalker(at, p.seed, activeResidents, walker);
        if (life && !resident)
            continue;
        p.id = m_nextId++;
        p.look = streetOnly(pickLook(populationAt(w, at), p.seed, std::min(kCivilianLooks, int(looks.size()))), p.seed);
        if (resident) {
            p.look = walker.who.look;
            p.look = streetOnly(p.look, p.seed);
            p.resident = walker.who.id;
            p.passerBy = walker.passerBy;
            p.hasDest = walker.hasDest;
            p.dest = walker.dest;
            p.destBx = walker.destBx;
            p.destBz = walker.destBz;
            p.doing = uint8_t(walker.where.doing);
            activeResidents.push_back(p.resident);
            if (p.hasDest) {
                // Facing the way that takes them toward it.
                const float ga = glm::length(a - p.dest), gb = glm::length(b - p.dest);
                if (ga < gb) {
                    std::swap(p.fromCorner, p.corner);
                }
            }
        }
        p.walkSpeed = looks[size_t(p.look)].walkSpeed;
        p.position = {at.x, groundY(w, at), at.y};
        p.yaw = yawToward(streets::sidewalkCorner(w, bx, bz, p.corner, p.inset) - streets::sidewalkCorner(w, bx, bz, p.fromCorner, p.inset));
        p.loco.phase = rng.range(0.0f, 6.28f);
        bool friendAlong = ambient && dressWalker(w, p, rng.next());
        if (resident) {
            using life::Doing;
            const auto doing = Doing(p.doing);
            p.dog = doing == Doing::DogWalk;
            if (p.dog) {
                p.dogBuild = int(walker.who.seed % 4); // the same dog every day
                p.dogPos = p.position + glm::vec3(std::sin(p.yaw), 0.0f, std::cos(p.yaw)) * 1.2f;
                p.dogYaw = p.yaw;
                p.walkSpeed = std::min(p.walkSpeed, 1.25f);
                if (p.carry != motion::Prop::None)
                    p.style = motion::Gait::Normal;
                p.carry = motion::Prop::None;
                friendAlong = false;
            }
            p.jogger = doing == Doing::Jog && era::since(year(), era::kJogging);
            // Commuters to work, school or home mostly walk alone; people heading out to lunch, a
            // drink, dinner, church or the game often go with someone.
            const Doing to = walker.where.next;
            const bool social = to == Doing::Lunch || to == Doing::Drink || to == Doing::Dinner || to == Doing::NightOut ||
                                to == Doing::Church || to == Doing::Ballgame || to == Doing::Beach || to == Doing::Park ||
                                to == Doing::Shopping;
            if (doing == Doing::Travel && !social) {
                friendAlong = friendAlong && rng.chance(0.5f);
            } else if (doing == Doing::Travel && social && !friendAlong && !p.dog && p.carry == motion::Prop::None &&
                       rng.chance(0.3f)) {
                // Off to lunch, a drink or the game with someone.
                friendAlong = true;
                if (p.activity == motion::Activity::PhoneText || p.activity == motion::Activity::PhoneCall)
                    p.activity = motion::Activity::None;
                p.style = motion::Gait::Talk;
                p.walkSpeed = std::clamp(motion::gaitPace(motion::Gait::Talk), 0.95f, 1.25f);
            }
            // Heading home from the bars in the small hours: a fair few are unsteady on their feet.
            const bool smallHours = hour < 5.0f || hour >= 23.5f;
            if (smallHours && !p.jogger && !p.dog && (doing == Doing::NightOut || (doing == Doing::Travel && to == Doing::Home)) &&
                walker.who.age >= 21 && walker.who.age < 55 && rng.chance(0.3f))
            {
                p.style = friendAlong ? motion::Gait::Talk : motion::Gait::Drunk;
                if (const float pace = motion::gaitPace(p.style); pace > 0.2f)
                    p.walkSpeed = std::clamp(pace, 0.75f, 1.3f);
            }
            if (p.jogger) {
                friendAlong = false;
                p.style = motion::Gait::Normal;
                if (p.walkSpeed < 2.0f)
                    p.walkSpeed = rng.range(2.6f, 3.2f);
            } else if (p.walkSpeed > 1.7f) {
                p.walkSpeed = looks[size_t(p.look)].walkSpeed; // dressed as a jogger, but their day says walk
            }
        }
        const bool atEvent = resident && life::Doing(p.doing) == life::Doing::Event;
        if ((rng.chance(0.08f) || (atEvent && rng.chance(0.6f))) && !friendAlong) {
            // (At the market or along the parade route most are stood about, watching, talking.)
            p.state = Pedestrian::State::Idle;
            p.stateTime = rng.range(-12.0f, 0.0f);
            pickPause(p);
        }
        pose(p, 0.0f);
        p.previousBones = p.bones;
        m_people.push_back(std::move(person));
        if (friendAlong) {
            addCompanion(w, *m_people.back());
            Pedestrian& leader = *m_people[m_people.size() - 2];
            Pedestrian& f = *m_people.back();
            if (resident) {
                // Their partner, housemate or a workmate, a resident too.
                const life::ResidentId id = life->companionFor(walker.who, leader.seed);
                if (id != life::kNobody && std::find(activeResidents.begin(), activeResidents.end(), id) == activeResidents.end()) {
                    const life::Resident o = life->census().resident(id);
                    f.resident = id;
                    f.look = o.look;
                    f.doing = leader.doing;
                    activeResidents.push_back(id);
                }
            }
        }
    }
}

void PedestrianSystem::spawnDepartures(const World& w, const glm::vec3& centre)
{
    // Every second or so (half a minute of game time), whoever's just come out of a door
    // close by: home in the morning, out of the office for lunch, the bar at closing time.
    if (!life || m_time < m_nextDepartures)
        return;
    m_nextDepartures = m_time + 1.0f;
    const glm::vec2 c{centre.x, centre.z};
    std::vector<uint32_t> active;
    for (const auto& o : m_people)
        if (o->resident)
            active.push_back(o->resident);
    std::vector<life::Walker> out;
    life->departures(c, range - 20.0f, active, 500, out);
    const auto& looks = pedLooks();
    int made = 0;
    for (const life::Walker& walker : out) {
        if (int(m_people.size()) >= maxPeople + 12 || made >= 4)
            break;
        const glm::vec2 door = walker.where.from;
        const int bx = w.blockX(door.x), bz = w.blockZ(door.y);
        if (!streets::hasSidewalk(w, bx, bz) || glm::length(door - c) < 4.0f)
            continue;
        bool clear = true;
        for (const auto& o : m_people)
            if (glm::length(glm::vec2(o->position.x, o->position.z) - door) < 0.9f) {
                clear = false;
                break;
            }
        if (!clear)
            continue;
        auto person = std::make_unique<Pedestrian>();
        Pedestrian& p = *person;
        p.seed = walker.who.seed ^ (uint64_t(walker.where.since * 1e6f) << 17) ^ 0xD00Bull;
        Random rng(hashOf(p.seed, 0xD007));
        p.inset = rng.range(2.3f, 3.3f);
        p.bx = p.fromBx = bx;
        p.bz = p.fromBz = bz;
        // Onto the sidewalk along the side of the block the door is on, turning the way they're going.
        int side = 0;
        float bestD = 1e30f;
        for (int k = 0; k < 4; ++k) {
            const glm::vec2 a = streets::sidewalkCorner(w, bx, bz, k, p.inset), b = streets::sidewalkCorner(w, bx, bz, (k + 1) % 4, p.inset);
            const glm::vec2 ab = b - a;
            const float t = std::clamp(glm::dot(door - a, ab) / std::max(1e-4f, glm::dot(ab, ab)), 0.0f, 1.0f);
            const float d = glm::length(a + ab * t - door);
            if (d < bestD) {
                bestD = d;
                side = k;
            }
        }
        p.fromCorner = side;
        p.corner = (side + 1) % 4;
        if (walker.hasDest) {
            const glm::vec2 a = streets::sidewalkCorner(w, bx, bz, p.fromCorner, p.inset), b = streets::sidewalkCorner(w, bx, bz, p.corner, p.inset);
            if (glm::length(a - walker.dest) < glm::length(b - walker.dest))
                std::swap(p.fromCorner, p.corner);
        }
        p.id = m_nextId++;
        p.look = streetOnly(walker.who.look, p.seed);
        p.resident = walker.who.id;
        p.passerBy = false;
        p.hasDest = walker.hasDest;
        p.dest = walker.dest;
        p.destBx = walker.destBx;
        p.destBz = walker.destBz;
        p.doing = uint8_t(walker.where.doing);
        p.walkSpeed = looks[size_t(p.look)].walkSpeed;
        p.position = {door.x, groundY(w, door), door.y};
        p.yaw = yawToward(streets::sidewalkCorner(w, bx, bz, p.corner, p.inset) - door);
        p.loco.phase = rng.range(0.0f, 6.28f);
        dressWalker(w, p, rng.next());
        // (Their day says walk: no jogging, no dog unless that's what they came out for.)
        p.jogger = false;
        p.dog = false;
        if (p.walkSpeed > 1.7f)
            p.walkSpeed = looks[size_t(p.look)].walkSpeed;
        if (p.carry == motion::Prop::Box || p.carry == motion::Prop::Suitcase) {
            p.style = motion::Gait::Normal;
            p.carry = motion::Prop::None;
        }
        if (p.style == motion::Gait::Talk)
            p.style = motion::Gait::Normal;
        pose(p, 0.0f);
        p.previousBones = p.bones;
        m_people.push_back(std::move(person));
        ++m_cameOut;
        ++made;
    }
}

void PedestrianSystem::acknowledge(Pedestrian& p, const glm::vec3& player, bool warm, const std::string& line)
{
    using S = Pedestrian::State;
    p.lookPoint = player + glm::vec3(0.0f, 1.6f, 0.0f);
    p.lookWant = warm ? 3.0f : 4.5f;
    p.acknowledged = true;
    if (!line.empty())
        m_barks.push_back({p.id, line, m_time});
    // A wave, stopping for a moment if they were only walking along (not someone in a
    // scene, sitting, or walking with a friend: they wave from where they are).
    if (warm && p.state == S::Walking && !p.scene && !p.follow && p.seatHeight < 0.0f && p.activity == motion::Activity::None &&
        !p.umbrella) {
        p.state = S::Idle;
        p.stateTime = 0.0f;
        p.facePoint = true;
        p.faceTo = {player.x, player.z};
        p.activity = motion::Activity::Wave;
        p.activityTime = 0.0f;
        p.activityBlend = 0.0f;
        p.activityFor = 2.2f;
    }
}

uint32_t PedestrianSystem::spawnStaff(const glm::vec3& feet, float yaw, int look, float seat)
{
    auto pp = std::make_unique<Pedestrian>();
    Pedestrian& p = *pp;
    p.id = m_nextId++;
    p.seed = hashOf(p.id, 0x57AFFull);
    const auto& looks = pedLooks();
    p.look = streetOnly(std::clamp(look, 0, int(looks.size()) - 1), p.seed);
    p.walkSpeed = looks[size_t(p.look)].walkSpeed;
    p.position = feet;
    p.yaw = yaw;
    p.stationed = true;
    p.post = feet;
    p.postYaw = yaw;
    p.state = Pedestrian::State::Idle;
    p.loco.phase = 0.0f;
    if (seat >= 0.0f) {
        p.seatHeight = seat;
        p.sitBlend = 1.0f;
        p.activity = motion::Activity::Sit;
        p.activityBlend = 1.0f;
    }
    pose(p, 0.0f);
    p.previousBones = p.bones;
    m_people.push_back(std::move(pp));
    return p.id;
}

Pedestrian* PedestrianSystem::spawnSeated(int look, uint32_t car, int seatIndex, const glm::vec3& hips,
                                          const glm::quat& rotation, const HumanoidPose& pose)
{
    auto pp = std::make_unique<Pedestrian>();
    Pedestrian& p = *pp;
    p.id = m_nextId++;
    p.seed = hashOf(p.id, 0x5EA7ull);
    const auto& looks = pedLooks();
    p.look = streetOnly(std::clamp(look, 0, int(looks.size()) - 1), p.seed);
    p.walkSpeed = looks[size_t(p.look)].walkSpeed;
    p.state = Pedestrian::State::Seated;
    p.hidden = true;
    p.seatedIn = car;
    p.seat = uint8_t(seatIndex);
    seat(p, hips, rotation, pose);
    p.previousBones = p.bones;
    m_people.push_back(std::move(pp));
    return m_people.back().get();
}

void PedestrianSystem::seat(Pedestrian& p, const glm::vec3& hips, const glm::quat& rotation, const HumanoidPose& pose)
{
    // poseToWorld stands the body on its feet: put the feet where the hips land in the seat.
    const HumanoidRig& rig = rigOf(p);
    const glm::vec3 feet = hips - rotation * rig.restJoint(Pelvis);
    rig.poseToWorld(pose, feet, rotation, p.bones);
    p.position = feet;
    const glm::vec3 f = rotation * glm::vec3(0, 0, 1);
    p.yaw = std::atan2(f.x, f.z);
    p.velocity = glm::vec2(0.0f);
}

void PedestrianSystem::removeStaff(uint32_t id)
{
    for (size_t i = 0; i < m_people.size(); ++i)
        if (m_people[i]->id == id) {
            m_people.erase(m_people.begin() + std::ptrdiff_t(i));
            return;
        }
}

void PedestrianSystem::spawnFleeing(const World& w, const glm::vec3& feet, const glm::vec3& from, int look,
                                    uint32_t incident, const std::string& what)
{
    auto person = std::make_unique<Pedestrian>();
    Pedestrian& p = *person;
    p.id = m_nextId++;
    p.seed = hashOf(m_rng++, 777);
    p.look = streetOnly(std::clamp(look, 0, int(pedLooks().size()) - 1), p.seed);
    p.walkSpeed = pedLooks()[size_t(p.look)].walkSpeed;
    p.position = {feet.x, groundY(w, {feet.x, feet.z}), feet.z};
    p.inset = 2.8f;
    // Their nearest sidewalk corner is where they run to first.
    p.bx = p.fromBx = w.blockX(feet.x);
    p.bz = p.fromBz = w.blockZ(feet.z);
    if (!streets::hasSidewalk(w, p.bx, p.bz)) {
        // Standing in the road: pick the block beside it that has one.
        for (int k = 0; k < 4; ++k) {
            const int bx = p.bx - (k & 1), bz = p.bz - (k >> 1);
            if (streets::hasSidewalk(w, bx, bz)) {
                p.bx = bx;
                p.bz = bz;
                break;
            }
        }
    }
    float best = 1e30f;
    for (int c = 0; c < 4; ++c) {
        const float d = -glm::length(streets::sidewalkCorner(w, p.bx, p.bz, c, p.inset) - glm::vec2(from.x, from.z));
        if (d < best) {
            best = d;
            p.corner = c;
        }
    }
    p.state = Pedestrian::State::Fleeing;
    p.threat = from;
    p.fear = 1.0f;
    p.witnessed = incident;
    p.witnessedWhat = what;
    p.witnessedWhere = from;
    p.witnessedFrom = glm::length(glm::vec2(feet.x - from.x, feet.z - from.z));
    p.witnessedSaw = true;
    p.witnessedKind = Disturbance::Kind::Carjacking;
    p.witnessedCrime = true;
    p.willCall = true;
    const glm::vec2 away = glm::vec2(feet.x - from.x, feet.z - from.z);
    p.yaw = yawToward(glm::length(away) > 0.01f ? away : glm::vec2(0, 1));
    pose(p, 0.0f);
    p.previousBones = p.bones;
    m_people.push_back(std::move(person));
}

void PedestrianSystem::react(Pedestrian& p, const Disturbance& d, float dist)
{
    using S = Pedestrian::State;
    using K = Disturbance::Kind;
    if (!onFoot(p.state) || p.role != Pedestrian::Role::Civilian || p.hidden)
        return;
    // Crews at work (city crews, lineworkers) are used to the street: a scuffle or people running
    // past doesn't stop them; guns, or a crash right beside them, do.
    if (p.state == S::Responding && p.keep &&
        !(d.kind == K::Gunshot || d.kind == K::WeaponShown || ((d.kind == K::Crash || d.kind == K::PersonHit) && dist < 8.0f)))
        return;
    // Brawling: only gunfire (or a gun pointed at them) breaks it up.
    if (p.state == S::Fighting && !(d.kind == K::Gunshot || d.kind == K::WeaponShown))
        return;
    // A gun shown at arm's length is one to grab, not to run from (fight/: brawlers wrestle it away).
    if (p.state == S::Fighting && d.kind == K::WeaponShown && dist < 2.5f)
        return;
    // A shot going off between their own hands (wrestling for a gun, fight/): they don't let go of it.
    if (p.state == S::Fighting && d.kind == K::Gunshot && dist < 1.5f)
        return;
    if (p.state == S::Fighting)
        p.inFight = false;
    Random rng(hashOf(p.seed, d.incident, uint64_t(m_time * 7.0f)));
    // Did they see it? Things behind them only count when close or loud.
    const glm::vec2 to = glm::vec2(d.position.x - p.position.x, d.position.z - p.position.z);
    const glm::vec2 facing{std::sin(p.yaw), std::cos(p.yaw)};
    const bool seen = dist < 6.0f || glm::dot(glm::normalize(to + glm::vec2(1e-4f)), facing) > -0.35f;
    if (d.kind == K::WeaponShown && !seen)
        return;
    if (d.kind == K::Panic && (p.state == S::Fleeing || p.state == S::Cowering || p.state == S::HandsUp))
        return;
    if (d.crime && d.incident != 0 && p.witnessed == 0) {
        p.witnessed = d.incident;
        p.witnessedWhat = d.what;
        p.witnessedWhere = d.position;
        p.witnessedFrom = dist;
        p.witnessedSaw = seen;
        p.witnessedKind = d.kind;
        p.witnessedCrime = true;
        p.willCall = rng.chance(std::clamp((d.kind == K::Gunshot ? 0.7f : 0.55f) * (callBias ? callBias(p) : 1.0f), 0.05f, 0.95f));
    }
    if (p.state == S::Fleeing) {
        // Already running: keep running, from the newest danger. Others' panic doesn't start
        // their clock again (two people running past each other would keep each other going).
        if (d.kind == K::Panic)
            return;
        p.threat = d.position;
        p.calmIn = 6.0f;
        p.sinceScare = 0.0f;
        return;
    }
    if (p.reactIn >= 0.0f)
        return; // already about to react
    p.pending = d;
    p.reactIn = d.kind == K::Panic ? rng.range(0.3f, 1.1f) : rng.range(0.12f, 0.6f);
    if (d.kind == K::Panic && !rng.chance(0.75f))
        p.reactIn = -1.0f; // keeps their head
}

bool PedestrianSystem::makeRagdoll(Pedestrian& p, const glm::vec3& velocity)
{
    if (p.ragdoll && p.ragdoll->active())
        return true;
    // Only so many ragdolls at once: the oldest person lying still is frozen where they lie.
    int active = 0;
    Pedestrian* oldest = nullptr;
    for (auto& o : m_people)
        if (o->ragdoll && o->ragdoll->active()) {
            ++active;
            if (o->state == Pedestrian::State::Down && (!oldest || o->stateTime > oldest->stateTime))
                oldest = o.get();
        }
    if (active >= kMaxRagdolls && oldest) {
        oldest->active.reset();
        oldest->ragdoll.reset();
    }
    p.ragdoll = std::make_unique<HumanoidRagdoll>(m_physics, *m_rigs[size_t(pedLooks()[size_t(p.look)].rig)]);
    p.ragdoll->activate(p.bones, velocity);
    p.crawling = false;
    for (int b = 1; b < BoneCount; ++b)
        if (p.wounds.isSevered(b))
            p.ragdoll->sever(b);
    p.active = std::make_unique<motion::ActiveRagdoll>(*p.ragdoll);
    p.mocapGetUp = false;
    return true;
}

void PedestrianSystem::knockDown(Pedestrian& p, const glm::vec3& velocity, float severity)
{
    endActivity(p, true);
    p.injury = std::max(p.injury, std::clamp(severity, 0.0f, 1.0f));
    if (onFoot(p.state) || p.state == Pedestrian::State::GettingUp)
        p.beforeStagger = p.state;
    p.state = Pedestrian::State::Ragdoll;
    p.stateTime = 0.0f;
    p.stillTime = 0.0f;
    if (p.ragdoll && p.ragdoll->active()) {
        for (int b = 0; b < BoneCount; ++b)
            p.ragdoll->addImpulse(b, velocity * p.ragdoll->rig().boneMass(b));
    } else {
        makeRagdoll(p, velocity);
    }
    if (!p.active)
        p.active = std::make_unique<motion::ActiveRagdoll>(*p.ragdoll);
    p.active->startFalling(p.yaw, uint32_t(p.seed));
    p.active->setStayDown(1.2f + 4.0f * p.injury);
}

bool PedestrianSystem::stagger(Pedestrian& p, const motion::Hit& hit)
{
    using S = Pedestrian::State;
    if (p.hidden || p.state == S::Carried || p.state == S::Down || p.wounds.dead || !p.wounds.canStand())
        return false;
    endActivity(p, true);
    if (!(p.ragdoll && p.ragdoll->active() && p.active)) {
        p.beforeStagger = p.state == S::GettingUp ? S::Fleeing : p.state;
        if (!makeRagdoll(p, glm::vec3(p.velocity.x, 0.0f, p.velocity.y)))
            return false;
        LocomotionState still = p.loco;
        still.speed = 0.0f;
        p.active->start(p.yaw, locomotionPose(still), uint32_t(p.seed));
        // A knife, bat or pistol in hand stays down at their side, not waved at the sky by the flailing arm
        // (FightView draws it along the forearm). REDLINE_OLD_STAGGER_ARMS = the old way.
        static const bool oldCarry = std::getenv("REDLINE_OLD_STAGGER_ARMS") != nullptr;
        if (p.carried != 0 && !oldCarry)
            p.active->holdArms(locomotionPose(still), false);
        p.active->setStayDown(1.0f + 4.0f * p.injury);
        p.state = S::Ragdoll;
        p.stateTime = 0.0f;
        p.stillTime = 0.0f;
    }
    p.active->hit(hit);
    // Where it came from (to look at, or run from, once they've caught themselves).
    if (glm::length(hit.impulse) > 1e-3f)
        p.threat = p.position - glm::normalize(hit.impulse) * 4.0f;
    return true;
}

void PedestrianSystem::hitByCar(Pedestrian& p, const glm::vec3& carVelocity, const glm::vec2& side, float carSpeed)
{
    // The bumper takes the legs out from under them and the body folds onto
    // the bonnet (or is thrown, at speed): legs pushed hardest, then the hips.
    knockDown(p, glm::vec3(carVelocity.x * 0.55f + side.x * 0.5f, 0.6f + carSpeed * 0.08f,
                           carVelocity.z * 0.55f + side.y * 0.5f),
              (carSpeed - 4.0f) / 9.0f);
    if (!p.ragdoll || !p.ragdoll->active())
        return;
    const HumanoidRig& rig = p.ragdoll->rig();
    for (int b : {ShinL, ShinR, FootL, FootR, ThighL, ThighR}) {
        const float m = rig.boneMass(b);
        const float k = (b == ThighL || b == ThighR) ? 0.75f : 0.95f;
        p.ragdoll->addImpulse(b, carVelocity * (m * k) + glm::vec3(0.0f, m * carSpeed * 0.12f, 0.0f));
    }
    p.ragdoll->addImpulse(Pelvis, carVelocity * (rig.boneMass(Pelvis) * 0.5f));
}

Pedestrian* PedestrianSystem::find(uint32_t id)
{
    for (auto& p : m_people)
        if (p->id == id)
            return p.get();
    return nullptr;
}

const HumanoidRig& PedestrianSystem::rigOf(const Pedestrian& p) const
{
    return *m_rigs[size_t(pedLooks()[size_t(p.look)].rig)];
}

bool PedestrianSystem::hurt(Pedestrian& p, int bone, float damage, const glm::vec3& impulse, const glm::vec3& point,
                            bool melee)
{
    // Callers that don't say what hit them: a blow is blunt, anything else a bullet.
    return wound(p, bone, melee ? damage::Cause::Blunt : damage::Cause::Bullet, melee ? damage / 32.0f : damage / 34.0f,
                 impulse, point);
}

namespace {

glm::vec3 toBone(const BoneTransform& t, const glm::vec3& world) { return glm::inverse(t.rotation) * (world - t.position); }

uint32_t hitSeed(const Pedestrian& p, float time)
{
    return uint32_t(hashOf(p.seed + p.wounds.wounds.size() * 7919u, uint64_t(time * 1000.0f)));
}

} // namespace

std::vector<damage::BloodEvent> PedestrianSystem::takeBloodEvents()
{
    std::vector<damage::BloodEvent> out;
    out.swap(m_blood);
    return out;
}

void PedestrianSystem::bloodForHit(const Pedestrian& p, int bone, const damage::HitOutcome& o, const glm::vec3& point,
                                   const glm::vec3& dir, damage::Cause cause)
{
    using BK = damage::BloodEvent::Kind;
    if (!gore::bloodShown() || m_blood.size() > 200)
        return;
    const BoneTransform& bt = p.bones[size_t(bone)];
    auto push = [&](BK kind, const glm::vec3& at, const glm::vec3& d, float amount, int b) {
        damage::BloodEvent e;
        e.kind = kind;
        e.point = at;
        e.direction = glm::length(d) > 1e-4f ? glm::normalize(d) : glm::vec3(0, 1, 0);
        e.amount = std::clamp(amount, 0.0f, 1.0f);
        e.person = p.id;
        e.bone = b;
        m_blood.push_back(e);
    };
    if (o.spray > 0.0f) {
        if (cause == damage::Cause::Blade)
            push(BK::Cut, point, -dir + glm::vec3(0.0f, 0.4f, 0.0f), o.spray + 0.2f, bone);
        else if (cause == damage::Cause::Blunt)
            push(BK::Blunt, point, -dir + glm::vec3(0.0f, 0.5f, 0.0f), o.spray, bone);
        else
            push(BK::Entry, point, -dir, o.spray * 0.6f, bone);
    }
    if (o.exit)
        push(BK::Exit, bt.position + bt.rotation * o.exitLocal, dir, o.spray, bone);
    if (o.severedBone >= 0 && gore::dismemberment())
        push(BK::Sever, p.bones[size_t(o.severedBone)].position, dir + glm::vec3(0.0f, 0.6f, 0.0f), 1.0f, o.severedBone);
    if (o.crushedHead && gore::dismemberment())
        push(BK::Crush, p.bones[Head].position + p.bones[Head].rotation * glm::vec3(0.0f, 0.13f, 0.0f),
             dir + glm::vec3(0.0f, 0.5f, 0.0f), 1.0f, Head);
}

void PedestrianSystem::applySevers(Pedestrian& p, const glm::vec3& impulse, int bone)
{
    if (!p.ragdoll || !p.ragdoll->active() || !p.wounds.severed)
        return;
    for (int b = 1; b < BoneCount; ++b) {
        if (!p.wounds.isSevered(b) || p.ragdoll->severed(b))
            continue;
        p.ragdoll->sever(b);
        // The piece flies off the way the hit was going (and up a little).
        const glm::vec3 kick = impulse * (b == bone || damage::parentBone(b) == bone ? 0.5f : 0.25f) +
                               glm::vec3(0.0f, 2.0f + glm::length(impulse) * 0.08f, 0.0f);
        p.ragdoll->addImpulse(b, kick);
    }
}

bool PedestrianSystem::wound(Pedestrian& p, int bone, damage::Cause cause, float energy, const glm::vec3& impulse,
                             const glm::vec3& point, damage::Organ forceOrgan, int forceReaction)
{
    using S = Pedestrian::State;
    using R = damage::HitOutcome::Reaction;
    bone = std::clamp(bone, 0, BoneCount - 1);
    const BoneTransform& bt = p.bones[size_t(bone)];
    glm::vec3 dir = glm::length(impulse) > 1e-4f ? glm::normalize(impulse) : glm::normalize(bt.position - point + glm::vec3(0, 0, 1e-3f));
    damage::HitInput in;
    in.cause = cause;
    in.energy = energy;
    in.bone = bone;
    in.local = toBone(bt, point);
    in.direction = glm::inverse(bt.rotation) * dir;
    in.allowGore = gore::dismemberment();
    in.seed = hitSeed(p, m_time);
    in.forceOrgan = forceOrgan;
    in.forceReaction = forceReaction;
    const damage::HitOutcome o = damage::applyHit(p.wounds, in);
    bloodForHit(p, bone, o, point, dir, cause);
    p.injury = std::max(p.injury, p.wounds.severity());
    const bool dead = p.wounds.dead;
    const bool melee = cause == damage::Cause::Blade || cause == damage::Cause::Blunt;
    const float mass = 72.0f;
    auto reactionHit = [&](const damage::HitOutcome& out) {
        motion::Hit h;
        h.kind = melee ? motion::Hit::Kind::Blow : motion::Hit::Kind::Bullet;
        h.bone = bone;
        h.point = point;
        h.impulse = impulse;
        h.severity = out.reaction == R::None ? 0.05f : out.reaction == R::Flinch ? 0.12f
                   : out.reaction == R::Stagger ? 0.3f : 0.8f;
        h.fatal = dead;
        return h;
    };
    auto shove = [&](float scale) {
        if (!p.ragdoll || !p.ragdoll->active())
            return;
        const JPH::BodyID body = p.ragdoll->body(bone);
        if (!body.IsInvalid())
            m_physics.bodies().AddImpulse(body, JPH::Vec3(impulse.x, impulse.y, impulse.z) * scale,
                                          JPH::RVec3(point.x, point.y, point.z));
    };
    if (p.state == S::Ragdoll && p.ragdoll && p.ragdoll->active()) {
        // Already reeling or falling: the hit shoves that part of them (and
        // costs balance, if they're still fighting for it).
        if (p.active) {
            motion::Hit h = reactionHit(o);
            h.collapse = !dead && (o.reaction >= R::Collapse || !p.wounds.canStand());
            p.active->hit(h);
        } else {
            shove(1.5f);
        }
        applySevers(p, impulse, bone);
        p.stateTime = std::min(p.stateTime, 0.5f);
        return dead;
    }
    if (p.state == S::Carried || p.hidden)
        return dead;
    if (p.state == S::Down) {
        // Lying there: the body jerks with the hit (a ragdoll again for a moment).
        if (energy >= 0.3f || o.severedBone >= 0 || o.crushedHead) {
            knockDown(p, impulse / mass * 1.5f, p.injury);
            shove(1.0f);
            applySevers(p, impulse, bone);
        }
        return dead;
    }
    // On their feet: the active ragdoll reels from the hit, steps to catch
    // itself, or goes down (legs buckling, dead weight if killed).
    const bool legsGone = !p.wounds.canStand() || p.wounds.isSevered(ThighL) || p.wounds.isSevered(ThighR) ||
                          p.wounds.isSevered(ShinL) || p.wounds.isSevered(ShinR);
    if (!legsGone && !o.crushedHead && o.severedBone < 0) {
        motion::Hit h = reactionHit(o);
        h.collapse = !dead && o.reaction >= R::Collapse;
        if (h.collapse)
            p.injury = std::max(p.injury, 0.6f);
        if (stagger(p, h)) {
            if (p.role == Pedestrian::Role::Civilian && !p.stationed) {
                p.beforeStagger = S::Fleeing; // once they've caught themselves, they run
                p.fear = std::max(p.fear, 0.8f);
            }
            return dead;
        }
    }
    // No ragdoll free (or the legs are gone): the older reactions.
    if (cause == damage::Cause::Blunt && energy < 0.5f && !dead && o.reaction <= R::Stagger && p.injury < 0.35f) {
        Disturbance d;
        d.kind = Disturbance::Kind::Panic;
        d.position = point - impulse * 0.1f;
        d.radius = 5.0f;
        p.reactIn = -1.0f;
        react(p, d, 0.5f);
        if (p.reactIn >= 0.0f) // (not when they were already running: a knock isn't a fresh fright)
            p.reactIn = 0.05f;
        return false;
    }
    if ((o.reaction == R::Flinch || o.reaction == R::Stagger || o.reaction == R::None) && !dead && p.wounds.canStand()) {
        // Knocked back a step or two, still standing; then they run (or keep working, for responders).
        const float k = o.reaction == R::Stagger ? 1.0f : 0.35f;
        p.stagger = 0.55f * k;
        glm::vec2 push = glm::vec2(impulse.x, impulse.z) / mass * (melee ? 4.0f : 7.0f) * k;
        const float len = glm::length(push);
        if (len > 2.4f)
            push *= 2.4f / len;
        p.staggerPush = push;
        const glm::vec2 fwd{std::sin(p.yaw), std::cos(p.yaw)};
        const glm::vec2 left{std::cos(p.yaw), -std::sin(p.yaw)};
        const glm::vec2 d2 = glm::length(glm::vec2(dir.x, dir.z)) > 1e-4f ? glm::normalize(glm::vec2(dir.x, dir.z)) : fwd;
        p.staggerBack = -glm::dot(d2, fwd);
        p.staggerSide = glm::dot(d2, left);
        if (p.role == Pedestrian::Role::Civilian && !p.stationed) {
            Disturbance d;
            d.kind = Disturbance::Kind::Panic;
            d.position = point - dir * 8.0f;
            d.radius = 5.0f;
            p.reactIn = -1.0f;
            react(p, d, 0.5f);
            if (p.reactIn >= 0.0f) // (already running: they keep going, their fright isn't restarted)
                p.reactIn = 0.05f + p.stagger;
        } else if (p.stationed) {
            p.threat = point - dir * 8.0f;
            p.state = S::Cowering;
            p.stateTime = 0.0f;
        }
        return false;
    }
    // Down they go (dead before they land, or legs gone, or the shock of it).
    if (!dead)
        p.injury = std::max(p.injury, 0.6f);
    knockDown(p, impulse / mass * (dead ? 2.5f : 4.0f) + glm::vec3(0.0f, melee ? 0.6f : 0.0f, 0.0f), p.injury);
    shove(1.0f);
    applySevers(p, impulse, bone);
    return dead;
}

void PedestrianSystem::blast(const glm::vec3& centre, float radius, float strength)
{
    for (auto& pp : m_people) {
        Pedestrian& p = *pp;
        if (p.hidden || p.state == Pedestrian::State::Carried)
            continue;
        const glm::vec3 d = p.bones[Pelvis].position - centre;
        const float dist = glm::length(d);
        if (dist > radius)
            continue;
        const float closeness = 1.0f - dist / radius;
        const glm::vec3 towards = glm::inverse(p.bones[Pelvis].rotation) * d;
        const damage::HitOutcome o = damage::applyBlast(p.wounds, closeness, towards, gore::dismemberment(), hitSeed(p, m_time));
        p.injury = std::max(p.injury, std::max(p.wounds.severity(), closeness > 0.25f ? 0.6f : 0.0f));
        if (gore::bloodShown() && o.spray > 0.05f) {
            damage::BloodEvent e;
            e.kind = damage::BloodEvent::Kind::Blast;
            e.point = p.bones[Spine].position;
            e.direction = glm::normalize(d + glm::vec3(0.0f, 0.5f, 0.0f));
            e.amount = o.spray;
            e.person = p.id;
            m_blood.push_back(e);
            if (o.severedBone >= 0 && gore::dismemberment()) {
                e.kind = damage::BloodEvent::Kind::Sever;
                e.point = p.bones[size_t(o.severedBone)].position;
                e.bone = o.severedBone;
                m_blood.push_back(e);
            }
        }
        const glm::vec3 dir = glm::normalize(d + glm::vec3(0.0f, 0.8f, 0.0f));
        const glm::vec3 velocity = dir * strength * closeness;
        motion::Hit h;
        h.kind = motion::Hit::Kind::Blast;
        h.bone = Chest;
        h.impulse = velocity * 75.0f * 0.45f;
        h.severity = closeness;
        h.fatal = p.wounds.dead;
        h.collapse = !p.wounds.dead && closeness > 0.25f;
        if (p.state == Pedestrian::State::Ragdoll && p.ragdoll && p.ragdoll->active()) {
            if (p.active)
                p.active->hit(h);
            else
                p.ragdoll->addImpulse(Spine, velocity * 30.0f);
        } else if (closeness > 0.5f || o.severedBone >= 0 || !stagger(p, h)) {
            knockDown(p, velocity, p.injury); // close in: thrown off their feet
        }
        applySevers(p, velocity * 25.0f, Spine);
    }
}

void PedestrianSystem::makeWay(const glm::vec3& who, float radius)
{
    for (auto& p : m_people) {
        if (!onFoot(p->state) || p->held || p->seatHeight >= 0.0f)
            continue;
        glm::vec2 d{p->position.x - who.x, p->position.z - who.z};
        const float len = glm::length(d);
        if (len < radius && len > 1e-3f) {
            d /= len;
            p->position.x += d.x * (radius - len);
            p->position.z += d.y * (radius - len);
        }
    }
}

void PedestrianSystem::wakeStillBody(Pedestrian& p, const glm::vec3& push)
{
    using S = Pedestrian::State;
    if (!makeRagdoll(p, push * 0.15f))
        return;
    if (p.wounds.dead)
        p.active->kill(); // (limp: no hands thrown out)
    else
        p.active->startFalling(p.yaw, uint32_t(p.seed));
    p.active->setStayDown(2.0f + 4.0f * p.injury);
    p.state = S::Ragdoll;
    p.stateTime = 0.0f;
    p.stillTime = 0.0f;
    ++m_stillBodiesWoken;
}

void PedestrianSystem::bump(const glm::vec3& who, const glm::vec3& velocity, float radius)
{
    const glm::vec2 v{velocity.x, velocity.z};
    const float speed = glm::length(v);
    // Walking into someone lying still: a body again, under his feet (see step: cars do the same).
    static const bool oldStillBodies = std::getenv("REDLINE_OLD_STILL_BODIES") != nullptr;
    // (the 12-29 playtest: "full dynamic falling and collision": his legs shove bodies and bump people over;
    // REDLINE_OLD_BODY_BUMPS = the old light nudge, and walking past people only slides them aside)
    static const bool oldBumps = oldStillBodies || std::getenv("REDLINE_OLD_BODY_BUMPS") != nullptr;
    if (!oldStillBodies && speed > 0.6f)
        for (auto& pp : m_people) {
            Pedestrian& p = *pp;
            if (p.state != Pedestrian::State::Down || p.hidden || (p.ragdoll && p.ragdoll->active()))
                continue;
            bool near = false;
            for (const int b : {int(Pelvis), int(Chest), int(Head), int(ShinL), int(ShinR)})
                near = near || glm::length(glm::vec2(p.bones[size_t(b)].position.x - who.x, p.bones[size_t(b)].position.z - who.z)) < radius + 0.25f;
            if (near && std::abs(p.bones[Pelvis].position.y - who.y) < 1.2f)
                wakeStillBody(p, oldBumps ? velocity : velocity * 0.25f); // (his legs do the shoving below)
        }
    // A body in the physics (falling, staggering, lying hurt): his shins and feet meet its parts and push
    // them along at his pace, as a leg would. Each part he's closing on gets the momentum to keep ahead of
    // him; one he's already moving with gets nothing more, so a body is shoved and rolled, not launched.
    if (!oldBumps && speed > 0.3f)
        for (auto& pp : m_people) {
            Pedestrian& p = *pp;
            if (p.hidden || !p.ragdoll || !p.ragdoll->active() || p.state == Pedestrian::State::Carried)
                continue;
            if (glm::length(glm::vec2(p.bones[Pelvis].position.x - who.x, p.bones[Pelvis].position.z - who.z)) > radius + 1.4f)
                continue;
            const HumanoidRig& rig = p.ragdoll->rig();
            for (int b = 0; b < BoneCount; ++b) {
                if (p.ragdoll->severed(b))
                    continue;
                const glm::vec3 at = p.bones[size_t(b)].position;
                const float up = at.y - who.y;
                if (up < -0.2f || up > 0.95f) // (his legs and hips; above that, his arms and chest would)
                    continue;
                glm::vec2 d{at.x - who.x, at.z - who.z};
                const float len = glm::length(d);
                const float reach = 0.30f + 0.06f * std::max(0.0f, glm::dot(d, v) / std::max(len * speed, 1e-3f));
                if (len > reach)
                    continue;
                d = len > 1e-3f ? d / len : v / speed;
                // Mostly along his way, a little out to the side it's on (a leg pushes past, not through).
                glm::vec2 dir = glm::normalize(v / speed * 0.75f + d * 0.5f);
                const glm::vec3 bv = p.ragdoll->velocity(b);
                const float closing = speed * glm::dot(v / speed, dir) - glm::dot(glm::vec2(bv.x, bv.z), dir);
                if (closing <= 0.05f)
                    continue;
                const float m = rig.boneMass(b);
                const float lift = (b == Pelvis || b == Chest || b == Spine) ? 0.10f : 0.18f; // (lifts a leg or arm over his foot)
                p.ragdoll->addImpulse(b, glm::vec3(dir.x, lift, dir.y) * (m * std::min(closing, 7.0f) * 0.6f));
            }
        }
    for (auto& pp : m_people) {
        Pedestrian& p = *pp;
        if (!onFoot(p.state) || p.hidden || p.stationed || p.held)
            continue;
        glm::vec2 d{p.position.x - who.x, p.position.z - who.z};
        const float len = glm::length(d);
        if (len > radius + 0.15f || len < 1e-3f)
            continue;
        d /= len;
        // Running into them: how hard, along the line between you.
        const float closing = glm::dot(v - p.velocity, d);
        if (closing > 1.6f && m_bumped.size() < 16)
            m_bumped.push_back(p.id); // (some people take that personally: fight/)
        if (!oldBumps && closing > 5.0f && glm::dot(v, d) > 4.0f) {
            // Flat out into them: knocked off their feet, hips and chest first, and down they go.
            knockDown(p, glm::vec3(d.x, 0.05f, d.y) * (closing * 0.42f), 0.0f);
            if (p.ragdoll && p.ragdoll->active()) {
                const HumanoidRig& rig = p.ragdoll->rig();
                for (int b : {int(Chest), int(Spine), int(Head)})
                    p.ragdoll->addImpulse(b, glm::vec3(d.x, 0.15f, d.y) * (rig.boneMass(b) * closing * 0.35f));
            }
            continue;
        }
        // (the light bump is his doing: someone walking into him standing still just steps round, as before)
        const float his = glm::dot(v, d);
        if (closing > 2.4f || (!oldBumps && his > 0.9f && closing > 0.9f)) {
            motion::Hit h;
            h.kind = motion::Hit::Kind::Push;
            h.bone = closing > 4.5f ? Spine : Chest;
            // (walking into them: a shoulder bump, a step or two to catch themselves; jogging: a real stagger
            // that can put them down; the old way only began at a jog)
            const float k = oldBumps ? 0.5f : (closing < 2.4f ? 0.40f : 0.62f);
            h.impulse = glm::vec3(d.x, 0.08f, d.y) * (closing * 75.0f * k);
            if (stagger(p, h))
                continue;
        }
        (void)speed;
    }
    makeWay(who, radius);
}

void PedestrianSystem::recover(Pedestrian& p)
{
    using S = Pedestrian::State;
    // Caught their balance: back to animation, easing out of the ragdoll's pose.
    p.ragdoll->read(p.bones);
    p.blendFrom = p.bones;
    p.recoverBlend = 0.0f;
    p.yaw = p.active->facing();
    p.position = {p.bones[Pelvis].position.x, p.position.y, p.bones[Pelvis].position.z};
    p.velocity = glm::vec2(0.0f);
    p.active.reset();
    p.ragdoll.reset();
    p.stateTime = 0.0f;
    if (p.role != Pedestrian::Role::Civilian) {
        p.state = S::Responding;
    } else if (p.inFight) {
        p.state = S::Fighting; // back into it
    } else if (p.stationed) {
        p.state = S::Idle;
    } else if (p.injury > 0.05f || p.beforeStagger == S::Fleeing) {
        p.state = S::Fleeing; // hurt or already scared: run from it
        p.panicHops = 2;      // (a knock sends them off; it doesn't start others running)
        p.fear = std::max(p.fear, 0.8f);
        p.calmIn = 6.0f;
        p.sinceScare = 0.0f;
    } else {
        p.state = S::Startled; // shoved: turn and stare
    }
}

void PedestrianSystem::startCall(const World& w, Pedestrian& p)
{
    p.toBooth = false;
    if (era::mobileCalls(year()) || p.stationed)
        return; // a phone in their pocket, or one on the counter
    // The nearest booth, if there's one in sight; else a phone in the nearest house or shop.
    const glm::vec2 here{p.position.x, p.position.z};
    const int bx = w.blockX(here.x), bz = w.blockZ(here.y);
    float best = 70.0f;
    const auto taken = [&](glm::vec2 booth) { // (one receiver to a booth)
        return std::any_of(m_people.begin(), m_people.end(), [&](const auto& o) {
            return o.get() != &p && ((o->state == Pedestrian::State::CallingPolice && glm::length(o->boothAt - booth) < 1.0f) ||
                                     (o->onBoothPhone && glm::length(glm::vec2(o->position.x, o->position.z) - booth) < 1.5f));
        });
    };
    for (int k = -1; k <= 1; ++k)
        for (int j = -1; j <= 1; ++j)
            for (const ScenarioPoint& at : blockPoints(w, bx + k, bz + j))
                if (at.kind == PointKind::Payphone && glm::length(at.at - here) < best && !taken(at.at)) {
                    best = glm::length(at.at - here);
                    p.boothAt = at.at;
                    p.toBooth = true;
                }
    if (p.toBooth)
        return;
    p.called = true; // (it goes in from step(), a while from now)
    p.callAt = m_time + 25.0f + float(p.seed % 20u);
    p.state = Pedestrian::State::Walking;
    p.stateTime = 0.0f;
}

void PedestrianSystem::placeCall(Pedestrian& p)
{
    p.called = true;
    p.callAt = 0.0f;
    if (p.witnessed) {
        bool found = false;
        for (PoliceCall& call : m_calls)
            if (call.incident == p.witnessed) {
                ++call.callers;
                call.distance = std::min(call.distance, p.witnessedSaw ? p.witnessedFrom : 60.0f);
                call.saw = call.saw || p.witnessedSaw;
                found = true;
            }
        const bool before = std::find(m_reportedIncidents.begin(), m_reportedIncidents.end(), p.witnessed) !=
                            m_reportedIncidents.end();
        if (!found) {
            PoliceCall call{p.witnessed, m_time, p.witnessedWhere, p.witnessedWhat, 1, p.witnessedCrime, p.witnessedKind,
                            p.witnessedSaw ? p.witnessedFrom : 60.0f, p.witnessedSaw};
            if (before)
                call.callers = 2; // another caller about a reported incident
            m_calls.push_back(call);
            if (!before)
                m_reportedIncidents.push_back(p.witnessed);
        }
    }
}

void PedestrianSystem::step(const World& w, const glm::vec3& centre, const std::vector<TrafficObstacle>& cars,
                            const std::vector<Disturbance>& disturbances, float time, float dt)
{
    using S = Pedestrian::State;
    using K = Disturbance::Kind;
    m_time = time;
    const glm::vec2 c{centre.x, centre.z};
    if (!m_hasViewPoint)
        m_viewPoint = centre;
    ++m_poseTick;

    // Tidy away people far from the player.
    for (size_t i = 0; i < m_people.size();) {
        const Pedestrian& p = *m_people[i];
        const float d = glm::length(glm::vec2(p.position.x, p.position.z) - c);
        if (!p.stationed && !p.keep && d > (p.state == S::Down ? range + 60.0f : range)) {
            m_people.erase(m_people.begin() + std::ptrdiff_t(i));
            continue;
        }
        if (p.wentIn) {
            // In through their door (home, work, the bar): off the street.
            ++m_wentInside;
            const uint32_t gone = p.id;
            for (auto& o : m_people)
                if (o->follow == gone)
                    o->follow = 0;
            m_people.erase(m_people.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }
    // Too many bodies: a long fight leaves everyone it knocks down lying near the player for
    // good (the ambulances never get through at six stars), and each one costs a pose, a draw
    // and the look-around checks every step. Keep the nearest maxBodies; the furthest go first.
    {
        std::vector<std::pair<float, uint32_t>> bodies;
        for (const auto& pp : m_people) {
            const Pedestrian& p = *pp;
            if (p.state == S::Down && !p.stationed && !p.keep && !p.unit && !p.ragdoll && !p.seatedIn)
                bodies.push_back({glm::length(glm::vec2(p.position.x, p.position.z) - c), p.id});
        }
        if (int(bodies.size()) > maxBodies) {
            std::sort(bodies.begin(), bodies.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
            bodies.resize(bodies.size() - size_t(std::max(0, maxBodies)));
            for (const auto& [d, gone] : bodies) {
                for (auto& o : m_people)
                    if (o->follow == gone)
                        o->follow = 0;
                remove(gone);
            }
            m_bodiesCleared += int(bodies.size());
        }
    }
    // Umbrellas: up when it rains (for those who brought one), down when it stops; a few
    // people a second, so they don't all go up on the same frame.
    for (auto& pp : m_people) {
        Pedestrian& p = *pp;
        if (p.role != Pedestrian::Role::Civilian || p.stationed || p.jogger)
            continue;
        if (std::fmod(time + float(p.id % 17) * 0.06f, 1.0f) >= dt)
            continue;
        // About three in five brought one out on a wet day (fewer for snow: hoods and hats).
        const bool owns = (p.seed >> 29) % 100 < (snowing ? 12u : 58u);
        if (!owns)
            p.umbrella = false;
        else if (!p.umbrella && rain > 0.4f && (p.carry == motion::Prop::None || p.carry == motion::Prop::ShoppingBag) && !p.dog)
            p.umbrella = hashOf(p.seed, uint64_t(time), 0x0B4E11Aull) % 3 == 0; // getting it out takes a moment
        else if (p.umbrella && rain < 0.15f)
            p.umbrella = false;
    }
    m_player = centre;
    spawnScenes(w, c, !m_started);
    spawnAround(w, centre, !m_started);
    if (m_started)
        spawnDepartures(w, centre);
    m_started = true;
    if (ambient)
        stepAmbient(w, dt);

    // What everyone noticed this step (plus panic spreading from runners).
    std::vector<Disturbance> all = disturbances;
    for (const auto& p : m_people)
        if (p->state == S::Fleeing && p->stateTime < 8.0f && p->sinceScare < 8.0f && p->panicHops < 2 && std::fmod(p->stateTime, 1.0f) < dt) {
            // (Only so far from the real thing, and only for the first seconds after their own fright:
            // someone who cowered and only now gets up to run doesn't start a fresh wave.)
            Disturbance d;
            d.kind = K::Panic;
            d.position = p->position;
            d.radius = 10.0f;
            d.hops = uint8_t(p->panicHops + 1);
            all.push_back(d);
        }
    for (const Disturbance& d : all)
        for (auto& p : m_people) {
            if ((d.onlyFor != 0 && p->id != d.onlyFor) || p->seatedIn)
                continue;
            const float dist = glm::length(p->position - d.position);
            if (dist < d.radius && !(d.kind == K::Panic && glm::length(p->position - d.position) < 0.1f))
                react(*p, d, dist);
        }

    // Cars hitting people.
    for (auto& pp : m_people) {
        Pedestrian& p = *pp;
        if (!onFoot(p.state) || p.hidden)
            continue;
        const glm::vec2 pos{p.position.x, p.position.z};
        for (const TrafficObstacle& car : cars) {
            if (car.person)
                continue;
            const glm::vec2 rel = pos - car.position;
            if (glm::dot(rel, rel) > 49.0f)
                continue;
            const glm::vec2 right = rightOf(car.forward);
            const float along = glm::dot(rel, car.forward), across = glm::dot(rel, right);
            if (std::abs(along) > car.halfLength + 0.3f || std::abs(across) > car.halfWidth + 0.3f)
                continue;
            // Hit by a moving car (running into a parked one just stops you).
            const float carSpeed = glm::length(car.velocity);
            if (carSpeed > 2.8f && glm::dot(car.velocity - p.velocity, rel) >= 0.0f) {
                const glm::vec2 side = right * (across >= 0.0f ? 1.0f : -1.0f);
                const glm::vec2 push = car.velocity * 1.05f + side * (0.6f + carSpeed * 0.12f);
                // Bumper to the legs, bonnet and windscreen to the body and head.
                const int legBone = across >= 0.0f ? ShinR : ShinL;
                const damage::HitOutcome hurtBy = damage::applyImpact(p.wounds, carSpeed, legBone, glm::vec3(0.0f, -0.2f, 0.06f),
                                                                     damage::Cause::Vehicle, gore::dismemberment(),
                                                                     uint32_t(hashOf(p.seed, uint64_t(time * 100.0f))));
                const float severity = std::max((carSpeed - 4.0f) / 9.0f, p.wounds.severity());
                p.injury = std::max(p.injury, std::clamp(severity, 0.0f, 1.0f));
                hitByCar(p, glm::vec3(car.velocity.x, 0.0f, car.velocity.y), side * (0.6f + carSpeed * 0.12f), carSpeed);
                applySevers(p, glm::vec3(push.x, 2.0f, push.y) * 20.0f, legBone);
                if (gore::bloodShown() && hurtBy.spray > 0.0f) {
                    damage::BloodEvent e;
                    e.kind = hurtBy.severedBone >= 0 ? damage::BloodEvent::Kind::Sever : damage::BloodEvent::Kind::Blunt;
                    e.point = hurtBy.severedBone >= 0 ? p.bones[size_t(hurtBy.severedBone)].position : p.bones[Head].position;
                    e.direction = glm::normalize(glm::vec3(push.x, 1.0f, push.y));
                    e.amount = hurtBy.spray;
                    e.person = p.id;
                    e.bone = hurtBy.severedBone;
                    m_blood.push_back(e);
                }
                if (std::getenv("REDLINE_HIT_LOG"))
                    std::printf("[hit] person %u state %d role %d hit by car %08x at %.1f m/s (player %d siren %d serviceDriving %d parked %d stalled %d) at %.1f,%.1f\n",
                                p.id, int(p.state), int(p.role), car.carId, carSpeed, int(car.player), int(car.siren), int(car.serviceDriving),
                                int(car.parkedService), int(car.stalled), pos.x, pos.y);
                Disturbance d;
                d.kind = K::PersonHit;
                d.position = p.position;
                d.radius = 40.0f;
                d.crime = car.player;
                d.what = car.player ? "a hit-and-run: someone was run down by a car" : "a car knocked someone down";
                m_newDisturbances.push_back(d);
                break;
            }
            // Slow: step out of the way (not paramedics with a stretcher: they edge round).
            if (p.state == S::Responding && p.orders.action == Pedestrian::Action::Carry)
                continue;
            const float out = car.halfWidth + 0.35f - std::abs(across);
            p.position.x += right.x * (across >= 0.0f ? out : -out);
            p.position.z += right.y * (across >= 0.0f ? out : -out);
        }
    }
    // Someone lying still whose ragdoll went to a newer fall (only so many at once: makeRagdoll) is a body again the
    // moment a car or Teo comes onto them: pushed, rolled, run over, not passed through (the 12-29 playtest: everyone's
    // bodies falling and colliding). The oldest still one elsewhere gives up its ragdoll for it.
    static const bool oldStillBodies = std::getenv("REDLINE_OLD_STILL_BODIES") != nullptr;
    for (auto& pp : m_people) {
        Pedestrian& p = *pp;
        if (oldStillBodies || p.state != S::Down || p.hidden || (p.ragdoll && p.ragdoll->active()))
            continue;
        const glm::vec2 pos{p.bones[Pelvis].position.x, p.bones[Pelvis].position.z};
        for (const TrafficObstacle& o : cars) {
            if (o.person)
                continue; // (Teo on foot: bump)
            if (glm::length(o.velocity) < 0.4f)
                continue; // (a car parked over them: nothing pushes)
            const glm::vec2 rel = pos - o.position;
            if (glm::dot(rel, rel) > 36.0f)
                continue;
            const glm::vec2 right = rightOf(o.forward);
            const float along = glm::dot(rel, o.forward), across = glm::dot(rel, right);
            const float reachL = o.halfLength + 0.4f, reachW = o.halfWidth + 0.4f;
            if (std::abs(along) > reachL || std::abs(across) > reachW)
                continue;
            wakeStillBody(p, glm::vec3(o.velocity.x, 0.0f, o.velocity.y));
            break;
        }
    }

    // Each person.
    for (auto& pp : m_people) {
        Pedestrian& p = *pp;
        p.previousBones = p.bones;
        p.hadShown = p.hasShown;
        p.previousShown = p.shown;
        p.hasShown = false; // set again by pose() if their feet are planted this step
        p.stateTime += dt;
        if (p.callAt > 0.0f && time > p.callAt)
            placeCall(p);
        // Someone on a job (a crew worker, a street vendor) back to walking or standing about after
        // a scare: the scare keeps fading. Without this, one knocked over who got up and walked on
        // stayed "just scared" for good and never went back to the job.
        if (p.keep && (p.state == Pedestrian::State::Walking || p.state == Pedestrian::State::Idle ||
                       p.state == Pedestrian::State::WaitingToCross || p.state == Pedestrian::State::Crossing))
            p.sinceScare += dt;
        {
            const motion::GripPair g = motion::gripsFor(p);
            p.hands.set(g.left, g.right);
            p.hands.step(dt);
        }
        if (p.wounds.hurt())
            p.wounds.step(dt);
        if (p.state == S::Carried || p.hidden)
            continue; // placed by whoever carries them (or out of sight in a vehicle)
        stepWounds(w, p, dt);
        stepBurning(w, p, dt);
        Random rng(hashOf(p.seed, uint64_t(time * 4.0f)));
        const glm::vec2 pos{p.position.x, p.position.z};

        // A delayed reaction to something they saw.
        if (p.reactIn >= 0.0f) {
            p.reactIn -= dt;
            if (p.reactIn < 0.0f && onFoot(p.state) && p.role == Pedestrian::Role::Civilian) {
                const Disturbance& d = p.pending;
                const float dist = glm::length(p.position - d.position);
                p.panicHops = d.hops;
                p.threat = d.position;
                p.stateTime = 0.0f;
                p.calmIn = 6.0f;
        p.sinceScare = 0.0f;
                switch (d.kind) {
                case K::WeaponShown:
                    p.fear = 1.0f;
                    p.state = dist < 7.0f && rng.chance(0.55f) ? S::HandsUp
                            : dist < 10.0f && rng.chance(0.3f) ? S::Cowering : S::Fleeing;
                    break;
                case K::Gunshot:
                    p.fear = 1.0f;
                    p.state = dist < 18.0f && rng.chance(0.35f) ? S::Cowering : S::Fleeing;
                    break;
                case K::Crash:
                    p.fear = std::max(p.fear, 0.4f);
                    p.state = dist < 9.0f ? S::Fleeing : S::Startled;
                    break;
                case K::PersonHit:
                    p.fear = std::max(p.fear, 0.6f);
                    p.state = dist < 12.0f ? S::Fleeing : S::Startled;
                    if (p.witnessed == 0) { // an accident: people still call it in
                        p.witnessed = d.incident;
                        p.witnessedWhat = d.what;
                        p.witnessedWhere = d.position;
                        p.witnessedFrom = dist;
                        p.witnessedSaw = true;
                        p.witnessedKind = d.kind;
                        p.witnessedCrime = d.crime;
                        p.willCall = d.incident != 0 && rng.chance(std::clamp(0.5f * (callBias ? callBias(p) : 1.0f), 0.05f, 0.95f));
                    }
                    break;
                case K::Panic:
                case K::Carjacking:
                    p.fear = std::max(p.fear, 0.8f);
                    p.state = S::Fleeing;
                    break;
                }
                if (p.state == S::Fleeing)
                    chooseNext(w, p, &p.threat);
                // Whatever they were doing, they stop (and drop it if it's serious).
                if (p.activity != motion::Activity::None || p.seatHeight >= 0.0f || p.scene || p.follow ||
                    (p.carry != motion::Prop::None && p.state == S::Fleeing))
                    endActivity(p, p.state != S::Startled);
            }
        }

        // Walking along with a friend: they keep to the same route and stop when the friend stops.
        if (p.follow) {
            Pedestrian* l = find(p.follow);
            const auto calm = [](S s) { return s == S::Walking || s == S::Crossing || s == S::WaitingToCross || s == S::Idle; };
            if (!l || l->hidden || !calm(l->state) || !calm(p.state)) {
                if (!l || !calm(l->state))
                    p.follow = 0;
            } else {
                p.bx = l->bx;
                p.bz = l->bz;
                p.corner = l->corner;
                p.fromBx = l->fromBx;
                p.fromBz = l->fromBz;
                p.fromCorner = l->fromCorner;
                p.crossingNext = l->crossingNext;
                p.crossLx = l->crossLx;
                p.crossLz = l->crossLz;
                p.crossRoadAlongX = l->crossRoadAlongX;
                if (p.state != l->state) {
                    p.state = l->state;
                    p.stateTime = l->stateTime;
                    p.activityFor = l->activityFor + 0.5f;
                }
            }
        }

        // Staff stay at their post: no strolling off, and no running out into
        // the street (they duck down behind the counter instead).
        if (p.stationed) {
            if (p.state == S::Walking || p.state == S::Crossing || p.state == S::WaitingToCross)
                p.state = S::Idle;
            else if (p.state == S::Fleeing)
                p.state = S::Cowering;
        }

        glm::vec2 want{0.0f};      // where they want to go (velocity)
        float faceYaw = p.yaw;
        bool faceSet = false;
        switch (p.state) {
        case S::Walking:
        case S::Crossing:
        case S::Fleeing: {
            const bool fleeing = p.state == S::Fleeing;
            const glm::vec2 t = target(w, p);
            glm::vec2 d = t - pos;
            const float len = glm::length(d);
            // Caught in the rain with nothing over their head: a quicker step, shoulders up.
            // Snow and slush: a shorter, careful one.
            const float weather = fleeing || p.jogger ? 1.0f
                                  : snowing         ? 0.9f
                                  : rain > 0.5f && !p.umbrella ? 1.0f + std::min(rain, 6.0f) * 0.045f
                                                               : 1.0f;
            const float speed = (fleeing ? p.walkSpeed * 3.6f + float(p.id % 7) * 0.12f
                               : p.state == S::Crossing ? p.walkSpeed * 1.12f : p.walkSpeed) *
                                damage::mobility(p.wounds) * weather;
            if (!fleeing && p.follow && followLeader(p, want, faceYaw, faceSet))
                break; // beside their friend (who picks the way)
            if (p.toPoint && p.state == S::Walking) {
                // Over to a scenario point (ScenarioPoints.h), then stop and use it.
                const glm::vec2 to = p.pointAt - pos;
                const float dist = glm::length(to);
                if (dist < 0.3f) {
                    p.toPoint = false;
                    p.state = S::Idle;
                    p.stateTime = 0.0f;
                    p.facePoint = true;
                    p.faceTo = pos + glm::vec2(std::sin(p.pointYaw), std::cos(p.pointYaw)) * 4.0f;
                    if (p.pointSeat >= 0.0f) {
                        // Backing onto the seat: on the spot, facing out.
                        p.position.x = p.pointAt.x;
                        p.position.z = p.pointAt.y;
                        p.yaw = p.pointYaw;
                        p.seatHeight = p.pointSeat;
                        p.sitBlend = 0.0f;
                    }
                    p.activity = p.pointAct;
                    p.activityTime = 0.0f;
                    p.activityBlend = 0.0f;
                    p.activityFor = p.pointStay;
                    break;
                }
                want = to / dist * std::min(speed, 0.45f + dist * 1.1f);
                break;
            }
            if (!fleeing && p.state == S::Walking && p.hasDest && !p.follow) {
                // Nearly at their door: step over to it and go in.
                const glm::vec2 to = p.dest - pos;
                const float dist = glm::length(to);
                if (p.goingIn || (dist < 3.6f && w.blockX(p.dest.x) == p.bx && w.blockZ(p.dest.y) == p.bz)) {
                    p.goingIn = true;
                    if (dist < 0.35f) {
                        p.wentIn = true;
                        want = glm::vec2(0.0f);
                        break;
                    }
                    want = to / std::max(dist, 1e-3f) * std::min(speed, 0.5f + dist);
                    break;
                }
            }
            if (len < (fleeing ? 1.2f : 0.45f)) {
                if (p.state == S::Crossing)
                    p.state = S::Walking;
                chooseNext(w, p, fleeing ? &p.threat : nullptr);
                if (!fleeing) {
                    if (p.crossingNext) {
                        p.state = S::WaitingToCross;
                        p.stateTime = 0.0f;
                    } else if (rng.chance(ambient ? 0.09f : 0.06f)) {
                        p.state = S::Idle;
                        p.stateTime = 0.0f;
                        pickPause(p);
                    }
                }
                break;
            }
            want = d / len * speed;
            if (fleeing) {
                const float far = glm::length(p.position - p.threat);
                // Far enough away, or nothing new for a while (~15 s after the last shot): it's over.
                p.sinceScare += dt;
                const bool quiet = p.sinceScare > 14.0f + float(p.seed % 5);
                if (quiet)
                    p.calmIn = 0.0f;
                if ((far > 55.0f && p.stateTime > 6.0f) || quiet) {
                    p.calmIn -= dt;
                    if (p.calmIn <= 0.0f) {
                        p.fear = 0.35f;
                        p.stateTime = 0.0f;
                        p.state = (p.willCall && !p.called) ? S::CallingPolice : S::Walking;
                        if (p.state == S::Walking && p.crossingNext)
                            p.state = S::Crossing;
                    }
                }
            }
            break;
        }
        case S::WaitingToCross: {
            const glm::vec2 t = target(w, p);
            faceYaw = yawToward(t - pos);
            faceSet = true;
            bool go = streets::walkSignal(w, p.crossLx, p.crossLz, p.crossRoadAlongX, time);
            if (go && !streets::signalsWorking(w, p.crossLx, p.crossLz) && !periodStreetLife(w)) {
                // No lights: wait for a gap in the traffic.
                const glm::vec2 mid = (pos + t) * 0.5f;
                for (const TrafficObstacle& car : cars)
                    if (!car.person && glm::length(car.velocity) > 1.0f && glm::length(car.position - mid) < 26.0f &&
                        glm::dot(mid - car.position, car.velocity) > 0.0f)
                        go = false;
            }
            if (go) {
                // Lights and siren coming (or waiting at the crossing): hold back and let it through.
                const glm::vec2 mid = (pos + t) * 0.5f;
                for (const TrafficObstacle& car : cars)
                    if (car.siren && glm::length(car.position - mid) < 32.0f &&
                        (glm::length(car.velocity) < 1.0f || glm::dot(mid - car.position, car.velocity) > 0.0f))
                        go = false;
            }
            if (go && p.stateTime > 0.4f + float(p.id % 5) * 0.15f) {
                p.state = S::Crossing;
                p.stateTime = 0.0f;
            }
            break;
        }
        case S::Idle:
            if (p.stationed) {
                const glm::vec2 home{p.post.x, p.post.z};
                const glm::vec2 back = home - pos;
                if (glm::length(back) > 0.08f)
                    want = back * std::min(2.0f, 1.0f / std::max(dt, 1e-3f) * 0.1f);
                faceYaw = p.postYaw;
                faceSet = true;
                break;
            }
            if (p.facePoint) {
                faceYaw = yawToward(p.faceTo - pos);
                faceSet = true;
            } else if (p.seatHeight >= 0.0f || p.activity != motion::Activity::None) {
                faceSet = true; // stays facing the way they are
            }
            if (p.rising > 0.0f) {
                // Getting up off a seat, then off they go (from where their feet ended up).
                p.rising -= dt;
                if (p.rising <= 0.0f) {
                    HumanoidPose up;
                    if (motion::standUpPose(1.0f, up)) {
                        const glm::vec2 f{std::sin(p.yaw), std::cos(p.yaw)}, r{f.y, -f.x};
                        const glm::vec2 move = f * up.pelvisOffset.z - r * up.pelvisOffset.x;
                        p.position.x += move.x;
                        p.position.z += move.y;
                    }
                    p.blendFrom = p.bones;
                    p.recoverBlend = 0.0f;
                    p.seatHeight = -1.0f;
                    p.footrest = -1.0f;
                    p.activity = motion::Activity::None;
                    p.state = S::Walking;
                    p.stateTime = 0.0f;
                }
                break;
            }
            if (p.stateTime > (p.activityFor > 0.0f ? p.activityFor : 4.0f + float(p.seed % 9))) {
                if (p.seatHeight > 0.05f && p.sitBlend > 0.5f) {
                    p.rising = motion::standUpSeconds();
                    break;
                }
                // Moving on: some keep their phone or coffee in hand.
                const bool keep = p.activity != motion::Activity::None && motion::activityInfo(p.activity).walkable &&
                                  (p.seed >> 5) % 3u != 0u;
                if (p.seatHeight >= 0.0f) {
                    p.blendFrom = p.bones; // up off the grass
                    p.recoverBlend = 0.0f;
                }
                p.seatHeight = -1.0f;
                p.footrest = -1.0f;
                p.facePoint = false;
                p.scene = 0;
                if (keep) {
                    p.activityFor = 0.0f;
                } else {
                    p.activity = motion::Activity::None;
                    p.activityFor = 0.0f;
                }
                if (p.style == motion::Gait::Talk && !p.follow)
                    p.style = motion::Gait::Normal;
                p.state = S::Walking;
                p.stateTime = 0.0f;
            }
            break;
        case S::Startled:
            faceYaw = yawToward(glm::vec2(p.threat.x, p.threat.z) - pos);
            faceSet = true;
            if (p.stateTime > 2.5f) {
                p.stateTime = 0.0f;
                p.state = (p.willCall && !p.called) ? S::CallingPolice : S::Walking;
            }
            break;
        case S::Cowering:
        case S::HandsUp:
            faceYaw = yawToward(glm::vec2(p.threat.x, p.threat.z) - pos);
            faceSet = true;
            if (p.stationed && p.stateTime > 9.0f + float(p.seed % 4)) {
                p.stateTime = 0.0f;
                p.fear = 0.4f;
                p.state = (p.willCall && !p.called) ? S::CallingPolice : S::Idle;
            } else if (!p.stationed && (p.sinceScare += dt, p.stateTime > 5.0f + float(p.seed % 4))) {
                p.state = S::Fleeing;
                p.stateTime = 0.0f;
                chooseNext(w, p, &p.threat);
            }
            break;
        case S::CallingPolice:
            if (p.stateTime <= dt * 1.5f)
                startCall(w, p);
            if (p.state != S::CallingPolice)
                break; // off to find a phone indoors
            if (p.toBooth) {
                const glm::vec2 to = p.boothAt - pos;
                const float dist = glm::length(to);
                if (dist > 0.7f && p.stateTime < 40.0f) {
                    want = to / dist * p.walkSpeed * 2.3f;
                    break;
                }
                p.toBooth = false; // receiver up
                p.stateTime = dt * 2.0f;
            }
            faceYaw = yawToward(glm::vec2(p.witnessedWhere.x, p.witnessedWhere.z) - pos);
            faceSet = true;
            if (p.stateTime > 6.0f + float(p.seed % 5)) {
                placeCall(p);
                p.state = S::Walking;
                p.stateTime = 0.0f;
            }
            break;
        case S::Seated: // (never here: seated people are hidden, placed by vehicles/Occupants)
            break;
        case S::Fighting:
        case S::Watching:
        case S::Responding: {
            // Police, paramedics, firefighters: go where they're told, face what they're told.
            // (Fighters and people watching a fight too: fight/FightSystem.h gives the orders.)
            const Pedestrian::Orders& o = p.orders;
            if (o.hasGoal) {
                const glm::vec2 d = o.goal - pos;
                const float len = glm::length(d);
                if (len > o.arriveWithin) {
                    // Slow down over the last metre or two.
                    const float v = std::min(o.speed * damage::mobility(p.wounds), 0.6f + (len - o.arriveWithin) * 1.6f);
                    want = d / len * v;
                    // A car in the way: walk round it (along its side to the nearer end, then across).
                    for (const TrafficObstacle& car : cars) {
                        if (car.person || glm::length(car.velocity) > 1.0f)
                            continue;
                        const glm::vec2 rel = pos - car.position;
                        if (glm::dot(rel, rel) > 100.0f)
                            continue;
                        const glm::vec2 right = rightOf(car.forward);
                        const float along = glm::dot(rel, car.forward), across = glm::dot(rel, right);
                        const glm::vec2 grel = o.goal - car.position;
                        const float gAlong = glm::dot(grel, car.forward), gAcross = glm::dot(grel, right);
                        const float hw = car.halfWidth + 0.45f, hl = car.halfLength + 0.45f;
                        const bool besideIt = std::abs(along) < hl && std::abs(across) < hw + 1.2f;
                        const bool endOfIt = std::abs(across) < hw && std::abs(along) < hl + 1.2f;
                        // Past one end (clear of its corner), still within a step or two of it.
                        auto endOfItOrCorner = [](float al, float ac, float l, float wd) {
                            return std::abs(al) >= l - 0.1f && std::abs(al) < l + 1.2f && std::abs(ac) < wd + 1.2f;
                        };
                        // Another stopped car hard up against this one's end or side (parked
                        // nose to door): no way through there, so go round the other way
                        // (pressing on into the gap left them pinned between the two).
                        // (A gap narrower than a person's width plus a hand counts as shut: parked nose to tail
                        // with under a metre between them, a paramedic pressed into the gap and stood there.)
                        auto shut = [&](glm::vec2 at) {
                            for (const TrafficObstacle& other : cars) {
                                if (&other == &car || other.person || glm::length(other.velocity) > 1.0f)
                                    continue;
                                const glm::vec2 r = at - other.position;
                                if (std::abs(glm::dot(r, other.forward)) < other.halfLength + 0.8f &&
                                    std::abs(glm::dot(r, rightOf(other.forward))) < other.halfWidth + 0.8f)
                                    return true;
                            }
                            return false;
                        };
                        // (Only when the goal is clear of the car's side: a goal up against it, such as the
                        // back doors of a parked ambulance or someone lying by a bumper, is walked
                        // straight to; crossing toward it there turned them to and fro on the spot.)
                        if (endOfItOrCorner(along, across, hl, hw) && std::abs(gAcross) >= hw &&
                            !(std::abs(along) >= hl - 0.3f && along * gAlong < 0.0f && std::abs(gAcross) < hw) &&
                            gAlong * (along >= 0.0f ? 1.0f : -1.0f) < hl && !(across * gAcross > 0.0f && std::abs(across) >= hw - 0.3f) &&
                            !shut(car.position + car.forward * ((along >= 0.0f ? 1.0f : -1.0f) * (hl - 0.45f)))) {
                            // Round the end, the goal on the far side: cross the end to that side
                            // (heading straight at the goal from the corner only turned them back
                            // along the side they came from, to and fro at the corner).
                            want = right * ((gAcross >= 0.0f ? 1.0f : -1.0f) * v);
                            break;
                        }
                        if (besideIt && std::abs(across) >= hw - 0.3f && across * gAcross < 0.0f) {
                            // On one side, the goal's on the other: go round the end nearer the goal.
                            float end = (std::abs(gAlong) > 0.5f ? (gAlong > 0.0f ? 1.0f : -1.0f) : (along >= 0.0f ? 1.0f : -1.0f));
                            const float sideSign = across >= 0.0f ? 1.0f : -1.0f;
                            auto roundEnd = [&](float e) {
                                // (The goal itself just off that end, in the gap to the next car: that's where
                                // they're going, however tight. A tow driver going to hook a car's nose with
                                // another car parked a metre off it turned back and stood a car's length away.)
                                if (gAlong * e > car.halfLength - 0.2f && std::abs(gAcross) < hw)
                                    return false;
                                return shut(car.position + car.forward * (e * hl) + right * (sideSign * hw)) ||
                                       shut(car.position + car.forward * (e * hl));
                            };
                            if (roundEnd(end) && !roundEnd(-end))
                                end = -end;
                            want = car.forward * (end * v);
                            break;
                        }
                        if (endOfIt && std::abs(along) >= hl - 0.3f && along * gAlong < 0.0f && std::abs(gAcross) < hw) {
                            // At one end, the goal's past the other: step out to the side first.
                            float sideOut = gAcross >= 0.0f || across >= 0.0f ? 1.0f : -1.0f;
                            const float endSign = along >= 0.0f ? 1.0f : -1.0f;
                            auto byside = [&](float sd) {
                                return shut(car.position + car.forward * (endSign * hl) + right * (sd * hw)) ||
                                       shut(car.position + right * (sd * hw));
                            };
                            if (byside(sideOut) && !byside(-sideOut))
                                sideOut = -sideOut;
                            want = right * (sideOut * v);
                            break;
                        }
                    }
                }
            }
            if (o.hasFace && glm::length(want) < 0.8f) {
                const glm::vec2 f{o.face.x - pos.x, o.face.z - pos.y};
                if (glm::length(f) > 0.05f) {
                    faceYaw = yawToward(f);
                    faceSet = true;
                }
            }
            break;
        }
        case S::Investigating: {
            // Stealth (stealth/Stealth.cpp) sets where to look and whether to walk over.
            const Pedestrian::Orders& o = p.orders;
            if (o.hasGoal) {
                const glm::vec2 d = o.goal - pos;
                const float len = glm::length(d);
                if (len > o.arriveWithin)
                    want = d / len * std::min(o.speed, 0.5f + (len - o.arriveWithin) * 1.4f);
            }
            if (o.hasFace && glm::length(want) < 0.6f) {
                const glm::vec2 f{o.face.x - pos.x, o.face.z - pos.y};
                if (glm::length(f) > 0.05f) {
                    faceYaw = yawToward(f);
                    faceSet = true;
                }
            }
            break;
        }
        case S::Carried:
            break;
        case S::Ragdoll:
            if (p.ragdoll && p.ragdoll->active()) {
                if (p.active) {
                    if ((p.wounds.dead || !p.wounds.conscious()) && !p.active->dead())
                        p.active->kill(); // bled out or out cold: the legs go, then dead weight
                    else if (!p.wounds.canStand() && p.active->mode() == motion::ActiveRagdoll::Mode::Balancing)
                        p.active->collapse(); // still reeling when the wound catches up with them
                    p.active->step(m_physics, dt); // staggering, bracing, lying hurt
                } else if (p.wounds.dead || !p.wounds.conscious())
                    p.ragdoll->goLimp(); // dead weight
                else if (p.stateTime < 0.5f)
                    p.ragdoll->driveToward(bracePose(p.stateTime), 0.35f);
                else
                    p.ragdoll->goLimp();
            }
            break;
        case S::Down:
            break; // (crawling: stepWounds)
        case S::GettingUp: {
            if (p.mocapGetUp) {
                LocomotionState still = p.loco;
                still.speed = 0.0f;
                const HumanoidRig& rig = *m_rigs[size_t(pedLooks()[size_t(p.look)].rig)];
                const bool up = motion::stepGetUp(p.getUp, rig, locomotionPose(still), dt, p.bones);
                p.position = p.getUp.feet;
                p.yaw = p.getUp.yaw;
                if (up) {
                    p.mocapGetUp = false;
                    p.stateTime = 0.0f;
                    if (p.role != Pedestrian::Role::Civilian) {
                        p.state = S::Responding;
                    } else if (p.inFight) {
                        p.state = S::Fighting; // back on their feet and back into it
                    } else {
                        p.state = S::Fleeing;
                        p.panicHops = 2; // back on their feet and off: no fresh wave of panic for others
                        p.threat = p.position - glm::vec3(std::sin(p.yaw), 0.0f, std::cos(p.yaw)) * 5.0f;
                        chooseNext(w, p, &p.threat);
                    }
                }
                continue;
            }
            const float t = std::clamp(p.stateTime / 1.4f, 0.0f, 1.0f);
            const HumanoidPose stand = locomotionPose(p.loco);
            const HumanoidPose blended = blendPoses(p.getUpFrom, stand, t * t * (3.0f - 2.0f * t));
            const HumanoidRig& rig = *m_rigs[size_t(pedLooks()[size_t(p.look)].rig)];
            const glm::vec3 feet{p.getUpPelvisFrom.x,
                                 p.stationed ? p.post.y : groundY(w, {p.getUpPelvisFrom.x, p.getUpPelvisFrom.z}),
                                 p.getUpPelvisFrom.z};
            p.position = feet;
            HumanoidPose lifted = blended;
            lifted.pelvisOffset.y += (1.0f - t) * (p.getUpPelvisFrom.y - feet.y - rig.restJoint(Pelvis).y);
            rig.poseToWorld(lifted, feet, glm::angleAxis(p.yaw, glm::vec3(0, 1, 0)), p.bones);
            if (t >= 1.0f && p.role != Pedestrian::Role::Civilian) {
                p.stateTime = 0.0f;
                p.state = S::Responding; // back to work
            } else if (t >= 1.0f && p.inFight) {
                p.stateTime = 0.0f;
                p.state = S::Fighting;
            } else if (t >= 1.0f) {
                p.stateTime = 0.0f;
                p.state = S::Fleeing;
                p.panicHops = 2; // (as above)
                p.threat = p.position - glm::vec3(std::sin(p.yaw), 0.0f, std::cos(p.yaw)) * 5.0f;
                chooseNext(w, p, &p.threat);
            }
            continue;
        }
        }
        if (!onFoot(p.state))
            continue;

        // Standing or milling about in front of an emergency vehicle that wants to get by
        // (a crowd in the road, a panic): they step aside out of its way.
        if (p.role == Pedestrian::Role::Civilian && !p.stationed &&
            (p.state == S::Walking || p.state == S::Crossing || p.state == S::WaitingToCross || p.state == S::Idle ||
             p.state == S::Fleeing || p.state == S::Startled || p.state == S::Fighting || p.state == S::Watching) &&
            p.seatHeight < 0.0f) {
            for (const TrafficObstacle& car : cars) {
                if (car.person || !car.serviceDriving)
                    continue;
                // Partway over the road, a city truck with no siren waits like any car: they get
                // across (stepping back for it, then out again, held it up for minutes).
                if (p.state == S::Crossing && !car.siren)
                    continue;
                const glm::vec2 rel = pos - car.position;
                if (glm::dot(rel, rel) > 100.0f)
                    continue;
                const glm::vec2 fwd = glm::length(car.forward) > 1e-3f ? glm::normalize(car.forward) : glm::vec2(0.0f, 1.0f);
                const glm::vec2 right(fwd.y, -fwd.x);
                const float along = glm::dot(rel, fwd), across = glm::dot(rel, right);
                // Clear of its path but heading back into it: let it by first.
                if (p.state == S::Crossing && along > -car.halfLength && along < car.halfLength + 10.0f &&
                    std::abs(across) >= car.halfWidth + 1.8f && std::abs(across) < car.halfWidth + 3.2f &&
                    glm::dot(want, right) * across < 0.0f) {
                    want = glm::vec2(0.0f);
                    break;
                }
                // (Drivers stop for anyone within about 2 m of their path and 8 m ahead.)
                if (along > car.halfLength - 0.6f && along < car.halfLength + 10.0f && std::abs(across) < car.halfWidth + 1.8f) {
                    want = right * ((across >= 0.0f ? 1.0f : -1.0f) * 2.4f);
                    if (p.state == S::Idle || p.state == S::WaitingToCross) {
                        endActivity(p, false);
                        p.state = S::Walking;
                        p.stateTime = 0.0f;
                    }
                    break;
                }
            }
        }
        // Lamp posts, bins, trees, hydrants, crates, walls: they look a couple of
        // steps ahead (a few times a second) and step round what's in the way
        // instead of walking into it (playtest 2: people walking into the scenery).
        p.avoidFor = std::max(0.0f, p.avoidFor - dt);
        if ((p.state == S::Walking || p.state == S::Crossing || p.state == S::Fleeing || p.state == S::Responding ||
             p.state == S::Investigating) && avoidScenery && glm::length(want) > 0.3f && p.seatHeight < 0.0f) {
            const float wantLen = glm::length(want);
            const glm::vec2 dir = want / wantLen;
            if ((m_poseTick + p.id) % 6u == 0u && p.avoidFor <= 0.0f) {
                const float look = std::clamp(0.9f + wantLen * 0.6f, 1.2f, 3.0f);
                auto clear = [&](const glm::vec2& d) {
                    const glm::vec3 from(pos.x, p.position.y + 0.8f, pos.y);
                    const redline::physics::RayHit h = m_physics.castRay(from, from + glm::vec3(d.x, 0.0f, d.y) * look);
                    return h.hit ? h.fraction : 1.0f;
                };
                if (clear(dir) < 0.999f) {
                    const float c = std::cos(0.6f), sn = std::sin(0.6f);
                    const glm::vec2 left(dir.x * c - dir.y * sn, dir.x * sn + dir.y * c);
                    const glm::vec2 right(dir.x * c + dir.y * sn, -dir.x * sn + dir.y * c);
                    const float l = clear(left), r = clear(right);
                    // Prefer their usual side when both are open.
                    const bool goLeft = std::abs(l - r) < 0.05f ? (p.seed & 1u) != 0u : l > r;
                    p.avoid = goLeft ? left : right;
                    p.avoidFor = 0.7f;
                }
            }
            if (p.avoidFor > 0.0f && glm::dot(p.avoid, dir) > 0.0f)
                want = p.avoid * wantLen;
        }
        // Keep a little room from the people around them.
        if (p.state == S::Walking || p.state == S::Crossing || p.state == S::Fleeing ||
            ((p.state == S::Responding || p.state == S::Investigating || p.state == S::Watching) && glm::length(want) > 0.3f)) {
            for (const auto& o : m_people) {
                if (o.get() == &p || !onFoot(o->state) || o->hidden)
                    continue;
                const glm::vec2 d = pos - glm::vec2(o->position.x, o->position.z);
                const float len = glm::length(d);
                // Someone running blind barges into a person in the way: shoved, they stagger.
                const float closing = glm::dot(p.velocity - o->velocity, -d / std::max(len, 1e-3f));
                if (p.state == S::Fleeing && len < 0.5f && closing > 3.0f && o->state != S::Fleeing &&
                    o->role == Pedestrian::Role::Civilian && !o->stationed && !o->keep) { // (not someone in a street event: they hold their ground)
                    motion::Hit h;
                    h.kind = motion::Hit::Kind::Push;
                    h.bone = Chest;
                    const glm::vec2 dir = -d / std::max(len, 1e-3f);
                    h.impulse = glm::vec3(dir.x, 0.05f, dir.y) * (closing * 70.0f * 0.45f);
                    if (stagger(*o, h)) {
                        p.velocity *= 0.6f; // it slows the runner too
                        continue;
                    }
                }
                if (len < 0.85f && len > 1e-3f)
                    want += d / len * (0.85f - len) * 2.5f;
            }
        }
        // A car stopped across their way (on the crosswalk, double-parked, waiting on them):
        // walk round its nearer end instead of standing against its side (each waiting on the other).
        // Police officers on foot too (a cruiser or a queue of traffic between them and the
        // driver they've stopped). Not city crews: they work right up against their own trucks.
        if ((p.state == S::Walking || p.state == S::Crossing ||
             (p.state == S::Responding && p.role == Pedestrian::Role::Officer && p.orders.hasGoal &&
              glm::length(p.orders.goal - pos) > 2.5f)) &&
            glm::length(want) > 0.3f)
            for (const TrafficObstacle& car : cars) {
                if (car.person || glm::length(car.velocity) > 1.0f)
                    continue;
                const glm::vec2 rel = pos - car.position;
                if (glm::dot(rel, rel) > 64.0f)
                    continue;
                const glm::vec2 right = rightOf(car.forward);
                const float along = glm::dot(rel, car.forward), across = glm::dot(rel, right);
                if (std::abs(along) > car.halfLength + 0.4f || std::abs(across) > car.halfWidth + 1.3f)
                    continue;
                const glm::vec2 dir = want / glm::length(want);
                if (glm::dot(dir, right) * (across >= 0.0f ? 1.0f : -1.0f) > -0.3f)
                    continue; // not heading into its side
                want += car.forward * ((along >= 0.0f ? 1.0f : -1.0f) * glm::length(want) * 1.4f);
            }
        // Knocked back by a hit: carried along by it for a moment, still facing the same way.
        if (p.stagger > 0.0f) {
            const float k = std::clamp(p.stagger / 0.55f, 0.0f, 1.0f);
            want = p.staggerPush * k;
            p.velocity = want;
            faceYaw = p.yaw;
            faceSet = true;
            p.stagger = std::max(0.0f, p.stagger - dt);
        }
        // Smooth starts and stops.
        const float accel = p.state == S::Fighting ? 14.0f
                          : p.state == S::Fleeing || (p.state == S::Responding && p.orders.speed > 3.0f) ? 7.0f : 3.0f;
        const glm::vec2 dv = want - p.velocity;
        const float dvl = glm::length(dv);
        p.velocity += dvl > accel * dt ? dv / dvl * accel * dt : dv;
        p.position.x += p.velocity.x * dt;
        p.position.z += p.velocity.y * dt;
        const float ground = (p.stationed ? p.post.y : groundY(w, {p.position.x, p.position.z})) + p.raised;
        p.position.y += (ground - p.position.y) * std::min(1.0f, dt * 14.0f); // step up a kerb over a moment
        const float speed = glm::length(p.velocity);
        if (!faceSet && speed > 0.15f)
            faceYaw = yawToward(p.velocity);
        p.yaw = turnToward(p.yaw, faceYaw, dt * (p.state == S::Fleeing || p.state == S::Responding ? 9.0f : p.state == S::Fighting ? 12.0f : 4.5f));
        p.loco.speed = speed;
        p.loco.seed = uint32_t(p.seed ^ (p.seed >> 32));
        p.loco.gait = pedGait(p);
        {
            static const HumanoidRig reference; // the 1.78 m body the clips were made for
            const HumanoidRig& rig = *m_rigs[size_t(pedLooks()[size_t(p.look)].rig)];
            p.loco.legScale = std::clamp(rig.restJoint(ThighL).y / reference.restJoint(ThighL).y, 0.8f, 1.2f);
            p.loco.armsOut = armsOutFor(rig.height(), rig.mass());
        }
        p.loco.phase = std::fmod(p.loco.phase + strideAdvance(speed * dt, speed, p.loco), 2.0f * 3.14159265f);
        p.loco.time += dt;
        p.loco.grounded = true;
        m_poseWorld = &w;
        pose(p, dt);
        m_poseWorld = nullptr;
    }
}

bool PedestrianSystem::lockFeet(const World& w, Pedestrian& p, const HumanoidRig& rig, HumanoidPose& pose, float dt) const
{
    // Like Teo's (Player::lockFeet): a foot that comes down is held where it landed, at the height the stride has
    // it (so heel and toe still roll), and lets go as the stride lifts it again. Which foot is down: the one the
    // clip barely moves over the ground (the heel strikes high, so its height alone finds it late), near the ground.
    static const bool off = std::getenv("REDLINE_NO_FOOT_LOCK") != nullptr; // (as it was: for comparing)
    using S = Pedestrian::State;
    const bool onFeet = p.state == S::Walking || p.state == S::Crossing || p.state == S::WaitingToCross || p.state == S::Idle ||
                        p.state == S::Fleeing || p.state == S::Responding || p.state == S::Investigating || p.state == S::Watching ||
                        p.state == S::Startled || p.state == S::CallingPolice;
    if (off || !onFeet || p.stagger > 0.0f || dt <= 0.0f) {
        p.footLock = {};
        return false;
    }
    const glm::quat facing = glm::angleAxis(p.yaw, glm::vec3(0, 1, 0));
    std::array<BoneTransform, BoneCount> world;
    rig.poseToWorld(pose, p.position, facing, world);
    const glm::vec3 forward = facing * glm::vec3(0, 0, 1);
    const float pace = std::max(p.loco.speed, 0.4f);
    // Setting off, slowing to a stop and standing about (under 0.6 m/s) the clip's stride is blended with the idle
    // stance, so the foot carrying the weight rides along with the body instead of staying behind on the ground:
    // both feet glided at the walking speed until the walk proper began. Then the slower foot of the two is the
    // one standing, and standing still both are.
    static const bool oldSlow = std::getenv("REDLINE_OLD_SLOW_FEET") != nullptr; // (as it was: for comparing)
    const bool slow = p.loco.speed < 0.6f && !oldSlow;
    const bool still = p.loco.speed < 0.05f;
    glm::vec3 ankles[2];
    float heights[2], speeds[2];
    for (int side = 0; side < 2; ++side) {
        Pedestrian::FootLock& lock = p.footLock[size_t(side)];
        ankles[side] = world[size_t(side == 0 ? FootL : FootR)].position;
        heights[side] = ankles[side].y - groundY(w, {ankles[side].x, ankles[side].z});
        speeds[side] = lock.seen ? glm::length(glm::vec2(ankles[side].x - lock.was.x, ankles[side].z - lock.was.z)) / dt : pace;
        lock.was = ankles[side];
        lock.seen = true;
    }
    bool changed = false;
    for (int side = 0; side < 2; ++side) {
        Pedestrian::FootLock& lock = p.footLock[size_t(side)];
        const int foot = side == 0 ? FootL : FootR, shin = side == 0 ? ShinL : ShinR;
        const glm::vec3 ankle = ankles[side];
        const float rest = rig.restJoint(foot).y; // the ankle's height standing
        const float height = heights[side];
        const float moving = speeds[side], other = speeds[1 - side];
        const glm::vec2 drift(ankle.x - lock.at.x, ankle.z - lock.at.z);
        const bool held = lock.on || lock.weight > 0.0f;
        if ((held && glm::length(drift) > 1.5f) || std::abs(height - rest) > 0.5f) {
            lock = {}; // (carried off, a jump, a teleport: nothing to hold)
            continue;
        }
        const bool carrying = still || moving <= other; // the slower foot (slow: see above)
        const bool standing = height < rest + 0.09f && (slow ? carrying : moving < 0.6f * pace);
        const float turned = std::abs(std::remainder(p.yaw - lock.yaw, 6.2831853f));
        const bool lifts = slow ? (!still && moving > other + 0.15f) : moving > 0.7f * pace + 0.2f;
        if (lock.on && (height > rest + 0.05f || lifts || glm::length(drift) > (slow ? 0.25f : 0.35f) || turned > 0.45f)) {
            lock.on = false; // the stride lifts it: let go
            lock.out = 0.0f;
        } else if (!lock.on && standing && lock.weight < 0.05f) {
            lock.on = true;
            lock.at = ankle;
            lock.yaw = p.yaw;
        }
        // In over a moment as it lands; out over a little longer, easing (the foot starts from still and picks up
        // speed, no flick).
        constexpr float kRelease = 0.16f;
        if (lock.on)
            lock.weight = std::min(1.0f, lock.weight + dt / 0.04f);
        else {
            lock.out += dt;
            const float u = std::clamp(lock.out / kRelease, 0.0f, 1.0f);
            lock.weight = std::min(lock.weight, 1.0f - u * u * (3.0f - 2.0f * u));
        }
        if (lock.weight <= 0.001f)
            continue;
        const float k = lock.on ? lock.weight * lock.weight * (3.0f - 2.0f * lock.weight) : lock.weight;
        const glm::vec3 target = glm::mix(ankle, glm::vec3(lock.at.x, ankle.y, lock.at.z), k);
        if (glm::length(target - ankle) < 1e-4f)
            continue;
        const glm::vec3 knee = world[size_t(shin)].position;
        redline::anim::solveLegIK(rig, pose, p.position, facing, side == 0 ? redline::anim::Side::Left : redline::anim::Side::Right, target,
                                  knee + forward * 0.6f, 1.0f);
        changed = true;
    }
    return changed;
}

bool PedestrianSystem::plantFeet(const World& w, Pedestrian& p, const HumanoidRig& rig, HumanoidPose& pose, float dt) const
{
    // Foot IK: each foot onto the ground under it (a kerb's edge, a slope),
    // the hips dropping so the lower foot still reaches.
    const glm::quat facing = glm::angleAxis(p.yaw, glm::vec3(0, 1, 0));
    std::array<BoneTransform, BoneCount> world;
    rig.poseToWorld(pose, p.position, facing, world);
    const int feet[2] = {FootL, FootR};
    float d[2];
    for (int i = 0; i < 2; ++i) {
        const glm::vec3 a = world[size_t(feet[i])].position;
        const float want = std::clamp(groundY(w, {a.x, a.z}) - p.position.y, -0.35f, 0.35f);
        p.kerbLift[i] += (want - p.kerbLift[i]) * (1.0f - std::exp(-dt / 0.07f));
        d[i] = p.kerbLift[i];
    }
    if (std::abs(d[0]) < 0.005f && std::abs(d[1]) < 0.005f)
        return false;
    const float drop = std::min({0.0f, d[0], d[1]});
    pose.pelvisOffset.y += drop;
    rig.poseToWorld(pose, p.position, facing, world);
    const glm::vec3 forward = facing * glm::vec3(0, 0, 1);
    for (int i = 0; i < 2; ++i) {
        const glm::vec3 ankle = world[size_t(feet[i])].position;
        const glm::vec3 target = ankle + glm::vec3(0.0f, d[i] - drop, 0.0f);
        const glm::vec3 knee = world[size_t(i == 0 ? ShinL : ShinR)].position;
        redline::anim::solveLegIK(rig, pose, p.position, facing, i == 0 ? redline::anim::Side::Left : redline::anim::Side::Right, target,
                                  knee + forward * 0.6f, 1.0f);
    }
    return true;
}

void PedestrianSystem::pose(Pedestrian& p, float dt)
{
    using S = Pedestrian::State;
    rightThingForTheYear(p);
    // Animation LOD: far away, work the pose out only every few steps and
    // slide the last one along with them in between (nobody can tell at that distance).
    if (animationLod && m_hasViewPoint && p.posed && p.recoverBlend >= 1.0f) {
        const glm::vec3 d = p.position - m_viewPoint;
        const float d2 = glm::dot(d, d);
        const uint32_t every = d2 > animationLodFar * animationLodFar ? 4u : d2 > animationLodNear * animationLodNear ? 2u : 1u;
        const glm::vec3 shift = p.position - p.posedAt;
        if (every > 1u && (m_poseTick + p.id) % every != 0u && glm::dot(shift, shift) < 1.0f) {
            for (BoneTransform& b : p.bones)
                b.position += shift;
            p.posedAt = p.position;
            return;
        }
    }
    p.posed = true;
    p.posedAt = p.position;
    HumanoidPose pose = locomotionPose(p.loco);
    switch (p.state) {
    case S::Idle:
        if (ambient && (p.activity != motion::Activity::None || p.seatHeight >= 0.0f || p.rising > 0.0f))
            ambientPose(p, pose, dt);
        else if (p.seed % 3 != 0 && !p.stationed && era::texting(year()))
            phoneInHands(pose);
        break;
    case S::Walking:
    case S::Crossing:
    case S::WaitingToCross:
        ambientPose(p, pose, dt);
        break;
    case S::CallingPolice:
        if (!p.toBooth)
            phoneToEar(pose);
        break;
    case S::Cowering:
        pose = blendPoses(pose, cowerPose(p.loco.time), std::clamp(p.stateTime / 0.45f, 0.0f, 1.0f));
        break;
    case S::HandsUp:
        pose = blendPoses(pose, handsUpPose(p.loco.time), std::clamp(p.stateTime / 0.35f, 0.0f, 1.0f));
        break;
    case S::Responding: {
        using A = Pedestrian::Action;
        const bool moving = p.loco.speed > 0.6f;
        float pitch = 0.0f;
        if (p.orders.hasFace) {
            const glm::vec3 chest = p.position + glm::vec3(0.0f, 1.4f, 0.0f);
            const glm::vec3 d = p.orders.face - chest;
            pitch = std::atan2(d.y, std::max(0.1f, glm::length(glm::vec2(d.x, d.z))));
        }
        switch (p.orders.action) {
        case A::AimPistol: if (!p.disarmed) aimTwoHands(pose, std::clamp(pitch, -0.8f, 0.8f)); break;
        case A::PistolLow: if (!p.disarmed) pistolLowReady(pose); break;
        case A::Kneel:
            if (!moving)
                pose = kneelPose(p.loco.time);
            break;
        case A::Hose: holdHose(pose, p.loco.time); break;
        case A::Carry: carryHandles(pose); break;
        case A::Drag: dragByCollar(pose, p.loco.time); break;
        case A::Talk: if (!moving) talkGesture(pose, p.loco.time + float(p.id)); break;
        case A::Notepad: if (!moving) writeNotes(pose); break;
        case A::Cuff: reachToCuff(pose, p.loco.time); break;
        case A::Radio: shoulderRadio(pose); break;
        case A::Dice: dice::applyDiceStance(pose, p.dice, *m_rigs[size_t(pedLooks()[size_t(p.look)].rig)]); break;
        case A::Work:
            // A job done with motion capture (sweeping, hammering, waving traffic on): the
            // whole body standing still, just the arms on the move.
            if (p.activity != motion::Activity::None) {
                const uint32_t seed = uint32_t(p.seed);
                p.activityBlend = std::min(1.0f, p.activityBlend + dt / 0.4f);
                HumanoidPose act = pose;
                if (moving)
                    motion::layerActivity(p.activity, p.activityTime, seed, pose, p.activityBlend * 0.9f);
                else if (motion::activityPose(p.activity, p.activityTime, seed, act))
                    pose = blendPoses(pose, act, p.activityBlend);
                p.activityTime += dt;
            }
            break;
        case A::None: break;
        }
        break;
    }
    default:
        break;
    }
    if (hunch > 0.01f && (p.state == S::Walking || p.state == S::Crossing || p.state == S::WaitingToCross ||
                          (p.state == S::Idle && p.activity == motion::Activity::None && p.seatHeight < 0.0f))) {
        // Winter look: hunched against the cold. Not someone busy with their hands
        // (a phone, a prop, a job): just the arms then.
        const bool handsBusy = heldProp(p) != motion::Prop::None || (p.state == S::Idle && p.seed % 3 != 0 && !p.stationed);
        const glm::vec2 left{std::cos(p.yaw), -std::sin(p.yaw)};
        const float windSide = glm::dot(left, windDir); // blowing toward their left = coming from the right: +
        // Not everyone feels it alike: some tough it out upright.
        const float own = 0.55f + 0.45f * float((p.seed >> 3) % 7u) / 6.0f;
        HumanoidPose cold = pose;
        bundleUp(cold, hunch * own, windSide, (p.seed >> 5) % 3u != 0u);
        if (handsBusy)
            for (int b : {int(UpperArmL), int(ForeArmL), int(UpperArmR), int(ForeArmR)})
                cold.local[size_t(b)] = pose.local[size_t(b)];
        pose = cold;
    }
    if (heldProp(p) == motion::Prop::Umbrella)
        holdUmbrella(pose, p.loco.time);
    if ((p.shield > 0.01f || p.flail > 0.01f) && onFoot(p.state)) {
        const glm::vec3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
        auto ease = [](float k) { return k * k * (3.0f - 2.0f * k); };
        if (p.shield > 0.01f) {
            // Too hot: the forearm up across the face on the fire's side, the head turned and ducked from it.
            const glm::vec3 fwd{std::sin(p.yaw), 0.0f, std::cos(p.yaw)}, left{std::cos(p.yaw), 0.0f, -std::sin(p.yaw)};
            const float side = glm::dot(p.heatFrom, left); // + the fire on their left
            const bool useLeft = side > 0.0f;
            const float s = useLeft ? 1.0f : -1.0f; // (Z: + brings the left arm in, - the right)
            const int up = useLeft ? int(UpperArmL) : int(UpperArmR), fore = useLeft ? int(ForeArmL) : int(ForeArmR);
            HumanoidPose sh = pose;
            sh.local[size_t(up)] = glm::angleAxis(glm::radians(-105.0f), X) * glm::angleAxis(glm::radians(28.0f * s), Z);
            sh.local[size_t(fore)] = glm::angleAxis(glm::radians(-105.0f), X) * glm::angleAxis(glm::radians(10.0f * s), Z);
            const float turn = std::clamp(-side * 0.6f, -0.5f, 0.5f) * (glm::dot(p.heatFrom, fwd) > -0.25f ? 1.0f : 0.0f);
            sh.local[size_t(Head)] = glm::angleAxis(turn, Y) * glm::angleAxis(glm::radians(14.0f), X) * pose.local[size_t(Head)];
            const float k = ease(std::clamp(p.shield, 0.0f, 1.0f));
            for (int b : {up, fore, int(Head)})
                pose.local[size_t(b)] = glm::slerp(pose.local[size_t(b)], sh.local[size_t(b)], k);
        }
        if (p.flail > 0.01f) {
            // Alight: both arms thrashing, beating at the flames, the body twisting.
            const float t = p.loco.time * 6.5f + float(p.id);
            HumanoidPose fl = pose;
            const float a = std::sin(t), b = std::sin(t * 1.3f + 1.7f);
            fl.local[UpperArmL] = glm::angleAxis(glm::radians(-70.0f - 45.0f * a), X) * glm::angleAxis(glm::radians(-30.0f + 25.0f * b), Z);
            fl.local[UpperArmR] = glm::angleAxis(glm::radians(-70.0f + 45.0f * b), X) * glm::angleAxis(glm::radians(30.0f + 25.0f * a), Z);
            fl.local[ForeArmL] = glm::angleAxis(glm::radians(-75.0f - 35.0f * b), X);
            fl.local[ForeArmR] = glm::angleAxis(glm::radians(-75.0f - 35.0f * a), X);
            fl.local[Chest] = glm::angleAxis(glm::radians(14.0f * std::sin(t * 0.7f)), Y) * pose.local[Chest];
            fl.local[Head] = glm::angleAxis(glm::radians(-12.0f + 10.0f * b), X) * glm::angleAxis(glm::radians(20.0f * a), Y) * pose.local[Head];
            const float k = ease(std::clamp(p.flail, 0.0f, 1.0f));
            for (int bone : {int(UpperArmL), int(UpperArmR), int(ForeArmL), int(ForeArmR), int(Chest), int(Head)})
                pose.local[size_t(bone)] = glm::slerp(pose.local[size_t(bone)], fl.local[size_t(bone)], k);
        }
    }
    if ((p.state == S::Fighting || p.state == S::Watching) && p.stance.mode != fight::Stance::Mode::Off) {
        fight::Stance st = p.stance;
        st.moving = p.loco.speed > 0.5f;
        fight::applyStance(pose, st, *m_rigs[size_t(pedLooks()[size_t(p.look)].rig)]);
    }
    if (p.lookWeight > 0.02f && (p.state == S::Idle || p.state == S::Walking || p.state == S::WaitingToCross ||
                                 p.state == S::Crossing || p.state == S::Startled)) {
        // Their eyes on something: the head turns (and a little of the chest).
        const glm::vec3 eye = p.position + glm::vec3(0.0f, 1.6f, 0.0f);
        const glm::vec3 to = p.lookPoint - eye;
        const float yaw = std::atan2(to.x, to.z);
        float rel = yaw - p.yaw;
        while (rel > kPi) rel -= 2.0f * kPi;
        while (rel < -kPi) rel += 2.0f * kPi;
        const float up = m_time < p.shockUntil ? -0.8f : -0.35f; // (heads right back for something in the sky)
        float pitch = std::clamp(-std::atan2(to.y, std::max(0.3f, glm::length(glm::vec2(to.x, to.z)))), up, 0.45f);
        static const bool oldLook = std::getenv("REDLINE_OLD_HEAD_LOOK") != nullptr;
        if (oldLook) {
            if (std::abs(rel) < 2.0f)
                motion::lookAt(pose, rel, pitch, p.lookWeight * (p.seatHeight >= 0.0f ? 0.6f : 1.0f));
        } else {
            // The head swings to a new speaker (or back past the shoulder) at a person's pace, about 4 rad/s
            // eased, not in one step: a chat's speaker changing used to snap heads 70 degrees in a sixtieth of
            // a second. Something right behind them is let go of gently, not dropped at a line.
            const float behind = std::clamp((2.25f - std::abs(rel)) / 0.5f, 0.0f, 1.0f);
            rel = std::clamp(rel, -2.0f, 2.0f);
            if (!p.lookTurning) {
                p.lookTurn = rel;
                p.lookTilt = pitch;
                p.lookFade = behind;
                p.lookTurning = true;
            }
            const float step = std::max(dt, 0.0f);
            const float dTurn = rel - p.lookTurn, dTilt = pitch - p.lookTilt;
            p.lookTurn += std::clamp(dTurn * std::min(1.0f, step * 9.0f), -4.0f * step, 4.0f * step);
            p.lookTilt += std::clamp(dTilt * std::min(1.0f, step * 9.0f), -3.0f * step, 3.0f * step);
            p.lookFade += std::clamp(behind - p.lookFade, -2.5f * step, 2.5f * step);
            motion::lookAt(pose, p.lookTurn, p.lookTilt, p.lookWeight * p.lookFade * (p.seatHeight >= 0.0f ? 0.6f : 1.0f));
        }
    } else {
        p.lookTurning = false;
    }
    {
        // Pointing: the arm goes out, comes down after a few seconds, and goes out again.
        const bool out = p.shockReaction == ShockReaction::Point && p.state == S::Idle && p.facePoint && m_time < p.shockUntil &&
                         std::fmod(p.stateTime, 6.5f) < 4.6f;
        p.pointing = std::clamp(p.pointing + (out ? dt : -dt) / 0.35f, 0.0f, 1.0f);
        if (p.pointing > 0.0f) {
            const glm::vec3 to = p.lookPoint - (p.position + glm::vec3(0.0f, 1.4f, 0.0f));
            HumanoidPose arm = pose;
            aimRightArm(arm, std::clamp(std::atan2(to.y, std::max(0.5f, glm::length(glm::vec2(to.x, to.z)))), -0.4f, 1.2f));
            for (int b : {int(UpperArmR), int(ForeArmR)}) {
                const float k = p.pointing * p.pointing * (3.0f - 2.0f * p.pointing);
                pose.local[size_t(b)] = glm::slerp(pose.local[size_t(b)], arm.local[size_t(b)], k);
            }
        }
    }
    if (p.wounds.hurt() || p.stagger > 0.0f)
        damage::applyWoundPose(pose, p.wounds, p.loco, std::clamp(p.stagger / 0.55f, 0.0f, 1.0f), p.staggerSide, p.staggerBack);
    motion::limitNeck(pose);
    // The simulation's bones: the pose as it is.
    const HumanoidRig& rig = *m_rigs[size_t(pedLooks()[size_t(p.look)].rig)];
    const glm::quat facing = glm::angleAxis(p.yaw, glm::vec3(0, 1, 0));
    rig.poseToWorld(pose, p.position, facing, p.bones);

    // What's drawn (looks only, so the simulation never depends on it):
    //  * inertialization: when what drives the pose changes (state, orders, fight
    //    stance, an activity starting), the last pose eases into the new one;
    //  * foot IK: feet planted on kerbs and slopes.
    {
        bool near = true;
        if (m_hasViewPoint) {
            const glm::vec3 d = p.position - m_viewPoint;
            near = glm::dot(d, d) < animationLodNear * animationLodNear;
        }
        const int source = int(p.state) * 4096 + int(p.orders.action) * 256 + int(p.stance.mode) * 16 +
                           (p.activity != motion::Activity::None ? 1 : 0) + (p.seatHeight >= 0.0f ? 2 : 0) +
                           // which activity, too: a group's turn to talk swaps listening for talking (and back) mid-clip,
                           // which snapped their arms from one clip's pose to the other's in a single step
                           (int(p.activity) << 18) +
                           // and getting up off a seat or sitting down: the stand-up clip starts from its own sitting pose,
                           // not the phone or the coffee in their hands, so the arms jumped as they rose
                           (p.rising > 0.0f ? 4 : 0) + (p.seatHeight > 0.05f && p.sitBlend < 1.0f ? 8 : 0);
        HumanoidPose drawn = pose;
        bool changed = false;
        if (!near || p.recoverBlend < 1.0f) {
            p.inertia.reset();
        } else {
            if (source != p.poseSource && p.poseSource >= 0)
                p.inertia.transition();
            p.inertia.update(drawn, dt);
            changed = p.inertia.active();
        }
        p.poseSource = source;
        // Sitting down on a bench and getting up, the feet stay where they stood (the clips slid them about 0.4 m/s
        // over the ground); once down, seatedLegs places them.
        const bool onSeatEdge = p.seatHeight > 0.05f && (p.rising > 0.0f || p.sitBlend < 1.0f);
        if (footIK && near && m_poseWorld && !p.stationed && p.raised == 0.0f && p.seatHeight < 0.0f && p.recoverBlend >= 1.0f) {
            changed |= plantFeet(*m_poseWorld, p, rig, drawn, dt);
            changed |= lockFeet(*m_poseWorld, p, rig, drawn, dt);
        } else if (footIK && near && m_poseWorld && !p.stationed && onSeatEdge && p.recoverBlend >= 1.0f &&
                   !std::getenv("REDLINE_OLD_SEAT_FEET")) {
            p.kerbLift[0] = p.kerbLift[1] = 0.0f;
            changed |= lockFeet(*m_poseWorld, p, rig, drawn, dt);
        } else {
            p.footLock = {};
            p.kerbLift[0] = p.kerbLift[1] = 0.0f;
        }
        if (changed) {
            rig.poseToWorld(drawn, p.position, facing, p.shown);
            p.hasShown = true;
        }
    }
    if (p.recoverBlend < 1.0f) {
        // Just caught their balance: ease out of the ragdoll's pose.
        p.recoverBlend = std::min(1.0f, p.recoverBlend + dt / 0.3f);
        const float w = p.recoverBlend * p.recoverBlend * (3.0f - 2.0f * p.recoverBlend);
        for (int b = 0; b < BoneCount; ++b) {
            p.bones[size_t(b)].position = glm::mix(p.blendFrom[size_t(b)].position, p.bones[size_t(b)].position, w);
            p.bones[size_t(b)].rotation = glm::slerp(p.blendFrom[size_t(b)].rotation, p.bones[size_t(b)].rotation, w);
        }
    }
}

// ---- Fire: heat on people, catching fire, burning (Simulation::stepFireHeat hands each person the heat) ----
//
// Radiant heat on skin (SFPE handbook; Stoll & Chianta): ~1 kW/m² is a hot summer sun, 1.7-2.5 pain within
// 10-30 s, 5 pain in ~5 s, 10 blisters in ~5 s, 20-30 sets clothing smouldering then alight, a flame's own ~70-120
// lights it at once. Burns go by the thermal dose, q^(4/3) t in (kW/m²)^4/3 s: ~100 first degree, ~300 second,
// ~1000-2000 third degree and often fatal. Clothes alight give ~30-60 kW/m² back onto the body under them.
namespace {
constexpr float kHeatNotice = 1.2f;  // kW/m²: they feel it and put an arm up against it
constexpr float kHeatBack = 1.7f;    // ...and move back from it
constexpr float kHeatRun = 2.5f;     // pain: they run from it
constexpr float kClothesSmoulder = 18.0f; // kW/m²: past this their clothes heat toward catching
constexpr float kInFlames = 70.0f;   // kW/m²: in the flame itself (FireHeat::kInFlame is 90)
constexpr float kOwnFlames = 38.0f;  // kW/m² their own burning clothes give the body under them
constexpr float kDoseChar = 150.0f;  // dose where blackening starts to show
constexpr float kDoseHurt = 350.0f;  // past this they're hurt (go down once the flames are out)
constexpr float kDoseDead = 1700.0f; // past this the burns kill them
float doseRate(float q) { return q > 1.0f ? std::pow(q, 4.0f / 3.0f) : 0.0f; }
float unitOf(uint64_t seed) { return Random(seed).unit(); }
} // namespace

void PedestrianSystem::heat(Pedestrian& p, float q, const glm::vec3& from, float dt)
{
    static const bool oldFire = std::getenv("REDLINE_OLD_FIRE_PEOPLE") != nullptr;
    if (oldFire)
        return;
    p.heatAge = 0.0f;
    p.heatQ = q;
    glm::vec3 level(from.x, 0.0f, from.z);
    p.heatFrom = glm::length(level) > 0.2f ? glm::normalize(level) : glm::vec3(0.0f);
    if (p.wounds.dead && p.burning <= 0.0f && q < kClothesSmoulder)
        return;
    // Turnout gear: firefighters take a fire's heat at arm's length (it's their job to stand in it).
    const bool gear = p.role == Pedestrian::Role::Firefighter;
    const float onSkin = gear ? std::max(0.0f, q - 12.0f) * 0.25f : q;
    if (onSkin > 1.0f) {
        p.heatDose += doseRate(onSkin) * dt;
        // The side facing the fire takes it (in their body frame: +z front, +x their left).
        if (glm::length(p.heatFrom) > 0.5f) {
            const glm::vec3 fwd{std::sin(p.yaw), 0.0f, std::cos(p.yaw)}, left{std::cos(p.yaw), 0.0f, -std::sin(p.yaw)};
            const glm::vec3 body{glm::dot(p.heatFrom, left), 0.0f, glm::dot(p.heatFrom, fwd)};
            p.charFrom = glm::length(p.charFrom) < 0.01f ? body : glm::normalize(p.charFrom * 0.8f + body * 0.2f + glm::vec3(1e-4f));
        }
    }
    // Clothes heating up: a long soak in a fierce heat, or at once in the flames.
    const float catchAt = gear ? 60.0f : kClothesSmoulder;
    if (p.burning <= 0.0f) {
        if (q >= (gear ? 120.0f : kInFlames))
            p.igniting += dt * 2.5f;
        else if (q > catchAt)
            p.igniting += dt * (q - catchAt + 3.0f) / 140.0f; // (25 kW/m²: ~14 s; 45: ~5 s)
        else
            p.igniting = std::max(0.0f, p.igniting - dt * 0.08f);
        if (p.igniting >= 1.0f)
            setAlight(p, 9.0f + 7.0f * unitOf(p.seed ^ 0xF1AE));
    }
}

void PedestrianSystem::setAlight(Pedestrian& p, float seconds)
{
    if (std::getenv("REDLINE_OLD_FIRE_PEOPLE"))
        return; // (as before: nobody caught fire)
    if (p.burning <= 0.0f) {
        p.burning = 1e-3f;
        redline::log::info("People: " + std::to_string(p.id) + " caught fire");
    }
    p.burnLeft = std::max(p.burnLeft, seconds);
    p.igniting = 0.0f;
}

int PedestrianSystem::burningCount() const
{
    int n = 0;
    for (const auto& p : m_people)
        n += p->burning > 0.0f ? 1 : 0;
    return n;
}

void PedestrianSystem::stepBurning(const World& w, Pedestrian& p, float dt)
{
    using S = Pedestrian::State;
    static const bool oldFire = std::getenv("REDLINE_OLD_FIRE_PEOPLE") != nullptr;
    p.heatAge += dt;
    p.smoulder = std::max(0.0f, p.smoulder - dt);
    if (p.heatAge > 1.2f)
        p.heatQ = 0.0f;
    const bool upright = onFoot(p.state) && p.state != S::Seated;
    const glm::vec3 fwd{std::sin(p.yaw), 0.0f, std::cos(p.yaw)};
    const bool facingIt = glm::length(p.heatFrom) > 0.5f && glm::dot(fwd, p.heatFrom) > -0.25f;
    float shieldWant = 0.0f, flailWant = 0.0f;
    if (p.burning > 0.0f) {
        // Alight: the clothes burn onto them, they run and beat at the flames, then go down and roll.
        p.burning += dt;
        p.burnLeft -= dt * (upright ? 1.0f : 1.6f); // (down and rolling smothers it)
        p.heatDose += doseRate(kOwnFlames) * dt;
        if (upright && !oldFire) {
            flailWant = 1.0f;
            if (p.state != S::Fleeing) {
                endActivity(p, true);
                p.state = S::Fleeing;
                p.stateTime = 0.0f;
                p.threat = p.position - fwd * 4.0f;
                chooseNext(w, p, &p.threat);
            }
            p.fear = 1.0f;
            p.calmIn = std::max(p.calmIn, 4.0f);
            p.sinceScare = 0.0f;
            // A few seconds of running before they drop (some at once, some keep going).
            const float runFor = 1.6f + 3.2f * unitOf(p.seed ^ 0xB0B);
            if (p.burning > runFor) {
                const glm::vec3 push = fwd * 2.2f + glm::vec3(0.0f, 0.4f, 0.0f);
                knockDown(p, push, std::clamp(p.heatDose / kDoseDead, 0.4f, 1.0f));
                if (p.active)
                    p.active->setStayDown(std::max(2.5f, p.burnLeft + 1.5f));
            }
        } else if (!upright && p.ragdoll && p.ragdoll->active() && !p.wounds.dead) {
            // Rolling: a shove to one side and back, about once a second.
            const float t = p.burning * 0.9f;
            if (std::fmod(t, 1.0f) < dt * 0.9f) {
                const glm::vec3 side{std::cos(p.yaw), 0.0f, -std::sin(p.yaw)};
                const float dir = std::fmod(std::floor(t), 2.0f) < 1.0f ? 1.0f : -1.0f;
                for (int b : {int(Chest), int(Pelvis), int(UpperArmL), int(UpperArmR)})
                    p.ragdoll->addImpulse(b, side * (dir * 1.6f * p.ragdoll->rig().boneMass(b)) + glm::vec3(0.0f, 0.5f, 0.0f) * p.ragdoll->rig().boneMass(b));
            }
        }
        if (p.burnLeft <= 0.0f) {
            p.burning = 0.0f;
            p.burnLeft = 0.0f;
            p.smoulderFor = p.smoulder = 20.0f + 40.0f * p.charred; // (the char and clothes go on smoking a while)
            redline::log::info("People: " + std::to_string(p.id) + "'s flames went out (dose " + std::to_string(int(p.heatDose)) + ")");
        }
    } else if (upright && !oldFire && !p.wounds.dead && p.role == Pedestrian::Role::Civilian && !p.stationed &&
               p.state != S::Fighting && p.state != S::HandsUp) {
        // Near a fire: an arm up against it and back off; run once it hurts.
        if (p.heatQ > kHeatNotice && facingIt)
            shieldWant = std::clamp((p.heatQ - kHeatNotice) / 1.5f, 0.35f, 1.0f);
        if (p.heatQ > kHeatBack && glm::length(p.heatFrom) > 0.5f && (p.state != S::Fleeing || p.fear < 0.5f)) {
            endActivity(p, true);
            const bool hurts = p.heatQ > kHeatRun;
            if (p.state != S::Fleeing)
                redline::log::info("People: " + std::to_string(p.id) + (hurts ? " runs from" : " backs off from") + " the heat (" +
                                   std::to_string(p.heatQ).substr(0, 4) + " kW/m2)");
            p.state = S::Fleeing;
            p.stateTime = 0.0f;
            p.threat = p.position + p.heatFrom * 6.0f;
            p.fear = std::max(p.fear, hurts ? 0.85f : 0.45f);
            p.calmIn = std::max(p.calmIn, hurts ? 5.0f : 2.5f);
            p.sinceScare = 0.0f;
            chooseNext(w, p, &p.threat);
        }
    }
    p.shield += std::clamp(shieldWant - p.shield, -dt / 0.5f, dt / 0.3f);
    p.flail += std::clamp(flailWant - p.flail, -dt / 0.6f, dt / 0.25f);
    // What the heat has done: blackened, hurt, killed.
    p.charred = std::max(p.charred, std::clamp((p.heatDose - kDoseChar) / (kDoseDead - kDoseChar), 0.0f, 1.0f));
    if (p.burning <= 0.0f && p.heatDose > kDoseHurt && !p.wounds.dead) {
        p.injury = std::max(p.injury, std::clamp((p.heatDose - kDoseHurt) / (kDoseDead - kDoseHurt), 0.0f, 1.0f));
        if (upright && p.heatDose > 2.0f * kDoseHurt)
            knockDown(p, glm::vec3(0.0f, 0.2f, 0.0f), p.injury);
    }
    if (p.heatDose > kDoseDead && !p.wounds.dead) {
        p.wounds.dead = true;
        p.injury = 1.0f;
        if (upright)
            knockDown(p, fwd * 1.5f, 1.0f);
        redline::log::info("People: " + std::to_string(p.id) + " burned to death (dose " + std::to_string(int(p.heatDose)) + ")");
    }
}

void PedestrianSystem::stepWounds(const World& w, Pedestrian& p, float dt)
{
    using S = Pedestrian::State;
    if (!p.wounds.hurt())
        return;
    if (p.wounds.dead) {
        p.injury = 1.0f;
        p.crawling = false;
    } else {
        p.injury = std::max(p.injury, p.wounds.severity() * 0.9f);
    }
    // Legs gone, out cold or bled out: down where they stand.
    if (onFoot(p.state) && !p.wounds.canStand()) {
        p.injury = std::max(p.injury, 0.7f);
        knockDown(p, glm::vec3(p.velocity.x * 0.8f, 0.1f, p.velocity.y * 0.8f), p.injury);
        return;
    }
    if (p.state != S::Down)
        return;
    // Down but awake: drag themselves along the ground for a while (not
    // while a paramedic's working on them, and not staff behind a counter).
    bool helped = false;
    for (const auto& o : m_people)
        if (o->role == Pedestrian::Role::Paramedic && glm::length(o->position - p.position) < 3.0f)
            helped = true;
    const bool able = p.role == Pedestrian::Role::Civilian && !p.stationed && p.wounds.canCrawl() && !helped &&
                      p.crawlTime < 16.0f && p.stateTime > 2.5f && !p.ragdoll;
    if (!able) {
        p.crawling = false;
        return;
    }
    const HumanoidRig& rig = *m_rigs[size_t(pedLooks()[size_t(p.look)].rig)];
    if (!p.crawling) {
        p.crawling = true;
        p.crawlFrom = p.bones;
        p.crawlBlend = 0.0f;
        const glm::vec3 up = p.bones[Head].position - p.bones[Pelvis].position;
        p.crawlYaw = std::atan2(up.x, up.z);
    }
    p.crawlTime += dt;
    p.crawlBlend = std::min(1.0f, p.crawlBlend + dt / 0.9f);
    const glm::vec2 dir{std::sin(p.crawlYaw), std::cos(p.crawlYaw)};
    const glm::vec2 here{p.position.x, p.position.z};
    const float ground = groundY(w, here);
    // Stop at a kerb, a step or a wall.
    if (std::abs(groundY(w, here + dir * 0.9f) - ground) > 0.2f) {
        p.crawlTime = 99.0f;
        p.crawling = false;
        return;
    }
    const float pull = 0.12f + 0.16f * std::abs(std::sin(p.crawlTime * 1.7f));
    const glm::vec2 next = here + dir * (pull * p.crawlBlend * dt);
    p.position.x = next.x;
    p.position.z = next.y;
    const glm::quat facing = glm::angleAxis(p.crawlYaw, glm::vec3(0, 1, 0)) * glm::angleAxis(kPi * 0.5f, glm::vec3(1, 0, 0));
    const glm::vec3 pelvis{next.x, ground + 0.13f * rig.scale(), next.y};
    std::array<BoneTransform, BoneCount> target;
    rig.poseToWorld(damage::crawlPose(p.crawlTime, p.wounds), pelvis - facing * rig.restJoint(Pelvis), facing, target);
    const float t = p.crawlBlend * p.crawlBlend * (3.0f - 2.0f * p.crawlBlend);
    for (int b = 0; b < BoneCount; ++b) {
        if (p.wounds.detached(b))
            continue; // a piece that came off stays where it lies
        p.bones[size_t(b)].position = glm::mix(p.crawlFrom[size_t(b)].position, target[size_t(b)].position, t);
        p.bones[size_t(b)].rotation = glm::slerp(p.crawlFrom[size_t(b)].rotation, target[size_t(b)].rotation, t);
    }
}

void PedestrianSystem::afterPhysics()
{
    using S = Pedestrian::State;
    using Mode = motion::ActiveRagdoll::Mode;
    for (auto& pp : m_people) {
        Pedestrian& p = *pp;
        if (p.state != S::Ragdoll || !p.ragdoll || !p.ragdoll->active())
            continue;
        p.ragdoll->read(p.bones);
        p.position = {p.bones[Pelvis].position.x, p.position.y, p.bones[Pelvis].position.z};
        const float speed = p.ragdoll->speed();
        p.stillTime = speed < 0.35f ? p.stillTime + 1.0f / 60.0f : 0.0f;
        if (p.active && p.active->recovered()) {
            recover(p);
            continue;
        }
        if (p.active && p.active->mode() == Mode::Balancing)
            continue; // still fighting for their balance
        if (m_time < p.outColdUntil && !p.wounds.hurt())
            continue; // fainted
        const bool dead = p.active && p.active->dead();
        // (The 6 and 12 s fallbacks are for a ragdoll that never quite settles; they wait out a longer stay-down,
        // so someone pinned under Teo in a ground fight, held down for 30 s, doesn't stand up from under him.)
        const float hold = p.active ? p.active->stayDown() : 0.0f;
        const bool settled = p.active ? (p.active->readyToGetUp() || (dead && p.stillTime > 1.0f) ||
                                         (p.stillTime > 1.0f && p.stateTime > std::max(6.0f, hold)) ||
                                         p.stateTime > std::max(12.0f, hold))
                                      : ((p.stillTime > 1.0f && p.stateTime > 1.5f) || p.stateTime > 8.0f);
        if (!settled)
            continue;
        if (dead || p.wounds.dead)
            p.injury = std::max(p.injury, 0.7f);
        if (p.injury > 0.55f || p.wounds.dead || (p.wounds.hurt() && !p.wounds.canStand())) {
            // Hurt: stays down (the paramedics come). The body stays where
            // it lies; its ragdoll is freed for others.
            p.state = S::Down;
            p.stateTime = 0.0f;
            p.active.reset();
            p.ragdoll.reset();
            continue;
        }
        const HumanoidRig& rig = *m_rigs[size_t(pedLooks()[size_t(p.look)].rig)];
        p.state = S::GettingUp;
        p.stateTime = 0.0f;
        p.loco = {};
        const float ground = p.position.y;
        p.mocapGetUp = motion::planGetUp(p.bones, rig, ground, uint32_t(p.seed), p.getUp);
        if (p.mocapGetUp) {
            p.getUp.rate = 1.25f + 0.25f * float(p.seed % 3u);
        } else {
            rig.worldToPose(p.bones, p.getUpFrom);
            p.getUpPelvisFrom = p.bones[Pelvis].position;
            const glm::vec3 up = p.bones[Spine].position - p.bones[Pelvis].position;
            p.yaw = std::atan2(up.x, up.z) + 3.14159265f; // stand up facing away from where the head lay... roughly
            p.getUpFrom.local[Pelvis] = glm::angleAxis(-p.yaw, glm::vec3(0, 1, 0)) * p.getUpFrom.local[Pelvis];
        }
        p.active.reset();
        p.ragdoll.reset();
    }
}

void PedestrianSystem::remove(uint32_t id)
{
    for (size_t i = 0; i < m_people.size(); ++i)
        if (m_people[i]->id == id) {
            m_people.erase(m_people.begin() + std::ptrdiff_t(i));
            return;
        }
}

Pedestrian* PedestrianSystem::spawnResponder(const World& w, Pedestrian::Role role, int look, const glm::vec3& feet,
                                             float yaw, uint32_t unit)
{
    auto person = std::make_unique<Pedestrian>();
    Pedestrian& p = *person;
    p.id = m_nextId++;
    p.seed = hashOf(m_rng++, 9110);
    p.look = streetOnly(std::clamp(look, 0, int(pedLooks().size()) - 1), p.seed);
    p.walkSpeed = pedLooks()[size_t(p.look)].walkSpeed;
    p.role = role;
    p.unit = unit;
    p.keep = true;
    p.state = Pedestrian::State::Responding;
    p.position = {feet.x, groundY(w, {feet.x, feet.z}), feet.z};
    p.yaw = yaw;
    p.bx = p.fromBx = w.blockX(feet.x);
    p.bz = p.fromBz = w.blockZ(feet.z);
    p.loco.phase = float(p.id % 7);
    pose(p, 0.0f);
    p.previousBones = p.bones;
    m_people.push_back(std::move(person));
    return m_people.back().get();
}

void PedestrianSystem::poseLying(Pedestrian& p, const glm::vec3& pelvis, float yaw)
{
    // Lying on the back: the standing skeleton tipped back by 90 degrees,
    // placed so the pelvis lands where asked.
    const HumanoidRig& rig = *m_rigs[size_t(pedLooks()[size_t(p.look)].rig)];
    const glm::quat rot = glm::angleAxis(yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(-kPi * 0.5f, glm::vec3(1, 0, 0));
    const glm::vec3 restPelvis = rig.restJoint(Pelvis);
    const glm::vec3 feet = pelvis - rot * restPelvis;
    rig.poseToWorld(lyingPose(), feet, rot, p.bones);
    p.position = {pelvis.x, p.position.y, pelvis.z};
}

} // namespace sandbox
