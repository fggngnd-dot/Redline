#pragma once
// What Teo looks like to other people, as numbers and as words.
//
// Witnesses describe what stands out first: a face tattoo before a jacket,
// a black eye before shoes (a distinctive mark even makes people worse at
// remembering the face around it, NIJ eyewitness studies), so marks get their
// own place in the police description and are the last detail to fade.
// Cover them (a hood, a scarf, long sleeves, gloves) or have them lasered off
// and the description stops matching. Clothes carry class and authority (in
// Bickman's street study 82% obeyed a guard's uniform, 36% a jacket and tie);
// blood, dirt and a smell make people step away; muscle, size, ink and scars
// make them think twice.
//
// Pure: Simulation fills the input from the body, the look and the grime on
// him, and reads the result for witnesses, shops and (later) every NPC.

#include "body/Body.h"

#include <cstdint>
#include <string>
#include <vector>

namespace sandbox {
struct CharacterLook;
}

namespace sandbox::looks {

// What covers him: from his clothes (CharacterLook) and anything over his face.
struct Worn {
    bool shirt = true;       // something on top (false: bare-chested)
    bool longSleeves = true; // arms covered (a jacket or long sleeves)
    bool longPants = true;   // legs covered
    bool gloves = false;
    bool scarf = false;      // up round the neck (and the chin when it's bitter)
    bool hood = false;       // hood up: hides the hair, shades the face
    bool hat = false;
    bool mask = false;       // a ski mask or bandana over the face
    bool sunglasses = false;
};
Worn wornFrom(const CharacterLook& look);

struct AppearanceInput {
    const body::Body* body = nullptr;
    Worn worn;
    glm::vec3 hairColour{0.13f, 0.09f, 0.06f}; // linear, as in CharacterLook::hair
    bool female = false;
    // On his clothes and skin right now (CharacterGrime readouts, 0..1).
    float clothesBlood = 0.0f, skinBlood = 0.0f, clothesDirt = 0.0f, wet = 0.0f;
    // A fixed mark of his own look the body doesn't track (Teo's baked-in brow scar).
    std::vector<std::string> bakedMarks{"a small scar through his left eyebrow"};
};

// One thing a witness might single out.
struct Mark {
    std::string words;    // "a tattoo on his neck", "a black eye"
    float distinct = 0.5f;// 0..1: how much it stands out
    bool face = false;    // on the face or head (a mask hides it)
};

struct Appearance {
    // Numbers, 0..1.
    float faceHidden = 0.0f;   // mask 1, hood and sunglasses part of it
    float recognisable = 0.5f; // how well a stranger would know him again
    float respectable = 0.5f;  // clerks, bouncers, security, the police's second look
    float intimidating = 0.3f; // muggers, fights, people getting out of the way
    float attractive = 0.5f;
    float smell = 0.0f;
    float bloody = 0.0f;       // blood on him that anyone can see
    float haggard = 0.0f;
    // Words, for witnesses and the radio ("" = nothing to say).
    std::string sex, age, build, hair, facialHair;
    std::vector<Mark> marks;   // what shows, most distinctive first
    std::string jewelry;       // the piercings and jewelry that show, as one phrase (LookHashes::piercings)
    // The marks as one phrase: the two that stand out most ("a tattoo on his neck, a black eye").
    std::string marksWords() const;
};

Appearance appraise(const AppearanceInput& in);

// The lasting parts of a look, hashed, for NPC memory (memory/, life thread):
// someone who knows Teo goes by these, not his jacket. 0 = that part can't be
// seen right now (a hood over the hair, a mask over the face).
struct LookHashes {
    uint32_t face = 0;       // the face itself (Teo's never changes; 0 when masked)
    uint32_t hair = 0;       // style, length and colour as people see it
    uint32_t facialHair = 0;
    uint32_t marks = 0;      // visible tattoos, scars, black eyes, casts
    uint32_t piercings = 0;  // (LB4: piercings and jewelry)
    float covered = 0.0f;    // 0..1: mask, hood, sunglasses, scarf (Appearance::faceHidden)
};
LookHashes lookHashes(const Appearance& a, uint32_t faceId = 0x7E0u);

// "early thirties"; the radio says "in his early thirties".
std::string ageWords(float age);
// A hair colour as a witness says it ("dark brown", "blond", "grey").
std::string hairColourWords(const glm::vec3& linear);

} // namespace sandbox::looks
