#include "Species.h"

#include <algorithm>

namespace sandbox::wildlife {

namespace {

using glm::vec3;

// The table is filled by small helpers so every entry reads the same way.
struct Body {
    float shoulder, length, width, depth, neck, neckAngle, head, tail, leg, maleScale, mass, stocky;
};
struct Moves {
    float walk, trot, run, stride;
    Gait gait;
};
struct Senses {
    float sight, hearing, smell, health;
};
struct Habitat {
    float forest, open, mountains, water;
    int groupMin, groupMax;
    float weight;
};
struct Game {
    int pelt, meat, gameClass;
};

SpeciesInfo make(const char* name, const char* plural, const char* pelt, Temperament t, Body b, Coat c, Moves m, Senses s,
                 Habitat h, Game g)
{
    SpeciesInfo i;
    i.name = name;
    i.plural = plural;
    i.peltName = pelt;
    i.temperament = t;
    i.shoulderHeight = b.shoulder;
    i.bodyLength = b.length;
    i.bodyWidth = b.width;
    i.bodyDepth = b.depth;
    i.neckLength = b.neck;
    i.neckAngle = b.neckAngle;
    i.headLength = b.head;
    i.tailLength = b.tail;
    i.legThickness = b.leg;
    i.maleScale = b.maleScale;
    i.massKg = b.mass;
    i.stocky = b.stocky;
    i.coat = c;
    i.walkSpeed = m.walk;
    i.trotSpeed = m.trot;
    i.runSpeed = m.run;
    i.stride = m.stride;
    i.runGait = m.gait;
    i.sight = s.sight;
    i.hearing = s.hearing;
    i.smell = s.smell;
    i.health = s.health;
    i.likesForest = h.forest;
    i.likesOpen = h.open;
    i.likesMountains = h.mountains;
    i.likesWater = h.water;
    i.groupMin = h.groupMin;
    i.groupMax = h.groupMax;
    i.spawnWeight = h.weight;
    i.peltValue = g.pelt;
    i.meatValue = g.meat;
    i.gameClass = g.gameClass;
    return i;
}

// A coat from three body tones plus face, legs and tail.
Coat coat(vec3 back, vec3 side, vec3 belly, vec3 muzzle, vec3 legs, vec3 tailTop, vec3 tailUnder, float speckle)
{
    return {back, side, belly, muzzle, legs, tailTop, tailUnder, speckle};
}

const vec3 kBlackHorn(0.08f, 0.07f, 0.06f);
const vec3 kIvory(0.9f, 0.86f, 0.74f);

std::array<SpeciesInfo, kSpeciesCount> buildTable()
{
    std::array<SpeciesInfo, kSpeciesCount> t{};
    using T = Temperament;
    auto at = [&](SpeciesId id) -> SpeciesInfo& { return t[size_t(id)]; };

    // ---- The original eight ----
    {
        SpeciesInfo& s = at(SpeciesId::Whitetail) = make("Whitetail deer", "whitetails", "Whitetail hide", T::Prey,
            {0.95f, 1.05f, 0.30f, 0.42f, 0.40f, 0.70f, 0.30f, 0.22f, 0.07f, 1.12f, 68.0f, 0.0f},
            coat(vec3(0.40f, 0.29f, 0.19f), vec3(0.55f, 0.40f, 0.26f), vec3(0.88f, 0.84f, 0.78f), vec3(0.22f, 0.18f, 0.15f),
                 vec3(0.50f, 0.38f, 0.27f), vec3(0.42f, 0.30f, 0.19f), vec3(0.96f, 0.95f, 0.93f), 0.07f),
            {1.3f, 4.0f, 13.0f, 1.4f, Gait::Gallop}, {70.0f, 45.0f, 140.0f, 90.0f}, {0.8f, 0.6f, 0.35f, 0.3f, 1, 4, 1.0f},
            {45, 30, 1});
        s.horns = Horns::Antlers;
        s.tail = TailKind::Flag;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Elk) = make("Elk", "elk", "Elk hide", T::Prey,
            {1.45f, 1.55f, 0.48f, 0.66f, 0.68f, 0.62f, 0.50f, 0.12f, 0.10f, 1.12f, 300.0f, 0.1f},
            coat(vec3(0.36f, 0.26f, 0.17f), vec3(0.62f, 0.50f, 0.36f), vec3(0.28f, 0.20f, 0.14f), vec3(0.20f, 0.15f, 0.11f),
                 vec3(0.24f, 0.17f, 0.12f), vec3(0.80f, 0.70f, 0.54f), vec3(0.80f, 0.70f, 0.54f), 0.06f),
            {1.5f, 4.5f, 14.0f, 1.9f, Gait::Gallop}, {80.0f, 55.0f, 170.0f, 220.0f}, {0.4f, 0.8f, 0.95f, 0.4f, 3, 7, 0.55f},
            {110, 70, 2});
        s.horns = Horns::Antlers;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Wolf) = make("Gray wolf", "wolves", "Wolf pelt", T::Predator,
            {0.80f, 0.95f, 0.26f, 0.36f, 0.30f, 0.45f, 0.27f, 0.46f, 0.065f, 1.08f, 45.0f, 0.3f},
            coat(vec3(0.30f, 0.29f, 0.27f), vec3(0.55f, 0.52f, 0.47f), vec3(0.82f, 0.79f, 0.72f), vec3(0.78f, 0.75f, 0.68f),
                 vec3(0.62f, 0.58f, 0.52f), vec3(0.33f, 0.31f, 0.29f), vec3(0.72f, 0.68f, 0.62f), 0.1f),
            {1.4f, 3.6f, 15.0f, 1.3f, Gait::Gallop}, {80.0f, 70.0f, 200.0f, 80.0f}, {0.7f, 0.3f, 0.95f, 0.2f, 3, 5, 0.3f},
            {85, 10, 1});
        s.canid = true;
        s.ears = Ears::Pointed;
        s.tail = TailKind::Bushy;
        s.feet = Feet::Paw;
        s.aggression = 0.3f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Coyote) = make("Coyote", "coyotes", "Coyote pelt", T::Skittish,
            {0.58f, 0.75f, 0.20f, 0.28f, 0.24f, 0.45f, 0.22f, 0.36f, 0.05f, 1.05f, 14.0f, 0.2f},
            coat(vec3(0.42f, 0.36f, 0.29f), vec3(0.68f, 0.56f, 0.42f), vec3(0.86f, 0.81f, 0.71f), vec3(0.70f, 0.55f, 0.40f),
                 vec3(0.66f, 0.53f, 0.39f), vec3(0.38f, 0.32f, 0.26f), vec3(0.72f, 0.62f, 0.50f), 0.1f),
            {1.3f, 3.2f, 14.0f, 1.1f, Gait::Gallop}, {70.0f, 60.0f, 160.0f, 45.0f}, {0.5f, 0.8f, 0.3f, 0.3f, 1, 2, 0.6f},
            {25, 5, 1});
        s.canid = true;
        s.ears = Ears::Pointed;
        s.tail = TailKind::Bushy;
        s.feet = Feet::Paw;
    }
    {
        SpeciesInfo& s = at(SpeciesId::BlackBear) = make("Black bear", "black bears", "Black bear pelt", T::Defensive,
            {0.90f, 1.15f, 0.50f, 0.60f, 0.30f, 0.22f, 0.33f, 0.10f, 0.12f, 1.15f, 140.0f, 1.0f},
            coat(vec3(0.055f, 0.05f, 0.045f), vec3(0.075f, 0.068f, 0.062f), vec3(0.09f, 0.08f, 0.07f), vec3(0.50f, 0.40f, 0.30f),
                 vec3(0.05f, 0.045f, 0.04f), vec3(0.06f, 0.055f, 0.05f), vec3(0.07f, 0.06f, 0.055f), 0.12f),
            {1.2f, 3.0f, 12.0f, 1.2f, Gait::Gallop}, {40.0f, 60.0f, 300.0f, 300.0f}, {0.9f, 0.2f, 0.7f, 0.5f, 1, 1, 0.25f},
            {160, 40, 2});
        s.ears = Ears::Round;
        s.feet = Feet::Paw;
        s.rears = true;
    }
    {
        SpeciesInfo& s = at(SpeciesId::RedFox) = make("Red fox", "foxes", "Red fox pelt", T::Skittish,
            {0.38f, 0.55f, 0.14f, 0.20f, 0.18f, 0.50f, 0.17f, 0.40f, 0.035f, 1.05f, 6.0f, 0.1f},
            coat(vec3(0.60f, 0.26f, 0.09f), vec3(0.76f, 0.36f, 0.13f), vec3(0.93f, 0.90f, 0.85f), vec3(0.95f, 0.92f, 0.88f),
                 vec3(0.12f, 0.08f, 0.06f), vec3(0.66f, 0.29f, 0.11f), vec3(0.78f, 0.40f, 0.16f), 0.07f),
            {1.1f, 3.0f, 12.0f, 0.8f, Gait::Gallop}, {50.0f, 50.0f, 120.0f, 25.0f}, {0.5f, 0.7f, 0.2f, 0.2f, 1, 1, 0.5f},
            {30, 2, 0});
        s.canid = true;
        s.ears = Ears::Pointed;
        s.tail = TailKind::Bushy;
        s.feet = Feet::Paw;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Cottontail) = make("Cottontail", "cottontails", "Rabbit skin", T::Prey,
            {0.18f, 0.27f, 0.12f, 0.14f, 0.07f, 0.6f, 0.10f, 0.05f, 0.03f, 1.0f, 1.3f, 0.2f},
            coat(vec3(0.40f, 0.34f, 0.27f), vec3(0.55f, 0.48f, 0.38f), vec3(0.86f, 0.83f, 0.77f), vec3(0.50f, 0.42f, 0.34f),
                 vec3(0.55f, 0.48f, 0.38f), vec3(0.96f, 0.96f, 0.94f), vec3(0.96f, 0.96f, 0.94f), 0.08f),
            {0.6f, 2.0f, 9.0f, 0.4f, Gait::Bound}, {35.0f, 30.0f, 30.0f, 12.0f}, {0.4f, 0.9f, 0.2f, 0.3f, 1, 2, 1.1f},
            {6, 3, 0});
        s.ears = Ears::Long;
        s.tail = TailKind::Cotton;
        s.feet = Feet::Paw;
        s.muzzleWidth = 0.6f;
        s.muzzleHeight = 0.62f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Boar) = make("Wild boar", "wild boar", "Boar hide", T::Defensive,
            {0.75f, 1.00f, 0.40f, 0.52f, 0.16f, 0.05f, 0.42f, 0.20f, 0.075f, 1.10f, 90.0f, 0.6f},
            coat(vec3(0.13f, 0.11f, 0.09f), vec3(0.22f, 0.18f, 0.15f), vec3(0.25f, 0.20f, 0.17f), vec3(0.30f, 0.24f, 0.20f),
                 vec3(0.11f, 0.09f, 0.08f), vec3(0.13f, 0.11f, 0.09f), vec3(0.18f, 0.15f, 0.12f), 0.14f),
            {1.0f, 3.0f, 11.0f, 1.0f, Gait::Gallop}, {30.0f, 50.0f, 200.0f, 150.0f}, {0.7f, 0.4f, 0.1f, 0.8f, 2, 5, 0.35f},
            {40, 35, 1});
        s.tusks = Tusks::Boar;
        s.hump = true;
        s.tail = TailKind::Thin;
    }

    // ---- Kaskaw's other natives ----
    {
        SpeciesInfo& s = at(SpeciesId::MuleDeer) = make("Mule deer", "mule deer", "Mule deer hide", T::Prey,
            {1.0f, 1.12f, 0.32f, 0.45f, 0.48f, 0.78f, 0.31f, 0.18f, 0.072f, 1.12f, 75.0f, 0.0f},
            coat(vec3(0.40f, 0.35f, 0.30f), vec3(0.54f, 0.47f, 0.40f), vec3(0.86f, 0.83f, 0.77f), vec3(0.18f, 0.16f, 0.14f),
                 vec3(0.50f, 0.43f, 0.36f), vec3(0.92f, 0.9f, 0.86f), vec3(0.92f, 0.9f, 0.86f), 0.07f),
            {1.3f, 4.0f, 12.5f, 1.45f, Gait::Bound}, {75.0f, 60.0f, 140.0f, 95.0f}, {0.4f, 0.7f, 0.8f, 0.2f, 1, 5, 0.55f},
            {50, 32, 1});
        s.horns = Horns::Antlers;
        s.earScale = 1.45f; // the mule ears
        s.tail = TailKind::Thin;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Moose) = make("Moose", "moose", "Moose hide", T::Defensive,
            {1.85f, 1.8f, 0.62f, 0.9f, 0.6f, 0.4f, 0.72f, 0.08f, 0.13f, 1.15f, 430.0f, 0.15f},
            coat(vec3(0.14f, 0.10f, 0.07f), vec3(0.20f, 0.14f, 0.10f), vec3(0.16f, 0.12f, 0.09f), vec3(0.22f, 0.17f, 0.13f),
                 vec3(0.56f, 0.50f, 0.44f), vec3(0.18f, 0.13f, 0.1f), vec3(0.18f, 0.13f, 0.1f), 0.08f),
            {1.4f, 4.5f, 15.0f, 2.0f, Gait::Trot}, {45.0f, 70.0f, 200.0f, 300.0f}, {0.8f, 0.3f, 0.5f, 1.0f, 1, 2, 0.3f},
            {140, 110, 2});
        s.horns = Horns::Palmate;
        s.mane = Mane::Beard; // the bell under its chin
        s.hump = true;
        s.muzzleWidth = 0.62f;
        s.muzzleHeight = 0.72f;
        s.earScale = 1.2f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Pronghorn) = make("Pronghorn", "pronghorn", "Pronghorn hide", T::Prey,
            {0.87f, 0.95f, 0.28f, 0.40f, 0.42f, 0.85f, 0.27f, 0.08f, 0.06f, 1.05f, 50.0f, 0.0f},
            coat(vec3(0.66f, 0.45f, 0.24f), vec3(0.74f, 0.52f, 0.30f), vec3(0.95f, 0.93f, 0.9f), vec3(0.15f, 0.12f, 0.10f),
                 vec3(0.78f, 0.6f, 0.4f), vec3(0.95f, 0.94f, 0.9f), vec3(0.95f, 0.94f, 0.9f), 0.05f),
            {1.4f, 5.0f, 24.0f, 1.3f, Gait::Gallop}, {120.0f, 50.0f, 120.0f, 70.0f}, {0.05f, 1.0f, 0.1f, 0.2f, 4, 9, 0.5f},
            {55, 25, 1});
        s.horns = Horns::Prong;
        s.hornsOnFemales = true;
        s.hornColour = kBlackHorn;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Bison) = make("Bison", "bison", "Bison robe", T::Defensive,
            {1.75f, 1.85f, 0.8f, 1.05f, 0.42f, 0.1f, 0.6f, 0.5f, 0.15f, 1.2f, 700.0f, 0.65f},
            coat(vec3(0.36f, 0.25f, 0.16f), vec3(0.30f, 0.21f, 0.14f), vec3(0.2f, 0.14f, 0.1f), vec3(0.08f, 0.06f, 0.05f),
                 vec3(0.12f, 0.09f, 0.07f), vec3(0.14f, 0.1f, 0.07f), vec3(0.14f, 0.1f, 0.07f), 0.1f),
            {1.2f, 3.5f, 15.0f, 1.9f, Gait::Gallop}, {50.0f, 60.0f, 220.0f, 450.0f}, {0.05f, 1.0f, 0.2f, 0.4f, 4, 12, 0.45f},
            {260, 160, 2});
        s.horns = Horns::Bison;
        s.hornsOnFemales = true;
        s.hornColour = kBlackHorn;
        s.mane = Mane::Shaggy;
        s.hump = true;
        s.tail = TailKind::Tufted;
        s.muzzleWidth = 0.6f;
        s.muzzleHeight = 0.62f;
        s.headDrop = -0.75f;
        s.ears = Ears::Tiny;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Bighorn) = make("Bighorn sheep", "bighorn sheep", "Bighorn hide", T::Prey,
            {0.95f, 1.05f, 0.36f, 0.50f, 0.35f, 0.7f, 0.30f, 0.1f, 0.07f, 1.25f, 90.0f, 0.15f},
            coat(vec3(0.42f, 0.33f, 0.24f), vec3(0.50f, 0.40f, 0.30f), vec3(0.9f, 0.88f, 0.82f), vec3(0.86f, 0.84f, 0.78f),
                 vec3(0.38f, 0.30f, 0.23f), vec3(0.3f, 0.24f, 0.18f), vec3(0.9f, 0.88f, 0.82f), 0.06f),
            {1.1f, 3.5f, 13.0f, 1.2f, Gait::Bound}, {90.0f, 50.0f, 120.0f, 110.0f}, {0.1f, 0.6f, 1.0f, 0.1f, 3, 8, 0.45f},
            {90, 40, 2});
        s.horns = Horns::Curl;
        s.hornsOnFemales = true;
        s.hornColour = vec3(0.6f, 0.52f, 0.4f);
        s.ears = Ears::Tiny;
    }
    {
        SpeciesInfo& s = at(SpeciesId::MountainGoat) = make("Mountain goat", "mountain goats", "Goat hide", T::Prey,
            {0.95f, 1.05f, 0.38f, 0.55f, 0.3f, 0.7f, 0.30f, 0.1f, 0.08f, 1.15f, 80.0f, 0.3f},
            coat(vec3(0.93f, 0.92f, 0.87f), vec3(0.92f, 0.91f, 0.86f), vec3(0.88f, 0.86f, 0.8f), vec3(0.9f, 0.89f, 0.84f),
                 vec3(0.9f, 0.89f, 0.84f), vec3(0.92f, 0.91f, 0.86f), vec3(0.92f, 0.91f, 0.86f), 0.04f),
            {1.0f, 3.0f, 10.0f, 1.1f, Gait::Bound}, {80.0f, 50.0f, 120.0f, 110.0f}, {0.1f, 0.4f, 1.0f, 0.0f, 2, 6, 0.4f},
            {95, 35, 2});
        s.horns = Horns::Spike;
        s.hornsOnFemales = true;
        s.hornColour = kBlackHorn;
        s.mane = Mane::Beard;
        s.ears = Ears::Upright;
        s.earScale = 0.7f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Grizzly) = make("Grizzly bear", "grizzlies", "Grizzly pelt", T::Defensive,
            {1.1f, 1.35f, 0.62f, 0.74f, 0.35f, 0.22f, 0.40f, 0.10f, 0.14f, 1.2f, 300.0f, 1.0f},
            coat(vec3(0.34f, 0.24f, 0.15f), vec3(0.40f, 0.29f, 0.19f), vec3(0.26f, 0.19f, 0.13f), vec3(0.42f, 0.32f, 0.22f),
                 vec3(0.16f, 0.12f, 0.09f), vec3(0.3f, 0.22f, 0.15f), vec3(0.3f, 0.22f, 0.15f), 0.18f),
            {1.3f, 3.2f, 15.0f, 1.4f, Gait::Gallop}, {45.0f, 65.0f, 350.0f, 500.0f}, {0.6f, 0.5f, 1.0f, 0.6f, 1, 1, 0.12f},
            {320, 60, 2});
        s.ears = Ears::Round;
        s.feet = Feet::Paw;
        s.hump = true;
        s.rears = true;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Cougar) = make("Cougar", "cougars", "Cougar pelt", T::Predator,
            {0.7f, 1.05f, 0.26f, 0.36f, 0.25f, 0.5f, 0.22f, 0.75f, 0.065f, 1.15f, 60.0f, 0.35f},
            coat(vec3(0.58f, 0.43f, 0.29f), vec3(0.66f, 0.50f, 0.35f), vec3(0.9f, 0.86f, 0.78f), vec3(0.86f, 0.82f, 0.74f),
                 vec3(0.62f, 0.47f, 0.33f), vec3(0.6f, 0.45f, 0.3f), vec3(0.75f, 0.62f, 0.48f), 0.05f),
            {1.1f, 3.5f, 18.0f, 1.2f, Gait::Bound}, {90.0f, 80.0f, 150.0f, 120.0f}, {0.8f, 0.2f, 0.9f, 0.2f, 1, 1, 0.14f},
            {150, 10, 2});
        s.feline = true;
        s.ears = Ears::Round;
        s.tail = TailKind::Long;
        s.feet = Feet::Paw;
        s.aggression = 0.55f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Bobcat) = make("Bobcat", "bobcats", "Bobcat pelt", T::Skittish,
            {0.5f, 0.62f, 0.18f, 0.26f, 0.17f, 0.5f, 0.15f, 0.1f, 0.045f, 1.1f, 10.0f, 0.3f},
            coat(vec3(0.52f, 0.40f, 0.29f), vec3(0.64f, 0.50f, 0.37f), vec3(0.92f, 0.9f, 0.85f), vec3(0.85f, 0.8f, 0.72f),
                 vec3(0.6f, 0.47f, 0.35f), vec3(0.5f, 0.38f, 0.27f), vec3(0.9f, 0.88f, 0.84f), 0.08f),
            {1.0f, 3.0f, 13.0f, 0.8f, Gait::Bound}, {60.0f, 60.0f, 90.0f, 30.0f}, {0.8f, 0.4f, 0.4f, 0.2f, 1, 1, 0.4f},
            {60, 2, 0});
        s.feline = true;
        s.ears = Ears::Tufted;
        s.feet = Feet::Paw;
        s.pattern = Pattern::Spots;
        s.mark = vec3(0.2f, 0.14f, 0.1f);
        s.patternScale = 0.5f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Lynx) = make("Canada lynx", "lynx", "Lynx pelt", T::Skittish,
            {0.6f, 0.68f, 0.2f, 0.28f, 0.18f, 0.5f, 0.16f, 0.1f, 0.055f, 1.1f, 14.0f, 0.35f},
            coat(vec3(0.52f, 0.49f, 0.44f), vec3(0.64f, 0.6f, 0.54f), vec3(0.88f, 0.86f, 0.82f), vec3(0.82f, 0.8f, 0.76f),
                 vec3(0.6f, 0.57f, 0.52f), vec3(0.08f, 0.07f, 0.06f), vec3(0.08f, 0.07f, 0.06f), 0.12f),
            {1.0f, 3.0f, 13.0f, 0.85f, Gait::Bound}, {70.0f, 70.0f, 90.0f, 35.0f}, {0.9f, 0.2f, 0.9f, 0.1f, 1, 1, 0.22f},
            {120, 2, 0});
        s.feline = true;
        s.ears = Ears::Tufted;
        s.earScale = 1.3f;
        s.feet = Feet::Paw;
    }
    {
        SpeciesInfo& s = at(SpeciesId::GrayFox) = make("Gray fox", "gray foxes", "Gray fox pelt", T::Skittish,
            {0.36f, 0.55f, 0.14f, 0.2f, 0.18f, 0.5f, 0.17f, 0.36f, 0.035f, 1.05f, 5.0f, 0.1f},
            coat(vec3(0.38f, 0.37f, 0.36f), vec3(0.58f, 0.4f, 0.26f), vec3(0.92f, 0.9f, 0.86f), vec3(0.9f, 0.88f, 0.84f),
                 vec3(0.56f, 0.38f, 0.24f), vec3(0.32f, 0.31f, 0.3f), vec3(0.55f, 0.4f, 0.28f), 0.1f),
            {1.1f, 3.0f, 12.0f, 0.8f, Gait::Gallop}, {50.0f, 55.0f, 120.0f, 22.0f}, {0.8f, 0.4f, 0.3f, 0.2f, 1, 1, 0.45f},
            {28, 2, 0});
        s.canid = true;
        s.ears = Ears::Pointed;
        s.tail = TailKind::Bushy;
        s.feet = Feet::Paw;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Raccoon) = make("Raccoon", "raccoons", "Raccoon pelt", T::Skittish,
            {0.3f, 0.5f, 0.22f, 0.25f, 0.12f, 0.4f, 0.15f, 0.3f, 0.04f, 1.05f, 8.0f, 0.65f},
            coat(vec3(0.36f, 0.35f, 0.33f), vec3(0.52f, 0.5f, 0.47f), vec3(0.62f, 0.6f, 0.56f), vec3(0.9f, 0.89f, 0.86f),
                 vec3(0.2f, 0.19f, 0.18f), vec3(0.56f, 0.54f, 0.5f), vec3(0.56f, 0.54f, 0.5f), 0.12f),
            {0.8f, 2.0f, 6.0f, 0.5f, Gait::Bound}, {30.0f, 40.0f, 90.0f, 25.0f}, {0.8f, 0.3f, 0.1f, 0.9f, 1, 3, 0.7f},
            {18, 2, 0});
        s.ears = Ears::Round;
        s.tail = TailKind::Bushy;
        s.feet = Feet::Paw;
        s.pattern = Pattern::Mask;
        s.mark = vec3(0.06f, 0.055f, 0.05f);
        s.backSlope = 1.1f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Opossum) = make("Opossum", "opossums", "Possum skin", T::Prey,
            {0.22f, 0.45f, 0.16f, 0.18f, 0.1f, 0.3f, 0.15f, 0.35f, 0.03f, 1.0f, 4.0f, 0.5f},
            coat(vec3(0.42f, 0.41f, 0.4f), vec3(0.62f, 0.61f, 0.59f), vec3(0.75f, 0.74f, 0.72f), vec3(0.95f, 0.94f, 0.92f),
                 vec3(0.1f, 0.1f, 0.1f), vec3(0.85f, 0.7f, 0.68f), vec3(0.85f, 0.7f, 0.68f), 0.15f),
            {0.6f, 1.4f, 3.5f, 0.4f, Gait::Trot}, {20.0f, 30.0f, 60.0f, 15.0f}, {0.8f, 0.4f, 0.1f, 0.4f, 1, 1, 0.6f},
            {5, 1, 0});
        s.canid = true; // a long pointed snout
        s.ears = Ears::Round;
        s.tail = TailKind::Thin;
        s.feet = Feet::Paw;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Skunk) = make("Striped skunk", "skunks", "Skunk pelt", T::Defensive,
            {0.2f, 0.4f, 0.17f, 0.18f, 0.08f, 0.3f, 0.12f, 0.35f, 0.03f, 1.0f, 3.0f, 0.6f},
            coat(vec3(0.04f, 0.04f, 0.04f), vec3(0.05f, 0.05f, 0.05f), vec3(0.06f, 0.06f, 0.06f), vec3(0.06f, 0.06f, 0.06f),
                 vec3(0.04f, 0.04f, 0.04f), vec3(0.92f, 0.92f, 0.9f), vec3(0.06f, 0.06f, 0.06f), 0.06f),
            {0.6f, 1.2f, 3.0f, 0.35f, Gait::Trot}, {15.0f, 30.0f, 60.0f, 12.0f}, {0.6f, 0.6f, 0.1f, 0.3f, 1, 1, 0.5f},
            {8, 0, 0});
        s.ears = Ears::Round;
        s.tail = TailKind::Bushy;
        s.feet = Feet::Paw;
        s.pattern = Pattern::SkunkStripe;
        s.mark = vec3(0.93f, 0.93f, 0.9f);
        s.backSlope = 1.15f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Porcupine) = make("Porcupine", "porcupines", "Quilled hide", T::Defensive,
            {0.3f, 0.55f, 0.28f, 0.3f, 0.08f, 0.2f, 0.14f, 0.2f, 0.045f, 1.0f, 10.0f, 0.8f},
            coat(vec3(0.16f, 0.13f, 0.1f), vec3(0.2f, 0.17f, 0.13f), vec3(0.12f, 0.1f, 0.08f), vec3(0.1f, 0.08f, 0.07f),
                 vec3(0.08f, 0.07f, 0.06f), vec3(0.2f, 0.17f, 0.13f), vec3(0.12f, 0.1f, 0.08f), 0.15f),
            {0.4f, 0.8f, 1.6f, 0.3f, Gait::Trot}, {15.0f, 25.0f, 50.0f, 20.0f}, {1.0f, 0.2f, 0.4f, 0.2f, 1, 1, 0.45f},
            {14, 3, 0});
        s.quills = true;
        s.ears = Ears::Tiny;
        s.feet = Feet::Paw;
        s.backSlope = 1.2f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Beaver) = make("Beaver", "beavers", "Beaver pelt", T::Prey,
            {0.3f, 0.62f, 0.3f, 0.3f, 0.08f, 0.2f, 0.16f, 0.3f, 0.045f, 1.0f, 20.0f, 0.8f},
            coat(vec3(0.30f, 0.19f, 0.11f), vec3(0.36f, 0.24f, 0.14f), vec3(0.42f, 0.3f, 0.2f), vec3(0.22f, 0.14f, 0.09f),
                 vec3(0.15f, 0.1f, 0.07f), vec3(0.12f, 0.11f, 0.1f), vec3(0.12f, 0.11f, 0.1f), 0.07f),
            {0.4f, 0.9f, 2.2f, 0.3f, Gait::Bound}, {20.0f, 40.0f, 60.0f, 30.0f}, {0.6f, 0.1f, 0.2f, 1.0f, 1, 2, 0.55f},
            {45, 8, 0});
        s.tail = TailKind::Flat;
        s.ears = Ears::Tiny;
        s.feet = Feet::Paw;
        s.backSlope = 1.15f;
        s.muzzleWidth = 0.7f;
        s.muzzleHeight = 0.7f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Badger) = make("Badger", "badgers", "Badger pelt", T::Defensive,
            {0.25f, 0.58f, 0.34f, 0.22f, 0.08f, 0.15f, 0.16f, 0.12f, 0.05f, 1.1f, 9.0f, 0.9f},
            coat(vec3(0.46f, 0.43f, 0.38f), vec3(0.6f, 0.56f, 0.5f), vec3(0.62f, 0.56f, 0.46f), vec3(0.08f, 0.07f, 0.07f),
                 vec3(0.08f, 0.07f, 0.06f), vec3(0.6f, 0.55f, 0.46f), vec3(0.6f, 0.55f, 0.46f), 0.2f),
            {0.6f, 1.4f, 4.0f, 0.4f, Gait::Trot}, {20.0f, 40.0f, 80.0f, 30.0f}, {0.2f, 1.0f, 0.3f, 0.1f, 1, 1, 0.35f},
            {35, 2, 0});
        s.ears = Ears::Tiny;
        s.feet = Feet::Paw;
        s.pattern = Pattern::Badger;
        s.mark = vec3(0.95f, 0.94f, 0.9f);
    }
    {
        SpeciesInfo& s = at(SpeciesId::Wolverine) = make("Wolverine", "wolverines", "Wolverine pelt", T::Defensive,
            {0.42f, 0.7f, 0.3f, 0.33f, 0.12f, 0.25f, 0.18f, 0.25f, 0.06f, 1.12f, 16.0f, 0.85f},
            coat(vec3(0.12f, 0.08f, 0.06f), vec3(0.42f, 0.3f, 0.18f), vec3(0.1f, 0.07f, 0.05f), vec3(0.18f, 0.14f, 0.1f),
                 vec3(0.06f, 0.05f, 0.04f), vec3(0.12f, 0.09f, 0.07f), vec3(0.12f, 0.09f, 0.07f), 0.1f),
            {0.9f, 2.5f, 8.0f, 0.6f, Gait::Bound}, {40.0f, 60.0f, 250.0f, 70.0f}, {0.7f, 0.2f, 1.0f, 0.1f, 1, 1, 0.12f},
            {180, 2, 1});
        s.ears = Ears::Round;
        s.tail = TailKind::Bushy;
        s.feet = Feet::Paw;
        s.backSlope = 1.12f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Otter) = make("River otter", "river otters", "Otter pelt", T::Skittish,
            {0.25f, 0.75f, 0.2f, 0.2f, 0.2f, 0.25f, 0.13f, 0.45f, 0.035f, 1.1f, 10.0f, 0.5f},
            coat(vec3(0.24f, 0.17f, 0.11f), vec3(0.30f, 0.22f, 0.15f), vec3(0.52f, 0.44f, 0.36f), vec3(0.55f, 0.48f, 0.4f),
                 vec3(0.2f, 0.14f, 0.1f), vec3(0.24f, 0.17f, 0.11f), vec3(0.3f, 0.22f, 0.15f), 0.05f),
            {0.7f, 1.5f, 4.0f, 0.5f, Gait::Bound}, {35.0f, 40.0f, 80.0f, 30.0f}, {0.3f, 0.2f, 0.2f, 1.0f, 1, 4, 0.5f},
            {70, 3, 0});
        s.ears = Ears::Tiny;
        s.tail = TailKind::Thick;
        s.feet = Feet::Paw;
        s.muzzleWidth = 0.75f;
        s.muzzleHeight = 0.65f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Groundhog) = make("Groundhog", "groundhogs", "Groundhog skin", T::Prey,
            {0.22f, 0.4f, 0.22f, 0.22f, 0.06f, 0.4f, 0.12f, 0.15f, 0.04f, 1.0f, 4.5f, 0.8f},
            coat(vec3(0.36f, 0.27f, 0.18f), vec3(0.48f, 0.37f, 0.25f), vec3(0.55f, 0.42f, 0.28f), vec3(0.25f, 0.2f, 0.15f),
                 vec3(0.15f, 0.12f, 0.09f), vec3(0.3f, 0.22f, 0.15f), vec3(0.3f, 0.22f, 0.15f), 0.16f),
            {0.5f, 1.2f, 3.5f, 0.3f, Gait::Bound}, {40.0f, 35.0f, 40.0f, 15.0f}, {0.2f, 1.0f, 0.2f, 0.3f, 1, 2, 0.8f},
            {6, 2, 0});
        s.ears = Ears::Tiny;
        s.tail = TailKind::Bushy;
        s.feet = Feet::Paw;
        s.muzzleWidth = 0.7f;
        s.muzzleHeight = 0.7f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Squirrel) = make("Fox squirrel", "squirrels", "Squirrel skin", T::Prey,
            {0.11f, 0.17f, 0.075f, 0.085f, 0.04f, 0.6f, 0.06f, 0.22f, 0.016f, 1.0f, 0.8f, 0.3f},
            coat(vec3(0.45f, 0.3f, 0.18f), vec3(0.6f, 0.42f, 0.26f), vec3(0.85f, 0.6f, 0.36f), vec3(0.62f, 0.45f, 0.3f),
                 vec3(0.6f, 0.42f, 0.26f), vec3(0.55f, 0.36f, 0.2f), vec3(0.8f, 0.55f, 0.32f), 0.1f),
            {0.8f, 2.0f, 6.0f, 0.25f, Gait::Bound}, {30.0f, 25.0f, 20.0f, 6.0f}, {1.0f, 0.3f, 0.2f, 0.2f, 1, 3, 1.1f},
            {3, 1, 0});
        s.ears = Ears::Round;
        s.earScale = 1.3f;
        s.tail = TailKind::Bushy;
        s.feet = Feet::Paw;
        s.backSlope = 1.15f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Jackrabbit) = make("Jackrabbit", "jackrabbits", "Hare skin", T::Prey,
            {0.32f, 0.42f, 0.15f, 0.18f, 0.08f, 0.6f, 0.13f, 0.08f, 0.035f, 1.0f, 3.0f, 0.15f},
            coat(vec3(0.5f, 0.43f, 0.34f), vec3(0.62f, 0.55f, 0.45f), vec3(0.9f, 0.88f, 0.84f), vec3(0.55f, 0.48f, 0.38f),
                 vec3(0.6f, 0.53f, 0.43f), vec3(0.12f, 0.1f, 0.09f), vec3(0.95f, 0.94f, 0.92f), 0.1f),
            {0.8f, 3.0f, 17.0f, 0.6f, Gait::Bound}, {60.0f, 50.0f, 30.0f, 15.0f}, {0.1f, 1.0f, 0.3f, 0.1f, 1, 2, 0.6f},
            {8, 3, 0});
        s.ears = Ears::Long;
        s.earScale = 1.35f;
        s.tail = TailKind::Cotton;
        s.feet = Feet::Paw;
        s.muzzleWidth = 0.6f;
        s.muzzleHeight = 0.62f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Armadillo) = make("Armadillo", "armadillos", "Armadillo shell", T::Prey,
            {0.2f, 0.4f, 0.2f, 0.18f, 0.06f, 0.2f, 0.15f, 0.3f, 0.03f, 1.0f, 5.0f, 0.6f},
            coat(vec3(0.55f, 0.48f, 0.4f), vec3(0.6f, 0.53f, 0.45f), vec3(0.72f, 0.6f, 0.55f), vec3(0.6f, 0.52f, 0.45f),
                 vec3(0.5f, 0.44f, 0.38f), vec3(0.55f, 0.48f, 0.4f), vec3(0.6f, 0.52f, 0.45f), 0.05f),
            {0.5f, 1.2f, 3.0f, 0.3f, Gait::Trot}, {15.0f, 30.0f, 60.0f, 15.0f}, {0.5f, 0.6f, 0.1f, 0.3f, 1, 1, 0.4f},
            {12, 2, 0});
        s.ears = Ears::Upright;
        s.earScale = 0.7f;
        s.tail = TailKind::Thick;
        s.feet = Feet::Claw;
        s.pattern = Pattern::Bands;
        s.mark = vec3(0.4f, 0.34f, 0.28f);
        s.scaly = true;
        s.canid = true; // a long snout
        s.backSlope = 1.1f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::WildHorse) = make("Wild horse", "wild horses", "Horse hide", T::Prey,
            {1.45f, 1.5f, 0.45f, 0.66f, 0.75f, 0.95f, 0.56f, 0.55f, 0.085f, 1.05f, 400.0f, 0.05f},
            coat(vec3(0.38f, 0.21f, 0.12f), vec3(0.45f, 0.26f, 0.15f), vec3(0.42f, 0.25f, 0.15f), vec3(0.18f, 0.12f, 0.08f),
                 vec3(0.06f, 0.05f, 0.04f), vec3(0.05f, 0.04f, 0.035f), vec3(0.05f, 0.04f, 0.035f), 0.04f),
            {1.6f, 4.0f, 17.0f, 1.8f, Gait::Gallop}, {90.0f, 70.0f, 150.0f, 240.0f}, {0.1f, 1.0f, 0.4f, 0.4f, 3, 8, 0.4f},
            {80, 60, 2});
        s.mane = Mane::Ridge;
        s.tail = TailKind::Horse;
        s.ears = Ears::Upright;
        s.mark = vec3(0.05f, 0.04f, 0.035f); // mane colour
    }
    {
        SpeciesInfo& s = at(SpeciesId::Burro) = make("Feral burro", "burros", "Burro hide", T::Prey,
            {1.15f, 1.15f, 0.38f, 0.52f, 0.55f, 0.9f, 0.5f, 0.45f, 0.07f, 1.05f, 180.0f, 0.1f},
            coat(vec3(0.42f, 0.38f, 0.34f), vec3(0.5f, 0.46f, 0.42f), vec3(0.86f, 0.84f, 0.8f), vec3(0.88f, 0.86f, 0.82f),
                 vec3(0.45f, 0.42f, 0.38f), vec3(0.3f, 0.27f, 0.24f), vec3(0.3f, 0.27f, 0.24f), 0.07f),
            {1.2f, 3.0f, 12.0f, 1.3f, Gait::Gallop}, {70.0f, 70.0f, 120.0f, 160.0f}, {0.2f, 0.8f, 0.6f, 0.2f, 2, 6, 0.3f},
            {40, 30, 1});
        s.mane = Mane::Ridge;
        s.tail = TailKind::Tufted;
        s.ears = Ears::Upright;
        s.earScale = 1.7f;
        s.mark = vec3(0.2f, 0.18f, 0.16f);
    }
    {
        SpeciesInfo& s = at(SpeciesId::Alligator) = make("American alligator", "alligators", "Gator hide", T::Defensive,
            {0.32f, 1.25f, 0.48f, 0.32f, 0.28f, 0.0f, 0.55f, 1.6f, 0.06f, 1.15f, 250.0f, 0.5f},
            coat(vec3(0.10f, 0.11f, 0.09f), vec3(0.14f, 0.15f, 0.12f), vec3(0.74f, 0.72f, 0.6f), vec3(0.12f, 0.13f, 0.1f),
                 vec3(0.12f, 0.12f, 0.1f), vec3(0.1f, 0.11f, 0.09f), vec3(0.6f, 0.58f, 0.48f), 0.12f),
            {0.5f, 1.5f, 4.5f, 0.8f, Gait::Trot}, {35.0f, 40.0f, 80.0f, 280.0f}, {0.2f, 0.3f, 0.0f, 1.0f, 1, 2, 0.6f},
            {220, 40, 2});
        s.sprawl = true;
        s.scaly = true;
        s.ears = Ears::None;
        s.tail = TailKind::Thick;
        s.feet = Feet::Claw;
        s.pattern = Pattern::Scutes;
        s.mark = vec3(0.05f, 0.06f, 0.05f);
        s.muzzleWidth = 0.6f;
        s.muzzleHeight = 0.3f;
        s.headDrop = -0.05f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::SnappingTurtle) = make("Snapping turtle", "snapping turtles", "Turtle shell", T::Defensive,
            {0.16f, 0.4f, 0.34f, 0.16f, 0.14f, 0.15f, 0.11f, 0.22f, 0.03f, 1.05f, 16.0f, 0.6f},
            coat(vec3(0.20f, 0.19f, 0.13f), vec3(0.24f, 0.23f, 0.16f), vec3(0.6f, 0.56f, 0.4f), vec3(0.22f, 0.21f, 0.15f),
                 vec3(0.22f, 0.21f, 0.15f), vec3(0.2f, 0.19f, 0.13f), vec3(0.3f, 0.28f, 0.2f), 0.14f),
            {0.25f, 0.4f, 0.8f, 0.15f, Gait::Trot}, {15.0f, 20.0f, 40.0f, 40.0f}, {0.2f, 0.2f, 0.0f, 1.0f, 1, 1, 0.55f},
            {25, 12, 0});
        s.sprawl = true;
        s.shell = true;
        s.scaly = true;
        s.ears = Ears::None;
        s.tail = TailKind::Thick;
        s.feet = Feet::Claw;
        s.spines = true;
        s.muzzleWidth = 0.6f;
        s.muzzleHeight = 0.6f;
        s.headDrop = -0.1f;
    }

    // ---- Big Ernie's escapees ----
    {
        SpeciesInfo& s = at(SpeciesId::Tiger) = make("Bengal tiger", "tigers", "Tiger skin", T::Predator,
            {1.0f, 1.45f, 0.38f, 0.52f, 0.32f, 0.45f, 0.32f, 0.9f, 0.1f, 1.15f, 200.0f, 0.45f},
            coat(vec3(0.78f, 0.38f, 0.10f), vec3(0.86f, 0.46f, 0.14f), vec3(0.94f, 0.92f, 0.88f), vec3(0.94f, 0.92f, 0.88f),
                 vec3(0.86f, 0.5f, 0.2f), vec3(0.82f, 0.42f, 0.12f), vec3(0.92f, 0.88f, 0.82f), 0.04f),
            {1.2f, 4.0f, 16.0f, 1.5f, Gait::Bound}, {80.0f, 80.0f, 160.0f, 320.0f}, {0.9f, 0.3f, 0.4f, 0.7f, 1, 1, 0.22f},
            {900, 20, 2});
        s.feline = true;
        s.ears = Ears::Round;
        s.tail = TailKind::Long;
        s.feet = Feet::Paw;
        s.pattern = Pattern::Stripes;
        s.mark = vec3(0.04f, 0.03f, 0.03f);
        s.exotic = true;
        s.aggression = 0.85f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Lion) = make("African lion", "lions", "Lion skin", T::Predator,
            {1.15f, 1.5f, 0.38f, 0.54f, 0.33f, 0.45f, 0.34f, 0.85f, 0.1f, 1.2f, 180.0f, 0.45f},
            coat(vec3(0.66f, 0.5f, 0.3f), vec3(0.74f, 0.58f, 0.37f), vec3(0.86f, 0.78f, 0.62f), vec3(0.86f, 0.8f, 0.68f),
                 vec3(0.72f, 0.57f, 0.38f), vec3(0.7f, 0.55f, 0.35f), vec3(0.78f, 0.65f, 0.45f), 0.04f),
            {1.2f, 3.8f, 15.0f, 1.5f, Gait::Bound}, {90.0f, 80.0f, 160.0f, 300.0f}, {0.2f, 1.0f, 0.3f, 0.4f, 2, 4, 0.2f},
            {800, 20, 2});
        s.feline = true;
        s.ears = Ears::Round;
        s.tail = TailKind::Tufted;
        s.feet = Feet::Paw;
        s.mane = Mane::Lion;
        s.maneMalesOnly = true;
        s.mark = vec3(0.32f, 0.2f, 0.1f); // mane colour
        s.exotic = true;
        s.aggression = 0.7f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Jaguar) = make("Jaguar", "jaguars", "Jaguar skin", T::Predator,
            {0.72f, 1.2f, 0.34f, 0.46f, 0.26f, 0.45f, 0.28f, 0.6f, 0.095f, 1.15f, 95.0f, 0.55f},
            coat(vec3(0.76f, 0.54f, 0.24f), vec3(0.84f, 0.62f, 0.3f), vec3(0.94f, 0.9f, 0.82f), vec3(0.88f, 0.76f, 0.56f),
                 vec3(0.82f, 0.62f, 0.32f), vec3(0.8f, 0.58f, 0.27f), vec3(0.9f, 0.84f, 0.72f), 0.04f),
            {1.1f, 3.6f, 15.0f, 1.3f, Gait::Bound}, {80.0f, 80.0f, 150.0f, 220.0f}, {0.9f, 0.2f, 0.3f, 0.9f, 1, 1, 0.2f},
            {850, 15, 2});
        s.feline = true;
        s.ears = Ears::Round;
        s.tail = TailKind::Long;
        s.feet = Feet::Paw;
        s.pattern = Pattern::Rosettes;
        s.mark = vec3(0.06f, 0.04f, 0.03f);
        s.exotic = true;
        s.aggression = 0.75f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::SnowLeopard) = make("Snow leopard", "snow leopards", "Snow leopard skin", T::Predator,
            {0.62f, 1.05f, 0.27f, 0.37f, 0.24f, 0.45f, 0.22f, 0.95f, 0.075f, 1.1f, 45.0f, 0.4f},
            coat(vec3(0.74f, 0.72f, 0.68f), vec3(0.82f, 0.8f, 0.76f), vec3(0.95f, 0.94f, 0.92f), vec3(0.88f, 0.86f, 0.82f),
                 vec3(0.84f, 0.82f, 0.78f), vec3(0.78f, 0.76f, 0.72f), vec3(0.9f, 0.89f, 0.86f), 0.05f),
            {1.1f, 3.4f, 15.0f, 1.2f, Gait::Bound}, {90.0f, 80.0f, 150.0f, 120.0f}, {0.3f, 0.5f, 1.0f, 0.0f, 1, 1, 0.2f},
            {950, 10, 2});
        s.feline = true;
        s.ears = Ears::Round;
        s.earScale = 0.8f;
        s.tail = TailKind::Long;
        s.feet = Feet::Paw;
        s.pattern = Pattern::Rosettes;
        s.mark = vec3(0.22f, 0.21f, 0.2f);
        s.exotic = true;
        s.aggression = 0.45f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Hyena) = make("Spotted hyena", "hyenas", "Hyena hide", T::Predator,
            {0.82f, 1.0f, 0.32f, 0.46f, 0.36f, 0.55f, 0.3f, 0.3f, 0.075f, 0.95f, 60.0f, 0.35f},
            coat(vec3(0.5f, 0.42f, 0.32f), vec3(0.62f, 0.54f, 0.42f), vec3(0.7f, 0.63f, 0.52f), vec3(0.15f, 0.12f, 0.1f),
                 vec3(0.55f, 0.47f, 0.37f), vec3(0.1f, 0.08f, 0.07f), vec3(0.1f, 0.08f, 0.07f), 0.08f),
            {1.3f, 3.4f, 15.0f, 1.2f, Gait::Gallop}, {70.0f, 80.0f, 250.0f, 110.0f}, {0.3f, 1.0f, 0.3f, 0.3f, 3, 6, 0.25f},
            {200, 10, 2});
        s.canid = true;
        s.ears = Ears::Round;
        s.earScale = 1.3f;
        s.tail = TailKind::Bushy;
        s.feet = Feet::Paw;
        s.pattern = Pattern::Spots;
        s.mark = vec3(0.12f, 0.09f, 0.07f);
        s.backSlope = 0.82f;
        s.mane = Mane::Ridge;
        s.exotic = true;
        s.aggression = 0.6f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Zebra) = make("Plains zebra", "zebras", "Zebra hide", T::Prey,
            {1.35f, 1.4f, 0.44f, 0.62f, 0.7f, 0.95f, 0.55f, 0.5f, 0.08f, 1.05f, 320.0f, 0.05f},
            coat(vec3(0.94f, 0.93f, 0.9f), vec3(0.94f, 0.93f, 0.9f), vec3(0.95f, 0.94f, 0.92f), vec3(0.06f, 0.05f, 0.05f),
                 vec3(0.93f, 0.92f, 0.89f), vec3(0.92f, 0.91f, 0.88f), vec3(0.92f, 0.91f, 0.88f), 0.03f),
            {1.5f, 4.0f, 16.0f, 1.7f, Gait::Gallop}, {90.0f, 70.0f, 150.0f, 220.0f}, {0.05f, 1.0f, 0.2f, 0.4f, 4, 10, 0.45f},
            {600, 60, 2});
        s.mane = Mane::Ridge;
        s.tail = TailKind::Tufted;
        s.ears = Ears::Upright;
        s.earScale = 1.2f;
        s.pattern = Pattern::Stripes;
        s.mark = vec3(0.05f, 0.045f, 0.04f);
        s.patternScale = 0.85f;
        s.exotic = true;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Giraffe) = make("Giraffe", "giraffes", "Giraffe hide", T::Prey,
            {3.0f, 1.7f, 0.58f, 0.88f, 1.95f, 1.1f, 0.68f, 0.9f, 0.11f, 1.15f, 1000.0f, 0.0f},
            coat(vec3(0.62f, 0.38f, 0.18f), vec3(0.64f, 0.4f, 0.2f), vec3(0.9f, 0.85f, 0.72f), vec3(0.86f, 0.8f, 0.66f),
                 vec3(0.9f, 0.86f, 0.74f), vec3(0.6f, 0.4f, 0.22f), vec3(0.6f, 0.4f, 0.22f), 0.03f),
            {1.4f, 3.5f, 14.0f, 2.6f, Gait::Gallop}, {150.0f, 60.0f, 120.0f, 450.0f}, {0.2f, 1.0f, 0.1f, 0.3f, 2, 6, 0.4f},
            {1100, 80, 2});
        s.horns = Horns::Ossicones;
        s.hornsOnFemales = true;
        s.hornColour = vec3(0.55f, 0.36f, 0.2f);
        s.mane = Mane::Ridge;
        s.tail = TailKind::Tufted;
        s.ears = Ears::Upright;
        s.pattern = Pattern::Patches;
        s.mark = vec3(0.9f, 0.86f, 0.74f); // the cream lines between patches
        s.backSlope = 0.72f;
        s.exotic = true;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Elephant) = make("African elephant", "elephants", "Elephant ivory", T::Defensive,
            {3.0f, 2.6f, 1.35f, 1.6f, 0.45f, 0.2f, 0.95f, 1.1f, 0.3f, 1.15f, 5000.0f, 0.85f},
            coat(vec3(0.42f, 0.4f, 0.38f), vec3(0.46f, 0.44f, 0.42f), vec3(0.38f, 0.36f, 0.34f), vec3(0.4f, 0.38f, 0.36f),
                 vec3(0.38f, 0.36f, 0.34f), vec3(0.4f, 0.38f, 0.36f), vec3(0.4f, 0.38f, 0.36f), 0.06f),
            {1.4f, 3.5f, 10.0f, 2.8f, Gait::Trot}, {50.0f, 80.0f, 300.0f, 1600.0f}, {0.6f, 0.8f, 0.1f, 0.8f, 2, 6, 0.4f},
            {2500, 0, 2});
        s.ears = Ears::Fan;
        s.trunk = true;
        s.tusks = Tusks::Elephant;
        s.tail = TailKind::Tufted;
        s.feet = Feet::Pad;
        s.scaly = true; // wrinkled skin, not fur
        s.muzzleWidth = 0.7f;
        s.muzzleHeight = 0.75f;
        s.headDrop = -0.85f;
        s.exotic = true;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Rhino) = make("White rhino", "rhinos", "Rhino horn", T::Defensive,
            {1.7f, 2.2f, 0.95f, 1.15f, 0.35f, 0.1f, 0.78f, 0.5f, 0.2f, 1.1f, 2300.0f, 0.85f},
            coat(vec3(0.48f, 0.46f, 0.43f), vec3(0.52f, 0.5f, 0.47f), vec3(0.44f, 0.42f, 0.4f), vec3(0.46f, 0.44f, 0.41f),
                 vec3(0.42f, 0.4f, 0.37f), vec3(0.45f, 0.43f, 0.4f), vec3(0.45f, 0.43f, 0.4f), 0.06f),
            {1.2f, 3.5f, 13.0f, 2.0f, Gait::Gallop}, {25.0f, 80.0f, 300.0f, 900.0f}, {0.2f, 1.0f, 0.1f, 0.4f, 1, 3, 0.3f},
            {2000, 0, 2});
        s.horns = Horns::NoseHorn;
        s.hornsOnFemales = true;
        s.hornColour = vec3(0.5f, 0.46f, 0.4f);
        s.ears = Ears::Upright;
        s.earScale = 0.8f;
        s.tail = TailKind::Tufted;
        s.feet = Feet::Pad;
        s.scaly = true;
        s.muzzleWidth = 0.75f;
        s.muzzleHeight = 0.65f;
        s.headDrop = -0.8f;
        s.exotic = true;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Hippo) = make("Hippopotamus", "hippos", "Hippo hide", T::Defensive,
            {1.45f, 2.3f, 1.25f, 1.2f, 0.3f, 0.1f, 0.85f, 0.35f, 0.22f, 1.1f, 1800.0f, 1.0f},
            coat(vec3(0.42f, 0.36f, 0.36f), vec3(0.5f, 0.42f, 0.42f), vec3(0.72f, 0.52f, 0.5f), vec3(0.62f, 0.46f, 0.45f),
                 vec3(0.4f, 0.34f, 0.34f), vec3(0.42f, 0.36f, 0.36f), vec3(0.42f, 0.36f, 0.36f), 0.07f),
            {1.1f, 3.0f, 8.5f, 1.4f, Gait::Trot}, {40.0f, 60.0f, 100.0f, 900.0f}, {0.1f, 0.2f, 0.0f, 1.0f, 2, 5, 0.45f},
            {900, 120, 2});
        s.ears = Ears::Tiny;
        s.tusks = Tusks::Hippo;
        s.tail = TailKind::Thin;
        s.feet = Feet::Pad;
        s.scaly = true;
        s.muzzleWidth = 1.05f;
        s.muzzleHeight = 0.8f;
        s.headDrop = -0.25f;
        s.exotic = true;
    }
    {
        SpeciesInfo& s = at(SpeciesId::WaterBuffalo) = make("Water buffalo", "water buffalo", "Buffalo hide", T::Defensive,
            {1.6f, 1.8f, 0.75f, 0.9f, 0.45f, 0.2f, 0.6f, 0.5f, 0.14f, 1.1f, 800.0f, 0.5f},
            coat(vec3(0.12f, 0.12f, 0.12f), vec3(0.16f, 0.16f, 0.16f), vec3(0.2f, 0.2f, 0.2f), vec3(0.14f, 0.14f, 0.14f),
                 vec3(0.3f, 0.3f, 0.3f), vec3(0.12f, 0.12f, 0.12f), vec3(0.12f, 0.12f, 0.12f), 0.08f),
            {1.2f, 3.2f, 12.0f, 1.8f, Gait::Gallop}, {50.0f, 60.0f, 200.0f, 450.0f}, {0.4f, 0.6f, 0.0f, 1.0f, 3, 8, 0.4f},
            {450, 150, 2});
        s.horns = Horns::Buffalo;
        s.hornsOnFemales = true;
        s.hornColour = vec3(0.16f, 0.15f, 0.14f);
        s.ears = Ears::Upright;
        s.tail = TailKind::Tufted;
        s.muzzleWidth = 0.6f;
        s.muzzleHeight = 0.6f;
        s.headDrop = -0.5f;
        s.exotic = true;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Camel) = make("Dromedary camel", "camels", "Camel hide", T::Prey,
            {1.9f, 1.5f, 0.5f, 0.72f, 0.95f, 0.55f, 0.55f, 0.45f, 0.08f, 1.1f, 500.0f, 0.05f},
            coat(vec3(0.72f, 0.56f, 0.38f), vec3(0.76f, 0.6f, 0.42f), vec3(0.82f, 0.7f, 0.52f), vec3(0.7f, 0.56f, 0.4f),
                 vec3(0.74f, 0.6f, 0.44f), vec3(0.6f, 0.45f, 0.3f), vec3(0.6f, 0.45f, 0.3f), 0.05f),
            {1.3f, 4.0f, 12.0f, 2.2f, Gait::Trot}, {80.0f, 60.0f, 120.0f, 300.0f}, {0.0f, 1.0f, 0.5f, 0.1f, 2, 5, 0.3f},
            {400, 120, 2});
        s.humps = 1;
        s.ears = Ears::Tiny;
        s.tail = TailKind::Tufted;
        s.feet = Feet::Pad;
        s.muzzleWidth = 0.55f;
        s.muzzleHeight = 0.6f;
        s.headDrop = -0.2f;
        s.exotic = true;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Kangaroo) = make("Red kangaroo", "kangaroos", "Kangaroo hide", T::Prey,
            {0.9f, 0.75f, 0.32f, 0.42f, 0.3f, 0.9f, 0.28f, 1.0f, 0.065f, 1.3f, 60.0f, 0.2f},
            coat(vec3(0.6f, 0.36f, 0.22f), vec3(0.66f, 0.42f, 0.27f), vec3(0.88f, 0.82f, 0.74f), vec3(0.6f, 0.45f, 0.36f),
                 vec3(0.55f, 0.36f, 0.24f), vec3(0.6f, 0.38f, 0.24f), vec3(0.75f, 0.6f, 0.48f), 0.05f),
            {0.8f, 4.0f, 15.0f, 1.2f, Gait::Bound}, {80.0f, 70.0f, 100.0f, 90.0f}, {0.2f, 1.0f, 0.2f, 0.2f, 3, 7, 0.4f},
            {300, 40, 1});
        s.hopper = true;
        s.ears = Ears::Upright;
        s.earScale = 1.3f;
        s.tail = TailKind::Thick;
        s.feet = Feet::Paw;
        s.exotic = true;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Llama) = make("Llama", "llamas", "Llama fleece", T::Prey,
            {1.15f, 1.1f, 0.42f, 0.58f, 0.85f, 1.15f, 0.35f, 0.25f, 0.075f, 1.05f, 150.0f, 0.05f},
            coat(vec3(0.86f, 0.8f, 0.68f), vec3(0.88f, 0.82f, 0.7f), vec3(0.9f, 0.85f, 0.74f), vec3(0.38f, 0.26f, 0.18f),
                 vec3(0.82f, 0.76f, 0.64f), vec3(0.86f, 0.8f, 0.68f), vec3(0.86f, 0.8f, 0.68f), 0.08f),
            {1.1f, 3.0f, 10.0f, 1.3f, Gait::Gallop}, {80.0f, 60.0f, 100.0f, 130.0f}, {0.1f, 0.8f, 0.8f, 0.2f, 3, 7, 0.35f},
            {250, 50, 1});
        s.ears = Ears::Upright;
        s.earScale = 1.6f;
        s.tail = TailKind::Stub;
        s.pattern = Pattern::Patches;
        s.mark = vec3(0.42f, 0.28f, 0.18f);
        s.patternScale = 2.2f;
        s.exotic = true;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Capybara) = make("Capybara", "capybaras", "Capybara hide", T::Prey,
            {0.55f, 0.85f, 0.42f, 0.45f, 0.15f, 0.3f, 0.3f, 0.02f, 0.06f, 1.05f, 55.0f, 0.8f},
            coat(vec3(0.46f, 0.34f, 0.24f), vec3(0.54f, 0.41f, 0.29f), vec3(0.6f, 0.47f, 0.34f), vec3(0.34f, 0.25f, 0.18f),
                 vec3(0.3f, 0.22f, 0.15f), vec3(0.46f, 0.34f, 0.24f), vec3(0.46f, 0.34f, 0.24f), 0.1f),
            {0.8f, 2.0f, 9.0f, 0.7f, Gait::Bound}, {50.0f, 40.0f, 80.0f, 70.0f}, {0.4f, 0.5f, 0.0f, 1.0f, 3, 8, 0.45f},
            {150, 40, 1});
        s.ears = Ears::Tiny;
        s.feet = Feet::Paw;
        s.muzzleWidth = 0.85f;
        s.muzzleHeight = 0.95f;
        s.headDrop = -0.4f;
        s.exotic = true;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Crocodile) = make("Nile crocodile", "crocodiles", "Croc hide", T::Defensive,
            {0.38f, 1.55f, 0.55f, 0.38f, 0.32f, 0.0f, 0.68f, 2.0f, 0.07f, 1.15f, 450.0f, 0.5f},
            coat(vec3(0.28f, 0.3f, 0.17f), vec3(0.36f, 0.38f, 0.22f), vec3(0.8f, 0.76f, 0.56f), vec3(0.3f, 0.32f, 0.18f),
                 vec3(0.3f, 0.32f, 0.18f), vec3(0.28f, 0.3f, 0.17f), vec3(0.7f, 0.66f, 0.48f), 0.14f),
            {0.5f, 1.6f, 4.8f, 0.9f, Gait::Trot}, {40.0f, 50.0f, 90.0f, 450.0f}, {0.2f, 0.2f, 0.0f, 1.0f, 1, 2, 0.5f},
            {900, 60, 2});
        s.sprawl = true;
        s.scaly = true;
        s.ears = Ears::None;
        s.tail = TailKind::Thick;
        s.feet = Feet::Claw;
        s.pattern = Pattern::Scutes;
        s.mark = vec3(0.12f, 0.13f, 0.08f);
        s.muzzleWidth = 0.42f;
        s.muzzleHeight = 0.28f;
        s.headDrop = -0.05f;
        s.exotic = true;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Komodo) = make("Komodo dragon", "komodo dragons", "Dragon hide", T::Predator,
            {0.42f, 1.05f, 0.44f, 0.36f, 0.35f, 0.15f, 0.36f, 1.3f, 0.075f, 1.1f, 80.0f, 0.5f},
            coat(vec3(0.34f, 0.31f, 0.25f), vec3(0.4f, 0.36f, 0.29f), vec3(0.5f, 0.45f, 0.36f), vec3(0.4f, 0.36f, 0.3f),
                 vec3(0.34f, 0.31f, 0.25f), vec3(0.34f, 0.31f, 0.25f), vec3(0.45f, 0.4f, 0.32f), 0.16f),
            {0.7f, 2.0f, 5.5f, 0.8f, Gait::Trot}, {40.0f, 40.0f, 400.0f, 160.0f}, {0.6f, 0.4f, 0.2f, 0.4f, 1, 1, 0.3f},
            {700, 10, 2});
        s.sprawl = true;
        s.scaly = true;
        s.ears = Ears::None;
        s.tail = TailKind::Thick;
        s.feet = Feet::Claw;
        s.muzzleWidth = 0.55f;
        s.muzzleHeight = 0.42f;
        s.headDrop = -0.15f;
        s.exotic = true;
        s.aggression = 0.6f;
    }
    {
        SpeciesInfo& s = at(SpeciesId::Iguana) = make("Green iguana", "iguanas", "Iguana skin", T::Prey,
            {0.14f, 0.34f, 0.12f, 0.12f, 0.1f, 0.35f, 0.1f, 0.8f, 0.02f, 1.1f, 4.0f, 0.3f},
            coat(vec3(0.3f, 0.48f, 0.2f), vec3(0.4f, 0.56f, 0.26f), vec3(0.6f, 0.68f, 0.42f), vec3(0.36f, 0.5f, 0.26f),
                 vec3(0.36f, 0.48f, 0.24f), vec3(0.32f, 0.44f, 0.22f), vec3(0.5f, 0.58f, 0.36f), 0.12f),
            {0.5f, 1.5f, 4.0f, 0.3f, Gait::Trot}, {30.0f, 25.0f, 30.0f, 15.0f}, {0.8f, 0.2f, 0.0f, 0.8f, 1, 2, 0.45f},
            {60, 4, 0});
        s.sprawl = true;
        s.scaly = true;
        s.spines = true;
        s.ears = Ears::None;
        s.tail = TailKind::Thick;
        s.feet = Feet::Claw;
        s.pattern = Pattern::Bands;
        s.mark = vec3(0.18f, 0.24f, 0.12f);
        s.muzzleWidth = 0.6f;
        s.muzzleHeight = 0.55f;
        s.headDrop = -0.2f;
        s.exotic = true;
    }
    return t;
}

