#include "Species.h"

#include <algorithm>

namespace sandbox::wildlife {

namespace {

using glm::vec3;

// name, plural, pelt, temperament,
// shoulder, length, width, depth, neck, neck angle, head, tail, leg, male scale, mass,
// coat {back, side, belly, muzzle, legs, tail top, tail under, speckle},
// stocky, canid, antlers, long ears, tusks, hump,
// walk, trot, run, stride, run gait, sight, hearing, smell, health,
// forest, open, mountains, water, group min/max, weight, pelt $, meat $, game class
const std::array<SpeciesInfo, kSpeciesCount> kSpecies = {{
    {"Whitetail deer", "whitetails", "Whitetail hide", Temperament::Prey,
     0.95f, 1.05f, 0.30f, 0.42f, 0.46f, 0.78f, 0.30f, 0.22f, 0.07f, 1.12f, 68.0f,
     {vec3(0.40f, 0.29f, 0.19f), vec3(0.55f, 0.40f, 0.26f), vec3(0.88f, 0.84f, 0.78f), vec3(0.22f, 0.18f, 0.15f),
      vec3(0.50f, 0.38f, 0.27f), vec3(0.42f, 0.30f, 0.19f), vec3(0.96f, 0.95f, 0.93f), 0.07f},
     0.0f, false, true, false, false, false,
     1.3f, 4.0f, 13.0f, 1.4f, Gait::Gallop, 70.0f, 45.0f, 140.0f, 90.0f,
     0.8f, 0.6f, 0.35f, 0.3f, 1, 4, 1.0f, 45, 30, 1},
    {"Elk", "elk", "Elk hide", Temperament::Prey,
     1.45f, 1.55f, 0.48f, 0.66f, 0.78f, 0.66f, 0.50f, 0.12f, 0.10f, 1.12f, 300.0f,
     {vec3(0.36f, 0.26f, 0.17f), vec3(0.62f, 0.50f, 0.36f), vec3(0.28f, 0.20f, 0.14f), vec3(0.20f, 0.15f, 0.11f),
      vec3(0.24f, 0.17f, 0.12f), vec3(0.80f, 0.70f, 0.54f), vec3(0.80f, 0.70f, 0.54f), 0.06f},
     0.1f, false, true, false, false, false,
     1.5f, 4.5f, 14.0f, 1.9f, Gait::Gallop, 80.0f, 55.0f, 170.0f, 220.0f,
     0.4f, 0.8f, 0.95f, 0.4f, 3, 7, 0.55f, 110, 70, 2},
    {"Gray wolf", "wolves", "Wolf pelt", Temperament::Predator,
     0.80f, 0.95f, 0.26f, 0.36f, 0.30f, 0.45f, 0.27f, 0.46f, 0.065f, 1.08f, 45.0f,
     {vec3(0.30f, 0.29f, 0.27f), vec3(0.55f, 0.52f, 0.47f), vec3(0.82f, 0.79f, 0.72f), vec3(0.78f, 0.75f, 0.68f),
      vec3(0.62f, 0.58f, 0.52f), vec3(0.33f, 0.31f, 0.29f), vec3(0.72f, 0.68f, 0.62f), 0.1f},
     0.3f, true, false, false, false, false,
     1.4f, 3.6f, 15.0f, 1.3f, Gait::Gallop, 80.0f, 70.0f, 200.0f, 80.0f,
     0.7f, 0.3f, 0.95f, 0.2f, 3, 5, 0.3f, 85, 10, 1},
    {"Coyote", "coyotes", "Coyote pelt", Temperament::Skittish,
     0.58f, 0.75f, 0.20f, 0.28f, 0.24f, 0.45f, 0.22f, 0.36f, 0.05f, 1.05f, 14.0f,
     {vec3(0.42f, 0.36f, 0.29f), vec3(0.68f, 0.56f, 0.42f), vec3(0.86f, 0.81f, 0.71f), vec3(0.70f, 0.55f, 0.40f),
      vec3(0.66f, 0.53f, 0.39f), vec3(0.38f, 0.32f, 0.26f), vec3(0.72f, 0.62f, 0.50f), 0.1f},
     0.2f, true, false, false, false, false,
     1.3f, 3.2f, 14.0f, 1.1f, Gait::Gallop, 70.0f, 60.0f, 160.0f, 45.0f,
     0.5f, 0.8f, 0.3f, 0.3f, 1, 2, 0.6f, 25, 5, 1},
    {"Black bear", "black bears", "Black bear pelt", Temperament::Defensive,
     0.90f, 1.15f, 0.50f, 0.60f, 0.30f, 0.22f, 0.33f, 0.10f, 0.12f, 1.15f, 140.0f,
     {vec3(0.055f, 0.05f, 0.045f), vec3(0.075f, 0.068f, 0.062f), vec3(0.09f, 0.08f, 0.07f), vec3(0.50f, 0.40f, 0.30f),
      vec3(0.05f, 0.045f, 0.04f), vec3(0.06f, 0.055f, 0.05f), vec3(0.07f, 0.06f, 0.055f), 0.12f},
     1.0f, false, false, false, false, false,
     1.2f, 3.0f, 12.0f, 1.2f, Gait::Gallop, 40.0f, 60.0f, 300.0f, 300.0f,
     0.9f, 0.2f, 0.7f, 0.5f, 1, 1, 0.25f, 160, 40, 2},
    {"Red fox", "foxes", "Red fox pelt", Temperament::Skittish,
     0.38f, 0.55f, 0.14f, 0.20f, 0.18f, 0.50f, 0.17f, 0.40f, 0.035f, 1.05f, 6.0f,
     {vec3(0.60f, 0.26f, 0.09f), vec3(0.76f, 0.36f, 0.13f), vec3(0.93f, 0.90f, 0.85f), vec3(0.95f, 0.92f, 0.88f),
      vec3(0.12f, 0.08f, 0.06f), vec3(0.66f, 0.29f, 0.11f), vec3(0.78f, 0.40f, 0.16f), 0.07f},
     0.1f, true, false, false, false, false,
     1.1f, 3.0f, 12.0f, 0.8f, Gait::Gallop, 50.0f, 50.0f, 120.0f, 25.0f,
     0.5f, 0.7f, 0.2f, 0.2f, 1, 1, 0.5f, 30, 2, 0},
    {"Cottontail", "cottontails", "Rabbit skin", Temperament::Prey,
     0.18f, 0.27f, 0.12f, 0.14f, 0.07f, 0.6f, 0.10f, 0.05f, 0.03f, 1.0f, 1.3f,
     {vec3(0.40f, 0.34f, 0.27f), vec3(0.55f, 0.48f, 0.38f), vec3(0.86f, 0.83f, 0.77f), vec3(0.50f, 0.42f, 0.34f),
      vec3(0.55f, 0.48f, 0.38f), vec3(0.96f, 0.96f, 0.94f), vec3(0.96f, 0.96f, 0.94f), 0.08f},
     0.2f, false, false, true, false, false,
     0.6f, 2.0f, 9.0f, 0.4f, Gait::Bound, 35.0f, 30.0f, 30.0f, 12.0f,
     0.4f, 0.9f, 0.2f, 0.3f, 1, 2, 1.1f, 6, 3, 0},
    {"Wild boar", "wild boar", "Boar hide", Temperament::Defensive,
     0.75f, 1.00f, 0.40f, 0.52f, 0.16f, 0.05f, 0.42f, 0.20f, 0.075f, 1.10f, 90.0f,
     {vec3(0.13f, 0.11f, 0.09f), vec3(0.22f, 0.18f, 0.15f), vec3(0.25f, 0.20f, 0.17f), vec3(0.30f, 0.24f, 0.20f),
      vec3(0.11f, 0.09f, 0.08f), vec3(0.13f, 0.11f, 0.09f), vec3(0.18f, 0.15f, 0.12f), 0.14f},
     0.6f, false, false, false, true, true,
     1.0f, 3.0f, 11.0f, 1.0f, Gait::Gallop, 30.0f, 50.0f, 200.0f, 150.0f,
     0.7f, 0.4f, 0.1f, 0.8f, 2, 5, 0.35f, 40, 35, 1},
}};

} // namespace

const SpeciesInfo& species(SpeciesId id) { return kSpecies[size_t(std::clamp(int(id), 0, kSpeciesCount - 1))]; }

} // namespace sandbox::wildlife
