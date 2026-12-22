// Headless checks for how Teo looks to people (looks/Appearance.h) and what
// the police make of it (services/Wanted.h): marks show only where they're
// not covered, witnesses name them, covering them breaks the match, a mask
// hides the face, blood and smell cost respect, muscle and ink frighten.
// Prints a line per check; exits non-zero if any fail.

#include "CharacterMeshes.h"
#include "body/Body.h"
#include "body/Ink.h"
#include "looks/Appearance.h"
#include "services/Wanted.h"

#include <cstdio>
#include <string>

using namespace sandbox;
using namespace sandbox::body;

namespace {

int g_failed = 0;

void check(bool ok, const char* what, const std::string& detail = {})
{
    std::printf("[%s] %s%s%s\n", ok ? " ok " : "FAIL", what, detail.empty() ? "" : ": ", detail.c_str());
    if (!ok)
        ++g_failed;
}

looks::Appearance look(const Body& b, const looks::Worn& w, float blood = 0.0f)
{
    looks::AppearanceInput in;
    in.body = &b;
    in.worn = w;
    in.clothesBlood = blood;
    return looks::appraise(in);
}

// What an officer would see, as a description.
SuspectDescription seen(const looks::Appearance& a, float t)
{
    SuspectDescription d;
    d.set(Trait::Sex, a.sex, 1.0f, t);
    d.set(Trait::Build, a.build, 1.0f, t);
    if (!a.hair.empty())
        d.set(Trait::Hair, a.hair, 1.0f, t);
    if (!a.facialHair.empty())
        d.set(Trait::FacialHair, a.facialHair, 1.0f, t);
    if (!a.marksWords().empty())
        d.set(Trait::Marks, a.marksWords(), 1.0f, t);
    d.set(Trait::Top, "black bomber jacket", 1.0f, t);
    d.set(Trait::Bottoms, "blue jeans", 1.0f, t);
    return d;
}

} // namespace

