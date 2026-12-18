#pragma once
// Missions as data: the .mission files in assets/missions, read when the
// game starts (and again from the dev menu, so a writer can change one and
// replay it without rebuilding). Story missions, side jobs, strangers and
// oddballs, and bounties all use the same format.
//
// A file is a header, the cast and places, then the steps, one per line.
// Blank lines and anything after # are ignored; "quoted text" can hold spaces.
//
//   mission out                       id (also the done.<id> flag)
//   title "Out"
//   kind story                        story | side | stranger | bounty | job
//   act 1                             story act (shown in saves and the pause menu)
//   giver "Ozzie Kowalczyk"
//   blurb "Four years inside..."      the map card's line
//   requires !done.out                when it's offered (StoryState conditions)
//   variant_of chase_out              story beats with variants: only one of a beat's missions is offered
//   start jail 6                      where it starts: a marker and the trigger radius (metres)
//   repeatable                        side jobs that can be played again
//
//   cast roz "Roz" voice 2            who talks: id, subtitle name, voice (0 Ozzie-ish, 1 Teo-ish, 2 Roz-ish)
//   marker jail place "Crook County Jail"        a place on the map by name (map/MapPlaces)
//   marker jail place "Crook County Jail" kerb   ... moved to the kerb of the nearest street
//   marker spot at 120.5 -804                    world metres (x z)
//   marker spot near bank 10 4                   another marker plus an offset (x z metres); when
//                                                that one is at a kerb: 10 m along the traffic, 4 m
//                                                toward the pavement (negative: out into the road)
//
// Steps (the mission runs them in order; the ones marked "waits" hold until done):
//   objective "Get to the garage"     the line at the bottom of the screen
//   say roz "Text"                    a line of dialogue (voiced; subtitles); `say roz phone "..."` over the phone
//   wait_talk                         waits: until every line said so far has been spoken
//   wait 4                            waits: seconds
//   cutscene "Shy Town. 6:10 AM."     letterbox + a title card; `cutscene end` takes the bars away
//   fade out / fade in                to and from black (1 s)
//   time 0..3                         sets the time of day (noon, golden hour, dusk, night)
//   teleport jail 90                  puts Teo at a marker, facing a heading (degrees, 0 = north)
//   car getaway 5 at garage 90 paint 3   spawns a mission car: name, model, marker, heading
//   put_in getaway                    puts Teo at the wheel of a mission car
//   enter getaway                     waits: until Teo is in that car ("Get in the car"); `enter any`: any car
//   reach garage on_foot 4            waits: until Teo is within 4 m (on_foot | in_car | in getaway | any)
//   reach bank in getaway 9 stop      ... and has stopped
//   actor roz 7 at pickup 180         puts a cast member in the world (pedestrian look 7)
//   pickup roz getaway                waits: Teo pulls up by her in the car, she walks over and gets in
//   drop roz getaway at ozzies        she gets out and walks off toward a marker
//   board roz                         a cast member gets in without walking (cutscenes, retries)
//   wanted 3                          sets the wanted level (0 clears it)
//   lose_cops                         waits: until the wanted level is gone
//   choice teller "The teller hit the alarm!" 10 1   waits: a timed choice (seconds, the option picked if time runs out)
//     option shoot "Shoot her"        options, in order (1, 2, 3...); the flag choice.<mission>.<name> = 1, 2, 3...
//   set loyalty.roz 50 / add loyalty.roz -10 / add standing.combine 5
//   cash 2500                         reward (negative: a cost)
//   log "Out: took the teller hostage"   the run summary
//   checkpoint escape                 retries restart here (where Teo, the cars and the crew were)
//   fail_if dead "Teo died."          fail states, until `clear_fail <kind>`:
//   fail_if busted "Teo was arrested." /  fail_if wrecked getaway "The car is wrecked."
//   fail_if far getaway 120 "You left the crew behind."  / fail_if actor_dead roz "Roz died."
//   if <condition> / elif <condition> / else / end      branches (StoryState conditions,
//                                     plus choice.<name> == <option name> inside this mission)
//   label x / jump x
//   pass                              mission passed (marks done.<id>, autosaves)
//   fail "reason"                     mission failed

#include <glm/vec2.hpp>

#include <map>
#include <string>
#include <vector>

namespace sandbox::story {

enum class MissionKind { Story, Side, Stranger, Bounty, Job };
const char* kindName(MissionKind k);

struct CastMember {
    std::string id, name;
    int voice = 0; // which of the dialogue voices
};

struct Marker {
    std::string id;
    std::string place;      // a map place's name (empty: x/z given)
    std::string near;       // another marker (offset from it)
    glm::vec2 offset{0.0f}; // with near / place
    glm::vec2 at{0.0f};     // with "at"; filled in for all by resolve
    bool kerb = false;      // moved to the kerb of the nearest street
    float kerbYaw = 0.0f;   // with kerb: the way traffic on that side drives (radians, 0 = +Z)
    bool hasKerb = false;   // kerbYaw is set (also for markers near a kerb marker)
    bool resolved = false;
};

enum class Op {
    Objective, Say, WaitTalk, Wait, Cutscene, CutsceneEnd, FadeOut, FadeIn, Time, Teleport, Car, PutIn, Enter, Reach,
    Actor, Pickup, Drop, Board, Wanted, LoseCops, Choice, Set, Add, Cash, Log, Checkpoint, FailIf, ClearFail,
    Jump,     // unconditional (else / end of a branch / jump)
    JumpIfNot, // if / elif: jump when the condition is false
    Pass, Fail, Nop,
};

enum class FailKind { Dead, Busted, Wrecked, Far, ActorDead };

struct Step {
    Op op = Op::Nop;
    int line = 0;          // in the file (for errors)
    std::string a, b, c;   // names / text
    std::string text;      // quoted text
    float x = 0.0f, y = 0.0f; // numbers (radius, seconds, heading...)
    int n = 0, m = 0;      // whole numbers (model, look, stars, option...)
    bool flag = false;     // stop / phone
    int target = -1;       // jumps
    FailKind fail = FailKind::Dead;
    std::vector<std::pair<std::string, std::string>> options; // choice: (name, text)
};

struct Mission {
    std::string id, title, giver, blurb, condition, variantOf; // condition: the file's "requires" line
    std::string file;
    MissionKind kind = MissionKind::Side;
    int act = 0;
    bool repeatable = false;
    std::string startMarker;
    float startRadius = 5.0f;
    std::vector<CastMember> cast;
    std::vector<Marker> markers;
    std::vector<Step> steps;
    std::map<std::string, int> labels;

    const CastMember* member(const std::string& id) const;
    const Marker* marker(const std::string& id) const;
};

// Reads one mission. `errors` gets "file:line: what's wrong" for each problem; the
// mission is still returned when the problems are small (unknown step: skipped).
bool parseMission(const std::string& text, const std::string& file, Mission& out, std::vector<std::string>& errors);
// Every .mission file in a folder (sorted by name).
std::vector<Mission> loadMissions(const std::string& folder, std::vector<std::string>& errors);

} // namespace sandbox::story