// Coats: winter guard-hair length on the back and sides (mm) and the summer coat's share.
// Deer, elk and moose grow hollow winter hair several times their summer coat's length;
// cats, hogs and the warm-country escapees change little. Scaly and bare-skinned animals: 0.
void setCoats(std::array<SpeciesInfo, kSpeciesCount>& t)
{
    using S = SpeciesId;
    struct C {
        S id;
        float mm, summer;
    };
    const C coats[] = {
        {S::Whitetail, 45, 0.4f},  {S::Elk, 50, 0.4f},        {S::Wolf, 65, 0.5f},       {S::Coyote, 55, 0.5f},
        {S::BlackBear, 85, 0.6f},  {S::RedFox, 50, 0.45f},    {S::Cottontail, 25, 0.6f}, {S::Boar, 45, 0.6f},
        {S::MuleDeer, 45, 0.4f},   {S::Moose, 75, 0.45f},     {S::Pronghorn, 35, 0.5f},  {S::Bison, 60, 0.45f},
        {S::Bighorn, 40, 0.5f},    {S::MountainGoat, 95, 0.4f},{S::Grizzly, 95, 0.6f},   {S::Cougar, 25, 0.8f},
        {S::Bobcat, 35, 0.6f},     {S::Lynx, 60, 0.5f},       {S::GrayFox, 40, 0.5f},    {S::Raccoon, 50, 0.55f},
        {S::Opossum, 35, 0.7f},    {S::Skunk, 55, 0.6f},      {S::Porcupine, 50, 0.7f},  {S::Beaver, 35, 0.8f},
        {S::Badger, 60, 0.6f},     {S::Wolverine, 70, 0.6f},  {S::Otter, 18, 0.9f},      {S::Groundhog, 35, 0.7f},
        {S::Squirrel, 22, 0.6f},   {S::Jackrabbit, 25, 0.6f}, {S::WildHorse, 18, 0.5f},  {S::Burro, 22, 0.6f},
        {S::Tiger, 20, 0.9f},      {S::Lion, 15, 1.0f},       {S::Jaguar, 12, 1.0f},     {S::SnowLeopard, 60, 0.7f},
        {S::Hyena, 25, 1.0f},      {S::Zebra, 10, 1.0f},      {S::Giraffe, 8, 1.0f},     {S::WaterBuffalo, 6, 1.0f},
        {S::Camel, 40, 0.5f},      {S::Kangaroo, 25, 1.0f},   {S::Llama, 90, 0.9f},      {S::Capybara, 25, 1.0f},
    };
    for (const C& c : coats) {
        SpeciesInfo& s = t[size_t(c.id)];
        s.furLength = s.scaly || s.shell ? 0.0f : c.mm * 0.001f;
        s.summerCoat = c.summer;
    }
}

const std::array<SpeciesInfo, kSpeciesCount>& table()
{
    static const std::array<SpeciesInfo, kSpeciesCount> t = [] {
        std::array<SpeciesInfo, kSpeciesCount> table = buildTable();
        setCoats(table);
        return table;
    }();
    return t;
}

} // namespace

const SpeciesInfo& species(SpeciesId id) { return table()[size_t(std::clamp(int(id), 0, kSpeciesCount - 1))]; }

float coatShare(const SpeciesInfo& s, float winter)
{
    return s.summerCoat + (1.0f - s.summerCoat) * std::clamp(winter, 0.0f, 1.0f);
}

bool smallPrey(SpeciesId id)
{
    const SpeciesInfo& s = species(id);
    return s.temperament == Temperament::Prey && s.massKg < 6.0f && !s.sprawl;
}

} // namespace sandbox::wildlife
