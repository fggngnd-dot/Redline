#pragma once
// Wildlife W4: the rhythms of an animal's life. When in the day it is up and
// about, when it ruts, when its young are born and how long they stay small,
// when it dens up for the winter, and whether it walks down off the mountain
// when the snow comes. Real natural history for northern Illinois-like
// country (Kaskaw sits at about 42 N): whitetail rut peaks in mid November,
// elk bugle through late September, black bears den from late November to
// the end of March, fawns drop around the first of June.
//
// Days are days of the year, 1 = Jan 1 .. 365 = Dec 31 (no leap years).
// Hours are local clock hours, 0..24.

#include "Species.h"

namespace sandbox::wildlife {

enum class Activity : uint8_t {
    Diurnal,     // up by day (squirrels, bison, bighorn)
    Crepuscular, // dawn and dusk, quieter by night, bedded at midday (deer, elk, moose, rabbits)
    Nocturnal,   // out after dark (raccoons, possums, skunks, foxes, hogs where they're hunted)
    Cathemeral,  // any hour, in bouts (wolves, wolverines, otters)
};

enum class Dormancy : uint8_t {
    None,
    Hibernates, // dens for the winter whatever the weather (bears, groundhogs)
    Torpor,     // sleeps out cold snaps in a den, up on mild winter nights (raccoons, skunks, possums, badgers)
    Brumates,   // cold-blooded: hides below a body temperature (gators, turtles, lizards)
};

struct Rhythm {
    Activity activity = Activity::Crepuscular;
    // The rut (or, for predators, the breeding season): from, peak, to (days of the year, 0 = none).
    int rutFrom = 0, rutPeak = 0, rutTo = 0;
    bool rutFights = false;   // males spar or fight over females (antlers, horns, bulls)
    // Young: when most are born, how many come out with their mother, and how many days until they
    // look like small adults (when they stop following at heel).
    int birth = 0;            // day of the year (0 = none shown)
    int litterMax = 0;
    int youngDays = 0;
    int emerge = 0;           // days after birth before they leave the den or the hiding spot (0 = at once)
    // Winter.
    Dormancy dormancy = Dormancy::None;
    int denFrom = 0, denTo = 0; // Hibernates: the denning season (wraps over the new year)
    float coldBelow = -100.0f;  // Torpor/Brumates: stays in below this air temperature (C)
    bool descends = false;      // walks down to the low country in winter (elk, mule deer, bighorn)
    bool yards = false;         // gathers in sheltered conifer stands in deep snow (whitetail)
    float homeRange = 800.0f;   // metres: the radius of the country one animal (or herd) lives in
};

const Rhythm& rhythm(SpeciesId id);

// Sunrise and sunset (local clock hours) on a day of the year at Kaskaw's latitude.
float sunrise(float dayOfYear);
float sunset(float dayOfYear);

// How busy the species is at this hour, 0 (asleep / bedded / denned) .. 1 (out feeding).
float activityAt(SpeciesId id, float hour, float dayOfYear);
// How far into the rut, 0 (none) .. 1 (the peak).
float rutAt(SpeciesId id, float dayOfYear);
// Days since this year's young were born (negative before), wrapped to -180..185.
float daysSinceBirth(SpeciesId id, float dayOfYear);
// Young out and about with their mothers today? Returns the young's age in days (or -1 if none).
float youngAge(SpeciesId id, float dayOfYear);
// How big a young one of `ageDays` is next to an adult (0.3 .. 1).
float youngScale(SpeciesId id, float ageDays);
// Asleep for the winter (or hiding from the cold) right now: 0 out and about .. 1 all of them denned.
float dormant(SpeciesId id, float dayOfYear, float airC);
// Antlers through the year (deer, elk, moose): cast in late winter, regrown in velvet over the summer,
// rubbed clean and hard for the rut. Returns 0 (cast, bare pedicels) .. 1 (full grown); `velvet` is set
// while they're still growing in their skin. Species without antlers: 1, no velvet.
float antlerGrowth(SpeciesId id, float dayOfYear, bool& velvet);
// How much of winter's pull downhill there is: 0 summer .. 1 deep winter (by date and snow on the ground).
float winterPull(float dayOfYear, float snowDepth);

} // namespace sandbox::wildlife
