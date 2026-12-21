#pragma once
// Shipping containers (gigs J5 drayage; shared with the port terminal): ISO
// 668 boxes, 20 ft and 40 ft, standard (8 ft 6 in) and high cube (9 ft 6 in),
// built the way the real ones are: trapezoid-corrugated Corten side walls,
// corner posts and ISO 1161 corner castings with their oval holes, top and
// bottom side rails, a corrugated front wall, and the door end with two leaves,
// four lock rods with their cams and keepers, handles, hinges, gaskets and a
// bolt seal. Painted in the colours of the line that owns or leases it, its
// name across the side in big letters, the ISO 6346 box number (owner code,
// category U, serial and the real check digit) and the size/type code on the
// doors and the side, the high cube's yellow-and-black warning stripes, and
// the weathering of years at sea: rust streaks from the seams, faded patches,
// dents in the panels.
//
// The lines are made-up parodies. Frame: the box's middle on the ground at the
// origin, length along Z (the doors at -Z), +X to the left, y up.

#include <redline/MeshBuilder.h>

#include <cstdint>
#include <string>

namespace sandbox::freight {

enum class BoxSize : uint8_t {
    Twenty,       // 20 ft (6.058 m), 8 ft 6 in (2.591 m) tall: ISO 22G1
    Forty,        // 40 ft (12.192 m), 8 ft 6 in: 42G1
    FortyHighCube // 40 ft, 9 ft 6 in (2.896 m): 45G1
};

struct BoxDims {
    float length, width, height;
};
BoxDims boxDims(BoxSize s);
const char* isoTypeCode(BoxSize s); // "22G1", "42G1", "45G1"
float tareKg(BoxSize s);            // the empty box
float maxGrossKg(BoxSize s);        // the most it may weigh loaded (box + cargo)

struct ShippingLine {
    const char* name;     // as painted on the side
    const char* owner;    // the BIC owner code (three letters; the category letter U follows)
    glm::vec3 paint;      // the box's colour
    glm::vec3 lettering;  // the letters' colour
    float fade;           // how sun-bleached its boxes run (0..1)
};
int shippingLineCount();
const ShippingLine& shippingLine(int i);

// The box number for a line and serial: owner code + "U" + six digits + the
// ISO 6346 check digit, e.g. "MRKU 482913 6".
std::string boxNumber(int line, uint32_t serial);
// The ISO 6346 check digit of the first ten characters ("MRKU482913").
int checkDigit(const std::string& ownerSerial);

// Builds one box. `seed` picks its number, its dents and streaks. far: a plain
// low-poly box with the line's colour and its name.
redline::MeshData buildContainer(BoxSize size, int line, uint32_t seed, bool far);

} // namespace sandbox::freight
