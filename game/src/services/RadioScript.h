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
// "5'10\"" -> "five foot ten".
std::string spokenHeight(const std::string& height);

// The suspect, in full sentences ("Suspect is a male in his twenties, medium
// build, about five foot ten. He has short dark brown hair and stubble.
// He's wearing ... Suspect is carrying a black duffel bag. ..."). Empty if
// nothing's known. `seed` picks the wording.
std::string describeSuspect(const SuspectDescription& d, float time, uint32_t seed);
// The car: "Suspect vehicle is a red Toyoyo Calmly, partial plate seven, King, X-ray. Front end is dented."
std::string describeVehicle(const SuspectDescription& d, float time, uint32_t seed);
// Where they went: "Last seen northbound on Michigain Avenue toward Madcap Street."
std::string describeMovement(const SuspectDescription& d, float time, uint32_t seed);

// A new call: crime, place, then everything known about the suspect.
std::string crimeCall(const std::string& what, const std::string& place, const SuspectDescription& d, float time,
                      uint32_t seed);
// A description update when the police learn something new ("Update on the suspect...").
std::string descriptionUpdate(const SuspectDescription& d, float time, uint32_t seed);

// Picks one of several ways to say something.
const char* pick(uint32_t seed, std::initializer_list<const char*> options);
// The words as the voice should say them: parody names the speech engine
// mangles respelled ("Michigain" is read like "Michigan"), "Ave" spelled out.
std::string sayable(const std::string& text);

} // namespace radio
} // namespace sandbox
