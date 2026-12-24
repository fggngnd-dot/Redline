#include "Critters.h"

#include <algorithm>
#include <array>

namespace sandbox::wildlife {

namespace {

using glm::vec3;

std::array<BirdInfo, kBirdKindCount> buildBirds()
{
    std::array<BirdInfo, kBirdKindCount> t{};
    auto at = [&](BirdKind k) -> BirdInfo& { return t[size_t(k)]; };
    {
        BirdInfo& b = at(BirdKind::Crow);
        b.name = "American crow";
        b.legLength = 0.07f; // perching legs (W9: shown up close)
        b.size = 0.42f;
        b.body = b.belly = b.head = b.wing = b.wingTip = b.tail = vec3(0.05f, 0.05f, 0.06f);
        b.beakColour = b.legColour = vec3(0.04f);
        b.neck = 0.04f; b.beakLength = 0.055f; b.span = 0.42f; b.chord = 0.16f;
        b.flockMin = 5; b.flockMax = 11; b.cruise = 11.0f; b.flapRate = 4.5f;
        b.forest = 0.5f; b.open = 1.0f; b.weight = 1.0f; b.value = 2;
    }
    {
        BirdInfo& b = at(BirdKind::Goose);
        b.name = "Kaskaw goose";
        b.size = 0.62f;
        b.body = b.wing = vec3(0.42f, 0.36f, 0.3f); b.belly = vec3(0.8f, 0.77f, 0.7f); b.head = vec3(0.05f);
        b.wingTip = vec3(0.12f, 0.1f, 0.09f); b.tail = vec3(0.05f); b.beakColour = b.legColour = vec3(0.05f);
        b.neck = 0.3f; b.beakLength = 0.06f; b.beak = Beak::Flat; b.legLength = 0.16f;
        b.span = 0.78f; b.chord = 0.27f; b.flockMin = 6; b.flockMax = 14; b.cruise = 14.0f; b.flapRate = 2.8f;
        b.water = true; b.forest = 0.0f; b.open = 1.0f; b.wet = 1.0f; b.weight = 0.8f;
        b.value = 9; b.food = true; b.seasonFrom = 274; b.seasonTo = 31;
    }
    {
        BirdInfo& b = at(BirdKind::Hawk);
        b.name = "Red-tailed hawk";
        b.legLength = 0.085f; // perching legs (W9: shown up close)
        b.size = 0.5f;
        b.body = b.head = vec3(0.36f, 0.24f, 0.15f); b.belly = vec3(0.85f, 0.8f, 0.7f); b.wing = vec3(0.38f, 0.26f, 0.16f);
        b.wingTip = vec3(0.18f, 0.12f, 0.08f); b.tail = vec3(0.7f, 0.3f, 0.15f); b.beakColour = vec3(0.15f); b.legColour = vec3(0.8f, 0.7f, 0.2f);
        b.beak = Beak::Hook; b.beakLength = 0.035f; b.span = 0.62f; b.chord = 0.25f;
        b.cruise = 9.0f; b.flapRate = 2.5f; b.soars = true;
        b.open = 1.0f; b.mountains = 0.6f; b.weight = 0.5f; b.value = 30; b.protectedBird = true;
    }
    {
        BirdInfo& b = at(BirdKind::BaldEagle);
        b.name = "Bald eagle";
        b.legLength = 0.12f; // perching legs (W9: shown up close)
        b.size = 0.8f;
        b.body = b.wing = vec3(0.2f, 0.13f, 0.08f); b.belly = vec3(0.22f, 0.15f, 0.09f); b.head = b.tail = vec3(0.96f, 0.95f, 0.92f);
        b.wingTip = vec3(0.12f, 0.08f, 0.05f); b.beakColour = b.legColour = vec3(0.92f, 0.75f, 0.15f);
        b.beak = Beak::Hook; b.beakLength = 0.07f; b.neck = 0.06f; b.span = 1.05f; b.chord = 0.38f;
        b.cruise = 10.0f; b.flapRate = 2.0f; b.soars = true;
        b.open = 0.4f; b.mountains = 0.8f; b.wet = 1.0f; b.weight = 0.3f; b.value = 80; b.protectedBird = true;
    }
    {
        BirdInfo& b = at(BirdKind::Vulture);
        b.name = "Turkey vulture";
        b.legLength = 0.09f; // perching legs (W9: shown up close)
        b.size = 0.7f;
        b.body = b.wing = b.belly = b.tail = vec3(0.1f, 0.08f, 0.07f); b.head = vec3(0.7f, 0.2f, 0.18f);
        b.wingTip = vec3(0.55f, 0.53f, 0.5f); b.beakColour = vec3(0.9f, 0.88f, 0.8f); b.legColour = vec3(0.7f, 0.6f, 0.55f);
        b.beak = Beak::Hook; b.beakLength = 0.04f; b.neck = 0.07f; b.span = 0.88f; b.chord = 0.3f;
        b.flockMin = 3; b.flockMax = 7; b.cruise = 8.5f; b.flapRate = 1.8f; b.soars = true;
        b.open = 1.0f; b.mountains = 0.6f; b.weight = 0.5f; b.value = 4; b.protectedBird = true;
    }
    {
        BirdInfo& b = at(BirdKind::Mallard);
        b.name = "Mallard";
        b.size = 0.5f;
        b.body = vec3(0.45f, 0.42f, 0.38f); b.belly = vec3(0.7f, 0.68f, 0.64f); b.head = vec3(0.05f, 0.3f, 0.12f);
        b.wing = vec3(0.4f, 0.36f, 0.3f); b.wingTip = vec3(0.2f, 0.25f, 0.55f); b.tail = vec3(0.1f);
        b.beakColour = vec3(0.85f, 0.75f, 0.2f); b.legColour = vec3(0.9f, 0.5f, 0.15f);
        b.beak = Beak::Flat; b.beakLength = 0.055f; b.neck = 0.1f; b.legLength = 0.06f; b.span = 0.45f; b.chord = 0.17f;
        b.flockMin = 4; b.flockMax = 12; b.cruise = 15.0f; b.flapRate = 5.5f;
        b.water = true; b.forest = 0.1f; b.open = 0.6f; b.wet = 1.0f; b.weight = 0.9f;
        b.value = 6; b.food = true; b.seasonFrom = 288; b.seasonTo = 365;
    }
    {
        BirdInfo& b = at(BirdKind::Heron);
        b.name = "Great blue heron";
        b.size = 0.6f;
        b.body = b.wing = vec3(0.45f, 0.5f, 0.56f); b.belly = vec3(0.6f, 0.62f, 0.66f); b.head = vec3(0.9f, 0.9f, 0.88f);
        b.wingTip = vec3(0.15f, 0.17f, 0.2f); b.tail = vec3(0.4f, 0.45f, 0.5f);
        b.beakColour = vec3(0.85f, 0.7f, 0.25f); b.legColour = vec3(0.45f, 0.4f, 0.32f);
        b.beak = Beak::Spear; b.beakLength = 0.14f; b.neck = 0.42f; b.legLength = 0.5f; b.crest = true;
        b.span = 0.95f; b.chord = 0.3f; b.cruise = 9.0f; b.flapRate = 2.0f;
        b.wader = true; b.water = true; b.forest = 0.1f; b.open = 0.5f; b.wet = 1.0f; b.weight = 0.45f;
        b.value = 15; b.protectedBird = true;
    }
    {
        BirdInfo& b = at(BirdKind::Crane);
        b.name = "Sandhill crane";
        b.size = 0.65f;
        b.body = b.wing = b.belly = vec3(0.58f, 0.56f, 0.52f); b.head = vec3(0.75f, 0.12f, 0.1f);
        b.wingTip = vec3(0.3f, 0.29f, 0.28f); b.tail = vec3(0.55f, 0.5f, 0.45f);
        b.beakColour = vec3(0.15f); b.legColour = vec3(0.15f);
        b.beak = Beak::Spear; b.beakLength = 0.1f; b.neck = 0.45f; b.legLength = 0.6f;
        b.span = 1.0f; b.chord = 0.3f; b.flockMin = 4; b.flockMax = 14; b.cruise = 12.0f; b.flapRate = 2.2f;
        b.wader = true; b.forest = 0.0f; b.open = 1.0f; b.wet = 0.8f; b.weight = 0.4f;
        b.value = 15; b.protectedBird = true;
    }
    {
        BirdInfo& b = at(BirdKind::Turkey);
        b.name = "Wild turkey";
        b.size = 0.75f;
        b.body = b.wing = b.belly = vec3(0.22f, 0.16f, 0.1f); b.head = vec3(0.6f, 0.65f, 0.75f);
        b.wingTip = vec3(0.4f, 0.36f, 0.3f); b.tail = vec3(0.3f, 0.22f, 0.13f);
        b.beakColour = vec3(0.6f, 0.55f, 0.45f); b.legColour = vec3(0.55f, 0.4f, 0.35f);
        b.beak = Beak::Short; b.beakLength = 0.03f; b.neck = 0.22f; b.legLength = 0.38f; b.tailLength = 0.3f;
        b.fanTail = true; b.wattle = true;
        b.span = 0.65f; b.chord = 0.3f; b.flockMin = 4; b.flockMax = 12; b.cruise = 12.0f; b.flapRate = 5.0f;
        b.ground = true; b.forest = 0.8f; b.open = 0.6f; b.weight = 0.8f;
        b.value = 25; b.food = true; b.seasonFrom = 288; b.seasonTo = 305;
    }
    {
        BirdInfo& b = at(BirdKind::Pheasant);
        b.name = "Ring-necked pheasant";
        b.size = 0.5f;
        b.body = b.belly = vec3(0.6f, 0.34f, 0.14f); b.head = vec3(0.08f, 0.25f, 0.18f); b.wing = vec3(0.5f, 0.4f, 0.28f);
        b.wingTip = vec3(0.4f, 0.32f, 0.22f); b.tail = vec3(0.55f, 0.42f, 0.25f);
        b.beakColour = vec3(0.8f, 0.75f, 0.6f); b.legColour = vec3(0.5f, 0.45f, 0.4f);
        b.beak = Beak::Short; b.beakLength = 0.025f; b.neck = 0.1f; b.legLength = 0.18f; b.tailLength = 0.45f; b.wattle = true;
        b.span = 0.4f; b.chord = 0.18f; b.flockMin = 2; b.flockMax = 5; b.cruise = 14.0f; b.flapRate = 7.0f;
        b.ground = true; b.forest = 0.2f; b.open = 1.0f; b.weight = 0.8f;
        b.value = 12; b.food = true; b.seasonFrom = 305; b.seasonTo = 15;
    }
    {
        BirdInfo& b = at(BirdKind::Owl);
        b.name = "Great horned owl";
        b.legLength = 0.065f; // perching legs (W9: shown up close)
        b.size = 0.5f;
        b.body = b.wing = b.head = vec3(0.4f, 0.32f, 0.22f); b.belly = vec3(0.7f, 0.62f, 0.5f);
        b.wingTip = vec3(0.25f, 0.2f, 0.14f); b.tail = vec3(0.35f, 0.28f, 0.2f);
        b.beakColour = vec3(0.15f); b.legColour = vec3(0.6f, 0.52f, 0.4f);
        b.beak = Beak::Hook; b.beakLength = 0.025f; b.neck = 0.02f; b.crest = true; // the "horns"
        b.span = 0.6f; b.chord = 0.26f; b.cruise = 8.0f; b.flapRate = 2.6f;
        b.forest = 1.0f; b.open = 0.1f; b.mountains = 0.4f; b.weight = 0.25f; b.value = 40; b.protectedBird = true;
    }
    {
        BirdInfo& b = at(BirdKind::Gull);
        b.name = "Ring-billed gull";
        b.size = 0.45f;
        b.body = b.belly = b.head = b.tail = vec3(0.95f, 0.95f, 0.94f); b.wing = vec3(0.7f, 0.72f, 0.75f);
        b.wingTip = vec3(0.08f); b.beakColour = vec3(0.9f, 0.8f, 0.25f); b.legColour = vec3(0.9f, 0.8f, 0.3f);
        b.beakLength = 0.045f; b.neck = 0.06f; b.legLength = 0.08f; b.span = 0.62f; b.chord = 0.17f;
        b.flockMin = 4; b.flockMax = 12; b.cruise = 11.0f; b.flapRate = 3.5f;
        b.water = true; b.forest = 0.0f; b.open = 0.5f; b.wet = 1.0f; b.weight = 0.8f; b.value = 1; b.protectedBird = true;
    }
    {
        BirdInfo& b = at(BirdKind::Parakeet);
        b.name = "Monk parakeet"; // the real escaped parrots of Chicago's south side
        b.legLength = 0.025f; // perching legs (W9: shown up close)
        b.size = 0.28f;
        b.body = b.wing = b.tail = vec3(0.35f, 0.7f, 0.25f); b.belly = b.head = vec3(0.75f, 0.78f, 0.72f);
        b.wingTip = vec3(0.2f, 0.35f, 0.6f); b.beakColour = vec3(0.9f, 0.75f, 0.6f); b.legColour = vec3(0.5f);
        b.beak = Beak::Parrot; b.beakLength = 0.02f; b.neck = 0.02f; b.tailLength = 0.14f; b.span = 0.24f; b.chord = 0.09f;
        b.flockMin = 6; b.flockMax = 16; b.cruise = 12.0f; b.flapRate = 9.0f;
        b.forest = 0.7f; b.open = 0.5f; b.weight = 0.4f; b.value = 3;
    }
    {
        BirdInfo& b = at(BirdKind::Cardinal);
        b.name = "Northern cardinal";
        b.legLength = 0.026f; // perching legs (W9: shown up close)
        b.size = 0.22f;
        b.body = b.belly = b.head = b.wing = b.tail = vec3(0.8f, 0.1f, 0.08f); b.wingTip = vec3(0.6f, 0.08f, 0.06f);
        b.beakColour = vec3(0.95f, 0.5f, 0.3f); b.legColour = vec3(0.4f);
        b.beakLength = 0.015f; b.neck = 0.01f; b.crest = true; b.tailLength = 0.1f; b.span = 0.16f; b.chord = 0.07f;
        b.flockMin = 2; b.flockMax = 6; b.cruise = 9.0f; b.flapRate = 12.0f;
        b.forest = 1.0f; b.open = 0.4f; b.weight = 0.5f; b.value = 1; b.protectedBird = true;
    }
    {
        BirdInfo& b = at(BirdKind::Macaw);
        b.name = "Scarlet macaw";
        b.legLength = 0.045f; // perching legs (W9: shown up close)
        b.size = 0.45f;
        b.body = b.head = b.belly = vec3(0.85f, 0.1f, 0.07f); b.wing = vec3(0.95f, 0.8f, 0.1f); b.wingTip = vec3(0.1f, 0.3f, 0.8f);
        b.tail = vec3(0.85f, 0.1f, 0.07f); b.beakColour = vec3(0.9f, 0.88f, 0.82f); b.legColour = vec3(0.3f);
        b.beak = Beak::Parrot; b.beakLength = 0.05f; b.neck = 0.03f; b.tailLength = 0.45f; b.span = 0.48f; b.chord = 0.17f;
        b.flockMin = 3; b.flockMax = 8; b.cruise = 13.0f; b.flapRate = 5.0f;
        b.forest = 1.0f; b.open = 0.2f; b.wet = 0.5f; b.weight = 0.5f; b.exotic = true; b.value = 120;
    }
    {
        BirdInfo& b = at(BirdKind::Flamingo);
        b.name = "American flamingo";
        b.size = 0.55f;
        b.body = b.belly = b.head = b.wing = b.tail = vec3(0.95f, 0.45f, 0.45f); b.wingTip = vec3(0.06f);
        b.beakColour = vec3(0.1f); b.legColour = vec3(0.92f, 0.45f, 0.48f);
        b.beak = Beak::Bent; b.beakLength = 0.12f; b.neck = 0.55f; b.legLength = 0.75f;
        b.span = 0.8f; b.chord = 0.22f; b.flockMin = 6; b.flockMax = 18; b.cruise = 12.0f; b.flapRate = 3.0f;
        b.wader = true; b.water = true; b.forest = 0.0f; b.open = 0.6f; b.wet = 1.0f; b.weight = 0.6f; b.exotic = true; b.value = 60;
    }
    {
        BirdInfo& b = at(BirdKind::Pelican);
        b.name = "Brown pelican";
        b.size = 0.8f;
        b.body = b.wing = b.belly = vec3(0.4f, 0.37f, 0.33f); b.head = vec3(0.95f, 0.92f, 0.8f);
        b.wingTip = vec3(0.12f); b.tail = vec3(0.35f, 0.32f, 0.3f); b.beakColour = vec3(0.6f, 0.5f, 0.4f); b.legColour = vec3(0.2f);
        b.beak = Beak::Pouch; b.beakLength = 0.32f; b.neck = 0.25f; b.legLength = 0.12f; b.span = 1.05f; b.chord = 0.3f;
        b.flockMin = 3; b.flockMax = 8; b.cruise = 11.0f; b.flapRate = 2.0f;
        b.water = true; b.forest = 0.0f; b.open = 0.4f; b.wet = 1.0f; b.weight = 0.5f; b.exotic = true; b.value = 40;
    }
    {
        BirdInfo& b = at(BirdKind::Condor);
        b.name = "Andean condor";
        b.legLength = 0.15f; // perching legs (W9: shown up close)
        b.size = 1.0f;
        b.body = b.belly = b.tail = vec3(0.06f); b.head = vec3(0.55f, 0.35f, 0.3f);
        b.wing = vec3(0.08f); b.wingTip = vec3(0.85f, 0.85f, 0.82f); b.beakColour = vec3(0.75f, 0.7f, 0.6f); b.legColour = vec3(0.5f);
        b.beak = Beak::Hook; b.beakLength = 0.06f; b.neck = 0.1f; b.span = 1.55f; b.chord = 0.45f;
        b.cruise = 9.0f; b.flapRate = 1.2f; b.soars = true;
        b.open = 0.5f; b.mountains = 1.0f; b.weight = 0.4f; b.exotic = true; b.value = 300; b.protectedBird = true;
    }
    {
        BirdInfo& b = at(BirdKind::Peafowl);
        b.name = "Indian peafowl";
        b.size = 0.6f;
        b.body = b.belly = b.head = vec3(0.08f, 0.25f, 0.65f); b.wing = vec3(0.6f, 0.5f, 0.35f); b.wingTip = vec3(0.55f, 0.35f, 0.2f);
        b.tail = vec3(0.15f, 0.45f, 0.25f); b.beakColour = vec3(0.7f, 0.65f, 0.55f); b.legColour = vec3(0.5f, 0.45f, 0.4f);
        b.beakLength = 0.03f; b.neck = 0.22f; b.legLength = 0.4f; b.tailLength = 1.1f; b.crest = true; b.fanTail = true;
        b.span = 0.6f; b.chord = 0.28f; b.flockMin = 2; b.flockMax = 6; b.cruise = 10.0f; b.flapRate = 6.0f;
        b.ground = true; b.forest = 0.8f; b.open = 0.5f; b.weight = 0.5f; b.exotic = true; b.value = 90; b.food = true;
    }
    {
        BirdInfo& b = at(BirdKind::Ostrich);
        b.name = "Ostrich";
        b.size = 1.2f;
        b.body = b.belly = b.wing = vec3(0.07f); b.head = vec3(0.6f, 0.55f, 0.5f); b.wingTip = b.tail = vec3(0.93f, 0.92f, 0.9f);
        b.beakColour = vec3(0.75f, 0.65f, 0.55f); b.legColour = vec3(0.75f, 0.62f, 0.55f);
        b.beak = Beak::Flat; b.beakLength = 0.07f; b.neck = 0.9f; b.legLength = 1.15f; b.tailLength = 0.25f;
        b.span = 0.55f; b.chord = 0.3f; b.flockMin = 3; b.flockMax = 7; b.cruise = 17.0f; b.flapRate = 0.0f;
        b.ground = true; b.flightless = true; b.forest = 0.0f; b.open = 1.0f; b.weight = 0.6f; b.exotic = true;
        b.value = 160; b.food = true;
    }
    // W9: songbirds round the woods' edges and yards (all protected: the Migratory Bird
    // Treaty Act covers them, as it does every native bird here but game birds), and the
    // birds that fish.
    {
        BirdInfo& b = at(BirdKind::Robin);
        b.name = "American robin";
        b.size = 0.24f;
        b.body = b.wing = vec3(0.36f, 0.33f, 0.3f); b.belly = vec3(0.78f, 0.4f, 0.16f); b.head = vec3(0.1f, 0.1f, 0.1f);
        b.wingTip = vec3(0.24f, 0.23f, 0.22f); b.tail = vec3(0.14f, 0.14f, 0.14f);
        b.beakColour = vec3(0.92f, 0.75f, 0.2f); b.legColour = vec3(0.4f, 0.33f, 0.28f);
        b.beakLength = 0.018f; b.neck = 0.012f; b.legLength = 0.035f; b.tailLength = 0.1f; b.span = 0.17f; b.chord = 0.07f;
        b.flockMin = 1; b.flockMax = 5; b.cruise = 10.0f; b.flapRate = 12.0f; b.ground = true;
        b.forest = 0.5f; b.open = 1.0f; b.wet = 0.2f; b.weight = 0.9f; b.value = 0; b.protectedBird = true;
    }
    {
        BirdInfo& b = at(BirdKind::BlueJay);
        b.name = "Blue jay";
        b.size = 0.27f;
        b.body = b.head = vec3(0.42f, 0.55f, 0.82f); b.belly = vec3(0.9f, 0.9f, 0.92f); b.wing = vec3(0.3f, 0.48f, 0.85f);
        b.wingTip = vec3(0.2f, 0.36f, 0.78f); b.tail = vec3(0.28f, 0.45f, 0.82f);
        b.beakColour = vec3(0.05f); b.legColour = vec3(0.1f);
        b.beakLength = 0.024f; b.neck = 0.012f; b.legLength = 0.035f; b.tailLength = 0.12f; b.crest = true; b.span = 0.2f; b.chord = 0.08f;
        b.flockMin = 1; b.flockMax = 4; b.cruise = 9.0f; b.flapRate = 9.0f;
        b.forest = 1.0f; b.open = 0.3f; b.weight = 0.6f; b.value = 0; b.protectedBird = true;
    }
    {
        BirdInfo& b = at(BirdKind::Chickadee);
        b.name = "Black-capped chickadee";
        b.size = 0.13f;
        b.body = b.wing = vec3(0.55f, 0.55f, 0.53f); b.belly = vec3(0.92f, 0.88f, 0.8f); b.head = vec3(0.04f);
        b.wingTip = vec3(0.38f, 0.38f, 0.37f); b.tail = vec3(0.42f, 0.42f, 0.41f);
        b.beakColour = vec3(0.05f); b.legColour = vec3(0.3f, 0.32f, 0.36f);
        b.beakLength = 0.008f; b.neck = 0.006f; b.legLength = 0.018f; b.tailLength = 0.065f; b.span = 0.1f; b.chord = 0.045f;
        b.flockMin = 3; b.flockMax = 9; b.cruise = 7.0f; b.flapRate = 18.0f;
        b.forest = 1.0f; b.open = 0.2f; b.weight = 0.8f; b.value = 0; b.protectedBird = true;
    }
    {
        BirdInfo& b = at(BirdKind::Blackbird);
        b.name = "Red-winged blackbird";
        b.size = 0.22f;
        b.body = b.belly = b.head = b.wing = b.wingTip = b.tail = vec3(0.03f, 0.03f, 0.035f);
        b.beakColour = vec3(0.04f); b.legColour = vec3(0.08f);
        b.beakLength = 0.02f; b.neck = 0.01f; b.legLength = 0.03f; b.tailLength = 0.09f; b.span = 0.18f; b.chord = 0.07f;
        b.flockMin = 4; b.flockMax = 20; b.cruise = 11.0f; b.flapRate = 13.0f;
        b.forest = 0.1f; b.open = 0.8f; b.wet = 1.2f; b.weight = 0.8f; b.value = 0; b.protectedBird = true;
    }
    {
        BirdInfo& b = at(BirdKind::Loon);
        b.name = "Common loon";
        b.size = 0.8f;
        b.body = b.wing = vec3(0.04f, 0.045f, 0.05f); b.belly = vec3(0.95f, 0.95f, 0.94f); b.head = vec3(0.03f, 0.06f, 0.05f);
        b.wingTip = vec3(0.05f); b.tail = vec3(0.05f);
        b.beakColour = vec3(0.05f); b.legColour = vec3(0.08f);
        b.beak = Beak::Spear; b.beakLength = 0.08f; b.neck = 0.14f; b.legLength = 0.08f; b.tailLength = 0.06f; b.span = 0.62f; b.chord = 0.18f;
        b.flockMin = 1; b.flockMax = 2; b.cruise = 18.0f; b.flapRate = 4.5f; b.water = true;
        b.forest = 0.0f; b.open = 0.3f; b.wet = 1.0f; b.weight = 0.35f; b.value = 0; b.protectedBird = true;
    }
    {
        BirdInfo& b = at(BirdKind::Egret);
        b.name = "Great egret";
        b.size = 0.5f;
        b.body = b.belly = b.head = b.wing = b.wingTip = b.tail = vec3(0.97f, 0.97f, 0.95f);
        b.beakColour = vec3(0.95f, 0.78f, 0.15f); b.legColour = vec3(0.05f);
        b.beak = Beak::Spear; b.beakLength = 0.11f; b.neck = 0.45f; b.legLength = 0.52f; b.span = 0.8f; b.chord = 0.27f;
        b.flockMin = 1; b.flockMax = 3; b.cruise = 9.0f; b.flapRate = 2.2f; b.wader = true; b.water = true;
        b.forest = 0.1f; b.open = 0.5f; b.wet = 1.0f; b.weight = 0.4f; b.value = 0; b.protectedBird = true;
    }
    {
        BirdInfo& b = at(BirdKind::Cormorant);
        b.name = "Double-crested cormorant";
        b.size = 0.7f;
        b.body = b.belly = b.wing = b.tail = vec3(0.06f, 0.06f, 0.05f); b.head = vec3(0.05f);
        b.wingTip = vec3(0.04f); b.beakColour = vec3(0.3f, 0.27f, 0.22f); b.legColour = vec3(0.05f);
        b.beak = Beak::Hook; b.beakLength = 0.06f; b.neck = 0.18f; b.legLength = 0.07f; b.tailLength = 0.15f; b.span = 0.6f; b.chord = 0.2f;
        b.flockMin = 2; b.flockMax = 9; b.cruise = 14.0f; b.flapRate = 4.0f; b.water = true;
        b.forest = 0.0f; b.open = 0.4f; b.wet = 1.0f; b.weight = 0.5f; b.value = 0; b.protectedBird = true;
    }
    {
        BirdInfo& b = at(BirdKind::Osprey);
        b.name = "Osprey";
        b.size = 0.56f;
        b.body = b.wing = vec3(0.26f, 0.19f, 0.13f); b.belly = vec3(0.94f, 0.93f, 0.9f); b.head = vec3(0.94f, 0.93f, 0.9f);
        b.wingTip = vec3(0.16f, 0.12f, 0.08f); b.tail = vec3(0.32f, 0.25f, 0.18f);
        b.beakColour = vec3(0.08f); b.legColour = vec3(0.72f, 0.75f, 0.78f);
        b.beak = Beak::Hook; b.beakLength = 0.04f; b.neck = 0.05f; b.legLength = 0.08f; b.span = 0.8f; b.chord = 0.24f;
        b.flockMin = 1; b.flockMax = 1; b.cruise = 11.0f; b.flapRate = 2.6f; b.soars = true;
        b.forest = 0.2f; b.open = 0.5f; b.wet = 1.3f; b.weight = 0.35f; b.value = 0; b.protectedBird = true;
    }
    {
        BirdInfo& b = at(BirdKind::Kingfisher);
        b.name = "Belted kingfisher";
        b.size = 0.3f;
        b.body = b.head = b.wing = vec3(0.36f, 0.48f, 0.6f); b.belly = vec3(0.94f, 0.94f, 0.92f);
        b.wingTip = vec3(0.12f, 0.15f, 0.2f); b.tail = vec3(0.3f, 0.4f, 0.5f);
        b.beakColour = vec3(0.08f); b.legColour = vec3(0.25f);
        b.beak = Beak::Spear; b.beakLength = 0.06f; b.neck = 0.015f; b.legLength = 0.015f; b.tailLength = 0.08f; b.crest = true;
        b.span = 0.25f; b.chord = 0.09f;
        b.flockMin = 1; b.flockMax = 1; b.cruise = 12.0f; b.flapRate = 10.0f;
        b.forest = 0.4f; b.open = 0.3f; b.wet = 1.4f; b.weight = 0.35f; b.value = 0; b.protectedBird = true;
    }
    for (int k = 0; k < kBirdKindCount; ++k)
        t[size_t(k)].kind = BirdKind(k);
    return t;
}

std::array<SnakeInfo, kSnakeKindCount> buildSnakes()
{
    std::array<SnakeInfo, kSnakeKindCount> t{};
    auto at = [&](SnakeKind k) -> SnakeInfo& { return t[size_t(k)]; };
    {
        SnakeInfo& s = at(SnakeKind::TimberRattler);
        s.name = "Timber rattlesnake";
        s.length = 1.2f; s.girth = 0.035f;
        s.base = vec3(0.55f, 0.47f, 0.33f); s.mark = vec3(0.08f, 0.07f, 0.06f); s.belly = vec3(0.75f, 0.7f, 0.55f); s.head = vec3(0.5f, 0.43f, 0.3f);
        s.marks = SnakeMarks::Bands; s.speed = 1.0f; s.venomous = true; s.bite = 12.0f; s.venom = 25.0f; s.rattle = true;
        s.forest = 0.8f; s.open = 0.4f; s.mountains = 0.8f; s.weight = 0.8f; s.value = 35;
    }
    {
        SnakeInfo& s = at(SnakeKind::Copperhead);
        s.name = "Copperhead";
        s.length = 0.8f; s.girth = 0.025f;
        s.base = vec3(0.68f, 0.45f, 0.3f); s.mark = vec3(0.45f, 0.22f, 0.12f); s.belly = vec3(0.8f, 0.7f, 0.6f); s.head = vec3(0.72f, 0.42f, 0.22f);
        s.marks = SnakeMarks::Hourglass; s.speed = 0.9f; s.venomous = true; s.bite = 8.0f; s.venom = 12.0f;
        s.forest = 1.0f; s.open = 0.3f; s.wet = 0.4f; s.weight = 0.7f; s.value = 20;
    }
    {
        SnakeInfo& s = at(SnakeKind::Cottonmouth);
        s.name = "Cottonmouth";
        s.length = 1.0f; s.girth = 0.035f;
        s.base = vec3(0.22f, 0.2f, 0.16f); s.mark = vec3(0.1f, 0.09f, 0.07f); s.belly = vec3(0.4f, 0.36f, 0.3f); s.head = vec3(0.2f, 0.18f, 0.15f);
        s.marks = SnakeMarks::Bands; s.speed = 1.0f; s.venomous = true; s.bite = 10.0f; s.venom = 20.0f;
        s.forest = 0.4f; s.open = 0.2f; s.wet = 1.0f; s.weight = 0.6f; s.value = 25;
    }
    {
        SnakeInfo& s = at(SnakeKind::RatSnake);
        s.name = "Black rat snake";
        s.length = 1.5f; s.girth = 0.028f;
        s.base = vec3(0.06f, 0.06f, 0.06f); s.mark = vec3(0.12f, 0.11f, 0.1f); s.belly = vec3(0.85f, 0.85f, 0.8f); s.head = vec3(0.06f);
        s.marks = SnakeMarks::Plain; s.speed = 1.4f; s.bite = 2.0f;
        s.forest = 1.0f; s.open = 0.6f; s.weight = 1.0f; s.value = 8;
    }
    {
        SnakeInfo& s = at(SnakeKind::Python);
        s.name = "Burmese python";
        s.length = 4.2f; s.girth = 0.1f;
        s.base = vec3(0.62f, 0.52f, 0.34f); s.mark = vec3(0.3f, 0.22f, 0.12f); s.belly = vec3(0.85f, 0.8f, 0.65f); s.head = vec3(0.4f, 0.3f, 0.18f);
        s.marks = SnakeMarks::Blotches; s.speed = 0.8f; s.bite = 20.0f; s.constrictor = true;
        s.forest = 0.8f; s.open = 0.2f; s.wet = 1.0f; s.weight = 0.6f; s.exotic = true; s.value = 300;
    }
    {
        SnakeInfo& s = at(SnakeKind::Cobra);
        s.name = "King cobra";
        s.length = 3.2f; s.girth = 0.05f;
        s.base = vec3(0.35f, 0.32f, 0.2f); s.mark = vec3(0.75f, 0.7f, 0.5f); s.belly = vec3(0.85f, 0.8f, 0.6f); s.head = vec3(0.32f, 0.3f, 0.2f);
        s.marks = SnakeMarks::Saddles; s.speed = 1.5f; s.venomous = true; s.bite = 18.0f; s.venom = 60.0f; s.hood = true;
        s.forest = 1.0f; s.open = 0.3f; s.wet = 0.5f; s.weight = 0.5f; s.exotic = true; s.value = 400;
    }
    return t;
}

} // namespace

const BirdInfo& birdInfo(BirdKind kind)
{
    static const std::array<BirdInfo, kBirdKindCount> t = buildBirds();
    return t[size_t(std::clamp(int(kind), 0, kBirdKindCount - 1))];
}

const SnakeInfo& snakeInfo(SnakeKind kind)
{
    static const std::array<SnakeInfo, kSnakeKindCount> t = buildSnakes();
    return t[size_t(std::clamp(int(kind), 0, kSnakeKindCount - 1))];
}

} // namespace sandbox::wildlife
