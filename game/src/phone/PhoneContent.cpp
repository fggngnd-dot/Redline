#include "phone/PhoneContent.h"

namespace sandbox::phone::content {

namespace {

using Lines = std::vector<CallLine>;

template <class T>
const T& pick(const std::vector<T>& v, uint32_t seed)
{
    return v[seed % v.size()];
}

bool night(float hour) { return hour < 6.0f || hour >= 22.0f; }

} // namespace

const std::vector<Contact>& contacts()
{
    // Voices: MissionVoice's cast voices (1 is Teo). Numbers use the 555-01xx
    // block set aside for fiction.
    static const std::vector<Contact> list = {
        {"ma", "Ma", "555-0110", 6, "", false, 0xd9a441},
        {"roz", "Roz Kincaid", "555-0127", 2, "done.out", false, 0xc23b6a},
        {"pop", "Pop", "555-0133", 5, "done.calle26", false, 0x4f8fd1},
        {"chuy", "Chuy", "555-0148", 4, "done.calle26", false, 0x5fae55},
        {"911", "Emergency 911", "911", 3, "", true, 0xd8262c},
    };
    return list;
}

std::vector<CallLine> outgoingCall(const std::string& c, uint32_t seed, float hour)
{
    if (c == "ma") {
        if (night(hour))
            return pick<Lines>({{{"ma", "Teo? It's the middle of the night. Who died?"},
                                 {"teo", "Nobody died, Ma. Just wanted to hear a friendly voice."},
                                 {"ma", "Well this friendly voice is going back to sleep. Call me at a human hour."}},
                                {{"ma", "Mm. Hello? Teodoro, is that you?"},
                                 {"teo", "Yeah, sorry Ma. Couldn't sleep."},
                                 {"ma", "Warm milk. And stop watching the news before bed. Love you. Goodnight."}}},
                               seed);
        return pick<Lines>({{{"ma", "There he is. My son, the stranger."},
                             {"teo", "Hi Ma. I call you every week."},
                             {"ma", "Every other week. I count. Are you eating? You sound thin."},
                             {"teo", "You can't hear thin, Ma."},
                             {"ma", "A mother can. Come by Sunday, I'm making the tamales."}},
                            {{"ma", "Teo! Your aunt Lupe saw somebody who looked just like you on the Channel Nine news."},
                             {"teo", "Lots of guys look like me, Ma."},
                             {"ma", "That's what I told her. He was running from the police, can you imagine."},
                             {"teo", "Crazy. Hey, I gotta go, I'm, uh, driving."}},
                            {{"ma", "Hello, Marisol residence."},
                             {"teo", "Ma, it's your cell phone. It's just you."},
                             {"ma", "It's still a residence, Teo. What do you need?"},
                             {"teo", "Nothing. Just checking in."},
                             {"ma", "That's nice. Wear a jacket, the lake wind is coming."}}},
                           seed);
    }
    if (c == "roz") {
        if (night(hour))
            return {{"roz", "You know what time it is?"},
                    {"teo", "Late. You were up."},
                    {"roz", "I'm always up. Doesn't mean I want to talk. Text me."}};
        return pick<Lines>({{{"roz", "Talk."},
                             {"teo", "Just seeing what you're up to."},
                             {"roz", "Nothing I'd say on a phone. Meet me somewhere if it's important."}},
                            {{"roz", "Kincaid."},
                             {"teo", "Hey, it's me."},
                             {"roz", "I know it's you, your name comes up. Keep your head down today, okay? Things are hot."}},
                            {{"roz", "If this is about money, the answer is later."},
                             {"teo", "It's not about money."},
                             {"roz", "Then it can wait. I'm working. Bye, Teo."}}},
                           seed);
    }
    if (c == "pop")
        return pick<Lines>({{{"pop", "Who's this?"},
                             {"teo", "It's Teo, Pop."},
                             {"pop", "Teo. Good. Don't call this number for nothing, it makes my heart jump."}},
                            {{"pop", "Yeah."},
                             {"teo", "Pop, it's Teo. Any work?"},
                             {"pop", "When there's work, I call you. That's how this works. Go eat something."}}},
                           seed);
    if (c == "chuy")
        return pick<Lines>({{{"chuy", "Teo! My guy. What's good?"},
                             {"teo", "Nothing much. Bored."},
                             {"chuy", "Bored is good. Bored means nobody's shooting at you. Enjoy it."}},
                            {{"chuy", "Yo, I can't talk, I'm at my cousin's quinceanera. Call you back."}}},
                           seed);
    return {};
}

std::vector<CallLine> incomingCall(const std::string& c, uint32_t seed, float hour)
{
    (void)hour;
    if (c == "ma")
        return pick<Lines>({{{"teo", "Hey Ma."},
                             {"ma", "I'm calling because you didn't call. That's how it works now."},
                             {"teo", "I was going to."},
                             {"ma", "Going to. Okay. Sunday, tamales. Bring nothing, you'll bring the wrong thing."}},
                            {{"teo", "Hello?"},
                             {"ma", "Teo, how do I make the letters bigger on this phone?"},
                             {"teo", "Settings, Ma. Text size."},
                             {"ma", "Where is settings?"},
                             {"teo", "I'll show you Sunday."}}},
                           seed);
    if (c == "roz")
        return pick<Lines>({{{"teo", "Roz."},
                             {"roz", "Just checking you're breathing. Somebody said your name in a bar on Kessick Street."},
                             {"teo", "Said what?"},
                             {"roz", "Nothing good. Watch yourself."}},
                            {{"teo", "Yeah?"},
                             {"roz", "Don't buy anything off Wheezy, the stuff's cut with who knows what. That's it. That's the call."}}},
                           seed);
    if (c == "chuy")
        return {{"teo", "Chuy."},
                {"chuy", "Teo! The guys are at the courts by the El. You coming or you scared?"},
                {"teo", "Little scared."},
                {"chuy", "Ha! Honest. Come anyway."}};
    if (c == "pop")
        return {{"teo", "Pop?"},
                {"pop", "Nothing yet. I just like to know where my people are. Stay near your phone."}};
    return {};
}

std::vector<CallLine> emergencyCall(int kind, uint32_t seed)
{
    const std::string hello = pick<std::string>({"Nine one one, what's your emergency?", "Nine one one. What's the address of your emergency?"}, seed);
    switch (kind) {
    case 2: return {{"911", hello}, {"teo", "Somebody's hurt. Bad. Send an ambulance, please."}};
    case 3: return {{"911", hello}, {"teo", "There's a fire. You need to get the fire department out here."}};
    default: return {{"911", hello}, {"teo", "I need the police. Right here, right now."}};
    }
}

TextReply ambientText(const std::string& c, uint32_t seed, float hour)
{
    if (c == "ma")
        return pick<TextReply>({{"Did you eat", {"Yes Ma", "Define eat"}},
                                {"Your cousin got engaged. You're next mijo", {"Lol no", "Who's the poor guy"}},
                                {night(hour) ? "Why are you up. I see you online" : "Call your mother. This is your mother",
                                 {"Going to bed", "Calling soon"}}},
                               seed);
    if (c == "roz")
        return pick<TextReply>({{"The lake drive is crawling with cops. Take the long way.", {"Thanks", "How long?"}},
                                {"Saw your car outside the Merch & Dice. Wash it, it's memorable.", {"It's a classic", "Will do"}}},
                               seed);
    if (c == "chuy")
        return pick<TextReply>({{"Portly's beef combo tonight? Hot peppers, dipped, no excuses", {"I'm in", "Can't tonight"}},
                                {"Bro the Ivies lost AGAIN. At Lakeview Field. To a minor league team basically", {"Every year", "Next year"}}},
                               seed);
    if (c == "pop")
        return {"Keep tomorrow open.", {"Ok", "For what?"}};
    return {};
}

TextReply replyTo(const std::string& c, const std::string& said, uint32_t seed)
{
    (void)seed;
    if (c == "ma") {
        if (said == "Define eat")
            return {"A plate. With a vegetable on it. Not a hot dog", {"Hot dogs have relish", "Ok Ma"}};
        if (said == "Who's the poor guy")
            return {"Be nice. He's an accountant. Stable", {"Good for her"}};
        if (said == "Hot dogs have relish")
            return {"Relish is not a vegetable Teodoro", {}};
        return {"Love you", {}};
    }
    if (c == "roz") {
        if (said == "How long?")
            return {"As long as it takes not to get pulled over", {}};
        if (said == "It's a classic")
            return {"It's evidence", {}};
        return {"", {}};
    }
    if (c == "chuy") {
        if (said == "I'm in")
            return {"Bet. Portly's on Grand, 8", {}};
        if (said == "Can't tonight")
            return {"Your loss more giardiniera for me", {}};
        return {"lol", {}};
    }
    if (c == "pop") {
        if (said == "For what?")
            return {"Not on the phone.", {}};
        return {"", {}};
    }
    return {};
}

std::string missedCallText(const std::string& c, bool declined)
{
    if (c == "ma")
        return declined ? "You hung up on your mother?" : "Call me back. Nothing's wrong. Mostly";
    if (c == "roz")
        return declined ? "Fine. Text then." : "Call me.";
    if (c == "chuy")
        return "yo call me back";
    if (c == "pop")
        return "Call.";
    return "";
}

QueuedText afterChaseText(int stars, uint32_t seed, const std::function<bool(const std::string&)>& storyFlag)
{
    const bool roz = storyFlag && storyFlag("done.out");
    const bool chuy = storyFlag && storyFlag("done.calle26");
    if (chuy && seed % 3u == 0u)
        return {"chuy", stars >= 4 ? "BRO you were on Channel 9 with a helicopter on you. Legend" : "yo was that you on the scanner app lmao",
                {"Wasn't me", "Don't text that"}, 0.0f};
    if (roz && seed % 3u == 1u)
        return {"roz", stars >= 4 ? "Half the city watched that. Lay low. I mean it." : "Smooth. Now stop.", {"I'm fine", "Ok"}, 0.0f};
    return {"ma", stars >= 4 ? "Teo there's a big police chase on the news, are you home? Stay inside" : "Lots of sirens by you. Are you ok?",
            {"I'm home Ma", "All good"}, 0.0f};
}

} // namespace sandbox::phone::content
