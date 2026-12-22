#pragma once
// What stood on Springfield's sidewalks in each version of the town: the
// lamps, meters, mailboxes, phone booths, baskets, stop signs and traffic
// signals of the year, instead of the crime game's present-day ones. Where
// they stand is still StreetProps.cpp's work; this decides which of them
// existed yet and what they looked like. What is known and what is guessed:
// docs/springfield/SOURCES.md.
//
// Years are the town's own (WorldSettings::year): 0 is today.

#include "../StreetProps.h"

#include <redline/Mesh.h>

namespace sandbox::springfield {

// Did this kind of thing stand on the street in that version of the town?
bool streetPropInYear(StreetPropKind kind, int year);

// The model of a kind as it looked that year, or false when today's model is
// right. `detail` false: a lighter one, for further away and for shadows.
bool periodStreetProp(StreetPropKind kind, int year, bool detail, redline::MeshData& out);

// The stop signs at one block's corners, one for each way into a junction without signals.
void stopSignsForBlock(const World& world, const BlockPlan& block, int bx, int bz, std::vector<StreetProp>& out);

// Street lamps were opal glass globes on iron posts until the lanterns came.
bool globeLamps(int year);

// Traffic signals: none before 1924; then one four-way signal hung on wires
// over the middle of the junction, until the mast arms came with the plaza.
bool signalsInYear(int year);
bool hangingSignals(int year);
// One approach's share of a hanging signal, in TrafficLights.cpp's local
// frame (foot of the corner pole at the origin, the traffic it faces
// travelling +Z, the middle of the junction `toCentre` m left and ahead).
redline::MeshData buildHangingSignal(float toCentre, int year);
redline::MeshData buildHangingSignalLamp(float toCentre, int lens); // lens: 0 red, 1 amber, 2 green
glm::vec3 hangingSignalGlowPoint(float toCentre);

} // namespace sandbox::springfield
