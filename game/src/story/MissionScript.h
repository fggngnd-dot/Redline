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
//   app "DoorDosh"                    a gig job: offered on Teo's phone (pause menu > JOBS), not by a start marker
//   board "Brandt Bail Bonds"         the start marker opens a board of rolled runs (skip files) to pick from
//   word car "the car"                {car} in the text, unless a board's run (gigs/) gives its own
//   weight 0.2                        a gig job's share of the app's offers (default 1; rare riders 0.1-0.3)
//
//   cast roz "Roz" voice 2            who talks: id, subtitle name, voice (0 older man, 1 Teo, 2 Roz, 3 another
//                                     woman, 4 deeper young man, 5 old man, 6 lighter woman)
//   cast fare random voice random     a stranger: a new name (and voice) each run
//   marker jail place "Crook County Jail"        a place on the map by name (map/MapPlaces)
//   marker jail place "Crook County Jail" kerb   ... moved to the kerb of the nearest street
//   marker home place "26th St Two-Flat" building 120 kerb   ... the breakable house or walk-up nearest
//                                                that place (one that can burn and fall), at its kerb
//   marker spot at 120.5 -804                    world metres (x z)
//   marker spot near bank 10 4                   another marker plus an offset (x z metres); when
//                                                that one is at a kerb: 10 m along the traffic, 4 m
//                                                toward the pavement (negative: out into the road)
//   marker shop random food from teo within 300 1200 kerb
//                                                a different map place each run: a category (rob, shop, food,
//                                                gas, garage, home, activity, landmark, parking, dive...),
//                                                optionally `type "Pizza"`, measured from Teo or a marker
//   Text can name markers and cast: "Pick up the order at {shop}", "{fare} is waiting".
//
// Steps (the mission runs them in order; the ones marked "waits" hold until done):
//   objective "Get to the garage"     the line at the bottom of the screen
//   say roz "Text"                    a line of dialogue (voiced; subtitles); `say roz phone "..."` over the phone
//   wait_talk                         waits: until every line said so far has been spoken
//   wait 4                            waits: seconds
//   cutscene "Shy Town. 6:10 AM."     letterbox + a title card; `cutscene end` takes the bars away
//   shot single on pop over teo       a camera shot (camera/CinematicCamera.h; research doc "Redline
//                                     cinematic camera"): kind wide|single|two|follow|mount|long|pov|play,
//                                     then any of: rig handheld|steadicam|dolly|crane|tripod, a lens (50 or
//                                     50mm), on <who> [<who>] (two-shot), over <who>, at|from <marker>,
//                                     look <who>, focus <who>, rise/push/pull <m>, hold <s> (the move's
//                                     length), blend <s> (glide, not cut), side left|right (follow a car),
//                                     f/2.8, late (the operator finds the subject a beat late);
//                                     shot mount hood|door|bumper on <car>; `shot play [blend S]` hands
//                                     back the playable camera. <who> = cast (teo too), a car or a marker.
//                                     A cutscene with `say` lines and no shots is covered automatically.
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
//   cash skip.fee                     ... or the amount in a story flag (a skip's bond fee)
//   set loyalty.roz 50 / add loyalty.roz -10 / add standing.combine 5
//   cash 2500                         reward (negative: a cost)
//   log "Out: took the teller hostage"   the run summary
//   checkpoint escape                 retries restart here (where Teo, the cars and the crew were)
//   fail_if dead "Teo died."          fail states, until `clear_fail <kind>`:
//   fail_if busted "Teo was arrested." /  fail_if wrecked getaway "The car is wrecked."
//   fail_if far getaway 120 "You left the crew behind."  / fail_if actor_dead roz "Roz died."
//   timer 150 "Deliver it"            a countdown on screen (`timer stop` hides it); with
//   fail_if late "The food went cold."    ... the mission fails when it runs out
//                                     `timer stop` leaves timer.left (whole seconds, 0 = ran out)
//   cash_left 2                       reward: 2 per whole second left on the timer (tips)
//   roll mood 3                       a dice roll: roll.mood is 1, 2 or 3 (for random variety)
//   flee skip                         a cast member runs from Teo (gives up after a while, winded)
//   fight skip                        ... or squares up and fights him
//   catch skip                        waits: Teo gets hold of them (on foot, close), or they're down;
//                                     caught.skip is then alive or dead
//   scrap getaway                     the car's gone for good (crushed, burned): Teo steps out beside it
//   burn hall 40                      sets the breakable building nearest a marker (within 40 m) alight
//   shoot roz                         a cast member is shot dead (story deaths; alive.<cast> = 0)
//   shoot roz by gunman               ... by another cast member: a real shot (flash, tracer, the gun's sound)
//   blast yard 12                     an explosion at a marker: radius in metres (people, cars, gas tanks, buildings)
//   collapse block 30                 brings down the breakable building nearest a marker (within 30 m)
//   car_fire yard 25                  sets the car nearest a marker (within 25 m) on fire
//   pump_fire station 80              a gas station fire at the pump nearest a marker (within 80 m)
//   tail sedan 3 at lot paint 2       a car (model 3) that follows Teo from then on, hanging back; it can be
//                                     spotted (spotted.sedan == 1 once Teo has looked at it for a moment)
//   ram sedan                         waits: Teo rams it (it stops following; rammed.sedan == 1)
//   pickup skip any / drop skip any at office    "any": whatever car Teo is driving
//   car target $repo.model at spot paint $repo.paint   ... the model and paint from story flags
//   car truck tow at yard 90          ... `tow` as the model: Calder Road Towing's rollback (or any model number)
//   car van icecream at lot           ... `icecream`: a Mister Melty soft-serve step van
//   car rig plow at yard 90           ... `plow`: a Snow Command plow-spreader (the snow route job)
//   car guest sports at curb          ... `sports`: the quickest everyday car there is (a valet's temptation)
//   damage guest valet.dent           sets a flag to how banged up a car is (0 new .. 100 wrecked)
//   hit mark 600                      waits: a contract (gigs J6). No marker, no glow: Teo finds them by the
//                                     brief. A gun out and aimed near them, or shots, and they run; far enough
//                                     and they're gone. After 600 s they leave anyway. hit.mark == 1 dead,
//                                     3 dead and it looks like an accident (a car, a fall), 2 got away
//   plow truck 8                      waits: Teo plows 8 street faces in that truck (a Snow Command
//                                     plow-spreader; city/CityServices playerPlow drops the blade on snow)
//   sell truck 12                     waits: Teo's sold 12 from a Mister Melty truck (parked at a kerb, the
//                                     window open: the line forms on its own). ice.sold, ice.cash = takings
//   winch target truck                waits: Teo backs the rollback up to a car, stops, and it's winched onto the deck
//   unload truck at lot 90            the car on the deck is set down, parked at a marker (heading)
//   escort skip                       a caught cast member walks at Teo's shoulder, cuffed, until put in a car
//   vanish fare                       a cast member is simply gone (out of the car, off the street): ghosts
//   if <condition> / elif <condition> / else / end      branches (StoryState conditions,
//                                     plus choice.<name> == <option name>, roll.<name> == 2 and
//                                     caught.<cast> == dead inside this mission)
//   label x / jump x
//   pass                              mission passed (marks done.<id>, autosaves)
//   fail "reason"                     mission failed

