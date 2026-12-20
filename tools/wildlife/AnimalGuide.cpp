// RedlineAnimalGuide: writes a species' code-built body (skeleton, parts,
// vertices, triangles) for tools/wildlife/build_animal.py to sculpt.
//   RedlineAnimalGuide <species name or id> <m|f> <out.txt>
// Lists the species with no arguments.
#include "wildlife/AnimalBody.h"
#include "wildlife/AnimalPack.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

using namespace sandbox::wildlife;

int main(int argc, char** argv)
{
    if (argc < 4) {
        for (int i = 0; i < int(SpeciesId::Count); ++i)
            std::printf("%d %s\n", i, animalPackName(SpeciesId(i)).c_str());
        return argc == 1 ? 0 : 1;
    }
    int id = -1;
    for (int i = 0; i < int(SpeciesId::Count); ++i)
        if (animalPackName(SpeciesId(i)) == argv[1])
            id = i;
    if (id < 0)
        id = std::atoi(argv[1]);
    AnimalLook look;
    look.species = SpeciesId(id);
    look.male = argv[2][0] == 'm';
    look.seed = 1;
    const AnimalSkeleton sk(look);
    std::ofstream out(argv[3]);
    out << "species " << animalPackName(look.species) << ' ' << (look.male ? 'm' : 'f') << "\n" << animalGuide(sk);
    std::printf("%s %s: written %s\n", animalPackName(look.species).c_str(), look.male ? "male" : "female", argv[3]);
    return 0;
}
