#pragma once
// Sculpted animal bodies made offline in Blender (wildlife W2, see
// tools/wildlife/build_animal.py): one seamless skin per species and sex,
// cut into the code-built body's parts (body, neck, head, legs, mane) so
// each keeps its own hair grid, colours and bones. Bodies without a pack
// are built in code as before.
//
// assets/animals/<species>_<m|f>.apack, little-endian:
//   "RLA1", float size (the skeleton size it was modelled at), u32 groups,
//   per group: i32 part, u32 bones, i32 bone[], u32 vertices,
//   float position[3 * n], float normal[3 * n], u32 indices, u32 index[],
//   then u32 n and i32 weld[n] over all groups' vertices in order (copies
//   of one surface vertex share an id).

#include "Species.h"

#include <glm/vec3.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::wildlife {

struct AnimalPack {
    struct Group {
        int part = 0;
        std::vector<int> bones;
        std::vector<glm::vec3> positions, normals;
        std::vector<uint32_t> indices;
    };
    float size = 1.0f;
    std::vector<Group> groups;
    std::vector<int> weld;
};

// The pack for a species and sex, loaded once (nullptr: none, or switched off with
// REDLINE_ANIMAL_PACKS=off).
const AnimalPack* animalPack(SpeciesId species, bool male);
// The file name stem used for a species ("whitetail", "black_bear"...).
std::string animalPackName(SpeciesId species);
bool parseAnimalPack(const std::vector<uint8_t>& bytes, AnimalPack& out);

} // namespace sandbox::wildlife
