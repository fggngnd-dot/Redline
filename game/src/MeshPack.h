#pragma once
// Mesh packs: meshes built offline (Blender, tools/cars and tools/boats) and committed, so a fresh clone
// builds without Blender. The layout is the cars' RLCARPK2 one, with its own 8-byte magic per kind:
//   magic[8], uint32 count (<= 24), then per mesh: uint32 nameLen, name, uint32 vcount, uint32 icount,
//   uint32 packedBytes, and a zlib block of arrays: positions (float x3), normals (snorm16 x3),
//   sRGB colours (unorm16 x3), materials (uint16), uvs (float x2), then the triangles (uint32 x3).

#include <redline/Mesh.h>

#include <istream>
#include <string>
#include <utility>
#include <vector>

namespace sandbox::meshpack {

// One mesh of a pack. False if the stream is cut short or the mesh is malformed.
bool readPackMesh(std::istream& f, std::string& name, redline::MeshData& m);

// A whole pack at `path` whose magic is `magic` (8 characters). Empty if missing or not that kind.
std::vector<std::pair<std::string, redline::MeshData>> readMeshPack(const std::string& path, const char* magic);

} // namespace sandbox::meshpack
