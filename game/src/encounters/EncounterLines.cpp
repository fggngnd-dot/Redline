// The street events' lines (see EncounterLines.h). Written for Shy Town:
// plain, quick, a little salty, the way people actually talk when it's
// happening to them. Kept short so a subtitle reads in a glance.

#include "encounters/EncounterLines.h"

#include "Random.h"

#include <cstdio>
#include <cstring>
#include <sstream>

namespace sandbox::encounters {

namespace {

using K = Kind;

const std::vector<LineDef> kLines = {
    // ---- Purse snatch ---------------------------------------------------------------
    {K::PurseSnatch, "victim", "victim_shout", "Hey! My bag! Somebody stop him!", "a scream turning into a shout"},
    {K::PurseSnatch, "victim", "victim_shout", "No! No, no, no, that's my purse!", "panicked"},
    {K::PurseSnatch, "victim", "victim_shout", "He took my bag! Stop him!", "shouting down the block"},
    {K::PurseSnatch, "victim", "victim_shout", "Thief! He's got my bag!", nullptr},
    {K::PurseSnatch, "victim", "victim_plead", "Please, my whole life's in that bag!", "to Teo, desperate"},
    {K::PurseSnatch, "victim", "victim_plead", "You saw that? Please, go after him!", nullptr},
    {K::PurseSnatch, "victim", "victim_plead", "My keys, my cards, my mother's ring. Please!", nullptr},
    {K::PurseSnatch, "thief", "thief_run", "Move! Outta my way!", "running, out of breath"},
    {K::PurseSnatch, "thief", "thief_run", "Back off, man!", nullptr},
    {K::PurseSnatch, "thief", "thief_run", "Don't even think about it!", nullptr},
    {K::PurseSnatch, "thief", "thief_caught", "Alright, alright! Take it!", "winded, giving up"},
    {K::PurseSnatch, "thief", "thief_caught", "Okay! It's yours, it's yours!", nullptr},
    {K::PurseSnatch, "thief", "thief_caught", "Ow! Fine! Here, take the stupid bag!", nullptr},
    {K::PurseSnatch, "victim", "thanks", "Oh my God. Thank you. Thank you so much.", "out of breath, relieved"},
    {K::PurseSnatch, "victim", "thanks", "You got it back? You're an angel. A big scary angel.", nullptr},
    {K::PurseSnatch, "victim", "thanks", "I don't know what to say. Thank you.", nullptr},
    {K::PurseSnatch, "victim", "reward", "Here. No, take it. Please. You earned it.", "pressing money on him"},
    {K::PurseSnatch, "victim", "reward", "Let me give you something. I insist.", nullptr},
    {K::PurseSnatch, "victim", "kept", "Hey! That's MY bag! You're no better than him!", "furious"},
    {K::PurseSnatch, "victim", "kept", "Are you kidding me? Give it back!", nullptr},
    {K::PurseSnatch, "victim", "kept", "I'm calling the cops! I saw your face!", nullptr},
    {K::PurseSnatch, "victim", "lost", "He's gone. He's just... gone.", "flat, in shock"},
    {K::PurseSnatch, "victim", "lost", "Thanks for nothing, really.", "bitter, at Teo"},
    {K::PurseSnatch, "bystander", "bystander", "Did that guy just grab her purse?", nullptr},
    {K::PurseSnatch, "bystander", "bystander", "Somebody call the cops!", nullptr},

    // ---- Mugging -------------------------------------------------------------------
    {K::Mugging, "mugger", "demand", "Wallet. Phone. Now. Don't make me ask twice.", "low, close, threatening"},
    {K::Mugging, "mugger", "demand", "Don't scream. Just give it here.", nullptr},
    {K::Mugging, "mugger", "demand", "Easy. Nobody gets hurt. Empty your pockets.", nullptr},
    {K::Mugging, "victim", "beg", "Okay, okay! Please, just take it!", "terrified"},
    {K::Mugging, "victim", "beg", "I don't have much, I swear!", nullptr},
    {K::Mugging, "victim", "beg", "Please, I've got kids!", nullptr},
    {K::Mugging, "victim", "help", "Help! Somebody, please!", "screaming for help"},
    {K::Mugging, "mugger", "warn", "Keep walking, pal. This ain't your business.", "to Teo"},
    {K::Mugging, "mugger", "warn", "You want some too? Back off!", nullptr},
    {K::Mugging, "mugger", "warn", "Walk away. Walk away right now.", nullptr},
    {K::Mugging, "mugger", "flee", "Forget this!", "bolting"},
    {K::Mugging, "mugger", "flee", "Not worth it!", nullptr},
    {K::Mugging, "mugger", "fight", "Alright, hero. Let's go.", "squaring up, knife out"},
    {K::Mugging, "victim", "thanks", "You... you just saved my life. Thank you.", "shaking"},
    {K::Mugging, "victim", "thanks", "I thought he was gonna stab me. Thank you.", nullptr},
    {K::Mugging, "victim", "thanks", "God bless you. I mean it.", nullptr},
    {K::Mugging, "victim", "robbed", "Not you too! What is wrong with this city?", "crying"},
    {K::Mugging, "victim", "robbed", "Take it! Just take it and go!", nullptr},
    {K::Mugging, "victim", "walked_on", "You just watched! You just stood there!", "at Teo, shaking"},

    // ---- Carjack -------------------------------------------------------------------
    {K::Carjack, "jacker", "order", "Out! Get out of the car! Now!", "yanking the door, screaming"},
    {K::Carjack, "jacker", "order", "Out of the car! Move, move!", nullptr},
    {K::Carjack, "jacker", "order", "Keys stay, you go! Out!", nullptr},
    {K::Carjack, "driver", "dragged", "No! Stop! Help me!", "being dragged out"},
    {K::Carjack, "driver", "dragged", "Get off me! Get off!", nullptr},
    {K::Carjack, "driver", "plead", "My car! He took my car!", "to anyone, to Teo"},
    {K::Carjack, "driver", "plead", "He just pulled me out! Somebody stop him!", nullptr},
    {K::Carjack, "driver", "plead", "That's my car! My kid's seat is in there!", nullptr},
    {K::Carjack, "jacker", "bail", "Forget this ride!", "jumping out and running"},
    {K::Carjack, "jacker", "bail", "Keep the junker!", nullptr},
    {K::Carjack, "driver", "thanks", "You got my car back? Man, thank you!", "relieved, half laughing"},
    {K::Carjack, "driver", "thanks", "I owe you one. Seriously. Anything.", nullptr},
    {K::Carjack, "driver", "reward", "Here, for the trouble. It's all I've got on me.", nullptr},
    {K::Carjack, "driver", "kept", "Hey! That's my car! You're stealing it too?", "disbelief"},
    {K::Carjack, "driver", "kept", "Unbelievable. Un-be-lievable.", nullptr},

    // ---- Collapse ------------------------------------------------------------------
    {K::Collapse, "bystander", "call", "Oh my God, he just dropped! Somebody help!", "alarmed"},
    {K::Collapse, "bystander", "call", "Is she breathing? Somebody do something!", nullptr},
    {K::Collapse, "bystander", "call", "Hey! Hey, mister, can you hear me?", nullptr},
    {K::Collapse, "bystander", "dial", "I'm calling 911! Stay with him!", "phone to ear"},
    {K::Collapse, "bystander", "dial", "Yes, someone collapsed, on the sidewalk, please hurry.", "on the phone"},
    {K::Collapse, "bystander", "ask", "Do you know first aid? Please!", "to Teo"},
    {K::Collapse, "victim", "wake", "What... what happened? Where am I?", "groggy"},
    {K::Collapse, "victim", "wake", "I'm okay. I think I'm okay.", nullptr},
    {K::Collapse, "victim", "thanks", "You stayed with me? Thank you. Really.", "weak"},
    {K::Collapse, "victim", "thanks", "I haven't eaten all day. That was stupid. Thank you.", nullptr},
    {K::Collapse, "bystander", "disgust", "Are you going through his pockets? Are you serious?", "outraged"},
    {K::Collapse, "bystander", "disgust", "That's sick, man! I'm calling the cops on you!", nullptr},

    // ---- Breakdown -----------------------------------------------------------------
    {K::Breakdown, "driver", "wave", "Hey! Hey, you got a minute?", "waving Teo down"},
    {K::Breakdown, "driver", "wave", "Excuse me! Can you help me out?", nullptr},
    {K::Breakdown, "driver", "ask", "It just died on me. Can you get me to a gas station?", nullptr},
    {K::Breakdown, "driver", "ask", "My phone's dead, my car's dead. Can you drive me to a station?", nullptr},
    {K::Breakdown, "driver", "ask", "Out of gas. My own fault. A lift to the nearest station?", nullptr},
    {K::Breakdown, "driver", "ride", "I swear the gauge said a quarter tank.", "chatting in the car"},
    {K::Breakdown, "driver", "ride", "Twenty years in this city and I still can't read the signs.", nullptr},
    {K::Breakdown, "driver", "ride", "You're a lifesaver. You know that?", nullptr},
    {K::Breakdown, "driver", "thanks", "This is perfect. Here, for your trouble.", nullptr},
    {K::Breakdown, "driver", "thanks", "Thanks, friend. Drive safe.", nullptr},
    {K::Breakdown, "driver", "robbed", "My phone! You're taking my phone? I asked you for help!", nullptr},
    {K::Breakdown, "driver", "left", "Hey, where are you going? Come back!", "Teo drove off"},

    // ---- Foot chase ----------------------------------------------------------------
    {K::FootChase, "officer", "shout", "Stop! Police! Stop right there!", "running, shouting"},
    {K::FootChase, "officer", "shout", "Shy Town PD! Get on the ground!", nullptr},
    {K::FootChase, "officer", "shout", "Somebody stop that guy!", nullptr},
    {K::FootChase, "runner", "run", "Move! Move!", "sprinting"},
    {K::FootChase, "runner", "run", "Outta the way!", nullptr},
    {K::FootChase, "officer", "thanks", "Appreciate it. We'll take it from here.", "catching his breath"},
    {K::FootChase, "officer", "thanks", "Nice stop. Don't make a habit of it.", nullptr},
    {K::FootChase, "officer", "thanks", "Good hustle. Stand back now.", nullptr},
    {K::FootChase, "runner", "caught", "Aw, come on! Whose side are you on?", "pinned down"},
    {K::FootChase, "runner", "free", "I owe you one, man!", "running off"},
    {K::FootChase, "officer", "hindered", "You just made a big mistake, pal.", "angry"},
    {K::FootChase, "officer", "lost", "Dispatch, I lost him. Heading back.", "into the shoulder radio"},

    // ---- Shoplifter -----------------------------------------------------------------
    {K::Shoplifter, "victim", "victim_shout", "Hey! You didn't pay for that!", "the clerk, out the door after him"},
    {K::Shoplifter, "victim", "victim_shout", "Stop that guy! He's got our stuff!", nullptr},
    {K::Shoplifter, "victim", "victim_shout", "Third time this week! Somebody grab him!", "fed up"},
    {K::Shoplifter, "victim", "victim_plead", "I can't chase him, I got nobody on the register!", "to Teo"},
    {K::Shoplifter, "victim", "victim_plead", "Come on, man, help me out here!", nullptr},
    {K::Shoplifter, "thief", "thief_run", "Outta the way!", "running, arms full"},
    {K::Shoplifter, "thief", "thief_run", "It's insured, relax!", "over his shoulder"},
    {K::Shoplifter, "thief", "thief_run", "Corporate can afford it!", nullptr},
    {K::Shoplifter, "thief", "thief_caught", "Okay! Okay! Take it!", "dropping everything"},
    {K::Shoplifter, "thief", "thief_caught", "It's just razors, man! Chill!", nullptr},
    {K::Shoplifter, "victim", "thanks", "You got it all back? Man, thank you.", "out of breath, the clerk"},
    {K::Shoplifter, "victim", "thanks", "My manager's gonna think I made that up. Thanks.", nullptr},
    {K::Shoplifter, "victim", "reward", "Here. From the register. Don't tell anybody.", "slipping him cash"},
    {K::Shoplifter, "victim", "kept", "Seriously? You too? Unbelievable.", "disgusted"},
    {K::Shoplifter, "victim", "kept", "I'm calling it in, both of you!", nullptr},
    {K::Shoplifter, "victim", "lost", "Whatever. They don't pay me enough for this.", "giving up, walking back in"},

    // ---- A drunk who needs a ride ---------------------------------------------------
    {K::DrunkRide, "drunk", "hail", "Heyyy! Hey, buddy! You got a car? You look like you got a car.", "very drunk, friendly"},
    {K::DrunkRide, "drunk", "hail", "Taxi! You're not a taxi. You could be a taxi.", nullptr},
    {K::DrunkRide, "drunk", "hail", "Excuse me, sir. Sir. Which way is... home?", "trying hard to sound sober"},
    {K::DrunkRide, "drunk", "ask", "My phone's dead, my friends left me. Can you drive me home? I'll pay you.", "pleading, slurring"},
    {K::DrunkRide, "drunk", "ask", "I can't drive, man. I know I can't drive. That's why I'm asking you.", nullptr},
    {K::DrunkRide, "drunk", "ride", "You're a good guy. You know that? Nobody tells you that.", "riding along, sentimental"},
    {K::DrunkRide, "drunk", "ride", "Okay I'm fine. I'm fine. Can you open the window?", "queasy"},
    {K::DrunkRide, "drunk", "ride", "This song! Turn it up! No, down. Down.", nullptr},
    {K::DrunkRide, "drunk", "ride", "I used to live over there. Or there. Somewhere.", "squinting out the window"},
    {K::DrunkRide, "drunk", "ride", "Don't tell my wife. I mean, I'm not married. Don't tell her anyway.", nullptr},
    {K::DrunkRide, "drunk", "sick", "Pull over. Pull over. Never mind. Keep going.", "holding it in"},
    {K::DrunkRide, "drunk", "thanks", "This is me! This is my house! Here, take this. Take all of it.", "fumbling for cash"},
    {K::DrunkRide, "drunk", "thanks", "You saved my life. Probably. Goodnight, taxi man.", nullptr},
    {K::DrunkRide, "drunk", "robbed", "Hey. Hey! Where's my wallet? Was that you?", "slowly realising"},
    {K::DrunkRide, "drunk", "left", "Wait! Where you going? Rude.", "to Teo driving off"},

    // ---- A lost tourist -------------------------------------------------------------
    {K::LostTourist, "tourist", "ask", "Excuse me, hello! This map is useless. Can you show us the way?", "friendly, out-of-towner"},
    {K::LostTourist, "tourist", "ask", "Sorry to bother you. We walked in a circle for an hour.", nullptr},
    {K::LostTourist, "tourist", "ask", "Is this the right way to the famous one? The tall one?", "pointing vaguely at the skyline"},
    {K::LostTourist, "tourist", "follow", "Lead the way! We're right behind you.", "cheerful"},
    {K::LostTourist, "tourist", "follow", "Everyone here is so friendly. Well, you are.", nullptr},
    {K::LostTourist, "tourist", "follow", "Is it always this windy? Nobody warned us.", nullptr},
    {K::LostTourist, "tourist", "follow", "Back home we don't have buildings this big. We have a silo.", "chatty"},
    {K::LostTourist, "tourist", "thanks", "There it is! Thank you so much! Here, for a coffee.", "delighted"},
    {K::LostTourist, "tourist", "thanks", "We would have never found it. You're a lifesaver.", nullptr},
    {K::LostTourist, "tourist", "wrong", "Oh! That way? Great, thank you!", "trusting, walking off the wrong way"},
    {K::LostTourist, "tourist", "robbed", "My camera! He took my camera!", "shocked, shouting"},
    {K::LostTourist, "tourist", "left", "Oh. Okay. We'll just... ask someone else.", "deflated"},

    // ---- A car on fire with someone inside -------------------------------------------
    {K::CarFire, "driver", "trapped", "Help! The door's stuck! Help me!", "muffled through the glass, panicking"},
    {K::CarFire, "driver", "trapped", "I can't get the belt off! Please!", nullptr},
    {K::CarFire, "driver", "trapped", "Somebody! Get me out!", "coughing"},
    {K::CarFire, "bystander", "call", "That car's on fire! There's somebody in it!", "shouting"},
    {K::CarFire, "bystander", "call", "Get back! It's gonna blow!", nullptr},
    {K::CarFire, "driver", "saved", "Oh God. Oh God, thank you. I couldn't breathe.", "coughing hard on the pavement"},
    {K::CarFire, "driver", "saved", "You came back for me. You actually came back.", nullptr},
    {K::CarFire, "bystander", "hero", "Did you see that? He pulled him right out!", "in awe, to someone else"},
    {K::CarFire, "bystander", "hero", "Somebody get that man a medal.", nullptr},
    {K::CarFire, "bystander", "disgust", "He's robbing him? While it's burning? What is wrong with you?", "horrified"},

    // ---- A valet who hands Teo the wrong keys ----------------------------------------
    {K::Valet, "valet", "keys", "Here you go, sir. She's right there, warmed up and ready.", "professional, holding out keys"},
    {K::Valet, "valet", "keys", "Your keys, boss. Nice ride, by the way.", nullptr},
    {K::Valet, "valet", "keys", "Ticket? Ah, don't worry about it, I remember you. Here.", "busy, not really looking"},
    {K::Valet, "valet", "honest", "Wait, not yours? Oh man. Thank you. I'd have been fired.", "relieved"},
    {K::Valet, "valet", "honest", "Good looking out. Seriously.", nullptr},
    {K::Valet, "owner", "stolen", "Hey! That's my car! Where's he going with my car?!", "coming out of the restaurant, furious"},
    {K::Valet, "valet", "stolen", "Oh no. Oh no no no.", "watching it drive off"},
};

} // namespace

const std::vector<LineDef>& allLines() { return kLines; }

std::vector<const LineDef*> linesFor(Kind kind, const char* cue)
{
    std::vector<const LineDef*> out;
    for (const LineDef& l : kLines)
        if (l.kind == kind && std::strcmp(l.cue, cue) == 0)
            out.push_back(&l);
    return out;
}

const LineDef* pickLine(Kind kind, const char* cue, uint64_t seed, int* number)
{
    const std::vector<const LineDef*> all = linesFor(kind, cue);
    if (all.empty())
        return nullptr;
    Random rng(seed);
    const int i = rng.range(0, int(all.size()) - 1);
    if (number)
        *number = i + 1;
    return all[size_t(i)];
}

std::string slotId(Kind kind, const char* cue, int number)
{
    char n[8];
    std::snprintf(n, sizeof n, "%02d", number);
    return std::string("enc.") + kindInfo(kind).id + "." + cue + "." + n;
}

std::string recordingScript()
{
    std::ostringstream s;
    s << "# Street event lines: recording script\n\n"
         "Every line the random street events say (game/src/encounters/EncounterLines.cpp). "
         "Until a slot is recorded the game shows the line as a subtitle only; there are no AI voices.\n\n"
         "To add a take: save it as `assets/voice/encounters/<slot>.flac` (Audacity: File > Export > FLAC), mono, 44.1 or 48 kHz, "
         "about -16 LUFS, no music or room noise. The game finds it by the slot name.\n\n"
         "Who reads what: `victim`, `driver` and `bystander` lines are written to suit any voice "
         "(the game picks a recording that matches the person's voice when there is one: add `.m` or `.f` before the "
         "extension for a male or female take, e.g. `enc.purse_snatch.thanks.01.f.flac`). `thief`, `mugger`, `jacker`, "
         "`runner` and `officer` lines are male parts for now.\n\n"
         "Generated by `RedlineSandbox --write-encounter-script docs/voice/encounters.md`; edit the lines in the code, "
         "not here.\n";
    for (int k = 0; k < kKinds; ++k) {
        const Kind kind = Kind(k);
        s << "\n## " << kindInfo(kind).name << "\n\n| Slot | Who | Line | Delivery |\n| --- | --- | --- | --- |\n";
        std::vector<std::string> cues;
        for (const LineDef& l : kLines)
            if (l.kind == kind) {
                bool seen = false;
                for (const std::string& c : cues)
                    seen = seen || c == l.cue;
                if (!seen)
                    cues.push_back(l.cue);
            }
        for (const std::string& c : cues) {
            int n = 0;
            for (const LineDef& l : kLines)
                if (l.kind == kind && c == l.cue)
                    s << "| `" << slotId(kind, l.cue, ++n) << "` | " << l.role << " | " << l.text << " | "
                      << (l.note ? l.note : "") << " |\n";
        }
    }
    return s.str();
}

} // namespace sandbox::encounters
