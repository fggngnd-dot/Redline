#pragma once
// Names for the people of Kaskaw. Ordinary first and last names in the mix of
// a big Midwestern lake city (Irish, Polish, Mexican, Black American, Italian,
// Greek, Korean, Puerto Rican, German, Ukrainian, Indian, Filipino, Swedish,
// Lithuanian, Vietnamese...), never a real famous person. A resident's name is
// worked out from their seed, so the same person always has the same name.

#include <cstdint>
#include <string>

namespace sandbox::life {

// Which part of the world a family's name comes from (weights differ by neighbourhood).
enum class Heritage : uint8_t { Irish, Polish, Mexican, BlackAmerican, Italian, Greek, Korean, PuertoRican,
                                German, Ukrainian, Indian, Filipino, Swedish, Lithuanian, Vietnamese, Count };

const char* heritageName(Heritage h);
// A family name, from a family's seed (everyone in one home shares it).
std::string familyName(Heritage h, uint64_t familySeed);
// A first name, by sex and birth decade (older people have older names).
std::string firstName(Heritage h, bool female, int birthYear, uint64_t seed);
// A nickname some people go by on the street ("Big Mike", "Lefty"), or "" (most people).
std::string nickname(uint64_t seed, bool female);

} // namespace sandbox::life