int main()
{
    Body teo;
    looks::Worn jacket; // the bomber over a tee, jeans: arms, chest and legs covered
    looks::Worn tee;
    tee.longSleeves = false;
    looks::Worn hooded = jacket;
    hooded.hood = true;
    looks::Worn masked = jacket;
    masked.mask = true;

    // Words.
    {
        const looks::Appearance a = look(teo, jacket);
        check(a.age == "early thirties" || a.age == "late twenties", "Teo's age in words", a.age);
        check(a.build == "athletic build" || a.build == "medium build", "his build in words", a.build);
        check(a.hair.find("dark brown hair") != std::string::npos, "his hair in words", a.hair);
        check(a.facialHair == "stubble", "his stubble", a.facialHair);
        check(a.marksWords().find("eyebrow") != std::string::npos, "his brow scar is the only mark", a.marksWords());
    }

    // LB3: knuckle words, a teardrop and forearm pieces, in a witness's words.
    {
        Body b;
        b.use(ItemId::Tattoo, tattooOption(findTattoo("LOVE"), BodySpot::LeftKnuckles, InkSize::Medium));
        b.use(ItemId::Tattoo, tattooOption(findTattoo("HATE"), BodySpot::RightKnuckles, InkSize::Medium));
        const looks::Appearance a = look(b, jacket);
        bool knuckles = false;
        for (const looks::Mark& m : a.marks)
            knuckles = knuckles || m.words == "\"LOVE HATE\" across his knuckles";
        check(knuckles && a.marks.front().words.find("knuckles") != std::string::npos, "LOVE HATE across his knuckles leads the description",
              a.marksWords());
        looks::Worn gloved = jacket;
        gloved.gloves = true;
        check(look(b, gloved).marksWords().find("knuckles") == std::string::npos, "gloves hide the knuckle letters");
        Body t;
        t.use(ItemId::Tattoo, tattooOption(findTattoo("Teardrop"), BodySpot::Face, InkSize::Small));
        check(look(t, jacket).marksWords().find("a teardrop tattooed on his face") != std::string::npos, "a teardrop is named",
              look(t, jacket).marksWords());
        Body f;
        f.use(ItemId::Tattoo, tattooOption(findTattoo("Koi fish"), BodySpot::RightForearm, InkSize::Large));
        check(look(f, tee).marksWords().find("a koi fish on his forearm") != std::string::npos &&
                  look(f, jacket).marksWords().find("koi") == std::string::npos,
              "a forearm piece shows in a tee, not under a jacket", look(f, tee).marksWords());
    }

    // LB2: a dye job in a witness's words, with its roots, until it grows out.
    {
        Body b;
        b.grooming().hair.fill(6.0f);
        b.use(ItemId::HairDye, 7); // electric blue
        check(look(b, jacket).hair.find("electric blue hair") != std::string::npos, "dyed hair is named by its dye", look(b, jacket).hair);
        b.grooming().dyeGrownCm = 1.5f;
        check(look(b, jacket).hair.find("roots") != std::string::npos, "...and the roots once they show", look(b, jacket).hair);
        b.grooming().dyeGrownCm = 5.5f;
        check(look(b, jacket).hair.find("blue") == std::string::npos, "grown out, it's his own colour again", look(b, jacket).hair);
    }

    // LB4: piercings and jewelry in a witness's words, and what covers them.
    {
        Body b;
        b.use(ItemId::Piercing, jewelOption(JewelPiece::Septum, JewelMetal::Silver));
        b.use(ItemId::Jewel, jewelOption(JewelPiece::CubanChain, JewelMetal::Gold));
        const looks::Appearance a = look(b, jacket);
        check(a.marksWords().find("a silver septum ring") != std::string::npos, "a septum ring is named", a.marksWords());
        check(a.jewelry.find("a heavy gold chain") != std::string::npos, "a heavy gold chain is noticed", a.jewelry);
        check(a.respectable < look(teo, jacket).respectable && a.intimidating > look(teo, jacket).intimidating,
              "face metal and gold: less respectable, more intimidating", std::to_string(a.respectable));
        check(look(b, masked).marksWords().find("septum") == std::string::npos, "a mask hides a septum ring", look(b, masked).marksWords());
        looks::Worn scarved = jacket;
        scarved.scarf = true;
        check(look(b, scarved).jewelry.find("chain") == std::string::npos, "a scarf hides the chain", look(b, scarved).jewelry);
        check(looks::lookHashes(a).piercings != 0 && looks::lookHashes(look(teo, jacket)).piercings == 0 &&
                  looks::lookHashes(a).piercings != looks::lookHashes(look(b, scarved)).piercings,
              "his jewelry has its own look hash (who remembers what)");
        // Swapping and taking off: worn jewelry goes in his pocket, free to put back on.
        b.use(ItemId::Jewel, jewelOption(JewelPiece::RopeChain, JewelMetal::Silver));
        check(b.grooming().stowed.size() == 1 && b.grooming().stowed[0].piece == JewelPiece::CubanChain,
              "swapping chains pockets the old one");
        b.use(ItemId::Jewel, jewelOption(JewelPiece::CubanChain, JewelMetal::Gold));
        check(b.grooming().stowed.size() == 1 && b.grooming().stowed[0].piece == JewelPiece::RopeChain,
              "putting the Cuban back on pockets the rope chain");
    }

    // Tattoos show where they aren't covered.
    {
        Body b;
        b.grooming().tattoos.push_back({BodySpot::RightArm, 2});
        b.grooming().tattoos.push_back({BodySpot::Neck, 0});
        const looks::Appearance covered = look(b, jacket), bare = look(b, tee);
        check(covered.marksWords().find("neck") != std::string::npos && covered.marksWords().find("arm") == std::string::npos,
              "in the jacket: the neck tattoo shows, the arm doesn't", covered.marksWords());
        bool arm = false;
        for (const looks::Mark& m : bare.marks)
            arm |= m.words.find("right arm") != std::string::npos;
        check(arm, "in a tee: the arm tattoo shows");
        check(covered.marks.front().words.find("neck") != std::string::npos, "the neck tattoo is what people remember first");
        looks::Worn scarf = jacket;
        scarf.scarf = true;
        check(look(b, scarf).marksWords().find("neck") == std::string::npos, "a scarf covers the neck tattoo");
        b.grooming().tattoos.push_back({BodySpot::Face, 4});
        check(look(b, jacket).marks.front().words == "a MOM heart tattooed on his face", "a face tattoo beats everything", look(b, jacket).marks.front().words);
        check(look(b, jacket).recognisable > look(teo, jacket).recognisable + 0.2f, "ink makes him easier to know again");
    }

    // A mask hides the face; a hood hides the hair.
    {
        const looks::Appearance m = look(teo, masked), h = look(teo, hooded);
        check(m.hair.empty() && m.facialHair.empty() && m.marks.empty() && m.faceHidden > 0.9f, "masked: no hair, beard or face marks");
        check(h.hair.empty() && !h.facialHair.empty(), "hood up: hair hidden, the beard still shows");
        check(m.recognisable < 0.2f, "masked: hard to know again");
    }

    // The police match: cover the mark and it stops fitting.
    {
        Body b;
        b.grooming().tattoos.push_back({BodySpot::Neck, 0});
        const float t = 100.0f;
        WantedLevel w;
        w.crime(2, glm::vec3(0.0f), t, seen(look(b, jacket), t), true);
        const float same = w.match(seen(look(b, jacket), t + 5.0f), t + 5.0f);
        looks::Worn scarf = jacket;
        scarf.scarf = true;
        const float covered = w.match(seen(look(b, scarf), t + 5.0f), t + 5.0f);
        b.use(ItemId::Haircut, findHairStyle("Shaved head"));
        b.use(ItemId::Shave);
        const float changed = w.match(seen(look(b, scarf), t + 5.0f), t + 5.0f);
        char buf[96];
        std::snprintf(buf, sizeof buf, "%.2f -> %.2f -> %.2f", double(same), double(covered), double(changed));
        check(same > 0.8f && covered < same - 0.1f && changed < covered - 0.05f, "cover the tattoo, shave the head: the match falls", buf);
        std::string text = w.description().person(t + 5.0f);
        check(text.find("neck") != std::string::npos, "the radio description names the neck tattoo", text);
    }

    // Blood, smell and rags cost respect; muscle, ink and blood frighten.
    {
        Body b;
        const float clean = look(b, jacket).respectable;
        const float bloody = look(b, jacket, 0.5f).respectable;
        b.devCommand("unwashed 140");
        const float smelly = look(b, jacket).respectable;
        check(bloody < clean - 0.3f && smelly < clean - 0.2f, "blood and a smell cost respect");
        Body big;
        big.devCommand("muscle 1");
        big.devCommand("weight 105");
        big.grooming().tattoos.push_back({BodySpot::Neck, 0});
        big.grooming().tattoos.push_back({BodySpot::LeftHand, 1});
        check(look(big, jacket).intimidating > look(teo, jacket).intimidating + 0.25f, "big, strong and inked: intimidating");
        check(look(b, jacket, 0.6f).bloody > 0.8f, "bloody clothes show");
    }

    // Injuries people can see.
    {
        Body b;
        b.devCommand("blackeye");
        check(look(b, jacket).marksWords().find("black eye") != std::string::npos, "a black eye is a mark");
        b.devCommand("break arm");
        b.treat(true);
        bool cast = false;
        for (const looks::Mark& m : look(b, jacket).marks)
            cast |= m.words.find("cast") != std::string::npos;
        check(cast, "an arm in a cast is a mark");
    }

    std::printf("%s (%d failed)\n", g_failed ? "SOME CHECKS FAILED" : "All looks checks passed", g_failed);
    return g_failed ? 1 : 0;
}
