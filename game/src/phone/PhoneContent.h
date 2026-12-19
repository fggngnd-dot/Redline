#pragma once
// What's said on Teo's phone: the contacts, their calls and texts. All of it is
// written here (no network, no generated text at run time), so a fresh clone
// has every line. Story contacts are light until the story picks up again.

#include "phone/Phone.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace sandbox::phone::content {

const std::vector<Contact>& contacts();

struct TextReply {
    std::string text;                 // "" = nothing
    std::vector<std::string> replies; // what Teo can say back
};

// A call Teo makes / gets (lines alternate between "teo" and the contact).
// Empty: nobody picks up.
std::vector<CallLine> outgoingCall(const std::string& contact, uint32_t seed, float hour);
std::vector<CallLine> incomingCall(const std::string& contact, uint32_t seed, float hour);
// 911 (kind 1 police, 2 ambulance, 3 fire): the operator and what Teo says.
std::vector<CallLine> emergencyCall(int kind, uint32_t seed);

TextReply ambientText(const std::string& contact, uint32_t seed, float hour);
// Their answer to what Teo texted back.
TextReply replyTo(const std::string& contact, const std::string& said, uint32_t seed);
// A text after a call Teo missed (declined: he hit decline). "" = none.
std::string missedCallText(const std::string& contact, bool declined);
// Someone heard about the chase Teo just got away from. Empty contact = nobody.
QueuedText afterChaseText(int stars, uint32_t seed, const std::function<bool(const std::string&)>& storyFlag);

} // namespace sandbox::phone::content
