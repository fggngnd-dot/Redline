// Bakes the hero collapses (destruction/HeroModels.h) into assets/collapses/.
// The game only plays them back; run this after changing a hero's shape or
// how it fails, and commit the .hero files:
//
//     RedlineBakeHeroes <repo>/assets/collapses [kind]
//
// kind: cooling_tower, vent_stack, smokestack, water_tower (default: all).

#include "destruction/HeroModels.h"

#include <cstdio>
#include <cstring>
#include <string>

using namespace sandbox::destruction;

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s OUT_DIR [kind]\n", argv[0]);
        return 2;
    }
    const std::string dir = argv[1];
    int failures = 0;
    for (int k = 0; k < int(HeroKind::Count); ++k) {
        const HeroKind kind = HeroKind(k);
        std::string file = heroFile(kind);
        file = file.substr(file.find('/') + 1);
        if (argc > 2 && file.rfind(argv[2], 0) != 0)
            continue;
        std::string log;
        const HeroBake bake = bakeHero(kind, 1u + uint32_t(k), &log);
        const std::string path = dir + "/" + file;
        const bool ok = bake.write(path);
        std::printf("%s -> %s%s\n", log.c_str(), path.c_str(), ok ? "" : " (WRITE FAILED)");
        failures += ok ? 0 : 1;
    }
    return failures;
}
