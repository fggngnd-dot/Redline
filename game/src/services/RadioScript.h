#pragma once
// What goes out over the police radio, in words a dispatcher would use.
//
// Lines are built from the description the police actually have (Wanted.h):
// every detail a witness gave, in the order a dispatcher reads them (who,
// hair, clothes top to bottom, what they're carrying, the weapon, the car,
// the plate in the phonetic alphabet, where they went), with the shaky
// details marked "possibly" and faded ones left out. The wording varies
// from call to call, so the radio doesn't sound like a recording.

#include "Wanted.h"

#include <cstdint>
#include <string>

namespace sandbox {

// Who's talking (each has their own voice on the radio).
enum class RadioVoice { Dispatcher, Officer, Medic, Fire, Chatter, County };

struct RadioLine {
    RadioVoice voice = RadioVoice::Dispatcher;
    uint32_t speaker = 0;  // the unit (picks which officer's voice); 0 for dispatch
    std::string who;       // for subtitles: "Dispatch", "Squad 12"
    std::string text;      // what's said
    bool urgent = false;   // jumps the queue (officer down, shots fired at police)
    bool overlap = false;  // background traffic: may talk over the end of the last line, quieter
};

namespace radio {

// A plate as read over the radio: "7KX" -> "seven, King, X-ray".
std::string phoneticPlate(const std::string& plate);
// The dispatcher is the only voice on the scanner (vvslov): a unit's own words,
// retold by her. "Squad 12, I'm in foot pursuit" -> "Squad 12 is in foot pursuit."
std::string relayed(const std::string& callsign, const std::string& unitText);
// Drops a bare "Copy, Squad 12." style acknowledgement off the front of a
// dispatcher line (pointless once she relays the unit herself). Empty if nothing's left.
std::string withoutAck(const std::string& text);
// "5'10\"" -> "five foot ten".
std::string spokenHeight(const std::string& height);

// The suspect in short sentences, one thing at a time ("Suspect, male, in his
// twenties. Medium build, about five foot ten. Short dark brown hair, stubble.
// Wearing ... Carrying a black duffel bag. Armed with a handgun."). Empty if
// nothing's known. `seed` picks the wording.
std::string describeSuspect(const SuspectDescription& d, float time, uint32_t seed);
// The car: "Vehicle is a red Hoshida Serene. Partial plate seven, King, X-ray. Heavy front end damage."
std::string describeVehicle(const SuspectDescription& d, float time, uint32_t seed);
// Where they went: "Last seen northbound on Michigain Avenue, toward Madcap Street."
std::string describeMovement(const SuspectDescription& d, float time, uint32_t seed);

// The radio code for what was called in, and the plain words that go with it
// ("two-eleven", "armed robbery"): a dispatcher says both, so it reads like a
// scanner and still makes sense to anyone who doesn't know the codes.
struct CallCode {
    std::string code;        // spoken: "two-eleven"; empty when there's no code for it
    std::string plain;       // "armed robbery"
    bool inProgress = false; // "... in progress"
    bool serious = false;    // units roll code three (lights and siren)
};
CallCode callCode(const std::string& what);

// A new call, the way a scanner dispatcher reads it: who it's for ("Ring units."),
// the code and what it is, where, then everything known about the suspect in
// short clipped sentences, and how to roll ("Code three.").
std::string crimeCall(const std::string& what, const std::string& place, const SuspectDescription& d, float time,
                      uint32_t seed);
// A description update when the police learn something new ("Update on the suspect...").
std::string descriptionUpdate(const SuspectDescription& d, float time, uint32_t seed);

// A place at the start of a sentence: "Michigain Avenue and ...".
std::string capitalisedPlace(const std::string& place);
// Picks one of several ways to say something.
const char* pick(uint32_t seed, std::initializer_list<const char*> options);
// The words as the voice should say them: parody names the speech engine
// mangles respelled ("Michigain" is read like "Michigan"), "Ave" spelled out.
std::string sayable(const std::string& text);

} // namespace radio
} // namespace sandbox
