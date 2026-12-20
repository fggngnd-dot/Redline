#pragma once
// What a storm has knocked down (storm damage SD1), as the world's builders
// see it: a street or park tree that fell, a wild tree in the woods, a
// utility pole, a span of wires between two poles. The chunk builders
// (WorldMeshes, PowerLines) and the woods (trees/TreeField) skip anything in
// here, and the storm damage view draws the fallen version instead, until a
// crew clears it and it is taken out again (the tree is gone for good: a
// stump; a pole and its wires go back up).
//
// Like WorldMeshes' removed lots: a small thread-safe set of keys, read by
// the chunk-building threads.

#include <cstdint>

#include <glm/vec3.hpp>

namespace sandbox {

enum class FelledKind : uint8_t {
    Tree = 1, // a street, park, shore or wild tree, by where its trunk stands (treeKey)
    Pole = 2, // a utility pole, by its PoleSite::id
    Span = 3, // the wires from a pole to the next one, by the first pole's id
};

// A tree's key: where its trunk meets the ground, to a tenth of a metre.
uint64_t treeKey(const glm::vec3& base);

void setFelled(FelledKind kind, uint64_t key, bool down);
bool felled(FelledKind kind, uint64_t key);
// Anything down at all (a quick test before looking things up one by one).
bool anyFelled();
// Everything standing again (a new game, the checks).
void clearFelled();

} // namespace sandbox