#include "camera/Shot.h"
#include <glm/vec2.hpp>

#include <map>
#include <string>
#include <vector>

namespace sandbox::story {

enum class MissionKind { Story, Side, Stranger, Bounty, Job };
const char* kindName(MissionKind k);

struct CastMember {
    std::string id, name;
    int voice = 0; // which of the dialogue voices (-1: a random one each run)
    bool randomName = false; // a new name each run (strangers: fares, skips)
};

struct Marker {
    std::string id;
    std::string place;      // a map place's name (empty: x/z given)
    std::string near;       // another marker (offset from it)
    glm::vec2 offset{0.0f}; // with near / place
    glm::vec2 at{0.0f};     // with "at"; filled in for all by resolve
    bool kerb = false;      // moved to the kerb of the nearest street
    float building = 0.0f;  // > 0: moved to the breakable house or walk-up nearest the place (within this many m)
    float kerbYaw = 0.0f;   // with kerb: the way traffic on that side drives (radians, 0 = +Z)
    bool hasKerb = false;   // kerbYaw is set (also for markers near a kerb marker)
    bool resolved = false;
    // Random markers (a new place each run):
    int category = -1;      // map::PlaceCategory (-1: not random)
    std::string type;       // ... of this type only ("Pizza")
    std::string from;       // measured from: "teo" (default) or a marker
    float minDist = 0.0f, maxDist = 1e9f;
    bool wantKerb = false;  // (kerb, kept for re-rolling)
    std::string name;       // the place's name, for {marker} in text
};

enum class Op {
    Objective, Say, WaitTalk, Wait, Cutscene, CutsceneEnd, FadeOut, FadeIn, Time, Teleport, Car, PutIn, Enter, Reach,
    Actor, Pickup, Drop, Board, Timer, CashLeft, Roll, Flee, Fight, Catch, Scrap, Burn, Shoot, Blast, Collapse, PumpFire, CarFire, Tail, Ram, Vanish, Escort, Winch, Unload, Damage, Hit, Plow, Sell, Shot, Wanted, LoseCops, Choice, Set, Add, Cash, Log, Checkpoint, FailIf, ClearFail,
    Jump,     // unconditional (else / end of a branch / jump)
    JumpIfNot, // if / elif: jump when the condition is false
    Pass, Fail, Nop,
};

enum class FailKind { Dead, Busted, Wrecked, Far, ActorDead, Late };

struct Step {
    Op op = Op::Nop;
    int line = 0;          // in the file (for errors)
    std::string a, b, c;   // names / text
    std::string d;         // shot: who's in focus
    sandbox::cam::ShotSpec shot; // shot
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
    std::string app; // gig jobs: the phone app that offers it
    std::string board; // a board of jobs at the start marker (gigs/Bounty.h): walking up opens it, a pick starts a run
    std::map<std::string, std::string> words; // `word car "the car"`: {car} when no rolled run gives one
    float weight = 1.0f; // gig jobs: how often it's offered next to the app's others (0.1 = rare)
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
