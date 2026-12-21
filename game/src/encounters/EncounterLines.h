#pragma once
// Every line the street events can say, as text. Each one has a voice slot
// ("enc.purse_snatch.victim_shout.02"): when a real recording of that slot
// is in assets/voice/encounters/<slot>.flac, EncounterAudio
// plays it; until then the line is a subtitle only. No AI voices (vvslov's
// rule, 12-20). docs/voice/encounters.md is the recording script made from
// this table (RedlineSandbox --write-encounter-script FILE).

#include "encounters/Encounters.h"

#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::encounters {

struct LineDef {
    Kind kind;
    const char* role;   // who says it: "victim", "thief", "officer"... (the script groups by it)
    const char* cue;    // when: "victim_shout", "thanks"...
    const char* text;
    const char* note;   // for whoever records it (delivery), or nullptr
};

const std::vector<LineDef>& allLines();
// The lines for one cue.
std::vector<const LineDef*> linesFor(Kind kind, const char* cue);
// One of them (seeded), and its number within the cue (1-based, for the slot).
const LineDef* pickLine(Kind kind, const char* cue, uint64_t seed, int* number = nullptr);
std::string slotId(Kind kind, const char* cue, int number);
// The whole table as a recording script (markdown).
std::string recordingScript();

} // namespace sandbox::encounters
